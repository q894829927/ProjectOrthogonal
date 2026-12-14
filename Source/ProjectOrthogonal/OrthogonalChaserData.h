#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "OrthogonalChaserData.generated.h"

// Shared tuning only. Each chaser owns its GAS attributes, target and attack clock.
UCLASS(BlueprintType)
class PROJECTORTHOGONAL_API UOrthogonalChaserData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="1"))
	float StartingHealth = 60.f;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0"))
	float AttackPower = 15.f;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="1", Units="cm/s"))
	float MoveSpeed = 220.f;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="1", Units="cm"))
	float StrikeRadius = 155.f;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0.05", Units="s"))
	float WindupTime = .6f;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0.05", Units="s"))
	float RecoveryTime = .85f;
};
