#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Actor.h"
#include "OrthogonalKnockback.h"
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
	void SetSpawnOrder(int32 Order) { SpawnOrder = Order; }
	int32 GetSpawnOrder() const { return SpawnOrder; }
	void SetTarget(AOrthogonalCharacter* Player);
	bool IsWindingUp() const { return Phase == EPhase::Windup; }

protected:
	explicit AOrthogonalChaser(bool bRanged);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	enum class EPhase : uint8 { Pursue, Windup, Recover };

	struct FCrowd
	{
		float SideStep = 0.f;
		float PushResistance = 1.f;
		bool bCanWindUp = true;
	};

	virtual void Engage(const FVector& Direction, float Distance, const FCrowd& Crowd, float Step);
	virtual void Reposition(const FVector& Direction, float Distance, float Step) {}
	void StartRecovery();
	void MoveAlongFloor(const FVector& Delta);

	UPROPERTY(Transient)
	TObjectPtr<const UOrthogonalChaserData> Data;

	TWeakObjectPtr<AOrthogonalCharacter> Target;
	float PreferredSide = 1.f;
	float TimeLeft = 0.f;
	float RecoveryDelay = 0.f;
	EPhase Phase = EPhase::Pursue;
	const bool bRangedEnemy = false;

private:
	FCrowd ReadCrowd(const FVector& Direction, bool bInRange);
	bool CanReachPlayer() const;
	void Strike();
	void HideWarning();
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

	FDelegateHandle TargetDamageHandle;
	TArray<FOverlapResult> Neighbors;
	FOrthogonalKnockback Knockback;
	FVector BaseEyeScale;
	double FlashUntil = 0.;
	bool bPassingThrough = false;
	int32 SpawnOrder = 0;
};
