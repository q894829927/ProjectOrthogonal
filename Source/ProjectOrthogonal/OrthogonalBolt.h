#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrthogonalAbilitySystemComponent.h"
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
	void Launch(const FOrthogonalAttack& InAttack, const FVector& Destination);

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

	FOrthogonalAttack Attack;
};
