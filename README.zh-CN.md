# RE2UE

[English](README.md) | **简体中文**

**Unreal Engine 5.8（Windows）** 编辑器插件：在 UE 内置的 **RE Asset Browser** 中带缩略图、分类和搜索地浏览 RE Engine 游戏资源库，按需从本地 `.pak` 解包，并将模型、材质、贴图、动画、毛发、物理链和场景直接转换为 UE 原生资产。

> **声明**：RE2UE 是面向本地合法游戏文件的只读提取与原生 UE 资产转换工具，不附带任何游戏资产或 `.pak` 文件，不修改原游戏安装目录，也不提供 RE Engine 文件写回或原游戏运行时代码复刻。

<!-- 发布前将 2–3 张编辑器与导入效果截图放到 docs/images/ 下并取消注释 -->
<!--
![RE Asset Browser 界面](docs/images/browser-overview.png)
![UE 5.8 实导效果](docs/images/ue-import-showcase.png)
-->

## 核心能力

- **原生风格资源浏览器**：内置中英文双语界面、缩略图预览、UE 风格资产色条、收藏夹与集合、自建与编辑 `.reassetlib` 资源库，支持把卡片拖进内容浏览器或**直接拖进关卡视口（导入并放置）**。
- **按需解包与自动补依赖**：直接从 `.pak`（含补丁与 DLC 覆盖顺序）按类别或路径选择性解包；导入模型、场景、动作库或状态机时自动补提材质、贴图、流式高模及嵌套引用。
- **7 类原生 UE 资产转换**：
  - **模型（MESH / MPLY / STMESH）**：`StaticMesh` / `SkeletalMesh` / `Skeleton`、全源 LOD、多套 UV、默认部件显隐、独立阴影网格（`SH_`）与共享骨架校验。
  - **材质与贴图（MDF2 / TEX）**：内置 `M_ → MR_ → MI_` 母材质体系（表面、分层、植被、皮肤、毛发、眼睛、眼壳、水面、贴花等），支持 2D / Array / Cube / Volume 与浮点纹理。
  - **动画与动作库（MOT / MOTLIST / MOTBANK）**：生成 `AnimSequence`，并用只读 `ML_` 数据资产保留动作树、空槽与源元数据。
  - **毛发（STRANDS / SBD）（实验性）**：基于 UE 引擎内置 `HairStrands` 插件生成原生 `GroomAsset`、`GroomBindingAsset`、Hair 材质与胶囊碰撞资产。
  - **状态机与可操控主角（MOTFSM2 / FSMV2）（实验性）**：保存源状态图（`FSM_`），支持为已适配主角一键生成可编辑 `ABP_Locomotion`、`BP_LocomotionCharacter` 与混合空间。
  - **骨骼物理链（CHAIN / CHAIN2）**：基于 Chaos 生成 `PhysicsAsset` 与后处理动画蓝图近似。
  - **场景与灯光（SCN / PFB）（实验性）**：生成独立 `L_*.umap` 关卡，保留层级、模型实例、显式材质、嵌套场景及 4–6 类直接灯光近似。

## 支持的游戏

下表仅列做过真实 Windows Steam 文件实导验证的 **7 款游戏**；其他 RE Engine 作品或后续大版本补丁可能存在格式差异。

### 完整支持（6 款）

| 游戏 | 已验证版本（Win64） | 核心支持特性 | 详细支持页 |
| --- | --- | --- | --- |
| **《生化危机：安魂曲》（RE9）** | Steam `23634047`（`re9.exe 1.3.1.0`） | 全格式导入、里昂可操控移动（实验性）、STRANDS v33 原生毛发（实验性）、6 类直接灯光（实验性） | [RE9 支持页](docs/re-engine-games/re9-support.md) |
| **《生化危机 4》重制版（RE4）** | Steam `22377325`（`re4.exe 1.5.9.0`） | 全格式导入、里昂可操控移动（实验性）、STRANDS v20 / SBD v7 原生毛发（实验性） | [RE4 支持页](docs/re-engine-games/re4-support.md) |
| **《鬼泣 5》（DMC5）** | Steam `24901913`（`1.0.0.8`） | 全格式导入、尼禄可操控移动（实验性）、CHAIN21、SCN/PFB 场景（实验性） | [DMC5 支持页](docs/re-engine-games/dmc5-support.md) |
| **《龙之信条 2》（DD2）** | Steam Win64 | 首发基准游戏：全格式导入、觉者可操控移动（实验性）、CHAIN/CHAIN2、SCN 场景（实验性） | [DD2 支持页](docs/re-engine-games/dd2-support.md) |
| **《鬼武者：剑之道》（Onimusha: WOTS）** | Build `24769601` | 全格式导入、默认部件显隐、主角可操控移动（实验性）（眼部着色仍保留近似现状） | [鬼武者支持页](docs/re-engine-games/onimusha-wots-support.md) |
| **《怪物猎人：荒野》（MHW）** | Steam `25921695` | 全格式导入（固定库 60,506 / 60,526 验证通过）、主角可操控移动（实验性）（猎人肤色与河水材质仍为近似保留现状） | [荒野支持页](docs/re-engine-games/monster-hunter-wilds-support.md) |

### 阶段实测接入（1 款）

| 游戏 | 已验证版本（Win64） | 当前范围与已知保留项 | 详细支持页 |
| --- | --- | --- | --- |
| **PRAGMATA** | Build `24543093` | 固定库 45,347 / 45,356 验证通过；支持 GDeflate 纹理与 STRANDS v31 毛发（实验性）；个别设备贴图错乱（05）与外部毛发碰撞待查 | [PRAGMATA 支持页](docs/re-engine-games/pragmata-support.md) |

## 环境要求与安装

- **Unreal Engine 5.8（Win64）** C++ 工程，**零外部第三方插件依赖**（仅使用 UE 引擎自带的 `HairStrands` 插件，已由 `RE2UE.uplugin` 自动启用）。
- 请完整保留插件自带的 `Content/Materials/` 与 `Source/ThirdParty/GDeflate/Win64/pragmata_gdeflate_x64.dll`。

1. 将本插件放到 `<YourUEProject>/Plugins/RE2UE` 目录。
2. 编译项目的 `Development Editor`（`Win64`）目标。
3. 启动编辑器，点击 **Window → Get Content → RE Asset Browser**（或在控制台输入 `RE2UE.Open`）。

## 详细文档

- **快速上手、导入说明与常见避坑**：[docs/quickstart.md](docs/quickstart.md)（基本概念、五分钟实操路径、7 类资源预期效果、常见问题、CLI 与 Python 自动化示例）
- **开发与维护入口**：[AGENTS.md](AGENTS.md) · [新游戏交付标准（R43）](docs/re-engine-games/delivery-standard.md) · [待办与路线图](docs/TODO.md)
- **第三方组件**：内嵌 `zstd`（BSD）、`bcdec`（MIT）、`REasy`（MIT）与 `GDeflate`（DirectStorage Apache-2.0 / libdeflate MIT），许可文件见 `Source/ThirdParty/`。

## 致谢

特别感谢 [NSACloud](https://github.com/NSACloud) 在 RE Engine 开源工具链与文件格式研究上的开创性工作，本项目在资源库规范与底层格式解析上直接受益于 [RE-Asset-Library](https://github.com/NSACloud/RE-Asset-Library)（`.reassetlib` 库包格式与浏览器工作流）、[RE-Mesh-Editor](https://github.com/NSACloud/RE-Mesh-Editor)（`MESH` / `MPLY` / `MDF2` / `TEX` 格式研究）以及 [RE-Chain-Editor](https://github.com/NSACloud/RE-Chain-Editor)（`CHAIN` / `CHAIN2` 格式研究）。
