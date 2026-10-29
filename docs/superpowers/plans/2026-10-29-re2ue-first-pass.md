# RE2UE 首轮执行计划（已批准，首轮部分完成）

> 2026-10-30 逐项复核更正：真实样本导入闭环已验收，但 T2/T3/T4/T7/T8 仍有原画布要求未满足。此前全勾选不准确，以下相关项已恢复未完成并注明已完成子项。详见 [画布复核](../../acceptance/2026-10-30-drawing-audit.md) 和 [下一阶段修复计划](2026-10-30-re2ue-first-pass-fixes.md)。本次仅修正文档，没有实施后续修复。

> 实施授权：用户已接受 S1–S12 并明确要求“开始实施”。下述调查结论保留为计划时的历史记录，最新实现与验证见 `docs/implementation-progress.md`。

> 2026-10-29 计划时说明：本文当时供确认，不代表当时已有实现授权。确认后按任务逐项执行，可使用 `superpowers:executing-plans`；若用户选择代理分工，再使用 `superpowers:subagent-driven-development`。本轮只整理文档、读取参考源码和检查样本，未写插件代码、初始化 Git、建立软链接、修改 G004 或生成 UE 资产。

> 本次修订：用户要求简化过重方案，而非禁止哈希。S9 使用一个 Override 选项；S10 直接复用适合的 UE 来源记录 API，包括 `UAssetImportData::Update()` 的正常 MD5 计算，不专门绕开或另写替代方法。删去的是自建的逐依赖指纹比较和内容去重流程。默认值、覆盖范围和失败边界仍以本文建议供整体确认；本轮未写实现代码或创建材质。

**目标：** 在 G004 / UE 5.8 中交付可操作的 RE Asset Browser，使用现有 `.reassetlib` 浏览资产，并从 Reverse 已解压文件完成真实资产的验证、两种导入、保存、重新打开和原生 Content Browser 拖放。

**架构：** C++ 编辑器插件，自建 Slate 浏览器和外部索引；格式解析产生普通数据，UE 接入层创建资产。UI、可选 Python 调用和命令入口共用操作服务，普通使用不依赖 Noesis、Blender 或 Python。

**技术：** UE 5.8 Win64，Slate / FAppStyle、FArchive、FileUtilities、HTTP、JSON、TextureFormatOodle、MeshDescription 与编辑器资产构建接口。首轮建议复用引擎随附 FreeImage 读取 JP2，具体编译接入仍待验证。

**需求依据：** `F:/AtomAntzzzLibrary/Ideas/Insane/Drawing 2026-10-27 22.53.14.excalidraw.md` 的 Text Elements，以及本次用户指令。下文用“已确认”“建议”“已检查/待验证”分别表示需求、方案选择和证据状态；接受整份计划后，建议才成为首轮执行约定。

## 1. 已确认的范围和约束

| 范围 | 已确认内容 | 对应任务 |
| --- | --- | --- |
| 工程 | 插件名称 RE2UE；独立 Git 仓库位置 `F:/Reverse/REEngine/AtomAntzzz/RE2UE`；软链接到 `F:/UEProject/G004/Plugins/RE2UE`；Tab 为 `RE Asset Browser` | T1 |
| 浏览路线 | 自建扩展 Content Browser，使用 Slate / FAppStyle；不以 `UContentBrowserDataSource` 为主路线；不生成占位 `.uasset` | T2–T3 |
| 布局 | 左侧按库分组的原路径目录树，中间资产区；Tooltip 提供详情，没有独立右侧详情面板 | T3 |
| 浏览行为 | 名称、原路径搜索；类型、分类、标签、本地可用状态筛选；排序、选择、缩略图和类型图标；搜索严格限当前库/目录，递归设置决定是否包含子目录 | T3 |
| 身份 | 条目标识含库/游戏、规范化逻辑路径、平台/语言变体；不能用显示名或缩略图哈希替代 | T2 |
| 点击 | 单击仅选择，不解析完整模型；双击文件夹进入；移除双击模型预览；有有效映射时提供“打开 UE 资产” | T3、T7 |
| 库管理 | 直接读取 NSACloud ZIP 形式 `.reassetlib` 中的 TSV、GameInfo、packageInfo、JP2；现有库的在线下载/更新和本地安装都在首轮 | T2–T3 |
| 下载窗口 | 参考 Add Content to the Project：左侧库卡片、右侧预览及详情；卡片来自插件 ini；下载圆形进度，已安装/可更新有图标与文字；下载/更新/在浏览器中显示/关闭 | T3 |
| 工具栏 | Add / Validate / Import / Flat Import；Add 保留 GET、Unpack 分组；可用性随选择和任务状态变化 | T3 |
| 数据隔离 | 库元数据、本机来源配置、项目导入结果分别管理；更新库不覆盖后两者 | T2、T4、T7 |
| 真实导入 | 首轮使用 Reverse 已有解压文件；Validate、Import、Flat Import 和拖到原生 Content Browser 构成闭环 | T4–T8 |
| Validate | 来源状态与导入检查状态分开；检查配置、版本、格式支持、来源、依赖和映射；缓存与失效重查；批量汇总和逐项原因；Import 自动执行必要检查 | T4、T7 |
| Import | 默认 `/Game/<游戏>/<映射后的原目录>`；Flat Import 将主资产及本次新生成的依赖放入所选目录；创建真实 UE 对象并保存、记录映射；必需依赖缺失阻塞，可选项警告 | T6–T7 |
| 拖放 | 拖到原生 Content Browser 的有效目录，明确选择“按原路径 Import”或“Flat Import 到此目录”；前者按配置根目录，后者按落点；事前显示实际目标 | T1、T8 |
| 保护 | 不静默覆盖；失败/取消清理本次未完成产物，保护既有资产；批量成功/跳过/失败分别报告，允许重试 | T7 |
| 自动化 | 显式传库/游戏、资产、模式及目标，不依赖窗口选择；长任务 ID、查询、取消；缺参给结构化错误，不弹窗等待 | T4、T7 |
| 后端 | C++ 直接解析；轻量 `FREBinaryReader`；UE 原生读取、数学、任务和资产能力优先；BC 解码采用 Oodle 公共接口；GDeflate 仅在目标需要时复用既有原生实现 | T1、T5–T6 |

来源状态采用：未知 / 未配置 / 待提取 / 已可用 / 缺失。导入检查采用：未检查 / 通过 / 有警告 / 阻塞 / 不支持。首轮不检查 PAK 是否含文件，不能凭缺失文件声称“待提取且可提取”；不充分的信息仍为未知或未检查。

**继续延期：** 3.2 完整配置与解压，包括 EXE 引导、搬迁、PAK 读取、选择性/强制提取及 Open Extract Folder 流程；3.3 创建新库，包括扫描目录建库、生成缩略图和导出库包。安装既有 ZIP 库包与提取游戏 PAK 是两回事，前者必须实现。

**仍不纳入：** 跨库搜索、直接拖入关卡、收藏/集合的完整能力、资产双击绑定打开、写回 RE 格式、游戏运行时验证。多 Tab 是入口设想，具体规模见建议 S12。动画、额外 LOD、Morph、特殊材质的后续范围不能反过来扩大首轮承诺。

## 2. 本轮检查结论

### 2.1 工程与参考代码

- 检查开始时 RE2UE 目录和 G004 下 RE2UE 插件链接均不存在。本轮仅在预定仓库位置建立本文及证据目录，尚无 Git、Source、uplugin 或构建产物。
- G004 的 `EngineAssociation` 为 `5.8`。已读取 `AGENTS.md`、`.ue-py-config.json`、知识库和工具链决策说明。实施时从配置读取引擎路径与 `build_command`，不在插件中写死本机引擎路径。新增模块和反射声明需完整编译；本轮没有编译或连接编辑器。
- `F:/Reverse/REEngine/AtomAntzzz/RE-Engine-Mesh-Animtion-Noesis-Tool` 是旧 Maya 工具仓库，不是现有 RE2UE。迁移参考以 `F:/Reverse/REEngine/alphazolam/fmt_RE_MESH-public-main` 为主，当前提交 `8d1a1d196f640f79d6544d99598bd0c036bf24b8`；另一本地拆分版本 `fmt_RE_MESH-Noesis-Plugin` 为 `67f62977bed1b4b7d4c5386dd6a5dd87984b645b`，不能混用文件而不记录版本。
- NSACloud RE-Asset-Library 提交 `4d04bde69693b2eb613fb0b9625a2dc3282f74d5`：`modules/asset/re_asset_utils.py:33` 提供源路径重建规则；`re_asset_operators.py:236` 使用 ZIP Deflate 打包，`:460` 采用逻辑路径 CRC32 命名 JP2。
- UAssetBrowser 位于 `F:/UEProject/UAsset Browser/Plugins/UAssetBrowser`，版本 1.3.2，描述文件指定 UE 5.4。`SExtAssetView.cpp:764` 注册拖放扩展，`Adapters/DragDropHandler.cpp:171` 构造两种导入菜单。它导入的是外部 uasset；不能将那套复制资产过程当成 RE 文件转换。
- RE-Mesh-Editor 提交 `622daa75b41ec622c3444ecb44ef31a651692687` 已作为独立进程中的参考解析器读取样本，不作为插件依赖。本轮没有改动任何参考仓库源码。

### 2.2 真实库包

从[上游公开目录](https://raw.githubusercontent.com/NSACloud/RE-Asset-Library-Collection/main/REAssetLib_directory.json)定位并下载 DD2 库包；已用标准 ZIP/CSV/JSON 读取检查，不是运行 RE2UE。

| 项目 | 实测结果 |
| --- | --- |
| 包大小、SHA-256 | 160,884,421 字节；`497b113cc475c990d35af46d8dd4e774a6189165c720edb4170b3527c1271371` |
| CRC32 | 1561573544，与上游目录一致 |
| packageInfo 时间 | `2025-05-30 22:27:46`；不是本机游戏 build 证明 |
| ZIP | 5,396 项，均为压缩方法 8（Deflate）；4 个清单文件与 5,392 张 JP2 |
| TSV | 239,411 条记录，6 列；9,425 条 MESH、9,711 条 MDF2、32,476 条 TEX；7,430 条带平台/语言扩展；按路径+两种变体归一化后未发现重复键 |
| GameInfo | GameName=DD2，GameInfoVersion=1；MESH=240423143、MDF2=40、TEX=760230703 |
| 候选资产 | `sm82_025_00.mesh`、`wp05_009.mesh` 都在目录中 |

重要区别：GameInfo 的 `fileTypeWhiteList` 仅列 mesh/chain2/chain，但 TSV 有大量其他类型。**建议完整建立元数据索引，再单独限制导入能力**；不能用上游 Blender 的白名单删掉 TEX/MDF 等浏览条目。库包不含游戏模型或贴图源文件。

### 2.3 真实模型和依赖

只读来源根：`F:/Reverse/REEngine/DD2Game`；平台目录为 `natives/stm`。解压来源的精确 Steam build 未知，以下只能声明为该目录和 SHA-256 固定的样本组，不能称为“当前最新版 DD2 全支持”。

| 建议样本 | 相对 `natives/stm` 的路径 | 参考解析结果 |
| --- | --- | --- |
| A：静态道具 | `environment/props/sm8x/sm82/sm82_025/sm82_025_00.mesh.240423143` | 1 LOD，5,744 顶点、9,199 三角形、6 子网格、4 个使用材质、0 骨骼 |
| B：带骨骼武器 | `character/wp/wp05/009/wp05_009.mesh.240423143` | 共 5 LOD；LOD0 为 2,730 顶点、4,352 三角形、2 子网格；4 根骨骼 root/Main/Rot/Eff，LOD0 全部顶点有权重，最大 1 个有效影响，权重和误差为 0 |

两者也有 `.231011879` 文件。四份文件的 MESH 内部版本均为 `230517984`；同一模型的两个后缀版本具有相同参考拓扑哈希，但文件大小与 SHA-256 不同。建议按照库包明确指定的 `240423143` 导入；旧后缀仅作为“不擅自换版本”的回归输入。

MDF 均为外部版本 40、内部头版本 1。A 的 MDF 有 4 个材质、18 个纹理槽、12 个去重 TEX 路径；B 有 2 个材质、32 个槽、20 个去重 TEX 路径。本轮按 MDF 路径逐一确认上述基础文件存在，并记录头信息及哈希；不能据此认定材质效果或每个数据块正确。

核心颜色/法线贴图存在 `natives/stm/streaming/...` 同路径配套文件。例如 B 主材质颜色图基础文件是 256×512，streaming 文件是 1024×2048。候选 MDF 还引用 3D 纹理与数组纹理，因此“全部依赖都导入为 Texture2D”是错误路线。

### 2.4 UE 能力检查

| 能力 | 本轮证据 | 仍需验证 |
| --- | --- | --- |
| ZIP | `FileUtilities/Public/FileUtilities/ZipArchiveReader.h` 有 `FZipArchiveReader`；私有实现使用引擎 libzip，而不是只有无压缩读取。源码头注释仍写 uncompressed，不能仅据注释判断能力 | 从插件模块链接并读取真实 Deflate 库包，名称编码和路径规范化 |
| JP2 | 引擎随附 FreeImage 3.18.0 模块、Win64 lib/DLL；进程外直接调用该 DLL，成功读取 `wp05_009.mesh-878868016.jp2` 为 256×256、32 bpp | UE 内接入、透明度/上下方向/颜色、线程与缓存；尚未做视觉核验 |
| BC | `ITextureFormat.h:616/621` 的 CanDecodeFormat/DecodeImage；Oodle 实现映射 BC1–5、BC6U、BC7；输出 FImage，bInSRGB 未用于转换 | 实际插件链接、行距整理、像素基准和颜色空间 |
| 网格 | UStaticMesh 和 USkeletalMesh 有 MeshDescription 创建/提交接口；`MeshBuilder/Public/SkeletalMeshBuilder.h` 有骨骼构建入口 | 二进制版可链接范围、骨架/权重填充与真实保存重开 |
| 拖放 | UE 5.8 `ContentBrowserModule.h:176` 仍有 `GetAssetViewDragAndDropExtenders()` | 有效目标目录、路径转换、两个模式、注册注销与多窗口生命周期 |

**当前支持声明：** 完成真实库包检查、两组模型的头/哈希盘点和参考解析、MDF 路径及 TEX 头检查、一次引擎随附 JP2 DLL 解码。RE2UE 尚未实现，读取/导入/预览/保存/重新打开均未验证；不能将参考解析成功记为 RE2UE 支持。

## 3. 尚未确定的必要规则——建议采用以下方案

以下均为建议，不冒充画布已确认内容。

### S1. 首批覆盖与批量基准

首批选择 DD2 / stm / 上述包和 A、B 两组固定样本；实现普通 MESH 的静态与带骨骼 LOD0，MDF40 基础材质，以及其必需 2D TEX。B 必须创建真实 SkeletalMesh 和 Skeleton、保留权重，不能改成静态网格替代验收；不实现 MOT/MOTLIST、额外 LOD、Morph、MPLY、完整角色皮肤/毛发。

两组模型均完成后才算首轮导入闭环。B 本身仅覆盖单骨骼影响的顶点，不据此宣传多权重角色支持。批量验收先采用 A+B，以及 A+B+一个明确不支持条目；全库 239,411 条用于浏览性能，不作为全库导入承诺。

### S2. 最小来源绑定

采用 `UEditorSubsystem` 管理的本机设置，UI 仅增加“绑定已有解压目录”小对话框：所选库、显式游戏/平台、解压根目录、来源备注和导入根目录。DD2 建议值为 DD2 / stm / `F:/Reverse/REEngine/DD2Game` / `/Game/DD2`。不需要 EXE，不扫描生成库，不读取 PAK。

库安装及本机绑定建议放 `%LOCALAPPDATA%/RE2UE/`，项目导入根目录、映射和验证缓存放 `<Project>/Saved/RE2UE/`；对话框中的导入根目录只影响当前项目。库卡片来源用插件 `Config/DefaultRE2UE.ini`。机器绝对路径不得提交到仓库；库包和游戏样本不随插件提交。

### S3. 条目、路径与版本

`LibraryId + GameId + lowercase(normalized logical path) + platform variant + language variant` 为稳定键；原始路径另存用于展示。LibraryId 独立于 GameId，因为上游目录已出现同一 GameName 的不同库条目。库修订优先复用 packageInfo 及下载校验已经得到的包标识（包括 CRC），不另算一份摘要，也不为避免哈希新增持久化安装代次。每次成功安装/更新都使该库相关缓存失效，不能仅因时间戳相同就沿用旧缓存；库修订不放入条目稳定键。

解析源路径严格使用绑定的平台与 GameInfo：`<Root>/natives/<Platform>/<逻辑路径>.<版本>[.<平台扩展>][.<语言扩展>]`；将平台扩展中的 STM 替换为实际平台。统一分隔符，拒绝越出绑定根的路径。文件不存在就报具体缺失路径，不搜索其他根、不自动选“最大后缀”，也不沿用上次游戏。缺版本字典项应明确不支持，不能沿用参考代码中的 999/999999 占位值。

库安装在边界校验 6 列、必需 JSON 字段/版本、归一化重键和包路径；未知类型可浏览。索引采用带 schema 版本的 UE 二进制缓存与内存目录/搜索索引，不引入数据库。更新按稳定键协调条目，保留本机绑定和项目映射；首轮使被更新库的浏览/缩略图/验证缓存失效，不影响其他库，不额外实现逐依赖内容追踪系统。

### S4. 下载/更新

插件 ini 固定卡片 LibraryId、名称、预览、上游定位信息；查询上游元信息后比较 packageInfo 时间判断更新。建议仅在下载完成时计算一次上游要求的包 CRC，检查下载是否完整，不把它用于判断游戏资产是否需要覆盖。首轮 DD2 卡片使用本次核对的上游来源，不能把 ini 改为扫描本机目录。

上游 DD2 的 URL 字段实际是公开 Google Drive 文件 ID。建议用 UE HTTP 处理该公开下载地址及正常重定向/下载确认；收到 HTML、权限页或 CRC 不符时明确失败，旧安装保持可用，用户可重试或安装本地包。成功下载、校验和建立新缓存后再替换该库修订；取消删除本次临时下载文件。无需实现账号登录或云盘管理。

### S5. ZIP、缩略图与依赖

先使用引擎 `FileUtilities` 的 ZIP reader 和随附 FreeImage 模块读取 JP2，按需转成显示纹理并缓存。正常 JP2 必须可显示，不能以全库类型图标代替；缺图或坏图可用类型图标并显示原因。JP2 文件身份按上游小写路径+CRC32 规则，缓存键额外带库修订。

首轮不新增 miniz/OpenJPEG/DirectXTex/Kaitai/RevilLib；不启用 GDeflate。若编译或样本证明引擎能力不够，先记录具体缺口，再调整相关依赖建议，不能静默换成 Python/Noesis。

### S6. 材质与必需依赖

**母材质制作方式：** 在实施阶段由 Agent 使用 G004 已有 UE 交互工具自行创建和验证，不要求用户手工搭图。普通批量节点操作走 `ue-py-run` 调用 `UMaterialEditingLibrary`：创建表达式、连线、设置参数、编译和保存；离散操作在 MCP 可连接且覆盖时优先使用 MCP。`AgentGraphMaterialLibrary` 用于检查节点图、材质实例参数和编译错误，只有已知反射缺口才使用其扩展操作，不新增一套材质编辑工具。

母材质/材质函数最终作为 `.uasset` 保存到插件 `Content/Materials`，挂载为 `/RE2UE/Materials/`。正式 C++ 导入器只创建材质实例、设置 MDF 对应参数及贴图、分配给网格，不在每次导入时重新搭母材质图。Python 是开发时的制作工具，普通用户使用插件不依赖 Python、AgentGraphTools 或 MCP。完成后检查节点/参数、编译结果及真实模型表现；已有工具能搭图不代表 RE 材质语义已还原。

建议定义明确的 `DD2BasicV1` 材质覆盖，作为结果报告的一部分：颜色、金属度、法线、粗糙度、基础遮罩/双面及常量参数。按 MESH 材质名称匹配 MDF，不按下标强配；本次 A 中 MESH 的 A/C/B 顺序与 MDF 的 A/B/C 顺序已有区别。

- 必需：MESH 数据和选定 LOD0 的骨架/权重；对应 MDF 中所有被使用的材质记录；每个基础材质使用的 BaseDielectricMap、NormalRoughnessMap 或 NormalRoughnessAlphaMap，以及实际启用透明裁切所需贴图/参数。骨骼、材质名或必需路径缺失，阻塞受影响主资产。
- 映射建议：ALBD RGB 为颜色、A 按介电含义换算为 `1-A` 金属度；NRMR RGB 为法线、A 为粗糙度；NRRA 类不能当普通 RGB 法线，需按打包语义使用 A/G 重建法线、R 粗糙度、B 对应 alpha 等含义。最终按槽名和明确材质配置选择，不只猜文件后缀。颜色与线性数据分开处理，不能让纹理压缩丢掉粗糙度/遮罩通道。
- 可选且首轮不还原：污染/雨水/石化/VFX、3D 噪声、数组动画、细节叠层与动态环境效果。A 的 Dirt 层、B 的 Detail 层先保留基础层，逐项警告近似还原；不为这些未使用通道创建 UE 资产，也不将其缺失误报为基础导入失败。
- 未知基础槽或无法归类的必要着色语义，报告不支持，不默认白材质后宣称成功。缺可选项不等于无影响，应列出会缺的效果。

常量和透明阈值优先读取已识别 MDF 参数；只有基础材质语义允许的缺省值才采用固定默认值，并记录在材质覆盖表。首次材质实现前，以独立解析/像素基准核对上述通道规则，不能直接复制 GPL 节点实现。

### S7. TEX 与 streaming

首轮建议支持已选 2D 贴图的 BC1/BC7（若实际必需图出现 BC4，再纳入）；根据头、尺寸、mip 表及行距解析，逐块检查范围。读取实际存在的 streaming 高分辨率配套，不能默认只导入 256×512 基础图。

对固定验收样本，其已记录的高分辨率配套列为必需；缺失时阻塞，不静默降清。首轮 UE 纹理源建议使用还原出的最高完整 mip，由 UE 生成运行时 mip，并明确报告“未逐层保留游戏 mip”。数组、体积、cubemap、signed BC、高精度输出和 GDeflate 首轮不支持；若它们出现在必要通道则阻塞，在明确排除的效果通道则警告。

### S8. 坐标、命名和目标

建议 RE 米制到 UE 厘米制使用 100 倍；轴转换、三角形绕序、切线手性和法线绿通道作为 T5 的校准结果一次固定，记录确切矩阵，不通过“看起来差不多”决定。当前只从样本和参考代码得到米制强推断，轴向尚无独立视觉证据，禁止把未经校准的矩阵写成已确认规则。执行者依据有方向标记的参考视图和骨骼测试完成该技术决定，无需让用户选择数学矩阵。

去掉 `natives/stm` 和数字版本后缀，保留原目录；UE 名称使用源文件基名而非显示名，并加 `SM_`、`SK_`、`SKEL_`、`MI_`、`T_` 类型前缀。非法字符按 UE 规则替换后重新检查目标是否重名。

例：A 的 Import 目标为 `/Game/DD2/environment/props/sm8x/sm82/sm82_025/SM_sm82_025_00`；Flat Import 选择 `/Game/RE2UEAcceptance/Flat` 后，主资产、本次新建骨架/材质/纹理都进入此目录。插件随附的公共母材质留在 `/RE2UE/Materials/`，不是每次导入新生成的依赖。

### S9. 冲突、重复导入和共享依赖

按用户意见，首轮只提供一个 **Override（覆盖已有资产）** 选项，不比较源文件或依赖的内容哈希，不判断“内容相同才复用”。建议默认关闭，作为当前项目的导入偏好；每次 UI/拖放导入显示当前值，自动化请求显式传 `bReplaceExisting`，任务开始后固定该值。

1. **关闭：** 目标路径不存在就创建；已有同类型主资产则跳过，已有兼容依赖直接使用，结果标明“保留已有资产，未检查是否与源内容一致”。先按请求/索引确定目标并检查既有对象；主资产直接跳过时不读取其源数据、不检查或更新其依赖。保留原来源记录，不把复用的其他来源资产登记为本次已成功转换。显式 Validate 仍检查来源条件，不能把一次跳过当成来源检查通过。
2. **开启：** 对目标路径的同类型资产重新导入/更新，覆盖本导入器负责的模型数据、纹理数据、材质实例参数及相应导入设置；主资产与依赖遵循同一开关，公共母材质不受影响。只要启用就执行，不先验内容是否相同。尽量原位更新，保持对象路径及其他资产对它的引用；由类型适配器明确更新的字段，不粗暴删除旧对象再创建。
3. **保留必要的冲突检查：** 目标对象类型不兼容仍报错；同一批次两个不同源条目映射到同一目标，也在写入前报错，避免勾选 Override 后最后一个文件静默胜出。这些检查只看路径、条目身份和类型，不验文件哈希；不自动生成 `_1`。
4. **共享依赖：** 同一任务按源条目/绑定、目标路径、纹理用途/颜色空间和设置去重，只生成或更新一次。跨任务按目标路径及 Override 处理，不做全库内容去重。Flat 不复用目标目录外的依赖；Import 按来源原目录复用。骨架首轮按源 MESH 分配，不跨模型猜测兼容性。
5. 独立纹理条目允许导入已支持的 2D TEX；独立 MDF 首轮可浏览/Validate，Import 提示“请从关联 MESH 导入”。

开启 Override 意味着用户允许对应资产被修改，其他引用这些共享依赖的资产也会看到更新；它不是“保留所有手工改动”的开关。不开启时不修改既有对象。

### S10. 任务、失败与取消

建议采用 UE AssetTools/Interchange 的分阶段任务、已有对象识别、工厂取消和逐对象结果设计，执行 **先解析检查、后创建或更新、最后保存和登记结果**。有适合且可调用的原生 API 就直接使用，不把“参考引擎”理解成全部自行重写；RE 格式解析及确实缺少的接入才由插件实现。来源信息直接使用资产类型已有的 UE API。不复制整套 Interchange 框架，不另建逐依赖内容指纹或通用备份/回滚系统。

单一导入写入队列；解析/解码可后台执行，UObject 创建与保存由编辑器允许的线程完成。每个主资产及依赖先完成必要解析、目标/类型检查；修改前记录已有对象以及本次新建对象。取消在解析阶段和主资产之间响应；一个主资产进入更新/保存阶段后，结束当前阶段再停，不在修改旧对象一半时强行中断。

- 新建对象失败：只清理本次尚未完成且没有被保留对象引用的产物，释放其编辑器/任务引用，按 UObject 生命周期处理；已经写盘的新增包使用编辑器资产删除接口，不能直接删磁盘文件冒充清理。清理失败列残留路径。
- 既有对象：Override 关闭时保持原样；开启时允许更新，失败清理不删除旧对象。若已修改旧对象而构建/保存失败，报告“更新失败/未保存或部分保存”，列出受影响路径，不声称已恢复旧内容。为避免断引用，保留已被这些对象引用的新增依赖并在失败报告列出。
- 一个主资产失败不撤回此前成功项。成功映射只在本项保存完成后登记；失败的覆盖更新将对应旧映射标为需重新检查，不能继续显示旧的“通过”。单次任务记录新建/更新/复用/失败对象即可，无需全盘哈希。

**边界：** 不承诺整批或一个依赖集合的跨包原子回滚，也不把 `FScopedTransaction`（编辑器撤销记录）当成磁盘文件事务。源解析失败发生在修改前；覆盖过程中遇到错误仍可能留下修改，这一边界需随新 Override 方案一起确认。

Validate 缓存使用路径、文件大小/修改时间、绑定、库修订和解析器版本检测失效；提供“重新检查”绕过缓存。每次真正导入仍读取必要源数据并做格式/依赖检查；不额外建立一套 SHA/MD5 依赖比对，UE 来源记录 API 自带的计算正常执行。大小/时间不变的内容改写可能不会触发缓存失效，手动重查和实际导入会重新解析；缓存不作为内容相同的证明。

**直接采用 `UAssetImportData`：** 首轮创建的 StaticMesh、SkeletalMesh 和 Texture 本来就有原生来源信息槽。成功构建/更新后、保存资产前，通过原生访问接口获取或设置其 `UAssetImportData`，调用 `Update(实际源文件路径)`，由 UE 记录路径、修改时间、MD5，并广播来源变更。不为省掉 MD5 使用空哈希、特殊重载或自写方法；若工厂已完成这一步，不再重复调用。

网格主来源记录实际 MESH，纹理记录实际读取的 TEX；同一纹理同时使用基础和 streaming 文件时，按实际需要使用原生多来源 API 记录两者即可，不把整棵 MDF/纹理依赖展开到每个主资产再计算一遍。跳过/复用对象时保持原来源记录。Skeleton、材质实例等派生产物不为凑统一接口强行添加一套来源类，继续通过导入结果关系关联主来源。

插件仍需记录原生来源结构没有的库/游戏、条目标识、模式、目标及设置，以及一个源条目对应多个生成资产的关系；`REImportManifest` 仅承担这些浏览定位和操作上下文，不重复维护一套文件摘要台账。

`Update()` 只是来源信息更新，不负责覆盖策略，也不会自动让 UE 识别 RE 文件并完成重新导入。首轮 Override 仍调用 RE2UE 共用导入服务；若以后增加原生“Reimport”入口，再接 `FReimportHandler`，不能仅凭调用 Update 宣称该入口已经支持。

所有失败给机器可读错误码、资产键、阶段、具体路径及下一步；重试是新的显式任务，不自动循环重试。

#### S10.1 本机 UE 5.8 源码依据

以下路径相对本机 `.ue-py-config.json` 的 `engine_root`，已读源码，尚未运行 RE2UE 导入：

| 位置 | 可参考的设计与边界 |
| --- | --- |
| `Source/Editor/UnrealEd/Public/AssetImportTask.h:46` | `bReplaceExisting` 控制覆盖；引擎另有 `bReplaceExistingSettings`，首轮不照搬成第二个设置，按 S9 固定覆盖字段 |
| `Source/Developer/AssetTools/Private/AssetTools.cpp:4130` | 按目标包/对象查重、判断工厂是否支持类型、再按覆盖选项决定；这段决策没有源文件内容比较 |
| `Source/Runtime/Interchange/Engine/Private/Tasks/InterchangeTaskImportObject.cpp:481` | 查找 ExistingAsset，按 bReplaceExisting 跳过或更新；`:528` 对不兼容类型给错误 |
| `Source/Runtime/Interchange/Engine/Private/Tasks/InterchangeTaskCompletion.cpp:61` | 取消时调用各工厂 Cancel；正常完成时分阶段设置、构建、登记对象；不能据此声称所有工厂都会恢复覆盖前的内容 |
| `Plugins/Interchange/Runtime/Source/Import/Private/Mesh/InterchangeSkeletalMeshFactory.cpp:2050` | 骨骼工厂有类型专属 Cancel 清理，不是基于源文件哈希的回滚 |
| `Source/Runtime/Engine/Private/EditorFramework/AssetImportData.cpp:202` | Update 记录规范化路径、时间和 MD5，再广播 OnImportDataChanged；首轮直接使用正常 API，不绕开计算 |
| `Source/Runtime/Engine/Classes/Engine/StaticMesh.h:1709`、`SkeletalMesh.h:1640`、`Texture.h:1286` | 网格/纹理已有 AssetImportData 容纳位置，无需仅为来源记录另建替代系统 |
| `Source/Editor/UnrealEd/Public/EditorReimportHandler.h:222` | 原生重新导入另外需要 CanReimport、SetReimportPaths 和 Reimport 处理；来源记录与重新导入能力是两件事 |

#### S10.2 哈希用途与简化边界

| 用途 | 修订后的处理 |
| --- | --- |
| S9 重复导入、共享依赖的 SHA-256 比较 | 删除，改目标路径/类型和 Override |
| S10 自建的源/依赖指纹流程 | 删除；来源信息复用 UE API，不另维护摘要台账 |
| S3 库缓存修订 | 复用已有 packageInfo/包标识及已算 CRC；安装成功使该库缓存失效，不新增安装代次或重复计算摘要 |
| 原生 AssetImportData 的 MD5 | 正常使用 Update 等 API 自带行为，不绕过、不重复算；不是 Override 的前置条件 |
| S4 下载库包 CRC32 | 建议保留下载完成时的一次完整性检查；不是逐资产导入比较。ZIP 解码器自身的 CRC 检查也保留，不自行关闭 |
| S5 缩略图路径 CRC32 | 保留；只对短路径字符串计算，以定位上游已命名的 JP2，不读取模型内容，也不是有效性检查 |
| T1 测试块身份、T5 拓扑哈希、T7 源文件重复验哈希 | 不再要求每阶段重复计算；测试直接使用已有证据/比较工具，若工具已有哈希能力可照常使用，不为避免哈希重写比较器 |
| 第 2/7 节及 evidence 中已经生成的 SHA-256/拓扑哈希 | 保留为已有调查记录，不要求安装、Validate、导入或每次验收重新计算 |

原则是优先复用引擎及已有工具，按实际需求保留校验。是否使用哈希不是选型标准；移除的是 RE2UE 为决定覆盖和重复导入而额外设计的整套指纹比较，不改引擎内部对象查找、Shader/DDC、纹理构建或标准来源记录流程。

### S11. 共用操作接口

建议一个 `URE2UESubsystem` 暴露 `StartValidate(Request)`、`StartImport(Request)`、`GetTask(TaskId)`、`CancelTask(TaskId)`，分别返回任务句柄/任务状态/取消结果。Request 明确包含 LibraryId、AssetKeys、BindingId；导入另含 Mode、ImportRoot 或 FlatTarget、bReplaceExisting。请求不携带隐式“当前选择”。

命令入口建议 `RE2UE.Validate <RequestJsonPath>`、`RE2UE.Import <RequestJsonPath>`、`RE2UE.Task <TaskId>`、`RE2UE.Cancel <TaskId>`，在已运行编辑器中调用相同服务，不增加独立命令行解析器。结果含状态、进度、逐项成功/跳过/失败/取消、警告、生成路径和错误；Python 仅使用反射调用同一子系统。缺参立即返回 InvalidRequest，不等待 UI。

### S12. 面板细节、放置与规模

建议首轮单 Tab；索引与操作服务独立于窗口，未来多实例不重建后端。保留菜单入口但不承诺四窗口复刻。递归搜索默认开启，切目录更新范围；未选库时不隐式搜全库。未配置来源条目保持未配置，不通过批量探测硬盘来伪造可用状态。

延期 Add 入口保持禁用并标明“后续阶段”；依赖详情通过按需打开的结果窗口显示。建议提供画布 5.3 的显式“导入并放置”命令，只针对已支持网格，在有效当前关卡按调用时捕获的变换放置；目标关卡失效时仅保留已成功导入资产并单独报告放置失败。直接拖进关卡仍延期。

浏览验收采用完整 DD2 索引。建议热缓存开窗可交互 ≤3 秒，搜索/筛选结果 p95 ≤500ms（不计输入防抖），常规滚动交互无 >200ms 阻塞；首装显示可取消进度。记录实际机器、冷/热缓存、条目数、耗时和峰值内存；缩略图仅为可见区及小范围预取解码，建议内存预算 128 MiB。以上是待确认的目标，当前未测量。

## 4. 实施路线与文件职责（已按授权创建）

建议保持一个 Editor 模块 `RE2UEEditor`，在目录内分开格式、索引、操作和 UE 接入；不预先拆多个插件/运行时模块。已确认路线排除了原生数据源主方案、Python/Noesis 中转和 FBX 中间格式，当前无需再比较这些替代架构。

| 计划文件，相对 RE2UE 根 | 职责 |
| --- | --- |
| `RE2UE.uplugin`、`Source/RE2UEEditor/RE2UEEditor.Build.cs` | 编辑器模块、依赖、内容挂载 |
| `Source/RE2UEEditor/Private/RE2UEEditorModule.cpp` | Tab、菜单、拖放注册与注销 |
| `Source/RE2UEEditor/Public/RE2UETypes.h`、`RE2UESubsystem.h` | 共用请求、状态、错误及公开操作接口 |
| `Source/RE2UEEditor/Private/Library/REAssetLibrary.cpp`、`REAssetIndex.cpp`、`REThumbnailCache.cpp` | 库包安装、索引/查询、缩略图 |
| `Source/RE2UEEditor/Private/UI/SREAssetBrowser.cpp`、`SRELibraryInstaller.cpp`、`SRETaskResults.cpp` | 浏览、下载窗口、按需结果窗口 |
| `Source/RE2UEEditor/Private/Operations/RESourceBinding.cpp`、`REValidation.cpp`、`REImportService.cpp`、`REImportManifest.cpp` | 最小绑定、条件检查、任务执行、映射/冲突/失败清理 |
| `Source/RE2UEEditor/Private/Formats/REBinaryReader.h`、`REMeshReader.cpp`、`REMdfReader.cpp`、`RETexReader.cpp` | 输入边界及 DD2 格式解析 |
| `Source/RE2UEEditor/Private/Import/RETextureBuilder.cpp`、`REMaterialBuilder.cpp`、`REMeshBuilder.cpp` | 创建实际 UE 资产 |
| `Source/RE2UEEditor/Private/Integration/REContentBrowserDrop.cpp`、`REPlacement.cpp`、`REAutomation.cpp` | 原生互通、显式放置、自动化薄入口 |
| `Source/RE2UEEditor/Private/Tests/RELibraryTests.cpp`、`REFormatTests.cpp`、`REImportTests.cpp` | 真实包/样本及必要失败路径的自动化检查 |
| `Config/DefaultRE2UE.ini`、`Content/Materials/` | 库卡片和公共母材质 |

配套头文件仅在实际共享接口需要时增加。格式层只输出网格、骨架、材质槽、纹理块和依赖描述，不创建 UObject；项目内服务使用已经过边界验证的数据，不层层重复容错。

## 5. 分步任务与验收

T1–T8 已实施；勾选表示已完成相应功能和下述验收，具体覆盖、环境限制及原始证据见 `docs/acceptance/2026-10-29.md`。以下保留原任务表述。依赖顺序：T1 → T2 → T3 → T5 → T4 → T6 → T7 → T8。编号按职责排列；先完成 T5 的格式解析，再让 T4 的 Validate 使用真实解析结果检查依赖，避免用模拟结果验收。参考解析、样本盘点已完成的部分不重复做；只补任务要求的新证据。

### T1. 建立工程，并尽早验证 UE 接口

涉及：uplugin、Build.cs、模块文件、Integration/REContentBrowserDrop、Formats/REBinaryReader、Tests。

- [x] 初始化独立仓库，忽略 Binaries/Intermediate、库包、机器配置及证据中的大二进制；创建插件到 G004 的软链接并启用。执行前核对链接不存在或准确指向本仓库，不覆盖别的目录。
- [x] 从 G004 配置读取编译命令，追加 `-WaitMutex` 完整编译；记录 Win64 Development Editor 构建日志和插件加载结果。
- [x] 在可保留的最小适配代码中验证真实 ZIP 的 TSV/JSON 读取、JP2 显示、TFO_BC7 模块查询与一次真实纹理块解码，以及 MeshDescription 静态/骨骼构建入口能链接。此时纹理块采用从已核对样本离线截取并记录路径/偏移/长度的测试数据，复用既有证据工具；正式 TEX 容器解析在 T5 实现，不在此处另写一套临时解析器。
- [x] 注册自定义条目拖放到原生 Content Browser 的扩展，获取有效 `/Game` 目录并显示两种模式和目标；关闭窗口/模块注销后无残留回调。此处仅证明接入，真实转换在 T8 验收，不能用假资产计作导入完成。

**通过标准：** 模块在二进制 UE 5.8 可编译加载，以上关键入口可调用。任何接口不可用先解决本阶段，不能等前端做完才发现无法交付拖放或骨骼网格。

### T2. 库包、稳定索引与缩略图

涉及：Library 目录、类型定义、DefaultRE2UE.ini、RELibraryTests。

- [x] 为真实 DD2 包记录字段数、239,411 条目、7,430 变体、两个选中键、GameInfo 指定路径和 JP2 命名预期；增加坏 ZIP、缺字段、路径越界和重键的明确失败用例。
- [x] 实现安装/更新、LibraryId 和修订、TSV/JSON 适配、目录索引和缓存；未支持类型仍保留元数据。
- [x] 实现 JP2 按需解码/缓存；验证正常图、缺图、坏图和库修订改变后刷新。核对透明边缘和方向，不能只检查解码不崩溃。
- [ ] 重启编辑器后缓存可用；更新库不改变来源绑定/导入映射，旧缓存 schema 不匹配时从包重建并报告原因。——缓存/重建/数据保留已有验证，重建原因反馈未补齐（R5）。

**输出接口：** 稳定资产键、只读条目/目录集合、带明确库/目录范围的查询结果、版本上下文和异步缩略图请求。下游不得反向解析 UI 文本获得身份。

### T3. 浏览面板与下载/安装窗口

涉及：UI 目录、模块菜单、Library 下载接入。

- [ ] 实现目录树、搜索/递归设置、四类筛选、排序/选择、卡片状态、Tooltip 和工具栏；单击不触发模型解析，双击文件夹导航，无右侧面板或双击模型预览。——主要浏览能力已有，Tooltip、任务状态和目录选择同步未完整满足（R1/R2/R4/R5）。
- [ ] 实现 3.1 卡片/详情布局、圆形下载进度、状态图标和文字，以及按状态切换的动作；本地安装走同一个库安装服务。——下载/安装服务已有，图片卡片、覆盖进度、彩色副标题、状态动作及安装取消未完整满足（R3/R5）。
- [x] 对 DD2 验证在线下载一次、取消一次、下载错误/CRC 不符不破坏已安装库；上游没有真实更新时，用隔离测试包验证更新状态机，不修改上游或伪报已更新。
- [x] 全库测冷/热开窗、搜索、筛选、滚动和缩略图内存。选择与目录切换只更新上下文；未知依赖不显示“通过”。

**通过标准：** 3.1 与浏览均可实际操作，不以静态 UI 图或预先写死的候选条目冒充完整索引。3.2/3.3 入口明确禁用。

### T4. 最小来源绑定、Validate 与任务接口

复核：来源和依赖检查已有，但原画布要求的 UE 映射检查没有实现，不能将整个 T4 视为完成。

- [ ] 补齐 UE 映射有效性、覆盖失败 NeedsRecheck 的读取与展示，以及准备阶段反馈、Import 后状态发布和外部任务后的浏览器刷新（R1/R4）。

涉及：Operations/RESourceBinding、REValidation、Subsystem、REAutomation、REImportTests。

- [x] 按 S2–S3 绑定 DD2 根目录，解析 A/B 的准确文件；仅保留旧后缀的隔离用例必须报缺指定版本，不自动切换。
- [x] 建立来源状态、检查状态和逐项问题；检查 MDF 名称、必需 TEX/streaming、头与结构范围。缓存失效覆盖文件、配置、库修订及解析器版本变化。
- [x] 实现 S11 的启动/查询/取消请求；UI、命令、可选 Python 请求返回同样结果，缺参无弹窗。
- [x] 验证未知、不支持、未配置、必需依赖缺失、可选效果未覆盖和批量混合状态。Validate 前后项目内 UE 资产数量不变。

**通过标准：** 每个阻塞都能指出文件/槽/结构及下一步；Import 可复用同一检查逻辑，不要求预先点击 Validate。

### T5. 二进制解析与独立数据基准

涉及：Formats、REFormatTests、样本覆盖文档。

- [x] 读取层检查文件边界、字段宽度、偏移、乘法溢出、UTF-16 终止；错误包含文件、字段、偏移。采用真实截短/错偏移输入证明错误可定位。
- [x] 迁移 DD2 普通 MESH 的 LOD0、材质名、UV/法线/切线/顶点色、骨架与权重；读取 MDF40 和所需 TEX 表。不要顺带移植写回、全部游戏分支或 Noesis UI。
- [x] 对 A 比较 5,744/9,199/6/4；对 B 的 LOD0 比较 2,730/4,352/2/2 和 4 骨骼、权重和。必要时复用已有原空间拓扑比较工具和结果，不为禁止哈希另外编写比较器，避免把 UE 拆顶点导致的计数差异误判为错误。
- [x] 固定 RE→UE 单位/轴矩阵、绕序、法线/切线手性；记录非对称样本的有方向参考图、包围盒和 B 骨骼姿态校准。原始格式数据与转换后数据分开比较。

**通过标准：** 原空间拓扑/材质/骨架数据和独立参考一致；异常结构明确拒绝。坐标结论须有实测证据才能进入 T6；这是执行者需解决的技术验证，不是已经完成的事实。

### T6. 创建真实纹理、材质、静态与骨骼资产

涉及：Import 目录、Content/Materials、REFormatTests/REImportTests。

- [x] 读取已选 TEX 基础/streaming mip，按源行距整理 BC 块并使用 Oodle 解码；以独立解码基准检查尺寸、RGBA 顺序、sRGB 与线性通道，首次基准固定后再写验收容差。
- [x] 由 Agent 使用 G004 现有材质交互功能创建、编译并保存 DD2BasicV1 母材质到插件 Content/Materials；正式导入器创建 Texture2D 和材质实例并填参。S6 中的近似项全部显示警告，必需槽不能默认丢弃。NRMR/NRRA 使用不同通道规则，ALBD alpha 不当透明度。
- [x] A 生成 StaticMesh；B 生成 SkeletalMesh 和 Skeleton，正确赋材质槽/UV/权重，保留骨骼名和父子关系；不生成空壳资产或通过 FBX 间接转换。
- [x] 打开原生网格/材质/纹理编辑器核对朝向、比例、正反面、UV、法线、色彩与槽位；B 对参考骨骼施加可逆姿态变换，检查真实蒙皮后恢复。

**通过标准：** 两组模型都是实际可用 UE 资产；解析、像素、材质近似项、骨架姿态分别报告。建议位置误差 ≤0.01 cm、权重和误差 ≤1e-4；BC 8 位像素比较建议逐通道误差 ≤1/255，若独立解码器在特定 BC 模式有差异，先分析并记录，不能无依据放宽。

### T7. 两种导入、保存、冲突和清理

- [ ] 补齐导入时游戏/版本/平台/来源上下文记录，不以日后改变的绑定冒充历史；来源文件仍直接使用原生 UAssetImportData API（R1）。

涉及：REImportService、REImportManifest、Subsystem、SRETaskResults、REImportTests。

- [x] 所有入口共用“目标/类型及 Override 检查（可直接跳过）→其余项必要检查与解析→创建或更新/保存→登记映射→报告”过程；在写入前列明模式、目标和 Override。默认 Import 和显式 Flat Target 按 S8–S9 执行。
- [x] 网格和纹理成功构建后、保存前用原生 `UAssetImportData::Update()` 登记实际来源；需要多来源时复用原生 API。重开后核对原生来源路径及插件条目/目标关系；跳过项不改来源信息，不额外计算一套依赖指纹。
- [x] 验证 Override 关闭时跳过已有主资产/复用已有兼容依赖，开启时更新同类型对象且原引用保持；验证不兼容类型及同一批次不同来源的目标碰撞仍阻塞。覆盖两模式映射并存及 Flat 依赖引用均位于目标目录（公共母材质除外），不加入文件哈希比较。
- [x] 验证 A+B 批量成功，以及包含不支持项的逐项结果；测试缺必需依赖、保存失败、解析后取消、一个主资产已完成后取消下一项。保存失败只在隔离验收目录注入，不操作用户资产。
- [ ] 检查失败清理及残留报告；Override 关闭时旧资产不改写，开启时明确报告更新/未保存/部分保存，不把旧对象及仍被引用的新依赖当成垃圾删除。导入成功后关闭并重新启动编辑器，重新加载所有主资产和引用，再从浏览器定位/打开。——失败保护、重开和打开已验证；定位动作及重查标记的后续处理未完成（R1/R2）。

**通过标准：** 成功意味着已保存且可重开，不只是内存 UObject 存在；取消/失败后不产生错误成功映射；源文件只通过只读接口访问，不为此额外验哈希。覆盖失败的影响按 S10 报告，不承诺恢复旧内容。

### T8. 原生互通、显式放置与首轮交付

涉及：Integration 目录、UI 结果展示、验收报告。

- [x] 分别从浏览器拖 A/B 到原生 Content Browser 的有效目录，选择两种模式完成实际导入；Import 不受落点改写规则，Flat 使用落点；无效/只读目标拒绝，并显示最终目录。
- [ ] “打开 UE 资产”从有效映射打开原生编辑器；映射对象已删除时提示重新导入，不声称已存在。——有效映射可打开；删除后的映射被过滤，没有保留并解释失效记录（R1/R2）。
- [x] 显式“导入并放置”只放置网格；复用/新导入成功后生成对应 Actor。测试导入失败不放置、关卡已切换不放错场景、导入成功但放置失败分开报告。
- [x] 分别用 UI、编辑器命令入口、可选 Python 跑相同显式请求；关闭 Python 插件时 UI 仍能完成普通浏览与导入。
- [x] 汇总完整库浏览性能、A/B 两种模式、混合批量、重启重开、冲突/取消和拖放的日志/截图。仅在证据覆盖的 DD2 样本范围声明支持；本阶段不发布其他游戏或动画支持声明。

## 6. 审查重点与完成条件

五个最容易在正常使用中出错的输入已经分别安排验证：

1. **混用后缀版本**：库指定版本缺失时不自动选另一份——T4。
2. **MESH/MDF 顺序不同与流式贴图**：按名字绑定、高分辨率配套缺失明确阻塞——T4–T6。
3. **Flat 同名和用户既有资产**：按 Override 决定跳过/更新；类型冲突和同批不同源撞目标阻塞，不静默编号——T7。
4. **部分成功后的取消/保存失败**：清理未完成的新建产物；保留旧对象及仍被引用的依赖，准确报告覆盖失败而非承诺回滚——T7。
5. **落点目录与最终目录不同**：两种模式先显示实际目标，多窗口注销不留回调——T1、T8。

确认本计划后，按第 5 节的依赖顺序完成全部 T1–T8 并保存证据才算首轮结束。浏览面板单独完成、参考解析通过、资产不崩溃或只在内存能显示都不能代替首轮完成。

## 7. 证据位置、复现与未验证范围

证据均在本文旁 `evidence/2026-10-29/`：

- `library-inspection.json`：真实库包结构、哈希、版本字典、条目数、候选目录行及缩略图命名。
- `prop-inventory.json/.md`、`weapon-inventory.json/.md`：样本头、长度、完整 SHA-256。由既有 `inventory_re_assets.py` 对两个小目录生成。
- `prop-old-stats.json`、`prop-new-stats.json`、`weapon-old-stats.json`、`weapon-new-stats.json`：既有 `re_mesh_editor_stats.py` 独立进程输出，包含解析器提交、样本哈希、各 LOD/组/子网格、骨骼和规范化拓扑。
- `material-dependencies.json`：独立参考 MDF 读取后，对明确引用路径做只读存在性、TEX 头和 SHA-256 检查；包含 streaming 记录，不是全目录扫描建库。
- `jp2-decoder-check.json`、`weapon-thumbnail.jp2`：一次随附 DLL 解码证据。`DD2.reassetlib` 为下载核对原件，不应加入源码版本库。

复现既有脚本的参数：`inventory_re_assets.py <选定源目录> --json <报告路径> --markdown <报告路径>`；`re_mesh_editor_stats.py <MESH文件> --repo-root F:/Reverse/REEngine/NSACloud/RE-Mesh-Editor --output <统计路径>`。技能脚本位置为 `C:/Users/14382/.codex/skills/onboard-re-engine-game/scripts/`。

计划制定时尚未运行 UE 编译、资产导入及 GUI/像素/性能验收；这些项目现已在首轮样本范围内执行，见验收记录。Binary Template、其他游戏回归、写回 RE、游戏运行时接受、完整动画、多影响权重、Morph、特殊材质、全部 TEX 类型仍未验证。010 Editor 不作为本次计划检查的前置；若后续结构对照需要，再记录其运行证据。参考代码已有能力不能自动提升 RE2UE 支持等级。

许可证边界：NSACloud 两个项目标注 GPL；仅作进程外比对/文件行为参考，不将其源码或二进制并入插件。Noesis 参考仓库 `NOTICE.md` 明确上游迁移时没有仓库级许可证，不能默认获得整体翻译/再分发权限。建议按已核对的格式事实和行为独立实现，沿用可确认权属的本项目新增逻辑；需要直接移植的具体文件先核对授权。UAssetBrowser 仅参考交互/分层，不复制整套 Marketplace 源码。引擎内依赖按 UE 模块接入，发布前保留相应通知；本轮不作发布或许可证兼容性结论。

## 8. 已确认的执行约定

用户已接受 S1–S12 作为首轮规则，尤其是：**DD2 的 A+B 两组样本、LOD0 与 DD2BasicV1 的明确近似范围；由 Agent 用 G004 工具制作母材质；最小绑定小对话框；高分辨率 streaming 配套；单一 Override 开关与原生来源记录，不另建复杂指纹系统；新建产物清理及覆盖失败不保证回滚的边界；单 Tab 和显式网格放置命令。**

用户已明确要求“开始实施”。3.2/3.3 继续延期；本次实现和验收不扩大为全 DD2、其他游戏或完整着色支持。退出环境问题与未实际发生的上游新版本更新均在验收记录单独说明。
