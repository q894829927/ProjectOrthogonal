#include "OrthogonalGameMode.h"

#include "OrthogonalCharacter.h"
#include "OrthogonalChaser.h"
#include "OrthogonalRanger.h"
#include "OrthogonalCombatRoom.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalInventoryComponent.h"
#include "OrthogonalItemDebug.h"
#include "OrthogonalItemDefinition.h"
#include "OrthogonalTrainingTarget.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Fonts/SlateFontInfo.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"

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
		Inventory = Player->GetInventory();
		Inventory->OnChanged.AddUObject(this, &AOrthogonalHUD::UpdateInventory);
		UpdateInventory();
	}
	TActorIterator<AOrthogonalCombatRoom> Encounter(GetWorld());
	if (Encounter)
	{
		Room = *Encounter;
		Room->OnEnemySpawned.AddUObject(this, &AOrthogonalHUD::TrackEnemy);
		Room->OnOfferChanged.AddUObject(this, &AOrthogonalHUD::SyncReward);
		SyncReward();
		for (const auto& Enemy : Room->GetEnemies())
		{
			TrackEnemy(*Enemy.Get());
		}
	}
}

void AOrthogonalHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Room.IsValid())
	{
		Room->OnOfferChanged.RemoveAll(this);
		Room->OnEnemySpawned.RemoveAll(this);
	}
	if (Inventory.IsValid()) Inventory->OnChanged.RemoveAll(this);
	CloseReward();
	Super::EndPlay(Reason);
}

void AOrthogonalHUD::UpdateInventory()
{
	InventorySummary.Reset();
	for (const auto& Entry : Inventory->GetItems())
	{
		if (!InventorySummary.IsEmpty()) InventorySummary += TEXT("     ");
		InventorySummary += Entry.Definition->DisplayName.ToString();
		if (Entry.Count > 1) InventorySummary += FString::Printf(TEXT(" × %d"), Entry.Count);
	}
}

void AOrthogonalHUD::SyncReward()
{
	if (Room->GetPhase() != EOrthogonalRoomPhase::RewardChoice)
	{
		CloseReward();
		return;
	}
	if (PresentedOffer != 0) return;

	PresentedOffer = Room->GetOfferId();
	for (const auto& Choice : Room->GetChoices())
	{
		// Every card describes one copy. Only the inventory summary shows ownership.
		RewardEffects.Add(Choice->GetEffectDescription().ToString());
	}
	if (auto* Player = Cast<AOrthogonalCharacter>(PlayerOwner->GetPawn())) Player->StopFiring();
	EnableInput(PlayerOwner);
	if (!RewardMapping)
	{
		LocalInputs = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerOwner->GetLocalPlayer());
		RewardMapping = NewObject<UInputMappingContext>(this);
		auto* Enhanced = CastChecked<UEnhancedInputComponent>(InputComponent);
		auto Bind = [&](FKey Key, int32 Shortcut)
		{
			auto* Action = NewObject<UInputAction>(RewardMapping);
			Action->bTriggerWhenPaused = true;
			RewardMapping->MapKey(Action, Key);
			Enhanced->BindAction(Action, ETriggerEvent::Started, this, &AOrthogonalHUD::SelectReward, Shortcut);
		};
		Bind(EKeys::Zero, 0);
		Bind(EKeys::One, 1);
		Bind(EKeys::Two, 2);
		Bind(EKeys::Three, 3);
		Bind(EKeys::LeftMouseButton, INDEX_NONE);
	}
	// The upper context consumes LMB. The default ignore-until-release option applies on
	// both context changes so a held shot cannot choose an item or resume after closing.
	LocalInputs->AddMappingContext(RewardMapping, 10);
	PreviousCursor = PlayerOwner->CurrentMouseCursor;
	PreviousDefaultCursor = PlayerOwner->DefaultMouseCursor;
	bPreviousCursorVisible = PlayerOwner->bShowMouseCursor;
	PlayerOwner->CurrentMouseCursor = PlayerOwner->DefaultMouseCursor = EMouseCursor::Default;
	PlayerOwner->SetShowMouseCursor(true);
	bOwnsPause = PlayerOwner->SetPause(true, FCanUnpause::CreateUObject(this, &AOrthogonalHUD::CanResume));
}

void AOrthogonalHUD::CloseReward()
{
	if (PresentedOffer == 0) return;
	PresentedOffer = 0;
	RewardButtons.Reset();
	RewardEffects.Reset();
	if (LocalInputs.IsValid()) LocalInputs->RemoveMappingContext(RewardMapping);
	if (IsValid(PlayerOwner))
	{
		DisableInput(PlayerOwner);
		PlayerOwner->CurrentMouseCursor = PreviousCursor;
		PlayerOwner->DefaultMouseCursor = PreviousDefaultCursor;
		PlayerOwner->SetShowMouseCursor(bPreviousCursorVisible);
		if (bOwnsPause) PlayerOwner->SetPause(false);
	}
	bOwnsPause = false;
}

int32 AOrthogonalHUD::HoveredShortcut() const
{
	float X, Y;
	if (!PlayerOwner->GetMousePosition(X, Y)) return INDEX_NONE;
	return RewardButtons.IndexOfByPredicate([X, Y](const FBox2D& Box) { return Box.IsInside(FVector2D(X, Y)); });
}

void AOrthogonalHUD::SelectReward(int32 Shortcut)
{
	if (!PresentedOffer || !Room.IsValid()) return;
	if (Shortcut == INDEX_NONE) Shortcut = HoveredShortcut();
	// Numeric shortcuts map to button slots. Slot 0 is the explicit skip request.
	if (Shortcut != INDEX_NONE) Room->TryResolveOffer(PresentedOffer, Shortcut - 1);
}

void AOrthogonalHUD::TrackEnemy(AOrthogonalChaser& Enemy)
{
	auto* ASC = CastChecked<UOrthogonalAbilitySystemComponent>(Enemy.GetAbilitySystemComponent());
	Targets.Add(ASC);
	ASC->OnDamageReceived.AddUObject(this, &AOrthogonalHUD::ShowDamage);
	ASC->OnDeath.AddWeakLambda(this, [this, ASC](const FOrthogonalHit&) { Targets.RemoveSingleSwap(ASC); });
}

namespace
{
	const FLinearColor FireTint(1.f, .19f, .025f);
	const FLinearColor PoisonTint(.46f, 1.f, .08f);

	FLinearColor StatusColor(FGameplayTag Tag)
	{
		return Tag == OrthogonalStatusTags::Burning ? FireTint : PoisonTint;
	}

	// The card and the in-combat marker use the same silhouette at different scales.
	void AddStatusGlyph(TArray<FCanvasUVTri>& Mesh, FGameplayTag Tag, FVector2D Center, double Scale)
	{
		using V = FVector2D;
		auto Fan = [&](V Origin, TConstArrayView<V> Outline, FLinearColor Core, FLinearColor Edge)
		{
			V Previous = Center + Outline.Last() * Scale;
			for (V Corner : Outline)
			{
				auto& T = Mesh.AddDefaulted_GetRef();
				T.V0_Pos = Center + Origin * Scale;
				T.V1_Pos = Previous;
				T.V2_Pos = Center + Corner * Scale;
				T.V0_Color = Core;
				T.V1_Color = T.V2_Color = Edge;
				Previous = T.V2_Pos;
			}
		};
		if (Tag == OrthogonalStatusTags::Burning)
		{
			static const V Flame[] = {
				{0, 48}, {-21, 42}, {-35, 24}, {-37, 4}, {-32, -20}, {-15, -6},
				{-3, -25}, {-4, -55}, {16, -28}, {17, -6}, {34, -18}, {37, 7}, {34, 27}, {20, 42}
			};
			static const V Heart[] = { {0, 47}, {-16, 35}, {-18, 18}, {-8, 23}, {3, -10}, {18, 20}, {14, 38} };
			const FLinearColor Gold(1.f, .72f, .11f);
			Fan(V(0, 14), Flame, Gold, FireTint);
			Fan(V(0, 30), Heart, FLinearColor::White, Gold);
		}
		else if (Tag == OrthogonalStatusTags::Poisoned)
		{
			static const V Drop[] = {
				{0, -54}, {29, -7}, {35, 10}, {32, 26}, {22, 40}, {9, 46},
				{-9, 46}, {-22, 40}, {-32, 26}, {-35, 10}, {-29, -7}
			};
			static const V Glint[] = { {-6, -23}, {-15, 4}, {-16, 21}, {-24, 12}, {-22, 0} };
			Fan(V(-9, 8), Drop, FLinearColor(.85f, 1.f, .61f), PoisonTint);
			Fan(V(-18, 3), Glint, FLinearColor::White, FLinearColor::White);
		}
	}
}

void AOrthogonalHUD::ShowDamage(const FOrthogonalHit& Hit)
{
	// Keep the world position so the last number outlives the defeated target.
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bPlayer = Hit.Target.Get() == PlayerOwner->GetPawn();
	if (bPlayer)
	{
		LastThreat = -Hit.Attack.Direction;
		LastDamageTime = Now;
	}
	const FGameplayTag Status = Hit.Attack.Kind == EOrthogonalAttackKind::Periodic ? Hit.Attack.StatusTag : FGameplayTag();
	if (Status.IsValid())
	{
		// Separate applications can tick together. Sum only their floating text, before rounding.
		for (int32 I = DamageNumbers.Num() - 1; I >= 0 && DamageNumbers[I].StartTime == Now; --I)
		{
			auto& Number = DamageNumbers[I];
			if (Number.Target == Hit.Target && Number.Status == Status)
			{
				Number.Amount += Hit.HealthLost;
				Number.Text.Reset();
				return;
			}
		}
	}
	const float Height = Hit.Target->IsA<AOrthogonalTrainingTarget>() ? 170.f : 80.f;
	const FVector Offset(0, bPlayer || Status.IsValid() ? -75 : 70, Height);
	DamageNumbers.Add({ Hit.Target->GetActorLocation() + Offset, Now, Hit.HealthLost, bPlayer, Hit.Target, Status, {} });
}

void AOrthogonalHUD::DrawCombatFeedback(float Unit)
{
	const FLinearColor Ink(.005f, .012f, .021f, .95f);
	UFont* Font = GEngine->GetMediumFont();
	const bool bCrowded = Room.IsValid() && Room->GetRemainingCount() > 1;
	TArray<FCanvasUVTri> StatusGlyphs;
	for (const auto& Target : Targets)
	{
		const auto* ASC = Target.Get();
		if (!ASC || ASC->GetStats().GetHealth() <= 0.f)
		{
			continue;
		}
		const UOrthogonalAttributeSet& Stats = ASC->GetStats();
		const bool bEnemy = ASC->GetOwner()->IsA<AOrthogonalChaser>();
		const bool bBurning = ASC->GetGameplayTagCount(OrthogonalStatusTags::Burning) > 0;
		const int32 Poison = ASC->GetGameplayTagCount(OrthogonalStatusTags::Poisoned);
		// The back row of spawn sites projects onto the targets' labels at this camera pitch.
		if (bCrowded && !bEnemy && Stats.GetHealth() >= Stats.GetMaxHealth() && !bBurning && !Poison)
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
		float LabelTop = Y - 4 * Unit;
		if (!bCrowded)
		{
			const FString Label = FString::Printf(TEXT("%.0f / %.0f"), Stats.GetHealth(), Stats.GetMaxHealth());
			float W, H;
			GetTextSize(Label, W, H, Font, Unit);
			LabelTop -= H;
			DrawText(Label, Ink, Top.X - .5f * W + Unit, LabelTop + Unit, Font, Unit);
			DrawText(Label, FLinearColor::White, Top.X - .5f * W, LabelTop, Font, Unit);
		}
		if (bBurning || Poison)
		{
			const FString Stacks = Poison ? FString::FromInt(Poison) : FString();
			float W = 0.f, H = 0.f;
			if (Poison) GetTextSize(Stacks, W, H, Font, Unit);
			const float BadgeW = ((bBurning ? 17.f : 0.f) + (Poison ? 17.f : 0.f) + 4.f) * Unit + W;
			const float BadgeY = LabelTop - 11 * Unit;
			const float BadgeX = Top.X - .5f * BadgeW;
			DrawRect(Ink, BadgeX, BadgeY - 10 * Unit, BadgeW, 20 * Unit);
			if (bBurning)
			{
				AddStatusGlyph(StatusGlyphs, OrthogonalStatusTags::Burning, FVector2D(BadgeX + 10 * Unit, BadgeY), .15 * Unit);
			}
			if (Poison)
			{
				const float NumberX = BadgeX + BadgeW - W - 3 * Unit;
				AddStatusGlyph(StatusGlyphs, OrthogonalStatusTags::Poisoned, FVector2D(NumberX - 8 * Unit, BadgeY), .15 * Unit);
				DrawText(Stacks, PoisonTint, NumberX, BadgeY - .5f * H, Font, Unit);
			}
		}
	}
	if (!StatusGlyphs.IsEmpty()) Canvas->K2_DrawTriangle(nullptr, MoveTemp(StatusGlyphs));

	const double Now = GetWorld()->GetTimeSeconds();
	constexpr float Lifetime = .55f;
	DamageNumbers.RemoveAll([Now](const FDamageNumber& Number) { return Now - Number.StartTime >= Lifetime; });
	for (FDamageNumber& Number : DamageNumbers)
	{
		if (Number.Text.IsEmpty())
		{
			const int32 Amount = FMath::RoundToInt(Number.Amount);
			Number.Text = Amount == 0 ? TEXT("<1") : FString::FromInt(Number.bPlayer ? -Amount : Amount);
		}
		const float T = (Now - Number.StartTime) / Lifetime;
		const float Alpha = FMath::Min(1.f, (1.f - T) * 3.f);
		const FVector Screen = Project(Number.Location);
		const bool bLeft = Number.bPlayer || Number.Status.IsValid();
		const float Lane = Number.Status == OrthogonalStatusTags::Poisoned ? 30.f : 0.f;
		const float X = Screen.X + (bLeft ? -22 - Lane - 18 * T : 5 + 18 * T) * Unit;
		const float Y = Screen.Y - (12 + 94 * T) * Unit;
		DrawText(Number.Text, FLinearColor(0, 0, 0, Alpha), X + Unit, Y + 2 * Unit, Font, 1.45f * Unit);
		FLinearColor Color = Number.bPlayer ? FLinearColor(1.f, .12f, .09f)
			: Number.Status.IsValid() ? StatusColor(Number.Status) : FLinearColor(1.f, .84f, .49f);
		Color.A = Alpha;
		DrawText(Number.Text, Color, X, Y, Font, 1.45f * Unit);
	}
}

void AOrthogonalHUD::DrawCentered(const FString& Label, float Y, float Size, FLinearColor Color)
{
	DrawLabel(Label, Canvas->SizeX * .5f, Y, Size, Color, true);
}

void AOrthogonalHUD::DrawLabel(const FString& Label, float X, float Y, float Size, FLinearColor Color, bool bCenter)
{
	FSlateFontInfo Font = GEngine->GetLargeFont()->GetLegacySlateFontInfo();
	Font.Size = FMath::Max(1.f, FMath::RoundToFloat(Size));
	FCanvasTextItem Text(FVector2D(X, Y), FText::FromString(Label), Font, Color);
	Text.bCentreX = bCenter;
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

namespace
{
	using EIcon = EOrthogonalItemEffectKind;

	FLinearColor MechanicColor(const FOrthogonalItemEffect& Effect)
	{
		switch (Effect.Kind)
		{
		case EIcon::Pierce:       return FLinearColor(.035f, .88f, .61f);
		case EIcon::Split:        return FLinearColor(.66f, .32f, 1.f);
		case EIcon::Ricochet:     return FLinearColor(1.f, .58f, .085f);
		case EIcon::Shockwave:    return FLinearColor(1.f, .23f, .34f);
		case EIcon::ApplyStatus:  return StatusColor(Effect.StatusTag);
		case EIcon::Burst:        return FLinearColor(1.f, .13f, .54f);
		case EIcon::GrantTrigger: return FLinearColor(.31f, .53f, 1.f);
		default:                  return FLinearColor(.055f, .71f, 1.f);
		}
	}

	// Draw the actual pattern in a 120-unit square. All wedges share one Canvas batch.
	void DrawPattern(UCanvas& Surface, const FOrthogonalItemEffect& Effect, FVector2D Center, double Scale, const FLinearColor& Panel)
	{
		using V = FVector2D;
		const EIcon Kind = Effect.Kind;
		const FLinearColor Tint = MechanicColor(Effect);
		const FLinearColor Glow = FLinearColor::LerpUsingHSV(Panel, Tint, .42f);
		const FLinearColor Light = FMath::Lerp(Tint, FLinearColor::White, .83f);
		TArray<FCanvasUVTri> Mesh;
		Mesh.Reserve(Kind == EIcon::Shockwave ? 360 : 120);
		auto Tri = [&](V A, V B, V C, FLinearColor CA, FLinearColor CB, FLinearColor CC)
		{
			auto& T = Mesh.AddDefaulted_GetRef();
			T.V0_Pos = Center + A * Scale;
			T.V1_Pos = Center + B * Scale;
			T.V2_Pos = Center + C * Scale;
			T.V0_Color = CA;
			T.V1_Color = CB;
			T.V2_Color = CC;
		};
		auto Circle = [&](V Origin, double Radius, FLinearColor Core, FLinearColor Edge)
		{
			for (int32 I = 0; I < 32; ++I)
			{
				const V Ray(0., Radius);
				Tri(Origin, Origin + Ray.GetRotated(I * 11.25), Origin + Ray.GetRotated((I + 1) * 11.25), Core, Edge, Edge);
			}
		};
		auto Ring = [&](V Origin, double Radius, double Width, FLinearColor Ink)
		{
			for (int32 I = 0; I < 40; ++I)
			{
				const V A = V(0., 1.).GetRotated(I * 9.);
				const V B = V(0., 1.).GetRotated((I + 1) * 9.);
				const V InnerA = Origin + A * (Radius - Width), InnerB = Origin + B * (Radius - Width);
				Tri(Origin + A * Radius, Origin + B * Radius, InnerA, Ink, Ink, Ink);
				Tri(InnerA, InnerB, Origin + B * Radius, Ink, Ink, Ink);
			}
		};
		auto Ray = [&](V From, V To, double Width)
		{
			const V Axis = (To - From).GetSafeNormal();
			const V Across(-Axis.Y, Axis.X);
			const V Base = To - Axis * (Width * 1.9);
			for (double Side : { -1., 1. })
			{
				const V Wing = Base + Across * (Side * Width);
				Tri(From, Base, Wing, Glow, Light, Tint);
				Tri(Base, Wing, To, Light, Tint, Light);
			}
		};
		const V O = V::ZeroVector;
		Circle(O, 79., FMath::Lerp(Panel, Tint, .23f), Panel);
		switch (Kind)
		{
		case EIcon::Multishot:
			for (double Side : { -1., 1. }) Ray(V(Side * 6, 39), V(Side * 46, -25), 9.);
			Ray(V(0, 47), V(0, -52), 11.);
			break;
		case EIcon::Pierce:
			Ring(V(-15, 15), 24., 3., Tint);
			Ring(V(14, -14), 22., 3., Tint);
			Ray(V(-48, 48), V(47, -47), 10.);
			break;
		case EIcon::Ricochet:
			Tri(V(-51, 34), V(54, 34), V(-2, 44), Tint, Tint, Glow);
			Tri(V(-46, -19), V(-9, 33), V(1, 33), Tint, Light, Light);
			Ray(V(-6, 34), V(43, -47), 11.);
			Circle(V(-5, 32), 6., Light, Tint);
			break;
		case EIcon::Split:
			Ray(V(0, 53), V(0, 0), 9.);
			for (double Side : { -1., 1. }) Ray(V(0, 7), V(Side * 44, -38), 9.);
			Circle(V(0, 4), 7., Light, Tint);
			break;
		case EIcon::Shockwave:
			Ring(O, 47., 2., Tint);
			Ring(O, 33., 5., Tint);
			for (int32 I = 0; I < 4; ++I) Ray(O, V(0, 24).GetRotated(I * 90.), 5.);
			Circle(O, 10., Light, Tint);
			break;
		case EIcon::ApplyStatus:
			AddStatusGlyph(Mesh, Effect.StatusTag, Center, Scale);
			break;
		case EIcon::Burst:
			for (int32 I = 0; I < 8; ++I)
			{
				const double Angle = I * 45. + 12.;
				const V Tip = V(0, I % 2 ? 36 : 54).GetRotated(Angle);
				for (double Side : { -1., 1. })
				{
					Tri(O, Tip, V(0, 19).GetRotated(Angle + Side * 22.5), Light, Tint, Tint);
				}
			}
			Circle(O, 12., FLinearColor::White, Light);
			break;
		case EIcon::GrantTrigger:
			Ring(O, 37., 3., Tint);
			Tri(V(28, -54), V(-29, 8), V(7, -8), Light, Tint, Light);
			Tri(V(-29, 8), V(7, -8), V(29, -8), Tint, Light, Tint);
			Tri(V(-28, 54), V(29, -8), V(-7, 8), Light, Tint, Light);
			Tri(V(29, -8), V(-7, 8), V(-29, 8), Tint, Light, Tint);
			break;
		}
		Surface.K2_DrawTriangle(nullptr, MoveTemp(Mesh));
	}
}

void AOrthogonalHUD::DrawReward()
{
	const auto& Choices = Room->GetChoices();
	const float S = FMath::Min(Canvas->SizeX / 1140.f, Canvas->SizeY / 680.f);
	const float Mid = Canvas->SizeX * .5f;
	const float Top = Canvas->SizeY * .5f - 149 * S;
	const float W = 292 * S, H = 322 * S, Gap = 20 * S;
	const float Left = Mid - (Choices.Num() * (W + Gap) - Gap) * .5f;
	const float Bottom = Top + H + 58 * S;
	const FLinearColor Paper(.95f, .98f, 1.f);
	const FLinearColor Muted(.54f, .65f, .76f);
	const FLinearColor Ink(.006f, .014f, .029f);
	const FLinearColor Line(.065f, .106f, .155f);
	const FLinearColor Cyan(.14f, .86f, 1.f);
	DrawRect(FLinearColor(.001f, .003f, .009f, .82f), 0, 0, Canvas->SizeX, Canvas->SizeY);
	const float TextSize = 14 * S;
	DrawCentered(FString::Printf(TEXT("第 %d 波完成    /    选择一件道具"), Room->GetWaveNumber()), Top - 48 * S, TextSize, Paper);
	DrawRect(Cyan, Mid - 186 * S, Top - 49 * S, 37 * S, 2 * S);
	DrawRect(Cyan, Mid + 149 * S, Top - 49 * S, 37 * S, 2 * S);

	RewardButtons.SetNum(Choices.Num() + 1);
	RewardButtons[0] = FBox2D(FVector2D(Mid - 78 * S, Bottom - 23 * S), FVector2D(Mid + 78 * S, Bottom + 23 * S));
	for (int32 I = 0; I < Choices.Num(); ++I)
	{
		const float X = Left + I * (W + Gap);
		RewardButtons[I + 1] = FBox2D(FVector2D(X, Top), FVector2D(X + W, Top + H));
	}
	const int32 Hovered = HoveredShortcut();
	for (int32 I = 0; I < Choices.Num(); ++I)
	{
		const auto& Item = *Choices[I];
		const auto& Effect = Item.Effects[0];
		const FLinearColor Tint = MechanicColor(Effect);
		const int32 Key = I + 1;
		const bool bHot = Hovered == Key;
		const float X = RewardButtons[Key].Min.X;
		const float Center = X + W * .5f;
		const float Border = bHot ? 3 * S : 1.f;
		const FLinearColor Panel = bHot ? FMath::Lerp(Ink, Tint, .048f) : Ink;
		DrawRect(bHot ? Tint : Line, X, Top, W, H);
		DrawRect(Panel, X + Border, Top + Border, W - 2 * Border, H - 2 * Border);
		DrawRect(Tint, X, Top, W, 3 * S);
		DrawPattern(*Canvas, Effect, FVector2D(Center, Top + 91 * S), S, Panel);

		DrawRect(bHot ? Tint : Line, X + 17 * S, Top + 17 * S, 29 * S, 29 * S);
		DrawLabel(FString::FromInt(Key), X + 31.5f * S, Top + 31 * S, TextSize, bHot ? Ink : Paper, true);
		const TCHAR* State = Item.MaxCopies == 1 ? TEXT("唯一") : TEXT("可叠加");
		const TCHAR* Rarity = Item.Rarity == EOrthogonalItemRarity::Common ? TEXT("普通")
			: Item.Rarity == EOrthogonalItemRarity::Uncommon ? TEXT("精良") : TEXT("稀有");
		auto Label = [&](const FString& Value, float Y, const FLinearColor& Color)
		{
			DrawLabel(Value, Center, Top + Y * S, TextSize, Color, true);
		};
		Label(Item.DisplayName.ToString(), 169, Paper);
		Label(FString::Printf(TEXT("%s   ·   %s"), Rarity, State), 201, Tint);
		DrawRect(bHot ? Tint : Line, X + 30 * S, Top + 225 * S, W - 60 * S, 1.f);
		FString First, Second;
		if (RewardEffects[I].Split(TEXT("，"), &First, &Second))
		{
			Label(First + TEXT("，"), 254, Paper);
			Label(Second, 281, Paper);
		}
		else Label(RewardEffects[I], 267, Paper);
	}

	const bool bSkip = Hovered == 0;
	DrawRect(bSkip ? Paper : Ink, Mid - 78 * S, Bottom - 23 * S, 156 * S, 46 * S);
	DrawCentered(TEXT("0    放弃奖励"), Bottom, TextSize, bSkip ? Ink : Paper);
	if (!InventorySummary.IsEmpty()) DrawCentered(TEXT("已持有    ") + InventorySummary, Bottom + 51 * S, TextSize, Muted);
}

void AOrthogonalHUD::DrawHUD()
{
	Super::DrawHUD();
	const float Unit = FMath::Clamp(Canvas->SizeY / 900.f, .85f, 2.5f);
	if (PresentedOffer && Room.IsValid())
	{
		DrawReward();
		return;
	}
	if (const auto* Player = Cast<AOrthogonalCharacter>(PlayerOwner->GetPawn()))
	{
		DrawPlayerStatus(Unit, *Player->GetCombat());
		if (Player->GetCombat()->IsDead())
		{
			return;
		}
	}
	DrawCombatFeedback(Unit);
	if (!InventorySummary.IsEmpty())
	{
		const float Width = (24.f + InventorySummary.Len() * 15.f) * Unit;
		const float Y = Canvas->SizeX < 780 * Unit ? 62 * Unit : 20 * Unit;
		DrawRect(FLinearColor(.004f, .011f, .022f, .9f), 22 * Unit, Y, Width, 32 * Unit);
		DrawLabel(InventorySummary, 34 * Unit, Y + 15 * Unit, 11 * Unit, FLinearColor(.67f, .95f, 1.f));
	}
	OrthogonalItemDebug::Draw(*this, Unit);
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
