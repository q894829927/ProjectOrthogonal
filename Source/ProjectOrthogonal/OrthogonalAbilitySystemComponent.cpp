#include "OrthogonalAbilitySystemComponent.h"

#include "OrthogonalAttributeSet.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Data_Damage, "Data.Damage");

UOrthogonalDamageEffect::UOrthogonalDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FSetByCallerFloat Amount;
	Amount.DataTag = TAG_Data_Damage;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UOrthogonalAttributeSet::GetIncomingDamageAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Amount);
}

void UOrthogonalAbilitySystemComponent::InitializeCombatant(float StartingHealth, float StartingAttack, float HitProtectionSeconds)
{
	ProtectionDuration = HitProtectionSeconds;
	AActor* Owner = GetOwner();
	InitAbilityActorInfo(Owner, Owner);
	Stats = NewObject<UOrthogonalAttributeSet>(Owner);
	Stats->InitMaxHealth(StartingHealth);
	Stats->InitHealth(StartingHealth);
	Stats->InitAttackPower(StartingAttack);
	AddAttributeSetSubobject(Stats.Get());
}

FOrthogonalAttack UOrthogonalAbilitySystemComponent::CaptureAttack(AActor& Causer) const
{
	FOrthogonalAttack Attack;
	Attack.Context = MakeEffectContext();
	Attack.Context.AddInstigator(GetAvatarActor(), &Causer);
	Attack.Originator = GetAvatarActor();
	Attack.Causer = &Causer;
	Attack.CreditOwner = GetOwnerActor();
	Attack.Damage = Stats->GetAttackPower();
	return Attack;
}

bool UOrthogonalAbilitySystemComponent::IsProtected() const
{
	return ProtectedUntil > 0. && GetWorld()->GetTimeSeconds() < ProtectedUntil;
}

void UOrthogonalAbilitySystemComponent::ReceiveHit(const FOrthogonalAttack& Attack, const FHitResult& Hit)
{
	if (LifeState != ELifeState::Alive || Stats->GetHealth() <= 0.f || IsProtected())
	{
		return;
	}

	// One context per target. Future piercing hits must not overwrite earlier impact data.
	FOrthogonalHit Result;
	Result.Attack = Attack;
	Result.Attack.Context = Attack.Context.Duplicate();
	Result.Attack.Context.AddHitResult(Hit, true);
	Result.Target = GetAvatarActor();
	const float Before = Stats->GetHealth();
	FGameplayEffectSpec Spec(GetDefault<UOrthogonalDamageEffect>(), Result.Attack.Context, 1.f);
	Spec.SetSetByCallerMagnitude(TAG_Data_Damage, FMath::Max(0.f, Attack.Damage));
	if (!ApplyGameplayEffectSpecToSelf(Spec).WasSuccessfullyApplied())
	{
		return;
	}

	Result.HealthAfter = Stats->GetHealth();
	Result.HealthLost = Before - Result.HealthAfter;
	const bool bLethal = Result.HealthAfter <= 0.f;
	if (bLethal)
	{
		LifeState = ELifeState::PendingDeath;
	}
	if (Result.HealthLost > 0.f && ProtectionDuration > 0.f)
	{
		// Protect against another attacker in this frame, including nested hit callbacks.
		ProtectedUntil = GetWorld()->GetTimeSeconds() + ProtectionDuration;
	}
	OnHit.Broadcast(Result);
	if (Result.HealthLost > 0.f)
	{
		OnDamageReceived.Broadcast(Result);
	}

	// Finish on-hit reactions before committing the lethal hit. A saved target grants no kill.
	if (bLethal)
	{
		if (Stats->GetHealth() > 0.f)
		{
			LifeState = ELifeState::Alive;
			return;
		}
		LifeState = ELifeState::Dead;
		ProtectedUntil = 0.;
		OnDeath.Broadcast(Result);
		AActor* Credit = Attack.CreditOwner.ResolveObjectPtr();
		if (auto* Source = Cast<UOrthogonalAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Credit)))
		{
			Source->OnKill.Broadcast(Result);
		}
	}
}
