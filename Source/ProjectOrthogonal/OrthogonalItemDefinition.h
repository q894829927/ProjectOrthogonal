#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "OrthogonalItemDefinition.generated.h"

namespace OrthogonalStatusTags
{
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Burning);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Poisoned);
}

UENUM(BlueprintType)
enum class EOrthogonalEvent : uint8
{
	ProjectileHit, AreaHit, Hit, Damage, Death, Kill,
	StatusApplied, StatusEntered, StatusRefreshed, StatusStacked, StatusThreshold, StatusEnded,
	Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EOrthogonalStacking : uint8
{
	Refresh, Extend, Intensify, Independent, Threshold
};

UENUM(BlueprintType)
enum class EOrthogonalItemRarity : uint8
{
	Common, Uncommon, Rare
};

UENUM(BlueprintType)
enum class EOrthogonalItemEffectKind : uint8
{
	Multishot, Pierce, Ricochet, Split, Shockwave, ApplyStatus, Burst, GrantTrigger
};

// Kind determines the phase and stacking rule. Keys are stable within one definition.
USTRUCT(BlueprintType)
struct PROJECTORTHOGONAL_API FOrthogonalItemEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect")
	FName EffectKey;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect")
	EOrthogonalItemEffectKind Kind = EOrthogonalItemEffectKind::Pierce;

	// Lower priorities are consumed first. ItemId and EffectKey break ties.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect")
	int32 Priority = 0;

	// Projectile count for a fan, otherwise uses per copy.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect", meta=(ClampMin="1", EditCondition="Kind != EOrthogonalItemEffectKind::Shockwave && Kind != EOrthogonalItemEffectKind::Burst && Kind != EOrthogonalItemEffectKind::GrantTrigger", EditConditionHides))
	int32 Count = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect", meta=(ClampMin="0", EditCondition="Kind != EOrthogonalItemEffectKind::Pierce && Kind != EOrthogonalItemEffectKind::GrantTrigger", EditConditionHides))
	float DamageMultiplier = 1.f;

	// Adjacent shot spacing for a fan, deflection per side for a split.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect", meta=(ClampMin="0", ClampMax="180", Units="deg", EditCondition="Kind == EOrthogonalItemEffectKind::Multishot || Kind == EOrthogonalItemEffectKind::Split", EditConditionHides))
	float AngleDegrees = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect", meta=(ClampMin="0", Units="cm", EditCondition="Kind == EOrthogonalItemEffectKind::Shockwave || Kind == EOrthogonalItemEffectKind::Burst", EditConditionHides))
	float RadiusCm = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trigger", meta=(EditCondition="Kind == EOrthogonalItemEffectKind::ApplyStatus || Kind == EOrthogonalItemEffectKind::Burst || Kind == EOrthogonalItemEffectKind::GrantTrigger", EditConditionHides))
	EOrthogonalEvent Trigger = EOrthogonalEvent::ProjectileHit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trigger", meta=(EditCondition="Kind == EOrthogonalItemEffectKind::GrantTrigger", EditConditionHides))
	EOrthogonalEvent Grants = EOrthogonalEvent::Kill;

	// Conditions on a hit see the target before this hit. Kill and death see its final state.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trigger", meta=(Categories="Status", EditCondition="Kind == EOrthogonalItemEffectKind::Burst || Kind == EOrthogonalItemEffectKind::ApplyStatus", EditConditionHides))
	FGameplayTag RequiredStatus;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Status", meta=(Categories="Status", EditCondition="Kind == EOrthogonalItemEffectKind::ApplyStatus", EditConditionHides))
	FGameplayTag StatusTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Status", meta=(EditCondition="Kind == EOrthogonalItemEffectKind::ApplyStatus", EditConditionHides))
	EOrthogonalStacking Stacking = EOrthogonalStacking::Refresh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Status", meta=(Units="s", ClampMin="0.01", EditCondition="Kind == EOrthogonalItemEffectKind::ApplyStatus", EditConditionHides))
	float DurationSeconds = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Status", meta=(Units="s", ClampMin="0.01", EditCondition="Kind == EOrthogonalItemEffectKind::ApplyStatus", EditConditionHides))
	float IntervalSeconds = .5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Status", meta=(ClampMin="1", EditCondition="Kind == EOrthogonalItemEffectKind::ApplyStatus && Stacking == EOrthogonalStacking::Threshold", EditConditionHides))
	int32 Threshold = 1;

	FGameplayTag MechanicTag() const;
	FText Describe() const;
	bool operator==(const FOrthogonalItemEffect&) const = default;
};

UCLASS(BlueprintType)
class PROJECTORTHOGONAL_API UOrthogonalItemDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item")
	FName ItemId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item")
	EOrthogonalItemRarity Rarity = EOrthogonalItemRarity::Common;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(MultiLine="true"))
	FText Description;

	// Zero means no per-definition limit. A zero repeat weight only removes the item from draws.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Availability", meta=(ClampMin="0"))
	int32 MaxCopies = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Availability", meta=(ClampMin="0"))
	float OfferWeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Availability", meta=(ClampMin="0"))
	float RepeatWeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Availability")
	FGameplayTagContainer RequiredOfferTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Availability")
	FGameplayTagContainer RequiredActiveTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Item", meta=(TitleProperty="EffectKey"))
	TArray<FOrthogonalItemEffect> Effects;

	UFUNCTION(BlueprintPure, Category="Item")
	FText GetEffectDescription() const;

	UFUNCTION(BlueprintPure, Category="Item")
	FGameplayTagContainer GetMechanicTags() const;

	float GetOfferWeight(int32 Owned, const FGameplayTagContainer& Tags) const;
	bool IsActive(const FGameplayTagContainer& Tags) const { return Tags.HasAll(RequiredActiveTags); }
	bool ValidateDefinition(FString& Error) const;
	static bool ValidatePool(TConstArrayView<TObjectPtr<UOrthogonalItemDefinition>> Pool, FString& Error);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
