#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalStatus.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalStatusTest, "ProjectOrthogonal.Combat.Status",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalStatusTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("Refresh"), TEXT("Extend"), TEXT("Intensify"), TEXT("Independent"), TEXT("Threshold"), TEXT("Cleanup") };
	Commands = Names;
}

bool FOrthogonalStatusTest::RunTest(const FString& Parameters)
{
	using EEvent = EOrthogonalEvent;
	using EStack = EOrthogonalStacking;
	FOrthogonalStatuses Statuses;
	TArray<EEvent> Events;
	TArray<uint64> Parents;
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	auto* Shooter = World->SpawnActor<AOrthogonalTrainingTarget>();
	auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(300, 0, 0), FRotator::ZeroRotator);
	auto* Carrier = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Shooter"), Shooter) || !TestNotNull(TEXT("Dummy"), Dummy) || !TestNotNull(TEXT("Carrier"), Carrier))
	{
		return false;
	}
	auto* Instigator = CastChecked<UOrthogonalAbilitySystemComponent>(Shooter->GetAbilitySystemComponent());
	auto* Target = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
	auto Advance = [&TestWorld](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame) TestWorld.TickTestWorld(.01f);
	};

	Target->OnFact.AddLambda([this, Target, &Events](const FOrthogonalFact& Fact)
	{
		if (Fact.Type < EEvent::StatusApplied) return;
		TestEqual(TEXT("Status notification sees committed GAS count"), Target->GetGameplayTagCount(Fact.Status), Fact.Stacks);
		TestTrue(TEXT("Every status change has its own event identity"), Fact.EventId != 0 && Fact.EventId != Fact.ParentEventId);
		Events.Add(Fact.Type);
	});
	const TObjectKey<AActor> CarrierId(Carrier);
	Target->OnDamageReceived.AddLambda([this, &Parents, CarrierId](const FOrthogonalHit& Hit)
	{
		TestTrue(TEXT("Periodic source retained after projectile destruction"),
			Hit.Attack.Kind == EOrthogonalAttackKind::Periodic && Hit.Attack.ParentCauser == CarrierId);
		Parents.Add(Hit.ParentEventId);
	});

	FOrthogonalItemEffect Effect;
	Effect.Kind = EOrthogonalItemEffectKind::ApplyStatus;
	Effect.StatusTag = OrthogonalStatusTags::Burning;
	Effect.DurationSeconds = .4f;
	Effect.IntervalSeconds = .2f;
	Effect.Stacking = EStack::Refresh;
	if (Parameters == TEXT("Extend")) Effect.Stacking = EStack::Extend;
	if (Parameters == TEXT("Independent")) Effect.Stacking = EStack::Independent;
	if (Parameters == TEXT("Threshold")) Effect.Stacking = EStack::Threshold;
	if (Parameters == TEXT("Intensify")) Effect.Stacking = EStack::Intensify;
	Effect.Threshold = 3;

	auto Shot = Instigator->CaptureAttack(*Carrier);
	Shot.Damage = 7.f;
	const uint64 FirstId = FOrthogonalAttack::NextId();
	const uint64 SecondId = FOrthogonalAttack::NextId();
	auto First = Shot.MakeArea(Dummy->GetActorLocation(), 1.f, FirstId);
	First.Kind = EOrthogonalAttackKind::Periodic;
	auto Second = Shot.MakeArea(Dummy->GetActorLocation(), 1.f, SecondId);
	Second.Kind = EOrthogonalAttackKind::Periodic;
	Second.Damage = 3.f;

	Statuses.Apply(*Target, First, Effect);
	Carrier->Destroy();
	Advance(10);
	TestTrue(TEXT("No immediate tick"), Parents.IsEmpty());
	if (Parameters == TEXT("Cleanup"))
	{
		Effect.StatusTag = OrthogonalStatusTags::Poisoned;
		Effect.IntervalSeconds = .04f;
		Statuses.Apply(*Target, Second, Effect);
		Advance(6);
		TestTrue(TEXT("Second status can wake the earlier timer"), Parents == TArray<uint64>{SecondId});
		TestWorld.TickTestWorld(.11f);
		TestTrue(TEXT("Late frame catches up both statuses in chronological order"),
			Parents == TArray<uint64>{SecondId, SecondId, FirstId, SecondId, SecondId});
		Statuses.Clear(*Target);
		Advance(50);
		TestEqual(TEXT("Cleanup is silent"), Events.Num(), 4);
		TestEqual(TEXT("No later ticks"), Parents.Num(), 5);
		TestFalse(TEXT("Both tags cleared"), Target->HasMatchingGameplayTag(OrthogonalStatusTags::Burning) ||
			Target->HasMatchingGameplayTag(OrthogonalStatusTags::Poisoned));
		return true;
	}

	const bool bAdd = Effect.Stacking == EStack::Intensify || Effect.Stacking == EStack::Threshold;
	const bool bIndependent = Effect.Stacking == EStack::Independent;
	Effect.Count = bAdd ? 2 : 1;
	Statuses.Apply(*Target, Second, Effect);
	TArray<EEvent> Expected = { EEvent::StatusApplied, EEvent::StatusEntered, EEvent::StatusApplied,
		bAdd || bIndependent ? EEvent::StatusStacked : EEvent::StatusRefreshed };
	if (Effect.Stacking == EStack::Threshold)
	{
		Expected.Add(EEvent::StatusThreshold);
		TestFalse(TEXT("Threshold consumes its stacks immediately"), Target->HasMatchingGameplayTag(Effect.StatusTag));
	}
	else
	{
		TestEqual(TEXT("Stacking strategy"), Target->GetGameplayTagCount(Effect.StatusTag), bAdd ? 3 : bIndependent ? 2 : 1);
		Advance(14);
		if (bAdd)
		{
			TestTrue(TEXT("Both batches keep their original parent"), Parents == TArray<uint64>{FirstId, SecondId});
			TestEqual(TEXT("Original 7 and two new 3-point stacks"), Target->GetStats().GetHealth(), 87.f);
		}
		else
		{
			TestTrue(TEXT("First interval cannot be delayed by a reapplication"),
				Parents == TArray<uint64>{bIndependent ? FirstId : SecondId});
		}
		Advance(21);
		TestEqual(TEXT("Still active after original expiration"),
			Target->GetGameplayTagCount(Effect.StatusTag), bAdd ? 3 : 1);
	}
	Advance(90);
	Expected.Add(EEvent::StatusEnded);
	TestTrue(TEXT("One enter and one final end"), Events == Expected);
	TestFalse(TEXT("Expired tag removed"), Target->HasMatchingGameplayTag(Effect.StatusTag));
	const float Total = Effect.Stacking == EStack::Threshold ? 0.f :
		Effect.Stacking == EStack::Extend ? 12.f : bIndependent ? 20.f : bAdd ? 26.f : 6.f;
	TestEqual(TEXT("Final pulse at expiry is included"), Target->GetStats().GetHealth(), 100.f - Total);
	return true;
}

#endif
