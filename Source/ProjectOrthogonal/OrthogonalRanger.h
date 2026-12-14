#pragma once

#include "CoreMinimal.h"
#include "OrthogonalChaser.h"
#include "OrthogonalChaserData.h"
#include "OrthogonalRanger.generated.h"

class UMaterialInstanceDynamic;
class USoundBase;

UCLASS(BlueprintType)
class PROJECTORTHOGONAL_API UOrthogonalRangerData : public UOrthogonalChaserData
{
	GENERATED_BODY()

public:
	UOrthogonalRangerData();

	UPROPERTY(EditAnywhere, Category="Ranged", meta=(ClampMin="0", Units="cm"))
	float PreferredDistance = 460.f;

	UPROPERTY(EditAnywhere, Category="Ranged", meta=(ClampMin="1", Units="cm/s"))
	float BoltSpeed = 620.f;

	UPROPERTY(EditAnywhere, Category="Ranged", meta=(ClampMin="1", Units="cm"))
	float BoltRange = 1250.f;

	UPROPERTY(EditAnywhere, Category="Ranged", meta=(ClampMin="0", Units="s"))
	float LockedSeconds = .4f;
};

// Shares the chaser's movement, crowd interaction, damage and recovery lifecycle.
UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalRanger : public AOrthogonalChaser
{
	GENERATED_BODY()

public:
	AOrthogonalRanger();

protected:
	virtual void BeginPlay() override;
	virtual void Engage(const FVector& Direction, float Distance, const FCrowd& Crowd, float Step) override;
	virtual void Reposition(const FVector& Direction, float Distance, float Step) override;
	virtual void UpdateAim() override;
	virtual void Strike() override;
	virtual void HideWarning() override;

private:
	FVector ShotOrigin() const;
	float ClearDistance(const FVector& Direction, float Range) const;
	const UOrthogonalRangerData& Tuning() const;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> AimLine;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> AimMaterial;

	UPROPERTY()
	TObjectPtr<USoundBase> CastSound;

	FVector ShotDirection = FVector::ForwardVector;
	bool bLocked = false;
};
