# RE2UE 快速上手与使用指南

> 返回首页：[English README](../README.md) | [简体中文 README](../README.zh-CN.md)

## 1. 先弄懂 3 个基本概念

- **资源库（`.reassetlib`）**：带缩略图、分类与名称的“资源目录索引”，**不包含原游戏本体文件**，用来快速搜索和预览。
- **游戏解压目录（Extract Folder）**：原游戏 `.pak` 解压后的目录（内含 `natives/stm` 或 `natives/x64`）。插件对原游戏安装目录全程只读，不会修改原游戏。
- **普通导入 vs 平铺导入（Import / Flat Import）**：普通导入按游戏原来的文件夹层级写入 UE 目标根目录（默认 `/Game/<游戏名>`）；平铺导入把选中资产和依赖直接集中放进指定的单个 UE 目录。

## 2. 五分钟上手流程

1. **打开浏览器**：菜单 **Window → Get Content → RE Asset Browser**（或控制台 `RE2UE.Open`）。
2. **准备资源库**：点击左上角 **Add（添加）** → **Get（获取）**：
   - 使用 **Install Library Package…（安装库包…）** 安装本地 `.reassetlib`；
   - 或使用 **Create Asset Library（创建资产库）** 从本地解包目录直接建库。
3. **关联游戏文件（或按需解包）**：
   - **已有解包目录**：在左侧 **Sources** 面板右键当前资源库 → **Set Game Extract Paths（设置游戏解压路径）**，指向含 `natives/...` 的目录（首次点 `Import`/`Validate` 若未配置也会自动弹窗引导）。
   - **还没解包**：点击 **Add → Unpack → Extract Game Files（解压游戏文件）**，选择游戏 `.exe`（所在 `.pak` 目录）与输出目录，按资产分类或关键词预览后按需解包。
4. **找资源与发起导入**：
   - 支持关键词搜索（可在右上角齿轮 **Settings** 切换搜索范围）、左侧 **Filters** 类型与本地可用筛选、收藏夹与集合；
   - 选中资源后可点工具栏 **Import / Flat Import**，也可**直接拖进 UE Content Browser**，或**直接拖进关卡视口触发“导入并放置（Import & Place）”**；
   - 右键菜单分组提供 **Import & Place**、**Revalidate（重新检查）**、**Open UE asset / Find in Content Browser**、单资产 **Generate Thumbnail（生成缩略图）** 与集合管理。
5. **在统一导入弹窗里调选项 & 看进度**：
   - 弹窗顶部可直接修改 UE 目标目录（普通导入会自动记住）；
   - 混选多种资产时按格式分出页签，有缺项会标警告；
   - **Replace Existing Assets（替换已有资产）** 默认勾选；重导模型但想保留手调材质时，可开启“保留已有依赖”。

## 3. 各类资源预期效果与边界（UE 近似还原，非 1:1 引擎复刻）

| 导入对象 | 导进 UE 变成什么 | 主要可调项 | 已知边界 |
| --- | --- | --- | --- |
| **模型**（`MESH` / `MPLY` / `STMESH`） | `StaticMesh` / `SkeletalMesh` / `Skeleton`、全源 LOD、阴影网格 `SH_` | 共用骨架、蒙皮转静态网格、LOD 数、变体 MDF、材质策略 | 不包含完整 Morph / BlendShape 还原 |
| **材质与贴图**（`MDF2` / `TEX`） | 基于内置 V3 母材质的 `MR_` / `MI_`、2D/Array/Cube/Volume 贴图 | 勾选材质记录、streaming 来源、色彩空间与压缩 | UE 静态近似着色，角膜/动态水面/天气表情与实机有差异 |
| **动画与动作库**（`MOT` / `MOTLIST` / `MOTBANK`） | `AnimSequence` + `ML_` 只读源数据资产 | 目标 Skeleton、动作片段、根运动与帧率 | `ML_` 保存动作树与元数据，不自动执行原游戏混合规则 |
| **毛发（实验性）**（`STRANDS` / `SBD`） | 原生 `GroomAsset`（`GR_`）、`GroomBindingAsset`（`GB_`）、碰撞与 Hair 材质 | 独立导入或绑定已有骨架网格、材质父链与碰撞参数 | 基于 UE `HairStrands` 近似，已覆盖 RE4 / RE9 / PRAGMATA，非原游戏毛发求解器 |
| **状态机与可控角色（实验性）**（`MOTFSM2` / `FSMV2`） | `FSM_` 状态图；已适配主角可生成 `ABP_Locomotion`、`BP_LocomotionCharacter` 与 BlendSpace | 目标角色网格、速度、上半身混合骨骼 | 试玩按键：`WASD` 移动、`Ctrl` 慢走、`Shift` 冲刺、`Space` 跳跃、`Q` 切持械；不还原战斗/职业逻辑；**重生成请换目录** |
| **物理链**（`CHAIN` / `CHAIN2`） | `PhysicsAsset` 与后处理动画蓝图 | 目标骨架网格、链组筛选、模拟参数 | 基于 Chaos 近似，非原 RE 链求解器 |
| **场景与灯光（实验性）**（`SCN` / `PFB`） | 独立 `L_*.umap` 关卡、层级与 4–6 类直接灯光 | 场景子树、展开嵌套场景、网格/灯光开关与移动性 | 投影贴图、IES、天气/时间系统与玩法脚本不还原 |

## 4. 常见问题与避坑

- **升级插件后旧资产没变化？**：需勾选 **Replace Existing Assets** 重导；覆盖 `.umap` 关卡前请先切离该关卡。
- **只想重导模型、保留自己调好的材质？**：在导入弹窗开启“保留已有依赖”。
- **提示缺贴图或依赖文件？**：在 **Add → Extract Game Files** 勾选“仅解压浏览器选中项”补提，不会改动原 `.reassetlib`。
- **配置和缓存在哪？**：资源库与路径绑定存在 `%LOCALAPPDATA%/RE2UE`，项目内偏好与任务报告在 `<YourUEProject>/Saved/RE2UE`；原游戏目录全程只读。
- **Settings 齿轮里找不到导入路径？**：`Settings` 仅管浏览器视图选项；游戏解压路径在左侧库右键设置，UE 目标目录在导入弹窗顶部设置。

## 5. 命令行、Python 自动化与本地构建

```text
RE2UE.Validate <request.json>
RE2UE.Import <request.json>
RE2UE.Task <task_id>
RE2UE.Cancel <task_id>
```

```python
import unreal

service = unreal.get_editor_subsystem(unreal.RE2UESubsystem)
request = unreal.REOperationRequest()
request.library_id = "DD2"
request.binding_id = "DD2"
request.asset_keys = ["DD2|DD2|character/wp/wp05/009/wp05_009.mesh||"]
request.mode = unreal.REImportMode.FLAT
request.flat_target = "/Game/RE2UEOutput/Example"
request.replace_existing = False
task_id = service.start_import(request)  # 查询进度：service.get_task(task_id)
```

本地构建与回归测试（维护者使用）：

```powershell
./scripts/build.ps1 -ProjectRoot <YourUEProject>
./scripts/test.ps1 -ProjectRoot <YourUEProject>
```

（普通用户直接使用插件自带的 `Content/Materials/*.uasset`，无需运行 `scripts/create_*materials*.py`。）
