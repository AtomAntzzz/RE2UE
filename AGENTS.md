# RE2UE 开发入口

本仓库是 UE 5.8 / Win64 编辑器插件，通过 RE Asset Browser 浏览资源库、提取文件并生成原生 UE 资产。当前资产导入验收以 **DD2** 为主；能安装、浏览或解包某游戏的库，不代表能导入该游戏的全部格式。

## 按需读取

1. 使用方法与任务接口读 [README](README.md)。判断“现在支持什么”读 [DD2 覆盖记录的当前摘要](docs/re-engine-games/dd2-support.md)，不要从首轮报告或计划推断当前能力。
   **接入新游戏必读 [新游戏交付标准](docs/re-engine-games/delivery-standard.md)**：未明确缩小范围时，默认至少交付当前 DD2 的全部适用能力和验收深度，逐项对照 B01–B13；只做库/解包/mesh 不得称完整接入。交付前复核最新标准，不能沿用过时首轮范围。
   做模型或材质画面检查（包括单项复查）时，先按 [LookDev 检查步骤](docs/re-engine-games/delivery-standard.md#lookdev) 复制模板关卡。
2. 后续游戏行为采集与 UE 规则对照见 [TODO](docs/TODO.md)。只读取本次工作对应的下表资料，再定位源码与测试；无需开工就读完全部历史报告。
3. 动手前确认工作区改动、游戏与文件版本、源目录、目标项目和正在运行的 Editor。机器路径来自项目 `.ue-py-config.json`、本机测试配置及实际绑定，不照抄报告中的路径。

| 本次工作 | 首先读取 | 代码入口 |
| --- | --- | --- |
| 库安装、浏览、筛选、提取、创建库 | [流程验收](docs/acceptance/2026-11-03-workflow-alignment.md) | `Private/Library/`、`Private/UI/` |
| 缺依赖、补提贴图、MDF 对应 | [提取与依赖](docs/acceptance/2026-11-10-extraction-dependencies.md) | `Private/Library/`、`Private/Operations/` |
| MESH / MPLY、全部 LOD | [LOD 验收](docs/acceptance/2026-11-12-mesh-lods.md) | `Private/Formats/`、`Private/Import/` |
| MDF / TEX、母材质、MR / MI | [V3 材质与继承](docs/acceptance/2026-11-11-material-v3-routes.md)，改通道映射再读[图输入约定](docs/acceptance/2026-11-11-material-v3-graph-contract.md) | `Private/Operations/REMaterialSurface.cpp`、`Private/Import/`、`scripts/` |
| MOTLIST / MOTBANK、角色骨架、AnimSequence | [动画离线补齐](docs/acceptance/2026-11-17-motion-offline.md)、[动画实导](docs/acceptance/2026-11-12-motlist-import.md)、[动作库与依赖](docs/acceptance/2026-11-13-motbank-import.md) | `Private/Formats/`、`Private/Import/` |
| MOTFSM2、ch00 状态机、移动角色 | [格式与 RSZ](docs/acceptance/2026-11-13-motfsm-format.md)、[移动配置验收](docs/acceptance/2026-11-13-motfsm-locomotion.md) | `Private/Formats/REMotfsmReader.cpp`、`Private/Operations/RELocomotionPreparation.cpp`、`Private/Import/RELocomotionBuilder.cpp` |
| CHAIN / CHAIN2、骨骼链物理 | [Chain 验收](docs/acceptance/2026-11-12-chain-import.md)，按其中链接查格式和生成器 | `Private/Formats/`、`Private/Import/` |
| STRANDS / SBD、Groom 与角色发型 | [毛发导入、资源库与画面验收](docs/acceptance/2026-11-29-strands-groom.md) | `Private/Formats/REStrandsReader.cpp`、`Private/Operations/REGroomOwnerPreparation.cpp`、`Private/Import/REGroomBuilder.cpp` |
| SCN、嵌套场景、独立关卡 | [场景导入](docs/acceptance/2026-11-13-scn-import.md)，改解析再读[格式证据](docs/acceptance/2026-11-13-scn-format.md) | `Private/Formats/RESceneReader.cpp`、`Private/Operations/REScenePreparation.cpp`、`Private/Import/RESceneBuilder.cpp` |
| SCN 灯光 | [灯光范围与近似](docs/acceptance/2026-11-13-scn-lights.md) | `Private/Formats/RESceneReader.cpp`、`Private/Import/RESceneBuilder.cpp` |
| 大场景内存、ReferenceSkeleton 断言、特殊骨骼名 | [崩溃修复与验证](docs/acceptance/2026-11-13-scn-crash.md) | `Private/Operations/REScenePreparation.cpp`、`Private/Import/REBoneNames.h` |
| Rider / 用户启动的 Editor 看不到新增类型 | [场景导入报告中的库更新与进程文件视图说明](docs/acceptance/2026-11-13-scn-import.md) | `scripts/library_runtime.py` |

表内 `Private/` 均相对 `Source/RE2UEEditor/`；对应回归在 `Source/RE2UEEditor/Private/Tests/`。旧 UI/工作流变化按需查 [实施记录](docs/implementation-progress.md)，它是历史记录，不是完整的当前支持表。

## 实现约定

- 简单直接，不预加通用框架、兼容层或猜测性兜底。二进制边界校验保留；已验证的数据不逐层重复检查。代码风格读 [维护约定](docs/coding-style.md)，具体排版以 `.clang-format` 为准。
- 保留可用内容：缺可选材质输入、个别动作/链组或场景依赖时，按已有规则只降级受影响部分并报告。结构损坏、版本未知或绑定歧义不得静默装作成功。不要为跳过未知 RSZ 布局而扫描字符串猜测后续数据。
- 新 MI 继承 `MR_` 中继实例。静态开关、Blend Mode、Two Sided、Mask 阈值归 MR；资产贴图和连续参数归 MI。沿用已有材质家族与生成器。
- 保持 UI 的 UE 原生风格；界面文案使用稳定本地化键与 `FText`，英文按 UE 术语表达。改文案时依 [本地化说明](Content/Localization/RE2UE/README.md) 更新资源。
- 原游戏文件只读；操作目标 Editor 前核对进程和未保存内容。新增类型不可见时先检查该 Editor 实际读取的库、白名单与绑定；本机已有 AppData 重定向故障证据，不能只反复 Reload 或认定 DLL 过旧。

## 验证与支持声明

区分 **结构可读 → Validate → 实导 → 保存重载 → 正常渲染/界面 → 游戏效果对照**。上一层通过不能代替下一层；NullRHI 不证明 shader 或画面通过。近似可用与完整还原分别说明，统计写清游戏、版本、集合和分母。

构建和测试从插件根目录运行；先按实际环境设置 `$projectRoot`、`$sourceRoot`，并检查本机 `scripts/Test.local.json` 与项目 `.ue-py-config.json`：

```powershell
./scripts/build.ps1 -ProjectRoot $projectRoot
./scripts/test.ps1 -ProjectRoot $projectRoot -SourceRoot $sourceRoot -Filter 'RE2UE.SceneLights.'
```

测试筛选只是示例，应按修改选择。`test.ps1` 使用 NullRHI，报告写入 `Saved/Tests/index.json`，下次会覆盖；需保留的证据另存。测试会写 `/Game/RE2UEAcceptance` 和隔离夹具，不能当成只读操作。旧格式用例可能需要旧源数据，缺样本不计通过。UI 改动补界面目测；纯文档改动检查内容和链接，不重跑引擎。

## 每个功能完成时

1. 更新对应验收报告，列出已验证范围、剩余限制和旧资产更新方式；支持状态变化同步更新对应 `docs/re-engine-games/<game>-support.md`。**新增内容或已有格式支持深化时，同一轮更新 [新游戏交付标准](docs/re-engine-games/delivery-standard.md) 的对应能力、验收要求、修订与变更记录**，并更新正在接入游戏的差距；不能只改 DD2 历史报告。没有能力变化则在本轮记录说明无需变更标准。只在新增工作类别时扩展本页导航，不把逐次日志堆进本文件。
2. 历史报告保留当时事实，已解除的限制由当前摘要链接到新证据。计划是意图，源码是实现，验收报告才说明实际验证范围；有矛盾时核对后修正，不只按日期猜测。
3. 若环境提供 `onboard-re2ue-game`，使用其接入与知识迭代流程，把可复用的新发现同步到相关参考。仓库文档保持自足，不依赖个人 skill 才能理解；仓库外 skill 的修改不冒称已包含在项目提交中。
4. 每完成一个可独立验收的功能部分，验证并整理相关知识后立即执行本地 Git 提交。只提交本次相关改动，保留用户的其他改动；核对提交结果并报告提交号。推送和改写历史需单独授权。
5. 自主管理本地分支。`main` 是日常集成主线。新游戏接入、独立功能和跨资产修改从 `main` 开短期任务分支，同一任务接着用原分支。小型独立文档修改可直接提交主线。多个会话并行时先核对工作目录和 UE 宿主实际加载的插件，避免同时切换同一目录或写入同一资产、编译输出。
6. 范围内的功能和验收全部完成后，自行将任务分支合回本地 `main`，优先快进合并。主线已前进时，先在任务分支集成主线并复验。部分交付保留在任务分支，报告分支名、提交号及剩余工作。仅清理本任务创建、已合入且无人使用的分支。环境提供 `ue-git-branches` 时可查具体操作。
