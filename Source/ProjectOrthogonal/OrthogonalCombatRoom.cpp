#include "OrthogonalCombatRoom.h"

#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalBolt.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalChaser.h"
#include "OrthogonalChaserData.h"
#include "OrthogonalGroundRing.h"
#include "OrthogonalInventoryComponent.h"
#include "OrthogonalItemDefinition.h"
#include "OrthogonalRanger.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace
{
	constexpr double SpawnHeight = 96.;
	constexpr double MarkerHeight = 2.;
	constexpr double SafeDistance = 280.;
}

AOrthogonalCombatRoom::AOrthogonalCombatRoom()
{
	// Keep reward draws independent of combat and sound randomization.
	RewardStream.Initialize(FName());
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FloorOrigin")));
	SpawnPoints = {
		{-65, 650, 0}, {-410, -590, 0}, {440, -115, 0},
		{410, 755, 0}, {175, -805, 0}, {-445, 335, 0},
		{-80, -335, 0}, {450, -550, 0}, {440, 340, 0}, {-420, 820, 0},
		{-450, -150, 0}, {-130, -830, 0}, {100, 840, 0}, {10, 275, 0}
	};
}

#if WITH_EDITOR
EDataValidationResult AOrthogonalCombatRoom::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Base = Super::IsDataValid(Context);
	FString Error;
	if (!UOrthogonalItemDefinition::ValidatePool(ItemPool, Error))
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	return Base == EDataValidationResult::Invalid ? Base : EDataValidationResult::Valid;
}
#endif

void AOrthogonalCombatRoom::BeginPlay()
{
	Super::BeginPlay();
	if (auto* Player = Cast<AOrthogonalCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		Start(Player);
	}
}

void AOrthogonalCombatRoom::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Target.IsValid()) Target->GetCombat()->OnDeath.RemoveAll(this);
	for (const auto& Enemy : Enemies)
	{
		if (Enemy.IsValid())
		{
			CastChecked<UOrthogonalAbilitySystemComponent>(Enemy->GetAbilitySystemComponent())->OnDeath.RemoveAll(this);
		}
	}
	Phase = EOrthogonalRoomPhase::Waiting;
	CloseOffer();
	Super::EndPlay(Reason);
}

void AOrthogonalCombatRoom::Start(AOrthogonalCharacter* Player)
{
	if (Phase != EOrthogonalRoomPhase::Waiting || !Player || Player->GetCombat()->IsDead())
	{
		return;
	}
	if (!ensureMsgf(!WaveSizes.IsEmpty() && !SpawnPoints.IsEmpty() &&
		!WaveSizes.ContainsByPredicate([](int32 Size) { return Size <= 0; }), TEXT("Invalid room waves or spawn points")))
	{
		return;
	}
	Target = Player;
	Player->GetCombat()->OnDeath.AddWeakLambda(this, [this](const FOrthogonalHit&) { HandlePlayerDeath(); });
	BeginWave();
}

void AOrthogonalCombatRoom::BeginWave()
{
	Pending = WaveSizes[++WaveIndex];
	WarnSpawns();
}

bool AOrthogonalCombatRoom::CanSpawnAt(const FVector& Position) const
{
	if (FVector::DistSquared2D(Position, Target->GetActorLocation()) < FMath::Square(SafeDistance))
	{
		return false;
	}

	const auto* Body = CastChecked<UCapsuleComponent>(GetDefault<AOrthogonalChaser>()->GetRootComponent());
	return !GetWorld()->OverlapBlockingTestByChannel(Position, FQuat::Identity, ECC_Pawn,
		Body->GetCollisionShape(), FCollisionQueryParams(SCENE_QUERY_STAT(RoomSpawn), false, this));
}

void AOrthogonalCombatRoom::WarnSpawns()
{
	Phase = EOrthogonalRoomPhase::Warning;
	TimeLeft = WarningSeconds;
	Marked = 0;
	for (const FVector& Point : SpawnPoints)
	{
		const FVector Floor = GetActorTransform().TransformPosition(Point);
		if (!CanSpawnAt(Floor + FVector::UpVector * SpawnHeight))
		{
			continue;
		}

		// Keep the material instances across waves. Only marked slots tick during a warning.
		if (!Markers.IsValidIndex(Marked))
		{
			auto* Ring = NewObject<UOrthogonalGroundRing>(this);
			Ring->SetupAttachment(RootComponent);
			Ring->RegisterComponent();
			Ring->Configure(72.f, false);
			Markers.Add(Ring);
		}
		UOrthogonalGroundRing* Ring = Markers[Marked++];
		Ring->SetWorldLocation(Floor + FVector::UpVector * MarkerHeight);
		Ring->ShowSpawn(0.f);
		if (Marked == Pending)
		{
			break;
		}
	}
	SetActorTickEnabled(true);
}

void AOrthogonalCombatRoom::SpawnMarkedEnemies()
{
	const int32 Size = WaveSizes[WaveIndex];
	const int32 Ranged = RangerCounts.IsValidIndex(WaveIndex) ? FMath::Clamp(RangerCounts[WaveIndex], 0, Size) : 0;
	for (int32 Index = 0; Index < Marked; ++Index)
	{
		UOrthogonalGroundRing* Ring = Markers[Index];
		Ring->SetVisibility(false);
		const FVector Position = Ring->GetComponentLocation() + FVector::UpVector * (SpawnHeight - MarkerHeight);
		if (!CanSpawnAt(Position))
		{
			continue;
		}

		const FRotator Facing = (Target->GetActorLocation() - Position).GetSafeNormal2D().Rotation();
		const FTransform Transform(Facing, Position);
		// Spread the ranged slots through the formation. Only successful spawns advance it.
		const int32 Slot = Size - Pending;
		const bool bRanger = (Slot + 1) * Ranged / Size > Slot * Ranged / Size;
		UClass* EnemyClass = bRanger ? AOrthogonalRanger::StaticClass() : AOrthogonalChaser::StaticClass();
		auto* Enemy = GetWorld()->SpawnActorDeferred<AOrthogonalChaser>(EnemyClass,
			Transform, this, nullptr, ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
		if (!Enemy)
		{
			continue;
		}
		if (bRanger)
		{
			Enemy->Configure(RangerData, Slot * Ranged / Size);
		}
		else
		{
			Enemy->Configure(ChaserData, Slot);
		}
		Enemy->FinishSpawning(Transform);
		if (!IsValid(Enemy))
		{
			continue;
		}
		Enemy->SetSpawnOrder(++SpawnCounter);
		Enemy->SetTarget(Target.Get());
		auto* Combat = CastChecked<UOrthogonalAbilitySystemComponent>(Enemy->GetAbilitySystemComponent());
		Combat->OnDeath.AddUObject(this, &AOrthogonalCombatRoom::HandleEnemyDeath);
		Enemies.Add(Enemy);
		--Pending;
		OnEnemySpawned.Broadcast(*Enemy);
		if (Phase == EOrthogonalRoomPhase::Defeat) return;
	}
	Marked = 0;

	// A player can move into a marked slot. Never silently spawn elsewhere or skip that enemy.
	if (Pending > 0)
	{
		WarnSpawns();
	}
	else
	{
		Phase = EOrthogonalRoomPhase::Fighting;
		SetActorTickEnabled(bPendingClear);
	}
}

void AOrthogonalCombatRoom::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bPendingClear)
	{
		bPendingClear = false;
		FinishWave();
		return;
	}
	TimeLeft -= DeltaSeconds;
	if (Phase == EOrthogonalRoomPhase::Warning)
	{
		if (TimeLeft <= 0.f)
		{
			SpawnMarkedEnemies();
			return;
		}
		for (int32 Index = 0; Index < Marked; ++Index)
		{
			Markers[Index]->ShowSpawn(1.f - TimeLeft / WarningSeconds);
		}
	}
	else if (Phase == EOrthogonalRoomPhase::Intermission && TimeLeft <= 0.f)
	{
		BeginWave();
	}
}

void AOrthogonalCombatRoom::RegisterHostileBolt(AOrthogonalBolt& Bolt)
{
	HostileBolts.RemoveAllSwap([](const auto& Item) { return !Item.IsValid(); });
	HostileBolts.Add(&Bolt);
}

void AOrthogonalCombatRoom::ClearHostileBolts()
{
	// The projectile may outlive a defeated ranger, but never crosses a wave boundary.
	for (const auto& Item : HostileBolts)
	{
		if (auto* Bolt = Item.Get())
		{
			Bolt->Destroy();
		}
	}
	HostileBolts.Reset();
}

void AOrthogonalCombatRoom::HandleEnemyDeath(const FOrthogonalHit& Hit)
{
	if (!Enemies.RemoveSingleSwap(CastChecked<AOrthogonalChaser>(Hit.Target.Get())) ||
		Phase == EOrthogonalRoomPhase::Defeat || GetRemainingCount() != 0)
	{
		return;
	}
	// Finish the current hit, kill credit and any queued effects before pausing or clearing player bolts.
	ClearHostileBolts();
	bPendingClear = true;
	SetActorTickEnabled(true);
}

void AOrthogonalCombatRoom::FinishWave()
{
	if (!Target.IsValid() || !Target->GetCombat()->IsAlive())
	{
		HandlePlayerDeath();
		return;
	}
	if (GetRemainingCount() != 0) return;

	SetActorTickEnabled(false);
	Target->ClearOwnedBolts();
	if (GetWaveNumber() == GetWaveCount())
	{
		Phase = EOrthogonalRoomPhase::Victory;
		return;
	}

	DrawChoices();
	if (Choices.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: no eligible reward after wave %d, continuing to intermission"),
			*GetName(), GetWaveNumber());
		BeginIntermission();
		return;
	}
	++LastOfferId;
	Phase = EOrthogonalRoomPhase::RewardChoice;
	OnOfferChanged.Broadcast();
}

void AOrthogonalCombatRoom::DrawChoices()
{
	struct FCandidate
	{
		UOrthogonalItemDefinition* Definition;
		double Weight;
	};

	const auto& PlayerTags = Target->GetCombat()->GetOwnedGameplayTags();
	FGameplayTagContainer OfferTags = PlayerTags;
	TMap<FName, int32> Counts;
	for (const auto& Item : Target->GetInventory()->GetItems())
	{
		Counts.Add(Item.Definition->ItemId, Item.Count);
		if (Item.Definition->IsActive(PlayerTags)) OfferTags.AppendTags(Item.Definition->GetMechanicTags());
	}
	TSet<FName> Seen;
	TArray<FCandidate> Candidates;
	Candidates.Reserve(ItemPool.Num());
	for (UOrthogonalItemDefinition* Item : ItemPool)
	{
		if (!IsValid(Item) || Seen.Contains(Item->ItemId)) continue;
		FString Error;
		if (!Item->ValidateDefinition(Error))
		{
			UE_LOG(LogTemp, Warning, TEXT("Skipping invalid reward: %s"), *Error);
			continue;
		}
		Seen.Add(Item->ItemId);
		const float Weight = Item->GetOfferWeight(Counts.FindRef(Item->ItemId), OfferTags);
		if (Weight > 0.f) Candidates.Add({Item, Weight});
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		return A.Definition->ItemId.LexicalLess(B.Definition->ItemId);
	});

	// Draw without replacement. Keep the remaining order stable across asset list permutations.
	auto Draw = [&]()
	{
		double Total = 0.;
		for (const auto& Entry : Candidates) Total += Entry.Weight;
		double Roll = RewardStream.GetFraction() * Total;
		int32 Index = 0;
		while (Index + 1 < Candidates.Num() && Roll >= Candidates[Index].Weight)
		{
			Roll -= Candidates[Index++].Weight;
		}
		auto* Pick = Candidates[Index].Definition;
		Candidates.RemoveAt(Index, 1, EAllowShrinking::No);
		return Pick;
	};

	while (!Candidates.IsEmpty() && Choices.Num() < 3)
	{
		Choices.Add(Draw());
	}
	if (LastOfferId == 0 && !Choices.IsEmpty() &&
		!Choices.ContainsByPredicate([&PlayerTags](const auto& Item) { return Item->IsActive(PlayerTags); }))
	{
		Candidates.RemoveAll([&PlayerTags](const FCandidate& Entry) { return !Entry.Definition->IsActive(PlayerTags); });
		if (!Candidates.IsEmpty()) Choices.Last() = Draw();
	}
}

bool AOrthogonalCombatRoom::TryResolveOffer(int32 OfferId, int32 Choice)
{
	if (Phase != EOrthogonalRoomPhase::RewardChoice || OfferId != LastOfferId || bResolvingOffer ||
		!Target.IsValid() || !Target->GetCombat()->IsAlive() || (Choice != INDEX_NONE && !Choices.IsValidIndex(Choice)))
	{
		return false;
	}

	TGuardValue<bool> Lock(bResolvingOffer, true);
	if (Choice != INDEX_NONE && !Target->GetInventory()->ApplyChange(Choices[Choice], 1, EOrthogonalItemChange::Reward))
	{
		return false;
	}
	// A reward listener can synchronously end the run.
	if (Phase == EOrthogonalRoomPhase::RewardChoice) BeginIntermission();
	return true;
}

void AOrthogonalCombatRoom::BeginIntermission()
{
	Phase = EOrthogonalRoomPhase::Intermission;
	TimeLeft = IntermissionSeconds;
	SetActorTickEnabled(true);
	CloseOffer();
}

void AOrthogonalCombatRoom::CloseOffer()
{
	if (Choices.IsEmpty()) return;
	Choices.Reset();
	OnOfferChanged.Broadcast();
}

void AOrthogonalCombatRoom::HandlePlayerDeath()
{
	bPendingClear = false;
	Phase = EOrthogonalRoomPhase::Defeat;
	ClearHostileBolts();
	SetActorTickEnabled(false);
	for (int32 Index = 0; Index < Marked; ++Index)
	{
		Markers[Index]->SetVisibility(false);
	}
	Marked = Pending = 0;
	CloseOffer();
}
