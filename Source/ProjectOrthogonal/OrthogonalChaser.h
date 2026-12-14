#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Actor.h"
#include "OrthogonalChaser.generated.h"

class AOrthogonalCharacter;
class UCapsuleComponent;
class UMaterialInterface;
class UOrthogonalAbilitySystemComponent;
class UOrthogonalGroundRing;
class UStaticMeshComponent;

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalChaser : public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AOrthogonalChaser();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void Tick(float DeltaSeconds) override;

	void SetTarget(AOrthogonalCharacter* Player);
	bool IsWindingUp() const { return Phase == EPhase::Windup; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class EPhase : uint8 { Pursue, Windup, Recover };

	bool CanReachPlayer() const;
	void Strike();
	void MoveAlongFloor(const FVector& Delta);
	void SetPassThrough(bool bEnabled);
	void OnDefeated();
	void UpdateVisuals();

	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<UOrthogonalAbilitySystemComponent> AbilitySystem;

	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<UCapsuleComponent> Body;

	UPROPERTY()
	TObjectPtr<UOrthogonalGroundRing> WarningRing;

	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Eye;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> EyeMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FlashMaterial;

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

	TWeakObjectPtr<AOrthogonalCharacter> Target;
	EPhase Phase = EPhase::Pursue;
	float TimeLeft = 0.f;
	double FlashUntil = 0.;
	bool bPassingThrough = false;
};
