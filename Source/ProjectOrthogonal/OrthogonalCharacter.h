#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "OrthogonalKnockback.h"
#include "OrthogonalCharacter.generated.h"

class AOrthogonalBolt;
class UOrthogonalAbilitySystemComponent;
class UOrthogonalGroundRing;
class UOrthogonalInventoryComponent;
class UInputAction;
class UInputMappingContext;
class USoundBase;
class UStaticMeshComponent;
struct FInputActionValue;

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

	friend class FOrthogonalFlightProfileTest;
	friend class FOrthogonalFlightTest;

public:
	AOrthogonalCharacter();
	UOrthogonalAbilitySystemComponent* GetCombat() const { return AbilitySystem; }
	UOrthogonalInventoryComponent* GetInventory() const { return Inventory; }
	void ClearOwnedBolts();
	void StopFiring() { bFiring = false; }
	float GetShotInterval() const { return ShotInterval; }
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void Move(const FInputActionValue& Value);
	void SetFiring(const FInputActionValue& Value);
	void AimAtCursor(APlayerController& Player);
	void Shoot();
	void ReactToDamage(const FOrthogonalHit& Hit);
	void HandleDeath();
	void Retry();

	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<UOrthogonalAbilitySystemComponent> AbilitySystem;

	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<UOrthogonalInventoryComponent> Inventory;

	UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(ClampMin="0"))
	float BaseAttackPower = 15.f;

	UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(ClampMin="0", Units="s"))
	float HitProtectionSeconds = .6f;

	UPROPERTY()
	TObjectPtr<UOrthogonalGroundRing> ProtectionRing;

	UPROPERTY(VisibleAnywhere, Category="Combat")
	TObjectPtr<UStaticMeshComponent> FocusOrb;

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TSubclassOf<AOrthogonalBolt> BoltClass;

	UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(ClampMin="0.05", Units="s"))
	float ShotInterval = 0.16f;

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TObjectPtr<USoundBase> PulseSound;

	UPROPERTY()
	TObjectPtr<USoundBase> ImpactSound;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HitFlash;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputMappingContext> PlayerMapping;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> RetryAction;

	float TimeUntilShot = 0.f;
	bool bFiring = false;
	FOrthogonalKnockback Knockback;
	double FlashUntil = 0.;
};
