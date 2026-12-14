#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Actor.h"
#include "OrthogonalChaser.generated.h"

class AOrthogonalCharacter;
class UCapsuleComponent;
class UMaterialInterface;
class UOrthogonalAbilitySystemComponent;
class UOrthogonalChaserData;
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

	void Configure(UOrthogonalChaserData* InData, int32 SpawnIndex);
	void SetTarget(AOrthogonalCharacter* Player);
	bool IsWindingUp() const { return Phase == EPhase::Windup; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class EPhase : uint8 { Pursue, Windup, Recover };

	struct FCrowd
	{
		float SideStep = 0.f;
		float PushResistance = 1.f;
		bool bCanWindUp = true;
	};

	FCrowd ReadCrowd(const FVector& Direction, bool bInRange);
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

	UPROPERTY(Transient)
	TObjectPtr<const UOrthogonalChaserData> Data;

	TWeakObjectPtr<AOrthogonalCharacter> Target;
	FDelegateHandle TargetDamageHandle;
	TArray<FOverlapResult> Neighbors;
	float PreferredSide = 1.f;
	float RecoveryDelay = 0.f;
	EPhase Phase = EPhase::Pursue;
	float TimeLeft = 0.f;
	double FlashUntil = 0.;
	bool bPassingThrough = false;
};
