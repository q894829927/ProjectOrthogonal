#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalHitDetection.h"
#include "OrthogonalInventoryComponent.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrthogonalFlightProfileTest, "ProjectOrthogonal.Combat.Flight.Profile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FOrthogonalFlightProfileTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 8008;
	constexpr int32 Shots = 20;
	constexpr int32 FramesPerShot = 8;
	constexpr int32 Frames = Shots * FramesPerShot;
	constexpr float Step = .02f;
	for (const bool bEquipped : { false, true })
	{
		int32 Hits = 0, AreaHits = 0;
		FTestWorldWrapper TestWorld;
		if (!TestWorld.CreateTestWorld(EWorldType::Game))
		{
			TestWorld.ForwardErrorMessages(this);
			return false;
		}
		UWorld* World = TestWorld.GetTestWorld();
		auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(0, 0, 98.15), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Player"), Player)) return false;
		// All three fan rays reach a target. The backstop exercises returns through the line.
		for (int32 Lane = -1; Lane <= 1; ++Lane)
		{
			auto* Target = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(560, Lane * 120, 0), FRotator::ZeroRotator);
			if (!TestNotNull(TEXT("Training target"), Target)) return false;
			Target->StartingHealth = 100000.f;
			auto* ASC = CastChecked<UOrthogonalAbilitySystemComponent>(Target->GetAbilitySystemComponent());
			ASC->OnHit.AddLambda([&Hits, &AreaHits](const FOrthogonalHit& Hit)
			{
				++Hits;
				if (Hit.Attack.Kind == EOrthogonalAttackKind::Area) ++AreaHits;
			});
		}
		auto* Barrier = World->SpawnActor<AActor>();
		auto* Wall = NewObject<UBoxComponent>(Barrier);
		Barrier->SetRootComponent(Wall);
		Wall->InitBoxExtent(FVector(5, 2000, 150));
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->SetCollisionObjectType(ECC_WorldStatic);
		Wall->SetWorldLocation(FVector(1200, 0, 147));
		Wall->RegisterComponent();

		if (!TestWorld.BeginPlayInTestWorld())
		{
			TestWorld.ForwardErrorMessages(this);
			return false;
		}
		Player->GetCharacterMovement()->DisableMovement();
		if (!TestEqual(TEXT("Fixed shot interval"), Player->GetShotInterval(), FramesPerShot * Step)) return false;
		if (bEquipped)
		{
			for (const TCHAR* Id : { TEXT("Multishot"), TEXT("Pierce"), TEXT("Ricochet"), TEXT("Split"), TEXT("Shockwave") })
			{
				const FString Path = FString::Printf(TEXT("/Game/Combat/Items/DA_%s.DA_%s"), Id, Id);
				auto* Definition = LoadObject<UOrthogonalItemDefinition>(nullptr, *Path);
				if (!TestTrue(*Path, Player->GetInventory()->ApplyChange(Definition, 1, EOrthogonalItemChange::Debug))) return false;
			}
		}
		for (int32 Frame = 0; Frame < 8; ++Frame) TestWorld.TickTestWorld(Step);

		int32 Spawned = 0, PeakFlying = 0, TotalQueries = 0, PeakQueries = 0;
		int64 ActorBytes = 0;
		TArray<TWeakObjectPtr<AOrthogonalBolt>> Flying;
		Flying.Reserve(64);
		const auto Handle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda(
			[&Flying, &Spawned, &ActorBytes](AActor* Actor)
			{
				if (auto* Bolt = Cast<AOrthogonalBolt>(Actor))
				{
					Flying.Add(Bolt);
					++Spawned;
					// UObject instance storage only. This excludes components, containers and allocator overhead.
					ActorBytes += Bolt->GetClass()->GetStructureSize();
				}
			}));

		FRandomStream Aim(Seed);
		TArray<double> FrameMs;
		FrameMs.Reserve(Frames);
		double TotalMs = 0.;
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const bool bShoot = Frame % FramesPerShot == 0;
			if (bShoot) Player->SetActorRotation(FRotator(0, Aim.FRandRange(-.5f, .5f), 0));
			const int32 Before = FOrthogonalQueryStats::Count;
			const double Start = FPlatformTime::Seconds();
			if (bShoot) Player->Shoot();
			TestWorld.TickTestWorld(Step);
			const double Ms = (FPlatformTime::Seconds() - Start) * 1000.;
			FrameMs.Add(Ms);
			TotalMs += Ms;
			const int32 Queries = FOrthogonalQueryStats::Count - Before;
			TotalQueries += Queries;
			PeakQueries = FMath::Max(PeakQueries, Queries);
			Flying.RemoveAllSwap([](const TWeakObjectPtr<AOrthogonalBolt>& Bolt)
			{
				return !Bolt.IsValid() || Bolt->GetEndReason() != EOrthogonalBoltEnd::None;
			}, EAllowShrinking::No);
			PeakFlying = FMath::Max(PeakFlying, Flying.Num());
		}
		World->RemoveOnActorSpawnedHandler(Handle);

		FrameMs.Sort();
		UE_LOG(LogTemp, Display, TEXT("OrthogonalFlightProfile %s seed=%d frames=%d shots=%d peakFlying=%d queries=%d meanQueries=%.2f peakQueries=%d meanGTms=%.4f p95GTms=%.4f boltSpawns=%d boltActorBytes=%lld hits=%d areaHits=%d"),
			bEquipped ? TEXT("AllFive") : TEXT("Empty"), Seed, Frames, Shots, PeakFlying, TotalQueries,
			double(TotalQueries) / Frames, PeakQueries, TotalMs / Frames, FrameMs[Frames * 95 / 100 - 1], Spawned, ActorBytes, Hits, AreaHits);
		TestTrue(TEXT("Measured projectile movement and contact"), PeakFlying > 0 && TotalQueries > 0 && Hits > 0);
		if (bEquipped)
		{
			TestTrue(TEXT("Forks and pulse hits are included"), Spawned > Shots * 3 && AreaHits > 0);
		}
		else
		{
			TestEqual(TEXT("One projectile per empty shot"), Spawned, Shots);
			TestEqual(TEXT("No pulses without items"), AreaHits, 0);
		}
	}
	return true;
}

#endif
