#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalBolt.h"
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

	Target->OnHit.AddLambda([&Hits, Target, bSaveFirstHit](const FOrthogonalHit& Hit)
	{
		++Hits;
		if (bSaveFirstHit && Hits == 1 && Hit.HealthAfter == 0.f)
		{
			Target->SetNumericAttributeBase(UOrthogonalAttributeSet::GetHealthAttribute(), 1.f);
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
		Target->ReceiveHit(Shot, FHitResult());
		const float ExpectedHealth = bSaveFirstHit && Index == 1 ? 1.f : FMath::Max(0.f, Before - 15.f);
		TestEqual(TEXT("Health after hit"), Target->GetStats().GetHealth(), ExpectedHealth);
		TestEqual(TEXT("Actual health lost before on-hit recovery"), LastDamage, FMath::Min(Before, 15.f));
		TestEqual(TEXT("Consumed incoming damage"), Target->GetStats().GetIncomingDamage(), 0.f);
		TestEqual(TEXT("Deaths"), Deaths, Index == ExpectedHits ? 1 : 0);
		TestEqual(TEXT("Kills"), Kills, Index == ExpectedHits ? 1 : 0);
	}

	// A distinct attack in the same frame cannot claim another kill.
	Target->ReceiveHit(Source->CaptureAttack(*Shooter), FHitResult());
	TestEqual(TEXT("Hits until death"), Hits, ExpectedHits);
	TestEqual(TEXT("Damage events"), DamageEvents, ExpectedHits);
	TestEqual(TEXT("Single death"), Deaths, 1);
	TestEqual(TEXT("Single credited kill"), Kills, 1);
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
