#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "UObject/ObjectKey.h"
#include "OrthogonalAbilitySystemComponent.generated.h"

class UOrthogonalAttributeSet;
struct FOrthogonalAttackPlan;
struct FOrthogonalStatuses;
struct FOrthogonalReactionQueue;
enum class EOrthogonalEvent : uint8;

enum class EOrthogonalAttackKind : uint8 { Direct, Projectile, Area, Periodic };
enum class EOrthogonalHitStatus : uint8 { Accepted, InvalidTarget, Protected, ApplyFailed };

// The effect context holds live GAS references. The keys retain identity after an actor expires.
struct FOrthogonalAttack
{
	FGameplayEffectContextHandle Context;
	TSharedPtr<const FOrthogonalAttackPlan> Plan;
	// Effect indices in this plan on the current instantaneous area path only.
	TArray<int32> InstantBursts;
	FGameplayTag StatusTag;
	float CapturedPower = 0.f;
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
	FGameplayTagContainer BeforeStatuses;
	FGameplayTagContainer FinalStatuses;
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

// Synchronous fact view. A grant only broadens eligibility, never this record.
struct FOrthogonalFact
{
	EOrthogonalEvent Type;
	uint64 EventId;
	uint64 ParentEventId;
	const FOrthogonalAttack& Attack;
	TWeakObjectPtr<AActor> Target;
	FVector Point;
	FGameplayTag Status;
	int32 Stacks = 0;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOrthogonalFactEvent, const FOrthogonalFact&);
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
	FOrthogonalHitResult ReceiveHit(const FOrthogonalAttack& Attack, const FHitResult& Contact,
		FOrthogonalReactionQueue* Queue = nullptr);
	void NotifyStatus(EOrthogonalEvent Event, const FOrthogonalAttack& Source, FGameplayTag Status, int32 Stacks);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	const UOrthogonalAttributeSet& GetStats() const { return *Stats; }
	bool IsAlive() const;
	bool IsDead() const { return LifeState == ELifeState::Dead; }
	bool IsProtected() const;

	FOrthogonalFactEvent OnFact;
	FOrthogonalCombatEvent OnHit;
	FOrthogonalCombatEvent OnDamageReceived;
	FOrthogonalCombatEvent OnDeath;
	FOrthogonalCombatEvent OnKill;

private:
	FOrthogonalHitResult ResolveHit(const FOrthogonalAttack& Attack, const FHitResult& Contact);
	FVector GetReactionCenter() const;
	void Dispatch(const FOrthogonalFact& Fact, const FGameplayTagContainer& StatusSnapshot);
	TSharedPtr<FOrthogonalStatuses> Statuses;
	FOrthogonalReactionQueue* ActiveQueue = nullptr;

	UPROPERTY()
	TObjectPtr<UOrthogonalAttributeSet> Stats;

	enum class ELifeState : uint8 { Alive, PendingDeath, Dead };
	ELifeState LifeState = ELifeState::Alive;
	float ProtectionDuration = 0.f;
	double ProtectedUntil = 0.;
};
