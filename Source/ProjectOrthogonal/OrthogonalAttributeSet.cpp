#include "OrthogonalAttributeSet.h"

#include "GameplayEffectExtension.h"

void UOrthogonalAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float Damage = GetIncomingDamage();
		SetIncomingDamage(0.f);
		SetHealth(FMath::Clamp(GetHealth() - Damage, 0.f, GetMaxHealth()));
	}
}
