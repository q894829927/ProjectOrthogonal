#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalBolt.h"
#include "OrthogonalTrainingTarget.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOrthogonalHitTest, "ProjectOrthogonal.Combat.Hit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FOrthogonalHitTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("BoundsX"), TEXT("BoundsY"), TEXT("Diagonal"), TEXT("NearestInFlight"), TEXT("ThinWall") };
	Commands = Names;
}

bool FOrthogonalHitTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game) || !TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	UWorld* World = TestWorld.GetTestWorld();
	auto* Shooter = World->SpawnActor<AOrthogonalTrainingTarget>(FVector(-300, -300, 0), FRotator::ZeroRotator);
	auto* Source = CastChecked<UOrthogonalAbilitySystemComponent>(Shooter->GetAbilitySystemComponent());
	Source->SetNumericAttributeBase(UOrthogonalAttributeSet::GetAttackPowerAttribute(), 15.f);

	auto Launch = [&](FVector Origin, FVector Direction, double Distance)
	{
		Shooter->SetActorLocation(FVector(Origin.X, Origin.Y, 0));
		FActorSpawnParameters Spawn;
		Spawn.Owner = Shooter;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Bolt = World->SpawnActor<AOrthogonalBolt>(Origin, Direction.Rotation(), Spawn);
		Bolt->Launch(Source->CaptureAttack(*Bolt), Origin + Direction * Distance);
		return Bolt;
	};

	// Spawn the farther target first so actor order cannot stand in for travel distance.
	const bool bFlight = Parameters == TEXT("NearestInFlight");
	auto* FarTarget = bFlight ? World->SpawnActor<AOrthogonalTrainingTarget>(FVector(0, 200, 0), FRotator::ZeroRotator) : nullptr;
	auto* Dummy = World->SpawnActor<AOrthogonalTrainingTarget>();
	const auto& Stats = CastChecked<UOrthogonalAbilitySystemComponent>(Dummy->GetAbilitySystemComponent())->GetStats();
	if (bFlight)
	{
		if (!TestNotNull(TEXT("Far target"), FarTarget))
		{
			return false;
		}
		const FVector Origin(82, -300, 147.15);
		Launch(Origin, FVector::RightVector, 54);
		TestEqual(TEXT("No damage during launch"), Stats.GetHealth(), 100.f);
		for (int32 Frame = 0; Frame < 32; ++Frame)
		{
			TestWorld.TickTestWorld(.01f);
		}
		TestEqual(TEXT("One grazing impact during flight"), Stats.GetHealth(), 85.f);
		Launch(Origin, FVector::RightVector, 600);
		TestEqual(TEXT("One impact during full sweep"), Stats.GetHealth(), 70.f);
		const auto* FarASC = CastChecked<UOrthogonalAbilitySystemComponent>(FarTarget->GetAbilitySystemComponent());
		TestEqual(TEXT("Far target untouched"), FarASC->GetStats().GetHealth(), 100.f);
	}
	else if (Parameters == TEXT("Diagonal"))
	{
		// Both segments cross the bounding box, only the second crosses the ellipse.
		const FVector Direction = FVector(1, -1, 0).GetSafeNormal();
		Launch(FVector(-100, 210, 147.15), Direction, 450);
		TestEqual(TEXT("Empty corner of proxy"), Stats.GetHealth(), 100.f);
		Launch(FVector(-100, 200, 147.15), Direction, 450);
		TestEqual(TEXT("Oblique grazing hit"), Stats.GetHealth(), 85.f);
	}
	else if (Parameters == TEXT("ThinWall"))
	{
		// The 75 cm hit region extends through this wall. The 54 cm movement capsule does not.
		auto* Barrier = World->SpawnActor<AActor>();
		auto* Wall = NewObject<UBoxComponent>(Barrier);
		Barrier->SetRootComponent(Wall);
		Wall->InitBoxExtent(FVector(1, 120, 120));
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->SetCollisionObjectType(ECC_WorldStatic);
		Wall->SetWorldLocation(FVector(-65, 0, 147.15));
		Wall->RegisterComponent();

		const FVector Origin(-300, 0, 147.15);
		auto* Swept = Launch(Origin, FVector::ForwardVector, 600);
		TestTrue(TEXT("Sweep stopped before wall center"), Swept->GetActorLocation().X < -65.);
		TestEqual(TEXT("Wall blocked full sweep"), Stats.GetHealth(), 100.f);
		Launch(Origin, FVector::ForwardVector, 54);
		// At 1750 cm/s one step can reach the hit region before it reaches the wall.
		for (int32 Frame = 0; Frame < 40; ++Frame)
		{
			TestWorld.TickTestWorld(.005f);
		}
		TestEqual(TEXT("Wall blocked flight"), Stats.GetHealth(), 100.f);
	}
	else
	{
		const auto* Body = Dummy->FindComponentByClass<UCapsuleComponent>();
		if (!TestNotNull(TEXT("Movement capsule"), Body))
		{
			return false;
		}
		TestEqual(TEXT("Movement radius"), Body->GetScaledCapsuleRadius(), 54.f);
		TestTrue(TEXT("Movement channel"), Body->GetCollisionObjectType() == ECC_Pawn);

		const bool bOffsetX = Parameters == TEXT("BoundsX");
		auto Check = [&](int32 Offset, float ExpectedLoss)
		{
			const float Before = Stats.GetHealth();
			const FVector Origin = bOffsetX ? FVector(Offset, -300, 147.15) : FVector(-300, Offset, 147.15);
			Launch(Origin, bOffsetX ? FVector::RightVector : FVector::ForwardVector, 600);
			TestEqual(FString::Printf(TEXT("Health lost at offset %d cm"), Offset), Before - Stats.GetHealth(), ExpectedLoss);
		};
		for (int32 Sign : { -1, 1 })
		{
			if (bOffsetX)
			{
				Check(Sign * 66, 15.f);
				Check(Sign * 82, 15.f);
				Check(Sign * 85, 0.f);
			}
			else
			{
				Check(Sign * 64, 15.f);
				Check(Sign * 67, 0.f);
			}
		}
	}
	TestEqual(TEXT("Shooter ignored"), Source->GetStats().GetHealth(), 100.f);
	return true;
}

#endif
