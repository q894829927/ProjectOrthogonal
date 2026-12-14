#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalCombatTest, "ProjectOrthogonal.Combat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalCombatTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("Health45"), TEXT("Health100"), TEXT("Health300"), TEXT("OnHitSurvival") };
	Commands = { TEXT("45"), TEXT("100"), TEXT("300"), TEXT("Save") };
}

bool FOrthogonalCombatTest::RunTest(const FString& Parameters)
{
	const bool bSaveFirstHit = Parameters == TEXT("Save");
	const int32 Health = bSaveFirstHit ? 15 : FCString::Atoi(*Parameters);
	int32 Hits = 0, DamageEvents = 0, Deaths = 0, Kills = 0;
	float LastDamage = 0.f;

	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game))
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	UWorld* World = TestWorld.GetTestWorld();
	auto* Shooter = World->SpawnActor<AOrthogonalTrainingTarget>();
	auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(300, 0, 0), FRotator::ZeroRotator);
	AActor* Carrier = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Shooter"), Shooter) || !TestNotNull(TEXT("Dummy"), Dummy) ||
		!TestNotNull(TEXT("Carrier"), Carrier))
	{
		return false;
	}

	Dummy->StartingHealth = Health;
	if (!TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	auto* Source = CastChecked<UOrthogonalAbilitySystemComponent>(Shooter->GetAbilitySystemComponent());
	auto* Target = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
	TestEqual(TEXT("Starting health"), Target->GetStats().GetHealth(), float(Health));

	Source->SetNumericAttributeBase(UOrthogonalAttributeSet::GetAttackPowerAttribute(), 15.f);
	const TObjectKey<AActor> CarrierKey(Carrier);
	const FOrthogonalAttack Shot = Source->CaptureAttack(*Carrier);
	Source->SetNumericAttributeBase(UOrthogonalAttributeSet::GetAttackPowerAttribute(), 90.f);
	Carrier->Destroy();
	TestNull(TEXT("Carrier expired before impact"), Shot.Context.GetEffectCauser());

	Target->OnHit.AddLambda([this, &Hits, Target, bSaveFirstHit](const FOrthogonalHit& Hit)
	{
		++Hits;
		if (bSaveFirstHit && Hits == 1 && Hit.HealthAfter == 0.f)
		{
			Target->SetNumericAttributeBase(UOrthogonalAttributeSet::GetHealthAttribute(), 1.f);
			TestFalse(TEXT("Pending death is not targetable yet"), Target->IsAlive());
			const auto Nested = Target->ReceiveHit(Hit.Attack, FHitResult());
			TestTrue(TEXT("Cannot steal kill while pending"), Nested.Status == EOrthogonalHitStatus::InvalidTarget);
		}
	});
	Target->OnDamageReceived.AddLambda([&DamageEvents, &LastDamage](const FOrthogonalHit& Hit)
	{
		++DamageEvents;
		LastDamage = Hit.HealthLost;
	});
	Target->OnDeath.AddLambda([&Deaths](const FOrthogonalHit&) { ++Deaths; });
	Source->OnKill.AddLambda([this, &Kills, Shooter, Dummy, CarrierKey](const FOrthogonalHit& Hit)
	{
		++Kills;
		TestTrue(TEXT("Victim"), Hit.Target.Get() == Dummy);
		TestTrue(TEXT("Originator"), Hit.Attack.Originator.ResolveObjectPtr() == Shooter);
		TestTrue(TEXT("Credit owner"), Hit.Attack.CreditOwner.ResolveObjectPtr() == Shooter);
		TestTrue(TEXT("Retained carrier identity"), Hit.Attack.Causer == CarrierKey);
	});

	const int32 ExpectedHits = bSaveFirstHit ? 2 : FMath::DivideAndRoundUp(Health, 15);
	for (int32 Index = 1; Index <= ExpectedHits; ++Index)
	{
		const float Before = Target->GetStats().GetHealth();
		const auto Result = Target->ReceiveHit(Shot, FHitResult());
		const auto& Hit = Result.Hit;
		TestTrue(TEXT("Accepted exactly once"), Result.Status == EOrthogonalHitStatus::Accepted && Hit.EventId != 0);
		TestEqual(TEXT("Damage snapshot"), Hit.HealthBefore, Before);
		TestEqual(TEXT("Before rescue"), Hit.HealthAfter, FMath::Max(0.f, Before - 15.f));
		TestTrue(TEXT("Hit and damage are distinct"), Hit.DamageEventId != 0 && Hit.DamageEventId != Hit.EventId);
		TestEqual(TEXT("Final death after rescue"), Result.bKilled, Index == ExpectedHits);
		TestEqual(TEXT("Death fact only on death"), Hit.DeathEventId != 0, Result.bKilled);
		TestEqual(TEXT("Kill fact only on credit"), Hit.KillEventId != 0, Result.bKilled);
		TestTrue(TEXT("Death and credit are distinct"), !Result.bKilled || Hit.DeathEventId != Hit.KillEventId);
		const float ExpectedHealth = bSaveFirstHit && Index == 1 ? 1.f : FMath::Max(0.f, Before - 15.f);
		TestEqual(TEXT("Health after hit"), Target->GetStats().GetHealth(), ExpectedHealth);
		TestEqual(TEXT("Actual health lost before on-hit recovery"), LastDamage, FMath::Min(Before, 15.f));
		TestEqual(TEXT("Consumed incoming damage"), Target->GetStats().GetIncomingDamage(), 0.f);
		TestEqual(TEXT("Deaths"), Deaths, Index == ExpectedHits ? 1 : 0);
		TestEqual(TEXT("Kills"), Kills, Index == ExpectedHits ? 1 : 0);
	}

	// A distinct attack in the same frame cannot claim another kill.
	const auto Repeat = Target->ReceiveHit(Source->CaptureAttack(*Shooter), FHitResult());
	TestTrue(TEXT("Dead target is skipped"), Repeat.Status == EOrthogonalHitStatus::InvalidTarget && Repeat.Hit.EventId == 0);
	TestEqual(TEXT("Hits until death"), Hits, ExpectedHits);
	TestEqual(TEXT("Damage events"), DamageEvents, ExpectedHits);
	TestEqual(TEXT("Single death"), Deaths, 1);
	TestEqual(TEXT("Single credited kill"), Kills, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrthogonalHitStatusTest, "ProjectOrthogonal.Combat.HitStatus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FOrthogonalHitStatusTest::RunTest(const FString& Parameters)
{
	int32 Hits = 0, DamageEvents = 0;
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	auto* Source = World->SpawnActor<AOrthogonalTrainingTarget>();
	auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(300, 0, 98), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Source"), Source) || !TestNotNull(TEXT("Player"), Player)) return false;
	auto* Target = Player->GetCombat();
	Target->OnHit.AddLambda([&Hits](const FOrthogonalHit&) { ++Hits; });
	Target->OnDamageReceived.AddLambda([&DamageEvents](const FOrthogonalHit&) { ++DamageEvents; });
	auto Strike = CastChecked<UOrthogonalAbilitySystemComponent>(Source->GetAbilitySystemComponent())->CaptureAttack(*Source);
	const auto Zero = Target->ReceiveHit(Strike, FHitResult());
	TestTrue(TEXT("Zero damage can hit"), Zero.Status == EOrthogonalHitStatus::Accepted && Zero.Hit.EventId != 0);
	TestTrue(TEXT("No damage fact or protection"), Zero.Hit.DamageEventId == 0 && !Target->IsProtected());

	Strike.Damage = 15.f;
	// Reject the actual GAS application without replacing the damage implementation.
	const int32 Blocker = Target->GameplayEffectApplicationQueries.Add(FGameplayEffectApplicationQuery::CreateLambda(
		[](const FActiveGameplayEffectsContainer&, const FGameplayEffectSpec&) { return false; }));
	const auto Failed = Target->ReceiveHit(Strike, FHitResult());
	Target->GameplayEffectApplicationQueries.RemoveAt(Blocker);
	TestTrue(TEXT("Rejected gameplay effect"), Failed.Status == EOrthogonalHitStatus::ApplyFailed && Failed.Hit.EventId == 0);
	const auto Accepted = Target->ReceiveHit(Strike, FHitResult());
	const auto Protected = Target->ReceiveHit(Strike, FHitResult());
	TestTrue(TEXT("Accepted damage"), Accepted.Status == EOrthogonalHitStatus::Accepted && Accepted.Hit.HealthLost == 15.f);
	TestTrue(TEXT("Protection prevents repeat"), Protected.Status == EOrthogonalHitStatus::Protected && Protected.Hit.EventId == 0);
	TestEqual(TEXT("Only accepted hits notify"), Hits, 2);
	TestEqual(TEXT("Only real loss triggers feedback"), DamageEvents, 1);
	TestEqual(TEXT("Only one health deduction"), Target->GetStats().GetHealth(), 85.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrthogonalAttackLineageTest, "ProjectOrthogonal.Combat.AttackLineage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FOrthogonalAttackLineageTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	auto* World = TestWorld.GetTestWorld();
	auto* Shooter = World->SpawnActor<AOrthogonalTrainingTarget>();
	auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(300, 0, 0), FRotator::ZeroRotator);
	auto* Bolt = World->SpawnActor<AActor>();
	auto* Child = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Shooter"), Shooter) || !TestNotNull(TEXT("Dummy"), Dummy) ||
		!TestNotNull(TEXT("Projectile"), Bolt) || !TestNotNull(TEXT("Child"), Child)) return false;
	auto* Source = CastChecked<UOrthogonalAbilitySystemComponent>(Shooter->GetAbilitySystemComponent());
	auto* Target = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
	Source->SetNumericAttributeBase(UOrthogonalAttributeSet::GetAttackPowerAttribute(), 15.f);
	const auto Shot = Source->CaptureAttack(*Shooter);
	const auto Parent = Shot.MakeProjectile(*Bolt, .7f);
	FHitResult Contact;
	Contact.ImpactPoint = FVector(225, 0, 147);
	const auto First = Target->ReceiveHit(Parent, Contact);
	const auto Split = Parent.MakeProjectile(*Child, .6f, First.Hit.EventId);
	TestTrue(TEXT("Child's independent carrier"), Split.Context.GetEffectCauser() == Child && Parent.Context.GetEffectCauser() == Bolt);
	TestTrue(TEXT("Child shares shot"), Split.AttackId == Parent.AttackId && Split.BranchId != Parent.BranchId);
	TestTrue(TEXT("Child inherits damage once"), FMath::IsNearlyEqual(Split.Damage, 6.3f));
	const auto Second = Target->ReceiveHit(Split, Contact);
	const auto Pulse = Split.MakeArea(Contact.ImpactPoint, .4f, Second.Hit.EventId);
	const auto ChildKey = Split.Causer;
	Child->Destroy();
	Contact.ImpactPoint.Y += 100.;
	const auto AreaHit = Target->ReceiveHit(Pulse, Contact);
	TestTrue(TEXT("Area hit accepted"), AreaHit.Status == EOrthogonalHitStatus::Accepted);
	TestTrue(TEXT("Area cannot be mistaken for a projectile"), Pulse.Kind == EOrthogonalAttackKind::Area && !Pulse.Context.GetEffectCauser());
	TestEqual(TEXT("Area inherits shot"), Pulse.AttackId, Shot.AttackId);
	// Multiplying the three per-branch float factors can round differently than a single literal.
	TestEqual(TEXT("15 x 70% x 60% x 40%"), Pulse.Damage, 2.52f, UE_KINDA_SMALL_NUMBER);
	TestTrue(TEXT("Logical carrier records expired parent"), Pulse.ParentBranchId == Split.BranchId && Pulse.ParentCauser == ChildKey);
	TestTrue(TEXT("Stable area source"), Pulse.Origin == AreaHit.Hit.Attack.Context.GetOrigin() && Pulse.Instigator.ResolveObjectPtr() == Shooter);
	TestTrue(TEXT("Distinct causal events"), AreaHit.Hit.EventId != Second.Hit.EventId && AreaHit.Hit.ParentEventId == Second.Hit.EventId
		&& Second.Hit.ParentEventId == First.Hit.EventId);
	const auto* Previous = Second.Hit.Attack.Context.GetHitResult();
	TestTrue(TEXT("Prior impact remains isolated"), Previous && Previous->ImpactPoint.Y == 0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrthogonalCloseHitTest, "ProjectOrthogonal.Combat.CloseRangeSweep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FOrthogonalCloseHitTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	UWorld* World = TestWorld.GetTestWorld();
	auto* Shooter = World->SpawnActor<AOrthogonalTrainingTarget>();
	auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(110, 0, 0), FRotator::ZeroRotator);
	auto* Source = CastChecked<UOrthogonalAbilitySystemComponent>(Shooter->GetAbilitySystemComponent());
	auto* Target = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
	Source->SetNumericAttributeBase(UOrthogonalAttributeSet::GetAttackPowerAttribute(), 15.f);

	// The target is close enough that sweeping to the hands hits it before the first flight tick.
	FActorSpawnParameters Spawn;
	Spawn.Owner = Shooter;
	const FVector Origin(0, 0, 147.15);
	auto* Bolt = World->SpawnActor<AOrthogonalBolt>(AOrthogonalBolt::StaticClass(), Origin, FRotator::ZeroRotator, Spawn);
	Bolt->Launch(Source->CaptureAttack(*Bolt), Origin + FVector(54, 0, 0));
	TestEqual(TEXT("Owner ignored"), Source->GetStats().GetHealth(), 100.f);
	TestEqual(TEXT("Immediate impact"), Target->GetStats().GetHealth(), 85.f);
	TestWorld.TickTestWorld(.02f);
	TestEqual(TEXT("No second impact on movement tick"), Target->GetStats().GetHealth(), 85.f);
	return true;
}

#endif
