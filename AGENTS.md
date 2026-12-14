# Project Orthogonal 项目约定

本文件适用于工程根目录及子目录。开始工作先看 `git status --short --branch` 和[文档索引](docs/README.md)，保留用户已有的修改。长期有效的工程约定写在这里，每次交付的细节写入[开发记录](docs/开发记录.md)。

## 玩法与实现

- 这是 UE 5.9 的斜俯视 3D 动作肉鸽。先打磨移动、瞄准、射击和被动道具联动。默认射击不减速，开局暂不加冲刺和主动道具。
- 道具通过共用规则自然联动，避免只改数值的重复道具，不做固定配方或联动统计。设计以两阶段文档为准，重叠部分采用第二阶段修订。早期提案和道具表供参考。
- [练习场](Content/Maps/L_Practice.umap)使用 Manny 和 Enhanced Input。[C++ 模块](Source/ProjectOrthogonal)中，`OrthogonalCharacter` 负责移动、镜头与发射，`OrthogonalAnimInstance` 提供动画参数，`OrthogonalBolt` 处理命中。GAS 已启用，当前仍用 `ApplyPointDamage`。
- 用 UE 编辑器或其 MCP 工具修改资产，只保存相关包。`.uasset` 和 `.umap` 由 Git LFS 管理，禁止文本合并。首次检出后用 `git lfs pull` 取齐资产。

## 构建与验证

编辑器关闭时，可在本机工程根目录用 PowerShell 构建。

```powershell
$build = 'E:\Unreal engine\UE_5.9\Engine\Build\BatchFiles\Build.bat'
& $build ProjectOrthogonalEditor Win64 Development "-Project=$($PWD.Path)\ProjectOrthogonal.uproject" -WaitMutex -NoHotReloadFromIDE
```

编辑器运行时，适合热更新的 C++ 实现改动可用 Live Coding。按 `Alt + P` 试玩受影响的行为。调整弹道高度或护栏时，复查四面墙的命中闪光与可见边缘。仅改文档或版本信息时检查链接、版本及 Git 状态即可。

## 版本与提交

1. [DefaultGame.ini](Config/DefaultGame.ini) 中的 `ProjectVersion` 是游戏版本号，采用 `主版本.次版本.修订号.构建号`，从 `0.0.0.1` 起步。日常开发版本递增构建号，发布修复时递增修订号，新增可玩功能时递增次版本，重大里程碑单独确定主版本。任一位递增时，右侧各位归零。设计稿版本独立。
2. 日常开发按独立改动提交。将实际行为、验证结果和遗留问题按日期写入开发记录，面向玩家的变化先记到[版本记录](docs/CHANGELOG.md)的“未发布”。仅改文档无需升版。
3. 确定版本时，同一次提交更新 `ProjectVersion` 和带日期的版本记录。核对暂存差异、LFS 资产和相关验证结果后，给该提交加 `vX.Y.Z.N` 附注标签。保留已有标签。用 `git describe --tags --match 'v[0-9]*.[0-9]*.[0-9]*.[0-9]*' --always --dirty` 查看开发进度。
4. 按路径暂存，检查 `git diff --cached`。排除构建产物、缓存、本机配置和凭据。若 UE 将 Android File Server 的 `SecurityToken` 写回默认配置，先移到本机 `Config/UserEngine.ini` 的同名节。未经用户授权不推送远端。
