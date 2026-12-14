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
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalRoomTest, "ProjectOrthogonal.Combat.Room",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalRoomTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("FourWaves"), TEXT("DeathDuringWarning"), TEXT("DeathBetweenWaves"),
		TEXT("OccupiedSpawn"), TEXT("PartialWave"), TEXT("CrowdProtection"), TEXT("StaggeredWindups"), TEXT("PushResistance") };
	Commands = Names;
}

bool FOrthogonalRoomTest::RunTest(const FString& Parameters)
{
	int32 Spawned = 0, Kills = 0;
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
	Room->Start(Player);
	TestEqual(TEXT("Default wave count"), Room->GetWaveCount(), 4);
	TestTrue(TEXT("Starts with spawn warning"), Room->GetPhase() == EPhase::Warning);
	const bool bPartialWave = Parameters == TEXT("PartialWave");
	if (Parameters == TEXT("OccupiedSpawn") || bPartialWave)
	{
		FOrthogonalAttack Lethal = Combat->CaptureAttack(*Player);
		Lethal.Damage = 60.f;
		if (bPartialWave)
		{
			if (!TestTrue(TEXT("First wave begins"), Await(EPhase::Fighting))) return false;
			ChaserASC(Room->GetEnemies()[0].Get())->ReceiveHit(Lethal, FHitResult());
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
		if (Wave < 4)
		{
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
	Advance(200);
	TestTrue(TEXT("Victory persists with a live dummy"), Room->GetPhase() == EPhase::Victory && !DummyASC->IsDead());
	TestEqual(TEXT("Exactly twenty kills"), Kills, 20);
	TestEqual(TEXT("No more spawns"), Spawned, 20);
	return true;
}

#endif
