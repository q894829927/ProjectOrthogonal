#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalItemDefinition.h"

// Owned by one target ASC. Only the active intervals need a world timer.
struct FOrthogonalStatuses
{
	void Apply(UOrthogonalAbilitySystemComponent& Target, const FOrthogonalAttack& Source, const FOrthogonalItemEffect& Effect);
	void Clear(UOrthogonalAbilitySystemComponent& Target);

private:
	struct FInstance
	{
		FGameplayTag Tag;
		int32 Stacks = 0;
		double Interval = 0.;
		double NextPulse = 0.;
		double Expires = 0.;
		// Stacks applied together share a snapshot. Different hits keep separate damage and credit.
		TArray<FOrthogonalAttack, TInlineAllocator<1>> Pulses;

		double NextChange() const { return FMath::Min(NextPulse, Expires); }
	};

	TArray<FInstance> Active;
	FTimerHandle WakeTimer;
	double WakeAt = 0.;

	int32 NextIndex() const;
	void Schedule(UOrthogonalAbilitySystemComponent& Target);
	void Advance(UOrthogonalAbilitySystemComponent& Target);
	void End(UOrthogonalAbilitySystemComponent& Target, int32 Index);
};
