#include "OrthogonalGroundRing.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

UOrthogonalGroundRing::UOrthogonalGroundRing()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ring(TEXT("/Game/Prototype/Materials/M_CombatRing"));
	SetStaticMesh(Plane.Object);
	SetMaterial(0, Ring.Object);
	SetCastShadow(false);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetVisibility(false);
}

void UOrthogonalGroundRing::Configure(float Radius, bool bProtection)
{
	// M_CombatRing reserves a 4% margin for the antialiased outer edge.
	SetRelativeScale3D(FVector(Radius * 2.08f / 100.f));
	RingMaterial = CreateDynamicMaterialInstance(0);
	RingMaterial->SetScalarParameterValue(TEXT("Protection"), bProtection ? 1.f : 0.f);
}

void UOrthogonalGroundRing::ShowStrike(float Charge, float Impact)
{
	SetVisibility(true);
	RingMaterial->SetScalarParameterValue(TEXT("Charge"), Charge);
	RingMaterial->SetScalarParameterValue(TEXT("Impact"), Impact);
}

void UOrthogonalGroundRing::ShowSpawn(float Progress)
{
	if (!IsVisible())
	{
		RingMaterial->SetScalarParameterValue(TEXT("Spawn"), 1.f);
		SetVisibility(true);
	}
	RingMaterial->SetScalarParameterValue(TEXT("Charge"), Progress);
}
