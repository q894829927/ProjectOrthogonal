#include "OrthogonalInventoryComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"

UOrthogonalInventoryComponent::UOrthogonalInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOrthogonalInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (auto* ASC = AbilitySystem.Get())
	{
		TagHandle = ASC->RegisterGenericGameplayTagEvent().AddUObject(this, &UOrthogonalInventoryComponent::HandleTagsChanged);
	}
}

void UOrthogonalInventoryComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* ASC = AbilitySystem.Get())
	{
		ASC->RegisterGenericGameplayTagEvent().Remove(TagHandle);
	}
	Super::EndPlay(Reason);
}

const FGameplayTagContainer& UOrthogonalInventoryComponent::ActiveTags() const
{
	const auto* ASC = AbilitySystem.Get();
	return ASC ? ASC->GetOwnedGameplayTags() : FGameplayTagContainer::EmptyContainer;
}

void UOrthogonalInventoryComponent::HandleTagsChanged(FGameplayTag Tag, int32 NewCount)
{
	if (!Items.ContainsByPredicate([Tag](const FOrthogonalOwnedItem& Item)
	{
		return Tag.MatchesAny(Item.Definition->RequiredActiveTags);
	}))
	{
		return;
	}
	FOrthogonalAttackPlan Next;
	FString Error;
	if (!ensureMsgf(FOrthogonalAttackPlan::TryBuild(Items, ActiveTags(), Next, Error), TEXT("%s"), *Error)
		|| Next == *Plan)
	{
		return;
	}
	Plan = MakeShared<FOrthogonalAttackPlan>(MoveTemp(Next));
	++Revision;
	OnChanged.Broadcast();
}

int32 UOrthogonalInventoryComponent::GetCount(FName ItemId) const
{
	const auto* Item = Items.FindByPredicate([ItemId](const FOrthogonalOwnedItem& Entry)
	{
		return Entry.Definition->ItemId == ItemId;
	});
	return Item ? Item->Count : 0;
}

bool UOrthogonalInventoryComponent::ApplyChange(UOrthogonalItemDefinition* Definition, int32 Delta,
	EOrthogonalItemChange Reason)
{
	if (bChanging || !IsValid(Definition) || Delta == 0 || (Delta < 0 && Reason != EOrthogonalItemChange::Debug))
	{
		return false;
	}
	TGuardValue<bool> Guard(bChanging, true);
	const FName ItemId = Definition->ItemId;
	TArray<FOrthogonalOwnedItem> NextItems = Items;
	auto* Item = NextItems.FindByPredicate([ItemId](const FOrthogonalOwnedItem& Entry)
	{
		return Entry.Definition->ItemId == ItemId;
	});
	const int32* OriginalOrder = FirstAcquisition.Find(ItemId);
	if (Item)
	{
		const int64 Count = int64(Item->Count) + Delta;
		if (Item->Definition != Definition || Count < 0 || Count > MAX_int32) return false;
		if (Count == 0)
		{
			NextItems.RemoveAt(Item - NextItems.GetData());
		}
		else
		{
			Item->Count = int32(Count);
		}
	}
	else
	{
		if (Delta < 0) return false;
		auto& Added = NextItems.AddDefaulted_GetRef();
		Added.Definition = Definition;
		Added.Count = Delta;
		Added.FirstAcquired = OriginalOrder ? *OriginalOrder : FirstAcquisition.Num();
		if (OriginalOrder)
		{
			NextItems.Sort([](const auto& A, const auto& B) { return A.FirstAcquired < B.FirstAcquired; });
		}
	}

	// Never expose half a transaction. In particular, a failed grant does not advance display order.
	FOrthogonalAttackPlan NextPlan;
	FString Error;
	if (!FOrthogonalAttackPlan::TryBuild(NextItems, ActiveTags(), NextPlan, Error)) return false;
	if (!OriginalOrder) FirstAcquisition.Add(ItemId, FirstAcquisition.Num());
	Items = MoveTemp(NextItems);
	Plan = MakeShared<FOrthogonalAttackPlan>(MoveTemp(NextPlan));
	++Revision;
	if (Reason == EOrthogonalItemChange::Reward)
	{
		OnItemAcquired.Broadcast(*Definition, Delta);
		OnRewardGranted.Broadcast(*Definition, Delta);
	}
	OnChanged.Broadcast();
	return true;
}

bool UOrthogonalInventoryComponent::Clear()
{
	// Removing the last copy still preserves display history until an explicit reset.
	if (bChanging || FirstAcquisition.IsEmpty()) return false;

	TGuardValue<bool> Guard(bChanging, true);
	Items.Reset();
	FirstAcquisition.Reset();
	Plan = MakeShared<FOrthogonalAttackPlan>();
	++Revision;
	OnChanged.Broadcast();
	return true;
}
