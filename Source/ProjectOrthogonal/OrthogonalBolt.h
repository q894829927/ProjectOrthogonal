#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrthogonalBolt.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;
class USoundBase;

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalBolt : public AActor
{
	GENERATED_BODY()

public:
	AOrthogonalBolt();
	void MoveToHands(const FVector& Destination);

private:
	UFUNCTION()
	void Impact(const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Collider;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Core;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Tail;

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TObjectPtr<USoundBase> SparkSound;

	UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(ClampMin="0"))
	float Damage = 15.f;
};
