#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttackPlan.h"
#include "OrthogonalBolt.generated.h"

class UMaterialInterface;
class UOrthogonalProjectileCollision;
class UProjectileMovementComponent;
class UStaticMeshComponent;
class USoundBase;
class UOrthogonalHurtboxComponent;

enum class EOrthogonalBoltEnd : uint8 { None, Target, Wall, Range, Protected, Failed };
DECLARE_MULTICAST_DELEGATE_TwoParams(FOrthogonalBoltEnded, const FOrthogonalAttack&, EOrthogonalBoltEnd);

// Sources live in a shared read-only plan. Only cursors and contact history travel with a fork.
struct FOrthogonalFlight
{
	struct FCursor
	{
		int32 Index = 0;
		int32 Used = 0;
		const FOrthogonalPlanEffect* Consume(TConstArrayView<FOrthogonalPlanEffect> Sources);
	};
	TSharedPtr<const FOrthogonalAttackPlan> Plan;
	uint32 Revision = 0;
	FCursor Pierce;
	FCursor Ricochet;
	TArray<TObjectKey<AActor>, TInlineAllocator<3>> HitActors;
	TArray<TPair<int32, TObjectKey<AActor>>, TInlineAllocator<2>> Forks;
	TArray<int32, TInlineAllocator<2>> HitUses;
};

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalBolt : public AActor
{
	GENERATED_BODY()

public:
	AOrthogonalBolt();
	static constexpr float HostileRadius = 12.f;
	static constexpr double FullRange = 2679.;
	void Launch(const FOrthogonalAttack& InAttack, const FVector& Destination,
		TSharedPtr<const FOrthogonalAttackPlan> Plan = nullptr, uint32 Revision = 0);
	void LaunchHostile(const FOrthogonalAttack& InAttack, const FVector& Destination, float Speed, float Range = 1250.f);
	virtual void Tick(float DeltaSeconds) override;
	bool IsHostile() const;
	void AdvanceDistance(double Distance);
	FOrthogonalBoltEnded OnEnded;
	EOrthogonalBoltEnd GetEndReason() const { return EndReason; }
	const FOrthogonalAttack& GetAttack() const { return Attack; }
	const FOrthogonalFlight& GetFlight() const { return Flight; }

private:
	void StartFlight(double Range);
	void Finish(EOrthogonalBoltEnd Reason, const FHitResult* Hit);
	void ShowImpact(const FHitResult& Hit);
	bool TryRicochet(const FVector& WallNormal);
	void DispatchHit(const FOrthogonalHit& Hit, TObjectKey<AActor> Target, const FVector& Point);
	void Fork(const FOrthogonalPlanEffect& Source, const FOrthogonalHit& Hit);
	void Pulse(const FOrthogonalPlanEffect& Source, const FOrthogonalHit& Hit, const FVector& Point);

	UFUNCTION()
	void Impact(const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UOrthogonalProjectileCollision> Collider;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Core;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Tail;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HostileCore;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HostileTrail;

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TObjectPtr<USoundBase> SparkSound;

	FOrthogonalAttack Attack;
	FOrthogonalFlight Flight;
	EOrthogonalBoltEnd EndReason = EOrthogonalBoltEnd::None;
	double SpawnTime = -1.;
};
