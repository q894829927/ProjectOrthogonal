#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "UObject/ObjectKey.h"
#include "OrthogonalAbilitySystemComponent.generated.h"

class UOrthogonalAttributeSet;

enum class EOrthogonalAttackKind : uint8 { Direct, Projectile, Area };
enum class EOrthogonalHitStatus : uint8 { Accepted, InvalidTarget, Protected, ApplyFailed };

// The effect context holds live GAS references. The keys retain identity after an actor expires.
struct FOrthogonalAttack
{
	FGameplayEffectContextHandle Context;
	TObjectKey<AActor> Originator;
	TObjectKey<AActor> Instigator;
	TObjectKey<AActor> Causer;
	TObjectKey<AActor> CreditOwner;
	TObjectKey<AActor> ParentCauser;

	// An area has no physical causer. Its branch ID and origin identify the logical carrier.
	uint64 AttackId = 0;
	uint64 BranchId = 0;
	uint64 ParentBranchId = 0;
	uint64 ParentEventId = 0;
	EOrthogonalAttackKind Kind = EOrthogonalAttackKind::Direct;
	FName SourceItemId;
	FName EffectKey;
	FVector Origin = FVector::ZeroVector;

	float Damage = 0.f;
	float AppliedMultiplier = 1.f;
	FVector Direction = FVector::ZeroVector;
	float KnockbackDistance = 0.f;

	static uint64 NextId();
	void ScaleDamage(float Multiplier);
	FOrthogonalAttack MakeProjectile(AActor& Bolt, float Multiplier = 1.f, uint64 TriggerEventId = 0) const;
	FOrthogonalAttack MakeArea(const FVector& Center, float Multiplier, uint64 TriggerEventId) const;

private:
	FOrthogonalAttack MakeBranch(AActor* Carrier, const FVector& Start, float Multiplier, uint64 TriggerEventId) const;
};

struct FOrthogonalHit
{
	FOrthogonalAttack Attack;
	TWeakObjectPtr<AActor> Target;
	// EventId is the accepted hit. Follow-up facts have separate IDs, zero if absent.
	uint64 EventId = 0;
	uint64 ParentEventId = 0;
	uint64 DamageEventId = 0;
	uint64 DeathEventId = 0;
	uint64 KillEventId = 0;
	float HealthBefore = 0.f;
	float HealthLost = 0.f;
	float HealthAfter = 0.f;
};

struct FOrthogonalHitResult
{
	EOrthogonalHitStatus Status = EOrthogonalHitStatus::InvalidTarget;
	FOrthogonalHit Hit;
	bool bKilled = false;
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
	FOrthogonalHitResult ReceiveHit(const FOrthogonalAttack& Attack, const FHitResult& Contact);

	const UOrthogonalAttributeSet& GetStats() const { return *Stats; }
	bool IsAlive() const;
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
