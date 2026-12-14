#include "OrthogonalGameMode.h"

#include "OrthogonalCharacter.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalTrainingTarget.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

AOrthogonalGameMode::AOrthogonalGameMode()
{
	DefaultPawnClass = AOrthogonalCharacter::StaticClass();
	HUDClass = AOrthogonalHUD::StaticClass();
}

void AOrthogonalHUD::BeginPlay()
{
	Super::BeginPlay();
	// The practice targets are authored in the level. Bind once, never search during DrawHUD.
	for (TActorIterator<AOrthogonalTrainingTarget> It(GetWorld()); It; ++It)
	{
		auto* ASC = CastChecked<UOrthogonalAbilitySystemComponent>(It->GetAbilitySystemComponent());
		Targets.Add(ASC);
		ASC->OnDamageReceived.AddUObject(this, &AOrthogonalHUD::ShowDamage);
	}
}

void AOrthogonalHUD::ShowDamage(const FOrthogonalHit& Hit)
{
	// Keep the world position so the last number outlives the defeated target.
	DamageNumbers.Add({ Hit.Target->GetActorLocation() + FVector(0, 70, 170),
		GetWorld()->GetTimeSeconds(), FString::FromInt(FMath::RoundToInt(Hit.HealthLost)) });
}

void AOrthogonalHUD::DrawTrainingFeedback(float Unit)
{
	const FLinearColor Ink(.005f, .012f, .021f, .95f);
	UFont* Font = GEngine->GetMediumFont();
	for (const auto& Target : Targets)
	{
		const auto* ASC = Target.Get();
		if (!ASC || ASC->GetStats().GetHealth() <= 0.f)
		{
			continue;
		}
		const UOrthogonalAttributeSet& Stats = ASC->GetStats();
		const FVector Top = Project(ASC->GetOwner()->GetActorLocation() + FVector(0, 0, 260));
		const float Width = 92.f * Unit;
		const float Left = Top.X - Width * .5f;
		const float Y = Top.Y - 9.f * Unit;
		DrawRect(Ink, Left - 2 * Unit, Y - 2 * Unit, Width + 4 * Unit, 10 * Unit);
		DrawRect(FLinearColor(.11f, .15f, .18f), Left, Y, Width, 6 * Unit);
		DrawRect(FLinearColor(1.f, .48f, .06f), Left, Y, Width * Stats.GetHealth() / Stats.GetMaxHealth(), 6 * Unit);
		const FString Label = FString::Printf(TEXT("%.0f / %.0f"), Stats.GetHealth(), Stats.GetMaxHealth());
		float W, H;
		GetTextSize(Label, W, H, Font, Unit);
		DrawText(Label, Ink, Top.X - .5f * W + Unit, Y - H - 3 * Unit, Font, Unit);
		DrawText(Label, FLinearColor::White, Top.X - .5f * W, Y - H - 4 * Unit, Font, Unit);
	}

	const double Now = GetWorld()->GetTimeSeconds();
	constexpr float Lifetime = .55f;
	DamageNumbers.RemoveAll([Now](const FDamageNumber& Number) { return Now - Number.StartTime >= Lifetime; });
	for (const FDamageNumber& Number : DamageNumbers)
	{
		const float T = (Now - Number.StartTime) / Lifetime;
		const float Alpha = FMath::Min(1.f, (1.f - T) * 3.f);
		const FVector Screen = Project(Number.Location);
		const float X = Screen.X + (5 + 18 * T) * Unit;
		const float Y = Screen.Y - (12 + 94 * T) * Unit;
		DrawText(Number.Text, FLinearColor(0, 0, 0, Alpha), X + Unit, Y + 2 * Unit, Font, 1.45f * Unit);
		DrawText(Number.Text, FLinearColor(1.f, .84f, .49f, Alpha), X, Y, Font, 1.45f * Unit);
	}
}

void AOrthogonalHUD::DrawHUD()
{
	Super::DrawHUD();
	const float Unit = FMath::Clamp(Canvas->SizeY / 900.f, .85f, 2.5f);
	DrawTrainingFeedback(Unit);
	float X, Y;
	if (!PlayerOwner->GetMousePosition(X, Y))
	{
		return;
	}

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
