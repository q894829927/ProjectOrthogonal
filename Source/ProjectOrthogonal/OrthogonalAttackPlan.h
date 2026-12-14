#pragma once

#include "CoreMinimal.h"
#include "OrthogonalItemDefinition.h"
#include "OrthogonalAttackPlan.generated.h"

USTRUCT(BlueprintType)
struct PROJECTORTHOGONAL_API FOrthogonalOwnedItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Inventory")
	TObjectPtr<UOrthogonalItemDefinition> Definition;

	UPROPERTY(BlueprintReadOnly, Category="Inventory")
	int32 Count = 0;

	UPROPERTY(BlueprintReadOnly, Category="Inventory")
	int32 FirstAcquired = 0;
};

// A plan contains values only. Count is resolved for all copies of this source.
struct PROJECTORTHOGONAL_API FOrthogonalPlanEffect
{
	FName ItemId;
	FOrthogonalItemEffect Effect;

	bool operator==(const FOrthogonalPlanEffect&) const = default;
};

struct PROJECTORTHOGONAL_API FOrthogonalAttackPlan
{
	int32 ProjectileCount = 1;
	float DamageMultiplier = 1.f;
	float AngleStepDegrees = 0.f;
	FName DistributionItem;
	FName DistributionKey;
	TArray<FOrthogonalPlanEffect> Pierces;
	TArray<FOrthogonalPlanEffect> Ricochets;
	TArray<FOrthogonalPlanEffect> OnProjectileHit;

	// Compile trigger inheritance once per build. A fact only visits its eligible effects.
	TArray<FOrthogonalPlanEffect> Reactions;
	TArray<TArray<int32>> Listeners;
	TConstArrayView<int32> ListenersFor(EOrthogonalEvent Fact) const
	{
		return Listeners.IsEmpty() ? TConstArrayView<int32>() : MakeConstArrayView(Listeners[int32(Fact)]);
	}

	// Attack power is read from GAS at fire time, never cached in the inventory.
	float ProjectileDamage(float AttackPower) const { return AttackPower * DamageMultiplier; }
	float YawOffset(int32 Index) const { return (Index - (ProjectileCount - 1) * .5f) * AngleStepDegrees; }
	bool operator==(const FOrthogonalAttackPlan&) const = default;

	static bool TryBuild(TConstArrayView<FOrthogonalOwnedItem> Items, const FGameplayTagContainer& Tags,
		FOrthogonalAttackPlan& OutPlan, FString& Error);
};
