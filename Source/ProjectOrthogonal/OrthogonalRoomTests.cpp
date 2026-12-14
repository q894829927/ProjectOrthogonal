#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalChaser.h"
#include "OrthogonalRanger.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCombatRoom.h"
#include "OrthogonalGroundRing.h"
#include "OrthogonalInventoryComponent.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalRoomTest, "ProjectOrthogonal.Combat.Room",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalRoomTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("FourWaves"), TEXT("DeathDuringWarning"), TEXT("DeathBetweenWaves"),
		TEXT("OccupiedSpawn"), TEXT("PartialWave"), TEXT("CrowdProtection"), TEXT("StaggeredWindups"), TEXT("PushResistance"),
		TEXT("RewardRun"), TEXT("RewardPool"), TEXT("ReactionOffers"), TEXT("EmptyPool"), TEXT("SingleOffer"), TEXT("ShockwaveClear"),
		TEXT("DeathBeforeReward"), TEXT("DeathDuringReward"), TEXT("DeathOnGrant") };
	Commands = Names;
}

bool FOrthogonalRoomTest::RunTest(const FString& Parameters)
{
	int32 Spawned = 0, Kills = 0, OfferChanges = 0, Grants = 0;
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	auto Advance = [&TestWorld](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			TestWorld.TickTestWorld(.02f);
		}
	};

	UWorld* World = TestWorld.GetTestWorld();
	auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(-200, 0, 98.15), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	Player->GetCharacterMovement()->DisableMovement();
	auto* Combat = Player->GetCombat();
	auto ChaserASC = [](AOrthogonalChaser* Enemy)
	{
		return CastChecked<UOrthogonalAbilitySystemComponent>(Enemy->GetAbilitySystemComponent());
	};

	if (Parameters == TEXT("PushResistance"))
	{
		const FVector Start(-115, 0, 96);
		auto* Front = World->SpawnActor<AOrthogonalChaser>(Start, FRotator::ZeroRotator);
		auto PushOnce = [&]()
		{
			Front->SetTarget(Player);
			Player->AddMovementInput(FVector::ForwardVector, 1.f, true);
			Player->ConsumeMovementInputVector();
			// Tick only the chaser so movement cannot consume the input a second time.
			Front->Tick(.02f);
			return Front->GetActorLocation().X - Start.X;
		};

		const double Alone = PushOnce();
		Front->SetTarget(nullptr); // Reset the windup started by the first tick.
		Front->SetActorLocation(Start);
		auto* Ally = World->SpawnActor<AOrthogonalChaser>(Start + FVector(0, 110, 0), FRotator::ZeroRotator);
		Ally->SetTarget(Player);
		const double Together = PushOnce();
		TestTrue(TEXT("A lone chaser yields to forward movement"), Alone > 0.);
		TestTrue(TEXT("A nearby ally reduces push without blocking it"), Together > 0. && Together < Alone);
		return true;
	}

	if (Parameters == TEXT("CrowdProtection") || Parameters == TEXT("StaggeredWindups"))
	{
		auto* A = World->SpawnActor<AOrthogonalChaser>(FVector(-200, -110, 96), FRotator::ZeroRotator);
		auto* B = World->SpawnActor<AOrthogonalChaser>(FVector(-200, 110, 96), FRotator::ZeroRotator);
		A->SetTarget(Player);
		B->SetTarget(Player);
		if (Parameters == TEXT("StaggeredWindups"))
		{
			int32 FirstA = 0, FirstB = 0;
			for (int32 Frame = 1; Frame <= 125 && (!FirstA || !FirstB); ++Frame)
			{
				Advance(1);
				if (!FirstA && A->IsWindingUp()) FirstA = Frame;
				if (!FirstB && B->IsWindingUp()) FirstB = Frame;
			}
			TestTrue(TEXT("Both chasers get a turn"), FirstA && FirstB);
			TestTrue(TEXT("Equal distance does not synchronize windups"), FirstA != FirstB);
			return true;
		}

		auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(-200, 460, 0), FRotator::ZeroRotator);
		Combat->ReceiveHit(ChaserASC(A)->CaptureAttack(*A), FHitResult());
		Combat->ReceiveHit(ChaserASC(B)->CaptureAttack(*B), FHitResult());
		TestEqual(TEXT("Two same-frame strikes deal 15 total"), Combat->GetStats().GetHealth(), 85.f);
		// Passage must work in the damage frame, before either chaser ticks.
		for (double Y : { -110., 110. })
		{
			const FVector Center(-200, Y, 98.15);
			Player->SetActorLocation(Center, true);
			TestTrue(TEXT("Player sweeps through each chaser"), Player->GetActorLocation().Equals(Center, .1));
		}
		FHitResult Block;
		Player->AddActorWorldOffset(FVector(0, 500, 0), true, &Block);
		TestTrue(TEXT("Training target still blocks"), Block.bBlockingHit && Block.GetActor() == Dummy);
		Advance(32);
		TestFalse(TEXT("Protection ended"), Combat->IsProtected());
		Player->AddActorWorldOffset(FVector(0, -600, 0), true, &Block);
		TestTrue(TEXT("Chasers block again"), Block.bBlockingHit && (Block.GetActor() == A || Block.GetActor() == B));
		return true;
	}

	auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(0, 800, 0), FRotator::ZeroRotator);
	auto* DummyASC = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
	auto* Room = World->SpawnActor<AOrthogonalCombatRoom>();
	auto* Inventory = Player->GetInventory();
	const bool bReactionOffers = Parameters == TEXT("ReactionOffers");
	const bool bRewardRun = Parameters == TEXT("RewardRun");
	const bool bEmpty = Parameters == TEXT("EmptyPool");
	const bool bSingle = Parameters == TEXT("SingleOffer");
	const TArray<FName> Route = { TEXT("Pierce"), TEXT("Ricochet"), TEXT("Split") };
	Room->SetRewardSeed(408);
	TArray<const TCHAR*> PoolIds = { TEXT("Multishot"), TEXT("Pierce"), TEXT("Ricochet"), TEXT("Split"), TEXT("Shockwave") };
	if (bReactionOffers) PoolIds.Append({ TEXT("Ember"), TEXT("Venom"), TEXT("Rupture"), TEXT("Fuse") });
	for (const TCHAR* Id : PoolIds)
	{
		if (bEmpty || (bSingle && FName(Id) != TEXT("Multishot")) || (bRewardRun && !Route.Contains(FName(Id)))) continue;
		const FString Path = FString::Printf(TEXT("/Game/Combat/Items/DA_%s.DA_%s"), Id, Id);
		auto* Definition = LoadObject<UOrthogonalItemDefinition>(nullptr, *Path);
		if (!TestNotNull(*Path, Definition)) return false;
		Room->ItemPool.Add(Definition);
	}
	using EPhase = EOrthogonalRoomPhase;
	auto Await = [&](EPhase Phase)
	{
		for (int32 Frame = 0; Frame < 150 && Room->GetPhase() != Phase; ++Frame)
		{
			Advance(1);
		}
		return Room->GetPhase() == Phase;
	};
	auto Lose = [&]()
	{
		const int32 Before = Spawned;
		FOrthogonalAttack Fatal = DummyASC->CaptureAttack(*Dummy);
		Fatal.Damage = 100.f;
		Combat->ReceiveHit(Fatal, FHitResult());
		Advance(1);
		TestTrue(TEXT("Death ends the run"), Room->GetPhase() == EPhase::Defeat);
		Advance(200);
		TestTrue(TEXT("Defeat persists past spawn timers"), Room->GetPhase() == EPhase::Defeat);
		TestEqual(TEXT("No post-death spawns"), Spawned, Before);
	};

	Combat->OnKill.AddLambda([&Kills](const FOrthogonalHit&) { ++Kills; });
	Room->OnEnemySpawned.AddLambda([&Spawned](AOrthogonalChaser&) { ++Spawned; });
	Room->OnOfferChanged.AddLambda([&OfferChanges]() { ++OfferChanges; });
	Inventory->OnRewardGranted.AddLambda([Room, this, &Grants](const UOrthogonalItemDefinition&, int32 Count)
	{
		Grants += Count;
		TestFalse(TEXT("A grant callback cannot decline the offer again"), Room->TryResolveOffer(Room->GetOfferId(), INDEX_NONE));
	});
	const bool bShockwaveClear = Parameters == TEXT("ShockwaveClear");
	if (bShockwaveClear)
	{
		// Only the first spawn lies in the shot's path. Both are within one shockwave.
		Room->WaveSizes[0] = 2;
		Room->SpawnPoints = { FVector(250, 0, 0), FVector(240, 110, 0) };
	}
	Room->Start(Player);
	if (bReactionOffers)
	{
		auto Play = [&](int32 Seed, const TArray<FName>& Expected)
		{
			Inventory->Clear();
			Room->SetRewardSeed(Seed);
			for (int32 Index = 0; Index < Expected.Num(); ++Index)
			{
				Room->Choices.Reset();
				Room->DrawChoices();
				const auto& Options = Room->GetChoices();
				if (!TestEqual(TEXT("Three offers"), Options.Num(), 3)) return false;
				if (Index < 2)
				{
					TestFalse(TEXT("No trigger-only item before its prerequisites"), Options.ContainsByPredicate(
						[](const auto& Choice) { return Choice->ItemId == TEXT("Fuse"); }));
				}
				if (!TestEqual(*FString::Printf(TEXT("Seed %d draw %d"), Seed, Index), Options[0]->ItemId, Expected[Index])) return false;
				if (!TestTrue(TEXT("Grant first option"), Inventory->ApplyChange(Options[0], 1, EOrthogonalItemChange::Debug))) return false;
			}
			return true;
		};
		return Play(151, { TEXT("Ember"), TEXT("Rupture"), TEXT("Fuse") }) &&
			Play(562, { TEXT("Venom"), TEXT("Rupture"), TEXT("Fuse") }) && Play(91, Route);
	}
	TestEqual(TEXT("Default wave count"), Room->GetWaveCount(), 4);
	TestTrue(TEXT("Starts with spawn warning"), Room->GetPhase() == EPhase::Warning);
	if (bShockwaveClear)
	{
		if (!TestTrue(TEXT("Both enemies spawn"), Await(EPhase::Fighting) && Room->GetEnemies().Num() == 2)) return false;
		const auto* Pulse = Room->ItemPool.FindByPredicate([](const auto& Item) { return Item->ItemId == TEXT("Shockwave"); });
		if (!TestTrue(TEXT("Enable shockwave"), Pulse && Inventory->ApplyChange(Pulse->Get(), 1, EOrthogonalItemChange::Debug))) return false;
		Combat->OnKill.AddLambda([Room, this](const FOrthogonalHit&)
		{
			TestTrue(TEXT("Kill credit precedes the offer"), Room->GetPhase() == EPhase::Fighting && Room->GetOfferId() == 0);
		});
		FActorSpawnParameters Spawn;
		Spawn.Owner = Player;
		const FVector Start(-200, 0, 147);
		auto* Bolt = World->SpawnActor<AOrthogonalBolt>(Start, FRotator::ZeroRotator, Spawn);
		if (!TestNotNull(TEXT("Player projectile"), Bolt)) return false;
		auto Launch = Combat->CaptureAttack(*Bolt);
		Launch.Damage = 200.f;
		Bolt->Launch(Launch, Start + FVector(54, 0, 0), Inventory->CapturePlan(), Inventory->GetRevision());
		Bolt->AdvanceDistance(500.);
		TestEqual(TEXT("Direct and secondary kills both credited"), Kills, 2);
		TestEqual(TEXT("Last two slots cleared"), Room->GetRemainingCount(), 0);
		TestEqual(TEXT("No offer during the shot"), OfferChanges, 0);
		Advance(3);
		TestTrue(TEXT("Exactly one pending offer survives multiple ticks"), Room->GetPhase() == EPhase::RewardChoice && OfferChanges == 1);
		TestTrue(TEXT("Single claim"), Room->TryResolveOffer(Room->GetOfferId(), 0));
		TestTrue(TEXT("One reward and one close"), Grants == 1 && OfferChanges == 2 && Room->GetPhase() == EPhase::Intermission);
		return true;
	}
	if (Parameters == TEXT("RewardPool"))
	{
		Room->DrawChoices();
		const auto First = Room->GetChoices();
		if (!TestEqual(TEXT("Three slots available"), First.Num(), 3)) return false;
		TestTrue(TEXT("No repeats within an offer"), First[0] != First[1] && First[0] != First[2] && First[1] != First[2]);
		Room->Choices.Reset();
		Room->ItemPool.Swap(0, 4);
		Room->ItemPool.Swap(1, 3);
		Room->SetRewardSeed(408);
		Room->DrawChoices();
		TestTrue(TEXT("Asset order does not affect seeded draws"), First == Room->GetChoices());

		auto* Active = Room->ItemPool[1].Get();
		const auto Locked = Active->GetMechanicTags();
		Room->ItemPool = { Active };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			auto* Dormant = DuplicateObject(Active, Room);
			Dormant->ItemId = FName(*FString::Printf(TEXT("Dormant%d"), Index));
			Dormant->RequiredActiveTags = Locked;
			Dormant->OfferWeight = 1000000.f;
			Room->ItemPool.Add(Dormant);
		}
		Room->Choices.Reset();
		Room->SetRewardSeed(408);
		Room->DrawChoices();
		TestTrue(TEXT("First reward includes an immediately usable option"), Room->GetChoices().Contains(Active));
		Room->Choices.Reset();
		Room->SetRewardSeed(408);
		Room->LastOfferId = 1;
		Room->DrawChoices();
		TestFalse(TEXT("Later offers respect the original draw"), Room->GetChoices().Contains(Active));
		Room->Choices.Reset();
		Room->ItemPool[1]->RequiredOfferTags = Locked;
		Room->ItemPool[2]->OfferWeight = 0.f;
		Room->ItemPool[3]->RepeatWeight = 0.f;
		TestTrue(TEXT("Own third dormant item"), Inventory->ApplyChange(Room->ItemPool[3], 1, EOrthogonalItemChange::Debug));
		Room->DrawChoices();
		TestTrue(TEXT("Locked, disabled and non-repeatable entries excluded"),
			Room->GetChoices().Num() == 1 && Room->GetChoices()[0] == Active);
		Room->Choices.Reset();
		return true;
	}
	const bool bPartialWave = Parameters == TEXT("PartialWave");
	if (Parameters == TEXT("OccupiedSpawn") || bPartialWave)
	{
		FOrthogonalAttack Lethal = Combat->CaptureAttack(*Player);
		Lethal.Damage = 60.f;
		if (bPartialWave)
		{
			if (!TestTrue(TEXT("First wave begins"), Await(EPhase::Fighting))) return false;
			ChaserASC(Room->GetEnemies()[0].Get())->ReceiveHit(Lethal, FHitResult());
			if (!TestTrue(TEXT("First offer"), Await(EPhase::RewardChoice))) return false;
			TestTrue(TEXT("Decline before relocation"), Room->TryResolveOffer(Room->GetOfferId(), INDEX_NONE));
			if (!TestTrue(TEXT("Second wave warning"), Await(EPhase::Warning))) return false;
		}
		auto VisibleMarker = [Room]() -> UOrthogonalGroundRing*
		{
			TInlineComponentArray<UOrthogonalGroundRing*> Rings(Room);
			for (auto* Ring : Rings)
			{
				if (Ring->IsVisible()) return Ring;
			}
			return nullptr;
		};
		auto* Initial = VisibleMarker();
		if (!TestNotNull(TEXT("Initial warning"), Initial)) return false;
		// The room reuses its marker, so retain the original position by value.
		const FVector Original = Initial->GetComponentLocation();
		Player->SetActorLocation(FVector(Original.X, Original.Y, Player->GetActorLocation().Z));
		Advance(65);
		TestEqual(TEXT("No spawn on the player"), Spawned, bPartialWave ? 3 : 0);
		if (bPartialWave)
		{
			const auto Active = Room->GetEnemies();
			if (!TestEqual(TEXT("Other slots spawn on time"), Active.Num(), 2)) return false;
			for (const auto& Enemy : Active)
			{
				ChaserASC(Enemy.Get())->ReceiveHit(Lethal, FHitResult());
			}
			TestEqual(TEXT("Unspawned enemy prevents premature clear"), Room->GetRemainingCount(), 1);
		}
		TestTrue(TEXT("New warning precedes relocation"), Room->GetPhase() == EPhase::Warning);
		auto* Replacement = VisibleMarker();
		if (!TestNotNull(TEXT("Replacement warning"), Replacement)) return false;
		const FVector Marked = Replacement->GetComponentLocation();
		TestTrue(TEXT("Different spawn point"), FVector::Dist2D(Original, Marked) > 1.);
		Room->OnEnemySpawned.AddLambda([this, Marked](AOrthogonalChaser& Enemy)
		{
			TestTrue(TEXT("Spawn matches replacement marker"), FVector::Dist2D(Enemy.GetActorLocation(), Marked) < 1.);
		});
		TestTrue(TEXT("Reassigned wave starts"), Await(EPhase::Fighting));
		TestEqual(TEXT("Exactly one replacement"), Spawned, bPartialWave ? 4 : 1);
		TestEqual(TEXT("One enemy in the room"), Room->GetEnemies().Num(), 1);
		return true;
	}
	FOrthogonalAttack Shot = Combat->CaptureAttack(*Player);
	Shot.Damage = 60.f;
	int32 Wave = 0;
	for (int32 Count : { 1, 3, 6, 10 })
	{
		++Wave;
		if (!TestTrue(TEXT("Warning precedes every wave"), Await(EPhase::Warning))) return false;
		TestEqual(TEXT("Wave number"), Room->GetWaveNumber(), Wave);
		Advance(15);
		TestTrue(TEXT("Spawn warning is visible before combat"), Room->GetPhase() == EPhase::Warning);
		TestEqual(TEXT("No chasers during warning"), Spawned, Kills);
		if (Parameters == TEXT("DeathDuringWarning"))
		{
			Lose();
			return true;
		}
		if (!TestTrue(TEXT("Warning leads to combat"), Await(EPhase::Fighting))) return false;
		TestEqual(TEXT("Live enemies"), Spawned - Kills, Count);
		TestEqual(TEXT("Training target excluded"), Room->GetRemainingCount(), Count);
		// Death callbacks can remove enemies from the room's list during this loop.
		const auto Enemies = Room->GetEnemies();
		if (!TestEqual(TEXT("Spawned chasers"), Enemies.Num(), Count)) return false;
		int32 Rangers = 0;
		for (const auto& Enemy : Enemies)
		{
			Rangers += Enemy->IsA<AOrthogonalRanger>() ? 1 : 0;
		}
		TestEqual(TEXT("Mixed wave composition"), Rangers, Wave - 1);
		FActorSpawnParameters Spawn;
		Spawn.Owner = Enemies.Last().Get();
		auto* PendingBolt = World->SpawnActor<AOrthogonalBolt>(FVector(-500, 0, 147), FRotator::ZeroRotator, Spawn);
		Room->RegisterHostileBolt(*PendingBolt);
		PendingBolt->LaunchHostile(ChaserASC(Enemies.Last().Get())->CaptureAttack(*PendingBolt), FVector(-450, 0, 147), 620.f);
		TestTrue(TEXT("Incoming bolt is in flight"), IsValid(PendingBolt));
		Spawn.Owner = Player;
		auto* PlayerBolt = World->SpawnActor<AOrthogonalBolt>(FVector(-500, 200, 147), FRotator::ZeroRotator, Spawn);
		PlayerBolt->Launch(Combat->CaptureAttack(*PlayerBolt), FVector(-446, 200, 147));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			auto* Enemy = Enemies[Index].Get();
			if (!TestNotNull(TEXT("Live chaser"), Enemy)) return false;
			auto* ASC = ChaserASC(Enemy);
			ASC->ReceiveHit(Shot, FHitResult());
			if (Index == Count - 1)
			{
				ASC->ReceiveHit(Shot, FHitResult());
			}
			TestEqual(TEXT("Each death counted once"), Room->GetRemainingCount(), Count - Index - 1);
		}
		TestFalse(TEXT("Wave clear removes the hostile projectile"), IsValid(PendingBolt));
		TestTrue(TEXT("Clear waits for the kill and remaining effects"), Room->GetPhase() == EPhase::Fighting && IsValid(PlayerBolt));
		TestEqual(TEXT("No offer inside the combat callback"), Room->GetOfferId(), 0);
		if (Parameters == TEXT("DeathBeforeReward"))
		{
			Lose();
			TestEqual(TEXT("Defeat cancels pending clear"), OfferChanges, 0);
			return true;
		}
		const bool bNoChoices = bEmpty || (bSingle && Wave == 2);
		if (bNoChoices) AddExpectedMessagePlain(TEXT("no eligible reward"), ELogVerbosity::Warning);
		Advance(1);
		TestFalse(TEXT("No old player bolt carries into the next phase"), IsValid(PlayerBolt));
		if (bNoChoices)
		{
			TestTrue(TEXT("No candidate skips directly to intermission"), Room->GetPhase() == EPhase::Intermission && !Room->GetOfferId());
			TestTrue(TEXT("Empty pool cannot stall the run"), Await(EPhase::Warning));
			TestEqual(TEXT("Only completed offers count"), Grants, bSingle ? 1 : 0);
			return true;
		}
		if (Wave < 4)
		{
			if (!TestTrue(TEXT("One offer after clearing all slots"), Room->GetPhase() == EPhase::RewardChoice)) return false;
			const int32 Id = Room->GetOfferId();
			const auto Choices = Room->GetChoices();
			if (!TestEqual(TEXT("Limited pool never duplicates choices"), Choices.Num(), bSingle ? 1 : 3)) return false;
			TestEqual(TEXT("One open notification"), OfferChanges, Wave * 2 - 1);
			TestFalse(TEXT("Invalid negative slot"), Room->TryResolveOffer(Id, -2));
			TestFalse(TEXT("Out-of-range slot"), Room->TryResolveOffer(Id, Choices.Num()));
			TestFalse(TEXT("Stale offer"), Room->TryResolveOffer(Id - 1, 0));
			TestFalse(TEXT("Offer blocks room timer without a local HUD"), Room->IsActorTickEnabled());
			if (Parameters == TEXT("DeathDuringReward"))
			{
				Lose();
				TestTrue(TEXT("Defeat closes the menu exactly once"), Room->GetChoices().IsEmpty() && OfferChanges == 2);
				TestFalse(TEXT("Expired reward cannot be claimed"), Room->TryResolveOffer(Id, 0));
				TestEqual(TEXT("No posthumous rewards"), Grants, 0);
				return true;
			}
			if (Parameters == TEXT("DeathOnGrant"))
			{
				FOrthogonalAttack Fatal = DummyASC->CaptureAttack(*Dummy);
				Fatal.Damage = 100.f;
				Inventory->OnItemAcquired.AddLambda([Combat, Fatal](const UOrthogonalItemDefinition&, int32)
				{
					Combat->ReceiveHit(Fatal, FHitResult());
				});
				TestTrue(TEXT("Committed grant"), Room->TryResolveOffer(Id, 0));
				TestTrue(TEXT("Death inside grant overrides intermission"), Room->GetPhase() == EPhase::Defeat &&
					Room->GetChoices().IsEmpty() && OfferChanges == 2 && Grants == 1);
				return true;
			}
			int32 Choice = INDEX_NONE;
			if (bRewardRun)
			{
				Choice = Choices.IndexOfByPredicate([&](const auto& Item) { return Item->ItemId == Route[Wave - 1]; });
				if (!TestTrue(TEXT("Requested item in preconfigured pool"), Choice != INDEX_NONE)) return false;
			}
			if (bSingle)
			{
				Choice = 0;
				TestTrue(TEXT("Debug grant fills unique slot"), Inventory->ApplyChange(Choices[0], 1, EOrthogonalItemChange::Debug));
				TestFalse(TEXT("Failed grant does not consume offer"), Room->TryResolveOffer(Id, Choice));
				TestTrue(TEXT("Original candidates preserved"), Room->GetOfferId() == Id && Room->GetChoices() == Choices && Grants == 0);
				TestTrue(TEXT("Make space"), Inventory->ApplyChange(Choices[0], -1, EOrthogonalItemChange::Debug));
			}
			if (!TestTrue(TEXT("Accept or explicitly decline"), Room->TryResolveOffer(Id, Choice))) return false;
			TestFalse(TEXT("Double submit rejected"), Room->TryResolveOffer(Id, Choice));
			TestTrue(TEXT("Resolved offer removed"), Room->GetChoices().IsEmpty() && Room->GetOfferId() == 0);
			TestEqual(TEXT("One close notification"), OfferChanges, Wave * 2);
			TestEqual(TEXT("Only real acquisitions granted"), Grants, Choice == INDEX_NONE ? 0 : Wave);
			if (!TestTrue(TEXT("Intermission after wave"), Await(EPhase::Intermission))) return false;
			Advance(15);
			TestTrue(TEXT("Clear leaves a pause"), Room->GetPhase() == EPhase::Intermission);
			if (Parameters == TEXT("DeathBetweenWaves"))
			{
				Lose();
				return true;
			}
		}
	}
	TestTrue(TEXT("Last clear wins"), Await(EPhase::Victory));
	TestEqual(TEXT("No reward on victory"), OfferChanges, 6);
	TestEqual(TEXT("Run inventory persists for practice"), Inventory->GetItems().Num(), bRewardRun ? 3 : 0);
	if (bRewardRun)
	{
		for (FName ItemId : Route) TestEqual(TEXT("One copy of each intended item"), Inventory->GetCount(ItemId), 1);
	}
	Advance(200);
	TestTrue(TEXT("Victory persists with a live dummy"), Room->GetPhase() == EPhase::Victory && !DummyASC->IsDead());
	TestEqual(TEXT("Exactly twenty kills"), Kills, 20);
	TestEqual(TEXT("No more spawns"), Spawned, 20);
	return true;
}

#endif
