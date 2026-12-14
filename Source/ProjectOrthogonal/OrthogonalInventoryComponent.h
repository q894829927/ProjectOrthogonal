#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OrthogonalAttackPlan.h"
#include "OrthogonalInventoryComponent.generated.h"

class UAbilitySystemComponent;
enum class EOrthogonalItemChange : uint8 { Reward, Debug };

DECLARE_MULTICAST_DELEGATE(FOrthogonalInventoryChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOrthogonalItemGranted, const UOrthogonalItemDefinition&, int32);

// One inventory per player in the current attempt. It never edits the shared item assets.
UCLASS(ClassGroup=(Combat))
class PROJECTORTHOGONAL_API UOrthogonalInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrthogonalInventoryComponent();

	bool ApplyChange(UOrthogonalItemDefinition* Definition, int32 Delta, EOrthogonalItemChange Reason);
	bool Clear();

	UFUNCTION(BlueprintPure, Category="Inventory")
	int32 GetCount(FName ItemId) const;

	const TArray<FOrthogonalOwnedItem>& GetItems() const { return Items; }
	const FOrthogonalAttackPlan& GetPlan() const { return *Plan; }
	TSharedRef<const FOrthogonalAttackPlan> CapturePlan() const { return Plan; }
	uint32 GetRevision() const { return Revision; }

	FOrthogonalInventoryChanged OnChanged;
	FOrthogonalItemGranted OnItemAcquired;
	FOrthogonalItemGranted OnRewardGranted;

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
	bool bShowDiagnostics = false;
	FString LastContact;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void HandleTagsChanged(FGameplayTag Tag, int32 NewCount);
	const FGameplayTagContainer& ActiveTags() const;

	UPROPERTY(Transient, VisibleInstanceOnly, BlueprintReadOnly, Category="Inventory", meta=(AllowPrivateAccess="true"))
	TArray<FOrthogonalOwnedItem> Items;

	TMap<FName, int32> FirstAcquisition;
	TSharedRef<const FOrthogonalAttackPlan> Plan = MakeShared<FOrthogonalAttackPlan>();
	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle TagHandle;
	uint32 Revision = 0;
	bool bChanging = false;
};
