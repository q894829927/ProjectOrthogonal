#include "OrthogonalBolt.h"

#include "OrthogonalHitDetection.h"
#include "OrthogonalItemDebug.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

AOrthogonalBolt::AOrthogonalBolt()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Collider = CreateDefaultSubobject<UOrthogonalProjectileCollision>(TEXT("Collider"));
	SetRootComponent(Collider);
	Collider->InitSphereRadius(8.f);
	Collider->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collider->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
	Collider->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Collider->SetGenerateOverlapEvents(false);
	Collider->SetCanEverAffectNavigation(false);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->SetUpdatedComponent(Collider);
	Movement->InitialSpeed = 1750.f;
	Movement->MaxSpeed = Movement->InitialSpeed;
	Movement->Velocity = FVector::ForwardVector;
	Movement->ProjectileGravityScale = 0.f;
	Movement->OnProjectileStop.AddDynamic(this, &AOrthogonalBolt::Impact);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Arc(TEXT("/Game/Prototype/Materials/M_Arc"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bright(TEXT("/Game/Prototype/Materials/M_Core"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Gold(TEXT("/Game/Prototype/Materials/M_RangerGold"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Red(TEXT("/Game/Prototype/Materials/M_ChaserRed"));
	HostileCore = Gold.Object;
	HostileTrail = Red.Object;
	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
	Tail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Trail"));
	for (UStaticMeshComponent* Part : { Core.Get(), Tail.Get() })
	{
		Part->SetupAttachment(Collider);
		Part->SetStaticMesh(Sphere.Object);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
	}
	Core->SetMaterial(0, Bright.Object);
	Core->SetRelativeScale3D(FVector(.22f, .17f, .17f));
	Tail->SetMaterial(0, Arc.Object);
	Tail->SetRelativeLocation(FVector(-28, 0, 0));
	Tail->SetRelativeScale3D(FVector(.64f, .105f, .105f));

	static ConstructorHelpers::FObjectFinder<USoundBase> Spark(TEXT("/Game/Prototype/Audio/S_Spark"));
	SparkSound = Spark.Object;
}

bool AOrthogonalBolt::IsHostile() const
{
	return Collider->SourceRole == EOrthogonalHurtboxRole::Enemy;
}

void AOrthogonalBolt::LaunchHostile(const FOrthogonalAttack& InAttack, const FVector& Destination, float Speed, float Range)
{
	if (Speed <= 0.f || Range <= 0.f)
	{
		Destroy();
		return;
	}
	Collider->SourceRole = EOrthogonalHurtboxRole::Enemy;
	Collider->RemainingRange = Range;
	Collider->SetSphereRadius(HostileRadius, false);
	Movement->InitialSpeed = Speed;
	Movement->MaxSpeed = Speed;
	Movement->Velocity = GetActorForwardVector() * Speed;
	Movement->UpdateComponentVelocity();

	// A short, broad red trail frames the raised gold core at every heading.
	Core->SetMaterial(0, HostileCore);
	Core->SetRelativeLocation(FVector(0, 0, 7));
	Core->SetRelativeScale3D(FVector(.21));
	Tail->SetMaterial(0, HostileTrail);
	Tail->SetRelativeLocation(FVector(-7, 0, 0));
	Tail->SetRelativeScale3D(FVector(.51, .34, .21));
	Attack = InAttack;
	Attack.Direction = Movement->Velocity.GetSafeNormal2D();
	Collider->IgnoreActorWhenMoving(GetOwner(), true);
	FHitResult Hit;
	SetActorLocation(Destination, true, &Hit);
	if (Hit.bBlockingHit) Movement->StopSimulating(Hit);

	// The first sweep already spent part of the range and may even have stopped the bolt.
	if (IsValid(this) && Collider->IsQueryCollisionEnabled())
	{
		if (Collider->RemainingRange > 0.)
		{
			SetLifeSpan(Collider->RemainingRange / Speed);
		}
		else
		{
			Destroy();
		}
	}
}

const FOrthogonalPlanEffect* FOrthogonalFlight::FCursor::Consume(TConstArrayView<FOrthogonalPlanEffect> Sources)
{
	if (!Sources.IsValidIndex(Index)) return nullptr;
	const auto& Source = Sources[Index];
	if (++Used == Source.Effect.Count)
	{
		++Index;
		Used = 0;
	}
	return &Source;
}

void AOrthogonalBolt::StartFlight(double Range)
{
	// Hostile bolts retain ProjectileMovement. A player branch has a single distance integrator.
	Movement->Deactivate();
	Collider->RemainingRange = Range;
	Collider->IgnoreActorWhenMoving(GetOwner(), true);
	SetActorTickEnabled(true);
}

void AOrthogonalBolt::Launch(const FOrthogonalAttack& InAttack, const FVector& Destination,
	TSharedPtr<const FOrthogonalAttackPlan> Plan, uint32 Revision)
{
	Flight.Plan = MoveTemp(Plan);
	Flight.Revision = Revision;
	if (Flight.Plan) Flight.HitUses.SetNumZeroed(Flight.Plan->OnProjectileHit.Num());
	Attack = InAttack;
	Attack.Plan = Flight.Plan;
	Attack.Direction = GetActorForwardVector().GetSafeNormal2D();
	Attack.KnockbackDistance = 24.f;
	StartFlight(FullRange);
	AdvanceDistance(FVector::Dist2D(Destination, GetActorLocation()));
}

void AOrthogonalBolt::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// A fork registered in the engine's newly spawned tick group starts next simulation frame.
	if (GetWorld()->GetTimeSeconds() > SpawnTime) AdvanceDistance(Movement->InitialSpeed * DeltaSeconds);
}

void AOrthogonalBolt::AdvanceDistance(double Distance)
{
	while (Distance > UE_SMALL_NUMBER && EndReason == EOrthogonalBoltEnd::None && IsValid(this))
	{
		Collider->RefreshContacts();
		const double Step = FMath::Min(Distance, Collider->RemainingRange);
		const FVector Start = GetActorLocation();
		FHitResult Contact;
		SetActorLocation(Start + Attack.Direction * Step, true, &Contact);
		if (!IsValid(this)) return;
		const double Travelled = Contact.bBlockingHit ? FMath::Min(Step, FVector::Dist2D(Start, GetActorLocation())) : Step;
		Distance -= Travelled;
		Collider->RemainingRange -= Travelled;
		const bool bAtLimit = Collider->RemainingRange <= UE_KINDA_SMALL_NUMBER;
		if (!Contact.bBlockingHit)
		{
			if (bAtLimit) Finish(EOrthogonalBoltEnd::Range, nullptr);
			return;
		}

		Collider->RefreshContacts();
		auto* Shape = Cast<UOrthogonalHurtboxComponent>(Contact.GetComponent());
		if (!Shape)
		{
			Collider->LastTarget.Reset();
			if (bAtLimit || Contact.bStartPenetrating || !TryRicochet(Contact.ImpactNormal))
			{
				Finish(bAtLimit ? EOrthogonalBoltEnd::Range : EOrthogonalBoltEnd::Wall, &Contact);
				return;
			}
			UGameplayStatics::PlaySound2D(this, SparkSound, .12f, 1.2f);
			continue;
		}

		AActor* Target = Shape->GetOwner();
		const TObjectKey<AActor> Key(Target);
		if (!ensureMsgf(!Collider->Excludes(Target), TEXT("Repeated contact without an exit")))
		{
			Finish(EOrthogonalBoltEnd::Failed, nullptr);
			return;
		}
		Collider->Contacts.Add(Shape);
		auto* ASC = Cast<UOrthogonalAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target));
		const auto Result = ASC ? ASC->ReceiveHit(Attack, Contact) : FOrthogonalHitResult();
		if (!IsValid(this)) return;
		if (Result.Status == EOrthogonalHitStatus::InvalidTarget)
		{
			if (bAtLimit) Finish(EOrthogonalBoltEnd::Range, nullptr);
			continue;
		}
		if (Result.Status != EOrthogonalHitStatus::Accepted)
		{
			Finish(Result.Status == EOrthogonalHitStatus::Protected ? EOrthogonalBoltEnd::Protected : EOrthogonalBoltEnd::Failed, &Contact);
			return;
		}

		Collider->LastTarget = Target;
		if (Flight.Plan && !Flight.Plan->Ricochets.IsEmpty()) Flight.HitActors.AddUnique(Key);
		const bool bPierce = !bAtLimit && Flight.Plan && Flight.Pierce.Consume(Flight.Plan->Pierces);
		const bool bBounce = !bAtLimit && !bPierce && TryRicochet(FVector::ZeroVector);
		OrthogonalItemDebug::Record(*this, Result, bPierce, bBounce);
		if (Flight.Plan && !Flight.Plan->OnProjectileHit.IsEmpty()) DispatchHit(Result.Hit, Key, Contact.ImpactPoint);
		if (!IsValid(this)) return;
		if (!bPierce && !bBounce)
		{
			Finish(bAtLimit ? EOrthogonalBoltEnd::Range : EOrthogonalBoltEnd::Target, &Contact);
			return;
		}
		UGameplayStatics::PlaySound2D(this, SparkSound, .12f, 1.08f);
	}
}

void AOrthogonalBolt::Finish(EOrthogonalBoltEnd Reason, const FHitResult* Hit)
{
	EndReason = Reason;
	SetActorTickEnabled(false);
	Collider->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Hit) ShowImpact(*Hit);
	if (Reason != EOrthogonalBoltEnd::Failed) OnEnded.Broadcast(Attack, Reason);
	if (!Hit && IsValid(this)) Destroy();
}

void AOrthogonalBolt::ShowImpact(const FHitResult& Hit)
{
	Tail->SetVisibility(false);
	// The swept sphere stops one radius short. Center the flash on the surface even at a grazing angle.
	Core->SetWorldLocationAndRotation(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
	Core->SetRelativeScale3D(FVector(.1f, .51f, .51f));
	UGameplayStatics::PlaySound2D(this, SparkSound, .16f, FMath::FRandRange(.94f, 1.06f));
	SetLifeSpan(.055f);
}

void AOrthogonalBolt::Impact(const FHitResult& Hit)
{
	if (!IsValid(this) || !IsHostile() || IsActorBeingDestroyed() || !Collider->IsQueryCollisionEnabled())
	{
		return;
	}
	Collider->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShowImpact(Hit);

	// A lethal hit may synchronously clear the room's projectiles. Dispatch last.
	const auto* Hurtbox = Cast<UOrthogonalHurtboxComponent>(Hit.GetComponent());
	if (Hurtbox && Hurtbox->GetRole() == EOrthogonalHurtboxRole::Player)
	{
		if (auto* Target = Cast<UOrthogonalAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Hit.GetActor())))
		{
			Target->ReceiveHit(Attack, Hit);
		}
	}
}
