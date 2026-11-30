# PRAGMATA：RE2UE 接入状态

2026-11-28 本地库补入两款已安装 DLC 的 22 个模型及其预览，归类角色动作和状态机。[目录与安装验收](../acceptance/2026-11-28-local-motion-catalogs.md)

**当前按 R20 交付实测范围，五处画面已确认保留现状，已知失败项保留。** 本游戏固定集合合并最新结果为 45,347 / 45,356 项通过、9 项失败。此前记录保留当时的结果。本轮复验了原失败的全部 43 项。[用户确认单](../acceptance/三款游戏待确认.md) · [复验结果](../acceptance/evidence/2026-11-18-fixed-library-final-recheck.json)。

- 游戏/build：当前安装24543093；现有提取集与安装build的逐项来源待核对。
- UE：5.8 / Win64；代码起点 b9dc784。
- 当前声明源集合：`F:/Reverse/REEngine/PRAGMATA/natives` 已知路径文件；不包含未知hash目录，也不冒称全部PAK已核对。
- 本轮固定随机种子20261117：每游戏20个MESH及每类10个其他代表（不足10全选）。初始250项76可读、174失败，仅结构基线。
- 初始完整盘点保存于本次会话 `work/PRAGMATA-inventory.json`；streaming是原始数据，短于8字节不能作为“损坏头部”判定。

## 源文件版本盘点

| 类型/后缀 | 非streaming文件数 |
| --- | ---: |
| chain.55 | 13 |
| chain2.15 | 14 |
| jmap.28 | 37 |
| mdf2.51 | 13032 |
| mesh.251121828 | 13064 |
| motbank.4 | 144 |
| motfsm2.45 | 74 |
| motlist.1057 | 1239 |
| scn.21 | 5430 |
| tex.251111100 | 12225 |
| uvar.3 | 30 |

## 最新标准逐项对照

| 编号 | 能力 | 当前实现与证据层级 | 距离交付标准 |
| --- | --- | --- | --- |
| B01 | 库安装与维护 | 已建库并逐条验证源路径，真实用户Editor安装/绑定已使用；[版本证据](../acceptance/2026-11-17-library-source-versions.md) | 三作小库完成建库、编辑导出、绑定、升级与模型缩略图重开。升级保留旧编辑及原图。[界面](../acceptance/2026-11-18-browser-interaction.md)、[升级与重开](../acceptance/2026-11-18-three-game-library-upgrade-and-category-filters.md)。 |
| B02 | 原生浏览与交互 | 新增格式已接原生类型与导入入口，用户正常Editor已使用绑定服务 | 实际界面已验证三游戏模型卡片拖入内容浏览器及放置。三库均有映射定位及收藏、集合跨进程读取证据；鬼武者和 PRAGMATA 另测路径检索和正式库菜单重载，荒野另测 MESH/TEX 多选。其它组合按[实测清单](../acceptance/2026-11-18-browser-interaction.md)判断。 |
| B03 | PAK选择性提取 | 真实Slate流程已执行三游戏177文件、预览/提取/已有跳过/运行取消，独立字节一致；[PAK证据](../acceptance/2026-11-17-three-game-pak.md) | 12 种用途已逐项预览。新版完整库另外补入 112 段视频，224 个文件已实际提取并核对。[分类检查](../acceptance/2026-11-18-three-game-library-upgrade-and-category-filters.md)、[视频库](../acceptance/2026-11-18-pragmata-movies.md)。 |
| B04 | 主动补提依赖 | MDF、贴图/streaming、SCN/PFB和动作引用递归与版本歧义已接；wakeup两源及14个语言纹理与当前10PAK胜出字节一致 | 两个开场流程现能找到 14 种语言的源贴图，已逐一导入并在新进程打开。流程本身未指定运行时显示语言。 [实际场景及依赖](../acceptance/2026-11-18-model-structure-reload.md)、[语言贴图](../acceptance/2026-11-18-pragmata-localized-textures.md)。 |
| B05 | MESH/MPLY/STMESH模型 | MESH两轮合并可读13,055/13,064，STMESH全28份独立全部LOD数值通过并已代表实导；[证据](../acceptance/2026-11-17-three-game-mesh.md) | 11 件、36 级。包括全部五个具有骨表的压缩网格与遮挡网格。主要结构代表已实际覆盖、独立重载并拍照。12 骨权重受 G004 项目设置影响。[结构与差异](../acceptance/2026-11-18-model-structure-reload.md)。 |
| B06 | MDF/TEX与材质 | MDF代表全部字段、48 TEX代表、41材质配置样本已过；九张更新母图已保存，源shader数学5,030组独立核对；非空MDF独立导入、多输出补建/保留/Override回归及无模型UV引用回归已过；[独立MDF](../acceptance/2026-11-17-standalone-mdf.md)，39组/41槽指定MDF实导绑定与41MI/40MR当前SM6检查已过；[材质证据](../acceptance/2026-11-17-three-game-materials.md)；R17 本游戏4个当前PAK非二维代表已服务实导/无源保留/覆盖、正常RHI重载与全部层面采样；[证据](../acceptance/2026-11-18-three-game-texture-shapes.md) | 39 组、41 个材质槽已独立重载，36 个模型与三份贴花已实拍。04 已按实际过场装配查清，01、02、03、05、06 五处已确认保留现状。特效、动态水面等近似见专项。[材质重载](../acceptance/2026-11-18-material-stmesh-reload.md)、[画面确认](../acceptance/三款游戏待确认.md)。 |
| B07 | MOTLIST/MOT动画 | 9,987个MOTLIST结构与149,046槽分类已对账，136文件修正复扫完成；独立数值与显式源骨补齐通过，真实角色已实导运行；[动画证据](../acceptance/2026-11-17-three-game-motion.md) | 角色脸部动作已在配套模型上实导并核对 21 个保存的序列。目标缺少的 117 根分支骨有导入诊断。 [所属角色与装备](../acceptance/2026-11-18-owner-motion-rigs.md)、[源索引和独立重载](../acceptance/2026-11-18-indexed-motion-branches.md)。 |
| B08 | MOTBANK动作库 | 动作身份、UVAR/JMAP源数据和外部MOT引用已接；208份独立元数据代表通过；[证据](../acceptance/2026-11-17-three-game-motion.md) | 角色脸部动作已在配套模型上实导并核对 21 个保存的序列。目标缺少的 117 根分支骨有导入诊断。 [所属角色与装备](../acceptance/2026-11-18-owner-motion-rigs.md)、[源索引和独立重载](../acceptance/2026-11-18-indexed-motion-branches.md)。 |
| B09 | 状态图与可控角色 | FSM结构74/74；真实25角色用途/22动作和27输出资产已实导，Movement、Runtime、RHI、Snapshot与新进程Reload已过 | 可见关卡中实测键鼠移动、转向和姿态切换，另测四向持续按键、三档速度和跳跃。[实拍与逐帧记录](../acceptance/2026-11-18-three-game-demo-input.md)。演示已改用动态灯光。方向和持械规则采用 UE 近似。 |
| B10 | CHAIN物理 | 真实PA与后处理ABP已保存；三游戏分别实测基础摆动、锚点/有限性/骨段稳定性，新进程重载均通过；鬼武者源重力为零，使用受控移动测试响应；[证据](../acceptance/2026-11-17-three-game-scene-chain.md) | 保留逐组缺setting、空源链与骨映射诊断；仅基础UE物理近似，不执行原RE求解器 |
| B11 | SCN场景 | 5,430/5,430原生读取；小/复杂场景已保存且独立进程逐字段重载一致，节点/模型/灯分别4/1/2、4,800/4,474/0；[证据](../acceptance/2026-11-17-three-game-scene-chain.md) | 小/复杂关卡的整体画面、复杂关卡导入峰值和独立嵌套样本均已实测。[六图对照](../acceptance/2026-11-18-six-map-views.md)、[内存与嵌套](../acceptance/2026-11-18-three-game-scene-memory-nested.md)。本轮按 UE 实拍判断整体观感。 |
| B12 | SCN灯光 | 每游戏Point/Spot/Directional/ProjectionSpot四类真实源组件均完成实际RHI开关对比；新增9灯关卡399灯保存/新进程重载和原生属性对照通过；[证据](../acceptance/2026-11-17-three-game-scene-chain.md) | 灯强度/衰减/投影仍为公开近似；隔离接收球证明照明贡献，不代表整游戏环境/投影纹理还原 |
| B13 | 完整导入服务 | 真实用户库通过统一服务导入三游戏模型、材质、场景、链与移动角色，来源与多输出已保存；三游戏13真实纹理Flat/导入中取消/重跑、各3类型冲突与保存失败清理及正常独立重载已过；[服务补验](../acceptance/2026-11-18-three-game-library-ui.md#同日补验三游戏真实纹理导入服务边界) | 三款游戏均已实际拖入内容浏览器、选择 Flat Import、放置到原点；27 个非纹理代表的取消/重跑/冲突/保存失败及 175 个输出重载通过；可编辑移动图按既有约定保护。[界面](../acceptance/2026-11-18-browser-interaction.md)、[服务检查](../acceptance/2026-11-18-nontexture-service.md)。 |

## 更新旧资产

尚未宣布可直接迁移的完整游戏支持。MDF读取改动不自动修改UE资产；材质链完成后使用Override重导或新目标目录。独立MDF不会自动替换已有模型材质槽；指定变体须明确赋回，接收模型仍核对实际UV。关闭Override可保留已有材料编辑并补建缺项，开启Override才刷新源值。当前不可把源结构可读解释为游戏画面已还原。

旧版导入的 MPLY 道具若在错误的部位显示贴图，在 RE Asset Browser 对原模型使用 Override 重导，或导入新目录。已核对8 件设备与家具在各级 LOD 的源材质名、UE 重载结果与缩略图。[材质分配与实拍](../acceptance/2026-11-27-mply-material-slots.md)

## 交付统计

尚未整体交付；无能力被标为不适用。上述代表检查不是全库成功率；已执行项按上表分层记录；重载、完整渲染和界面中的未执行项不计通过。

R8 更新方式：旧动画源资产不会由 Reload 自动补入 `nullSlots`、原 ID 字节和 `rawPath`；需显式重导入或新目录生成。纯空源仅产生 ML_ 数据资产，不产生占位动画；可播放动作与空槽混合时新增 ML_ 输出，原动画不因该元数据规则被替换。实际证据及未验证范围见[动画验收](../acceptance/2026-11-17-three-game-motion.md)。

R9 模型更新方式：读取器更新不会补写已有模型 UV；已确认布局需显式重导入或新目录创建，并单独核对全部 LOD、保存重载及材质实际使用。当前新增范围见[第三 UV 证据](../acceptance/2026-11-17-three-game-mesh.md)。


## B09 增量：wakeup FSM 精确 schema（2026-11-18）

默认及 `.ja` 两份 `wakeuplogoflow_fsm.fsmv2.42` 已补齐确证 type/CRC。独立解码 22 个 RSZ 段、42 实例、67 字段；Build14 新进程原生逐值及 6 个拒绝负例通过，真实服务重检 2/2 Validated、0 Imported。各项仍保留 `MotionFsmReferenceMissing`（ui1220_70 贴图）与 `MotionFsmGameLogic` 诊断。Build19 已补验 2/2 带诊断实导、67 字段独立对照及 PID140544→141872 完整保存重载；原游戏流程仍未执行。当前 10 个 PAK 有 14 个语言纹理且与本地一致，精确无语言后缀纹理未命中，语言选择仍未解析；不能继承表中角色运行结果。见[独立报告与原始证据](../acceptance/2026-11-18-pragmata-wakeup-schema.md)。本项属于既有 R2/R8 精确 schema 要求的补齐，没有新增能力类别，无需提升标准修订。更新 JSON 后需新进程加载；已有 UE 资产不会自动刷新。

R10 B06：Extra03 一个真实 EyeShell 已采用源 UV0 四边遮蔽的透明近似；3024数值对照、精确MDF服务实导、仅index5重绑并保留两个原眼球、3MI/2MR真实RHI、三张有效可见虹膜/瞳孔截图与PID82224→131716独立重载通过。仍不还原HDR背景模糊、源深度门控/灯光列表/FakeSpecular；不称完整角色或游戏shader还原。须包含新EyeShell母图并对旧MDF/mesh显式Override重导或明确重绑，Reload不会自动迁移旧材质。见[EyeShell验收](../acceptance/2026-11-17-pragmata-eyeshell.md)。

## B05 失败证据补充：八个模型（2026-11-18）

四个零权重与四个非有限UV模型的现有字节已和当前10个PAK核对，14个存在的本体/streaming文件一致；异常记录均被真实三角引用，仍明确拒绝，未用root骨或零UV替代。见[根因报告与精简证据](../acceptance/2026-11-18-pragmata-mesh-refusals.md)。此项仅深化已有失败证据，没有支持能力变化，无需提升标准修订。审计时168个已写batch仍是未完成快照（21,115 Validated、10历史Failed）；其中2个Wakeup已另行修正并重检成功，原批次保留。不得把该快照当最终全库成功率或将八模型计为实导/重载通过。


2026-11-18 建库入口：[三游戏选择与真实小库创建](../acceptance/2026-11-18-library-game-picker.md)已验证；修正 ONIMUSHA 缺项和 PRAGMATA 标识，保留 ONI2。仅清单预览/建包及记录中的重载可见性通过，B01/B02/B13其余流程不自动升级。

R11 B06：三个精确Env family的主/子NRRC法线改用源八面体公式，三槽实导、4MI/4MR集合实际RHI及PID104136→21304独立重载通过；LYMO泥污/层混合与完整模型画面仍未达标。鬼武者Face公式不自动套用于本游戏。见[静态输入验收](../acceptance/2026-11-18-face-prag-inputs.md)。

2026-11-18 追加源数据核对：wp2700_00 的235个零权重顶点均被三角形引用，base/streaming与当前10PAK赢家一致；[证据](../acceptance/2026-11-18-additional-mesh-refusals.md)。仍记失败，没有删除声明项、降低解析要求或宣称已修复。全库最终汇总仍待完成，交付标准不变。

R12差距：本轮鬼武者[默认部件支持](../acceptance/2026-11-18-onimusha-modelparts.md)不自动适用于本游戏；其实际部件拥有者/默认条件仍待盘点和独立验证，不继承鬼武者的6LOD验收。

## B01/B02/B13 界面增量（2026-11-18）

三游戏小库的实际创建、单行编辑导出、绑定、界面Validate/Import及独立进程重载已通过。PRAGMATA另完成MPLY缩略图修复、实际生成和重启可见检查；不继承为其他游戏缩略图验收。完整UI仍有未验项目，范围见[界面报告](../acceptance/2026-11-18-three-game-library-ui.md)。本轮修复既有工作流，标准保持R12。

## B06 三类LYMO输入增量（2026-11-18）

R13精确三类Master的源静态公式、12槽实导、12MI/3MR真实RHI、独立PID重载与隔离目测已通过；整模型、贴花和原游戏画面一致性仍未通过。更新旧资产须重导准确MDF并绑定全部匹配槽。见[分层输入报告](../acceptance/2026-11-18-pragmata-lymo.md)。

R14差距：鬼武者精确Eye_AO双UV透明度及局部缺图规则不自动套入本游戏；需按实际源组合核对。PRAGMATA现有头部六槽在本轮真实RHI回归中通过且虹膜/瞳孔可见，不等于整头视觉通过。见[本轮范围](../acceptance/2026-11-18-onimusha-eye-ao.md)。

R15 B06差距：鬼武者精确PL_Eye中性输入不自动继承为本游戏支持。PRAG既有眼球参与本轮实际shader/截图回归，MHW未新增眼球视觉验收。坐标来源、源染色/法线及整眼画面仍按本游戏证据分别判断。见[眼球输入验收](../acceptance/2026-11-18-onimusha-eye-neutral.md)。

2026-11-18验证缓存修复：多游戏共用INI超过UE字符串上限导致保存崩溃，现按绑定独立保存并自动迁移旧记录。三游戏116,860条逐项内容与旧文件备份核对一致；此为保存修错，标准仍为R15，未替代剩余全库/画面验收。见[保存与迁移证据](../acceptance/2026-11-18-validation-cache-partition.md)。

R16差距：新增独立角膜主alpha偏移、缺项与分帧透明对照要求；[鬼武者角膜证据](../acceptance/2026-11-18-onimusha-cornea.md)不外推本游戏。本游戏若出现相应源结构仍须独立核对，既有眼部样本不因此自动升级为完整还原。

## R17 非二维纹理与固定全库最终汇总

本游戏4个当前PAK代表覆盖数组、cube、volume；独立原生纹理资产、正常RHI重载和全部面/层采样通过。原始RG8/RGBA8保留数值精度；BC重压缩仍为近似。现有二维材质输入遇到非二维依赖会关闭该输入并报告，不称相应游戏shader已还原；旧纹理须显式Override更新。

固定全库原批次保留，对全部原Failed/Cancelled重验后，本游戏最新为 **45,347 Validated / 9 Failed（45,356项）**。Validated可含降级，不能当作无警告完整或画面通过；旧段落里的进行中快照只保留历史事实，以此处最新集合为准。三游戏合计155,547 Validated / 43 Failed / 0 Cancelled，全部剩余key与原因见[验收报告和证据](../acceptance/2026-11-18-three-game-texture-shapes.md)。其他B01–B13欠项继续保留，整体未交付。

B05/B06 重载补验已完成。三游戏 39 组 41 个材质槽均与原导入或后续修复记录吻合，每款游戏 1 个植被模型的全部细节级别、材质槽名和顺序已在独立进程复核。[逐游戏数量与实测数据](../acceptance/2026-11-18-material-stmesh-reload.md)。

R18 B06 的荒野贴花源映射仅适用于已确认的 Master 和输入组合。本游戏的贴花仍沿用原始材质路径，原游戏效果对照待验。

B07/B08 和 B13 已补验真实源与目标配对、动作输出重载，以及三游戏 27 项非纹理导入的取消、覆盖、冲突、失败清理和原位重试。详见[动作来源与结果](../acceptance/2026-11-18-motion-source-reloads.md)、[175 个输出的重载检查](../acceptance/2026-11-18-nontexture-service.md)。

本轮用户指定以 UE 实拍是否看起来自然作为画面判断依据。36 个模型的双视角实拍和 3 份贴花的开关结果已整理，原始六处位置见[实拍复核](../acceptance/2026-11-18-three-game-visual-review.md)。其中 04 已查清，五处画面和一项工程设置的决定见[用户确认单](../acceptance/三款游戏待确认.md)。

## 玩家面部动作（2026-11-18）

两个玩家预制件均引用已验证的面部模型和动作库。21 个序列与源资产均已重载，面部目标缺失的 117 根源分支骨已记录。[角色骨架验收](../acceptance/2026-11-18-owner-motion-rigs.md)

## 骨骼网格随附物理链（2026-11-26）

独立导入 ch0900_20 头发骨骼网格时，已按同一预制体对象指向的旧版 CHAIN 生成并挂接物理资产及后处理动画蓝图。已覆盖实导、重导保留既有分配、独立进程重载及歧义反例。[输入、输出与适用范围](../acceptance/2026-11-26-mesh-chain-owners.md)

R35 的 B08 增加了 RE4 MOTBANK3 的来源记录和重载验收；本游戏已验证版本及范围沿用上表。见[交付标准](delivery-standard.md)。

R36 增加了分批导入同名不同来源时的覆盖保护，并要求按游戏核对同后缀状态机、历史组件和旧式蒙皮。此处沿用本游戏已经验证的输入与范围，RE4 的样本不计入本页覆盖。见[交付标准](delivery-standard.md)。

## 2026-11-29 原生 Groom

本机 6 份 STRANDS v31 与 6 份 SBD 已逐项验证。8 个发型配置各选择 1 款，4 款发型共用 ch0100_10。[角色关联、缩略图及已验证范围](../acceptance/2026-11-29-strands-groom.md)

本机 6 款毛发分别使用渐变、发光两类源模板。8 套装扮引用 5 份 GPUS，均使用 10 个子步、6 次迭代；共享 ch0110_22 的两套装扮保留各自重力。角色外部 CLSP 的碰撞形状仍待还原。[毛发材质与物理记录](../acceptance/2026-11-29-strands-groom.md#毛发材质和物理)
