#pragma once

#include "OrthogonalAbilitySystemComponent.h"

// Owned by the outermost settlement. Never retained by attacks or timers.
struct FOrthogonalReactionQueue
{
	void Enqueue(const FOrthogonalFact& Fact, int32 EffectIndex);
	void Drain();

private:
	struct FBurst
	{
		FOrthogonalAttack Area;
		TWeakObjectPtr<AActor> Exclude;
		float Radius;
	};
	TArray<FBurst> Pending;
};

namespace OrthogonalArea
{
	void Apply(AActor& Owner, FOrthogonalAttack Area, AActor* Exclude, float Radius, FOrthogonalReactionQueue* Queue);
}
