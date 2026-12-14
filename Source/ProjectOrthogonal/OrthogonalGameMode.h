#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "OrthogonalGameMode.generated.h"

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
	virtual void DrawHUD() override;
};
