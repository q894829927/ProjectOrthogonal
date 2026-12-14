#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "OrthogonalHitDetection.generated.h"

enum class EOrthogonalHurtboxRole : uint8 { Enemy, Player, Target };

struct FOrthogonalQueryStats
{
#if WITH_DEV_AUTOMATION_TESTS
	static inline int32 Count = 0;
	static void Record() { ++Count; }
#else
	static void Record() {}
#endif
};

// The box is a broad-phase proxy. Its X/Y extents are the semi-axes of the hit ellipse.
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class PROJECTORTHOGONAL_API UOrthogonalHurtboxComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UOrthogonalHurtboxComponent();
	void SetRole(EOrthogonalHurtboxRole NewRole) { Role = NewRole; }
	EOrthogonalHurtboxRole GetRole() const { return Role; }
	bool ContainsProjectile(const FVector& Center, float Radius) const;

	// Returns the first exposed target on a horizontal combat segment. World geometry is
	// swept separately by the moving component, up to this candidate.
	static bool Sweep(const UWorld& World, const FVector& Start, const FVector& Delta,
		float Radius, EOrthogonalHurtboxRole SourceRole, const FCollisionQueryParams& Params, FHitResult& OutHit);

private:
	EOrthogonalHurtboxRole Role = EOrthogonalHurtboxRole::Enemy;
};

// Both the muzzle sweep and UProjectileMovementComponent move this same root sphere.
UCLASS()
class PROJECTORTHOGONAL_API UOrthogonalProjectileCollision : public USphereComponent
{
	GENERATED_BODY()

public:
	// Snapshot the source side before the first sweep. A projectile can outlive its owner.
	EOrthogonalHurtboxRole SourceRole = EOrthogonalHurtboxRole::Player;
	double RemainingRange = 0.;

	// Overlap exclusion and the last valid contact serve different purposes on a return trip.
	TArray<TWeakObjectPtr<UOrthogonalHurtboxComponent>, TInlineAllocator<2>> Contacts;
	TWeakObjectPtr<AActor> LastTarget;
	void RefreshContacts();
	bool Excludes(const AActor* Target) const;

protected:
	virtual bool MoveComponentImpl(const FVector& Delta, const FQuat& NewRotation, bool bSweep,
		FHitResult* OutHit, EMoveComponentFlags MoveFlags, ETeleportType Teleport) override;
};
