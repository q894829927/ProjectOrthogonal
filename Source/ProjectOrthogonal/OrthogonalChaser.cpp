#include "OrthogonalChaser.h"

#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalChaserData.h"
#include "OrthogonalChaserVisual.h"
#include "OrthogonalGroundRing.h"
#include "OrthogonalHitDetection.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float DefeatDuration = .18f;
}

AOrthogonalChaser::AOrthogonalChaser()
	: AOrthogonalChaser(false)
{
}

AOrthogonalChaser::AOrthogonalChaser(bool bRanged)
	: bRangedEnemy(bRanged)
{
	PrimaryActorTick.bCanEverTick = true;
	AbilitySystem = CreateDefaultSubobject<UOrthogonalAbilitySystemComponent>(TEXT("AbilitySystem"));
	Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->InitCapsuleSize(44.f, 86.f);
	Body->SetCollisionProfileName(TEXT("Pawn"));
	Body->SetGenerateOverlapEvents(false);
	Body->CanCharacterStepUpOn = ECB_No;

	auto* Hurtbox = CreateDefaultSubobject<UOrthogonalHurtboxComponent>(TEXT("Hurtbox"));
	Hurtbox->SetupAttachment(Body);
	Hurtbox->SetRelativeLocation(FVector(0, 0, 51));
	Hurtbox->InitBoxExtent(FVector(56, 50, 10));
	if (!bRanged)
	{
		WarningRing = CreateDefaultSubobject<UOrthogonalGroundRing>(TEXT("WarningRing"));
		WarningRing->SetupAttachment(Body);
		WarningRing->SetRelativeLocation(FVector(0, 0, -94));
	}

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(Body);
	Eye = bRanged ? FOrthogonalChaserVisual::BuildRanger(*this, VisualRoot)
		: FOrthogonalChaserVisual::Build(*this, VisualRoot);
	BaseEyeScale = Eye->GetRelativeScale3D();
	EyeMaterial = Eye->GetMaterial(0);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> White(TEXT("/Game/Prototype/Materials/M_Core"));
	FlashMaterial = White.Object;
}

UAbilitySystemComponent* AOrthogonalChaser::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AOrthogonalChaser::Configure(UOrthogonalChaserData* InData, int32 SpawnIndex)
{
	Data = InData;
	PreferredSide = SpawnIndex % 2 == 0 ? 1.f : -1.f;
	RecoveryDelay = bRangedEnemy ? .32f * (SpawnIndex % 3) : .04f * (SpawnIndex % 4);
}

void AOrthogonalChaser::BeginPlay()
{
	Super::BeginPlay();
	if (!Data)
	{
		Data = GetDefault<UOrthogonalChaserData>();
	}
	AbilitySystem->InitializeCombatant(Data->StartingHealth, Data->AttackPower);
	if (WarningRing)
	{
		WarningRing->Configure(Data->StrikeRadius, false);
	}
	AbilitySystem->OnDamageReceived.AddWeakLambda(this, [this](const FOrthogonalHit& Hit)
	{
		Knockback.Start(Hit);
		Eye->SetMaterial(0, FlashMaterial);
		FlashUntil = GetWorld()->GetTimeSeconds() + .075;
	});
	AbilitySystem->OnDeath.AddWeakLambda(this, [this](const FOrthogonalHit&) { OnDefeated(); });
	SetTarget(Cast<AOrthogonalCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)));
}

void AOrthogonalChaser::EndPlay(const EEndPlayReason::Type Reason)
{
	SetTarget(nullptr);
	Super::EndPlay(Reason);
}

void AOrthogonalChaser::SetTarget(AOrthogonalCharacter* Player)
{
	if (Target.Get() == Player)
	{
		return;
	}
	SetPassThrough(false);
	if (AOrthogonalCharacter* Previous = Target.Get())
	{
		Previous->GetCombat()->OnDamageReceived.Remove(TargetDamageHandle);
	}
	Target = Player;
	Phase = EPhase::Pursue;
	HideWarning();
	if (Player)
	{
		// Grant the escape immediately, including for chasers that already ticked this frame.
		TargetDamageHandle = Player->GetCombat()->OnDamageReceived.AddWeakLambda(this, [this](const FOrthogonalHit&)
		{
			SetPassThrough(Target->GetCombat()->IsProtected());
		});
		SetPassThrough(Player->GetCombat()->IsProtected());
	}
}

void AOrthogonalChaser::SetPassThrough(bool bEnabled)
{
	if (bEnabled == bPassingThrough)
	{
		return;
	}
	if (AOrthogonalCharacter* Player = Target.Get())
	{
		// Ignore just this pair. Walls and other Pawn objects (including targets) still block.
		Player->GetCapsuleComponent()->IgnoreActorWhenMoving(this, bEnabled);
		Body->IgnoreActorWhenMoving(Player, bEnabled);
	}
	bPassingThrough = bEnabled;
}

AOrthogonalChaser::FCrowd AOrthogonalChaser::ReadCrowd(const FVector& Direction, bool bInRange)
{
	// At melee range also see attackers on the far side of the player.
	const float Diameter = Body->GetScaledCapsuleRadius() * 2.f;
	const float Spacing = Diameter * 1.8f;
	const float Radius = bInRange ? FMath::Max(Spacing, Data->StrikeRadius * 2.f) : Spacing;
	Neighbors.Reset();
	GetWorld()->OverlapMultiByObjectType(Neighbors, GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius),
		FCollisionQueryParams(SCENE_QUERY_STAT(ChaserCrowd), false, this));

	FCrowd Crowd;
	const FVector Right(-Direction.Y, Direction.X, 0.);
	int32 Warnings = 0;
	for (const FOverlapResult& Overlap : Neighbors)
	{
		const auto* Other = Cast<AOrthogonalChaser>(Overlap.GetActor());
		if (!Other)
		{
			continue;
		}
		if (bInRange && !Other->bRangedEnemy && Other->Target == Target && Other->IsWindingUp())
		{
			// Leave at least half a warning between starts. Never shorten the warning itself.
			++Warnings;
			if (Warnings >= 2 || Other->TimeLeft > Other->Data->WindupTime * .5f)
			{
				Crowd.bCanWindUp = false;
			}
		}

		const FVector Offset = Other->GetActorLocation() - GetActorLocation();
		const float Gap = Offset.Size2D();
		if (Gap >= Spacing)
		{
			continue;
		}
		const float Weight = FMath::Min(1.f, (Spacing - Gap) / (Spacing - Diameter));
		Crowd.PushResistance += Weight;
		// Step into the open flank. A directly trailing ally must not steer the leader.
		if (FVector::DotProduct(Offset, Direction) > -Diameter * .5f)
		{
			const double Lateral = FVector::DotProduct(Offset, Right);
			const float Turn = FMath::Abs(Lateral) < 3. ? PreferredSide : -FMath::Sign(Lateral);
			Crowd.SideStep += Weight * Turn;
		}
	}
	Crowd.SideStep = FMath::Clamp(Crowd.SideStep, -1.f, 1.f);
	return Crowd;
}

bool AOrthogonalChaser::CanReachPlayer() const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChaserStrike), false, this);
	Params.AddIgnoredActor(Target.Get());
	return !GetWorld()->LineTraceTestByChannel(GetActorLocation(), Target->GetActorLocation(), ECC_Pawn, Params);
}

void AOrthogonalChaser::Strike()
{
	AOrthogonalCharacter* Player = Target.Get();
	const FVector Offset = Player->GetActorLocation() - GetActorLocation();
	if (Offset.SizeSquared2D() > FMath::Square(Data->StrikeRadius) || !CanReachPlayer())
	{
		return;
	}

	const FVector Normal = -Offset.GetSafeNormal2D();
	const FVector Point = Player->GetActorLocation() + Normal * Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FHitResult Hit(Player, Player->GetCapsuleComponent(), Point, Normal);
	FOrthogonalAttack Attack = AbilitySystem->CaptureAttack(*this);
	Attack.Direction = -Normal;
	Attack.KnockbackDistance = 36.f;
	Player->GetCombat()->ReceiveHit(Attack, Hit);
}

void AOrthogonalChaser::MoveAlongFloor(const FVector& Delta)
{
	FHitResult Hit;
	AddActorWorldOffset(Delta, true, &Hit);
	if (!Hit.bBlockingHit || Hit.GetActor() == Target.Get())
	{
		return;
	}

	// The practice room has isolated round obstacles. Follow the shorter tangent;
	// a head-on approach still needs a definite side to avoid stalling.
	FVector Tangent(-Hit.Normal.Y, Hit.Normal.X, 0.);
	const double Along = FVector::DotProduct(Tangent, Delta);
	if (Along < -UE_KINDA_SMALL_NUMBER || (FMath::IsNearlyZero(Along) && PreferredSide < 0.f))
	{
		Tangent *= -1.;
	}
	const FVector Slide = Tangent * (1.f - Hit.Time) * Delta.Size();
	FHitResult Side;
	AddActorWorldOffset(Slide, true, &Side);
	if (Side.bBlockingHit && Side.Time < .01f)
	{
		AddActorWorldOffset(-Slide, true);
	}
}

void AOrthogonalChaser::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateVisuals();
	if (AbilitySystem->IsDead())
	{
		return;
	}
	AOrthogonalCharacter* Player = Target.Get();
	if (!Player || Player->GetCombat()->IsDead())
	{
		if (Phase != EPhase::Pursue)
		{
			Phase = EPhase::Pursue;
			HideWarning();
		}
		SetPassThrough(false);
		return;
	}

	const float RecoilSeconds = Knockback.Advance(*this, DeltaSeconds);
	const FVector Offset = Player->GetActorLocation() - GetActorLocation();
	const float Distance = Offset.Size2D();
	const FVector Direction = Offset.GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, GetActorForwardVector());
	const float Separation = Body->GetScaledCapsuleRadius() + Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const bool bProtected = Player->GetCombat()->IsProtected();
	const bool bSeparating = bPassingThrough && !bProtected && Distance < Separation + 1.f;
	if (bSeparating)
	{
		// Escape over several swept steps, without pausing the attack clock at a wall.
		MoveAlongFloor(-Direction * FMath::Min(Separation + 2.f - Distance, 400.f * DeltaSeconds));
	}
	SetPassThrough(bProtected || bSeparating);

	if (Phase == EPhase::Windup)
	{
		TimeLeft -= DeltaSeconds;
		if (TimeLeft <= 0.f)
		{
			StartRecovery();
			Strike();
		}
		return;
	}

	const float Pressure = FVector::DotProduct(Player->GetLastMovementInputVector(), -Direction);
	const bool bPushed = !bPassingThrough && Distance < Separation + 4.f && Pressure > 0.f;
	const bool bInRange = !bRangedEnemy && Distance <= Data->StrikeRadius * .78f;
	const FCrowd Crowd = (Phase == EPhase::Pursue || bPushed) ? ReadCrowd(Direction, bInRange) : FCrowd{};
	// Full-speed pursuit would cancel the knockback before the flash ends.
	const float Step = Data->MoveSpeed * (DeltaSeconds - .5f * RecoilSeconds);
	if (bPushed)
	{
		MoveAlongFloor(-Direction * (Pressure * Step / Crowd.PushResistance));
	}
	if (Phase == EPhase::Recover)
	{
		if (!bPushed && !bSeparating)
		{
			Reposition(Direction, Distance, Step);
		}
		TimeLeft -= DeltaSeconds;
		if (TimeLeft <= 0.f)
		{
			Phase = EPhase::Pursue;
		}
		return;
	}

	SetActorRotation(Direction.Rotation());
	Engage(Direction, Distance, Crowd, bPushed || bSeparating ? 0.f : Step);
}

void AOrthogonalChaser::StartRecovery()
{
	Phase = EPhase::Recover;
	TimeLeft = Data->RecoveryTime + RecoveryDelay;
}

void AOrthogonalChaser::Engage(const FVector& Direction, float Distance, const FCrowd& Crowd, float Step)
{
	const FVector Side = FVector(-Direction.Y, Direction.X, 0.) * Crowd.SideStep;
	if (Distance <= Data->StrikeRadius * .78f && CanReachPlayer())
	{
		if (Crowd.bCanWindUp)
		{
			Phase = EPhase::Windup;
			TimeLeft = Data->WindupTime;
			WarningRing->ShowStrike(0.f, 0.f);
		}
		else if (Step > 0.f && !Side.IsNearlyZero())
		{
			MoveAlongFloor(Side * (.5f * Step));
		}
	}
	else if (Step > 0.f)
	{
		MoveAlongFloor((Direction + Side).GetSafeNormal() * FMath::Min(Distance, Step));
	}
}

void AOrthogonalChaser::HideWarning()
{
	if (WarningRing)
	{
		WarningRing->SetVisibility(false);
	}
}

void AOrthogonalChaser::OnDefeated()
{
	SetTarget(nullptr);
	SetActorEnableCollision(false);
	SetLifeSpan(DefeatDuration);
}

void AOrthogonalChaser::UpdateVisuals()
{
	if (AbilitySystem->IsDead())
	{
		VisualRoot->SetRelativeScale3D(FVector(GetLifeSpan() / DefeatDuration));
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (FlashUntil > 0. && Now >= FlashUntil)
	{
		Eye->SetMaterial(0, EyeMaterial);
		FlashUntil = 0.;
	}
	const float Charge = IsWindingUp() ? 1.f - TimeLeft / Data->WindupTime : 0.f;
	const float Flash = Phase == EPhase::Recover ? FMath::Max(0.f, 1.f - (Data->RecoveryTime + RecoveryDelay - TimeLeft) / .16f) : 0.f;
	if (WarningRing)
	{
		if (IsWindingUp() || Flash > 0.f)
		{
			WarningRing->ShowStrike(Charge, Flash);
		}
		else
		{
			HideWarning();
		}
	}
	VisualRoot->SetRelativeLocation(FVector(0, 0, 51 + 3 * FMath::Sin(Now * 5.) + 7 * Charge));
	Eye->SetRelativeScale3D(BaseEyeScale * (1.f + .4f * Charge));
}
