#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrthogonalCombatRoom.generated.h"

class AOrthogonalCharacter;
class AOrthogonalBolt;
class UOrthogonalRangerData;
class AOrthogonalChaser;
class UOrthogonalChaserData;
class UOrthogonalGroundRing;
class UOrthogonalItemDefinition;
struct FOrthogonalHit;

UENUM(BlueprintType)
enum class EOrthogonalRoomPhase : uint8
{
	Waiting, Warning, Fighting, Intermission, Victory, Defeat
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOrthogonalEnemySpawned, AOrthogonalChaser&);

UCLASS()
class PROJECTORTHOGONAL_API AOrthogonalCombatRoom : public AActor
{
	GENERATED_BODY()

public:
	AOrthogonalCombatRoom();
	virtual void Tick(float DeltaSeconds) override;
	void Start(AOrthogonalCharacter* Player);
	void RegisterHostileBolt(AOrthogonalBolt& Bolt);
	const TArray<TObjectPtr<UOrthogonalItemDefinition>>& GetItemPool() const { return ItemPool; }
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	UFUNCTION(BlueprintPure, Category="Encounter")
	EOrthogonalRoomPhase GetPhase() const { return Phase; }

	UFUNCTION(BlueprintPure, Category="Encounter")
	int32 GetWaveNumber() const { return WaveIndex + 1; }

	UFUNCTION(BlueprintPure, Category="Encounter")
	int32 GetWaveCount() const { return WaveSizes.Num(); }

	UFUNCTION(BlueprintPure, Category="Encounter")
	int32 GetRemainingCount() const { return Enemies.Num() + Pending; }

	const TArray<TWeakObjectPtr<AOrthogonalChaser>>& GetEnemies() const { return Enemies; }
	FOrthogonalEnemySpawned OnEnemySpawned;

protected:
	virtual void BeginPlay() override;

private:
	void BeginWave();
	void WarnSpawns();
	void SpawnMarkedEnemies();
	bool CanSpawnAt(const FVector& Position) const;
	void HandleEnemyDeath(const FOrthogonalHit& Hit);
	void HandlePlayerDeath(const FOrthogonalHit& Hit);
	void ClearHostileBolts();

	UPROPERTY(EditInstanceOnly, Category="Encounter")
	TArray<TObjectPtr<UOrthogonalItemDefinition>> ItemPool;

	UPROPERTY(EditInstanceOnly, Category="Encounter", meta=(ExactClass))
	TObjectPtr<UOrthogonalChaserData> ChaserData;

	UPROPERTY(EditInstanceOnly, Category="Encounter")
	TObjectPtr<UOrthogonalRangerData> RangerData;

	UPROPERTY(EditInstanceOnly, Category="Encounter", meta=(ClampMin="0"))
	TArray<int32> RangerCounts = { 0, 1, 2, 3 };

	UPROPERTY(EditInstanceOnly, Category="Encounter", meta=(ClampMin="1"))
	TArray<int32> WaveSizes = { 1, 3, 6, 10 };

	// Local floor positions in priority order. Extra positions allow safe relocation.
	UPROPERTY(EditInstanceOnly, Category="Encounter", meta=(MakeEditWidget="true"))
	TArray<FVector> SpawnPoints;

	UPROPERTY(EditInstanceOnly, Category="Encounter", meta=(ClampMin="0.1", Units="s"))
	float WarningSeconds = 1.2f;

	UPROPERTY(EditInstanceOnly, Category="Encounter", meta=(ClampMin="0.1", Units="s"))
	float IntermissionSeconds = 2.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOrthogonalGroundRing>> Markers;

	TWeakObjectPtr<AOrthogonalCharacter> Target;
	TArray<TWeakObjectPtr<AOrthogonalChaser>> Enemies;
	TArray<TWeakObjectPtr<AOrthogonalBolt>> HostileBolts;
	EOrthogonalRoomPhase Phase = EOrthogonalRoomPhase::Waiting;
	int32 WaveIndex = INDEX_NONE;
	int32 Pending = 0;
	int32 Marked = 0;
	float TimeLeft = 0.f;
};
