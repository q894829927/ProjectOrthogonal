#include "OrthogonalTrainingTarget.h"

#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalHitDetection.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AOrthogonalTrainingTarget::AOrthogonalTrainingTarget()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Foot")));
	AbilitySystem = CreateDefaultSubobject<UOrthogonalAbilitySystemComponent>(TEXT("AbilitySystem"));

	// Keep movement clearance independent of the projected plate.
	auto* Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Body->SetRelativeLocation(FVector(0, 0, 100));
	Body->InitCapsuleSize(54.f, 100.f);
	Body->SetCollisionProfileName(TEXT("Pawn"));
	Body->SetGenerateOverlapEvents(false);

	// At the practice camera's 54-degree pitch the plate projects farther along world X.
	const FVector PlateCenter(0, 0, 147);
	auto* Hurtbox = CreateDefaultSubobject<UOrthogonalHurtboxComponent>(TEXT("Hurtbox"));
	Hurtbox->SetRole(EOrthogonalHurtboxRole::Target);
	Hurtbox->SetupAttachment(RootComponent);
	Hurtbox->SetRelativeLocation(PlateCenter);
	Hurtbox->InitBoxExtent(FVector(75, 57, 8));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Steel(TEXT("/Game/Prototype/Materials/M_Steel"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Edge(TEXT("/Game/Prototype/Materials/M_Edge"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Amber(TEXT("/Game/Prototype/Materials/M_Stripe"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bright(TEXT("/Game/Prototype/Materials/M_Core"));

	auto AddCylinder = [this](const TCHAR* Name, const FVector& Center, const FRotator& Rotation,
		float Diameter, float Height, UMaterialInterface* Material)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Part->SetupAttachment(RootComponent);
		Part->SetStaticMesh(Cylinder.Object);
		Part->SetRelativeLocationAndRotation(Center, Rotation);
		Part->SetRelativeScale3D(FVector(Diameter, Diameter, Height) / 100.);
		Part->SetMaterial(0, Material);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		return Part;
	};
	AddCylinder(TEXT("Base"), FVector(0, 0, 5), FRotator::ZeroRotator, 104, 10, Edge.Object);
	AddCylinder(TEXT("Plinth"), FVector(0, 0, 14), FRotator::ZeroRotator, 84, 8, Steel.Object);
	AddCylinder(TEXT("Collar"), FVector(0, 0, 21), FRotator::ZeroRotator, 46, 6, Amber.Object);
	AddCylinder(TEXT("Post"), FVector(0, 0, 78), FRotator::ZeroRotator, 32, 108, Edge.Object);
	AddCylinder(TEXT("Axle"), FVector(9, 0, 134), FRotator(0, 0, 90), 24, 124, Steel.Object);

	// Tilt the concentric plates towards the 54-degree practice camera.
	const FRotator Tilt(36, 0, 0);
	const FVector Normal = Tilt.RotateVector(FVector::UpVector);
	auto AddPlate = [&](const TCHAR* Name, float Offset, float Diameter, float Depth, UMaterialInterface* Material)
	{
		return AddCylinder(Name, PlateCenter + Normal * Offset, Tilt, Diameter, Depth, Material);
	};
	AddPlate(TEXT("Housing"), -17, 114, 14, Edge.Object);
	AddPlate(TEXT("Bezel"), -8, 106, 4, Steel.Object);
	AddPlate(TEXT("Face"), -5, 96, 2, Edge.Object);
	AddPlate(TEXT("Ring"), -3, 82, 2, Amber.Object);
	AddPlate(TEXT("Inset"), -1, 60, 2, Edge.Object);
	AddPlate(TEXT("Bullseye"), 1, 32, 2, Amber.Object);
	Flash = AddPlate(TEXT("Flash"), 3, 82, 1, Bright.Object);
	Flash->SetCastShadow(false);
	Flash->SetVisibility(false);
}

UAbilitySystemComponent* AOrthogonalTrainingTarget::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AOrthogonalTrainingTarget::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystem->InitializeCombatant(StartingHealth, 0.f);
	AbilitySystem->OnDamageReceived.AddWeakLambda(this, [this](const FOrthogonalHit&) { PlayHitFlash(); });
	AbilitySystem->OnDeath.AddWeakLambda(this, [this](const FOrthogonalHit&) { PlayDefeat(); });
}

void AOrthogonalTrainingTarget::PlayHitFlash()
{
	Flash->SetVisibility(true);
	GetWorldTimerManager().SetTimer(FlashTimer, this, &AOrthogonalTrainingTarget::EndHitFlash, .06f);
}

void AOrthogonalTrainingTarget::EndHitFlash()
{
	Flash->SetVisibility(false);
}

void AOrthogonalTrainingTarget::PlayDefeat()
{
	SetActorEnableCollision(false);
	GetWorldTimerManager().ClearTimer(FlashTimer);
	Flash->SetVisibility(true);
	SetLifeSpan(.1f);
}
