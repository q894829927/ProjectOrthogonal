#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameplayTagContainer.h"
#include "GenericPlatform/ICursor.h"
#include "OrthogonalGameMode.generated.h"

class AOrthogonalChaser;
class AOrthogonalCombatRoom;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
class UOrthogonalAbilitySystemComponent;
class UOrthogonalInventoryComponent;
struct FOrthogonalHit;

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AOrthogonalGameMode();
};

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void DrawHUD() override;

private:
	struct FDamageNumber
	{
		FVector Location;
		double StartTime;
		float Amount;
		bool bPlayer;
		TWeakObjectPtr<AActor> Target;
		FGameplayTag Status;
		FString Text;
	};

	void ShowDamage(const FOrthogonalHit& Hit);
	void TrackEnemy(AOrthogonalChaser& Enemy);
	void DrawWaveStatus(float Unit);
	void DrawCombatFeedback(float Unit);
	void DrawPlayerStatus(float Unit, const UOrthogonalAbilitySystemComponent& Combat);
	void DrawCentered(const FString& Label, float Y, float Size, FLinearColor Color);
	void DrawLabel(const FString& Label, float X, float Y, float Size, FLinearColor Color, bool bCenter = false);
	void UpdateInventory();
	void SyncReward();
	void CloseReward();
	bool CanResume() const { return PresentedOffer == 0; }
	void SelectReward(int32 Shortcut);
	int32 HoveredShortcut() const;
	void DrawReward();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> RewardMapping;

	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> LocalInputs;
	TWeakObjectPtr<UOrthogonalInventoryComponent> Inventory;
	FString InventorySummary;
	TArray<FBox2D> RewardButtons;
	TArray<FString> RewardEffects;
	int32 PresentedOffer = 0;
	bool bOwnsPause = false;
	EMouseCursor::Type PreviousCursor = EMouseCursor::None;
	EMouseCursor::Type PreviousDefaultCursor = EMouseCursor::None;
	bool bPreviousCursorVisible = false;

	TWeakObjectPtr<AOrthogonalCombatRoom> Room;
	TArray<TWeakObjectPtr<UOrthogonalAbilitySystemComponent>> Targets;
	TArray<FDamageNumber> DamageNumbers;
	FVector LastThreat = FVector::ZeroVector;
	double LastDamageTime = -1.;
};
