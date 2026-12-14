#include "OrthogonalRanger.h"

#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalCombatRoom.h"
#include "OrthogonalHitDetection.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

UOrthogonalRangerData::UOrthogonalRangerData()
{
	StartingHealth = 45.f;
	MoveSpeed = 165.f;
	StrikeRadius = 830.f;
	// Keep the full shot interval after firing so the first shot needs no windup.
	RecoveryTime = 2.7f;
}

AOrthogonalRanger::AOrthogonalRanger()
	: Super(true)
{
	static ConstructorHelpers::FObjectFinder<USoundBase> CastFX(TEXT("/Game/Prototype/Audio/S_RangerCast"));
	CastSound = CastFX.Object;
}

void AOrthogonalRanger::BeginPlay()
{
	if (!Data)
	{
		Data = GetDefault<UOrthogonalRangerData>();
	}
	Super::BeginPlay();
	// Stagger the first volley when multiple rangers spawn together.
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

bool AOrthogonalRanger::HasClearShot(const FVector& Origin, const FVector& Delta) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RangerSight), false, this);
	Params.AddIgnoredActor(Target.Get());
	FHitResult Hit;
	// Match the bolt's radius and cover rules. Allies do not block enemy shots.
	return !UOrthogonalHurtboxComponent::Sweep(*GetWorld(), Origin, Delta, AOrthogonalBolt::HostileRadius,
		EOrthogonalHurtboxRole::Enemy, Params, Hit)
		&& !GetWorld()->SweepTestByObjectType(Origin, Origin + Delta, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(AOrthogonalBolt::HostileRadius), Params);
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
	const FVector Origin = GetActorLocation() + FVector(0, 0, 51);
	if (!HasClearShot(Origin, Direction * Distance))
	{
		MoveAlongFloor((Side * PreferredSide + Direction * .35f).GetSafeNormal() * Step);
		return;
	}

	StartRecovery();
	FActorSpawnParameters Spawn;
	Spawn.Owner = this;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Bolt = GetWorld()->SpawnActor<AOrthogonalBolt>(Origin, Direction.Rotation(), Spawn);
	FOrthogonalAttack Attack = CastChecked<UOrthogonalAbilitySystemComponent>(GetAbilitySystemComponent())->CaptureAttack(*Bolt);
	Attack.KnockbackDistance = 28.f;
	if (auto* Room = Cast<AOrthogonalCombatRoom>(GetOwner()))
	{
		Room->RegisterHostileBolt(*Bolt);
	}
	UGameplayStatics::PlaySound2D(this, CastSound, .42f);
	Bolt->LaunchHostile(Attack, Origin + Direction * 45.f, Config.BoltSpeed, Config.BoltRange);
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
