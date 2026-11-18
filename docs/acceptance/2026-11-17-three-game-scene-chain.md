# 三游戏 CHAIN2 / SCN 格式接入

日期：2026-11-17。对照交付标准 R6 的 B10–B12；分别记录格式、实导、重载与运行证据，不能据此宣称三游戏接入完成。源文件只读，范围为本机已提取的 `F:/Reverse/REEngine/{MHW,PRAGMATA,OnimushaWOTS}/natives/stm`，游戏可执行文件 build 未独立确认。编译、原生测试、Editor 实导与运行由本轮主任务集中执行；以下分开记录。

## 实现与来源

CHAIN2 增加 `.13`（荒野）、`.15`（PRAGMATA），保留 `.17`（鬼武者/DD2）和 `chain.55`。差异依据本机 REE-Lib `9fe1901968d6b2aff91c6ef34ac2a3b7af714cff` 的 `OtherFiles/Chain2File.cs`，以及全部真实链的表偏移、设置 ID、组、节点边界和有限数值核对。13/15 的头部保留 collisionAttr/extraData 两个指针；17 移除它们并增加 chain2lod 路径，不能只放宽版本检查而沿用17偏移。17的路径原先被称作 extra data，本次改成实际 UTF16 路径读取和明确未实现 LOD 选择提示。物理求解仍沿用现有 Chaos 近似，原字节保留在源元数据。

SCN 都为 `.21` / RSZ16，但相同后缀不代表内部布局相同。读者改为精确 `(type, CRC)` 查表，不按游戏路径猜测，也不把未知 CRC 当作最近已知布局。新增 3,192 个布局来自 REasy 精确对应的当前/历史 dump，来源、固定 commit、哈希和重建方法见 `Config/RSZ/AdditionalScenes.sources.json` 和该目录 README。未支持组件继续按类计数，场景层级、变换、显式 mesh/MDF、嵌套 SCN 和灯光继续交给原有准备器与生成器。

荒野与鬼武者本批光源的公共字段比 DD2 少一项，已在精确布局中记录灯光索引偏移。荒野局部光还缺少 `InfluenceRadiusTail`，自定义衰减、锥角、IES及阴影字段再向前一项。PRAGMATA 不作这些偏移。强度、衰减、聚光锥角、方向光方向和投影贴图仍保留已有近似/未支持提示；这不等于已完成游戏效果对照。

荒野 `app.FoliageSetting` 的 `_MaterialValues` 是固定宽度内嵌结构数组；原 dump 的 `size=1` 不是实际元素大小。按 `app.FoliageBAB.VALUE / ad0cf490` 子字段计算为39字节、4字节对齐。修正前同CRC的场景会在后续数组或EOF失败；修正后全部18,264份顺序解码到准确EOF。没有通过扫描字符串恢复位置。

## 独立结构核对

使用 `scripts/survey_scene_profiles.py`，检查声明集合中的全部 SCN：类型/CRC、绝对文件对齐、数组边界、UTF16终止以及完整消费到EOF。完整通过与失败按文件计数；后面组件数量按源文件的实例记录计数，不是递归展开后的关卡数量；本表Mesh统计仅为via.render.Mesh，后文新增的1个Oni SpeedTreeV8实例单独记录。

| 游戏 | SCN文件通过 / 总数 | 失败 / 未执行 | 场景对象 | 文件夹 | Mesh实例 | 灯光实例 |
| --- | --- | --- | --- | --- | --- | --- |
| 荒野 | 18,264 / 18,264 | 0 / 0 | 191,353 | 23,852 | 51,555 | 70,644 |
| PRAGMATA | 5,430 / 5,430 | 0 / 0 | 83,446 | 12,021 | 40,141 | 12,531 |
| 鬼武者 | 14,251 / 14,251 | 0 / 0 | 265,934 | 31,278 | 84,946 | 44,990 |

全部 37,945 / 37,945 文件通过独立结构检查，不代表其所有实例都有可执行的 UE 对应实现。源级未支持组件会保留诊断，未知的新CRC仍拒绝。

CHAIN2 独立表布局核对：

| 游戏 / 版本 | 文件 | 设置 | 原始组 | 节点 | 碰撞体 | Links | 缺设置引用 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 荒野 / 13 | 1,344 | 3,893 | 14,284 | 46,636 | 1,705 | 2,047 | 15文件中的29组 |
| PRAGMATA / 15 | 14 | 21 | 147 | 446 | 11 | 0 | 0 |
| 鬼武者 / 17 | 443 | 1,259 | 4,516 | 18,087 | 1,428 | 890 | 1文件中的1组 |

另有荒野1文件中的1个空组、鬼武者2文件中的2个空组（0节点），同样保留诊断并跳过；PRAGMATA无空组。

这些缺设置引用真实存在于文件中，例如荒野 `ch02_059_0112.chain2.13` 的末两组引用设置5，但设置表没有5；鬼武者 `ch115_00_20.chain2.17` 的第11组引用0，但表中只有6–11。沿用逐组跳过并报告的规则，不用默认设置替代。上表表示结构和引用核对，不表示全部骨架绑定成功。PRAGMATA另有13份 `chain.55`，保持已有读取入口；本次表只列新增/相关CHAIN2集合，不把它们混入分母。

## 原生验证与后续验收

`RE2UE.MultiGame.SceneChainOracle` 使用本机 `work/scene-chain-oracle.json` 的42个固定真实样本（30链、12小型/大型SCN），独立比较链设置ID/重力、终止骨hash、逐节点hash以及场景对象/Mesh/灯光数量，并分别检查未知链版本、未知场景CRC被拒绝。测试不是根据被测 C++ 的输出反写期望值。主任务在实际 G004 / UE 5.8 Editor 编译后执行，02:34:35 日志记录 `RE2UE.MultiGame.SceneChainOracle` Success：42 / 42 样本通过。初次测试暴露 oracle 将一个零节点链组误计为有效组；依据原文件 nodeCount=0 修正期望后重跑通过，产品读者继续保留空链诊断。此测试包括原生读取和边界拒绝，不包含关卡导入或链模拟。

当前已完成全部 SCN/CHAIN2 原生读取、三游戏六份小/复杂场景实导和独立重载，以及三份链 PA/ABP 保存、实际摆动与独立重载。三游戏各四灯型的真实RHI开关贡献已全部验收，9份新增灯光地图与SpeedTree的独立重载也已通过；全库 Validate、旧DD2回归和场景实际画面等仍须核对，B10–B12 不整体关闭。后文保留各次运行范围与结果。

代表小场景和复杂场景已列在本机 `work/*-scene-survey.json`。荒野复杂候选 `gamedesign/stage/st103/light/light.scn.21` 有741个源灯光，PRAGMATA `environment/scene/stage/st12/st12_900/st12_900_static_edit.scn.21` 有4,800对象/4,474 Mesh，鬼武者 `gamedesign/environment/stage/stage217/area/area217_000/sm/sm.scn.21` 有3,837对象/1,899 Mesh/76灯光；是否作为最终实导入口，应结合递归依赖和真实库绑定核对。

更新插件后重启 Editor 重新加载固定schema。旧关卡/PA/ABP需要在原入口使用 Override 重建，或使用新的导入目录；Reload只更新库界面，不改已经生成的资产。不自动替换角色既有后处理蓝图。源游戏数据无需为本次读者修正而改写。

## 代表样本与运行准备

本机 `work/scene-import-selection.json` 固定每游戏一份含模型/灯光小场景及一份复杂场景，另选荒野递归灯光入口，全部已确认 SCN/MESH/MDF 资源引用存在于提取集合。荒野复杂场景选择 `st105/_export/scene/drawgrid_00_64_p00_n01_p00.scn`，含2,059节点、1,256模型和72灯光，避免仅用灯光集合代表复杂几何。`work/scene-light-source-values.json` 独立记录各入口源灯光字段，作为原生属性对照，未从UE输出反写期望。

`work/chain-import-selection.json` 固定荒野 `ch04_000_0050`、鬼武者 `ch115_00_05`、PRAGMATA `ch0900_00` 的源mesh/chain对。按实际源骨名的UTF16 Murmur3哈希、唯一终止骨、完整祖先路径和组间所有权核对，分别可绑定10组/20模拟骨、2组/14模拟骨、1组/7模拟骨；完整骨名、锚点和文件SHA-256见 `work/chain-mesh-binding-evidence.json`。源骨架匹配不证明UE已导入或物理已运行。

`scripts/scene_acceptance.py` 通过真实库任务入口导入，打开已保存场景记录原生节点、层级、变换、模型材质和灯光属性，供独立进程重载比较。`scripts/chain_acceptance.py` 调用真实链导入并生成运行/重载清单。已有 `RE2UE.Chain.Runtime.RealPostProcess` / `RE2UE.ChainReload.Real` 允许用 `RE2UE_CHAIN_ACCEPTANCE_DIRECTORY` 选择单独证据目录，旧DD2默认目录保留。两脚本已通过Python语法检查；scene_acceptance 的实导/快照调用已在三份 small 场景执行成功（见后文），chain_acceptance 的导入调用已执行，运行夹具曾在 PhysicsAsset 数组反射处失败，改用原生 CaptureFixture 后三份实际通过；具体数量与后续运行/重载状态见后文。

## 小场景实导与原生属性快照（2026-11-17）

主代理已通过普通库导入入口完成三游戏 small SCN 实导，并使用 `scene_acceptance.snapshot_map` 成功打开已保存地图及导出原生属性。本代理读取快照与独立源字段对照：

| 游戏 | 原生地图 | 节点 / Mesh / 灯光 | 已核对灯值 |
| --- | --- | --- | --- |
| MHW | `/Game/RE2UE/ThreeGameAcceptance/MHWILDS/Scenes/small/L_drawmesh` | 2 / 1 / 2 | Point 1500 Unitless；Directional 2 |
| PRAGMATA | `/Game/RE2UE/ThreeGameAcceptance/PRAGMATA/Scenes/small/L_st40_300_light_probes` | 4 / 1 / 2 | Point 800 / 500 Lumens |
| OnimushaWOTS | `/Game/RE2UE/ThreeGameAcceptance/ONIMUSHA/Scenes/small/L_sub_00` | 9 / 1 / 1 | Point 7 Candelas；2m → UE 200cm |

快照保存在本机 `work/{MHW,PRAGMATA,OnimushaWOTS}-scene-small-before.json`。PRAG/Oni 灯组件可见；MHW 灯所属 `RE_Node_1` 是隐藏对象，场景构建器把对象/父层级隐藏传播给组件，因此灯组件最终不可见，不把它作为可见灯光效果证明。

MHW 初次实导报告两个 TEX 缺失；真实 PAK 核对证明 regular/streaming 四文件均存在于 `re_chunk_000.pak.sub_000.pak`、版本 241106027。正常场景依赖补提已从实际提取 UI 流程输出四文件，完整路径/SHA 见 `work/pak-actual/mhw-small-missing-textures-ui-output.json` 和 [PAK 报告](2026-11-17-three-game-pak.md)。后续补齐、重导和材料显示结果由主代理记录，本段不把首次缺贴图状态写成完整场景验收。

本节证明 small 实导、保存地图读取和原生属性；复杂入口与链实导结果见后文。递归入口、独立进程重载、真实RHI可见灯光和链运行仍按实际证据逐项关闭。

## 复杂入口与缺失依赖核对

主代理已完成三份复杂入口实导并成功保存快照 `work/*-scene-complex-before.json`：MHW 2,059 节点 / 1,256 Mesh / 72 灯光，PRAGMATA 4,800 / 4,474 / 0，Onimusha 3,837 / 1,899 / 76，全部与独立源计数一致。这里表示几何/节点/灯光结构发布，不表示所有材料输入已经齐备或真实画面验收完成。

MHW 任务 `CED84E5340371B84D2A64FA0CD80A9D0` 保留 406 条 MissingSource（257 个唯一 TEX）、65 条 SourcePath（5 个唯一系统 Null TEX 多版本）、199 条 DefaultMaterialSlot（106 个材质名）。只读核对全部 32 个当前 PAK：257 个明确请求 `.241106027` 的 TEX 全部存在；其 256 个 streaming 同伴也存在且本地缺失。共 513 文件 / 297,689,864 字节，独立参考已生成并复核 SHA，`work/pak-actual/mhw-complex-workflow.json` 可由正常原生提取测试写入单独 Saved 目录，再仅补本地不存在的文件。计划不含 SCN、MESH、MDF，不覆盖旧场景来源。

5 个系统 Null TEX 本地存在 143221013 和 241106027，而当前 PAK 仅有后者。这只证明当前包与本地混合集不同，不能推出旧场景的 MDF 必用后者，因此这些歧义明确排除在补提计划之外。完整证据见 `work/pak-actual/mhw-complex-missing-dependencies.json`；保留相应材料诊断，不静默选版本。

三游戏代表链的 PA/ABP 已由普通任务入口导入保存。Python 读取 `PhysicsAsset.skeletal_body_setups` 在 UE 5.8 反射失败，已移除该不可用调用，改由 `RE2UE.Chain.CaptureFixture` 直接读取原生数组并检查骨绑定/目标 Skeleton/ABP，再写入供独立重载比较的 body/constraint 数量。正确顺序为 `prepare_runtime_fixture` → CaptureFixture → Runtime.RealPostProcess → 独立进程 ChainReload.Real；新增 CaptureFixture 已于04:20:45 UTC在三份实际资产执行成功，详细数量见后文；运行测试只取清单首项，必须逐游戏单独执行。

## 本轮已落盘产物数量

三游戏各完成 1 个 small + 1 个 complex 代表地图，共 6 个已保存 World；六份原生快照合计 10,711 个场景节点、7,632 个 Mesh 组件、153 个灯光组件。这里统计组件实例，不等于唯一 Mesh 资产数量。三份源链各生成一份 PA 和一份 ABP，共 3 PhysicsAsset + 3 AnimBlueprint；CaptureFixture 已实际读取原生刚体/约束：MHW 26/20、Onimusha 16/14、PRAGMATA 11/7；这些包含锚点刚体，不等于源模拟节点数。

## 全库原生读取与缺失源补齐执行

已独立读取主代理保存的结果 JSON 并核对日志：03:00:24 UTC，`RE2UE.MultiGame.Readers` 对 SCN 37,945 / 37,945 通过（MHW 18,264、Oni 14,251、PRAG 5,430）；03:09:23 UTC，对 CHAIN2 1,801 / 1,801 通过（MHW 1,344、Oni 443、PRAG 14）。失败均为0。原生结果路径、SHA及日志行见[原生读取证据](evidence/2026-11-17-scene-chain-native.json)。文件可读不等于每个链组可绑定，前文真实空组/缺设置诊断仍保留。

04:09:58 UTC，MHW complex 的 513 项精确依赖通过 `RE2UE.Pak.RealGameWorkflow` 实际提取与参考字节核对；输出位于 `G004/Saved/RE2UE/Tests/RealPakWorkflow/4AA601224A9EEDC7E5160496F7F75FAE/MHW-Complex-MissingDependencies/Extracted`。获得主代理授权后，于 04:14:51–54 UTC 再次核对 SHA/大小及目标绝对路径，以 `xb` 独占创建补到 `F:/Reverse/REEngine/MHW`：新增 513 文件 / 297,689,864 字节，0 个已有文件被覆盖，写后 SHA 全部一致。实际记录 `work/pak-actual/mhw-complex-source-supplement.json`。仅补 TEX；原 SCN/MDF/MESH 和5个Null多版本都未修改。补齐后的场景重导与材料诊断变化仍待主代理实际结果。

## 原生链夹具与第一份运行证据

04:20:45 UTC，`RE2UE.Chain.CaptureFixture` 对 `work/chain-all/real-import-manifest.json` 的三份已保存资产实际通过：MHW 26刚体/20约束、Oni 16/14、PRAG 11/7，检查骨名绑定、Skeleton、ABP编译与刚体节点引用。完整日志 G004.log 25447–25449 行。

同次 `RE2UE.Chain.Runtime.RealPostProcess` 无跳过，但既有测试只使用 `fixtures[0]`，因此仅证明 MHW：120步，20模拟骨/6锚点；最大平移18.4663cm、旋转3.13320rad，锚点漂移0，骨段最大误差0.021003cm（限值1cm），静止对照平移0/旋转2.98e-8rad。完整姿势采样见 `work/chain-all/runtime-postprocess.json`。Automation排序使Runtime先于Capture，但Runtime直接读取资产，不依赖Capture补写的数量；本次确实运行，不能扩大为三份通过。已拆分 `work/chain-{MHW,OnimushaWOTS,PRAGMATA}/real-import-manifest.json`，供各游戏单独运行和独立Editor重载。

补图后的 MHW small/complex Override脚本与全库Validate准备位于本机 `work/ue_validation_acceptance.py`，尚未执行。候选库由实际安装包派生，只向MHW追加259个已核SHA的regular TEX（complex257+small2），streaming保留为伴随文件，三库白名单只追加stmesh，现有行和其他ZIP成员保留；应用前再次校验源包SHA并备份，避免覆盖期间用户编辑。Validate按实际catalog全部11种支持类型分批、强制Recheck，计划分母为MHW60,526、Oni49,708、PRAG45,356，含全部508个stmesh；支持范围外的类型与streaming另计排除，不伪装为通过。真实执行结果待补。

PRAGMATA另13份 `chain.55` 已在04:20:45 UTC通过 `RE2UE.MultiGame.Readers`，独立结果 `work/pragmata-chain55.json.results.json` 为13/13、失败0；这补足旧CHAIN集合的原生读取，不扩展链模拟分母。

## 零重力链运行诊断与受控刺激

Onimusha `ch115_00_05.chain2.17` 于04:26:25 UTC静止夹具运行失败：14模拟骨最大平移0.000064cm/旋转0.000002rad，没有达到既有运动阈值；2锚点漂移0、骨段误差约0.000002cm。原失败结果保留为 `work/chain-OnimushaWOTS/runtime-postprocess-static-failed.json`。独立源二进制核对证明两组均引用设置1，其重力为(0,0,0)；表内设置0的-9.8和设置2的-40没有被两组使用。14节点重力系数全为1，活动角限制10°–90°，不是全部锁死。源证据 `work/oni-chain-zero-gravity-evidence.json`。生成器按源关闭重力，并给ABP明确零重力；完全静止输入没有引起摆动是合理结果，不能通过改变源重力或降低阈值掩盖。

Runtime测试已新增显式fixture字段 `translate_component`，Oni单独清单开启：实验/对照组件同样沿5cm半径XY圆移动60帧，再静止60帧；继续在component space测骨骼变化，排除共同世界位移。原运动阈值、对照静止阈值、1cm锚点与骨段误差阈值保持不变；不修改PA/ABP资产。报告新增实际重力开关、ABP重力、刺激路径与采样位置。此测试修正已于06:22:36 UTC由主代理编译后实际执行通过，详见下段量化结果。

PRAGMATA于06:06:55 UTC已单独Runtime通过：7模拟骨最大平移1.443623cm/旋转0.0620184rad，4锚点漂移0，骨段误差0.000019015cm，静止对照平移0。证据 `work/chain-PRAGMATA/runtime-postprocess.json`；后续三份独立Editor重载结果见下一段。

06:22:36 UTC，新Editor进程PID101004实际Oni受控Runtime通过：14模拟骨重力启用数0，PA重力metadata与ABP override均为零；最大component-space平移44.689056cm/旋转3.131958rad，静止对照平移0/旋转4.21e-8rad，2锚点漂移0，14骨段最大长度误差0.042309cm，均通过原阈值。同进程 `RE2UE.ChainReload.Real` 对Oni清单通过，确认保存前后原生数量、源元数据、骨绑定、ABP和网格原指派。报告 `work/chain-OnimushaWOTS/runtime-postprocess.json` 包含实际刺激、重力和五帧姿势；[三游戏运行证据](evidence/2026-11-17-three-game-chain-runtime.json)保留路径/SHA/量化结果。MHW/PRAG已有各自运行证据；后续约06:28 UTC以chain-all三份清单再次执行独立Editor重载，`work/chain-all/real-reload.json`明确记录reloaded_fixtures=3，三游戏保存/独立重载现均实际通过。

同进程增量库应用已实际成功，保留安装包备份与源SHA校验；Browser Reload与全库Validate尚待执行。六场景独立重载及真实灯光开关捕获调用位于 `work/ue_scene_checks.py`；六场景重载已实际完成，灯光捕获按后文逐项记录。

## SCN 中的真实 SpeedTree 组件

按SCN21资源表偏移逐条读取全部37,945文件，MHW18,264与PRAG5,430中没有stmesh资源，Oni14,251中仅1份包含：`gamedesign/system/environment/stage/stage100/area/area100_102/grid/drawgrid/x14z31/subscene/sub_01.scn.21`。再次以精确schema顺序解码，RSZ实例81为`via.speedtree.SpeedTreeV8`（type24b89299、CRC45b472cd），字段13明确引用`art/model/stagemodel/sm12/sm12_0021/sm12_0021_00.stmesh`、字段14明确引用同stem`_a.mdf2`。不是在文件中搜索字符串猜关联。

新增读取只针对该已观察type+CRC，使用Enabled和DrawDefault保留可见性，沿用普通STMESH/MDF场景准备与生成入口。风、公告板朝向、LOD过渡及组件材质覆盖保留明确近似诊断；其他未知CRC继续拒绝，未支持组件继续计数。固定Oracle扩为43样本，其中新场景独立预期25节点（23对象+2folder）、7Mesh（6普通+1STMESH）、0灯，并检查精确资源路径及未知SpeedTree CRC拒绝。新分支已在fullbuild5后PID102172于07:29:54.589 UTC通过43样本原生Oracle，包含该源路径/MDF与未知SpeedTree CRC拒绝；实际SCN导入也已于PID102172完成，见下一段；不能以独立STMESH Pipeline替代。完整独立调查 `work/scene-stmesh-candidates.json`，实导清单 `work/scene-stmesh-import-selection.json`。

实际任务 `3C1C731444652D9C3441F686926A810B` 为Completed/Imported1，保存地图 `/Game/RE2UE/ThreeGameAcceptance/ONIMUSHA/Scenes/SpeedTree/L_sub_01`，再打开快照为25节点/7Mesh/0灯，含唯一 `SM_sm12_0021_00` 组件及源MDF生成的三个材质槽引用。任务保留SpeedTree静态近似和未支持组件诊断，无MissingSource或DefaultMaterialSlot。来源、快照SHA、实际材质与诊断计数见[SpeedTree场景证据](evidence/2026-11-17-scene-speedtree.json)。这是新增第7份World；它的独立进程重载与树木基础色RHI捕获均已完成，见后文，不并入此前六份重载分母。

## 六份场景独立进程重载

三游戏small/complex共6份已保存地图，全部在新Editor PID104388使用 `reload_scene` 打开并重新采样，对比原导入PID59604的before快照，结果均为 `identical=true`。比较包括节点标签、父层级、变换、隐藏状态、Mesh与材质引用、灯光组件类/强度/色温/颜色/单位/范围/锥角等已采集字段；共10,711节点、7,632 Mesh组件、153灯光组件。6份原before基线未覆盖，完整路径/SHA与PID记录见[六场景重载证据](evidence/2026-11-17-six-scene-reload.json)。MHW这次仍是补图Override之前的场景状态，证明旧已保存产物可以重载，不把源文件已补齐当成材质已经更新。

## 三游戏十二组真实RHI灯光开关

三游戏各Point、Spot、Directional、ProjectionSpot，共12组实际导入组件均已在真实RHI执行开/关捕获并逐张目测。测试保留源组件强度、颜色、单位、变换和范围，使用瞬态白球、固定曝光与仅直接照明的SceneCapture隔离贡献，捕获后恢复全部灯可见性并销毁瞬态对象；主任务每组确认dirty_maps=[]，未保存探针改动。PRAG Point使用PID104388，其余11组使用PID102172。

Point选自已验证small/complex地图；其余9组从精确schema解码的源场景选定可见灯。普通Spot与ProjectionSpot最终均为UE SpotLightComponent，不能仅按原生类选择。独立再次解码12份候选源到准确EOF，确认每个被选对象只有一灯；将source type、RE_Node对象和Light_0逐一核对。已执行的9组非Point全部匹配正确；后续脚本直接按该精确对象/组件定位并要求唯一，不再跨灯型按强度选择。

所有off图RGB均值约0.09454、接近全黑；on图显示明确受光球。鬼武者Point为暖黄、Spot偏淡粉、ProjectionSpot为较暗灰球。部分较强源灯使中心剪白，因此这些结果证明实际照明贡献，不声称强度、衰减、锥形或投影纹理与原游戏等价；ProjectionSpot仍是明确的普通聚光近似。

| 游戏 | 源灯型 | 开启RGB均值 | 通道变化超过2的像素 |
| --- | --- | ---: | ---: |
| MHW | Point | 41.86105 | 43,671 |
| MHW | Spot | 77.12425 | 80,132 |
| MHW | Directional | 71.13568 | 73,935 |
| MHW | ProjectionSpot | 41.97758 | 43,753 |
| OnimushaWOTS | Point | 32.99464 | 43,612 |
| OnimushaWOTS | Spot | 42.21382 | 45,025 |
| OnimushaWOTS | Directional | 30.50303 | 31,849 |
| OnimushaWOTS | ProjectionSpot | 23.70398 | 43,042 |
| PRAGMATA | Point | 40.09801 | 43,689 |
| PRAGMATA | Spot | 72.53929 | 75,614 |
| PRAGMATA | Directional | 32.46093 | 33,914 |
| PRAGMATA | ProjectionSpot | 40.23314 | 41,969 |

每图512×512。完整PNG路径/SHA、原生组件参数、源类型/对象匹配及目测记录见[灯光捕获证据](evidence/2026-11-17-scene-light-toggles.json)。捕获辅助代码使用公开 `show_only_actor_components`，曾尝试直接写show_only_actors触发EditInstanceOnly错误，失败夹具清理后才执行有效捕获；不将失败尝试计入12组。

9份非Point新灯地图均已导入保存并生成原生属性基线，合计558节点/33Mesh/399灯，包含递归展开结果；[九份灯光地图证据](evidence/2026-11-17-nine-light-scenes.json)记录逐地图计数和SHA。它们随后已在PID105096独立重载并逐个精确比较一致，记录见后文；与此前六份代表地图分开保留分母。

加上独立SpeedTree场景1份及新灯光场景9份，本轮已采样地图合计16个World、11,294节点、7,672Mesh组件、552灯光组件；这是各地图组件实例之和，不是唯一资产或源文件数量。六份代表地图与新增十份地图分别在独立进程核对通过，合计16份，保留两批原始基线和PID。

额外将9组已选择光源的独立源数值与原生地图属性逐项核对：9/9类型、可见性、强度、sRGB量化颜色、色温和阴影一致；6/6聚光/投影近似的单位、米到厘米范围/半径、已声明的内外锥角映射一致。颜色允许1个8位量化级；不据此推断原游戏亮度等价。[原生属性对照](evidence/2026-11-17-nine-light-properties.json)保留源SHA、源值、原生值与每项判断。

## SpeedTree基础色渲染核对

实际SceneCapture在PID102172以 `SCS_BASE_COLOR` 输出已导入 `RE_Node_20` 的STMESH及三个原材质槽，1024×1024图片可见绿色叶片、枝干和裁剪后的树冠轮廓；仅隔离显示该真实树对象，没有替换成测试网格或默认材质。相机来自独立REasy LOD0包围盒及已保存Actor变换；原生组件包围盒中心与独立计算相差小于0.00001cm，实际相机位置/朝向也已记录。图片、元数据SHA和目测意见追加到[SpeedTree证据](evidence/2026-11-17-scene-speedtree.json)。清理返回dirty_maps=[]，未保存瞬态捕获对象。

第一次黑图由脚本将 `[pitch,yaw,roll]` 作为位置参数传给Python `Rotator(roll,pitch,yaw)` 引起了错误朝向；改用明确命名参数并记录实际旋转。原失败图保留且不计通过，不能从那次黑图断言是关闭Lighting造成。修正后的捕获明确使用GBuffer基础色输出，证明几何与材质有可见渲染结果，不冒称Unlit视口、完整Lit场景、浏览器界面或原游戏效果验收。树木随后已在PID105096完成独立进程重载，精确快照比较一致。

## 新增十份地图独立重载

PID105096加载原PID102172保存的9份新灯光地图及SpeedTree地图，10/10的before与after JSON逐文件完全相等，合计583节点/40Mesh/399灯。比较仍包括原生层级、变换、隐藏状态、模型和材质引用、灯光类型和采集参数；没有重写before。逐图文件SHA和两个PID追加到[九灯光场景证据](evidence/2026-11-17-nine-light-scenes.json)及[SpeedTree证据](evidence/2026-11-17-scene-speedtree.json)。这补足本轮16份已采样场景的独立重载，不扩展为完整原游戏画面还原。

## MHW 补齐依赖后的后续重导

2026-11-18，[复杂场景依赖重导专项](2026-11-18-mhw-dependency-reimport.md)补齐此前待验结果：独立验收库加入26份基础TEX后，实际任务输出610→637、诊断329→167，199MI/19MR实际RHI通过；2059节点/1256Mesh/72灯在保存PID118924→新PID126500完整快照一致。五Null歧义与六系统旧版本隔离分别记录，原混合库和旧快照保留；剩余材质/组件近似与全景游戏视觉边界未解除。此前六场景重载仍是其当时保存状态，不改写为本轮材质结果。


## 2026-11-18 无可模拟主链的 19 项来源核对

固定全库失败集合中的19个`NoChainGroups`已独立核对头部、表跨度、逐组node count，并按当前PAK优先级核对完整源字节：**19/19与当前胜出条目一致**。证据含原key、版本、计数、偏移、源/PAK SHA256与胜出包：[独立证据](evidence/2026-11-18-empty-chain-sources.json)。这次只读核对不改写原失败结果；它没有修复导入、没有新增支持能力，标准仍为R17。

| 游戏 | 文件 | 无主链组 | 有组但零节点 | 与当前PAK一致 |
| --- | ---: | ---: | ---: | ---: |
| Wilds / chain2.13 | 8 | 8 | 0 | 8 |
| 鬼武者 / chain2.17 | 11 | 9 | 2 | 11 |

这17个零主链组容器不是一律空文件：Wilds全部仍有设置表，其中1个有风；鬼武者`ch031_00_01/02`各有2个碰撞记录和3个link，`ch033_00_40_event_00`有13个碰撞记录，`ch106_10_41`有2个碰撞记录和2个风记录。当前骨骼链构建器无法由这些数据产生受测主链模拟，不猜测外部骨链、不建立默认骨骼或空PA/ABP，也不把碰撞/link语义称为已完成。

鬼武者另外两个VFX来源`19_em504_700_chain2`、`19_em510_010_chain2`均有1组，group位于0x150、nodeCount=0、settingId=0、terminalHash=2180083513；nodeOffset=0x1c0不能代替节点数量来推断存在骨链。它们保留`empty node chain`诊断和NoChainGroups失败。正常非空链的既有实导、运行与重载分母不变；仅靠这个来源调查不能将19项改计为Validated或完整物理支持。
