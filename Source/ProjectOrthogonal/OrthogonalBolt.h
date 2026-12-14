#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalBolt.generated.h"

class UMaterialInterface;
class UOrthogonalProjectileCollision;
class UProjectileMovementComponent;
class UStaticMeshComponent;
class USoundBase;

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalBolt : public AActor
{
	GENERATED_BODY()

public:
	AOrthogonalBolt();
	static constexpr float HostileRadius = 12.f;
	void Launch(const FOrthogonalAttack& InAttack, const FVector& Destination);
	void LaunchHostile(const FOrthogonalAttack& InAttack, const FVector& Destination, float Speed, float Range = 1250.f);
	bool IsHostile() const;

private:
	UFUNCTION()
	void Impact(const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UOrthogonalProjectileCollision> Collider;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Core;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Tail;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HostileCore;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HostileTrail;

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TObjectPtr<USoundBase> SparkSound;

	FOrthogonalAttack Attack;
};
