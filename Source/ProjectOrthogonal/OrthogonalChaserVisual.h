#pragma once

class AActor;
class USceneComponent;
class UStaticMeshComponent;

struct FOrthogonalChaserVisual
{
	// Call from the actor constructor. The returned lens can flash independently of the shell.
	static UStaticMeshComponent* Build(AActor& Actor, USceneComponent* VisualRoot);
	static UStaticMeshComponent* BuildRanger(AActor& Actor, USceneComponent* VisualRoot);
};
