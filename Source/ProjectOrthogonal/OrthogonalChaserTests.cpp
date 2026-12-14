#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalChaser.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalChaserTest, "ProjectOrthogonal.Combat.Chaser",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalChaserTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("ChaseAndDodge"), TEXT("DamageProtection"), TEXT("InterruptByKill"),
		TEXT("DetourAroundTarget"), TEXT("ProtectionSeparation"), TEXT("RecoilWhileChasing") };
	Commands = Names;
}

bool FOrthogonalChaserTest::RunTest(const FString& Parameters)
{
	int32 DamageEvents = 0, Deaths = 0, Kills = 0;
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
	auto* Player = World->SpawnActor<AOrthogonalCharacter>(FVector(0, 0, 98.15), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	Player->GetCharacterMovement()->DisableMovement();
	if (Parameters == TEXT("DetourAroundTarget"))
	{
		// A head-on approach along +X gives neither side a natural advantage.
		auto* Obstacle = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(-250, 0, 0), FRotator::ZeroRotator);
		auto* Chaser = World->SpawnActor<AOrthogonalChaser>(FVector(-500, 0, 96), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Training target"), Obstacle) || !TestNotNull(TEXT("Chaser"), Chaser))
		{
			return false;
		}
		Chaser->SetTarget(Player);
		double MinDistance = 250.;
		double MaxSideStep = 0.;
		for (int32 Frame = 0; Frame < 175 && !Chaser->IsWindingUp(); ++Frame)
		{
			Advance(1);
			const FVector Offset = Chaser->GetActorLocation() - Obstacle->GetActorLocation();
			MinDistance = FMath::Min(MinDistance, Offset.Size2D());
			MaxSideStep = FMath::Max(MaxSideStep, FMath::Abs(Offset.Y));
		}
		// The blocking capsules have radii 44 and 54 cm. Allow for discrete step sampling.
		TestTrue(TEXT("No penetration of the target"), MinDistance >= 97.5);
		TestTrue(TEXT("Moved around either side of the target"), MaxSideStep >= 97.5);
		TestTrue(TEXT("Reached attack range within 3.5 s"), Chaser->IsWindingUp());
		TestEqual(TEXT("No damage before strike"), Player->GetCombat()->GetStats().GetHealth(), 100.f);
		Advance(35);
		TestEqual(TEXT("Strike lands after detour"), Player->GetCombat()->GetStats().GetHealth(), 85.f);
		return true;
	}

	const bool bDodge = Parameters == TEXT("ChaseAndDodge");
	const bool bProtection = Parameters == TEXT("DamageProtection");
	const bool bRecoil = Parameters == TEXT("RecoilWhileChasing");
	const double Distance = (bDodge || bRecoil) ? 340. : (bProtection ? 84. : 110.);
	auto* Enemy = World->SpawnActor<AOrthogonalChaser>(FVector(Distance, 0, 96), FRotator(0, 180, 0));
	if (!TestNotNull(TEXT("Chaser"), Enemy))
	{
		return false;
	}
	Enemy->SetTarget(Player);
	auto* PlayerASC = CastChecked<UOrthogonalAbilitySystemComponent>(Player->GetAbilitySystemComponent());
	auto* EnemyASC = CastChecked<UOrthogonalAbilitySystemComponent>(Enemy->GetAbilitySystemComponent());
	const auto& PlayerStats = PlayerASC->GetStats();

	if (bRecoil)
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = Player;
		auto* Bolt = World->SpawnActor<AOrthogonalBolt>(FVector(260, 0, 147), FRotator::ZeroRotator, Spawn);
		Bolt->Launch(PlayerASC->CaptureAttack(*Bolt), FVector(310, 0, 147));
		Advance(5);
		TestEqual(TEXT("Bolt deals damage"), EnemyASC->GetStats().GetHealth(), 45.f);
		TestTrue(TEXT("Recoil overcomes forward motion"), Enemy->GetActorLocation().X > Distance + 10.);
		Advance(6);
		TestTrue(TEXT("Enemy resumes pursuit"), Enemy->GetActorLocation().X < Distance);
		return true;
	}

	if (bDodge)
	{
		Advance(20);
		TestTrue(TEXT("Chaser closes distance"), Enemy->GetDistanceTo(Player) < Distance);
		TestFalse(TEXT("No attack from afar"), Enemy->IsWindingUp());
	}
	for (int32 Frame = 0; Frame < 80 && !Enemy->IsWindingUp(); ++Frame)
	{
		Advance(1);
	}
	if (!TestTrue(TEXT("Chaser starts windup"), Enemy->IsWindingUp()))
	{
		return false;
	}
	TestEqual(TEXT("No contact damage"), PlayerStats.GetHealth(), 100.f);

	if (bDodge)
	{
		Advance(15);
		TestTrue(TEXT("Windup leaves time to dodge"), Enemy->IsWindingUp());
		Player->SetActorLocation(FVector(0, 400, 98.15));
		Advance(25);
		TestFalse(TEXT("Windup ended"), Enemy->IsWindingUp());
		TestEqual(TEXT("Moving away avoids the strike"), PlayerStats.GetHealth(), 100.f);
	}
	else if (Parameters == TEXT("ProtectionSeparation"))
	{
		for (int32 Frame = 0; Frame < 40 && !PlayerASC->IsProtected(); ++Frame)
		{
			Advance(1);
		}
		TestEqual(TEXT("First strike"), PlayerStats.GetHealth(), 85.f);
		// Let the initial recoil finish before testing deliberate movement into the enemy.
		Advance(7);
		TestTrue(TEXT("Melee knocks the player away"), Player->GetActorLocation().X < -20.);
		const FVector Inside(Enemy->GetActorLocation().X + 8., 0., 98.15);
		Player->SetActorLocation(Inside, true);
		Advance(21);
		TestTrue(TEXT("Swept across center while protected"), PlayerASC->IsProtected() && Player->GetActorLocation().Equals(Inside, .1));
		Advance(5);
		const double Gap = (Player->GetActorLocation() - Enemy->GetActorLocation()).Size2D();
		TestTrue(TEXT("Gradual separation"), !PlayerASC->IsProtected() && Gap > 8. && Gap < 84.);
		Advance(11);
		TestTrue(TEXT("Capsules separated"), (Player->GetActorLocation() - Enemy->GetActorLocation()).Size2D() >= 84.);
		FHitResult Block;
		Player->AddActorWorldOffset(FVector(-150, 0, 0), true, &Block);
		TestTrue(TEXT("Blocking restored"), Block.bBlockingHit && Block.GetActor() == Enemy);
		Advance(35);
		TestEqual(TEXT("Attack resumes after separation"), PlayerStats.GetHealth(), 70.f);
	}
	else if (bProtection)
	{
		PlayerASC->OnDamageReceived.AddLambda([&DamageEvents](const FOrthogonalHit&) { ++DamageEvents; });
		Advance(25);
		TestEqual(TEXT("No damage during warning"), PlayerStats.GetHealth(), 100.f);
		for (int32 Frame = 0; Frame < 15 && DamageEvents == 0; ++Frame)
		{
			Advance(1);
		}
		TestEqual(TEXT("Melee deals 15"), PlayerStats.GetHealth(), 85.f);

		// Use a different attacker to isolate player protection from the chaser's cooldown.
		auto* Other = World->SpawnActor<AOrthogonalChaser>(FVector(900, 0, 96), FRotator::ZeroRotator);
		auto* OtherASC = CastChecked<UOrthogonalAbilitySystemComponent>(Other->GetAbilitySystemComponent());
		const FOrthogonalAttack Strike = OtherASC->CaptureAttack(*Other);
		PlayerASC->ReceiveHit(Strike, FHitResult());
		Advance(28);
		PlayerASC->ReceiveHit(Strike, FHitResult());
		TestEqual(TEXT("Still protected after 0.56 s"), PlayerStats.GetHealth(), 85.f);
		TestEqual(TEXT("Blocked hits did not deal damage"), DamageEvents, 1);

		Advance(4);
		FOrthogonalAttack Zero = Strike;
		Zero.Damage = 0.f;
		PlayerASC->ReceiveHit(Zero, FHitResult());
		TestEqual(TEXT("Zero damage emits no damage event"), DamageEvents, 1);
		PlayerASC->ReceiveHit(Strike, FHitResult());
		TestEqual(TEXT("Protection expired and zero did not renew it"), PlayerStats.GetHealth(), 70.f);
		TestEqual(TEXT("Second real hit"), DamageEvents, 2);
	}
	else
	{
		EnemyASC->OnDamageReceived.AddLambda([this, &DamageEvents](const FOrthogonalHit& Hit)
		{
			++DamageEvents;
			TestEqual(TEXT("Bolt damage"), Hit.HealthLost, 15.f);
			TestEqual(TEXT("Remaining chaser health"), Hit.HealthAfter, 60.f - 15.f * DamageEvents);
		});
		EnemyASC->OnDeath.AddLambda([this, &Deaths, EnemyASC](const FOrthogonalHit&)
		{
			++Deaths;
			TestTrue(TEXT("Death is final when notified"), EnemyASC->IsDead());
		});
		PlayerASC->OnKill.AddLambda([&Kills](const FOrthogonalHit&) { ++Kills; });

		FActorSpawnParameters Spawn;
		Spawn.Owner = Player;
		Spawn.Instigator = Player;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Origin(0, 0, 147.15);
		for (int32 Shot = 1; Shot <= 4; ++Shot)
		{
			if (!TestTrue(TEXT("Enemy still preparing its strike"), IsValid(Enemy) && Enemy->IsWindingUp()))
			{
				return false;
			}
			auto* Bolt = World->SpawnActor<AOrthogonalBolt>(Origin, FRotator::ZeroRotator, Spawn);
			Bolt->Launch(PlayerASC->CaptureAttack(*Bolt), Origin + FVector(54, 0, 0));
			Advance(8); // Match the player's 0.16 s shot interval.
			TestEqual(TEXT("One hit per bolt"), DamageEvents, Shot);
		}
		Advance(40);
		TestEqual(TEXT("No pending strike after death"), PlayerStats.GetHealth(), 100.f);
		TestEqual(TEXT("One death"), Deaths, 1);
		TestEqual(TEXT("One kill credited to the player"), Kills, 1);
	}
	return true;
}

#endif
