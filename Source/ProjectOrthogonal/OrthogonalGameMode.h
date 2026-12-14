#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "OrthogonalGameMode.generated.h"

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
	};

	void ShowDamage(const FOrthogonalHit& Hit);
	void DrawTrainingFeedback(float Unit);

	TArray<TWeakObjectPtr<UOrthogonalAbilitySystemComponent>> Targets;
	TArray<FDamageNumber> DamageNumbers;
};
