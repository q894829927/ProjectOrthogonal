#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "UObject/ObjectKey.h"
#include "OrthogonalAbilitySystemComponent.generated.h"

class UOrthogonalAttributeSet;

// The effect context holds live GAS references. The keys retain identity after an actor expires.
struct FOrthogonalAttack
{
	FGameplayEffectContextHandle Context;
	TObjectKey<AActor> Originator;
	TObjectKey<AActor> Causer;
	TObjectKey<AActor> CreditOwner;
	float Damage = 0.f;
	FVector Direction = FVector::ZeroVector;
	float KnockbackDistance = 0.f;
};

struct FOrthogonalHit
{
	FOrthogonalAttack Attack;
	TWeakObjectPtr<AActor> Target;
	float HealthLost = 0.f;
	float HealthAfter = 0.f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOrthogonalCombatEvent, const FOrthogonalHit&);

UCLASS()
class PROJECTORTHOGONAL_API UOrthogonalDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UOrthogonalDamageEffect();
};

UCLASS()
class PROJECTORTHOGONAL_API UOrthogonalAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	void InitializeCombatant(float StartingHealth, float StartingAttack, float HitProtectionSeconds = 0.f);
	FOrthogonalAttack CaptureAttack(AActor& Causer) const;
	void ReceiveHit(const FOrthogonalAttack& Attack, const FHitResult& Hit);

	const UOrthogonalAttributeSet& GetStats() const { return *Stats; }
	bool IsDead() const { return LifeState == ELifeState::Dead; }
	bool IsProtected() const;

	FOrthogonalCombatEvent OnHit;
	FOrthogonalCombatEvent OnDamageReceived;
	FOrthogonalCombatEvent OnDeath;
	FOrthogonalCombatEvent OnKill;

private:
	UPROPERTY()
	TObjectPtr<UOrthogonalAttributeSet> Stats;

	enum class ELifeState : uint8 { Alive, PendingDeath, Dead };
	ELifeState LifeState = ELifeState::Alive;
	float ProtectionDuration = 0.f;
	double ProtectedUntil = 0.;
};
