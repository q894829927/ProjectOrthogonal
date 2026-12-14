#include "OrthogonalBolt.h"

#include "OrthogonalHitDetection.h"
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
	InitialLifeSpan = 1.5f;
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
	Launch(InAttack, Destination);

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

void AOrthogonalBolt::Launch(const FOrthogonalAttack& InAttack, const FVector& Destination)
{
	Attack = InAttack;
	Attack.Direction = Movement->Velocity.GetSafeNormal2D();
	if (!IsHostile())
	{
		Attack.KnockbackDistance = 24.f;
	}
	// Sweep from inside the capsule so a wall between the player and the hands still blocks the shot.
	Collider->IgnoreActorWhenMoving(GetOwner(), true);
	FHitResult Hit;
	SetActorLocation(Destination, true, &Hit);
	if (Hit.bBlockingHit)
	{
		Movement->StopSimulating(Hit);
	}
}

void AOrthogonalBolt::Impact(const FHitResult& Hit)
{
	if (!IsValid(this) || IsActorBeingDestroyed() || !Collider->IsQueryCollisionEnabled())
	{
		return;
	}
	Collider->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Tail->SetVisibility(false);
	// The swept sphere stops one radius short. Center the flash on the surface even at a grazing angle.
	Core->SetWorldLocationAndRotation(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
	Core->SetRelativeScale3D(FVector(.1f, .51f, .51f));
	UGameplayStatics::PlaySound2D(this, SparkSound, .16f, FMath::FRandRange(.94f, 1.06f));
	SetLifeSpan(.055f);

	// A lethal hit may synchronously clear the room's projectiles. Dispatch last.
	const auto* Hurtbox = Cast<UOrthogonalHurtboxComponent>(Hit.GetComponent());
	if (Hurtbox && (!IsHostile() || Hurtbox->GetRole() == EOrthogonalHurtboxRole::Player))
	{
		if (auto* Target = Cast<UOrthogonalAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Hit.GetActor())))
		{
			Target->ReceiveHit(Attack, Hit);
		}
	}
}
