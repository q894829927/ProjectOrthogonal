#include "OrthogonalItemDefinition.h"

#include "NativeGameplayTags.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_Multishot, "Item.Mechanic.Multishot");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_Pierce, "Item.Mechanic.Pierce");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_Ricochet, "Item.Mechanic.Ricochet");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_Split, "Item.Mechanic.Split");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_Shockwave, "Item.Mechanic.Shockwave");

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_Status, "Item.Mechanic.ApplyStatus");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_Burst, "Item.Mechanic.Burst");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_OnKill, "Item.Trigger.Kill");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Item_GrantTrigger, "Item.Mechanic.GrantTrigger");

namespace OrthogonalStatusTags
{
	UE_DEFINE_GAMEPLAY_TAG(Burning, "Status.Burning");
	UE_DEFINE_GAMEPLAY_TAG(Poisoned, "Status.Poisoned");
}

FGameplayTag FOrthogonalItemEffect::MechanicTag() const
{
	using EKind = EOrthogonalItemEffectKind;
	switch (Kind)
	{
	case EKind::Multishot: return TAG_Item_Multishot;
	case EKind::Pierce: return TAG_Item_Pierce;
	case EKind::Ricochet: return TAG_Item_Ricochet;
	case EKind::Split: return TAG_Item_Split;
	case EKind::Shockwave: return TAG_Item_Shockwave;
	case EKind::ApplyStatus: return TAG_Item_Status;
	case EKind::Burst: return TAG_Item_Burst;
	case EKind::GrantTrigger: return TAG_Item_GrantTrigger;
	default: return {};
	}
}

#define LOCTEXT_NAMESPACE "OrthogonalItems"
static FText TriggerName(EOrthogonalEvent Event)
{
	using E = EOrthogonalEvent;
	switch (Event)
	{
	case E::Hit: return LOCTEXT("HitEvent", "命中");
	case E::ProjectileHit: return LOCTEXT("BoltHit", "子弹命中");
	case E::AreaHit: return LOCTEXT("AreaHit", "范围命中");
	case E::Damage: return LOCTEXT("Damage", "造成伤害");
	case E::Death: return LOCTEXT("Death", "敌人死亡");
	case E::Kill: return LOCTEXT("Kill", "击杀");
	case E::StatusApplied: return LOCTEXT("Applied", "施加状态");
	case E::StatusEntered: return LOCTEXT("Entered", "敌人进入异常状态");
	case E::StatusRefreshed: return LOCTEXT("Refresh", "刷新状态");
	case E::StatusStacked: return LOCTEXT("Stack", "叠加状态");
	case E::StatusThreshold: return LOCTEXT("Threshold", "状态达到阈值");
	case E::StatusEnded: return LOCTEXT("End", "状态结束");
	default: return FText::GetEmpty();
	}
}

FText FOrthogonalItemEffect::Describe() const
{
	using EKind = EOrthogonalItemEffectKind;
	const FText Damage = FText::AsPercent(DamageMultiplier);
	switch (Kind)
	{
	case EKind::Multishot:
		return FText::Format(LOCTEXT("Fan", "每次射出 {0} 枚子弹，每枚造成原伤害的 {1}。"), Count, Damage);
	case EKind::Pierce:
		return FText::Format(LOCTEXT("Pierce", "每枚子弹可额外穿透 {0} 个敌人。"), Count);
	case EKind::Ricochet:
		return DamageMultiplier == 1.f
			? FText::Format(LOCTEXT("Ricochet", "子弹可向敌人弹射 {0} 次，弹射时重置射程。"), Count)
			: FText::Format(LOCTEXT("ScaledBounce", "子弹可向敌人弹射 {0} 次，每次恢复射程，伤害变为上次的 {1}。"), Count, Damage);
	case EKind::Split:
		return Count == 1
			? FText::Format(LOCTEXT("Split", "命中时分裂出 2 枚子弹，每枚造成原弹伤害的 {0}。"), Damage)
			: FText::Format(LOCTEXT("SplitStack", "每条弹道可分裂 {0} 次，每次产生 2 枚伤害为原弹 {1} 的子弹。"), Count, Damage);
	case EKind::Shockwave:
		return FText::Format(LOCTEXT("Shockwave", "命中引发半径 {0} 米的震荡，对其他敌人造成 {1} 伤害。"), RadiusCm / 100.f, Damage);
	case EKind::ApplyStatus:
		if (StatusTag == OrthogonalStatusTags::Burning)
			return FText::Format(LOCTEXT("Burn", "{0}点燃敌人 {1} 秒，每 {2} 秒造成 {3} 伤害。"), TriggerName(Trigger), DurationSeconds, IntervalSeconds, Damage);
		if (StatusTag == OrthogonalStatusTags::Poisoned)
			return FText::Format(LOCTEXT("Poison", "{0}叠加 {1} 层中毒，每层每 {2} 秒造成 {3} 伤害。"), TriggerName(Trigger), Count, IntervalSeconds, Damage);
		return FText::Format(LOCTEXT("OtherStatus", "{0}施加 {1}，持续 {2} 秒。"),
			TriggerName(Trigger), FText::FromName(StatusTag.GetTagName()), DurationSeconds);
	case EKind::Burst:
		return FText::Format(LOCTEXT("Burst", "{0}时引爆敌人，对周围 {1} 米造成 {2} 伤害。"), TriggerName(Trigger), RadiusCm / 100.f, Damage);
	case EKind::GrantTrigger:
		return FText::Format(LOCTEXT("Relay", "{0}时，触发{1}效果。"), TriggerName(Trigger), TriggerName(Grants));
	default: return FText::GetEmpty();
	}
}
#undef LOCTEXT_NAMESPACE

FText UOrthogonalItemDefinition::GetEffectDescription() const
{
	TArray<FText> Lines;
	for (const auto& Effect : Effects)
	{
		Lines.Add(Effect.Describe());
	}
	return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

FGameplayTagContainer UOrthogonalItemDefinition::GetMechanicTags() const
{
	FGameplayTagContainer Tags;
	for (const auto& Effect : Effects)
	{
		Tags.AddTag(Effect.MechanicTag());
		if (Effect.Trigger == EOrthogonalEvent::Kill && Effect.Kind != EOrthogonalItemEffectKind::GrantTrigger)
		{
			Tags.AddTag(TAG_Item_OnKill);
		}
	}
	return Tags;
}

float UOrthogonalItemDefinition::GetOfferWeight(int32 Owned, const FGameplayTagContainer& Tags) const
{
	if ((MaxCopies > 0 && Owned >= MaxCopies) || !Tags.HasAll(RequiredOfferTags))
	{
		return 0.f;
	}
	return Owned > 0 ? RepeatWeight : OfferWeight;
}

bool UOrthogonalItemDefinition::ValidateDefinition(FString& Error) const
{
	auto Fail = [&](const TCHAR* Field)
	{
		Error = FString::Printf(TEXT("%s: invalid %s"), *GetPathName(), Field);
		return false;
	};
	if (ItemId.IsNone()) return Fail(TEXT("ItemId"));
	if (DisplayName.IsEmptyOrWhitespace()) return Fail(TEXT("DisplayName"));
	if (MaxCopies < 0) return Fail(TEXT("MaxCopies"));
	if (!FMath::IsFinite(OfferWeight) || OfferWeight < 0.f) return Fail(TEXT("OfferWeight"));
	if (!FMath::IsFinite(RepeatWeight) || RepeatWeight < 0.f) return Fail(TEXT("RepeatWeight"));
	if (Effects.IsEmpty()) return Fail(TEXT("Effects"));

	using EKind = EOrthogonalItemEffectKind;
	TSet<FName> Keys;
	for (int32 Index = 0; Index < Effects.Num(); ++Index)
	{
		const auto& Effect = Effects[Index];
		auto FailEffect = [&](const TCHAR* Field)
		{
			return Fail(*FString::Printf(TEXT("Effects[%d].%s"), Index, Field));
		};
		if (Effect.EffectKey.IsNone() || Keys.Contains(Effect.EffectKey)) return FailEffect(TEXT("EffectKey"));
		Keys.Add(Effect.EffectKey);
		if (!Effect.MechanicTag().IsValid()) return FailEffect(TEXT("Kind"));
		if (Effect.Kind != EKind::Shockwave && Effect.Count < 1) return FailEffect(TEXT("Count"));
		if (Effect.Kind != EKind::Pierce && (!FMath::IsFinite(Effect.DamageMultiplier) || Effect.DamageMultiplier <= 0.f))
		{
			return FailEffect(TEXT("DamageMultiplier"));
		}
		if (Effect.Kind == EKind::Multishot || Effect.Kind == EKind::Shockwave)
		{
			if (MaxCopies != 1) return Fail(TEXT("MaxCopies (must be 1 for a fan or shockwave)"));
		}
		if (Effect.Trigger >= EOrthogonalEvent::Count) return FailEffect(TEXT("Trigger"));
		if (Effect.Kind == EKind::ApplyStatus)
		{
			if (!Effect.StatusTag.IsValid()) return FailEffect(TEXT("StatusTag"));
			if (Effect.Trigger > EOrthogonalEvent::Hit) return FailEffect(TEXT("Trigger (requires a contact)"));
			if (!FMath::IsFinite(Effect.IntervalSeconds) || Effect.IntervalSeconds < .01f)
				return FailEffect(TEXT("IntervalSeconds"));
			if (!FMath::IsFinite(Effect.DurationSeconds) || Effect.DurationSeconds < Effect.IntervalSeconds)
				return FailEffect(TEXT("DurationSeconds"));
			if (Effect.Stacking > EOrthogonalStacking::Threshold) return FailEffect(TEXT("Stacking"));
			if (Effect.Stacking == EOrthogonalStacking::Threshold && Effect.Threshold < 1)
				return FailEffect(TEXT("Threshold"));
		}
		if (Effect.Kind == EKind::GrantTrigger && (Effect.Grants >= EOrthogonalEvent::Count || Effect.Grants == Effect.Trigger))
			return FailEffect(TEXT("Grants"));
		if ((Effect.Kind == EKind::Burst || Effect.Kind == EKind::GrantTrigger) && MaxCopies != 1)
			return Fail(TEXT("MaxCopies (must be 1 for a burst or trigger rule)"));
		if (Effect.Kind == EKind::Multishot && Effect.Count < 2) return FailEffect(TEXT("Count"));
		if (Effect.Kind == EKind::Multishot || Effect.Kind == EKind::Split)
		{
			if (!(Effect.AngleDegrees > 0.f && Effect.AngleDegrees < 180.f)) return FailEffect(TEXT("AngleDegrees"));
		}
		if ((Effect.Kind == EKind::Shockwave || Effect.Kind == EKind::Burst) && (!FMath::IsFinite(Effect.RadiusCm) || Effect.RadiusCm <= 0.f))
		{
			return FailEffect(TEXT("RadiusCm"));
		}
	}
	return true;
}

bool UOrthogonalItemDefinition::ValidatePool(TConstArrayView<TObjectPtr<UOrthogonalItemDefinition>> Pool, FString& Error)
{
	TSet<FName> Seen;
	bool bPlayable = false;
	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		const auto* Item = Pool[Index].Get();
		if (!IsValid(Item))
		{
			Error = FString::Printf(TEXT("ItemPool[%d] is missing"), Index);
			return false;
		}
		if (!Item->ValidateDefinition(Error)) return false;
		if (Seen.Contains(Item->ItemId))
		{
			Error = FString::Printf(TEXT("ItemPool[%d] repeats ItemId %s"), Index, *Item->ItemId.ToString());
			return false;
		}
		Seen.Add(Item->ItemId);
		const auto& Empty = FGameplayTagContainer::EmptyContainer;
		bPlayable |= Item->GetOfferWeight(0, Empty) > 0.f && Item->IsActive(Empty);
	}
	if (!bPlayable) Error = TEXT("ItemPool must contain an immediately usable first reward");
	return bPlayable;
}

#if WITH_EDITOR
EDataValidationResult UOrthogonalItemDefinition::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Base = Super::IsDataValid(Context);
	FString Error;
	if (!ValidateDefinition(Error))
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	return Base == EDataValidationResult::Invalid ? Base : EDataValidationResult::Valid;
}
#endif
