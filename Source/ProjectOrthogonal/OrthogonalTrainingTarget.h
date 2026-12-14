#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Actor.h"
#include "OrthogonalTrainingTarget.generated.h"

class UOrthogonalAbilitySystemComponent;
class UStaticMeshComponent;

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalTrainingTarget : public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AOrthogonalTrainingTarget();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training", meta=(ClampMin="1"))
	float StartingHealth = 100.f;

	void PlayHitFlash();
	void PlayDefeat();

protected:
	virtual void BeginPlay() override;

private:
	void EndHitFlash();

	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<UOrthogonalAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Flash;

	FTimerHandle FlashTimer;
};
