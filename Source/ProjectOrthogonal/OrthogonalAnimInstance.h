#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "OrthogonalAnimInstance.generated.h"

UCLASS(Transient, Blueprintable)
class PROJECTORTHOGONAL_API UOrthogonalAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
	UPROPERTY(BlueprintReadOnly, Category="Movement")
	float StrafeRight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Movement")
	float StrafeForward = 0.f;
};
