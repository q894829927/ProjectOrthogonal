#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrthogonalAbilitySystemComponent.h"

// A short planar displacement independent of locomotion. The caller supplies the
// existing movement capsule and continues handling aim, input and attack timing.
struct FOrthogonalKnockback
{
	void Start(const FOrthogonalHit& Hit)
	{
		if (Hit.HealthAfter > 0.f && Hit.Attack.KnockbackDistance > 0.f)
		{
			Offset = Hit.Attack.Direction.GetSafeNormal2D() * Hit.Attack.KnockbackDistance;
			Remaining = 1.f;
		}
	}

	// Return the portion of this frame affected by recoil, even on a long frame.
	float Advance(AActor& Actor, float DeltaSeconds)
	{
		if (Remaining <= 0.f)
		{
			return 0.f;
		}
		constexpr float Duration = .11f;
		const float Before = Remaining;
		Remaining = FMath::Max(0.f, Remaining - DeltaSeconds / Duration);
		FHitResult Block;
		Actor.AddActorWorldOffset(Offset * (Before * Before - Remaining * Remaining), true, &Block);
		if (Block.bBlockingHit)
		{
			Remaining = 0.f;
		}
		return FMath::Min(DeltaSeconds, Before * Duration);
	}

private:
	FVector Offset = FVector::ZeroVector;
	float Remaining = 0.f;
};
