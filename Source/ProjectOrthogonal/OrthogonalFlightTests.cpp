#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalInventoryComponent.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalFlightTest, "ProjectOrthogonal.Combat.Flight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalFlightTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("FanSnapshot"), TEXT("PierceStepEquivalence"), TEXT("RangeAndSpeed"),
		TEXT("ContactAtLimit"), TEXT("NoWallTarget") };
	Commands = Names;
}

bool FOrthogonalFlightTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(0, 0, 98.15), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player"), Player)) return false;
	Player->GetCharacterMovement()->DisableMovement();
	auto* Source = Player->GetCombat();
	const FVector Origin(0., 0., 147.15);
	auto SpawnBolt = [&]()
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = Player;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<AOrthogonalBolt>(Origin, FRotator::ZeroRotator, Spawn);
	};
	auto SpawnTarget = [World](double X)
	{
		auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(X, 0., 0.), FRotator::ZeroRotator);
		return CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
	};

	if (Parameters == TEXT("FanSnapshot"))
	{
		auto* Inventory = Player->GetInventory();
		for (const TCHAR* Id : { TEXT("Multishot"), TEXT("Pierce") })
		{
			const FString Path = FString::Printf(TEXT("/Game/Combat/Items/DA_%s.DA_%s"), Id, Id);
			auto* Item = LoadObject<UOrthogonalItemDefinition>(nullptr, *Path);
			if (!TestTrue(*Path, Inventory->ApplyChange(Item, 1, EOrthogonalItemChange::Debug))) return false;
		}
		const uint32 Revision = Inventory->GetRevision();
		auto* Near = SpawnTarget(116.);
		TArray<AOrthogonalBolt*> Bolts;
		const auto Handle = Near->OnHit.AddLambda([&](const FOrthogonalHit& Hit)
		{
			Bolts.Add(CastChecked<AOrthogonalBolt>(Hit.Attack.Context.GetEffectCauser()));
			if (Bolts.Num() == 1)
			{
				// Synchronous muzzle impact changes the build before the second branch even exists.
				Inventory->Clear();
				Source->SetNumericAttributeBase(UOrthogonalAttributeSet::GetAttackPowerAttribute(), 20.f);
			}
		});
		Player->Shoot();
		if (!TestEqual(TEXT("Three immediate impacts from one shot"), Bolts.Num(), 3)) return false;
		TestEqual(TEXT("Fan dealt 3 x 10.5"), Near->GetStats().GetHealth(), 68.5f);
		const uint64 AttackId = Bolts[0]->GetAttack().AttackId;
		TSet<uint64> BranchIds;
		for (int32 I = 0; I < 3; ++I)
		{
			auto* Bolt = Bolts[I];
			const auto& Shot = Bolt->GetAttack();
			BranchIds.Add(Shot.BranchId);
			TestTrue(TEXT("Shared attack identity"), AttackId != 0 && Shot.AttackId == AttackId);
			TestEqual(TEXT("Original revision"), Bolt->GetFlight().Revision, Revision);
			TestEqual(TEXT("Attack power locked once"), Shot.Damage, 10.5f);
			const FVector Direction = FRotator(0., (I - 1) * 12., 0.).Vector();
			TestTrue(TEXT("Heading"), Shot.Direction.Equals(Direction, .001));
			TestTrue(TEXT("Independent muzzle rays"), Bolt->GetActorLocation().Equals(Origin + Direction * 54., .01));
			Bolt->AdvanceDistance(32.);
			TestTrue(TEXT("Each shot pierced independently"), Bolt->GetEndReason() == EOrthogonalBoltEnd::None);
		}
		TestEqual(TEXT("Unique branch identities"), BranchIds.Num(), 3);
		TestEqual(TEXT("Still overlapping the muzzle target"), Bolts.Num(), 3);
		Player->Shoot();
		Near->OnHit.Remove(Handle);
		if (!TestEqual(TEXT("Next shot is a single bolt"), Bolts.Num(), 4)) return false;
		TestTrue(TEXT("New attack"), Bolts.Last()->GetAttack().AttackId != AttackId);
		TestEqual(TEXT("Next shot uses updated attack power"), Near->GetStats().GetHealth(), 48.5f);
		TestTrue(TEXT("Next shot has no pierce"), Bolts.Last()->GetEndReason() == EOrthogonalBoltEnd::Target);
		return true;
	}

	auto Plan = MakeShared<FOrthogonalAttackPlan>();
	if (Parameters == TEXT("PierceStepEquivalence"))
	{
		auto& Pierce = Plan->Pierces.AddDefaulted_GetRef();
		Pierce.Effect.Kind = EOrthogonalItemEffectKind::Pierce;
		Pierce.Effect.Count = 2;
		TArray<int32> Order;
		// Spawn in reverse distance order. The first plate starts inside the 54 cm muzzle segment.
		for (const int32 X : { 478, 290, 116 })
		{
			SpawnTarget(X)->OnHit.AddLambda([&Order, X](const FOrthogonalHit&) { Order.Add(X); });
		}
		double EndX = 0.;
		for (const bool bSmallSteps : { false, true })
		{
			Order.Reset();
			auto* Bolt = SpawnBolt();
			Bolt->Launch(Source->CaptureAttack(*Bolt), FVector(54., 0., Origin.Z), Plan);
			TestEqual(TEXT("First impact synchronous"), Order.Num(), 1);
			const int32 Steps = bSmallSteps ? 78 : 1;
			for (int32 I = 0; I < Steps; ++I) Bolt->AdvanceDistance(546. / Steps);
			TestTrue(TEXT("No repeats, no skipped targets"), Order == TArray<int32>{116, 290, 478});
			TestTrue(TEXT("Stops on third target"), Bolt->GetEndReason() == EOrthogonalBoltEnd::Target);
			TestEqual(TEXT("All uses spent"), Bolt->GetFlight().Pierce.Index, 1);
			if (!bSmallSteps) EndX = Bolt->GetActorLocation().X;
			TestTrue(TEXT("Same stopping point"), FMath::IsNearlyEqual(EndX, Bolt->GetActorLocation().X, .01));
		}
		return true;
	}

	auto& Bounce = Plan->Ricochets.AddDefaulted_GetRef();
	Bounce.Effect.Kind = EOrthogonalItemEffectKind::Ricochet;
	if (Parameters == TEXT("RangeAndSpeed"))
	{
		for (float Speed : { 3500.f, 875.f })
		{
			auto* Bolt = SpawnBolt();
			Bolt->FindComponentByClass<UProjectileMovementComponent>()->InitialSpeed = Speed;
			int32 Ends = 0;
			double EndX = 0.;
			Bolt->OnEnded.AddLambda([&](const FOrthogonalAttack&, EOrthogonalBoltEnd Reason)
			{
				++Ends;
				EndX = Bolt->GetActorLocation().X;
				TestTrue(TEXT("Ordinary range expiry"), Reason == EOrthogonalBoltEnd::Range);
			});
			Bolt->Launch(Source->CaptureAttack(*Bolt), FVector(54., 0., Origin.Z), Plan);
			int32 Frames = 0;
			while (Ends == 0 && Frames < 160)
			{
				TestWorld.TickTestWorld(.02f);
				++Frames;
			}
			if (!TestEqual(TEXT("Exactly one expiry"), Ends, 1)) return false;
			TestTrue(TEXT("Speed changes travel time"), FMath::Abs(Frames * .02 * Speed - 2625.) <= .021 * Speed);
			TestTrue(TEXT("Full range includes muzzle"), FMath::IsNearlyEqual(EndX, AOrthogonalBolt::FullRange, .01));
		}
		return true;
	}

	auto* Bolt = SpawnBolt();
	if (Parameters == TEXT("ContactAtLimit"))
	{
		// Plate radius 75 + bolt radius 8. A nearby second target would allow a bounce if range were reset.
		auto* Far = SpawnTarget(AOrthogonalBolt::FullRange + 83.);
		World->SpawnActor<AOrthogonalTrainingTarget>(FVector(2500., 220., 0.), FRotator::ZeroRotator);
		Bolt->Launch(Source->CaptureAttack(*Bolt), FVector(54., 0., Origin.Z), Plan);
		Bolt->AdvanceDistance(3000.);
		TestEqual(TEXT("Contact at the endpoint still counts"), Far->GetStats().GetHealth(), 85.f);
		TestTrue(TEXT("No extension at the range limit"), Bolt->GetEndReason() == EOrthogonalBoltEnd::Range);
	}
	else
	{
		auto* Barrier = World->SpawnActor<AActor>();
		auto* Wall = NewObject<UBoxComponent>(Barrier);
		Barrier->SetRootComponent(Wall);
		Wall->InitBoxExtent(FVector(1., 200., 150.));
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->SetCollisionObjectType(ECC_WorldStatic);
		Wall->SetWorldLocation(FVector(200., 0., Origin.Z));
		Wall->RegisterComponent();
		Bolt->Launch(Source->CaptureAttack(*Bolt), FVector(600., 0., Origin.Z), Plan);
		TestTrue(TEXT("No target, no bounce"), Bolt->GetEndReason() == EOrthogonalBoltEnd::Wall);
		TestTrue(TEXT("Thin wall blocks"), Bolt->GetActorLocation().X < 200.);
	}
	TestEqual(TEXT("No ricochet spent"), Bolt->GetFlight().Ricochet.Index, 0);
	return true;
}

#endif
