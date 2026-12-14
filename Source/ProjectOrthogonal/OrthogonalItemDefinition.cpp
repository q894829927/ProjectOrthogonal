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
	default: return {};
	}
}

#define LOCTEXT_NAMESPACE "OrthogonalItems"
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
		if (Effect.Kind == EKind::Multishot && Effect.Count < 2) return FailEffect(TEXT("Count"));
		if (Effect.Kind == EKind::Multishot || Effect.Kind == EKind::Split)
		{
			if (!(Effect.AngleDegrees > 0.f && Effect.AngleDegrees < 180.f)) return FailEffect(TEXT("AngleDegrees"));
		}
		if (Effect.Kind == EKind::Shockwave && (!FMath::IsFinite(Effect.RadiusCm) || Effect.RadiusCm <= 0.f))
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
