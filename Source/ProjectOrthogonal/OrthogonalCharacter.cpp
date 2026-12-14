#include "OrthogonalCharacter.h"

#include "OrthogonalBolt.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalGroundRing.h"
#include "OrthogonalHitDetection.h"
#include "OrthogonalInventoryComponent.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

AOrthogonalCharacter::AOrthogonalCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	AbilitySystem = CreateDefaultSubobject<UOrthogonalAbilitySystemComponent>(TEXT("AbilitySystem"));
	Inventory = CreateDefaultSubobject<UOrthogonalInventoryComponent>(TEXT("Inventory"));
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(40.f, 96.f);
	auto* Hurtbox = CreateDefaultSubobject<UOrthogonalHurtboxComponent>(TEXT("Hurtbox"));
	Hurtbox->SetupAttachment(RootComponent);
	Hurtbox->SetRole(EOrthogonalHurtboxRole::Player);
	Hurtbox->SetRelativeLocation(FVector(0, 0, 49));
	Hurtbox->InitBoxExtent(FVector(38, 30, 10));
	ProtectionRing = CreateDefaultSubobject<UOrthogonalGroundRing>(TEXT("ProtectionRing"));
	ProtectionRing->SetupAttachment(RootComponent);
	ProtectionRing->SetRelativeLocation(FVector(0, 0, -96));
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->MaxWalkSpeed = 480.f;
	Movement->MaxAcceleration = 5500.f;
	Movement->BrakingDecelerationWalking = 5800.f;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Manny(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
	GetMesh()->SetSkeletalMeshAsset(Manny.Object);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -96), FRotator(0, -90, 0));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FClassFinder<UAnimInstance> AnimBP(TEXT("/Game/Player/ABP_Manny"));
	GetMesh()->SetAnimInstanceClass(AnimBP.Class);

	FocusOrb = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FocusOrb"));
	FocusOrb->SetupAttachment(RootComponent);
	FocusOrb->SetRelativeLocation(FVector(54, 0, 49));
	FocusOrb->SetRelativeScale3D(FVector(.13));
	FocusOrb->SetCastShadow(false);
	FocusOrb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/Prototype/Materials/M_Arc"));
	FocusOrb->SetStaticMesh(Sphere.Object);
	FocusOrb->SetMaterial(0, Glow.Object);
	BoltClass = AOrthogonalBolt::StaticClass();

	static ConstructorHelpers::FObjectFinder<USoundBase> Pulse(TEXT("/Game/Prototype/Audio/S_Pulse"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Impact(TEXT("/Game/Prototype/Audio/S_PlayerImpact"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flash(TEXT("/Game/Prototype/Materials/M_HitFlash"));
	ImpactSound = Impact.Object;
	HitFlash = Flash.Object;
	static ConstructorHelpers::FObjectFinder<UInputMappingContext> Mapping(TEXT("/Game/Input/IMC_Player"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveKey(TEXT("/Game/Input/IA_Move"));
	static ConstructorHelpers::FObjectFinder<UInputAction> FireKey(TEXT("/Game/Input/IA_Fire"));
	static ConstructorHelpers::FObjectFinder<UInputAction> RetryKey(TEXT("/Game/Input/IA_Retry"));
	PulseSound = Pulse.Object;
	PlayerMapping = Mapping.Object;
	MoveAction = MoveKey.Object;
	FireAction = FireKey.Object;
	RetryAction = RetryKey.Object;
}

UAbilitySystemComponent* AOrthogonalCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AOrthogonalCharacter::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystem->InitializeCombatant(100.f, BaseAttackPower, HitProtectionSeconds);
	ProtectionRing->Configure(52.f, true);
	AbilitySystem->OnDamageReceived.AddUObject(this, &AOrthogonalCharacter::ReactToDamage);
	AbilitySystem->OnDeath.AddWeakLambda(this, [this](const FOrthogonalHit&) { HandleDeath(); });
}

void AOrthogonalCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	APlayerController* Player = CastChecked<APlayerController>(GetController());
	auto* Inputs = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer());
	Inputs->AddMappingContext(PlayerMapping, 0);

	auto* Enhanced = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);
	Enhanced->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AOrthogonalCharacter::Move);
	Enhanced->BindAction(FireAction, ETriggerEvent::Started, this, &AOrthogonalCharacter::SetFiring);
	Enhanced->BindAction(FireAction, ETriggerEvent::Completed, this, &AOrthogonalCharacter::SetFiring);
	Enhanced->BindAction(FireAction, ETriggerEvent::Canceled, this, &AOrthogonalCharacter::SetFiring);
	Enhanced->BindAction(RetryAction, ETriggerEvent::Started, this, &AOrthogonalCharacter::Retry);

	Player->DefaultMouseCursor = EMouseCursor::None;
	Player->CurrentMouseCursor = EMouseCursor::None;
	Player->SetShowMouseCursor(true);
	Player->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false)
		.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}

void AOrthogonalCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& View)
{
	// Keep the full practice room in frame on both wide and narrow viewports.
	constexpr float Distance = 3800.f;
	float Aspect = 16.f / 9.f;
	if (const auto* Player = Cast<APlayerController>(GetController()))
	{
		int32 Width, Height;
		Player->GetViewportSize(Width, Height);
		if (Height > 0 && Width > 0)
		{
			Aspect = float(Width) / Height;
		}
	}
	View.Rotation = FRotator(-54, 0, 0);
	View.Location = FVector(-55, 0, 0) - View.Rotation.Vector() * Distance;
	View.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
	View.bConstrainAspectRatio = false;
	View.FOV = FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Max(1235.f, 715.f * Aspect) / Distance));
	View.PostProcessBlendWeight = 1.f;
	auto& Post = View.PostProcessSettings;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = AEM_Manual;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = 0.f;
	Post.bOverride_MotionBlurAmount = true;
	Post.MotionBlurAmount = 0.f;
}

void AOrthogonalCharacter::Move(const FInputActionValue& Value)
{
	if (AbilitySystem->IsDead())
	{
		return;
	}
	const FVector2D Input = Value.Get<FVector2D>();
	AddMovementInput(FVector(Input.Y, Input.X, 0).GetClampedToMaxSize(1.0));
}

void AOrthogonalCharacter::SetFiring(const FInputActionValue& Value)
{
	bFiring = !AbilitySystem->IsDead() && Value.Get<bool>();
}

void AOrthogonalCharacter::ReactToDamage(const FOrthogonalHit& Hit)
{
	Knockback.Start(Hit);
	GetMesh()->SetOverlayMaterial(HitFlash);
	FlashUntil = GetWorld()->GetTimeSeconds() + .1;
	UGameplayStatics::PlaySound2D(this, ImpactSound, .6f);
}

void AOrthogonalCharacter::HandleDeath()
{
	StopFiring();
	GetCharacterMovement()->DisableMovement();
	FocusOrb->SetVisibility(false);
	ProtectionRing->SetVisibility(false);
	// End the attempt without losing the camera or the retry input.
	ClearOwnedBolts();
}

void AOrthogonalCharacter::ClearOwnedBolts()
{
	for (TActorIterator<AOrthogonalBolt> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this)
		{
			It->Destroy();
		}
	}
}

void AOrthogonalCharacter::Retry()
{
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void AOrthogonalCharacter::AimAtCursor(APlayerController& Player)
{
	FVector Eye, Ray;
	if (!Player.DeprojectMousePositionToWorld(Eye, Ray) || Ray.Z >= -UE_SMALL_NUMBER)
	{
		return;
	}

	// The reticle and bolt share a height plane. Floor geometry never bends the shot.
	const double PlaneZ = FocusOrb->GetComponentLocation().Z;
	const FVector Aim = Eye + Ray * ((PlaneZ - Eye.Z) / Ray.Z) - GetActorLocation();
	if (Aim.SizeSquared2D() > FMath::Square(5.0))
	{
		SetActorRotation(FRotator(0, Aim.Rotation().Yaw, 0));
	}
}

void AOrthogonalCharacter::Shoot()
{
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Origin = GetActorLocation() + FVector::UpVector * FocusOrb->GetRelativeLocation().Z;
	const auto Plan = Inventory->CapturePlan();
	const auto Base = AbilitySystem->CaptureAttack(*this);
	const uint32 Revision = Inventory->GetRevision();
	const double LaunchDistance = FocusOrb->GetRelativeLocation().Size2D();
	const FRotator Aim = GetActorRotation();
	for (int32 Index = 0; Index < Plan->ProjectileCount; ++Index)
	{
		// A point-blank hit can alter the inventory or end the attempt synchronously.
		if (AbilitySystem->IsDead() || IsActorBeingDestroyed()) break;
		const FRotator Heading(0., Aim.Yaw + Plan->YawOffset(Index), 0.);
		if (auto* Bolt = GetWorld()->SpawnActor<AOrthogonalBolt>(BoltClass, Origin, Heading, Params))
		{
			auto Shot = Base.MakeProjectile(*Bolt, Plan->DamageMultiplier);
			Shot.SourceItemId = Plan->DistributionItem;
			Shot.EffectKey = Plan->DistributionKey;
			Bolt->Launch(Shot, Origin + Heading.Vector() * LaunchDistance, Plan, Revision);
		}
	}
	UGameplayStatics::PlaySound2D(this, PulseSound, .34f, FMath::FRandRange(.96f, 1.04f));
}

void AOrthogonalCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ProtectionRing->SetVisibility(AbilitySystem->IsProtected());
	if (FlashUntil > 0. && GetWorld()->GetTimeSeconds() >= FlashUntil)
	{
		GetMesh()->SetOverlayMaterial(nullptr);
		FlashUntil = 0.;
	}
	if (AbilitySystem->IsDead())
	{
		return;
	}
	Knockback.Advance(*this, DeltaSeconds);
	if (auto* Player = Cast<APlayerController>(GetController()))
	{
		AimAtCursor(*Player);
	}
	TimeUntilShot -= DeltaSeconds;
	if (bFiring && TimeUntilShot <= 0.f)
	{
		Shoot();
		TimeUntilShot = FMath::Max(0.f, TimeUntilShot + ShotInterval);
	}
	else if (!bFiring)
	{
		TimeUntilShot = FMath::Max(TimeUntilShot, 0.f);
	}
	FocusOrb->SetRelativeScale3D(FVector(.13f + .10f * FMath::Clamp(TimeUntilShot / ShotInterval, 0.f, 1.f)));
}
