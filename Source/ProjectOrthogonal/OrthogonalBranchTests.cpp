#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "EngineUtils.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalHitDetection.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalBranchTest, "ProjectOrthogonal.Combat.Branch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalBranchTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("WallReturn"), TEXT("RicochetPriority"), TEXT("SiblingHits"), TEXT("AreaCredit") };
	Commands = Names;
}

bool FOrthogonalBranchTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(-300, 0, 98), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Shooter"), Player)) return false;
	auto Target = [World](double X, double Y)
	{
		auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(X, Y, 0), FRotator::ZeroRotator);
		return CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
	};
	auto Wall = [World](const FVector& Center, const FVector& Extent)
	{
		auto* Barrier = World->SpawnActor<AActor>();
		auto* Shape = NewObject<UBoxComponent>(Barrier);
		Barrier->SetRootComponent(Shape);
		Shape->InitBoxExtent(Extent);
		Shape->SetCollisionProfileName(TEXT("BlockAll"));
		Shape->SetCollisionObjectType(ECC_WorldStatic);
		Shape->SetWorldLocation(Center);
		Shape->RegisterComponent();
	};
	const FVector Origin(-300, 0, 147);
	FActorSpawnParameters Spawn;
	Spawn.Owner = Player;
	Spawn.Instigator = Player;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Parent = World->SpawnActor<AOrthogonalBolt>(Origin, FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Main shot"), Parent)) return false;
	auto Children = [World, Parent]()
	{
		TArray<AOrthogonalBolt*> Others;
		for (TActorIterator<AOrthogonalBolt> It(World); It; ++It)
		{
			if (*It != Parent) Others.Add(*It);
		}
		return Others;
	};

	// For this axis-aligned shot the first contact is at X=-83, with the surface at X=-75.
	auto* First = Target(0, 0);
	TArray<FOrthogonalHit> Direct;
	First->OnHit.AddLambda([&Direct](const FOrthogonalHit& Hit) { Direct.Add(Hit); });
	auto Plan = MakeShared<FOrthogonalAttackPlan>();
	const auto Shot = Player->GetCombat()->CaptureAttack(*Parent);
	using EKind = EOrthogonalItemEffectKind;
	if (Parameters == TEXT("AreaCredit"))
	{
		auto* Neighbor = Target(-75, 130);
		auto* Covered = Target(-75, -130);
		auto* Fragile = Target(-185, 90);
		auto* Outside = Target(-75, 360);
		Fragile->SetNumericAttributeBase(UOrthogonalAttributeSet::GetHealthAttribute(), 1.f);
		Wall(FVector(-75, -75, 147), FVector(80, 1, 120));

		// Both a second hurtbox and a second route to the same effect must be idempotent.
		auto* Extra = NewObject<UOrthogonalHurtboxComponent>(Neighbor->GetOwner());
		Extra->SetRole(EOrthogonalHurtboxRole::Target);
		Extra->InitBoxExtent(FVector(15));
		Extra->SetWorldLocation(FVector(-75, 130, 147));
		Extra->RegisterComponent();
		FOrthogonalPlanEffect Pulse;
		Pulse.ItemId = TEXT("Shockwave");
		Pulse.Effect.EffectKey = TEXT("PulseOnHit");
		Pulse.Effect.Kind = EKind::Shockwave;
		Pulse.Effect.DamageMultiplier = .4f;
		Pulse.Effect.RadiusCm = 150.f;
		Plan->OnProjectileHit = { Pulse, Pulse };

		TArray<FOrthogonalHit> Nearby, Kills;
		Neighbor->OnHit.AddLambda([&Nearby](const FOrthogonalHit& Hit) { Nearby.Add(Hit); });
		Player->GetCombat()->OnKill.AddLambda([&Kills](const FOrthogonalHit& Hit) { Kills.Add(Hit); });
		Parent->Launch(Shot, Origin + FVector(300, 0, 0), Plan);
		if (!TestEqual(TEXT("Direct victim excluded from pulse"), Direct.Num(), 1) ||
			!TestEqual(TEXT("One hit through duplicate routes"), Nearby.Num(), 1) ||
			!TestEqual(TEXT("One credited kill"), Kills.Num(), 1)) return false;
		TestEqual(TEXT("Direct damage only"), First->GetStats().GetHealth(), 85.f);
		TestEqual(TEXT("Pulse deals 40%"), Neighbor->GetStats().GetHealth(), 94.f);
		TestEqual(TEXT("Wall blocks pulse"), Covered->GetStats().GetHealth(), 100.f);
		TestEqual(TEXT("No area chain to distant target"), Outside->GetStats().GetHealth(), 100.f);
		TestTrue(TEXT("Pulse killed the fragile target"), Kills[0].Target.Get() == Fragile->GetOwner());
		Parent->Destroy();
		const auto& Area = Kills[0].Attack;
		TestTrue(TEXT("Area damage keeps its physical parent identity"), Area.Kind == EOrthogonalAttackKind::Area &&
			Area.ParentCauser == Shot.Causer && Area.ParentBranchId == Shot.BranchId && Area.AttackId == Shot.AttackId);
		TestTrue(TEXT("Player still credited"), Area.CreditOwner == Shot.CreditOwner && Area.Originator == Shot.Originator);
		TestTrue(TEXT("Each target gets a distinct event from the same pulse"),
			Area.BranchId == Nearby[0].Attack.BranchId && Kills[0].EventId != Nearby[0].EventId &&
			Area.ParentEventId == Direct[0].EventId && Nearby[0].ParentEventId == Direct[0].EventId);
		return true;
	}

	const bool bWall = Parameters == TEXT("WallReturn");
	if (bWall || Parameters == TEXT("RicochetPriority"))
	{
		auto& Pass = Plan->Pierces.AddDefaulted_GetRef();
		Pass.ItemId = TEXT("Pierce");
		Pass.Effect.EffectKey = TEXT("PassThrough");
		Pass.Effect.Kind = EKind::Pierce;
		auto& Bounce = Plan->Ricochets.AddDefaulted_GetRef();
		Bounce.ItemId = TEXT("Ricochet");
		Bounce.Effect.EffectKey = TEXT("Redirect");
		Bounce.Effect.Kind = EKind::Ricochet;
	}
	if (Parameters == TEXT("RicochetPriority"))
	{
		// At X=217 the previously pierced target is closer than any unvisited candidate.
		auto* Second = Target(300, 0);
		auto* Hidden = Target(217, -350);
		auto* Far = Target(217, 800);
		auto* Visible = Target(217, 540);
		Wall(FVector(217, -175, 147), FVector(100, 1, 120));
		Parent->Launch(Shot, Origin + FVector(570, 0, 0), Plan);
		TestEqual(TEXT("Pierce first, then bounce"), Second->GetStats().GetHealth(), 85.f);
		TestTrue(TEXT("Bounce updates knockback direction and heading"),
			Parent->GetAttack().Direction.Equals(FVector::RightVector, .001) &&
			Parent->GetActorForwardVector().Equals(FVector::RightVector, .001));
		TestTrue(TEXT("Bounce preserves this step's remaining budget"),
			Parent->GetActorLocation().Equals(FVector(217, 53, 147), .1));
		Parent->AdvanceDistance(800.);
		TestEqual(TEXT("Unvisited target before return"), Direct.Num(), 1);
		TestEqual(TEXT("No hit through wall"), Hidden->GetStats().GetHealth(), 100.f);
		TestEqual(TEXT("Nearest exposed candidate hit"), Visible->GetStats().GetHealth(), 85.f);
		TestEqual(TEXT("Farther candidate untouched"), Far->GetStats().GetHealth(), 100.f);
		return true;
	}

	auto& Split = Plan->OnProjectileHit.AddDefaulted_GetRef();
	Split.ItemId = TEXT("Split");
	Split.Effect.EffectKey = TEXT("ForkOnHit");
	Split.Effect.Kind = EKind::Split;
	Split.Effect.Count = bWall ? 2 : 1;
	Split.Effect.AngleDegrees = bWall ? 35.f : 5.f;
	Split.Effect.DamageMultiplier = .6f;
	if (bWall)
	{
		Wall(FVector(200, 0, 147), FVector(1, 600, 120));
		Parent->Launch(Shot, Origin + FVector(500, 0, 0), Plan);
		if (!TestEqual(TEXT("One outward hit"), Direct.Num(), 1)) return false;
		const auto* Collider = CastChecked<UOrthogonalProjectileCollision>(Parent->GetRootComponent());
		TestTrue(TEXT("Wall restores full range less the remaining step"),
			Collider->RemainingRange > AOrthogonalBolt::FullRange - 25. && Collider->RemainingRange < AOrthogonalBolt::FullRange);
		TestTrue(TEXT("Turns away from wall"), Parent->GetAttack().Direction.X < -.99);
		Parent->AdvanceDistance(200.);
		TestEqual(TEXT("Hitting wall allows a second hit on the first target"), Direct.Num(), 2);
		const auto Pair = Children();
		if (!TestEqual(TEXT("Returning to the same target cannot split again"), Pair.Num(), 2)) return false;
		for (auto* Child : Pair)
		{
			TestTrue(TEXT("Inherits used pierce but retains own bounce"),
				Child->GetFlight().Pierce.Index == 1 && Child->GetFlight().Ricochet.Index == 0);
			TestTrue(TEXT("Starts at contact and waits for its own step"),
				Child->GetActorLocation().Equals(FVector(-83, 0, 147), .1));
			Child->AdvanceDistance(800.);
			TestTrue(TEXT("Each sibling can spend its own bounce"), Child->GetFlight().Ricochet.Index == 1);
		}
		TestEqual(TEXT("Inherited split history suppresses new descendants"), Children().Num(), 2);
		TestEqual(TEXT("Two 15-point and two 9-point hits"), First->GetStats().GetHealth(), 52.f);
		return true;
	}

	// A small fork angle lets both branches reach the same second target in a single simulation step.
	First->SetNumericAttributeBase(UOrthogonalAttributeSet::GetHealthAttribute(), 1.f);
	auto* Second = Target(300, 0);
	TArray<FOrthogonalHit> Hits;
	Second->OnHit.AddLambda([&Hits](const FOrthogonalHit& Hit) { Hits.Add(Hit); });
	Parent->Launch(Shot, Origin + FVector(300, 0, 0), Plan);
	const auto Pair = Children();
	if (!TestEqual(TEXT("One direct hit"), Direct.Num(), 1) ||
		!TestEqual(TEXT("One pair of children"), Pair.Num(), 2)) return false;
	TestEqual(TEXT("Only one HP removed"), Direct[0].HealthLost, 1.f);
	for (auto* Child : Pair)
	{
		const auto& Branch = Child->GetAttack();
		TestEqual(TEXT("Damage is based on parent output"), Branch.Damage, 9.f);
		TestTrue(TEXT("New carrier, same owner and credit"), Child->GetOwner() == Player &&
			Branch.Causer == TObjectKey<AActor>(Child) && Branch.CreditOwner == Shot.CreditOwner);
		TestTrue(TEXT("Fork retains producing event and attack"), Branch.AttackId == Shot.AttackId &&
			Branch.ParentBranchId == Shot.BranchId && Branch.ParentEventId == Direct[0].EventId);
		Child->AdvanceDistance(500.);
	}
	if (!TestEqual(TEXT("Siblings hit independently"), Hits.Num(), 2)) return false;
	TestTrue(TEXT("Sibling branches and hit events are distinct"),
		Hits[0].Attack.BranchId != Hits[1].Attack.BranchId && Hits[0].EventId != Hits[1].EventId);
	TestEqual(TEXT("Combined child damage"), Second->GetStats().GetHealth(), 82.f);
	TestEqual(TEXT("No remaining split opportunity"), Children().Num(), 2);
	return true;
}

#endif
