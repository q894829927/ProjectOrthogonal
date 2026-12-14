#include "OrthogonalStatus.h"

#include "OrthogonalHitDetection.h"
#include "Engine/World.h"
#include "TimerManager.h"

void FOrthogonalStatuses::Apply(UOrthogonalAbilitySystemComponent& Target, const FOrthogonalAttack& Source,
	const FOrthogonalItemEffect& Effect)
{
	using EStack = EOrthogonalStacking;
	using EEvent = EOrthogonalEvent;
	const FGameplayTag Tag = Effect.StatusTag;
	const int32 Before = Target.GetGameplayTagCount(Tag);
	const double Now = Target.GetWorld()->GetTimeSeconds();
	const bool bIndependent = Effect.Stacking == EStack::Independent;
	const bool bRefresh = Effect.Stacking == EStack::Refresh || Effect.Stacking == EStack::Extend;
	int32 Index = bIndependent ? INDEX_NONE : Active.IndexOfByPredicate([Tag](const FInstance& Entry) { return Entry.Tag == Tag; });
	const bool bNew = Index == INDEX_NONE;
	if (bNew) Index = Active.AddDefaulted();
	FInstance& Entry = Active[Index];
	if (bNew)
	{
		Entry.Tag = Tag;
		Entry.NextPulse = Now + Effect.IntervalSeconds;
	}
	// Refreshing the duration must not push back the next pulse under continuous fire.
	Entry.Interval = Effect.IntervalSeconds;
	Entry.Expires = (!bNew && Effect.Stacking == EStack::Extend ? Entry.Expires : Now) + Effect.DurationSeconds;
	const int32 Delta = Effect.Count - (bRefresh ? Entry.Stacks : 0);
	Entry.Stacks += Delta;
	if (bRefresh) Entry.Pulses.Reset();
	Entry.Pulses.Add_GetRef(Source).ScaleDamage(Effect.Count);

	const int32 Stacks = Before + Delta;
	if (Delta > 0) Target.AddLooseGameplayTag(Tag, Delta);
	if (Delta < 0) Target.RemoveLooseGameplayTag(Tag, -Delta);
	const auto Change = Before == 0 ? EEvent::StatusEntered : bRefresh ? EEvent::StatusRefreshed : EEvent::StatusStacked;
	Target.NotifyStatus(EEvent::StatusApplied, Source, Tag, Stacks);
	Target.NotifyStatus(Change, Source, Tag, Stacks);
	if (Effect.Stacking == EStack::Threshold && Stacks >= Effect.Threshold)
	{
		Target.NotifyStatus(EEvent::StatusThreshold, Source, Tag, Stacks);
		// A notification may have synchronously cleared the target.
		if (Active.IsValidIndex(Index) && Active[Index].Tag == Tag) End(Target, Index);
	}
	Schedule(Target);
}

int32 FOrthogonalStatuses::NextIndex() const
{
	int32 First = 0;
	for (int32 Index = 1; Index < Active.Num(); ++Index)
	{
		if (Active[Index].NextChange() < Active[First].NextChange()) First = Index;
	}
	return First;
}

void FOrthogonalStatuses::Schedule(UOrthogonalAbilitySystemComponent& Target)
{
	UWorld* World = Target.GetWorld();
	FTimerManager& Timers = World->GetTimerManager();
	if (Active.IsEmpty())
	{
		Timers.ClearTimer(WakeTimer);
		return;
	}
	const double Next = Active[NextIndex()].NextChange();
	if (WakeTimer.IsValid() && WakeAt == Next) return;
	WakeAt = Next;
	const auto Callback = FTimerDelegate::CreateWeakLambda(&Target, [this, &Target]() { Advance(Target); });
	Timers.SetTimer(WakeTimer, Callback, FMath::Max(UE_SMALL_NUMBER, float(Next - World->GetTimeSeconds())), false);
}

void FOrthogonalStatuses::Advance(UOrthogonalAbilitySystemComponent& Target)
{
	WakeTimer.Invalidate();
	const double Now = Target.GetWorld()->GetTimeSeconds();
	// Process missed intervals in time order. A pulse at the exact end still sees the status.
	while (!Active.IsEmpty() && Target.IsAlive())
	{
		const int32 Index = NextIndex();
		FInstance& Entry = Active[Index];
		if (Entry.NextChange() > Now + UE_KINDA_SMALL_NUMBER) break;
		if (Entry.NextPulse > Entry.Expires + UE_KINDA_SMALL_NUMBER)
		{
			End(Target, Index);
			continue;
		}

		Entry.NextPulse += Entry.Interval;
		// ReceiveHit can kill this target or change Active. Never hold an entry reference across it.
		auto Pulses = Entry.Pulses;
		AActor* Avatar = Target.GetAvatarActor();
		auto* Box = Avatar->FindComponentByClass<UOrthogonalHurtboxComponent>();
		const FHitResult Contact(Avatar, Box, Box ? Box->GetComponentLocation() : Avatar->GetActorLocation(), FVector::ZeroVector);
		for (auto& Attack : Pulses)
		{
			// Advancing world time gives this tick a fresh instantaneous chain.
			Attack.InstantBursts.Reset();
			Target.ReceiveHit(Attack, Contact);
			if (!Target.IsAlive()) return;
		}
	}
	Schedule(Target);
}

void FOrthogonalStatuses::End(UOrthogonalAbilitySystemComponent& Target, int32 Index)
{
	FInstance Entry = MoveTemp(Active[Index]);
	Active.RemoveAt(Index, 1, EAllowShrinking::No);
	Target.RemoveLooseGameplayTag(Entry.Tag, Entry.Stacks);
	if (Target.GetGameplayTagCount(Entry.Tag) == 0)
	{
		Target.NotifyStatus(EOrthogonalEvent::StatusEnded, Entry.Pulses.Last(), Entry.Tag, 0);
	}
}

void FOrthogonalStatuses::Clear(UOrthogonalAbilitySystemComponent& Target)
{
	Target.GetWorld()->GetTimerManager().ClearTimer(WakeTimer);
	for (const auto& Entry : Active)
	{
		Target.RemoveLooseGameplayTag(Entry.Tag, Entry.Stacks);
	}
	Active.Reset();
}
