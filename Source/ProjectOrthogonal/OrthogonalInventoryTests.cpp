#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalInventoryComponent.h"
#include "UObject/UObjectGlobals.h"
#include <algorithm>

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalInventoryTest, "ProjectOrthogonal.Combat.Inventory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalInventoryTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("PlayerDefaults"), TEXT("AllOrders"), TEXT("StackAndRemove"),
		TEXT("RejectedChanges"), TEXT("SourcePriority"), TEXT("OfferEligibility"), TEXT("ActiveTags"),
		TEXT("ClearHistory") };
	Commands = Names;
}

bool FOrthogonalInventoryTest::RunTest(const FString& Parameters)
{
	using EChange = EOrthogonalItemChange;
	TArray<UOrthogonalItemDefinition*> Definitions;
	for (const TCHAR* Id : { TEXT("Multishot"), TEXT("Pierce"), TEXT("Ricochet"), TEXT("Split"), TEXT("Shockwave") })
	{
		const FString Path = FString::Printf(TEXT("/Game/Combat/Items/DA_%s.DA_%s"), Id, Id);
		auto* Item = LoadObject<UOrthogonalItemDefinition>(nullptr, *Path);
		if (!TestNotNull(*Path, Item) || !TestEqual(*Path, Item->ItemId, FName(Id)) ||
			!TestEqual(TEXT("One effect per prototype"), Item->Effects.Num(), 1))
		{
			return false;
		}
		Definitions.Add(Item);
	}
	auto* Multi = Definitions[0];
	auto* Pierce = Definitions[1];

	if (Parameters == TEXT("OfferEligibility"))
	{
		FString Error;
		TArray<TObjectPtr<UOrthogonalItemDefinition>> Pool;
		for (auto* Item : Definitions) Pool.Add(Item);
		TestTrue(TEXT("Prototype pool can offer a starting reward"), UOrthogonalItemDefinition::ValidatePool(Pool, Error));
		Pool.Add(DuplicateObject(Pierce, GetTransientPackage()));
		TestFalse(TEXT("Different assets cannot share an ID"), UOrthogonalItemDefinition::ValidatePool(Pool, Error));
		const auto& Empty = FGameplayTagContainer::EmptyContainer;
		TestEqual(TEXT("Unique item leaves the pool"), Multi->GetOfferWeight(1, Empty), 0.f);
		auto* Conditional = DuplicateObject(Pierce, GetTransientPackage());
		const auto Tags = Multi->GetMechanicTags();
		Conditional->RequiredOfferTags = Tags;
		Conditional->RepeatWeight = 0.f;
		Pool = { Conditional };
		TestFalse(TEXT("An entirely locked pool is invalid"), UOrthogonalItemDefinition::ValidatePool(Pool, Error));
		TestEqual(TEXT("Locked offer"), Conditional->GetOfferWeight(0, Empty), 0.f);
		TestTrue(TEXT("Unlocked first copy"), Conditional->GetOfferWeight(0, Tags) > 0.f);
		TestEqual(TEXT("Excluded from repeat draws"), Conditional->GetOfferWeight(1, Tags), 0.f);
		auto* Inventory = NewObject<UOrthogonalInventoryComponent>();
		TestTrue(TEXT("Draw conditions do not cap debug grants"), Inventory->ApplyChange(Conditional, 2, EChange::Debug));
		TestEqual(TEXT("Offer tags do not deactivate owned effects"), Inventory->GetPlan().Pierces.Num(), 1);
		return true;
	}

	if (Parameters == TEXT("PlayerDefaults") || Parameters == TEXT("ActiveTags"))
	{
		FTestWorldWrapper TestWorld;
		if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
		{
			TestWorld.ForwardErrorMessages(this);
			return false;
		}
		auto* World = TestWorld.GetTestWorld();
		auto* Player = World->SpawnActor<AOrthogonalCharacter>();
		auto* Other = World->SpawnActor<AOrthogonalCharacter>(FVector(300, 0, 0), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Second player"), Other) ||
			!TestNotNull(TEXT("Player inventory"), Player->GetInventory()) || !TestNotNull(TEXT("Second inventory"), Other->GetInventory()))
		{
			return false;
		}
		auto* Inventory = Player->GetInventory();
		const auto Base = Inventory->GetPlan();
		if (Parameters == TEXT("ActiveTags"))
		{
			auto* Conditional = DuplicateObject(Pierce, GetTransientPackage());
			Conditional->RequiredActiveTags = Multi->GetMechanicTags();
			const auto Required = Multi->Effects[0].MechanicTag();
			auto* ASC = Player->GetCombat();
			int32 Acquired = 0;
			const auto Handle = Inventory->OnItemAcquired.AddLambda([&Acquired](const UOrthogonalItemDefinition&, int32 Count) { Acquired += Count; });
			TestTrue(TEXT("Acquire dormant item"), Inventory->ApplyChange(Conditional, 2, EChange::Reward));
			TestTrue(TEXT("Not active yet"), Inventory->GetPlan() == Base);
			const uint32 Before = Inventory->GetRevision();
			ASC->AddLooseGameplayTag(Required);
			TestEqual(TEXT("Active while tag is present"), Inventory->GetPlan().Pierces.Num(), 1);
			ASC->AddLooseGameplayTag(Required);
			ASC->RemoveLooseGameplayTag(Required);
			TestEqual(TEXT("Tag stack does not change the plan"), Inventory->GetRevision(), Before + 1);
			ASC->RemoveLooseGameplayTag(Required);
			TestTrue(TEXT("Dormant again"), Inventory->GetPlan() == Base && Inventory->GetRevision() == Before + 2);
			TestEqual(TEXT("Copies retained"), Inventory->GetCount(Pierce->ItemId), 2);
			TestEqual(TEXT("Rebuilds do not replay acquisitions"), Acquired, 2);
			Inventory->OnItemAcquired.Remove(Handle);
			return true;
		}
		const auto& Stats = Player->GetCombat()->GetStats();
		TestTrue(TEXT("Starts empty"), Inventory->GetItems().IsEmpty());
		TestEqual(TEXT("One projectile"), Base.ProjectileCount, 1);
		TestEqual(TEXT("Centered shot"), Base.YawOffset(0), 0.f);
		TestEqual(TEXT("Base damage"), Base.ProjectileDamage(Stats.GetAttackPower()), 15.f);
		TestEqual(TEXT("Shot interval"), Player->GetShotInterval(), .16f);
		TestTrue(TEXT("Grant to first player"), Inventory->ApplyChange(Multi, 1, EChange::Reward));
		TestEqual(TEXT("Scaled projectile damage"), Inventory->GetPlan().ProjectileDamage(Stats.GetAttackPower()), 10.5f);
		TestEqual(TEXT("Does not overwrite GAS power"), Stats.GetAttackPower(), 15.f);
		TestTrue(TEXT("Other player unaffected"), Other->GetInventory()->GetItems().IsEmpty() && Other->GetInventory()->GetPlan() == Base);
		return true;
	}

	if (Parameters == TEXT("AllOrders"))
	{
		int32 Order[] = { 0, 1, 2, 3, 4 };
		int32 Tested = 0;
		FOrthogonalAttackPlan Expected;
		do
		{
			auto* Inventory = NewObject<UOrthogonalInventoryComponent>();
			for (int32 Index : Order)
			{
				if (!TestTrue(TEXT("Grant prototype"), Inventory->ApplyChange(Definitions[Index], 1, EChange::Reward))) return false;
			}
			const auto& Plan = Inventory->GetPlan();
			if (!TestEqual(TEXT("Distinct item count"), Inventory->GetItems().Num(), 5)) return false;
			for (int32 Slot = 0; Slot < 5; ++Slot)
			{
				if (!TestTrue(TEXT("Display retains pickup order"), Inventory->GetItems()[Slot].Definition == Definitions[Order[Slot]])) return false;
			}
			if (Tested == 0)
			{
				Expected = Plan;
			}
			else if (!TestTrue(FString::Printf(TEXT("Same plan for pickup order #%d"), Tested + 1), Plan == Expected))
			{
				return false;
			}
			++Tested;
		} while (std::next_permutation(Order, Order + UE_ARRAY_COUNT(Order)));
		TestEqual(TEXT("Exhaustive pickup orders"), Tested, 120);

		if (!TestEqual(TEXT("Fan count"), Expected.ProjectileCount, 3) ||
			!TestEqual(TEXT("Pierce sources"), Expected.Pierces.Num(), 1) ||
			!TestEqual(TEXT("Ricochet sources"), Expected.Ricochets.Num(), 1) ||
			!TestEqual(TEXT("Projectile hit effects"), Expected.OnProjectileHit.Num(), 2)) return false;
		TestEqual(TEXT("Left"), Expected.YawOffset(0), -12.f);
		TestEqual(TEXT("Center"), Expected.YawOffset(1), 0.f);
		TestEqual(TEXT("Right"), Expected.YawOffset(2), 12.f);
		TestEqual(TEXT("Damage per projectile"), Expected.ProjectileDamage(15.f), 10.5f);
		TestEqual(TEXT("Pierce source"), Expected.Pierces[0].ItemId, Pierce->ItemId);
		TestEqual(TEXT("Ricochet source"), Expected.Ricochets[0].ItemId, Definitions[2]->ItemId);
		TestEqual(TEXT("Ricochet count"), Expected.Ricochets[0].Effect.Count, 1);
		const auto& Split = Expected.OnProjectileHit[0];
		const auto& Pulse = Expected.OnProjectileHit[1];
		TestEqual(TEXT("Split source"), Split.ItemId, Definitions[3]->ItemId);
		TestEqual(TEXT("Split opportunities"), Split.Effect.Count, 1);
		TestEqual(TEXT("Split angle"), Split.Effect.AngleDegrees, 35.f);
		TestEqual(TEXT("Child multiplier"), Split.Effect.DamageMultiplier, .6f);
		TestEqual(TEXT("Shockwave source"), Pulse.ItemId, Definitions[4]->ItemId);
		TestEqual(TEXT("Shockwave radius"), Pulse.Effect.RadiusCm, 150.f);
		TestEqual(TEXT("Shockwave multiplier"), Pulse.Effect.DamageMultiplier, .4f);
		return true;
	}

	auto* Inventory = NewObject<UOrthogonalInventoryComponent>();
	if (Parameters == TEXT("ClearHistory"))
	{
		TestFalse(TEXT("Fresh inventory has nothing to clear"), Inventory->Clear());
		for (auto* Item : { Pierce, Multi })
		{
			TestTrue(TEXT("Grant"), Inventory->ApplyChange(Item, 1, EChange::Debug));
			TestTrue(TEXT("Remove"), Inventory->ApplyChange(Item, -1, EChange::Debug));
		}
		const uint32 Before = Inventory->GetRevision();
		TestTrue(TEXT("Clear succeeds when only acquisition order remains"), Inventory->Clear());
		TestFalse(TEXT("Second clear is a no-op"), Inventory->Clear());
		TestEqual(TEXT("History resets once"), Inventory->GetRevision(), Before + 1);
		TestTrue(TEXT("Acquire in reverse order"), Inventory->ApplyChange(Multi, 1, EChange::Debug)
			&& Inventory->ApplyChange(Pierce, 1, EChange::Debug));
		if (!TestEqual(TEXT("Both items acquired"), Inventory->GetItems().Num(), 2)) return false;
		TestTrue(TEXT("New order takes effect"), Inventory->GetItems()[0].Definition == Multi);
		return true;
	}

	if (Parameters == TEXT("SourcePriority"))
	{
		// Give a second item two effects of the same kind in reverse key order.
		auto* Added = DuplicateObject(Pierce, GetTransientPackage());
		Added->ItemId = TEXT("ZExtra");
		auto& First = Added->Effects[0];
		First.EffectKey = TEXT("B");
		First.Priority = Pierce->Effects[0].Priority - 1;
		auto Second = First;
		Second.EffectKey = TEXT("A");
		Added->Effects.Add(Second);
		TestTrue(TEXT("Grant normal priority"), Inventory->ApplyChange(Pierce, 1, EChange::Reward));
		TestTrue(TEXT("Grant higher priority"), Inventory->ApplyChange(Added, 2, EChange::Reward));
		const auto& Sources = Inventory->GetPlan().Pierces;
		if (!TestEqual(TEXT("Sources stay independent"), Sources.Num(), 3)) return false;
		TestEqual(TEXT("Priority before item ID"), Sources[0].ItemId, Added->ItemId);
		TestEqual(TEXT("Stable effect key order"), Sources[0].Effect.EffectKey, FName(TEXT("A")));
		TestEqual(TEXT("Second effect"), Sources[1].Effect.EffectKey, FName(TEXT("B")));
		TestEqual(TEXT("Stacks affect this source"), Sources[0].Effect.Count, 2);
		TestEqual(TEXT("Other source retains one use"), Sources[2].Effect.Count, 1);
		return true;
	}

	int32 Changes = 0, Rewards = 0, Copies = 0;
	const auto Changed = Inventory->OnChanged.AddLambda([&Changes]() { ++Changes; });
	const auto Granted = Inventory->OnRewardGranted.AddLambda([&Rewards, &Copies](const UOrthogonalItemDefinition&, int32 Count)
	{
		++Rewards;
		Copies += Count;
	});
	const auto Initial = Inventory->GetPlan();
	TestTrue(TEXT("Grant two pierce copies"), Inventory->ApplyChange(Pierce, 2, EChange::Reward));
	TestTrue(TEXT("Grant unique fan"), Inventory->ApplyChange(Multi, 1, EChange::Reward));
	const auto Before = Inventory->GetPlan();
	const uint32 Revision = Inventory->GetRevision();
	if (!TestEqual(TEXT("Merged pierce entry"), Before.Pierces.Num(), 1)) return false;
	TestEqual(TEXT("Two copies grant two uses"), Before.Pierces[0].Effect.Count, 2);
	TestEqual(TEXT("Definition unchanged"), Pierce->Effects[0].Count, 1);
	if (Parameters == TEXT("RejectedChanges"))
	{
		TestFalse(TEXT("Missing definition"), Inventory->ApplyChange(nullptr, 1, EChange::Reward));
		TestFalse(TEXT("Unique duplicate"), Inventory->ApplyChange(Multi, 1, EChange::Reward));
		TestFalse(TEXT("Empty change"), Inventory->ApplyChange(Pierce, 0, EChange::Debug));
		TestFalse(TEXT("Reward cannot remove"), Inventory->ApplyChange(Pierce, -1, EChange::Reward));
		TestFalse(TEXT("Cannot overdraw"), Inventory->ApplyChange(Pierce, -3, EChange::Debug));
		TestFalse(TEXT("Stack count cannot overflow"), Inventory->ApplyChange(Pierce, MAX_int32, EChange::Debug));
		auto* Invalid = DuplicateObject(Pierce, GetTransientPackage());
		Invalid->ItemId = TEXT("Invalid");
		Invalid->Effects[0].Count = 2;
		TestFalse(TEXT("Source uses cannot overflow"), Inventory->ApplyChange(Invalid, MAX_int32, EChange::Debug));
		const auto Duplicate = Invalid->Effects[0];
		Invalid->Effects.Add(Duplicate);
		TestFalse(TEXT("Duplicate effect key"), Inventory->ApplyChange(Invalid, 1, EChange::Debug));
		TestTrue(TEXT("Failed changes preserve plan and revision"), Inventory->GetPlan() == Before && Inventory->GetRevision() == Revision);
		TestEqual(TEXT("Count preserved"), Inventory->GetCount(Pierce->ItemId), 2);
		TestEqual(TEXT("No new item"), Inventory->GetItems().Num(), 2);
		TestEqual(TEXT("Only successful changes notified"), Changes, 2);
	}
	else
	{
		TestTrue(TEXT("Remove one"), Inventory->ApplyChange(Pierce, -1, EChange::Debug));
		TestEqual(TEXT("One copy remains"), Inventory->GetCount(Pierce->ItemId), 1);
		if (!TestEqual(TEXT("One source remains"), Inventory->GetPlan().Pierces.Num(), 1)) return false;
		TestEqual(TEXT("One use remains"), Inventory->GetPlan().Pierces[0].Effect.Count, 1);
		TestEqual(TEXT("Previous plan remains a snapshot"), Before.Pierces[0].Effect.Count, 2);
		TestTrue(TEXT("Remove last"), Inventory->ApplyChange(Pierce, -1, EChange::Debug));
		TestTrue(TEXT("No stale pierce"), Inventory->GetPlan().Pierces.IsEmpty());
		TestTrue(TEXT("Debug grant"), Inventory->ApplyChange(Pierce, 1, EChange::Debug));
		TestTrue(TEXT("Retains first acquisition order"), Inventory->GetItems()[0].Definition == Pierce);
		TestTrue(TEXT("Clear all"), Inventory->Clear());
		TestTrue(TEXT("Empty inventory restores base"), Inventory->GetItems().IsEmpty() && Inventory->GetPlan() == Initial);
		TestTrue(TEXT("Revision per commit"), Inventory->GetRevision() == Revision + 4);
		TestEqual(TEXT("Every commit notified once"), Changes, 6);
	}
	TestEqual(TEXT("Only reward grants emit events"), Rewards, 2);
	TestEqual(TEXT("Reward events report actual new copies"), Copies, 3);
	Inventory->OnChanged.Remove(Changed);
	Inventory->OnRewardGranted.Remove(Granted);
	return true;
}

#endif
