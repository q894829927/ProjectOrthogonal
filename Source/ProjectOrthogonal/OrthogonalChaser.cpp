#include "OrthogonalChaser.h"

#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalCharacter.h"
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
	WarningRing = CreateDefaultSubobject<UOrthogonalGroundRing>(TEXT("WarningRing"));
	WarningRing->SetupAttachment(Body);
	WarningRing->SetRelativeLocation(FVector(0, 0, -94));

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(Body);
	Eye = FOrthogonalChaserVisual::Build(*this, VisualRoot);
	EyeMaterial = Eye->GetMaterial(0);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> White(TEXT("/Game/Prototype/Materials/M_Core"));
	FlashMaterial = White.Object;
}

UAbilitySystemComponent* AOrthogonalChaser::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AOrthogonalChaser::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystem->InitializeCombatant(StartingHealth, AttackPower);
	WarningRing->Configure(StrikeRadius, false);
	AbilitySystem->OnDamageReceived.AddWeakLambda(this, [this](const FOrthogonalHit&)
	{
		Eye->SetMaterial(0, FlashMaterial);
		FlashUntil = GetWorld()->GetTimeSeconds() + .075;
	});
	AbilitySystem->OnDeath.AddWeakLambda(this, [this](const FOrthogonalHit&) { OnDefeated(); });
	SetTarget(Cast<AOrthogonalCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)));
}

void AOrthogonalChaser::EndPlay(const EEndPlayReason::Type Reason)
{
	SetPassThrough(false);
	Super::EndPlay(Reason);
}

void AOrthogonalChaser::SetTarget(AOrthogonalCharacter* Player)
{
	SetPassThrough(false);
	Target = Player;
	Phase = EPhase::Pursue;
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
	if (Offset.SizeSquared2D() > FMath::Square(StrikeRadius) || !CanReachPlayer())
	{
		return;
	}

	const FVector Normal = -Offset.GetSafeNormal2D();
	const FVector Point = Player->GetActorLocation() + Normal * Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FHitResult Hit(Player, Player->GetCapsuleComponent(), Point, Normal);
	Player->GetCombat()->ReceiveHit(AbilitySystem->CaptureAttack(*this), Hit);
	SetPassThrough(Player->GetCombat()->IsProtected());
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
	if (FVector::DotProduct(Tangent, Delta) < -UE_KINDA_SMALL_NUMBER)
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
		Phase = EPhase::Pursue;
		SetPassThrough(false);
		return;
	}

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
			Phase = EPhase::Recover;
			TimeLeft = RecoveryTime;
			Strike();
		}
		return;
	}

	// A small enemy gives ground to deliberate forward movement.
	const float Pressure = FVector::DotProduct(Player->GetLastMovementInputVector(), -Direction);
	if (!bPassingThrough && Distance < Separation + 4.f && Pressure > 0.f)
	{
		MoveAlongFloor(-Direction * (Pressure * MoveSpeed * DeltaSeconds));
	}
	if (Phase == EPhase::Recover)
	{
		TimeLeft -= DeltaSeconds;
		if (TimeLeft <= 0.f)
		{
			Phase = EPhase::Pursue;
		}
		return;
	}

	SetActorRotation(Direction.Rotation());
	const float StartRange = StrikeRadius * .78f;
	if (Distance <= StartRange && CanReachPlayer())
	{
		Phase = EPhase::Windup;
		TimeLeft = WindupTime;
	}
	else if (!bSeparating)
	{
		MoveAlongFloor(Direction * FMath::Min(Distance, MoveSpeed * DeltaSeconds));
	}
}

void AOrthogonalChaser::OnDefeated()
{
	SetPassThrough(false);
	Phase = EPhase::Pursue;
	SetActorEnableCollision(false);
	WarningRing->SetVisibility(false);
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
	const float Charge = IsWindingUp() ? 1.f - TimeLeft / WindupTime : 0.f;
	const float Flash = Phase == EPhase::Recover ? FMath::Max(0.f, 1.f - (RecoveryTime - TimeLeft) / .16f) : 0.f;
	if (IsWindingUp() || Flash > 0.f)
	{
		WarningRing->ShowStrike(Charge, Flash);
	}
	else
	{
		WarningRing->SetVisibility(false);
	}
	VisualRoot->SetRelativeLocation(FVector(0, 0, 51 + 3 * FMath::Sin(Now * 5.) + 7 * Charge));
	Eye->SetRelativeScale3D(FVector(.36, .38, .21) * (1.f + .4f * Charge));
}
