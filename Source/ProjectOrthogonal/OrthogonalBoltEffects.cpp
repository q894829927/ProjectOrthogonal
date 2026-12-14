#include "OrthogonalBolt.h"

#include "OrthogonalChaser.h"
#include "OrthogonalCombatRoom.h"
#include "OrthogonalGroundRing.h"
#include "OrthogonalReactions.h"
#include "OrthogonalHitDetection.h"
#include "AbilitySystemGlobals.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
	struct FContactCandidate
	{
		TWeakObjectPtr<UOrthogonalHurtboxComponent> Box;
		FVector Center;
		int32 Order;
		bool bDummy;
		bool bVisited = false;
	};

	bool StableOrder(const FContactCandidate& A, const FContactCandidate& B)
	{
		if (A.bDummy != B.bDummy) return !A.bDummy;
		if (A.Order != B.Order) return A.Order < B.Order;
		if (A.Center.Y != B.Center.Y) return A.Center.Y < B.Center.Y;
		if (A.Center.X != B.Center.X) return A.Center.X < B.Center.X;
		return A.Box->GetOwner()->GetFName().LexicalLess(B.Box->GetOwner()->GetFName());
	}

	UOrthogonalAbilitySystemComponent* Combatant(AActor* Actor)
	{
		return Cast<UOrthogonalAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor));
	}

	// Query the same independent hurtboxes used by the projectile sweep. Distances refer
	// to centers projected onto the combat plane, independent of the movement capsule.
	TArray<FContactCandidate> Gather(UWorld& World, AActor* Owner, const FVector& From, float Radius, AActor* Exclude)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(OrthogonalArea), false, Owner);
		if (Exclude) Params.AddIgnoredActor(Exclude);
		TArray<FOverlapResult> Nearby;
		FOrthogonalQueryStats::Record();
		World.OverlapMultiByObjectType(Nearby, From, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_GameTraceChannel1), FCollisionShape::MakeSphere(Radius), Params);
		TArray<FContactCandidate> Targets;
		for (const auto& Entry : Nearby)
		{
			auto* Box = Cast<UOrthogonalHurtboxComponent>(Entry.GetComponent());
			if (!Box || Box->GetRole() == EOrthogonalHurtboxRole::Player) continue;
			AActor* Actor = Box->GetOwner();
			FVector Center = Box->GetComponentLocation();
			Center.Z = From.Z;
			if (FVector::DistSquared(From, Center) > FMath::Square(double(Radius))) continue;
			const auto* ASC = Combatant(Actor);
			if (!ASC || !ASC->IsAlive()) continue;
			const auto* Enemy = Cast<AOrthogonalChaser>(Actor);
			Targets.Add({Box, Center, Enemy ? Enemy->GetSpawnOrder() : 0, Box->GetRole() == EOrthogonalHurtboxRole::Target});
		}
		return Targets;
	}
}

bool AOrthogonalBolt::TryRicochet(const FVector& WallNormal)
{
	if (!Flight.Plan || !Flight.Plan->Ricochets.IsValidIndex(Flight.Ricochet.Index)) return false;
	const FVector From = GetActorLocation();
	auto Options = Gather(*GetWorld(), GetOwner(), From, FullRange, nullptr);
	const bool bInCombat = Options.ContainsByPredicate([](const auto& Entry) { return !Entry.bDummy; });
	if (!Options.IsEmpty() && !bInCombat)
	{
		// A wall can separate the last enemy from the shot. A dummy must not steal its return.
		auto* Room = Cast<AOrthogonalCombatRoom>(UGameplayStatics::GetActorOfClass(this, AOrthogonalCombatRoom::StaticClass()));
		if (Room && Room->GetRemainingCount() > 0) return false;
	}
	Options.RemoveAllSwap([&](const FContactCandidate& Entry)
	{
		return (bInCombat && Entry.bDummy) || Collider->Excludes(Entry.Box->GetOwner());
	});
	for (auto& Entry : Options)
	{
		Entry.bVisited = Flight.HitActors.Contains(TObjectKey<AActor>(Entry.Box->GetOwner()));
	}
	Options.Sort([&From](const FContactCandidate& A, const FContactCandidate& B)
	{
		if (A.bVisited != B.bVisited) return !A.bVisited;
		const double Left = FVector::DistSquared(From, A.Center);
		const double Right = FVector::DistSquared(From, B.Center);
		return Left != Right ? Left < Right : StableOrder(A, B);
	});
	for (const auto& Option : Options)
	{
		const FVector Heading = (Option.Center - From).GetSafeNormal2D();
		if (Heading.IsNearlyZero() || (!WallNormal.IsZero() && FVector::DotProduct(WallNormal, Heading) <= 0.)) continue;
		FOrthogonalQueryStats::Record();
		if (GetWorld()->SweepTestByObjectType(From, Option.Center, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Collider->GetScaledSphereRadius()))) continue;

		const auto* Source = Flight.Ricochet.Consume(Flight.Plan->Ricochets);
		Attack.ScaleDamage(Source->Effect.DamageMultiplier);
		Attack.Direction = Heading;
		SetActorRotation(Heading.Rotation());
		Collider->RemainingRange = FullRange;
		return true;
	}
	return false;
}

void AOrthogonalBolt::DispatchHit(const FOrthogonalHit& Hit, TObjectKey<AActor> Target, const FVector& Point)
{
	// This queue belongs to exactly one (owner, EventId). A second route to the same
	// (ItemId, EffectKey) must not enqueue that effect twice for this particular hit.
	const auto& Effects = Flight.Plan->OnProjectileHit;
	TArray<int32, TInlineAllocator<4>> Queue;
	for (int32 Index = 0; Index < Effects.Num(); ++Index)
	{
		const auto& Source = Effects[Index];
		const auto Earlier = MakeConstArrayView(Effects).Left(Index);
		if (Earlier.ContainsByPredicate([&Source](const FOrthogonalPlanEffect& Other)
		{
			return Other.ItemId == Source.ItemId && Other.Effect.EffectKey == Source.Effect.EffectKey;
		})) continue;
		if (Source.Effect.Kind == EOrthogonalItemEffectKind::Split)
		{
			if (Collider->RemainingRange <= UE_KINDA_SMALL_NUMBER || Flight.HitUses[Index] >= Source.Effect.Count) continue;
			const TPair<int32, TObjectKey<AActor>> Record(Index, Target);
			if (Flight.Forks.Contains(Record)) continue;
			Flight.Forks.Add(Record);
			++Flight.HitUses[Index];
		}
		Queue.Add(Index);
	}

	// Commit all path costs before copying any child. The queue follows the compiled priorities.
	for (int32 Index : Queue)
	{
		if (!IsValid(this)) return;
		const auto& Source = Effects[Index];
		if (Source.Effect.Kind == EOrthogonalItemEffectKind::Split) Fork(Source, Hit);
		else if (Source.Effect.Kind == EOrthogonalItemEffectKind::Shockwave) Pulse(Source, Hit, Point);
	}
}

void AOrthogonalBolt::Fork(const FOrthogonalPlanEffect& Source, const FOrthogonalHit& Hit)
{
	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.Instigator = GetInstigator();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 Side : { -1, 1 })
	{
		const FRotator Heading(0., Attack.Direction.Rotation().Yaw + Side * Source.Effect.AngleDegrees, 0.);
		auto* Child = GetWorld()->SpawnActor<AOrthogonalBolt>(GetClass(), GetActorLocation(), Heading, Params);
		if (!Child) continue;
		Child->Flight = Flight;
		Child->Attack = Hit.Attack.MakeProjectile(*Child, Source.Effect.DamageMultiplier, Hit.EventId);
		Child->Attack.SourceItemId = Source.ItemId;
		Child->Attack.EffectKey = Source.Effect.EffectKey;
		Child->Collider->LastTarget = Collider->LastTarget;
		Child->Collider->Contacts = Collider->Contacts;
		Child->Movement->InitialSpeed = Movement->InitialSpeed;
		Child->SpawnTime = GetWorld()->GetTimeSeconds();
		Child->StartFlight(Collider->RemainingRange);
	}
}

void AOrthogonalBolt::Pulse(const FOrthogonalPlanEffect& Source, const FOrthogonalHit& Hit, const FVector& Point)
{
	const float Radius = Source.Effect.RadiusCm;
	auto Area = Hit.Attack.MakeArea(Point, Source.Effect.DamageMultiplier, Hit.EventId);
	Area.SourceItemId = Source.ItemId;
	Area.EffectKey = Source.Effect.EffectKey;
	if (IsValid(GetOwner())) OrthogonalArea::Apply(*GetOwner(), MoveTemp(Area), Hit.Target.Get(), Radius, nullptr);
}

void OrthogonalArea::Apply(AActor& Owner, FOrthogonalAttack Area, AActor* Exclude, float Radius, FOrthogonalReactionQueue* Queue)
{
	UWorld* World = Owner.GetWorld();
	const FVector Point = Area.Origin;
	auto Targets = Gather(*World, &Owner, Point, Radius, Exclude);
	Targets.Sort(StableOrder);
	TArray<TObjectKey<AActor>, TInlineAllocator<8>> Applied;
	for (const auto& Candidate : Targets)
	{
		if (!IsValid(&Owner)) return;
		auto* Box = Candidate.Box.Get();
		if (!Box) continue;
		AActor* Actor = Box->GetOwner();
		const TObjectKey<AActor> Key(Actor);
		if (Applied.Contains(Key)) continue;
		auto* ASC = Combatant(Actor);
		if (!ASC || !ASC->IsAlive()) continue;
		FOrthogonalQueryStats::Record();
		if (World->LineTraceTestByObjectType(Point, Candidate.Center, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		Applied.Add(Key);
		Area.Direction = (Candidate.Center - Point).GetSafeNormal2D();
		FHitResult Contact(Actor, Box, Candidate.Center, -Area.Direction);
		ASC->ReceiveHit(Area, Contact, Queue);
	}

	if (!IsValid(&Owner) || Owner.GetNetMode() == NM_DedicatedServer) return;
	// Keep the brief ring independent of the projectile, which may end this frame.
	auto* Ring = NewObject<UOrthogonalGroundRing>(&Owner);
	Ring->SetWorldLocation(Point);
	Ring->RegisterComponent();
	Ring->Configure(Radius, true);
	Ring->ShowStrike(1.f, .5f);
	FTimerHandle Lifetime;
	World->GetTimerManager().SetTimer(Lifetime, FTimerDelegate::CreateWeakLambda(Ring, [Ring]() { Ring->DestroyComponent(); }), .11f, false);
}
