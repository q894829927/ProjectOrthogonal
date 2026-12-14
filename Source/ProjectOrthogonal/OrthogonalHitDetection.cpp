#include "OrthogonalHitDetection.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	// Object channel in DefaultEngine.ini. Ordinary movement never blocks this component.
	constexpr ECollisionChannel HurtboxChannel = ECC_GameTraceChannel1;

	// Solve for first entry along the entire segment in unit-circle space. The projectile
	// radius expands both axes, a close approximation for the near-circular target face.
	bool FindEntry(const FVector2D& Start, const FVector2D& Delta, double& Time)
	{
		const double C = Start.SizeSquared() - 1.;
		if (C <= 0.)
		{
			Time = 0.;
			return true;
		}
		const double B = FVector2D::DotProduct(Start, Delta);
		const double Discriminant = B * B - Delta.SizeSquared() * C;
		if (B >= 0. || Discriminant < 0.)
		{
			return false;
		}
		Time = C / (-B + FMath::Sqrt(Discriminant));
		if (Time > 1. + UE_DOUBLE_SMALL_NUMBER) return false;
		Time = FMath::Min(Time, 1.);
		return true;
	}
}

UOrthogonalHurtboxComponent::UOrthogonalHurtboxComponent()
{
	SetUsingAbsoluteRotation(true);
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionObjectType(HurtboxChannel);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

bool UOrthogonalHurtboxComponent::ContainsProjectile(const FVector& Center, float Radius) const
{
	const FVector Extent = GetScaledBoxExtent();
	const FVector Offset = Center - GetComponentLocation();
	return FMath::Abs(Offset.Z) <= Extent.Z + Radius
		&& (FVector2D(Offset) / FVector2D(Extent.X + Radius, Extent.Y + Radius)).SizeSquared() <= 1. + UE_KINDA_SMALL_NUMBER;
}

void UOrthogonalProjectileCollision::RefreshContacts()
{
	Contacts.RemoveAllSwap([this](const auto& Weak)
	{
		const auto* Shape = Weak.Get();
		return !Shape || !Shape->ContainsProjectile(GetComponentLocation(), GetScaledSphereRadius());
	});
}

bool UOrthogonalProjectileCollision::Excludes(const AActor* Target) const
{
	return LastTarget.Get() == Target || Contacts.ContainsByPredicate([Target](const auto& Weak)
	{
		return Weak.IsValid() && Weak->GetOwner() == Target;
	});
}

bool UOrthogonalHurtboxComponent::Sweep(const UWorld& World, const FVector& Start,
	const FVector& Delta, float Radius, EOrthogonalHurtboxRole SourceRole, const FCollisionQueryParams& Params, FHitResult& OutHit)
{
	TArray<FHitResult> Candidates;
	FOrthogonalQueryStats::Record();
	World.SweepMultiByObjectType(Candidates, Start, Start + Delta, FQuat::Identity,
		FCollisionObjectQueryParams(HurtboxChannel), FCollisionShape::MakeSphere(Radius), Params);

	// Box entry order can differ from ellipse entry order, especially on grazing shots.
	double BestTime = UE_DOUBLE_BIG_NUMBER;
	for (const FHitResult& Candidate : Candidates)
	{
		auto* Shape = Cast<UOrthogonalHurtboxComponent>(Candidate.GetComponent());
		// Skip allies before ranking intersections. Neutral targets block either side.
		if (!Shape || Shape->Role == SourceRole)
		{
			continue;
		}
		const FVector Center = Shape->GetComponentLocation();
		const FVector Extent = Shape->GetScaledBoxExtent();
		const FVector2D Axes(Extent.X + Radius, Extent.Y + Radius);
		double Time;
		if (!FindEntry(FVector2D(Start - Center) / Axes, FVector2D(Delta) / Axes, Time) || Time >= BestTime)
		{
			continue;
		}

		const FVector Location = Start + Delta * Time;
		// A compensated edge may stick through a thin wall even before this step reaches it.
		const FVector AxisPoint(Center.X, Center.Y, Location.Z);
		FOrthogonalQueryStats::Record();
		if (World.LineTraceTestByObjectType(Location, AxisPoint, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			continue;
		}

		const FVector2D Gradient = FVector2D(Location - Center) / (Axes * Axes);
		const FVector Normal = FVector(Gradient, 0.).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, -Delta.GetSafeNormal());
		const FVector Point = Location - Normal * Radius;
		BestTime = Time;
		OutHit = FHitResult(Shape->GetOwner(), Shape, Point, Normal);
		OutHit.bBlockingHit = true;
		OutHit.Time = Time;
		OutHit.TraceStart = Start;
		OutHit.TraceEnd = Start + Delta;
		OutHit.Location = Location;
		OutHit.Distance = (Location - Start).Size();
	}
	return BestTime <= 1.;
}

bool UOrthogonalProjectileCollision::MoveComponentImpl(const FVector& Delta, const FQuat& NewRotation,
	bool bSweep, FHitResult* OutHit, EMoveComponentFlags MoveFlags, ETeleportType Teleport)
{
	if (!bSweep || !IsQueryCollisionEnabled() || Delta.IsNearlyZero())
	{
		return Super::MoveComponentImpl(Delta, NewRotation, bSweep, OutHit, MoveFlags, Teleport);
	}

	FVector Step = Delta;
	if (SourceRole == EOrthogonalHurtboxRole::Enemy)
	{
		// A lifespan timer can expire after the movement tick. Clip its last sweep as well.
		const double Distance = Delta.Size();
		const double Allowed = FMath::Min(Distance, RemainingRange);
		Step *= Allowed / Distance;
		RemainingRange -= Allowed;
		if (Allowed <= 0.)
		{
			return Super::MoveComponentImpl(Step, NewRotation, true, OutHit, MoveFlags, Teleport);
		}
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrthogonalHurtbox), false, GetOwner());
	Params.AddIgnoredActor(GetOwner()->GetOwner());
	if (LastTarget.IsValid()) Params.AddIgnoredActor(LastTarget.Get());
	for (const auto& Contact : Contacts)
	{
		if (Contact.IsValid()) Params.AddIgnoredActor(Contact->GetOwner());
	}
	FHitResult TargetHit;
	const bool bTarget = UOrthogonalHurtboxComponent::Sweep(*GetWorld(), GetComponentLocation(),
		Step, GetScaledSphereRadius(), SourceRole, Params, TargetHit);

	// Leave wall detection to the native sphere. A nearer wall takes precedence over a target.
	const float Fraction = bTarget ? TargetHit.Time : 1.f;
	if (Fraction > 0.f) FOrthogonalQueryStats::Record();
	const bool bMoved = Super::MoveComponentImpl(Step * Fraction, NewRotation, true, OutHit, MoveFlags, Teleport);
	if (bTarget && OutHit)
	{
		if (OutHit->bBlockingHit)
		{
			OutHit->Time *= Fraction;
			OutHit->TraceEnd = TargetHit.TraceEnd;
		}
		else
		{
			*OutHit = TargetHit;
		}
	}
	return bMoved;
}
