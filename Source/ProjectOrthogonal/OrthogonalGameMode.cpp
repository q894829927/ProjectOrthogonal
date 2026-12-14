#include "OrthogonalGameMode.h"

#include "OrthogonalCharacter.h"
#include "Engine/Canvas.h"
#include "GameFramework/PlayerController.h"

AOrthogonalGameMode::AOrthogonalGameMode()
{
	DefaultPawnClass = AOrthogonalCharacter::StaticClass();
	HUDClass = AOrthogonalHUD::StaticClass();
}

void AOrthogonalHUD::DrawHUD()
{
	Super::DrawHUD();
	float X, Y;
	if (!PlayerOwner->GetMousePosition(X, Y))
	{
		return;
	}

	const float Unit = FMath::Clamp(Canvas->SizeY / 900.f, .85f, 2.5f);
	const FLinearColor Ink(.008f, .022f, .036f);
	const FLinearColor Light(.47f, .95f, 1.f);
	for (const FVector2D Axis : {FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1)})
	{
		const FVector2D From = FVector2D(X, Y) + Axis * (5.f * Unit);
		const FVector2D To = FVector2D(X, Y) + Axis * (12.f * Unit);
		DrawLine(From.X, From.Y, To.X, To.Y, Ink, 4.f * Unit);
		DrawLine(From.X, From.Y, To.X, To.Y, Light, 2.f * Unit);
	}
	DrawRect(Ink, X - 2 * Unit, Y - 2 * Unit, 4 * Unit, 4 * Unit);
	DrawRect(Light, X - Unit, Y - Unit, 2 * Unit, 2 * Unit);
}
