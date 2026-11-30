# 鬼武者：Way of the Sword：RE2UE 接入状态

[R37 本地库归类](../acceptance/2026-11-28-onimusha-costume-motion.md)补入出云阿国和静御前的六套 DLC 装束，并按角色、装备、任务和过场整理动作与状态机。

**当前按 R20 交付实测范围，五处画面已确认保留现状，已知失败项保留。** 本游戏固定集合合并最新结果为 49,696 / 49,708 项通过、12 项失败。此前记录保留当时的结果。本轮复验了原失败的全部 43 项。[用户确认单](../acceptance/三款游戏待确认.md) · [复验结果](../acceptance/evidence/2026-11-18-fixed-library-final-recheck.json)。

- 游戏/build：24769601，25层提取来源见既有 Onimusha 提取记录。
- UE：5.8 / Win64；代码起点 b9dc784。
- 当前声明源集合：`F:/Reverse/REEngine/OnimushaWOTS/natives` 已知路径文件；不包含未知hash目录，也不冒称全部PAK已核对。
- 本轮固定随机种子20261117：每游戏20个MESH及每类10个其他代表（不足10全选）。初始250项76可读、174失败，仅结构基线。
- 初始完整盘点保存于本次会话 `work/OnimushaWOTS-inventory.json`；streaming是原始数据，短于8字节不能作为“损坏头部”判定。

## 源文件版本盘点

| 类型/后缀 | 非streaming文件数 |
| --- | ---: |
| chain2.17 | 443 |
| jmap.28 | 35 |
| mdf2.51 | 6279 |
| mesh.260209350 | 5470 |
| motbank.4 | 2648 |
| motlist.1036 | 3541 |
| scn.21 | 14251 |
| tex.251111100 | 15350 |
| uvar.3 | 5 |

## 最新标准逐项对照

| 编号 | 能力 | 当前实现与证据层级 | 距离交付标准 |
| --- | --- | --- | --- |
| B01 | 库安装与维护 | 已建库并逐条验证源路径，真实用户Editor安装/绑定已使用；[版本证据](../acceptance/2026-11-17-library-source-versions.md) | 三作小库完成建库、编辑导出、绑定、升级与模型缩略图重开。升级保留旧编辑及原图。[界面](../acceptance/2026-11-18-browser-interaction.md)、[升级与重开](../acceptance/2026-11-18-three-game-library-upgrade-and-category-filters.md)。 |
| B02 | 原生浏览与交互 | 新增格式已接原生类型与导入入口，用户正常Editor已使用绑定服务 | 实际界面已验证三游戏模型卡片拖入内容浏览器及放置。三库均有映射定位及收藏、集合跨进程读取证据；鬼武者和 PRAGMATA 另测路径检索和正式库菜单重载，荒野另测 MESH/TEX 多选。其它组合按[实测清单](../acceptance/2026-11-18-browser-interaction.md)判断。 |
| B03 | PAK选择性提取 | 真实Slate流程已执行三游戏177文件、预览/提取/已有跳过/运行取消，独立字节一致；[PAK证据](../acceptance/2026-11-17-three-game-pak.md) | 对三作 67 个当前 PAK 完成 40 次预览，每作逐项核对 12 种用途。PRAGMATA 原固定库缺少视频，补入实际路径后能定位普通及流式文件。[逐用途结果](../acceptance/2026-11-18-three-game-library-upgrade-and-category-filters.md)。 |
| B04 | 主动补提依赖 | MDF、贴图/streaming、SCN/PFB和动作引用递归与版本歧义已接；两份动作依赖按当前25PAK补提并重检通过 | 两份 DLC 动作已补齐并配对到手甲和剑鞘。场景中的鬼武者道具按实际组件明确选择 A 或 B 材质。 [实际场景及依赖](../acceptance/2026-11-18-model-structure-reload.md)、[语言贴图](../acceptance/2026-11-18-pragmata-localized-textures.md)。 |
| B05 | MESH/MPLY/STMESH模型 | MESH两轮合并可读5,469/5,470，STMESH全187份独立全部LOD数值通过并已代表实导；[证据](../acceptance/2026-11-17-three-game-mesh.md)  R12真实头部默认部件、同材质分段、6LOD实导与正常RHI独立重载通过；[证据](../acceptance/2026-11-18-onimusha-modelparts.md)。| 5 件、21 级。抽查主文件未见荒野已观察的第三组贴图坐标。主要结构代表已实际覆盖、独立重载并拍照。12 骨权重受 G004 项目设置影响。[结构与差异](../acceptance/2026-11-18-model-structure-reload.md)。 |
| B06 | MDF/TEX与材质 | MDF代表全部字段、48 TEX代表、41材质配置样本已过；九张更新母图已保存，源shader数学5,030组独立核对；非空MDF独立导入、多输出补建/保留/Override回归及无模型UV引用回归已过；[独立MDF](../acceptance/2026-11-17-standalone-mdf.md)，39组/41槽指定MDF实导绑定与41MI/40MR当前SM6检查已过；[材质证据](../acceptance/2026-11-17-three-game-materials.md)；R17 本游戏5个当前PAK非二维代表已服务实导/无源保留/覆盖、正常RHI重载与全部层面采样；[证据](../acceptance/2026-11-18-three-game-texture-shapes.md) | 39 组、41 个材质槽已独立重载，36 个模型与三份贴花已实拍。04 已按实际过场装配查清，01、02、03、05、06 五处已确认保留现状。特效、动态水面等近似见专项。[材质重载](../acceptance/2026-11-18-material-stmesh-reload.md)、[画面确认](../acceptance/三款游戏待确认.md)。 |
| B07 | MOTLIST/MOT动画 | 9,987个MOTLIST结构与149,046槽分类已对账，136文件修正复扫完成；独立数值与显式源骨补齐通过，真实角色已实导运行；[动画证据](../acceptance/2026-11-17-three-game-motion.md) | 两份尾部列表已按索引及父链拆开同名骨，正式来源复验通过。真实模型分别接收 51/51 和 50/55 组轨道。 [所属角色与装备](../acceptance/2026-11-18-owner-motion-rigs.md)、[源索引和独立重载](../acceptance/2026-11-18-indexed-motion-branches.md)。 |
| B08 | MOTBANK动作库 | 动作身份、UVAR/JMAP源数据和外部MOT引用已接；208份独立元数据代表通过；[证据](../acceptance/2026-11-17-three-game-motion.md) | 两份尾部列表已按索引及父链拆开同名骨，正式来源复验通过。真实模型分别接收 51/51 和 50/55 组轨道。 [所属角色与装备](../acceptance/2026-11-18-owner-motion-rigs.md)、[源索引和独立重载](../acceptance/2026-11-18-indexed-motion-branches.md)。 |
| B09 | 状态图与可控角色 | FSM结构1,539/1,539；23角色用途/23动作已组成可控BP、ABP与混合空间，保存L_PlayerDemo；Snapshot、Movement、Runtime、四状态RHI与新进程Reload已过 | 可见关卡中实测键鼠移动、转向和姿态切换，另测四向持续按键、三档速度和跳跃。[实拍与逐帧记录](../acceptance/2026-11-18-three-game-demo-input.md)。已补演示头部并验证跑动随动，演示使用动态灯光。方向和持械规则采用 UE 近似。 |
| B10 | CHAIN物理 | 真实PA与后处理ABP已保存；三游戏分别实测基础摆动、锚点/有限性/骨段稳定性，新进程重载均通过；鬼武者源重力为零，使用受控移动测试响应；[证据](../acceptance/2026-11-17-three-game-scene-chain.md) | 保留逐组缺setting、空源链与骨映射诊断；仅基础UE物理近似，不执行原RE求解器 |
| B11 | SCN场景 | 14,251/14,251原生读取；小/复杂场景已保存且独立进程逐字段重载一致，节点/模型/灯分别9/1/1、3,837/1,899/76；[证据](../acceptance/2026-11-17-three-game-scene-chain.md) | 小/复杂关卡的整体画面、复杂关卡导入峰值和独立嵌套样本均已实测。[六图对照](../acceptance/2026-11-18-six-map-views.md)、[内存与嵌套](../acceptance/2026-11-18-three-game-scene-memory-nested.md)。本轮按 UE 实拍判断整体观感。 |
| B12 | SCN灯光 | 每游戏Point/Spot/Directional/ProjectionSpot四类真实源组件均完成实际RHI开关对比；新增9灯关卡399灯保存/新进程重载和原生属性对照通过；[证据](../acceptance/2026-11-17-three-game-scene-chain.md) | 灯强度/衰减/投影仍为公开近似；隔离接收球证明照明贡献，不代表整游戏环境/投影纹理还原 |
| B13 | 完整导入服务 | 真实用户库通过统一服务导入三游戏模型、材质、场景、链与移动角色，来源与多输出已保存；三游戏13真实纹理Flat/导入中取消/重跑、各3类型冲突与保存失败清理及正常独立重载已过；[服务补验](../acceptance/2026-11-18-three-game-library-ui.md#同日补验三游戏真实纹理导入服务边界) | 三款游戏均已实际拖入内容浏览器、选择 Flat Import、放置到原点；27 个非纹理代表的取消/重跑/冲突/保存失败及 175 个输出重载通过；可编辑移动图按既有约定保护。[界面](../acceptance/2026-11-18-browser-interaction.md)、[服务检查](../acceptance/2026-11-18-nontexture-service.md)。 |

开启 TEX 浏览时，旧库中已和基础贴图配对的 24 张高清源图归入对应的纹理条目。模型导入继续选用匹配的高清源。[streaming 贴图复核](../acceptance/2026-11-17-three-game-textures.md#streaming-tex)

## 更新旧资产

尚未宣布可直接迁移的完整游戏支持。MDF读取改动不自动修改UE资产；材质链完成后使用Override重导或新目标目录。独立MDF不会自动替换已有模型材质槽；指定变体须明确赋回，接收模型仍核对实际UV。关闭Override可保留已有材料编辑并补建缺项，开启Override才刷新源值。当前不可把源结构可读解释为游戏画面已还原。

旧版导入的 MPLY 道具若在错误的部位显示贴图，在 RE Asset Browser 对原模型使用 Override 重导，或导入新目录。已核对3 件柜子与场景道具在各级 LOD 的源材质名、UE 重载结果与缩略图。[材质分配与实拍](../acceptance/2026-11-27-mply-material-slots.md)

## 交付统计

尚未整体交付；无能力被标为不适用。上述代表检查不是全库成功率；已执行项按上表分层记录；重载、完整渲染和界面中的未执行项不计通过。

R8 更新方式：旧动画源资产不会由 Reload 自动补入 `nullSlots`、原 ID 字节和 `rawPath`；需显式重导入或新目录生成。纯空源仅产生 ML_ 数据资产，不产生占位动画；可播放动作与空槽混合时新增 ML_ 输出，原动画不因该元数据规则被替换。实际证据及未验证范围见[动画验收](../acceptance/2026-11-17-three-game-motion.md)。

R9 模型更新方式：读取器更新不会补写已有模型 UV；已确认布局需显式重导入或新目录创建，并单独核对全部 LOD、保存重载及材质实际使用。当前新增范围见[第三 UV 证据](../acceptance/2026-11-17-three-game-mesh.md)。

R10 B06 差距：PRAGMATA 的背景合成 EyeShell 已有透明近似和真实实导/RHI/独立重载证据；本游戏不自动继承该源公式或验收。若存在相同用途，须独立核对源语义/UV、底层眼球保留和可见效果；既有眼睛母图不自动改成透明。见[EyeShell验收](../acceptance/2026-11-17-pragmata-eyeshell.md)。


2026-11-18 建库入口：[三游戏选择与真实小库创建](../acceptance/2026-11-18-library-game-picker.md)已验证；修正 ONIMUSHA 缺项和 PRAGMATA 标识，保留 ONI2。仅清单预览/建包及记录中的重载可见性通过，B01/B02/B13其余流程不自动升级。

R11 B06：一个真实PL_Face的中性图集、RGB法线、RCTO、MicroSkin和静态汗液已实导，slot8六项输入齐全，4MI/4MR集合实际RHI及PID104136→21304独立重载通过。隔离覆盖层后皮肤可见，但BodyHair不透明黑罩仍待修，完整头部不算通过；源散射/cavity与运行表情仍明确近似或未执行。见[静态输入验收](../acceptance/2026-11-18-face-prag-inputs.md)。

2026-11-18 追加源数据核对：19_em500_701 的1199个NaN UV记录均被三角形引用，base与当前25PAK赢家一致；[证据](../acceptance/2026-11-18-additional-mesh-refusals.md)。仍记失败，没有删除声明项、降低解析要求或宣称已修复。全库最终汇总仍待完成，交付标准不变。

## R12 默认部件更新（2026-11-18）

[默认部件验收](../acceptance/2026-11-18-onimusha-modelparts.md)：真实头部6LOD保留全部几何，源Part250默认隐藏、睫毛Part0保留，同材质独立分段。正常服务实导、独立进程原生显隐/材质重载及RHI检查通过；头颈黑壳已消除，眼区仍待修。单部件/场景实例条件/运行切换未支持，B05及整游戏仍为部分交付。旧模型需Override重导。

## B01/B02/B13 界面增量（2026-11-18）

三游戏小库的实际创建、单行编辑导出、绑定、界面Validate/Import及独立进程重载已通过。PRAGMATA另完成MPLY缩略图修复、实际生成和重启可见检查；不继承为其他游戏缩略图验收。完整UI仍有未验项目，范围见[界面报告](../acceptance/2026-11-18-three-game-library-ui.md)。本轮修复既有工作流，标准保持R12。

## B04/B08 两份动作依赖补提（2026-11-18）

第32批两项MissingSource已按当前25PAK核对并经原生选择性提取补齐，两个原bank重检2 Validated/0 Failed/0 Imported。原失败统计保留，不能自动当作动作实导通过。见[来源与重检报告](../acceptance/2026-11-18-onimusha-motion-dependencies.md)。

R13差距：PRAG三类LYMO的源叠色/脏污/磨损和全部匹配槽验证不自动扩展到本游戏。若有相当源结构，仍需本游戏独立公式、实际绑定、重载和画面证据；现有材质通过项不继承该新增范围。

## B06 眼部阴影静态输入（2026-11-18）

R14精确Eye_AO双UV透明度、真实缺主/次图处理、1份MDF实导并仅重绑slot4、15MI/12MR真实RHI及PID81016→143832保存重载已验证。整眼仍黑，角膜与底层眼球映射、完整视觉仍未通过。见[源输入与限制](../acceptance/2026-11-18-onimusha-eye-ao.md)。旧资产须显式重导并绑定。

## B06 中性眼球输入（2026-11-18）

R15精确PL_Eye的alpha加权虹膜染色、非金属响应、源八面体法线和顶点颜色坐标混合已实导，仅重绑slot2；15MI/12MR真实RHI及最终母图保存后正常独立进程重载通过。整眼仍黑，角膜、折射、觉醒及完整视觉未通过。见[眼球输入验收](../acceptance/2026-11-18-onimusha-eye-neutral.md)。旧MI需显式重导更新。

2026-11-18验证缓存修复：多游戏共用INI超过UE字符串上限导致保存崩溃，现按绑定独立保存并自动迁移旧记录。三游戏116,860条逐项内容与旧文件备份核对一致；此为保存修错，标准仍为R15，未替代剩余全库/画面验收。见[保存与迁移证据](../acceptance/2026-11-18-validation-cache-partition.md)。

R16角膜主输入：[精确Cornea验收](../acceptance/2026-11-18-onimusha-cornea.md)已完成源alpha/UV/法线、真实缺图、MDF/slot3实导、15MI/12MR实际RHI及PID146204→148924独立重载。分帧对照确认新角膜透出下层，其他9槽保持；完整眼睛仍暗，假高光/SSRO/第二alpha抖动未还原，B06及整游戏仍为部分交付。

R16后续诊断：LOD0眼球964三角形/2,892角点的源→UE RenderData UV0完全一致；正式材质单层对照确认眼白可见，但基础眼球的虹膜/瞳孔区域仍暗，不能归因于某一个覆盖层。[几何与分层证据](../acceptance/2026-11-18-onimusha-eye-layer-diagnosis.md)不提升完整视觉状态，标准保持R16。

## R17 非二维纹理与固定全库最终汇总

本游戏5个当前PAK代表覆盖数组、cube、volume；独立原生纹理资产、正常RHI重载和全部面/层采样通过。原始RG8/RGBA8保留数值精度；BC重压缩仍为近似。现有二维材质输入遇到非二维依赖会关闭该输入并报告，不称相应游戏shader已还原；旧纹理须显式Override更新。

固定全库原批次保留，对全部原Failed/Cancelled重验后，本游戏最新为 **49,694 Validated / 14 Failed（49,708项）**。Validated可含降级，不能当作无警告完整或画面通过；旧段落里的进行中快照只保留历史事实，以此处最新集合为准。三游戏合计155,547 Validated / 43 Failed / 0 Cancelled，全部剩余key与原因见[验收报告和证据](../acceptance/2026-11-18-three-game-texture-shapes.md)。其他B01–B13欠项继续保留，整体未交付。

2026-11-18 B10失败来源复核：本游戏11个NoChainGroups源与当前PAK完整字节一致；零主链组与零节点组按源计数区分，碰撞/风/link仍有内容的文件不称空文件。没有生成虚假PA/ABP或把来源核对改计为导入通过；失败数不变。见[19项证据与边界](../acceptance/2026-11-17-three-game-scene-chain.md#2026-11-18-无可模拟主链的-19-项来源核对)。能力无变化，标准仍为R17。

B05/B06 重载补验已完成。三游戏 39 组 41 个材质槽均与原导入或后续修复记录吻合，每款游戏 1 个植被模型的全部细节级别、材质槽名和顺序已在独立进程复核。[逐游戏数量与实测数据](../acceptance/2026-11-18-material-stmesh-reload.md)。

R18 B06 的荒野贴花源映射仅适用于已确认的 Master 和输入组合。本游戏的贴花仍沿用原始材质路径，原游戏效果对照待验。

B07/B08 和 B13 已补验真实源与目标配对、动作输出重载，以及三游戏 27 项非纹理导入的取消、覆盖、冲突、失败清理和原位重试。详见[动作来源与结果](../acceptance/2026-11-18-motion-source-reloads.md)、[175 个输出的重载检查](../acceptance/2026-11-18-nontexture-service.md)。

鬼武者两份 DLC 装备已按预制体组件绑定配套骨架，20 个动作完成独立重载及源关键帧采样。[小库与动作对照](../acceptance/2026-11-18-onimusha-dlc-motion-owners.md)。

本轮用户指定以 UE 实拍是否看起来自然作为画面判断依据。36 个模型的双视角实拍和 3 份贴花的开关结果已整理，原始六处位置见[实拍复核](../acceptance/2026-11-18-three-game-visual-review.md)。其中 04 已查清，五处画面和一项工程设置的决定见[用户确认单](../acceptance/三款游戏待确认.md)。

## 尾部动作骨身份（2026-11-18）

两份 em501 尾部列表的两条不同父链各有四个同名、同 hash 骨。新版按原索引核对 hash，ML 保存完整源 MOT。配套尾部骨架实导 4footmove 的 50/55 组和 issenem 的 51/51 组，并完成逐帧重载对照。[动画与正式重检](../acceptance/2026-11-18-indexed-motion-branches.md)

## 骨骼网格随附物理链（2026-11-26）

独立导入 it012_0017_00 骨骼网格时，已按同一预制体对象的模型和 CHAIN2 引用生成物理资产及后处理动画蓝图。已覆盖实导、重导保留既有分配、独立进程重载及歧义反例。[输入、输出与适用范围](../acceptance/2026-11-26-mesh-chain-owners.md)

## 正式库双语目录与搜索（2026-11-26）

R27 的 B01/B02 命名流程已在 build 24769601 正式库走通。全库 108,743 条，其中 220 个模型有已核实的归属，187 张卡片获得中英文名称，33 张保留原文件名。角色、敌人和武器使用同一份库与缩略图，中英文检索通过。[安装与验收](../acceptance/2026-11-26-onimusha-formal-library.md)

R35 的 B08 增加了 RE4 MOTBANK3 的来源记录和重载验收；本游戏已验证版本及范围沿用上表。见[交付标准](delivery-standard.md)。

R36 增加了分批导入同名不同来源时的覆盖保护，并要求按游戏核对同后缀状态机、历史组件和旧式蒙皮。此处沿用本游戏已经验证的输入与范围，RE4 的样本不计入本页覆盖。见[交付标准](delivery-standard.md)。
