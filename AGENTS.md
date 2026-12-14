# Project Orthogonal 项目约定

本文件适用于工程根目录及子目录。开始工作先看 `git status --short --branch` 和[文档索引](docs/README.md)，保留用户已有的修改。长期有效的工程约定写在这里，每次交付的细节写入[开发记录](docs/开发记录.md)。

## 玩法与实现

- 这是 UE 5.9 的斜俯视 3D 动作肉鸽。先打磨移动、瞄准、射击和被动道具联动。默认射击不减速，开局暂不加冲刺和主动道具。
- 道具通过共用规则自然联动，避免只改数值的重复道具，不做固定配方或联动统计。设计以两阶段文档为准，重叠部分采用第二阶段修订。早期提案和道具表供参考。
- [练习场](Content/Maps/L_Practice.umap)使用 Manny 和 Enhanced Input。[C++ 模块](Source/ProjectOrthogonal)中，`OrthogonalCharacter` 负责移动、镜头与发射，`OrthogonalAnimInstance` 提供动画参数，`OrthogonalHitDetection` 检测弹体命中，`OrthogonalBolt` 处理撞击。玩家、`OrthogonalChaser` 追击者和训练靶共用 `OrthogonalAbilitySystemComponent` 与 `OrthogonalAttributeSet` 结算伤害。

## UE 5.9 工程实现

- 用 C++ 维护核心结算、可复用机制和高频逻辑。道具与怪物参数优先放入 Data Asset，玩法分类与状态使用 Gameplay Tags。蓝图适合配置、动画和低频表现组合。UI、Gameplay Cue、Niagara 消费结算结果，关闭表现不应改变伤害或触发次数。
- 明确 Actor、组件和 UObject 的所有者与有效期。根据持有、观察或延迟加载的需求选择强引用、弱引用或软引用。区分构造、初始化、开始运行和结束运行的职责，在对应生命周期解绑委托、清理定时器和取消异步工作。
- 道具优先按相关事件响应。关注大量弹体、范围查询和连锁触发时的每帧成本，避免逐道具 Tick、反复全场扫描和复制整套构筑。出现瓶颈时用 Unreal Insights 等工具定位，在相同场景对比改动前后表现。
- 用 UE 编辑器或其 MCP 工具修改资产，只保存相关包。`.uasset` 和 `.umap` 由 Git LFS 管理，禁止文本合并。首次检出后用 `git lfs pull` 取齐资产。

## 战斗与道具开发约定

以下约定随相关功能落地，当前实现进度见[开发记录](docs/开发记录.md)。

- **职责**　GAS 管理属性、能力和效果。伤害与治疗分别通过统一入口结算。攻击实体负责运动和碰撞，命中与消亡分开处理。道具通过属性、行为、事件和规则组合扩展，避免在角色或弹体中逐个判断道具 ID。
- **道具**　[道具定义](Content/Combat/Items)由练习场房间的 `ItemPool` 显式引用。运行时通过[库存组件](Source/ProjectOrthogonal/OrthogonalInventoryComponent.cpp)增减份数，不改共享资产。按完整库存重建[攻击方案](Source/ProjectOrthogonal/OrthogonalAttackPlan.cpp)，首次获得顺序只用于展示。修改叠加或触发条件时，运行[库存测试](Source/ProjectOrthogonal/OrthogonalInventoryTests.cpp)，检查顺序无关、移除还原及奖励事件次数。
- **波间选择**　[道具卡片](Source/ProjectOrthogonal/OrthogonalGameMode.cpp)统一字体和字号，长句换行。首选与复选均以简短完整的句子描述单件效果，不重复解释动作。份数只在持有摘要里显示。修改房间流程时验证暂停中点选、数字键、放弃、长按左键与 `R` 重开。
- **弹道**　玩家每次出手锁定只读方案。首段和后续位移走 `AdvanceDistance`，敌弹由 `ProjectileMovement` 推进。改动[弹射或命中衍生](Source/ProjectOrthogonal/OrthogonalBoltEffects.cpp)时运行[飞行](Source/ProjectOrthogonal/OrthogonalFlightTests.cpp)、[分支](Source/ProjectOrthogonal/OrthogonalBranchTests.cpp)和[房间](Source/ProjectOrthogonal/OrthogonalRoomTests.cpp)用例。查询量和实例分配对照见[性能用例](Source/ProjectOrthogonal/OrthogonalFlightPerfTests.cpp)。
- **命中**　移动胶囊和受击区域分开配置。水平弹体从发射首段到飞行共用[连续检测](Source/ProjectOrthogonal/OrthogonalHitDetection.cpp)，通过 `CombatHurtbox` 查询受击区，保留墙体遮挡。调整镜头俯角、靶面或弹道高度后，重新验证正面、侧向和斜向的命中边界。
- **敌人**　按[第一阶段 Q005–009](docs/Orthogonal-游戏设计文档-v1.0.pdf#page=3)区分单位阻挡、碰撞伤害与主动攻击。攻击预警沿用实际判定半径，落击时再检查范围与遮挡。受击保护按受击者结算，穿行时只放行符合条件的对象对，避免全局关闭 `Pawn` 碰撞。
- **房间**　练习场由 [`OrthogonalCombatRoom`](Source/ProjectOrthogonal/OrthogonalCombatRoom.cpp)统一生成和跟踪敌人。追击者和射手分别读取 [`DA_Chaser`](Content/Combat/DA_Chaser.uasset) 和 [`DA_Ranger`](Content/Combat/DA_Ranger.uasset)。生命、目标和攻击计时归各实例。出生前复查预警点，换点要重新预警。仅统计房间生成的敌人，收到 GAS 最终死亡事件才扣减存活数，仍有待生成名额时不清场。清波和失败时由房间清除剩余敌弹。
- **战斗反馈**　击退与受伤提示按 GAS 实际扣血触发，位移沿攻击方向做水平碰撞检测。金色射手在冷却结束、射程内且视线畅通时直接发弹。修改远程攻击时，核对[发射时机、弹道和击退用例](Source/ProjectOrthogonal/OrthogonalRangerTests.cpp)，并在练习场检查横移躲弹、训练靶遮挡和清波。
- **来源与继承**　分别保留最初触发者、当前施加者、实际伤害载体和收益归属。延迟效果保留必要的来源标识与位置，弹体销毁后仍能判定归属。明确哪些属性在发射时锁定，哪些在结算时读取。继承已结算伤害时记录已生效的增幅，默认不重复计算。
- **结算顺序**　按[第二阶段 Q28–29](docs/Orthogonal-第二阶段-道具与联动规则.pdf#page=7)读取命中前状态、计算伤害、记录实际扣盾和扣血并锁定致死来源，再施加命中附加状态，检查免死和复活，最后确认死亡。确认最终死亡后，符合条件的击杀和奖励各结算一次。区分生命值变化、真实受伤、支付、消亡和死亡。
- **联动**　按[第二阶段 Q41–44](docs/Orthogonal-第二阶段-道具与联动规则.pdf#page=11)区分真实事件与触发资格。默认同一真实事件经多条路径到达同一效果实例只触发一次。暴击和击杀分开计数。新命中可继续联动，阻止同一时刻无条件相互生成。不得为优化性能擅自加入统一连锁层数、数量上限或冷却。
- **状态与触发**　[条件传递](Source/ProjectOrthogonal/OrthogonalAttackPlan.cpp)在构筑变化时计算。[事件派发](Source/ProjectOrthogonal/OrthogonalReactions.cpp)保留原事件身份，击杀资格不增加实际击杀数。使用[目标 ASC 的状态计时器](Source/ProjectOrthogonal/OrthogonalStatus.cpp)处理持续伤害，不把每跳当成新的接触。修改这些路径时运行[状态](Source/ProjectOrthogonal/OrthogonalStatusTests.cpp)与[联动](Source/ProjectOrthogonal/OrthogonalReactionTests.cpp)用例。调整道具池后同步核对[种子测试](Source/ProjectOrthogonal/OrthogonalRoomTests.cpp)和[试玩示例](docs/README.md#在练习场调试构筑)。
- **扩展**　按完整构筑确定攻击形态，各分支独立维护剩余次数和命中记录。新增攻击形态复用结算与事件流程。新增道具优先组合已有行为，确有新规则再增加独立实现。按需保留用于排错和归属判定的来源与父事件信息。

## 构建与验证

编辑器关闭时，可在本机工程根目录用 PowerShell 构建。

```powershell
$build = 'E:\Unreal engine\UE_5.9\Engine\Build\BatchFiles\Build.bat'
& $build ProjectOrthogonalEditor Win64 Development "-Project=$($PWD.Path)\ProjectOrthogonal.uproject" -WaitMutex -NoHotReloadFromIDE
```

- **构建**　编辑器运行时，适合热更新的 C++ 实现改动可用 Live Coding。反射声明或模块依赖变更需验证常规构建。构造默认值变更应复查已有蓝图和实例是否生效。保留用户未保存的工作。
- **自动化**　修改战斗结算或弹体时，在编辑器控制台执行 `Automation RunTests ProjectOrthogonal.Combat`。[结算用例](Source/ProjectOrthogonal/OrthogonalCombatTests.cpp)覆盖实际扣血、同帧重复致死、命中时救回、载体销毁后的归属及近距离碰撞。[命中用例](Source/ProjectOrthogonal/OrthogonalHitTests.cpp)覆盖擦边、脱靶、最近目标与薄墙遮挡。新增联动时覆盖重复路径去重和独立命中分别触发。
- **试玩**　在练习场按 `Alt + P` 进行 PIE 试玩。按改动检查移动射击、瞄准、贴墙碰撞或受击表现。调整弹道高度或护栏时，复查四面墙的命中闪光与可见边缘。调整[追击与受击保护](Source/ProjectOrthogonal/OrthogonalChaserTests.cpp)时，复查躲避、击杀、死亡和 `R` 重试。调整[群体行为或房间](Source/ProjectOrthogonal/OrthogonalRoomTests.cpp)时，检查多方向追击、波次切换、末波胜利和失败后不再刷怪。
- **交付**　分别报告实际完成的编译、自动化测试和 PIE 验证。仅改文档或版本信息时检查差异、链接、版本及 Git 状态即可。

## 版本与提交

1. [DefaultGame.ini](Config/DefaultGame.ini) 中的 `ProjectVersion` 是游戏版本号，采用 `主版本.次版本.修订号.构建号`，从 `0.0.0.1` 起步。日常开发版本递增构建号，发布修复时递增修订号，新增可玩功能时递增次版本，重大里程碑单独确定主版本。任一位递增时，右侧各位归零。设计稿版本独立。
2. 日常开发按独立改动提交。将实际行为、验证结果和遗留问题按日期写入开发记录。重要架构决策写明原因、取舍及影响范围。玩法修订标明设计阶段和问题编号。面向玩家的变化先记到[版本记录](docs/CHANGELOG.md)的“未发布”。仅改文档无需升版。
3. 确定版本时，同一次提交更新 `ProjectVersion` 和带日期的版本记录。核对暂存差异、LFS 资产和相关验证结果后，给该提交加 `vX.Y.Z.N` 附注标签。保留已有标签。用 `git describe --tags --match 'v[0-9]*.[0-9]*.[0-9]*.[0-9]*' --always --dirty` 查看开发进度。
4. 按路径暂存，检查 `git diff --cached`。排除构建产物、缓存、本机配置和凭据。若 UE 将 Android File Server 的 `SecurityToken` 写回默认配置，先移到本机 `Config/UserEngine.ini` 的同名节。未经用户授权不推送远端。
