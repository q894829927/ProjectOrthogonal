#include "OrthogonalGameMode.h"

#include "OrthogonalCharacter.h"
#include "OrthogonalChaser.h"
#include "OrthogonalRanger.h"
#include "OrthogonalCombatRoom.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalTrainingTarget.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "Fonts/SlateFontInfo.h"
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
	if (auto* Player = Cast<AOrthogonalCharacter>(PlayerOwner->GetPawn()))
	{
		Player->GetCombat()->OnDamageReceived.AddUObject(this, &AOrthogonalHUD::ShowDamage);
	}
	TActorIterator<AOrthogonalCombatRoom> Encounter(GetWorld());
	if (Encounter)
	{
		Room = *Encounter;
		Room->OnEnemySpawned.AddUObject(this, &AOrthogonalHUD::TrackEnemy);
		for (const auto& Enemy : Room->GetEnemies())
		{
			TrackEnemy(*Enemy.Get());
		}
	}
}

void AOrthogonalHUD::TrackEnemy(AOrthogonalChaser& Enemy)
{
	auto* ASC = CastChecked<UOrthogonalAbilitySystemComponent>(Enemy.GetAbilitySystemComponent());
	Targets.Add(ASC);
	ASC->OnDamageReceived.AddUObject(this, &AOrthogonalHUD::ShowDamage);
	ASC->OnDeath.AddWeakLambda(this, [this, ASC](const FOrthogonalHit&) { Targets.RemoveSingleSwap(ASC); });
}

void AOrthogonalHUD::ShowDamage(const FOrthogonalHit& Hit)
{
	// Keep the world position so the last number outlives the defeated target.
	const bool bPlayer = Hit.Target.Get() == PlayerOwner->GetPawn();
	if (bPlayer)
	{
		LastThreat = -Hit.Attack.Direction;
		LastDamageTime = GetWorld()->GetTimeSeconds();
	}
	const float Height = Hit.Target->IsA<AOrthogonalTrainingTarget>() ? 170.f : 80.f;
	DamageNumbers.Add({ Hit.Target->GetActorLocation() + FVector(0, bPlayer ? -75 : 70, Height),
		GetWorld()->GetTimeSeconds(), FString::FromInt(FMath::RoundToInt(Hit.HealthLost) * (bPlayer ? -1 : 1)), bPlayer });
}

void AOrthogonalHUD::DrawCombatFeedback(float Unit)
{
	const FLinearColor Ink(.005f, .012f, .021f, .95f);
	UFont* Font = GEngine->GetMediumFont();
	const bool bCrowded = Room.IsValid() && Room->GetRemainingCount() > 1;
	for (const auto& Target : Targets)
	{
		const auto* ASC = Target.Get();
		if (!ASC || ASC->GetStats().GetHealth() <= 0.f)
		{
			continue;
		}
		const UOrthogonalAttributeSet& Stats = ASC->GetStats();
		const bool bEnemy = ASC->GetOwner()->IsA<AOrthogonalChaser>();
		// The back row of spawn sites projects onto the targets' labels at this camera pitch.
		if (bCrowded && !bEnemy && Stats.GetHealth() >= Stats.GetMaxHealth())
		{
			continue;
		}
		const FVector Top = Project(ASC->GetOwner()->GetActorLocation() + FVector(0, 0, bEnemy ? 125 : 260));
		const float Width = (bCrowded ? 48.f : (bEnemy ? 72.f : 92.f)) * Unit;
		const float Height = (bCrowded ? 4.f : 6.f) * Unit;
		const float Left = Top.X - Width * .5f;
		const float Y = Top.Y - 9.f * Unit;
		DrawRect(Ink, Left - 2 * Unit, Y - 2 * Unit, Width + 4 * Unit, Height + 4 * Unit);
		DrawRect(FLinearColor(.11f, .15f, .18f), Left, Y, Width, Height);
		const bool bMelee = bEnemy && !ASC->GetOwner()->IsA<AOrthogonalRanger>();
		const FLinearColor Fill = bMelee ? FLinearColor(1.f, .07f, .045f) : FLinearColor(1.f, .48f, .06f);
		DrawRect(Fill, Left, Y, Width * Stats.GetHealth() / Stats.GetMaxHealth(), Height);
		if (bCrowded)
		{
			continue;
		}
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
		const float X = Screen.X + (Number.bPlayer ? -22 - 18 * T : 5 + 18 * T) * Unit;
		const float Y = Screen.Y - (12 + 94 * T) * Unit;
		DrawText(Number.Text, FLinearColor(0, 0, 0, Alpha), X + Unit, Y + 2 * Unit, Font, 1.45f * Unit);
		const FLinearColor Color = Number.bPlayer ? FLinearColor(1.f, .12f, .09f, Alpha) : FLinearColor(1.f, .84f, .49f, Alpha);
		DrawText(Number.Text, Color, X, Y, Font, 1.45f * Unit);
	}
}

void AOrthogonalHUD::DrawCentered(const FString& Label, float Y, float Size, FLinearColor Color)
{
	FSlateFontInfo Font = GEngine->GetLargeFont()->GetLegacySlateFontInfo();
	Font.Size = FMath::RoundToFloat(Size);
	FCanvasTextItem Text(FVector2D(Canvas->SizeX * .5f, Y), FText::FromString(Label), Font, Color);
	Text.bCentreX = true;
	Text.bCentreY = true;
	Canvas->DrawItem(Text);
}

void AOrthogonalHUD::DrawPlayerStatus(float Unit, const UOrthogonalAbilitySystemComponent& Combat)
{
	const UOrthogonalAttributeSet& Stats = Combat.GetStats();
	const FLinearColor Ink(.004f, .011f, .022f, .94f);
	const FLinearColor Cyan(.11f, .87f, 1.f);
	const FLinearColor Red(1.f, .09f, .06f);
	if (Combat.IsDead())
	{
		const float Mid = Canvas->SizeY * .5f;
		DrawRect(FLinearColor(.002f, .006f, .012f, .64f), 0, 0, Canvas->SizeX, Canvas->SizeY);
		DrawRect(Ink, 0, Mid - 66 * Unit, Canvas->SizeX, 132 * Unit);
		DrawCentered(TEXT("挑战失败"), Mid - 19 * Unit, 26 * Unit, FLinearColor::White);
		DrawCentered(TEXT("按 R 重新挑战"), Mid + 28 * Unit, 15 * Unit, Cyan);
		return;
	}
	const float Fade = 1.f - (GetWorld()->GetTimeSeconds() - LastDamageTime) / .38f;
	if (Fade > 0.f && !LastThreat.IsNearlyZero())
	{
		const FVector Origin = Combat.GetOwner()->GetActorLocation();
		const FVector2D Center(Project(Origin));
		const FVector2D Toward = (FVector2D(Project(Origin + LastThreat * 100.)) - Center).GetSafeNormal();
		const FVector2D Tip = Center + Toward * (54.f - 8.f * Fade) * Unit;
		const FVector2D Across(-Toward.Y, Toward.X);
		for (float Side : { -1.f, 1.f })
		{
			const FVector2D End = Tip + (Across * (Side * 16.f) - Toward * 8.f) * Unit;
			DrawLine(Tip.X, Tip.Y, End.X, End.Y, FLinearColor(.17f, .01f, .01f, Fade), 7.f * Unit);
			DrawLine(Tip.X, Tip.Y, End.X, End.Y, FLinearColor(1.f, .16f, .04f, Fade), 4.f * Unit);
		}
	}
	const float X = Unit * 22.f;
	const float Y = Canvas->SizeY - Unit * 52.f;
	DrawRect(Ink, X, Y, 228 * Unit, 33 * Unit);
	DrawRect(Cyan, X + 10 * Unit, Y + 14 * Unit, 14 * Unit, 5 * Unit);
	DrawRect(Cyan, X + 14.5f * Unit, Y + 9.5f * Unit, 5 * Unit, 14 * Unit);
	const float Fraction = Stats.GetHealth() / Stats.GetMaxHealth();
	DrawRect(FLinearColor(.075f, .12f, .16f), X + 32 * Unit, Y + 11 * Unit, 114 * Unit, 11 * Unit);
	DrawRect(Fraction <= .3f ? Red : Cyan, X + 32 * Unit, Y + 11 * Unit, 114 * Unit * Fraction, 11 * Unit);
	const FString Health = FString::Printf(TEXT("%.0f / %.0f"), Stats.GetHealth(), Stats.GetMaxHealth());
	DrawText(Health, FLinearColor::White, X + 155 * Unit, Y + 7 * Unit, GEngine->GetMediumFont(), 1.1f * Unit);

	DrawWaveStatus(Unit);
}

void AOrthogonalHUD::DrawWaveStatus(float Unit)
{
	const auto* Encounter = Room.Get();
	if (!Encounter)
	{
		return;
	}
	const int32 Wave = Encounter->GetWaveNumber();
	const int32 Total = Encounter->GetWaveCount();
	FString Label;
	FLinearColor Accent(.11f, .87f, 1.f);
	switch (Encounter->GetPhase())
	{
	case EOrthogonalRoomPhase::Warning:
		Label = FString::Printf(TEXT("第 %d / %d 波     敌人来袭  × %d"), Wave, Total, Encounter->GetRemainingCount());
		Accent = FLinearColor(.66f, .4f, 1.f);
		break;
	case EOrthogonalRoomPhase::Fighting:
		Label = FString::Printf(TEXT("第 %d / %d 波     剩余 %d"), Wave, Total, Encounter->GetRemainingCount());
		break;
	case EOrthogonalRoomPhase::Intermission:
		Label = FString::Printf(TEXT("第 %d 波已清空     准备下一波"), Wave);
		break;
	case EOrthogonalRoomPhase::Victory:
		Label = TEXT("挑战成功     按 R 再战");
		Accent = FLinearColor(1.f, .64f, .13f);
		break;
	default:
		return;
	}
	const float Y = Canvas->SizeX < 780 * Unit ? 18 * Unit : Canvas->SizeY - 52 * Unit;
	const float Left = Canvas->SizeX * .5f - 126 * Unit;
	DrawRect(FLinearColor(.004f, .011f, .022f, .94f), Left, Y, 252 * Unit, 33 * Unit);
	DrawCentered(Label, Y + 15 * Unit, 12 * Unit, FLinearColor::White);
	const float Segment = 252 * Unit / Total;
	for (int32 Index = 0; Index < Total; ++Index)
	{
		DrawRect(Index < Wave ? Accent : FLinearColor(.075f, .12f, .16f),
			Left + Index * Segment, Y + 31 * Unit, Segment - 2 * Unit, 2 * Unit);
	}
}

void AOrthogonalHUD::DrawHUD()
{
	Super::DrawHUD();
	const float Unit = FMath::Clamp(Canvas->SizeY / 900.f, .85f, 2.5f);
	if (const auto* Player = Cast<AOrthogonalCharacter>(PlayerOwner->GetPawn()))
	{
		DrawPlayerStatus(Unit, *Player->GetCombat());
		if (Player->GetCombat()->IsDead())
		{
			return;
		}
	}
	DrawCombatFeedback(Unit);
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
