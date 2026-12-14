#include "OrthogonalAbilitySystemComponent.h"

#include "OrthogonalAttributeSet.h"
#include "OrthogonalReactions.h"
#include "OrthogonalStatus.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Orthogonal_Status, "Status");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Data_Damage, "Data.Damage");
DEFINE_LOG_CATEGORY_STATIC(LogOrthogonalCombat, Log, All);

uint64 FOrthogonalAttack::NextId()
{
	check(IsInGameThread());
	static uint64 LastId = 0;
	return ++LastId;
}

void FOrthogonalAttack::ScaleDamage(float Multiplier)
{
	Damage *= Multiplier;
	AppliedMultiplier *= Multiplier;
}

FOrthogonalAttack FOrthogonalAttack::MakeBranch(AActor* Carrier, const FVector& Start, float Multiplier, uint64 TriggerEventId) const
{
	// Sibling projectiles share the shot, but only a triggered branch inherits a parent.
	FOrthogonalAttack Branch = *this;
	Branch.BranchId = NextId();
	Branch.ParentEventId = TriggerEventId;
	Branch.ParentBranchId = TriggerEventId ? BranchId : 0;
	Branch.ParentCauser = TriggerEventId ? Causer : TObjectKey<AActor>();
	Branch.Causer = Carrier;
	Branch.Origin = Start;
	Branch.Context = Context.Duplicate();
	Branch.Context.Get()->SetEffectCauser(Carrier);
	Branch.Context.AddOrigin(Start);
	Branch.ScaleDamage(Multiplier);
	return Branch;
}

FOrthogonalAttack FOrthogonalAttack::MakeProjectile(AActor& Bolt, float Multiplier, uint64 TriggerEventId) const
{
	FOrthogonalAttack Branch = MakeBranch(&Bolt, Bolt.GetActorLocation(), Multiplier, TriggerEventId);
	Branch.Kind = EOrthogonalAttackKind::Projectile;
	Branch.Direction = Bolt.GetActorForwardVector().GetSafeNormal2D();
	return Branch;
}

FOrthogonalAttack FOrthogonalAttack::MakeArea(const FVector& Center, float Multiplier, uint64 TriggerEventId) const
{
	FOrthogonalAttack Branch = MakeBranch(nullptr, Center, Multiplier, TriggerEventId);
	Branch.Kind = EOrthogonalAttackKind::Area;
	Branch.Direction = FVector::ZeroVector;
	Branch.KnockbackDistance = 0.f;
	return Branch;
}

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
	Attack.AttackId = FOrthogonalAttack::NextId();
	Attack.BranchId = FOrthogonalAttack::NextId();
	Attack.Kind = &Causer == GetAvatarActor() ? EOrthogonalAttackKind::Direct : EOrthogonalAttackKind::Projectile;
	Attack.Origin = Causer.GetActorLocation();
	Attack.Context = MakeEffectContext();
	Attack.Context.AddInstigator(GetAvatarActor(), &Causer);
	Attack.Context.AddOrigin(Attack.Origin);
	Attack.Originator = GetAvatarActor();
	Attack.Instigator = GetAvatarActor();
	Attack.Causer = &Causer;
	Attack.CreditOwner = GetOwnerActor();
	Attack.Damage = Attack.CapturedPower = Stats->GetAttackPower();
	return Attack;
}

bool UOrthogonalAbilitySystemComponent::IsAlive() const
{
	return LifeState == ELifeState::Alive && IsValid(GetAvatarActor()) && IsValid(Stats.Get()) && Stats->GetHealth() > 0.f;
}

bool UOrthogonalAbilitySystemComponent::IsProtected() const
{
	return ProtectedUntil > 0. && GetWorld()->GetTimeSeconds() < ProtectedUntil;
}

FOrthogonalHitResult UOrthogonalAbilitySystemComponent::ReceiveHit(const FOrthogonalAttack& Attack, const FHitResult& Contact,
	FOrthogonalReactionQueue* Queue)
{
	FOrthogonalReactionQueue Local;
	FOrthogonalHitResult Result;
	{
		TGuardValue<FOrthogonalReactionQueue*> Scope(ActiveQueue, Queue ? Queue : &Local);
		Result = ResolveHit(Attack, Contact);
	}
	if (!Queue) Local.Drain();
	return Result;
}

FOrthogonalHitResult UOrthogonalAbilitySystemComponent::ResolveHit(const FOrthogonalAttack& Attack, const FHitResult& Contact)
{
	using E = EOrthogonalEvent;
	using K = EOrthogonalAttackKind;
	FOrthogonalHitResult Result;
	if (!IsAlive())
	{
		return Result;
	}
	if (IsProtected())
	{
		Result.Status = EOrthogonalHitStatus::Protected;
		return Result;
	}

	// One context per target. Future piercing hits must not overwrite earlier impact data.
	FOrthogonalHit& Hit = Result.Hit;
	Hit.Attack = Attack;
	Hit.Attack.Context = Attack.Context.Duplicate();
	Hit.Attack.Context.AddHitResult(Contact, true);
	Hit.Attack.Context.AddOrigin(Attack.Origin);
	Hit.Target = GetAvatarActor();
	auto CaptureStatuses = [this](FGameplayTagContainer& ResultTags)
	{
		for (const auto& Tag : GetOwnedGameplayTags())
		{
			if (Tag.MatchesTag(TAG_Orthogonal_Status)) ResultTags.AddTag(Tag);
		}
	};
	CaptureStatuses(Hit.BeforeStatuses);
	Hit.HealthBefore = Stats->GetHealth();
	FGameplayEffectSpec Spec(GetDefault<UOrthogonalDamageEffect>(), Hit.Attack.Context, 1.f);
	Spec.SetSetByCallerMagnitude(TAG_Data_Damage, FMath::Max(0.f, Attack.Damage));
	if (!ApplyGameplayEffectSpecToSelf(Spec).WasSuccessfullyApplied())
	{
		Result.Status = EOrthogonalHitStatus::ApplyFailed;
		UE_LOG(LogOrthogonalCombat, Log, TEXT("Damage application rejected: target=%s attack=%llu branch=%llu"),
			*GetNameSafe(GetAvatarActor()), Attack.AttackId, Attack.BranchId);
		return Result;
	}

	Result.Status = EOrthogonalHitStatus::Accepted;
	// A periodic tick can deal damage and kill, but it is not another physical contact.
	if (Attack.Kind != K::Periodic) Hit.EventId = FOrthogonalAttack::NextId();
	Hit.ParentEventId = Attack.ParentEventId;
	Hit.HealthAfter = Stats->GetHealth();
	Hit.HealthLost = Hit.HealthBefore - Hit.HealthAfter;
	const bool bLethal = Hit.HealthAfter <= 0.f;
	if (bLethal)
	{
		LifeState = ELifeState::PendingDeath;
	}
	if (Hit.HealthLost > 0.f)
	{
		Hit.DamageEventId = FOrthogonalAttack::NextId();
		// Protect against another attacker in this frame, including nested hit callbacks.
		if (ProtectionDuration > 0.f)
		{
			ProtectedUntil = GetWorld()->GetTimeSeconds() + ProtectionDuration;
		}
	}
	FVector EventPoint = Contact.ImpactPoint;
	const auto Emit = [&](E Type, uint64 Id, uint64 Parent, const FGameplayTagContainer& Tags)
	{
		Dispatch({Type, Id, Parent, Hit.Attack, Hit.Target, EventPoint, Attack.StatusTag}, Tags);
	};
	if (Hit.EventId)
	{
		const E ContactType = Attack.Kind == K::Projectile ? E::ProjectileHit : Attack.Kind == K::Area ? E::AreaHit : E::Hit;
		Emit(ContactType, Hit.EventId, Hit.ParentEventId, Hit.BeforeStatuses);
		OnHit.Broadcast(Hit);
	}
	if (Hit.DamageEventId)
	{
		Emit(E::Damage, Hit.DamageEventId, Hit.EventId ? Hit.EventId : Hit.ParentEventId, Hit.BeforeStatuses);
		OnDamageReceived.Broadcast(Hit);
	}
	CaptureStatuses(Hit.FinalStatuses);

	// Finish on-hit reactions before committing the lethal hit. A saved target grants no kill.
	if (bLethal)
	{
		if (Stats->GetHealth() > 0.f)
		{
			LifeState = ELifeState::Alive;
			return Result;
		}
		LifeState = ELifeState::Dead;
		ProtectedUntil = 0.;
		Result.bKilled = true;
		// Capture once before death listeners can disable or move the victim's hurtbox.
		EventPoint = GetReactionCenter();
		Hit.DeathEventId = FOrthogonalAttack::NextId();
		Emit(E::Death, Hit.DeathEventId, Hit.DamageEventId, Hit.FinalStatuses);
		OnDeath.Broadcast(Hit);
		AActor* Credit = Attack.CreditOwner.ResolveObjectPtr();
		if (auto* Source = Cast<UOrthogonalAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Credit)))
		{
			Hit.KillEventId = FOrthogonalAttack::NextId();
			Emit(E::Kill, Hit.KillEventId, Hit.DeathEventId, Hit.FinalStatuses);
			Source->OnKill.Broadcast(Hit);
		}
		if (Statuses) Statuses->Clear(*this);
	}
	return Result;
}
