#include "OrthogonalAttackPlan.h"

namespace
{
	// Reachability, not path counts. Edges can form diamonds or cycles. None manufacture a fact.
	void CompileTriggers(FOrthogonalAttackPlan& Plan)
	{
		using EEvent = EOrthogonalEvent;
		constexpr int32 Size = int32(EEvent::Count);
		static_assert(Size <= 32);
		auto Bit = [](EEvent Event) { return 1u << uint32(Event); };
		uint32 Eligible[Size];
		for (int32 I = 0; I < Size; ++I) Eligible[I] = Bit(EEvent(I));
		Eligible[int32(EEvent::ProjectileHit)] |= Bit(EEvent::Hit);
		Eligible[int32(EEvent::AreaHit)] |= Bit(EEvent::Hit);
		for (const auto& Source : Plan.Reactions)
		{
			const auto& Effect = Source.Effect;
			if (Effect.Kind == EOrthogonalItemEffectKind::GrantTrigger)
			{
				Eligible[int32(Effect.Trigger)] |= Bit(Effect.Grants);
			}
		}
		for (int32 Via = 0; Via < Size; ++Via)
		{
			for (uint32& Mask : Eligible)
			{
				if (Mask & Bit(EEvent(Via))) Mask |= Eligible[Via];
			}
		}
		Plan.Listeners.SetNum(Size);
		for (int32 I = 0; I < Plan.Reactions.Num(); ++I)
		{
			const auto& Effect = Plan.Reactions[I].Effect;
			if (Effect.Kind == EOrthogonalItemEffectKind::GrantTrigger) continue;
			for (int32 Fact = 0; Fact < Size; ++Fact)
			{
				// Status application needs an actual contact, just as a fork needs a carrier.
				if (Effect.Kind == EOrthogonalItemEffectKind::ApplyStatus && Fact > int32(EEvent::Hit)) continue;
				if (Eligible[Fact] & Bit(Effect.Trigger)) Plan.Listeners[Fact].Add(I);
			}
		}
	}
}

bool FOrthogonalAttackPlan::TryBuild(TConstArrayView<FOrthogonalOwnedItem> Items, const FGameplayTagContainer& Tags,
	FOrthogonalAttackPlan& OutPlan, FString& Error)
{
	TSet<FName> Seen;
	TArray<FOrthogonalPlanEffect> Sources;
	for (const FOrthogonalOwnedItem& Item : Items)
	{
		const auto* Definition = Item.Definition.Get();
		if (!IsValid(Definition))
		{
			Error = TEXT("Missing item definition");
			return false;
		}
		if (!Definition->ValidateDefinition(Error)) return false;
		if (Item.Count <= 0 || (Definition->MaxCopies > 0 && Item.Count > Definition->MaxCopies)
			|| Seen.Contains(Definition->ItemId))
		{
			Error = FString::Printf(TEXT("%s: invalid copy count or duplicate ItemId"), *Definition->GetPathName());
			return false;
		}
		Seen.Add(Definition->ItemId);

		const bool bActive = Definition->IsActive(Tags);
		for (const auto& Effect : Definition->Effects)
		{
			// Check dormant sources too, so activating a tag cannot overflow a usage count.
			if (Effect.Count > MAX_int32 / Item.Count)
			{
				Error = FString::Printf(TEXT("%s: %s count overflow"), *Definition->GetPathName(), *Effect.EffectKey.ToString());
				return false;
			}
			if (bActive)
			{
				auto& Source = Sources.Add_GetRef({Definition->ItemId, Effect});
				Source.Effect.Count *= Item.Count;
			}
		}
	}

	// Never use FName's process-local comparison indices or the pickup order for resolution.
	Sources.Sort([](const FOrthogonalPlanEffect& A, const FOrthogonalPlanEffect& B)
	{
		if (A.Effect.Priority != B.Effect.Priority) return A.Effect.Priority < B.Effect.Priority;
		if (A.ItemId != B.ItemId) return A.ItemId.LexicalLess(B.ItemId);
		return A.Effect.EffectKey.LexicalLess(B.Effect.EffectKey);
	});

	FOrthogonalAttackPlan Next;
	using EKind = EOrthogonalItemEffectKind;
	for (const auto& Source : Sources)
	{
		const auto& Effect = Source.Effect;
		switch (Effect.Kind)
		{
		case EKind::Multishot:
			// A fan replaces the distribution. The highest-priority active fan wins.
			if (Next.DistributionItem.IsNone())
			{
				Next.DistributionItem = Source.ItemId;
				Next.DistributionKey = Effect.EffectKey;
				Next.ProjectileCount = Effect.Count;
				Next.AngleStepDegrees = Effect.AngleDegrees;
				Next.DamageMultiplier = Effect.DamageMultiplier;
			}
			break;
		case EKind::Pierce: Next.Pierces.Add(Source); break;
		case EKind::Ricochet: Next.Ricochets.Add(Source); break;
		case EKind::Split:
		case EKind::Shockwave:
			Next.OnProjectileHit.Add(Source);
			break;
		case EKind::ApplyStatus:
		case EKind::Burst:
		case EKind::GrantTrigger:
			Next.Reactions.Add(Source);
			break;
		}
	}
	if (!Next.Reactions.IsEmpty()) CompileTriggers(Next);
	OutPlan = MoveTemp(Next);
	return true;
}
