#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "OrthogonalHitDetection.generated.h"

// The box is a broad-phase proxy. Its X/Y extents are the semi-axes of the hit ellipse.
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class PROJECTORTHOGONAL_API UOrthogonalHurtboxComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UOrthogonalHurtboxComponent();

	// Returns the first exposed target on a horizontal combat segment. World geometry is
	// swept separately by the moving component, up to this candidate.
	static bool Sweep(const UWorld& World, const FVector& Start, const FVector& Delta,
		float Radius, const FCollisionQueryParams& Params, FHitResult& OutHit);
};

// Both the muzzle sweep and UProjectileMovementComponent move this same root sphere.
UCLASS()
class PROJECTORTHOGONAL_API UOrthogonalProjectileCollision : public USphereComponent
{
	GENERATED_BODY()

protected:
	virtual bool MoveComponentImpl(const FVector& Delta, const FQuat& NewRotation, bool bSweep,
		FHitResult* OutHit, EMoveComponentFlags MoveFlags, ETeleportType Teleport) override;
};
