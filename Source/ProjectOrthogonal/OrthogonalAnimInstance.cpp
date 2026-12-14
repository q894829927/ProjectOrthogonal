#include "OrthogonalAnimInstance.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

void UOrthogonalAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const auto* Character = Cast<ACharacter>(TryGetPawnOwner());
	if (!Character)
	{
		return;
	}

	// The eight clips lie on a square. Full-speed diagonals must reach the corners.
	const FVector Local = Character->GetActorRotation().UnrotateVector(Character->GetVelocity());
	const double MaxAxis = FMath::Max(FMath::Abs(Local.X), FMath::Abs(Local.Y));
	const double MaxSpeed = Character->GetCharacterMovement()->MaxWalkSpeed;
	const double Scale = MaxAxis > 1.0 && MaxSpeed > 0.0
		? FMath::Min(Local.Size2D() / MaxSpeed, 1.0) / MaxAxis
		: 0.0;
	StrafeRight = FMath::FInterpTo(StrafeRight, float(Local.Y * Scale), DeltaSeconds, 18.f);
	StrafeForward = FMath::FInterpTo(StrafeForward, float(Local.X * Scale), DeltaSeconds, 18.f);
}
