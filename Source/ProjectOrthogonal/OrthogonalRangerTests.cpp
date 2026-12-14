#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalRanger.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalRangerTest, "ProjectOrthogonal.Combat.Ranger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalRangerTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("DirectFire"), TEXT("Sidestep"), TEXT("ClearShot"), TEXT("SourceGone"),
		TEXT("AllyAndCover"), TEXT("FixedRange"), TEXT("KnockbackSweep") };
	Commands = Names;
}

bool FOrthogonalRangerTest::RunTest(const FString& Parameters)
{
	int32 Hits = 0;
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
	auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(550, 0, 98.15), FRotator::ZeroRotator);
	auto* Ranger = World->SpawnActor<AOrthogonalRanger>(FVector(0, 0, 96), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Ranger"), Ranger))
	{
		return false;
	}
	Player->GetCharacterMovement()->DisableMovement();
	auto* Source = CastChecked<UOrthogonalAbilitySystemComponent>(Ranger->GetAbilitySystemComponent());
	auto* Combat = Player->GetCombat();
	const auto& Stats = Combat->GetStats();
	if (Parameters == TEXT("KnockbackSweep"))
	{
		auto* Barrier = World->SpawnActor<AActor>();
		auto* Wall = NewObject<UBoxComponent>(Barrier);
		Barrier->SetRootComponent(Wall);
		Wall->InitBoxExtent(FVector(1, 120, 120));
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->SetWorldLocation(FVector(602, 0, 100));
		Wall->RegisterComponent();

		auto Attack = Source->CaptureAttack(*Ranger);
		Attack.Direction = FVector::ForwardVector;
		Attack.KnockbackDistance = 36.f;
		Attack.Damage = 0.f;
		Combat->ReceiveHit(Attack, FHitResult());
		Advance(6);
		TestEqual(TEXT("Zero damage does not push"), Player->GetActorLocation().X, 550.);
		Attack.Damage = 15.f;
		Combat->ReceiveHit(Attack, FHitResult());
		Advance(6);
		const double Stopped = Player->GetActorLocation().X;
		TestTrue(TEXT("Capsule stops at the wall"), Stopped > 559. && Stopped <= 561.01);
		Attack.Direction = -FVector::ForwardVector;
		Combat->ReceiveHit(Attack, FHitResult());
		Advance(6);
		TestEqual(TEXT("Protected player stays put"), Player->GetActorLocation().X, Stopped);
		TestEqual(TEXT("Only one damaging hit"), Stats.GetHealth(), 85.f);
		return true;
	}
	const TObjectKey<AActor> SourceKey(Ranger);
	Combat->OnDamageReceived.AddLambda([this, SourceKey, &Hits](const FOrthogonalHit& Hit)
	{
		++Hits;
		TestEqual(TEXT("Hostile damage"), Hit.HealthLost, 15.f);
		TestTrue(TEXT("Ranger origin"), Hit.Attack.Originator == SourceKey);
		TestTrue(TEXT("Ranger credit"), Hit.Attack.CreditOwner == SourceKey);
		auto* Bolt = Cast<AOrthogonalBolt>(Hit.Attack.Context.GetEffectCauser());
		TestTrue(TEXT("GAS carrier is the hostile bolt"), Bolt && Bolt->IsHostile() && Hit.Attack.Causer.ResolveObjectPtr() == Bolt);
	});

	auto Fire = [&](float Speed)
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = Ranger;
		const FVector Origin(0, 0, 147);
		auto* Bolt = World->SpawnActor<AOrthogonalBolt>(Origin, FRotator::ZeroRotator, Spawn);
		Bolt->LaunchHostile(Source->CaptureAttack(*Bolt), Origin + FVector(54, 0, 0), Speed);
	};

	if (Parameters == TEXT("AllyAndCover"))
	{
		auto* Ally = World->SpawnActor<AOrthogonalChaser>(FVector(140, 0, 96), FRotator::ZeroRotator);
		auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(300, 0, 0), FRotator::ZeroRotator);
		const auto* DummyASC = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent());
		Fire(620.f);
		Advance(55);
		TestEqual(TEXT("Dummy shelters the player"), Stats.GetHealth(), 100.f);
		TestEqual(TEXT("Hostile shot never damages a dummy"), DummyASC->GetStats().GetHealth(), 100.f);
		Dummy->Destroy();

		auto* Barrier = World->SpawnActor<AActor>();
		auto* Wall = NewObject<UBoxComponent>(Barrier);
		Barrier->SetRootComponent(Wall);
		Wall->InitBoxExtent(FVector(1, 120, 120));
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->SetWorldLocation(FVector(300, 0, 147));
		Wall->RegisterComponent();
		Fire(620.f);
		Advance(55);
		TestEqual(TEXT("Thin wall blocks the shot"), Stats.GetHealth(), 100.f);
		Barrier->Destroy();

		Fire(620.f);
		Advance(55);
		const auto* AllyASC = CastChecked<UOrthogonalAbilitySystemComponent>(Ally->GetAbilitySystemComponent());
		TestEqual(TEXT("Ally unharmed"), AllyASC->GetStats().GetHealth(), 60.f);
		TestEqual(TEXT("Shot passes through ally"), Stats.GetHealth(), 85.f);
		return true;
	}
	if (Parameters == TEXT("FixedRange"))
	{
		// A faster projectile still expires after travelling 1250 cm, including its launch sweep.
		Player->SetActorLocation(FVector(1320, 0, 98.15));
		Fire(1240.f);
		Advance(65);
		TestEqual(TEXT("Beyond range"), Stats.GetHealth(), 100.f);
		Player->SetActorLocation(FVector(1200, 0, 98.15));
		Fire(620.f);
		Advance(110);
		TestEqual(TEXT("Slow bolt reaches the far end of its range"), Stats.GetHealth(), 85.f);
		return true;
	}

	auto HasBolt = [World]()
	{
		for (TActorIterator<AOrthogonalBolt> It(World); It; ++It)
		{
			if (It->IsHostile()) return true;
		}
		return false;
	};
	Ranger->SetTarget(Player);
	if (Parameters == TEXT("ClearShot"))
	{
		Player->SetActorLocation(FVector(900, 0, 98.15));
		Advance(1);
		TestFalse(TEXT("Outside attack range"), HasBolt());
		Player->SetActorLocation(FVector(550, 0, 98.15));
		auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(300, 0, 0), FRotator::ZeroRotator);
		Advance(1);
		TestFalse(TEXT("No shot through cover"), HasBolt());
		Dummy->Destroy();
		Advance(1);
		TestTrue(TEXT("Shoots the first frame the path is clear"), HasBolt());
		return true;
	}

	Advance(1);
	TestFalse(TEXT("Ranger skips windup"), Ranger->IsWindingUp());
	TestTrue(TEXT("Launches a projectile on the first tick"), HasBolt());
	TestEqual(TEXT("No instant damage"), Hits, 0);
	const bool bDodge = Parameters == TEXT("Sidestep");
	if (bDodge)
	{
		Player->SetActorLocation(FVector(550, 180, 98.15));
	}
	else if (Parameters == TEXT("SourceGone"))
	{
		Ranger->Destroy();
	}
	Advance(55);
	TestEqual(TEXT("Impact count"), Hits, bDodge ? 0 : 1);
	TestEqual(TEXT("Player health"), Stats.GetHealth(), bDodge ? 100.f : 85.f);
	if (!bDodge)
	{
		TestTrue(TEXT("Bolt pushes along its travel direction"), FMath::IsNearlyEqual(Player->GetActorLocation().X, 578., .2));
	}
	if (Parameters == TEXT("DirectFire"))
	{
		Advance(79); // 134 ticks (2.68 s) since launch.
		TestFalse(TEXT("No early follow-up shot"), HasBolt());
		TestEqual(TEXT("Only one hit during cooldown"), Hits, 1);
		Advance(4); // Allow the 2.70 s cooldown to expire and the next tick to fire.
		TestTrue(TEXT("Resumes firing at the original cadence"), HasBolt());
	}
	return true;
}

#endif
