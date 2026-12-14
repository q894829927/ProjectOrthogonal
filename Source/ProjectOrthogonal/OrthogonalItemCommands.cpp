#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/OutputDevice.h"
#include "OrthogonalAbilitySystemComponent.h"
#include "OrthogonalAttributeSet.h"
#include "OrthogonalCharacter.h"
#include "OrthogonalCombatRoom.h"
#include "OrthogonalInventoryComponent.h"
#include "OrthogonalBolt.h"
#include "OrthogonalItemDebug.h"
#include "GameFramework/HUD.h"
#include "Engine/Engine.h"

namespace OrthogonalItemCommands
{
static constexpr TCHAR Usage[] = TEXT("Orthogonal.Items [list|show|add <ItemId> [Count]|remove <ItemId> [Count]|clear|seed [Integer]|debug]");

static void Show(const AOrthogonalCharacter& Player, FOutputDevice& Out)
{
	const auto& Inventory = *Player.GetInventory();
	Out.Logf(TEXT("库存 %d 种，构筑版本 %u"), Inventory.GetItems().Num(), Inventory.GetRevision());
	for (const auto& Item : Inventory.GetItems())
	{
		Out.Logf(TEXT("  %s  %s × %d"), *Item.Definition->ItemId.ToString(), *Item.Definition->DisplayName.ToString(), Item.Count);
	}

	const auto& Plan = Inventory.GetPlan();
	const float Power = Player.GetCombat()->GetStats().GetAttackPower();
	Out.Logf(TEXT("当前攻击每 %.3f 秒发射 %d 枚，单枚伤害 %.2f，偏角 %.1f° 至 %.1f°"),
		Player.GetShotInterval(), Plan.ProjectileCount, Plan.ProjectileDamage(Power),
		Plan.YawOffset(0), Plan.YawOffset(Plan.ProjectileCount - 1));
	if (!Inventory.LastContact.IsEmpty()) Out.Log(*Inventory.LastContact);
	for (const auto* Group : { &Plan.Pierces, &Plan.Ricochets, &Plan.OnProjectileHit, &Plan.Reactions })
	{
		for (const auto& Source : *Group)
		{
			Out.Logf(TEXT("  %s / %s  %s"), *Source.ItemId.ToString(), *Source.Effect.EffectKey.ToString(),
				*Source.Effect.Describe().ToString());
		}
	}
}

static void Run(const TArray<FString>& Args, UWorld* World, FOutputDevice& Out)
{
	auto* Player = World && World->IsGameWorld()
		? Cast<AOrthogonalCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0)) : nullptr;
	if (!Player || !Player->HasActorBegunPlay())
	{
		Out.Log(TEXT("请进入游戏并等待玩家角色生成。"));
		return;
	}

	auto& Inventory = *Player->GetInventory();
	if (Args.Num() == 1 && Args[0] == TEXT("debug"))
	{
		Inventory.bShowDiagnostics = !Inventory.bShowDiagnostics;
		Inventory.LastContact.Reset();
		Out.Log(Inventory.bShowDiagnostics ? TEXT("已开启命中诊断。") : TEXT("已关闭命中诊断。"));
		return;
	}
	if (!Args.IsEmpty() && Args[0] == TEXT("seed"))
	{
		auto* Encounter = Cast<AOrthogonalCombatRoom>(UGameplayStatics::GetActorOfClass(World, AOrthogonalCombatRoom::StaticClass()));
		if (!Encounter || Args.Num() > 2) { Out.Log(Usage); return; }
		if (Args.Num() == 2)
		{
			TCHAR* EndSeed = nullptr;
			const int64 Seed = FCString::Strtoi64(*Args[1], &EndSeed, 10);
			if (Args[1].IsEmpty() || *EndSeed || Seed < MIN_int32 || Seed > MAX_int32) { Out.Log(Usage); return; }
			Encounter->SetRewardSeed(int32(Seed));
		}
		Out.Logf(TEXT("奖励随机种子 %d，已展示的候选保持不变。"), Encounter->GetRewardSeed());
		return;
	}
	if (Args.IsEmpty() || (Args.Num() == 1 && Args[0] == TEXT("show")))
	{
		Show(*Player, Out);
		return;
	}
	if (Args.Num() == 1 && Args[0] == TEXT("clear"))
	{
		if (!Inventory.Clear()) Out.Log(TEXT("库存未改变。"));
		Show(*Player, Out);
		return;
	}

	const bool bList = Args.Num() == 1 && Args[0] == TEXT("list");
	const bool bAdd = Args[0] == TEXT("add");
	if (!bList && ((!bAdd && Args[0] != TEXT("remove")) || Args.Num() < 2 || Args.Num() > 3))
	{
		Out.Log(Usage);
		return;
	}
	TCHAR* End = nullptr;
	const int64 Count = Args.Num() == 3 ? FCString::Strtoi64(*Args[2], &End, 10) : 1;
	if (Count < 1 || Count > MAX_int32 || (End && *End))
	{
		Out.Log(TEXT("Count 必须是 1 至 2147483647 的整数。"));
		return;
	}

	const auto* Room = Cast<AOrthogonalCombatRoom>(UGameplayStatics::GetActorOfClass(World, AOrthogonalCombatRoom::StaticClass()));
	if (!Room || Room->GetItemPool().IsEmpty())
	{
		Out.Log(TEXT("当前房间没有配置道具池。"));
		return;
	}
	UOrthogonalItemDefinition* Match = nullptr;
	for (UOrthogonalItemDefinition* Item : Room->GetItemPool())
	{
		if (!IsValid(Item)) continue;
		if (bList)
		{
			Out.Logf(TEXT("%s  %s  已有 %d，上限 %s"), *Item->ItemId.ToString(), *Item->DisplayName.ToString(),
				Inventory.GetCount(Item->ItemId), Item->MaxCopies ? *FString::FromInt(Item->MaxCopies) : TEXT("不限"));
		}
		else if (Item->ItemId.ToString() == Args[1])
		{
			if (Match)
			{
				Out.Logf(TEXT("道具池中 ItemId 重复，无法选择 %s。"), *Args[1]);
				return;
			}
			Match = Item;
		}
	}
	if (bList) return;
	if (!Match)
	{
		Out.Logf(TEXT("道具池中找不到 %s，请用 Orthogonal.Items list 查看可用 ID。"), *Args[1]);
		return;
	}

	const int32 Delta = static_cast<int32>(bAdd ? Count : -Count);
	if (!Inventory.ApplyChange(Match, Delta, EOrthogonalItemChange::Debug))
	{
		Out.Logf(TEXT("未能修改 %s，请检查持有数量、上限和道具配置。"), *Args[1]);
	}
	Show(*Player, Out);
}

static FAutoConsoleCommandWithWorldArgsAndOutputDevice ItemsCommand(TEXT("Orthogonal.Items"), Usage,
	FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Run));
}

void OrthogonalItemDebug::Record(const AOrthogonalBolt& Bolt, const FOrthogonalHitResult& Result, bool bPierce, bool bBounce)
{
	auto* Player = Cast<AOrthogonalCharacter>(Bolt.GetOwner());
	if (!Player || !Player->GetInventory()->bShowDiagnostics) return;
	const auto& Hit = Result.Hit;
	Player->GetInventory()->LastContact = FString::Printf(
		TEXT("#%llu / %llu  %s  -%.2f  %s"), Hit.Attack.AttackId, Hit.EventId, *GetNameSafe(Hit.Target.Get()),
		Hit.HealthLost, bPierce ? TEXT("Pierce") : bBounce ? TEXT("Ricochet") : TEXT("Stop"));
}

void OrthogonalItemDebug::Draw(AHUD& HUD, float Unit)
{
	const auto* Player = Cast<AOrthogonalCharacter>(HUD.GetOwningPawn());
	if (!Player || !Player->GetInventory()->bShowDiagnostics) return;
	const auto& Inventory = *Player->GetInventory();
	const auto& Plan = Inventory.GetPlan();
	const auto Line = FString::Printf(TEXT("Build %u    %d x %.2f    %.3fs    Orthogonal.Items debug"),
		Inventory.GetRevision(), Plan.ProjectileCount, Plan.ProjectileDamage(Player->GetCombat()->GetStats().GetAttackPower()),
		Player->GetShotInterval());
	HUD.DrawRect(FLinearColor(.005f, .015f, .03f, .8f), 22 * Unit, 105 * Unit, 480 * Unit, 58 * Unit);
	HUD.DrawText(Line, FLinearColor::White, 34 * Unit, 112 * Unit, GEngine->GetMediumFont(), Unit);
	HUD.DrawText(Inventory.LastContact, FLinearColor(.26f, .92f, 1.f), 34 * Unit, 135 * Unit, GEngine->GetMediumFont(), Unit);
}

#endif
