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

namespace OrthogonalItemCommands
{
static constexpr TCHAR Usage[] = TEXT("Orthogonal.Items [list|show|add <ItemId> [Count]|remove <ItemId> [Count]|clear]");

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
	Out.Logf(TEXT("构筑预览（尚未接入射击）每 %.3f 秒发射 %d 枚，单枚伤害 %.2f，偏角 %.1f° 至 %.1f°"),
		Player.GetShotInterval(), Plan.ProjectileCount, Plan.ProjectileDamage(Power),
		Plan.YawOffset(0), Plan.YawOffset(Plan.ProjectileCount - 1));
	for (const auto* Group : { &Plan.Pierces, &Plan.Ricochets, &Plan.OnProjectileHit })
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

#endif
