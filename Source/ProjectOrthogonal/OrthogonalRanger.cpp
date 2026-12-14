#include "OrthogonalRanger.h"

#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalCombatRoom.h"
#include "OrthogonalHitDetection.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

UOrthogonalRangerData::UOrthogonalRangerData()
{
	StartingHealth = 45.f;
	MoveSpeed = 165.f;
	StrikeRadius = 830.f;
	WindupTime = .95f;
	RecoveryTime = 1.75f;
}

AOrthogonalRanger::AOrthogonalRanger()
	: Super(true)
{
	AimLine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AimLine"));
	AimLine->SetupAttachment(RootComponent);
	AimLine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AimLine->SetCanEverAffectNavigation(false);
	AimLine->SetGenerateOverlapEvents(false);
	AimLine->SetCastShadow(false);
	AimLine->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Aim(TEXT("/Game/Prototype/Materials/M_RangerAim"));
	static ConstructorHelpers::FObjectFinder<USoundBase> CastFX(TEXT("/Game/Prototype/Audio/S_RangerCast"));
	AimLine->SetStaticMesh(Plane.Object);
	AimLine->SetMaterial(0, Aim.Object);
	CastSound = CastFX.Object;
}

void AOrthogonalRanger::BeginPlay()
{
	if (!Data)
	{
		Data = GetDefault<UOrthogonalRangerData>();
	}
	Super::BeginPlay();
	AimMaterial = AimLine->CreateDynamicMaterialInstance(0);
	// Offset the initial draw as well as subsequent attacks in mixed waves.
	if (RecoveryDelay > 0.f)
	{
		Phase = EPhase::Recover;
		TimeLeft = RecoveryDelay;
	}
}

const UOrthogonalRangerData& AOrthogonalRanger::Tuning() const
{
	return *CastChecked<UOrthogonalRangerData>(Data.Get());
}

FVector AOrthogonalRanger::ShotOrigin() const
{
	return GetActorLocation() + FVector(0, 0, 51);
}

float AOrthogonalRanger::ClearDistance(const FVector& Direction, float Range) const
{
	const FVector Start = ShotOrigin();
	const FVector Delta = Direction * Range;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RangerAim), false, this);
	Params.AddIgnoredActor(Target.Get());
	FHitResult Hit;
	// Ignore allies and the moving player, but clip the warning at the same cover as the shot.
	if (UOrthogonalHurtboxComponent::Sweep(*GetWorld(), Start, Delta, AOrthogonalBolt::HostileRadius,
		EOrthogonalHurtboxRole::Enemy, Params, Hit))
	{
		Range = Hit.Distance;
	}
	if (GetWorld()->SweepSingleByObjectType(Hit, Start, Start + Direction * Range, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(AOrthogonalBolt::HostileRadius), Params))
	{
		Range = Hit.Distance;
	}
	return Range;
}

void AOrthogonalRanger::Engage(const FVector& Direction, float Distance, const FCrowd& Crowd, float Step)
{
	const UOrthogonalRangerData& Config = Tuning();
	const FVector Side(-Direction.Y, Direction.X, 0.);
	const float Reach = FMath::Min(Config.StrikeRadius, Config.BoltRange);
	if (Distance > Reach)
	{
		MoveAlongFloor((Direction + Side * Crowd.SideStep).GetSafeNormal() * Step);
		return;
	}
	if (ClearDistance(Direction, Distance) < Distance - .1f)
	{
		MoveAlongFloor((Side * PreferredSide + Direction * .35f).GetSafeNormal() * Step);
		return;
	}

	ShotDirection = Direction;
	bLocked = false;
	StartWindup();
	AimMaterial->SetScalarParameterValue(TEXT("Locked"), 0.f);
	UpdateAim();
}

void AOrthogonalRanger::Reposition(const FVector& Direction, float Distance, float Step)
{
	SetActorRotation(Direction.Rotation());
	const float Gap = Distance - Tuning().PreferredDistance;
	if (FMath::Abs(Gap) > 35.f)
	{
		MoveAlongFloor(Direction * FMath::Clamp(Gap, -Step, Step));
	}
}

void AOrthogonalRanger::UpdateAim()
{
	const UOrthogonalRangerData& Config = Tuning();
	if (!bLocked)
	{
		if (TimeLeft <= Config.LockedSeconds)
		{
			// Freeze the last advertised direction, including when crossing the lock on a long frame.
			bLocked = true;
			AimMaterial->SetScalarParameterValue(TEXT("Locked"), 1.f);
		}
		else
		{
			ShotDirection = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, ShotDirection);
			SetActorRotation(ShotDirection.Rotation());
		}
	}

	constexpr float Start = 40.f;
	const float End = ClearDistance(ShotDirection, Config.BoltRange);
	AimLine->SetVisibility(End > Start);
	AimLine->SetRelativeLocation(FVector((Start + End) * .5f, 0, 51));
	AimLine->SetRelativeScale3D(FVector(FMath::Max(0.f, End - Start) / 100.f, .105f, 1));
}

void AOrthogonalRanger::HideWarning()
{
	AimLine->SetVisibility(false);
}

void AOrthogonalRanger::Strike()
{
	HideWarning();
	const UOrthogonalRangerData& Config = Tuning();
	const FVector Origin = ShotOrigin();
	FActorSpawnParameters Spawn;
	Spawn.Owner = this;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Bolt = GetWorld()->SpawnActor<AOrthogonalBolt>(Origin, ShotDirection.Rotation(), Spawn);
	FOrthogonalAttack Attack = CastChecked<UOrthogonalAbilitySystemComponent>(GetAbilitySystemComponent())->CaptureAttack(*Bolt);
	Attack.KnockbackDistance = 28.f;
	if (auto* Room = Cast<AOrthogonalCombatRoom>(GetOwner()))
	{
		Room->RegisterHostileBolt(*Bolt);
	}
	UGameplayStatics::PlaySound2D(this, CastSound, .42f);
	Bolt->LaunchHostile(Attack, Origin + ShotDirection * 45.f, Config.BoltSpeed, Config.BoltRange);
}
