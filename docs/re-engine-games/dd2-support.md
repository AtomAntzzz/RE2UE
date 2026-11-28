# DD2 覆盖记录

2026-11-28 本地库按预制体将角色模型、动作库和状态机关联到同一角色目录。[目录与安装验收](../acceptance/2026-11-28-local-motion-catalogs.md)

2026-11-28 更新：资源浏览器现支持七类导入设置。列入本轮的 DD2 样本、保存与重载结果见[分格式导入验收](../acceptance/2026-11-28-import-options.md)。

## 当前摘要（核对于 2026-11-17）

本节是当前 DD2 支持入口，下方按日期保留各轮历史范围。验证环境为 UE 5.8 / Win64，最近实导为 UE 5.8.4；Steam build 未记录，不能仅凭游戏名称认定所有版本可用。数量是所链接报告中的验证集合，不随本机文件增减自动更新。

当前能力作为 [新游戏交付标准](delivery-standard.md) R2 的能力基线；当前标准已升至 R17，DD2 的 MDF 回归通过，但尚未按 R3 补齐代表文件全部字段的独立核对；R4 的新游戏PAK原始长度反例及独立编码集合不自动算作DD2新增验收；R5混合源版本能力保留旧库，但不自动更新DD2资产；R6新增STMESH/TEX/显式源骨补齐证据不自动算作DD2同项验收；R7独立MDF共用构建回归与DD2 MDF40二进制UV夹具已过，但DD2真实源独立MDF实导/重载仍未在本轮验证；R8 的 DD2 MOTLIST/MOTBANK 任务导入和既有边界回归通过（仅 MOTLIST 任务出现两条 HTTP 连通性探测超时），但MHW真实空槽/路径标记及五个合成源重载不算DD2同类真实源实导；新游戏默认至少覆盖所有适用项，后续新增内容或支持深化必须同步维护该标准。本页记录实际支持事实，不把交付要求当成已通过的验收；跨对话来源与旧范围取代关系见 [本次盘点](../acceptance/2026-11-13-dd2-delivery-baseline.md)。

| 内容 / 源版本 | 当前结果 | 证据与主要边界 |
| --- | --- | --- |
| 库浏览、PAK 提取、建库 | 可安装/创建 `.reassetlib`、预览与提取资源，主动检查已知材质依赖 | [工作流](../acceptance/2026-11-03-workflow-alignment.md)、[依赖补提](../acceptance/2026-11-10-extraction-dependencies.md)；未确认的 MDF 关系仍报告歧义，不保证发现所有未知依赖 |
| MESH `260421070` / 内部 `251205828`，普通 MESH 与 MPLY | StaticMesh / SkeletalMesh、Skeleton、全部源 LOD | [LOD](../acceptance/2026-11-12-mesh-lods.md)：实导 5 件 / 18 级；此前 12,354 mesh 的 LOD0 Validate 不能当作全库全部 LOD 实导证明 |
| MDF `51`、TEX `251211553` | 九类 V3 母材质，`M → MR_ → MI_`；已知贴图输入与缺项降级 | [材质继承与验证](../acceptance/2026-11-11-material-v3-routes.md)、[通道约定](../acceptance/2026-11-11-material-v3-graph-contract.md)；特殊表面仍有近似，不等于游戏 shader 复刻 |
| 独立 MDF，共用构建与 MDF40 UV 夹具 | 非空材料经统一服务构建，空输入拒绝；多输出补建、保留用户值、Override与无模型UV引用回归通过 | [独立 MDF 验收](../acceptance/2026-11-17-standalone-mdf.md)；本轮未新增 DD2 真实源独立 MDF 的实导/重载证明，不继承三游戏样本数量 |
| MOTLIST `1057` / MOT `993` / MTRE `22` | 兼容曲线生成 AnimSequence；动作树、空动作和未绑定曲线保留到 `ML_` 源资产 | [离线补齐](../acceptance/2026-11-17-motion-offline.md)：2,740/2,740 容器可读，39,490 槽全部分类；17,310 可绑定曲线槽、681 未绑定曲线槽、85 空动作、289 动作树、21,125 空槽。未绑定曲线不能播放；动作树不执行。新增 XY24 真实动画实导与压缩姿势已验证 |
| MOTBANK `4` → MOTLIST / UVAR `3` / JMAP `29` | 引用展开、兼容动画批量导入，以及完整源身份/元数据资产 | [离线补齐](../acceptance/2026-11-17-motion-offline.md)：301/301 结构可读，1,695 引用全部解析；291 bank 有可导入数据，4 无引用、6 仅空列表。11 UVAR、84 JMAP 独立逐字段核对；真实 bank 保存 371 动画及含 640 个有源骨架动作及 1 个未绑定动作身份的 ML。规则尚未执行，无样本的 JMAP expression/IK 明确未验证 |
| MOTFSM2 `45` / BHVT + RSZ | 源图、精确 CRC 变体和结构化变量区；ch00 原生移动配置 | [离线补齐](../acceptance/2026-11-17-motion-offline.md)：280/280 可读、81,967 节点，旧 15 个 CRC 拒绝项已按历史准确 schema 接入，未知 CRC 仍拒绝。[移动配置](../acceptance/2026-11-13-motfsm-locomotion.md)：24 段动作，普通移动、通用持武器姿态、跳跃落地；UE 近似可运行，不执行原游戏 action/UVAR 或逐职业战斗规则。游戏行为采集与 UE 规则对照见 [TODO](../TODO.md) |
| CHAIN `55` / CHAIN2 `17` | 选择 Skeletal Mesh，生成 PA 与后处理 ABP 的原生物理近似 | [物理链](../acceptance/2026-11-12-chain-import.md)：368/368 Validate 可用且带近似提示；2 套实导/重载，不自动替换角色原有后处理设置 |
| SCN `21` / RSZ `16` | 独立 `L_` 关卡、层级、模型放置、显式 MDF、嵌套场景 | [格式](../acceptance/2026-11-13-scn-format.md)、[导入](../acceptance/2026-11-13-scn-import.md)、[根场景与崩溃修复](../acceptance/2026-11-13-scn-crash.md)；53,345 文件结构可读，根 contents 实导 37,067 节点 / 9,840 模型组件，不是全库场景实导 |
| SCN 四类灯光 | UE 原生点光、聚光、方向光；投影聚光按普通聚光近似 | [灯光](../acceptance/2026-11-13-scn-lights.md)：19,391 源灯光可读，根 contents 的 3,676 灯光实导/重载通过；亮度、锥角、衰减及方向光 v26 语义仍有近似或推断，IES/投影贴图未恢复 |
| PFB `18`、SCN 资源表、RTEX 路径 | 用于已知提取依赖与材质关联 | [依赖范围](../acceptance/2026-11-10-extraction-dependencies.md)；不据此宣称 PFB 场景导入或 RTEX 动态渲染支持 |

旧 MESH `240423143` / MDF `40` / TEX `760230703` 的首轮样本证据继续有效，但不自动覆盖后续全部 LOD 或新功能。Morph、完整特殊材质、玩法/天气/时间控制器、RE 写回及全游戏运行效果不在当前已验证支持声明内。

其他游戏：MHWILDS 已有[库安装/浏览证据](../acceptance/2026-10-31-mhwilds-duplicates.md)，不等于其模型、材质、动画或场景导入已验收。新增游戏必须单独记录版本与样本验证。MHWILDS 等三游戏仍未达到完整交付；当前各项实际结果和未达项见[荒野](monster-hunter-wilds-support.md)、[鬼武者](onimusha-wots-support.md)、[PRAGMATA](pragmata-support.md)的 R7 对照表，不能自动继承 DD2 的结果。

共用流程也属于接入范围：UE 原生风格浏览/搜索/多选筛选、分类与收藏/集合、状态与折叠日志、中英文；12 类用途选择性解包、单项失败继续、大文件流式写入；库目录编辑保存、独立打包/差异与缩略图维护；原路径/Flat、拖放、来源与多输出映射、覆盖/失败清理。具体行为及未完成的历史 UI 场景见 [工作流](../acceptance/2026-11-03-workflow-alignment.md)、[流程修复](../acceptance/2026-10-30-fixes.md)、[界面精修](../acceptance/2026-10-30-ui-refinement.md)。不因资产格式表没有逐项展开而省略这些能力。

## 更新与排查

- 动画离线补齐后，MOTBANK 及含树/空动作/未绑定曲线的 MOTLIST 新增 `ML_` 源资产；旧集合用 Override 重导或换目录，未覆盖的既有动画不会因此自动升级。纯源数据可不选 Skeleton。
- 新版导入逻辑不会由 Reload 自动应用到旧 UE 资产；需要按对应报告启用 Override 重导。SCN Override 前先离开目标关卡，或换导入目录。
- ch00 移动配置的生成图不支持原位 Override；已有完整集合在 Override 关闭时跳过，部分集合明确报错。重新生成使用新目录，保留已编辑蓝图。
- 材质、LOD 和灯光升级本身不要求重新 Extract；缺真实依赖时再补提。补提依赖使用本地补充目录，不直接改原 `.reassetlib`。
- 类型不可见先核对目标 Editor 实际使用的白名单、源绑定和文件视图。本机 MOTLIST/SCN 曾出现 Windows AppData 重定向，详见[进程与库排查](../acceptance/2026-11-13-scn-import.md)，不要把终端中的同名路径当作已更新用户 Editor 的库。
- `ReferenceSkeleton.h:220` 的已复现原因是 `_10` 等骨骼名经 FName 数字拆分后变空；已统一映射并保留源名。大场景另需逐模型释放临时几何和解码贴图，不能将二者混称为同一个内存故障；见[修复证据](../acceptance/2026-11-13-scn-crash.md)。

## 历史记录

以下段落只说明对应日期的范围与结果；其中“首轮不包含”“当前范围”等旧表述不能覆盖上方当前摘要。

## 2026-11-12 模型全部 LOD

当前 MESH260421070 的普通 MESH / MPLY 均逐级读取，并在同一个 StaticMesh / SkeletalMesh 中生成全部源 LOD。覆盖内嵌和外部 streaming 数据、末级专用材质槽及共享骨架权重；同时修正骨骼网格第二套 UV 在属性注册时被缩减的问题。源几何实导专项覆盖 5 件模型、18 级 LOD，另检查覆盖重导和保存重载。具体测试、目测结果及未验证范围见 [LOD 验收记录](../acceptance/2026-11-12-mesh-lods.md)。下方“额外 LOD 不在范围”仅保留为各轮历史记录。

## 2026-11-12 CHAIN / CHAIN2 骨骼链物理

新增 chain55 / chain2.17 的读取、Validate、目标 Skeletal Mesh 选择及原生 PA/后处理 ABP 生成。368/368 源文件 Validate 可用，均明确提示物理近似；真实保存重载覆盖 2 组网格，ch54 后处理图执行 120 步通过有限性、锚点和骨段长度检查。弹簧、摩擦、风、links、部分角度/碰撞语义尚未还原，不能把 Validate 通过视为原游戏效果一致。使用方式、测试范围及目测限制见 [Chain 验收报告](../acceptance/2026-11-12-chain-import.md)。

## 2026-11-12 MOTLIST 骨骼动画

新增当前 DD2 MOTLIST1057 / MOT993 的源读取、Validate 和选择已有角色 Skeleton 导入 AnimSequence。全库 2,740 个容器中，2,116 个完整、164 个部分可用、86 个无受支持动作、374 个为空；容器结构全部可读。按容器内动作指针去重的 MOT 解码率为 15,439 / 16,113（95.82%），不是全库 UE 实导率。

实际实导验证为 ch20_000 原始 105 骨角色、ch20_000_comlu 的两个动作，覆盖保存后新进程重载与 D3D12 渲染。剩余骨表缺失、MTRE、未知编码等，及画面/游戏语义边界详见 [动画验收记录](../acceptance/2026-11-12-motlist-import.md)。下方旧记录中的“动画不在范围”是当时范围，由本节补充当前支持。

## 2026-11-10 主动检查提取依赖

Extract 预览现在从 mesh 主动查找 MDF 及其全部贴图引用；必要时读取 PFB18/SCN21 的资源表寻找共同引用，补提时保留关联文件。已有 mesh 也检查依赖。目录未收录的路径另存为本地补充目录，每次以当前 PAK 复核；不改原 `.reassetlib`。

最终全库 12,354 个 mesh 的只读预览发现 975 个原目录未收录的基础 TEX；上一轮 14 个缺项均自动覆盖。本机实际补提 374 个缺失文件，保留已有文件。仍有 1,022 个模型的材质未找到完整匹配、2,812 个模型存在不同内容的候选；这些是提取阶段的对应关系问题，不是几何 Validate 失败数。具体边界、NSACloud 参考范围和测试见 [本轮验收记录](../acceptance/2026-11-10-extraction-dependencies.md)。

## 2026-11-04 朝向与材质扩展

导入正前方已从 UE +X 调整为 +Y，顶点、方向和骨骼统一转换；旧资产启用 Override 重新导入后生效。增加导入版本标识，旧记录提示需要更新。

新增原生 V2 通用、次表面和植被母材质，通过 G004 AgentGraphTools 检查图和编译。覆盖 ATOC/ACOT、BaseAlpha、RGB/AG/RG 法线、固定颜色、独立底色/AO UV、已知发光与基础水面半透明；RGBA8 TEX 已用真实样本验证。材质定义补查场景/预制体共引用，拒绝不同内容的同名候选；该方式是有约束的来源推断，不是完整解析游戏绑定。

真实导入验证覆盖 helm_035_m、sm83_188_01、beard_004、ch70_000。完整游戏着色效果仍不在支持声明内。证据、统计和剩余问题见 [本轮验收记录](../acceptance/2026-11-04-orientation-materials.md)。

## 2026-11-03 当前库接入

声明范围：本机 DD2 已安装库（Steam build 未记录）× 12,354 个 mesh 条目 × LOD0 读取/Validate × 外部 MESH260421070、普通 MESH 内部251205828及 MPLY、MDF51、TEX251211553。当前库包含4,781个普通 MESH、7,573个 MPLY。保留下面的旧版样本记录，不将旧记录视为新版验证。

- 普通 MESH 和 MPLY 均有全库独立解析盘点；MPLY 另与独立参考实现对照索引和位置。状态为 `readable`，证据为 `verified`；不能由此推导全库原生资产导入或游戏内运行支持。
- 新版实际 UE 导入已覆盖三件样本：sm50_029_00 的 MPLY 蒙皮/3骨骼/真实 MDF51 和 TEX251211553，sm62_772_00 的三套 UV，以及121顶点普通 MESH。后两件隔离材质依赖，验证默认材质仍能生成原生 StaticMesh。
- 兼容处理包括新 MESH 表偏移与外部顶点流、MPLY 压缩位置和蒙皮、零权重刚性几何、MDF51记录步长、TEX251211553；读取边界、索引和无效蒙皮检查继续保留。
- 缺少同名材质时，按材质名匹配同目录的共享 MDF；找不到时保留槽位并使用默认材质。缺少贴图不阻止有效几何进入 UE。基础材质不等于完整还原游戏着色效果。
- 解包预览读取已选 MDF，自动加入其纹理引用和可用 streaming 纹理；本次使用原生 PAK 读取器补提取1,527个遗漏文件。

完整验收计数、残留警告、测试限制与本机证据见 [本轮验收记录](../acceptance/2026-11-03-dd2-validation.md)。该轮范围不含动画、额外 LOD、Morph、完整游戏着色、RE 写回或游戏运行时验证。

## 历史首轮覆盖

范围：DD2（解压文件的 Steam build 未知）× 两组既有样本 A/B × 读取与 UE 导入 × MESH 内部 230517984、外部 240423143，MDF40，TEX760230703 × 计划 evidence/2026-10-29。

来源根由 scripts/Test.local.json 的 source_root 设置（测试脚本传入 RE2UE_TEST_SOURCE_ROOT），插件使用用户的本机绑定，不内置机器路径。

## 首轮证据（历史）

- 已验证：真实库包索引、JP2 引擎解码、已盘点纹理的 BC7 mip 经 Oodle 解码；对应自动化日志在实施记录中。
- 既有独立解析和样本库存复用计划中的证据，不重新盘点、不逐阶段重新哈希。
- A/B 的 MESH/MDF/TEX 插件解析、坐标转换、原路径/Flat 导入、保存重开与原生编辑器显示已验证。A 为 StaticMesh（9,199 三角形），B 为 SkeletalMesh/Skeleton（4,352 三角形、4 骨骼）；真实蒙皮姿态/恢复误差小于 0.01 cm。
- 只声明上述样本、版本及 DD2BasicV1 基础材质范围的导入支持。特殊着色保持警告；全游戏资源不在该支持声明内。最终验收与环境限制见 docs/acceptance/2026-10-29.md。

## 参考与边界

主要参考 fmt_RE_MESH-public-main 的已记录提交；拆分版仅用于核对布局差异。格式实现依据样本字节、字段解释和独立解析输出重新编写 C++，不复制 GPL 源码或节点实现。RE-Mesh-Editor 仅为进程外比较工具。暂不发布插件或作整体许可证声明。

首轮排除：其他游戏、动画、额外 LOD、Morph、MPLY、完整皮肤/毛发、写回 RE 与游戏运行时验证。MPLY 的当前范围见本页新增记录。010 Editor 和 Binary Template 不在本次实现范围。新的插件没有既有其他游戏支持需要回归；所有已建立的 RE2UE 自动化测试作为回归集。

R9 B05 差距：Build13c 的 `CurrentDD2Mesh` 与 `LOD.RealImport` 已通过，覆盖既有真实两 UV 与 Static/Skeletal 全 LOD；首轮为 NullRHI；既有五项模型集合的独立进程 `LODReload.Real` 已在正常 Editor PID124456 于13:12:38.773 UTC通过（不含新it8074）。Wilds type-6 第三 UV 的真实源数值证据不自动算作 DD2 同格式支持；旧资产仍需明确重导，详见[模型报告](../acceptance/2026-11-17-three-game-mesh.md)。

R10 B06 差距：PRAGMATA 的背景合成 EyeShell 已有透明近似和真实实导/RHI/独立重载证据；本游戏不自动继承该源公式或验收。若存在相同用途，须独立核对源语义/UV、底层眼球保留和可见效果；既有眼睛母图不自动改成透明。见[EyeShell验收](../acceptance/2026-11-17-pragmata-eyeshell.md)。

R11 B06差距：新验收的中性Face/MicroSkin/汗液及PRAG环境NRRC专属证据不自动算作DD2支持；共用生成器回归通过不替代DD2对应真实输入/画面核对。见[静态输入验收](../acceptance/2026-11-18-face-prag-inputs.md)。

R12–R17 差距（2026-11-18）：三游戏新增的默认部件、LYMO、眼部阴影/中性眼球/角膜及非二维TEX证据不自动计为DD2同类实导或视觉通过。R17本轮DD2 RGBA8真实样本、同源颜色用途及复用材质回归已通过；65,125个v251211553表（含streaming）未发现重叠，仅为边界兼容审计。DD2真实array/cube/volume的代表实导、独立重载及GPU方向/数值尚未补验，原能力基线修订不变。见[主标准](delivery-standard.md)与[非二维纹理验收](../acceptance/2026-11-18-three-game-texture-shapes.md)。

R35 的 B08 增加了 RE4 MOTBANK3 的来源记录和重载验收；本游戏已验证版本及范围沿用上表。见[交付标准](delivery-standard.md)。

R36 增加了分批导入同名不同来源时的覆盖保护，并要求按游戏核对同后缀状态机、历史组件和旧式蒙皮。此处沿用本游戏已经验证的输入与范围，RE4 的样本不计入本页覆盖。见[交付标准](delivery-standard.md)。
