#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "OrthogonalGameMode.generated.h"

class AOrthogonalChaser;
class AOrthogonalCombatRoom;
class UOrthogonalAbilitySystemComponent;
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
	virtual void DrawHUD() override;

private:
	struct FDamageNumber
	{
		FVector Location;
		double StartTime;
		FString Text;
		bool bPlayer;
	};

	void ShowDamage(const FOrthogonalHit& Hit);
	void TrackEnemy(AOrthogonalChaser& Enemy);
	void DrawWaveStatus(float Unit);
	void DrawCombatFeedback(float Unit);
	void DrawPlayerStatus(float Unit, const UOrthogonalAbilitySystemComponent& Combat);
	void DrawCentered(const FString& Label, float Y, float Size, FLinearColor Color);

	TWeakObjectPtr<AOrthogonalCombatRoom> Room;
	TArray<TWeakObjectPtr<UOrthogonalAbilitySystemComponent>> Targets;
	TArray<FDamageNumber> DamageNumbers;
	FVector LastThreat = FVector::ZeroVector;
	double LastDamageTime = -1.;
};
