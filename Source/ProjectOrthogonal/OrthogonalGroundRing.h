#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "OrthogonalGroundRing.generated.h"

// A floor plane lets characters and scenery occlude the warning naturally.
UCLASS()
class PROJECTORTHOGONAL_API UOrthogonalGroundRing : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UOrthogonalGroundRing();
	void Configure(float Radius, bool bProtection);
	void ShowStrike(float Charge, float Impact);
	void ShowSpawn(float Progress);

private:
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RingMaterial;
};
