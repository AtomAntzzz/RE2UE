# 三款游戏动画格式调查与适配（进行中）

按[交付标准 R2](../re-engine-games/delivery-standard.md) 的 B07–B09 调查。游戏集合为本机 `MHW`、`OnimushaWOTS`、`PRAGMATA` 的 `natives/stm`，Steam build 未在该集合记录。源文件只读。本报告只记录动画领域，完整游戏接入及 B01–B13 结果由对应游戏支持页汇总。当前仍为阶段工作，**结构读取不能代替绑定、保存重载和实际播放**。

## 字节证据

原始 MOTLIST 槽位扫描未使用 RE2UE C++：分别读取版本、槽数、指针、内部 magic/version。MHW 的槽数位于 `0x30`；Onimusha 与 PRAGMATA 位于 `0x38`。动作头、12 字节骨轨道、20 字节通道描述符与 80 字节骨记录已经逐字节核对；版本组合固定为 992/932、1036/973、1057/993，不接受任意新版本。

| 集合 | MOTLIST | 总槽 | 内嵌 MOT | 动作树 | 外部 MOT 引用 | 空槽 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| MHW | 5,207 | 86,900 | 64,392（MOT932） | 5,247（MTRE21 5,202；MTRE28 45） | 8,524 | 8,737 |
| OnimushaWOTS | 3,541 | 43,007 | 32,012（MOT973） | 591（MTRE21） | 394 | 10,010 |
| PRAGMATA | 1,239 | 19,139 | 17,504（MOT993） | 214（MTRE22） | 0 | 1,421 |

重复动作指针仍按槽计数。内嵌 MOT 数包含零轨道动作，不能直接当作可播放数量。完整扫描的原字节结构边界错误为 0；这并非所有曲线或骨架语义通过。

外部引用由 ID 记录 `+20` 的 `RefPath` 位（`0x800`）明确标记，载荷是 `uint32 referenceType=1` 后接 UTF16 `.mot` 路径。源目录确实有 MHW `.mot.932` 5,642 份、Onimusha `.mot.973` 1,611 份。读取器保存槽/动作 ID/原始 flags/引用类型/路径，路径经过统一安全校验；操作层按源库精确版本解析依赖。不得靠扫描文件中的字符串、换用目标骨架默认姿势或猜根目录完成解析。

## 独立对照与原生首轮结果

独立参考来自本机 Noesis 纯 Python 动画解码器及 REE-Lib 布局资料，未调用 RE2UE C++ 来生成预期值。真实 24 份列表覆盖 112 种“游戏/通道/完整 flags”组合，冻结每种首/中/末关键帧的时间和数值；`RE2UE.ThreeGameMotion.Numeric` 已由集中测试通过。该集合不是整个压缩编码全集，额外编码仍需独立数值证据。

独立动作树读取器对上述全部 6,052 树槽解析成功；MTRE21、22、28 的 88 字节头、48 字节节点、40 字节连接、参数、标签、索引和动作映射逐字段读取。专有 C++ `Trees` 回归用于比较冻结 JSON 的全部字段，不能把节点可读说成求值/混合规则已执行。

2026-11-17 02:41:02 集中 Editor 新进程的 C++ 全量读取：9,987 份 MOTLIST 均可读，以下计数保持槽级分类；外部引用此处尚未做 Operations 依赖加载，不能与内嵌曲线合并计算。

| 游戏 | 带源骨表曲线 | 未绑定曲线 | 空动作 | 空槽 | 已读树 | 外部引用 | 槽诊断 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| MHW | 58,699 | 5,418 | 269 | 8,737 | 5,247 | 8,524 | 6 |
| OnimushaWOTS | 27,829 | 4,130 | 50 | 10,010 | 591 | 394 | 3 |
| PRAGMATA | 15,809 | 1,687 | 5 | 1,421 | 214 | 0 | 3 |

“带源骨表”仅表示曲线有对应源骨表，不证明任意目标骨架可绑定。上表由 03:10 全库结果与 06:24:36 对 136 个受大小写影响文件的复扫按完整源路径合并，9,987 个 MOTLIST 共 149,046 槽逐项相加一致。136 文件复扫均可读、0 未分类；修复后鬼新增 1,221 条带源骨表曲线、减少 1,085 条未绑定曲线及 136 条失败。仍有 12 槽被明确诊断：MHW 6 槽骨名/hash 相同但层级或默认变换不同；Onimusha 2 槽重复骨身份但变换不同、1 槽重复通道身份；PRAGMATA 3 槽重复通道身份。冲突仍拒绝，没有放松骨架约束。未绑定曲线保留全部源键，不能算目标可播放动画。

已按独立字节证据处理非零时长零轨道动作、非递减重复时间索引、末帧后的单帧插值键及 Onimusha `0x76000` YZ28 编码。后者新增真实 337 键独立数值比较：7 字节大端字段中低 28 位 Y、高 28 位 Z，5 个系数；并非套用普通 XYZ 量化。2026-11-17 02:34:36 集中测试 `Numeric`、`Trees`、`Metadata`、`External` 均通过。外部 MOT 用真实 MOT932 检验可绑定，并在源字节副本中移除骨描述符测试未绑定、在 loader 中模拟缺依赖，三种结果均保留来源身份与明确诊断。

## MOTBANK 元数据

本轮 JMAP 盘点：MHW 86 个版本 26，Onimusha 35 个版本 28，PRAGMATA 37 个版本 28；UVAR3 分别为 12、5、30 个。全部 205 文件的 C++ 输出已与独立 Python JSON 逐字段比较通过。PRAGMATA `ch01000.uvar.3` 的 name hash/name index 两指针均为零，是合法缺省；GUID 索引仍完整保留。不得把零偏移当作表头读取。

**JMAP26 的真实 Wilds 布局与本机 REE-Lib 旧参考不一致。** 实际 maskGroupCount 在 `0x5c`、attributes 在 `0x58`、IK count 在 `0x5e`，头长 112 字节；对称映射每项 3 字节，唯一非空 IK 样本含 12 字节记录。header `+40/+64/+80` 的未解释扩展按声明边界完整保留原字节，JSON 明示 `decoded:false`，有扩展时 `fully_decoded:false`。这些区块尚未还原语义，不称 JMAP26 完整运行时支持。JMAP28/29、UVAR 的表达式保存同样不等于原规则已执行。

## 状态图与角色

PRAGMATA 有 74 份 MOTFSM2.45。所有真实 RSZ 实例中 62 种 type+CRC 均与本地 `rszpragmata.json` 精确匹配，已单独生成 `Config/RSZ/PragmataMotfsm.json`；不关闭 CRC 校验，也不全量打包无关类型。独立进程重启后全量为 71/74 可读；余 3 个确认为 UVAR 表达式参数 type 6（UInt32），真实值包含 Count=4、CallbackID=3252012763 和 CallbackID=1。已按 REE-Lib 枚举及实际字节新增读取，并把这 3 个嵌入 UVAR 加入独立对照（合计 208，Python 全读），208 文件 C++ `Metadata` 已集中通过；随后全量 PRAGMATA MOTFSM2 为 74/74 可读。

完整目录盘点还找到 MHW 3,512 份 `fsmv2.41` 和 109 份 `tmlfsm2`，Onimusha 1,539 份 `fsmv2.42` 和 67 份 `tmlfsm2`。FSMV2 以原始 `BHVT` 起始，版本 41 的节表从 `+8` 开始，42 从 `+12` 开始；并非有 MOTFSM 外壳。已新增显式版本读取入口 `ReadFsmv2`，复用 BHVT 字段解码并保留实际格式/version；为 MHW 1,151 种、Onimusha 252 种真实 type+CRC 打包精确 schema，来源历史与 SHA 见配套 provenance。Operations、资产生成、浏览器图标与库默认白名单均纳入 FSMV2，原图仅保存源数据。首轮 C++ Onimusha 为 1,539/1,539 可读，MHW 216/3,512；其余 3,296 都是历史 dump 把 action ID 叫 `v1_ID`。独立遍历确认 34,935 action 对象使用 `v0_Enabled/v1_ID`，另 3 个使用 `Enabled/ID`。已在 FSMV2.41 图身份索引处支持该明确字段名，保留原 JSON 名称，2026-11-17 03:47:21 UTC 新进程全量复验 MHW 3,512/3,512、Onimusha 1,539/1,539 均可读，0 error；这仅证明源状态图结构/实例读取。不能将“没有 motfsm2 后缀”写成 B09 不适用，也不能把 NPC/事件状态图当成玩家移动图。

已定位真实主角动作候选：MHW `motion/player/common/plc_basemove/plc_basemove.motlist.992`；Onimusha `motion/player/.../plc_basemove.motlist.1036`；PRAGMATA `character/animation/ch/ch00/ch0000/motlist/ch0000_general.motlist.1057` 及 `general2`。名称仅是定位线索，动作 ID、骨架父链和移动用途须进一步核对。PRAGMATA 的近似 UE 角色产物已实际生成，实际输入运动、Runtime/Render 自动化及独立进程重载已执行，近似和具体范围见后文；另两款仍在动作与骨架核对。三游戏 B09 尚未完成。

## 显式源骨载体与主角动作

2026-11-17 03:34:23 UTC，`Carriers` 和追加大小写骨名的 `Numeric` 集中通过。136 个 Onimusha 旧槽错误中已确认存在 `L_kimono_sodeD_CH_00` 与 `L_kimono_soded_ch_00` 等真实不同源骨/hash；读取器改为区分大小写并保留两条身份。UE `FName` 目标查找仍会报告碰撞，不能将这项源读取修复当成目标骨架问题已解决；06:24:36 受影响 136 文件已全部复扫通过，准确逐槽合并统计见上表；未把源身份修复提升成目标大小写碰撞已解决。

`BindMotionSourceRig` 只接受明确提供的源 MOTLIST 骨表。动作自身列表的 slot 0 保留本列表已有默认姿势；缺失 hash 及父链由指定另一源列表补全。候选源的名字、父链或缺失骨默认姿势不一致时拒绝，失败不改输入，所有曲线时间和值保持不变。`SourceRigCarriers` 保存源文件与 slot 身份；Prepare 逐文件记录依赖与 size/time stamp。**目标 Skeletal Mesh/Skeleton 的参考姿势不参与源骨架补齐**。

- Onimusha `plc_basemove` 的 Walk 5/Start 6/Stop 10 缺 Attach、武器附件等 13–14 个源骨身份；明确载体为同玩家 `plc_baseblend.motlist.1036`，两者声明同一 `Motion/Player/Data/PlJointMap_ExJnt.jmap`。真实 USER3 `playerbasicwalkstartmotiondata` 的 SetID 经 `plc_basemove_mex` 映射到 6/7；RunStart 到 16/17，DashStart 到 26/27。
- PRAGMATA `ch0000_general` 的主角动作缺 ToeGimic/Toe_Extra 身份，`ch0000_wp0000h` 缺 ToeGimic/Battery_body；明确载体为 `ch0000_damage.motlist.1057`。这些缺骨曲线全部提供 T/R，多数也提供 S；未提供的 S 保持实际源骨表的 1，不取目标姿势。
- 独立 oracle 冻结鬼 3 个、PRAGMATA 19 个真实动作的缺失 hash/name/parent；C++ 比较全部曲线键不变，并测试无载体和冲突默认姿势必须拒绝。

PRAGMATA 主角 profile 已实现准备和导入路由。03:40:56 UTC 专用 `PlayerProfile` 测试通过（25 个角色、3 个真实源文件 stamp）；任务 `4DC7F2434E2709CB9A4AF883C3672007` 已完成真实导入，生成 22 份去重动作、2 个混合空间、动画蓝图、角色蓝图及源库数据资产。主角色为 `/Game/RE2UE/ThreeGameAcceptance/PRAGMATA/Player/LOC_ch0000_emp/BP_LocomotionCharacter`，04:07:31 UTC 真实运动自动化已通过，见后文；Runtime/Render 自动化于 04:09:54 UTC 通过，06:22:37 UTC 正常新 Editor 进程 Reload 通过；诊断材质姿态渲染不代表源材质还原。入口是 `character/animation/ch/ch00/ch0000/motbank/ch0000_emp.motbank`。选择目标 Skeletal Mesh 后生成可编辑 UE 移动图；普通 bank 仅选择 Skeleton 时仍按原动作导入。25 个角色来自真实命名动作：normal Idle100、Walk320、Run420、Dash520、Start300、Stop340、TurnL124/R121、Jump180/Fall181/Land183；持械 Idle170、方向 Walk430/436/442/448 与 Jog630/636/642/648。方向下身使用 wp0000H 的实际方向姿态、weapon dash/start/stop 共享 normal，是明确 UE 近似，不声称还原游戏代码、伙伴或武器系统。源资产采用 `UREMotionLibrarySource` 保存真实 bank 数据与 profile 来源，不伪装成原游戏 FSM。

独立源骨父链预比：PRAGMATA playergame 229 骨，general 原表 120 骨仅缺 Ground_Root，wp0000h 原表 123 骨缺四个 Virtual 骨和 Ground_Root，共有骨父链全部一致；新增载体骨仍需实际 UE 检查。鬼候选 body317 与 basemove252 共有骨父链一致、缺71个配件分支；这些省略必须在导入报告中明确。MHW 现有 face393 只覆盖23/197体动作骨，不能当完整主角 body。默认动作姿势和网格中性姿势的平移差异单独记录，不把它们误判成层级冲突。

## 可重复验证入口

- `RE2UE.ThreeGameMotion.Numeric`：环境 `RE2UE_TEST_MOTION_ORACLE` 指向独立数值 JSON。
- `RE2UE.ThreeGameMotion.Survey`：`RE2UE_TEST_MOTION_MANIFEST` 指向显式源文件集合。逐文件保存成功/失败，MOTLIST 逐槽记录全部分类；测试运行成功不等于结果中所有条目通过。
- `RE2UE.ThreeGameMotion.Trees`：`RE2UE_TEST_MOTION_TREE_ORACLE` 指向独立树 JSON。
- `RE2UE.ThreeGameMotion.Metadata`：`RE2UE_TEST_MOTION_METADATA_ORACLE` 指向独立 UVAR/JMAP JSON，支持显式嵌入头偏移。
- `RE2UE.ThreeGameMotion.Carriers`：`RE2UE_TEST_MOTION_CARRIERS` 指向显式源载体独立 oracle。
- `RE2UE.ThreeGameMotion.PlayerProfile`：`RE2UE_TEST_PLAYER_ROOT` 为明确 PRAGMATA 源根，检查角色表和依赖 stamp。
- `RE2UE.ThreeGameMotion.External`：`RE2UE_TEST_EXTERNAL_MOTION` 指向真实 `.mot.932`。

机器证据在本次 Codex 工作目录 `work/motion-*.json`；仅本地证据，不作为项目已提交产物。主代理集中编译、Editor、实际导入与提交，子任务未操作 Editor、未独立构建或提交。旧资产需 Override 或新目录重建才能取得新增源数据；Reload 不能更新已生成 UE 资产。

## 本轮实际角色验证准备

沿用 `RE2UE.MotionFSMMovement.Real`，新增 `RE2UE_TEST_LOCOMOTION_MANIFEST` 指定本次产物，避免覆盖 DD2 历史证据。该测试通过生成 BP 的按键绑定驱动原生 CharacterMovement，真实地面碰撞、重力、W/A/Ctrl/Shift/Space/Q；开始后不写速度、移动模式或角色位置。新增逐帧记录 Idle/Move/Jump/Fall/Land、有限骨姿态和姿态变化帧数。结果写入 manifest 所在目录的 `movement-manifest.json`。04:07:31 UTC 集中测试通过：前移 492.122 cm、跳高 127.531 cm；Ctrl/常规/Shift 实际速度 150/350/600 cm/s，斜移限速 350；方向左 -90°、后 180°、右 90°；落地恢复 Z=92.150 cm。观察到 Idle/Start/Move/Stop/Jump/Fall/Land，1,169 帧有骨姿态变化，全部姿态有限。该结果不包含 viewport 键盘输入或渲染证明。

`RE2UE.MotionFSMRuntime.Real` 与 `RE2UE.MotionFSMRender.Real` 同样可读取该 manifest，前者是主动给定速度/移动模式的受控状态图测试，后者使用诊断材质捕捉动画姿态；两者不能代替真实输入运动或源材质画面验收。已增加 `PlayerLocomotionSnapshot.Real`，记录实际27资产、22动作键数/轨道数和完整源 bank JSON SHA1；`MotionFSMReload.Real` 增加真实 bank 类分支，检查25角色、22来源动作、完整源JSON散列及已有图/动作断言。04:20:45 UTC `PlayerLocomotionSnapshot.Real` 已通过，确认实际 27 资产、22 动作与 25 角色的完整源 bank 快照。06:22:37 UTC 已在正常启动的新 Editor 进程运行 `MotionFSMReload.Real` 并通过，完成原快照的源 JSON、角色映射、动作与图数据重载对照。

鬼武者已得到真实 USER SetID 到 basemove 6/16/26 的起步对应，独立根位移分别支持 Walk5、Run15、Dash25 约 1.52/4.50/5.73 m/s。Jump/Fall/Land 的数字 ID 尚无明确源语义映射；分析姿态中有悬挂和攀爬动作，不能因为带上下位移就标作通用跳跃。

MHW 新候选 `art/model/character/ch02/002/200/1/ch02_002_2001.mesh.241111606` 的有界源骨表含 120 骨，匹配 basemove 默认源表 197 骨中的 106，共有骨父链差异为 0；缺失 91 主要为 HJ 修正、眼、武器与 IK 分支。比 face 候选覆盖更多身体骨，已实际导入 `/Game/RE2UE/ThreeGameAcceptance/MHWILDS/Surfaces/Sample2/SK_ch02_002_2001`；06:24:35 UTC 实际候选 RHI 显示它只有双手几何，不能据此检查全身动作；120 骨也不代表完整身体。已改查有躯干、手臂、双腿和鞋的真实角色身体，尚待实导。


## 鬼武者与 MHW 方向动作及候选画面验证

鬼武者的方向动作已有源资源关联：`playerstrafemotionexparam.user.3` 的 `_MotionGrpID` 对应 `plw_tree_mex.user.3` 的 `_MotionGroupSetID`，再通过动作树 203–232 的 motionRemaps 指向 bank 20001 `plw_ryotemove`。Ryote 500/501/502/503 根位移分别向前/右/左/后；518/521 为前/后跑，520/523 根旋转为 ±90°，仍须实际网格画面确认其侧向用途。普通 Walk5/Run15/Dash25 与 KatateMove 持械 Idle0/Walk5/Run18/Dash30 的根轨迹已独立读取。普通 57/58 有 ±90° 转向且包含较大根位移，不能说成原游戏的原地转身。

MHW `motion/player/weapon/wp00/wp00_00/wp00_00.motlist.992` 的 33/35 根平移为零、根旋转末值为 ±90°，独立源骨姿态显示站立转向；440/441/442/443 根位移分别为前/右/左/后约 2.7 m/68 帧，401 前移约 5.54 m/63 帧。以上是源数据与离线姿态证据，尚不等于 UE 实际可播放验收。

新增 `RE2UE.ThreeGameMotion.HeroCandidates` 接受 `RE2UE_TEST_HERO_CANDIDATES` 显式清单：严格使用真实源骨表和指定载体，验证目标骨架，保存实际 AnimSequence，并在 RHI 中逐动作抓取 0/25/50/75/100% 五帧。首轮 14 个空中/落地候选与第二轮 17 个转向/方向/持械候选均保留源文件、slot、motion ID、载体、缺失目标分支及输出路径。06:24:35 UTC 首轮 14 动作成功保存、绑定并输出 70 张实际 RHI 图。鬼武者主体显示出连贯关节姿态；MHW 当前所选目标只有双手，视觉验证不成立，须换身体重测。17 个地面候选于 06:28:17 UTC 自动化通过，图像仍需逐项判读。不根据测试代码或非空像素宣称画面通过。候选最终用途将区分源语义与根据姿态作出的 UE 近似；攀爬、悬挂动作须排除。

现有 Steam 安装检查：鬼武者已有 REFramework，但当前未运行；MHW 未发现 REFramework，当前亦未运行。已准备只读的 `via.Motion` layer0/node0 帧采样 Lua，尚未安装或执行；因此没有原游戏实时 Motion ID 或输入行为采集结论，也未据此把通用跳跃标为不适用。


06:24 的鬼武者实际多帧观察：235 从抬腿空中姿态经过吸收动作恢复直立，可作为 UE 落地近似；222/226 有举手攀附姿态，排除通用跳跃候选。238/239/240 前段站立到蹲伏、后段双臂展开和屈腿，适合进一步选取实际起跳/空中时间区间，不能把完整片段无条件作为持续下落循环。区间配置须保留原始源曲线和可编辑追溯身份；尚未完成产品采样区间实现和实际角色运行。

MHW 新增实际源方向走跑候选 `wp03/wp03_00/wp03_00.motlist.992`：275/276/277/278 为前/右/左/后约 1.1–1.2 m/s，430/431/432/433 为同方向约 3.3–4.0 m/s。九个候选（含 Idle0）独立解码无错误，224 骨覆盖当前双手目标全部 120 骨且父链差异 0；实际全身效果待新目标验证。不是把慢走动作按跑速平移。普通 basemove416/418 为零根平移的左右 90° 转身，亦已提交真实 RHI 候选。
