#include "OrthogonalReactions.h"

#include "OrthogonalAttackPlan.h"
#include "OrthogonalHitDetection.h"
#include "OrthogonalStatus.h"

void FOrthogonalReactionQueue::Enqueue(const FOrthogonalFact& Fact, int32 EffectIndex)
{
	const auto& Parent = Fact.Attack;
	const auto& Source = Parent.Plan->Reactions[EffectIndex];
	const auto& Effect = Source.Effect;
	// A real death consumes a target. Reaching Kill through a grant does not.
	const bool bNewDeath = Fact.Type == EOrthogonalEvent::Kill || Fact.Type == EOrthogonalEvent::Death;
	if (!bNewDeath && Parent.InstantBursts.Contains(EffectIndex)) return;

	auto Area = Parent.MakeArea(Fact.Point, 1.f, Fact.EventId);
	Area.SourceItemId = Source.ItemId;
	Area.EffectKey = Effect.EffectKey;
	Area.StatusTag = {};
	// Bursts scale off captured attack power. A lethal poison tick must not shrink later bursts.
	Area.Damage = Parent.CapturedPower;
	Area.AppliedMultiplier = 1.f;
	Area.ScaleDamage(Effect.DamageMultiplier);
	if (bNewDeath) Area.InstantBursts.Reset();
	Area.InstantBursts.Add(EffectIndex);
	Pending.Add({MoveTemp(Area), Fact.Target, Effect.RadiusCm});
}

void FOrthogonalReactionQueue::Drain()
{
	// Each area can append other bursts to Pending. Move out before invoking GAS.
	for (int32 Index = 0; Index < Pending.Num(); ++Index)
	{
		FBurst Burst = MoveTemp(Pending[Index]);
		if (auto* Owner = Burst.Area.CreditOwner.ResolveObjectPtr(); IsValid(Owner))
		{
			OrthogonalArea::Apply(*Owner, MoveTemp(Burst.Area), Burst.Exclude.Get(), Burst.Radius, this);
		}
	}
}

void UOrthogonalAbilitySystemComponent::Dispatch(const FOrthogonalFact& Fact, const FGameplayTagContainer& StatusSnapshot)
{
	OnFact.Broadcast(Fact);
	const auto& Attack = Fact.Attack;
	if (!Attack.Plan) return;

	for (int32 Index : Attack.Plan->ListenersFor(Fact.Type))
	{
		const auto& Source = Attack.Plan->Reactions[Index];
		const auto& Effect = Source.Effect;
		if (Effect.RequiredStatus.IsValid() && !StatusSnapshot.HasTag(Effect.RequiredStatus)) continue;
		if (Effect.Kind == EOrthogonalItemEffectKind::Burst)
		{
			ActiveQueue->Enqueue(Fact, Index);
		}
		else if (Effect.Kind == EOrthogonalItemEffectKind::ApplyStatus && !IsDead())
		{
			// This application is part of the contact and must finish before the death check.
			auto Tick = Attack.MakeArea(Fact.Point, Effect.DamageMultiplier, Fact.EventId);
			Tick.Kind = EOrthogonalAttackKind::Periodic;
			Tick.SourceItemId = Source.ItemId;
			Tick.EffectKey = Effect.EffectKey;
			Tick.StatusTag = Effect.StatusTag;
			if (!Statuses) Statuses = MakeShared<FOrthogonalStatuses>();
			Statuses->Apply(*this, Tick, Effect);
		}
	}
}

FVector UOrthogonalAbilitySystemComponent::GetReactionCenter() const
{
	const auto* Avatar = GetAvatarActor();
	const auto* Box = Avatar->FindComponentByClass<UOrthogonalHurtboxComponent>();
	return Box ? Box->GetComponentLocation() : Avatar->GetActorLocation();
}

void UOrthogonalAbilitySystemComponent::NotifyStatus(EOrthogonalEvent Event, const FOrthogonalAttack& Source,
	FGameplayTag Status, int32 Stacks)
{
	FOrthogonalReactionQueue Local;
	const bool bRoot = !ActiveQueue;
	{
		TGuardValue<FOrthogonalReactionQueue*> Scope(ActiveQueue, bRoot ? &Local : ActiveQueue);
		Dispatch({Event, FOrthogonalAttack::NextId(), Source.ParentEventId, Source, GetAvatarActor(), GetReactionCenter(), Status, Stacks},
			GetOwnedGameplayTags());
	}
	if (bRoot) Local.Drain();
}

void UOrthogonalAbilitySystemComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Statuses) Statuses->Clear(*this);
	Super::EndPlay(Reason);
}
