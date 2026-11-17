# MHW 依赖补齐后的模型材质与复杂场景重导

2026-11-18，UE 5.8 / Win64。本轮检查一份第三 UV 模型 `it8074_0000_1` 和一份复杂场景 `drawgrid_00_64_p00_n01_p00`。两份均通过统一服务重导，保存后在不同进程核对；材质实际 RHI 编译分别覆盖 4 MI / 3 MR 和 199 MI / 19 MR。[紧凑证据](evidence/2026-11-18-mhw-dependency-reimport.json)保存任务、来源、目录变更、前后计数、shader 结果与原始记录 SHA256。属于既有能力的依赖补齐与验收，不扩展产品能力，标准维持 R10。

## 文件与目录分开补齐，历史混合库保留

- 场景剩余 26 份基础 TEX 及其 26 份 streaming，共 52 文件 / 4,509,404 字节，经 `RE2UE.UI.GameExtractorActualGames` 原生提取于 2026-11-17 12:17:14.962 UTC 通过，与独立当前 PAK 参考字节核对后发布。
- it8074 材质引用的 it8072 a00、it8074 a00/a01，各 ALBD/NRRO 六份基础 TEX 加六份 streaming，共 12 文件 / 9,295,312 字节，同一原生提取测试于 14:35:02.649 UTC 通过并发布。不能把文件已发布直接当作目录可见或旧 MI 已刷新。
- 独立验收库 `MHWILDS_PakVerifiedNulls` 第一轮加入上述 26 个基础 TEX 目录项，同时只排除当前 32 个 PAK 已证实不存在的六个系统旧版本：colorchecker_sphere、vfx_default_axis、sm00024_vfxlooktable_00 各 `.mdf2.32` 与 `.mesh.221108797`。目录 192,807→192,827。第二轮加入 it8074 的六个基础 TEX，目录 192,827→192,833。streaming 仍按伴随文件处理，不作为这 32 个目录项重复计数。
- 原 `MHWILDS_Local` 历史混合库保持 SHA256 `dc19329d36eb22791b0ee9a17f7514841ed9781c1aeca6ac4d44de1d564528b4`，没有删除源文件。最终验收库 SHA256 `336cd41381fffde7ecd1ec1491df0721753b14892787aeffb54a7d9afea9a859`。

此前该独立库已按当前 PAK 证据隔离五个 Null TEX 的旧版本。下述场景 65 条 SourcePath 歧义全部来自这五种 Null，**不是**本次六个系统版本排除造成的统计变化；不建立“总取最新版本”的通用规则。

## it8074 材质：服务重导、重载与可见近似

PID131716 的任务 `65052DF24147E047A4957AA201CA92F7` 实际 Imported 1、Failed 0，输出 16 项：8 TEX、4 MI、3 MR、1 StaticMesh。目标仍为 `/Game/RE2UE/ThreeGameAcceptance/ThirdUVR9/SM_it8074_0000_1`。保留三条诊断：精确同名 MDF 缺失、按材质名找到 `_a.mdf2.45` 的 SharedMaterialFile、材质近似；它们没有被删去以制造“零告警”。六个补提的 TEX 已作为实际基础/streaming 来源绑定，不再沿用缺输入阶段的 MI。

正常新进程 PID118924 对保存 PID131716 的四个槽逐项核对，MI/MR/母图、纹理来源和已采集参数全部一致。18:13:34.861 UTC，`RE2UE.Materials.RealCompiledInstances` 对 4 MI / 3 MR 成功，当前平台值49、质量值4的 shader map 完整、可渲染、编译完成，资源归属对应 MR；不扩大为全部平台/质量档。

PID118924 使用实际保存模型、全部四槽、两盏临时方向光和 EV100=0 拍摄正反两图，未保存临时灯/地图变化。独立查看两张图后，确认尖柱与块状几何、灰白/棕色表面变化可见；仅记为贴图和材质的可见近似，不证明源颜色等价、第三 UV 的具体材质用途或游戏画面还原。图 SHA 及拍摄条件保存在证据中。[第三 UV 逐点/原生缓冲验收](2026-11-17-three-game-mesh.md)仍是独立检查，不能由这两图代替。

## 复杂场景：610→637 输出、329→167 诊断

旧任务 `02213D8B4F3952F40DA5019BA0CE40E8`（PID106696）保留不改；新任务 `E3358FC24882A53E4C99ABB08AE61FB0`（PID118924）使用上述独立验收库和统一 Override 服务，Imported 1、Failed 0。来源仍为 `gamedesign/stage/st105/_export/scene/drawgrid_00_64_p00_n01_p00.scn`。

输出增加 27 项的确切组成：TEX 269→301（+32），MR 24→19（−5）；199 MI、97 StaticMesh、10 SkeletalMesh、10 Skeleton、1 Level 均不变。新增纹理为26个补提基础 TEX 加五种 Null 产生的六个颜色空间资产（NullWhite 有两种使用）。路由身份相较旧输出新增5个、不再列出10个，净减5个；这是当前任务输出集合的差异，不声明删除了磁盘上的历史 MR。

| 诊断代码 | 旧次数 | 新次数 | 已确认变化 |
| --- | ---: | ---: | --- |
| MissingSource | 30 | 0 | 26 个唯一基础 TEX，四个路径各重复一次，均补齐 |
| SourcePath | 65 | 0 | 五种 Null 的版本歧义：Gray26、NRRO21、ATOS13、White4、Black1 |
| MissingSurfaceEffect | 30 | 0 | 缺输入导致关闭的表面效果不再报此项 |
| DefaultMaterialSlot | 38 | 3 | 仍保留三种 Triplanar 材质输入近似 |
| DefaultOpacity | 11 | 9 | 仍保留 Triplanar_Top_PDO 不透明近似 |
| ApproximateMaterial | 107 | 107 | 未解除 |
| UnsupportedSceneComponent | 26 | 26 | 未解除 |
| SurfaceApproximation | 20 | 20 | 未解除 |
| SceneApproximation | 2 | 2 | 未解除 |
| 合计 | 329 | 167 | 减少162条，按诊断次数统计，不是独立文件数 |

18:21:38.663 UTC，实际 199 MI / 19 MR 的 `RealCompiledInstances` 全部成功；19个路由的资源归属、shader map 完整、可渲染及编译完成均检查。地图保存为 `/Game/RE2UE/ThreeGameAcceptance/MHWILDS/Scenes/complex/L_drawgrid_00_64_p00_n01_p00`，2059节点、1256 Mesh组件、72灯。正常新进程 PID126500 只重载 PID118924 保存的地图，完整快照 JSON 与保存时逐项相等；独立再次比较两个原始 JSON 结果一致。节点/模型/灯数是场景实例数，不是唯一资产数；本轮没有复杂场景全景视觉或游戏对照通过声明。

## 边界、旧资产更新与脚本事故

本轮两项均为带明确近似/诊断的可用结果，不是全库或所有材质完整还原。SourceEmpty 等其他来源问题、真实无权重模型失败、未支持组件、游戏材质和灯光语义没有因此解除。补提文件后，必须更新正确目录并对明确目标重导，随后核对保存重载与实际 shader；原混合库仍可保留研究数据，产品仍拒绝无证据的版本歧义。

验收脚本曾在 PID131716 的 `csr.start` 中、场景导入任务启动前调用 load_map。局部 `dirty` 保存了 `get_dirty_map_packages()` 返回的 UObject 列表，日志出现 `FPyReferenceCollector` 持有图库 Package，随后 `EditorServer.cpp:1951 World Memory Leaks` 中止。脚本改为只保留 `dirty_names` 字符串，新进程 PID118924 才启动并完成上述导入，PID126500 完成重载；旧证据保留，PRAG 批任务从168恢复。这是验收脚本对象生命周期问题，不是 RE2UE 源读取崩溃；没有宣称复现或修复引擎。日志哈希见证据，可复用注意事项同步到本机 onboarding skill 的 UE pitfalls，仓库报告本身包含完整边界。
