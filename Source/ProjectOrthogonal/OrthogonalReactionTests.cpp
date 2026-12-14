#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttackPlan.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalHitDetection.h"
#include "OrthogonalTrainingTarget.h"
#include "UObject/UObjectGlobals.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalReactionTest, "ProjectOrthogonal.Combat.Reaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalReactionTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("LethalIgnition"), TEXT("RescueThenBurn"), TEXT("SeparateEntries"),
		TEXT("KillChain"), TEXT("TriggerPaths"), TEXT("InstantCycle"), TEXT("CenterOnKill"), TEXT("StatusCondition") };
	Commands = Names;
}

bool FOrthogonalReactionTest::RunTest(const FString& Parameters)
{
	using EEvent = EOrthogonalEvent;
	using EKind = EOrthogonalAttackKind;
	const bool bRescue = Parameters == TEXT("RescueThenBurn");
	const bool bEntries = Parameters == TEXT("SeparateEntries");
	const bool bChain = Parameters == TEXT("KillChain");
	const bool bPaths = Parameters == TEXT("TriggerPaths");
	const bool bCycle = Parameters == TEXT("InstantCycle");
	const bool bCenter = Parameters == TEXT("CenterOnKill");
	const bool bCondition = Parameters == TEXT("StatusCondition");

	auto Load = [this](const TCHAR* Id)
	{
		const FString Path = FString::Printf(TEXT("/Game/Combat/Items/DA_%s.DA_%s"), Id, Id);
		auto* Item = LoadObject<UOrthogonalItemDefinition>(nullptr, *Path);
		return TestNotNull(*Path, Item) && TestEqual(*Path, Item->Effects.Num(), 1) ? Item : nullptr;
	};
	auto* Ember = Load(TEXT("Ember"));
	auto* Venom = Load(TEXT("Venom"));
	auto* Rupture = Load(TEXT("Rupture"));
	auto* Fuse = Load(TEXT("Fuse"));
	if (!Ember || !Venom || !Rupture || !Fuse) return false;

	TArray<FOrthogonalOwnedItem> Items;
	auto Own = [&Items](UOrthogonalItemDefinition* Item)
	{
		auto& Entry = Items.AddDefaulted_GetRef();
		Entry.Definition = Item;
		Entry.Count = 1;
	};
	if (bCycle)
	{
		// An ordinary hit causes A. Its area can start B, but neither may repeat on this instant path.
		Rupture = DuplicateObject(Rupture, GetTransientPackage());
		Rupture->Effects[0].Trigger = EEvent::Hit;
		auto Echo = Rupture->Effects[0];
		Echo.EffectKey = TEXT("Echo");
		Echo.Trigger = EEvent::AreaHit;
		Rupture->Effects.Add(Echo);
	}
	if (bCondition)
	{
		Rupture = DuplicateObject(Rupture, GetTransientPackage());
		auto& Explosion = Rupture->Effects[0];
		Explosion.RequiredStatus = OrthogonalStatusTags::Burning;
		auto OnContact = Explosion;
		OnContact.EffectKey = TEXT("WhileBurning");
		OnContact.Trigger = EEvent::ProjectileHit;
		Rupture->Effects.Add(OnContact);
	}
	Own(Rupture);
	if (!bChain && !bCycle && !bCenter)
	{
		Own(Ember);
		if (bEntries) Own(Venom);
		if (!bRescue && !bPaths && !bCondition) Own(Fuse);
	}
	if (bPaths)
	{
		auto* Rule = DuplicateObject(Fuse, GetTransientPackage());
		Rule->ItemId = TEXT("RoutingTest");
		Rule->Effects[0].Grants = EEvent::StatusThreshold;
		auto AddEdge = [Rule](FName Key, EEvent From, EEvent To)
		{
			auto Edge = Rule->Effects[0];
			Edge.EffectKey = Key;
			Edge.Trigger = From;
			Edge.Grants = To;
			Rule->Effects.Add(Edge);
		};
		AddEdge(TEXT("Indirect"), EEvent::StatusThreshold, EEvent::Kill);
		AddEdge(TEXT("BackEdge"), EEvent::Kill, EEvent::StatusEntered);
		Own(Rule);
	}

	TArray<FOrthogonalHit> Kills;
	int32 Hits = 0;
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(-190, 0, 98), FRotator::ZeroRotator);
	auto* Carrier = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Shooter"), Player) || !TestNotNull(TEXT("Carrier"), Carrier)) return false;
	Player->GetCharacterMovement()->DisableMovement();
	auto* Source = Player->GetCombat();
	auto Shot = Source->CaptureAttack(*Carrier);
	const auto CarrierKey = Shot.Causer;
	auto Build = [&Items, &Shot, this]()
	{
		auto Plan = MakeShared<FOrthogonalAttackPlan>();
		FString Error;
		if (!FOrthogonalAttackPlan::TryBuild(Items, {}, *Plan, Error))
		{
			AddError(Error);
			return false;
		}
		Shot.Plan = Plan;
		return true;
	};
	if (!Build()) return false;

	auto Spawn = [World](double X, float Health)
	{
		auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(X, 0, 0), FRotator::ZeroRotator);
		auto* ASC = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
		ASC->SetNumericAttributeBase(UOrthogonalAttributeSet::GetHealthAttribute(), Health);
		return ASC;
	};
	auto Strike = [&Shot](UOrthogonalAbilitySystemComponent* Target)
	{
		auto* Actor = Target->GetAvatarActor();
		auto* Box = Actor->FindComponentByClass<UOrthogonalHurtboxComponent>();
		return Target->ReceiveHit(Shot, FHitResult(Actor, Box, Box->GetComponentLocation(), -FVector::ForwardVector));
	};
	auto* First = Spawn(0., bEntries || bCycle || bPaths ? 100.f : 15.f);
	auto* Nearby = Spawn(220., bChain ? 18.f : 100.f);
	Source->OnKill.AddLambda([this, First, &Kills](const FOrthogonalHit& Hit)
	{
		Kills.Add(Hit);
		if (Hit.FinalStatuses.HasTagExact(OrthogonalStatusTags::Burning))
		{
			TestTrue(TEXT("Status visible while kill is credited"), First->HasMatchingGameplayTag(OrthogonalStatusTags::Burning));
		}
	});

	if (bCenter)
	{
		// The contact lies 270 cm from Nearby, but the defeated enemy's center is just 220 cm away.
		auto* Actor = First->GetAvatarActor();
		auto* Box = Actor->FindComponentByClass<UOrthogonalHurtboxComponent>();
		const FVector Point = Box->GetComponentLocation() - FVector(50, 0, 0);
		First->ReceiveHit(Shot, FHitResult(Actor, Box, Point, -FVector::ForwardVector));
		TestEqual(TEXT("Death burst uses victim center even on a grazing shot"), Nearby->GetStats().GetHealth(), 82.f);
		return true;
	}
	if (bCondition)
	{
		Strike(First);
		TestEqual(TEXT("Only the kill sees the new ignition"), Nearby->GetStats().GetHealth(), 82.f);
		auto* Other = Spawn(440., 100.f);
		Strike(Other);
		TestEqual(TEXT("A fresh nonlethal ignition cannot qualify its own contact"), Nearby->GetStats().GetHealth(), 82.f);
		Strike(Other);
		TestEqual(TEXT("Next contact sees the previous ignition"), Nearby->GetStats().GetHealth(), 64.f);
		return true;
	}
	if (bChain)
	{
		auto* Third = Spawn(440., 18.f);
		auto* Last = Spawn(660., 100.f);
		Strike(First);
		if (!TestEqual(TEXT("New kills can continue the same effect"), Kills.Num(), 3)) return false;
		TestTrue(TEXT("Each death belongs to a different victim"), First->IsDead() && Nearby->IsDead() && Third->IsDead());
		for (int32 Index = 1; Index < Kills.Num(); ++Index)
		{
			const auto& Kill = Kills[Index];
			TestTrue(TEXT("Each explosion belongs to the previous real kill"),
				Kill.Attack.Kind == EKind::Area && Kill.ParentEventId == Kills[Index - 1].KillEventId);
		}
		TestEqual(TEXT("Last nonlethal explosion"), Last->GetStats().GetHealth(), 82.f);
		TestEqual(TEXT("Player excluded"), Source->GetStats().GetHealth(), 100.f);
		return true;
	}

	if (bCycle)
	{
		for (int32 Index = 1; Index <= 2; ++Index)
		{
			Strike(First);
			TestEqual(TEXT("One direct hit and one independent echo"), First->GetStats().GetHealth(), 100.f - 33.f * Index);
			TestEqual(TEXT("Same burst cannot repeat until a new hit"), Nearby->GetStats().GetHealth(), 100.f - 18.f * Index);
		}
		return true;
	}
	if (bPaths)
	{
		Strike(First);
		TestEqual(TEXT("Transitive route survives cycle"), Nearby->GetStats().GetHealth(), 82.f);
		Own(Fuse);
		if (!Build()) return false;
		Strike(Spawn(440., 100.f));
		TestEqual(TEXT("Diamond routes execute the same instance once"), Nearby->GetStats().GetHealth(), 64.f);
		TestTrue(TEXT("Grant does not fabricate a kill"), Kills.IsEmpty());
		return true;
	}

	First->OnHit.AddLambda([First, &Hits, bRescue](const FOrthogonalHit&)
	{
		++Hits;
		if (bRescue) First->SetNumericAttributeBase(UOrthogonalAttributeSet::GetHealthAttribute(), 4.f);
	});
	const auto Contact = Strike(First);
	TestFalse(TEXT("First damage reads the original target state"), Contact.Hit.BeforeStatuses.HasTagExact(OrthogonalStatusTags::Burning));
	TestTrue(TEXT("Ignition precedes death check"), Contact.Hit.FinalStatuses.HasTagExact(OrthogonalStatusTags::Burning));
	if (bEntries)
	{
		TestEqual(TEXT("Initial fire and poison are separate facts"), Nearby->GetStats().GetHealth(), 64.f);
		const auto Next = Strike(First);
		TestTrue(TEXT("Independent contacts"), Next.Hit.EventId != Contact.Hit.EventId && Hits == 2);
		TestTrue(TEXT("Second contact sees first ignition"), Next.Hit.BeforeStatuses.HasTagExact(OrthogonalStatusTags::Burning));
		TestEqual(TEXT("Poison stacked"), First->GetGameplayTagCount(OrthogonalStatusTags::Poisoned), 2);
		TestEqual(TEXT("Refresh and stack are not new entries"), Nearby->GetStats().GetHealth(), 64.f);
		TestFalse(TEXT("Area is not a projectile"), Nearby->HasMatchingGameplayTag(OrthogonalStatusTags::Burning));
		TestTrue(TEXT("No synthetic kill"), Kills.IsEmpty());
		return true;
	}

	if (bRescue)
	{
		TestTrue(TEXT("Saved before final death"), !Contact.bKilled && First->IsAlive() && Kills.IsEmpty());
		TestEqual(TEXT("No premature kill effect"), Nearby->GetStats().GetHealth(), 100.f);
		Shot.Plan.Reset();
		Carrier->Destroy();
		for (int32 Frame = 0; Frame < 28; ++Frame) TestWorld.TickTestWorld(.02f);
		TestEqual(TEXT("Periodic damage does not emit a contact"), Hits, 1);
		TestEqual(TEXT("Burn kill releases a full-power burst"), Nearby->GetStats().GetHealth(), 82.f);
	}
	else
	{
		TestTrue(TEXT("Projectile is lethal"), Contact.bKilled);
		TestEqual(TEXT("Real entry and kill each activate the burst"), Nearby->GetStats().GetHealth(), 64.f);
	}
	if (!TestEqual(TEXT("Exactly one real kill"), Kills.Num(), 1)) return false;
	const auto& Fatal = Kills[0];
	TestTrue(TEXT("Kill snapshot retains final ignition"), Fatal.FinalStatuses.HasTagExact(OrthogonalStatusTags::Burning));
	TestFalse(TEXT("Final death clears active tags"), First->HasMatchingGameplayTag(OrthogonalStatusTags::Burning));
	TestTrue(TEXT("Lethal origin remains factual"), Fatal.Attack.Kind == (bRescue ? EKind::Periodic : EKind::Projectile));
	if (bRescue)
	{
		TestTrue(TEXT("Periodic damage has no hit event"), !Fatal.EventId && Fatal.DamageEventId);
		TestTrue(TEXT("Expired carrier and source retained"), Fatal.Attack.ParentCauser == CarrierKey &&
			Fatal.Attack.CreditOwner.ResolveObjectPtr() == Player && Fatal.Attack.SourceItemId == FName(TEXT("Ember")));
	}
	return true;
}

#endif
