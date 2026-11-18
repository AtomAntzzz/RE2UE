# 多维 TEX 导入实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 为三游戏实际存在的体积、数组、单立方体 TEX 生成对应原生 UE 资产，保持既有二维纹理行为。

**Architecture:** 在现有 FRETexture/FREPreparedTexture 中携带明确的形状与层数；沿现有解析、像素解码、资产规划与构建流程传递。仅在负责读取文件的边界校验尺寸、mip、存储范围与实际观察到的形状组合。采用 UE Texture2D、Texture2DArray、TextureCube、VolumeTexture，不创建另一套导入器。

**Tech Stack:** C++ / UE5.8 Win64；既有 GDeflate、BC 解码；独立 Python 二进制核对与正常 RHI Editor 验收。

**Spec:** [交付标准 B06/B13](../../re-engine-games/delivery-standard.md)。本计划只是该完整接入任务的一个增量，不替代其余能力。

## 约束与已知证据

- 原游戏文件只读，支持声明按游戏/build/版本/结构分别给出。未核对的 codec、cube 面方向或材质采样不得算通过。
- 初始源目录头盘点：MHW 15 volume、26 multi-image（其中1份 images=0）；鬼武者162/148；PRAGMATA60/809。目录集合不等于后续补提或完整PAK总量。
- 独立结构抽查106份有效样本：MHW34（20 raw/14 chunk）、鬼武者27 raw、PRAGMATA45 chunk。另有1份MHW images=0继续拒绝。
- 已观察：深度逐 mip 缩减，mip Size 表示单深度切片大小；完整长度为 Size×max(depth>>mip,1)。image-major mip 表有 images×mips 条，chunk 表同数量。marker4且images6为待独立方向核对的cube；marker0的images6保留为array。
- 既有二维源贴图/父链与关闭Override保留用户值的行为必须不变。普通2D材质输入不得被错误绑定到非2D资产；无法采样时关闭该输入并明确报告。

## 重点检查

1. 非方形体积、非二次幂深度33、带行填充切片；源slice_size不能误当整个volume_size。
2. images=6但marker0不能误判cube；marker4的面数/宽高必须符合已确认cube结构。
3. 下级mip截断、层间越界、chunk解压长度错误必须拒绝，不能只验证第一层。
4. 缺高清资源继续使用有效base；形状或数组层数不一致的streaming不能替换base。
5. 原生类型规划、重导冲突、关闭Override保留、保存重载与实际GPU资源一致，不能只得到可读字节。

## Task 1：结构与像素

**Files:** `Private/Formats/REFormats.h`、`RETexReader.cpp`、`Private/Import/RETextureDecoder.{h,cpp}`、新增 `Private/Tests/RETextureShapeTests.cpp`（均相对 Source/RE2UEEditor）。

**Interfaces:** FRETexture 新增形状、Depth/Images；保持 ReadTex 签名。新增 DecodeTexture(const FRETexture&, bool bSRGB, FImage&, FString&) 按真实切片组合 FImage，保留 DecodeBC 既有二维接口。

- [x] 写有效 padded volume、三层array、六面cube、六层非cube、下级mip截断与错误体积长度测试；观察现有仅二维实现失败。
- [x] ReadTex 验证完整image-major表和全部mip的切片跨度；只保留全部顶层切片，逐切片去行填充。保持现有raw/chunk已观察版本边界，不添加猜测布局。
- [x] 为实际DXGI49补RG8解码（R/G保留，B0/A255）；所有切片复用已有BC和HDR解码，不做颜色值转换。
- [x] 对独立解码结果逐切片核对，包含signed BC6既有回归；至少三游戏各一个volume、array、cube，保留raw/chunk与不同编码覆盖。

## Task 2：准备与原生资产

**Files:** `Private/Operations/REValidation.{h,cpp}`、`RE2UESubsystem.cpp`、`Private/Import/REAssetBuilder.cpp`，相应操作/导入回归。

**Interfaces:** FREPreparedTexture携带形状；规划与构建使用同一形状→UClass选择函数。纹理实例集合改为UTexture基类；已有资源复用快照保留确切受支持形状，不能把未知子类当作任意可用纹理。

- [x] 先写各形状资产类型/切片数与源图像字节、Override、已有类型冲突、无源保留测试并观察失败。
- [x] Prepare传递形状与完整FImage；streaming比较形状和层数。材质2D输入单独检查兼容性并发出可读诊断，不影响独立非2D导入。
- [x] 为Texture2DArray/TextureCube/VolumeTexture沿现有Acquire、Source.Init、ImportData、保存流程创建资产；既有命名及MR/MI不另建体系。
- [x] 运行选定原生回归；正常服务实导代表样本，检查所有层/面和实际RHI；保存后独立Editor重载检查类型、尺寸、切片、源数据摘要。

## Task 3：固定集合重验与交付

- [x] 全库初次结果与针对原失败集合的重验分开保存；不能用只测新增成功样本替代原失败集合。
- [x] 检查真实cube方向、volume切片顺序及array层顺序；未完成的画面证据明确欠账。
- [x] 同轮更新验收报告、三游戏支持页、主标准B06及修订记录，说明新增原生资产类型、边界及旧资产更新方式。
- [x] 完成只读代码审查，运行所需回归，检查文档链接后本地提交；不push。

## 执行记录

- 2026-11-18：本计划依据真实全库TEX拒绝与独立头/布局调查建立。当前只有结构调查，产品实现尚未修改。scratch证据为 `three-game-texture-dimensions.json`、`three-game-texture-shape-layouts.json`。
- Ruling：保持完整接入原目标，先完成非2D纹理这个可独立验收增量；不将现有二维拒绝改写为“坏源文件”，不以本计划提前提升支持状态。

- 2026-11-18 实施结果：结构121条记录/4245切片与旧48纹理回归通过；13真实服务导入、无源保留、覆盖与正常独立进程重载/GPU281层面通过。raw数值的BC7失真已用无损存储修复并先红后绿；审查发现的legacy raw跨层重叠也已先红后绿，允许alignment gap。完整过程与边界见[验收报告](../../acceptance/2026-11-18-three-game-texture-shapes.md)。Task3本地提交随本文件一起执行，不代表完整三游戏目标结束。
