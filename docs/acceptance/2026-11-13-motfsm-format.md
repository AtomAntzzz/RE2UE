# DD2 ch00 MOTFSM2.45 格式证据

当前验证集合为本机 280 个 DD2 `.motfsm2.45` 文件（Steam build 未记录）。独立顺序解析与插件原生 Survey 一致：265 个结构可读（94.64%），15 个因 `app.HumanLivRolFacialRequestOnTalk` 的 CRC 不匹配而拒绝，其他结构失败 0。可读集合合计 66,621 个节点；解析通过不代表其中游戏动作代码已移植。

原生证据为 `Saved/Acceptance/motfsm-2026-11-13/test-core-4.log`、`test-core-4.json` 和 `native-survey.json`。`RE2UE.MotionFsm.Reader`、`InlineStruct`、`Survey` 以及 `RE2UE.Pak.DependencyMotfsm` 均通过，包含精确 UVAR 字节保留、真实内联 tuple 和 staticAction 分区引用。该轮共 11 项通过，也完成了首套 ch00 实导；运行与渲染验收由接入报告另外说明。

## 证据与样本

研究脚本及完整 JSON 保存在插件本地 `Saved/Acceptance/motfsm-2026-11-13/research_format/`：`parse_structure.py`、`verify_structure.py`、`summary.json`、两份完整节点/RSZ JSON、两份已绑定动作的 `*.locomotion.json`。所有原游戏文件只读，字符串只按结构中的偏移、长度读取，未通过字符串扫描恢复解析位置。

| 项目 | 主图 | upperbody |
| --- | ---: | ---: |
| 文件字节数 | 571376 | 216784 |
| 节点 | 1665 | 555 |
| Locomotion 子树节点 | 189 | 36 |
| action 根对象 / 全部实例 | 3688 / 6640 | 1436 / 2798 |
| selector / 默认入口转换 | 195 / 195 | 100 / 100 |
| condition / 显式状态转换 | 4 / 4 | 0 / 0 |
| 转换参数记录 | 4 | 2 |
| 外部引用树 | 0 | 0 |
| schema CRC 不匹配 | 0 | 0 |

主图 SHA256：`4881a5dfa47545380295eafb6d4b8b155ec05a57f6e5748c68b75bce9e88b08b`。upperbody：`1654a2e2065cb5ae922d25d61c85d0712daedaa9c4b3f5af6cd6f84ab492dfb6`。

结构参考为 MIT [REE-Content-Editor](https://github.com/kagenocookie/REE-Content-Editor) 内 `RE-Engine-Lib/REE-Lib/RszFile/Motfsm2File.cs`、`BhvtFile.cs`，本机参考提交为 `067f177f42d61d8a6923e4f8081e723eda4dfa5e`，作为字段布局证据，未复制其实现到产品代码。RSZ 布局使用已有场景研究保存的 [REasy 精确提交 955cfdc](https://github.com/kagenocookie/REasy/blob/955cfdcc90c4f621c367e31010a2c1e71326af3e/resources/data/dumps/rszdd2.json)。最初两样本的 766 种实例类型 CRC 精确一致，后来按下面的完整清点扩展到 1488 类；旧 alphaZomega `rszdd2.json` 的许多 CRC 和字段布局不同，不能替换。

## 280 文件的扩展证据

提取目录共有 280 个 `.motfsm2.45`。第一轮原生 Survey 使用 766 类子集，25 个结构可读、255 个因未收录类型而明确拒绝、0 个其它结构错误；历史结果另存 `research_format/native-survey-schema766.json`。不能把这一历史统计当作扩展后的结果。

随后逐项清点所有文件的 RSZ 实例类型和 CRC，共观察到 1488 种 typeID，完整 955cfdc dump 均有对应条目。265 个文件的所有类型/CRC 精确匹配；其余 15 个文件使用 `app.HumanLivRolFacialRequestOnTalk` 的 CRC `cc49e96b`，而选定 dump 是 `bfd95585`，继续明确拒绝，不按同名或旧字段数猜测兼容。

当前产品 schema 扩展为这些实际观察到的 1488 类。独立解析已对 265 个匹配文件全部完成节点、RSZ 顺序解码、节末零填充与节点/动作/条件/对象引用校验，0 个失败；详细证据为 `expanded-schema-evidence.json` 和 `expanded-reference-evidence.json`。扩展后的原生 Survey 和新增测试尚待下一轮执行，因此 265/280 目前是独立解析证据，不能提前宣称为原生验收结果。

新样本确实需要两种额外行为：

- `ch255010_upperbody` 的 `PrivateLayerAction` 是内联 `(uint32,string)` 数组，schema 的 size=1 是占位值，不能当成每元素只有一字节。实际三项为 500/501/509 与对应 Start/Loop/End 名称。reader 只按已证实的两字段读取此 tuple，无递归类型遍历；schema 加载时拒绝其它内联 Struct 形状。
- 三个 gimmick FSM 使用 staticAction 区块。节点 `actionReferences` 明确记录 section/objectIndex/instanceIndex，防止把 static 当 dynamic。旧 `actionObjectIndexes` 对 dynamic 保持原值，static 项为 -1，应读取完整引用。新增测试覆盖这两类样本及 CRC 拒绝路径。

## 文件头与 BHVT

文件使用小端序。MOTFSM 文件头的绝对偏移为：

| 偏移 | 字段 |
| --- | --- |
| `0x00` / `0x04` | u32 版本 45 / `mfs2` magic |
| `0x08` | 保留 u64 |
| `0x10` | BHVT 起始偏移，两样本均为 `0x50` |
| `0x18` / `0x20` | 转换映射表 / 转换参数表偏移 |
| `0x28` | 额外 u64，两样本为 0 |
| `0x30` | treeInfo 偏移，其内容是 u32 BHVT 长度 |
| `0x38` / `0x3c` / `0x40` | 映射数量 / 参数数量 / 起始参数索引 |
| `0x44` | 额外 u32，两样本为 1 |

BHVT 的 `+0` 是 magic，`+4` 是 hash，`+8` 是额外 u32（值为 1）。**首个 u64 nodeOffset 从 `+12` 开始**，没有补齐到 `+16`。后续共 18 个 u64 偏移，均相对 BHVT 开头：

`node, action, selector, selectorCaller, conditions, transitionEvent, expressionTreeConditions, staticAction, staticSelectorCaller, staticConditions, staticTransitionEvent, staticExpressionTreeConditions, string, resourcePaths, userdataPaths, variable, baseVariable, referencePrefabGameObjects`。

BHVT 头长 156 字节，节点表从此开始。名称池为 u32 UTF16 单元数量加字符串，节点名称索引从池的 `+4` 按 UTF16 单元计数。非空资源池为数量、UTF16 长度、字符串；空池只占 4 字节。两样本资源池为空，文件本身没有声明 MOTBANK 依赖。

## 节点和引用

节点表先写 u32 节点数，再紧密排列变长节点。NodeID 和 ParentID 都由 lowID、exID 两个 u32 组成，父 lowID=`0xffffffff` 表示根。

节点依次包含 ID、名称索引、父 ID、子节点列、selector 索引、selector caller 数组、selector condition、action 列、priority、u16 attributes、u16 workFlags。`attributes & 0x20` 时继续写名称 hash、全名 hash、tag 数组和两个单字节 branch/end 标志。随后是状态转换、默认入口转换、可选 allStates，最后为引用树的名称索引。

列数据按“整列连续存储”，不是逐条记录交错存储：

| 部分 | 数量后面的内容 |
| --- | --- |
| children | lowID 列、exID 列、condition 列 |
| actions | action ID 列、action ex 列 |
| states | 逐条带数量的 event 数组，然后 target lowID、condition、mapID、target exID、attributes 五列 |
| 默认入口 transitions | 逐条带数量的 event 数组，然后 start lowID、condition、start exID 三列 |
| allStates | target lowID、condition、mapID、target exID、attributes 五列 |

节点结束后还有 dynamic/static action 的两个带数量 u32 表；样本 dynamic 表全部为 0，不能当成 RSZ 实例索引。

condition/event/caller 引用的低 16 位是对应 RSZ **对象表**索引，最高字节 0/64 分别表示 dynamic/static；低 16 位 `0xffff` 表示无引用。selector 为对象表索引，-1 表示没有。action 则按序列化对象的 `ID` 字段绑定：这两个样本所有 action ID 唯一，节点遍历顺序与 action 对象表顺序完全一致；ex 不等于对象索引，主图存在一个 ex=1、ID 仍然唯一的动作。

## RSZ 与转换参数

各 RSZ 为版本 16，48 字节头包含 magic、版本、对象数、实例数、userdata 数量、实例信息偏移、数据偏移、userdata 偏移。偏移相对各自 RSZ 起点。对象表保存 u32 实例索引；实例信息为 typeID/CRC 两个 u32。字段按 schema 顺序读取，字段对齐以整个源文件为基准，数组先按 4 对齐读取数量，再按元素对齐读取数据。字符串为带终止符的 UTF16 长度加数据。

独立校验确认：全部父子、selector、condition、默认入口、状态转换、映射和 RSZ 对象引用有效；全部 RSZ 实例读完后，到下一节仅余 0–10 字节零填充；全部 action 顺序一致。

转换映射表记录为 u32 ID + u32 参数索引。主图四个映射均指向参数索引 2。参数记录长度确认为 **40 字节**，原生 metadata 暂以 `transitionDataWords` 保留十个 u32。参考库对其他游戏 `>=45` 的字段解释套到这里会给出可疑语义：所有记录第 3 个零基序号 word 为 17、第 6 个 word 为 float 20，其余为零。因此本次不宣称已确认 DD2 插值位域和帧数字段。

旧 `RE_RSZ.bt` 缺少 MOTFSM `0x28` 的 u64，BHVT 假设 nodeOffset 从 `+8` 开始，转换记录为 36 字节；三处均不能直接用于此样本。旧模板只作为文档阅读，未在 010 Editor 执行，其自动重新识别节点和字符串扫描没有参与本次解析。

## locomotion 的实际含义

默认入口是 `root → Locomotion → NormalLocomotion`。Locomotion ID 为 1671822313；NormalLocomotion 的节点索引为 66、ID 为 293973343。该节点动作包括 `app.HumanNormalLocomotionAction`（ID 2179672462），而它只序列化 Enabled 和 ID，**没有步行、跑步、冲刺片段列表或速度阈值**。所以只读此 FSM 无法还原游戏代码中的走跑转换。

Wait 节点索引 52、ID 3440665810，其 `CharacterWait` 动作 ID 为 2286182007，启用 LocomotionKind=1 与 MotionIDSet=(10,0,0)；MotionBankID 覆盖未启用，不应把其闲置存储值 11 当作生效的 BankID。主图仅有的四条显式状态转换属于 `BranchSitOnChairToStand`，不是走跑分支。

`app.Action1Motion` 确实提供 BankID/MotionID。例如实例 7 的动作 ID 为 942031170、BankID=0、MotionID=1002、Speed=1，Motion 资源字符串为空。参考库把 MOTBANK v3+ entry 的 `+8`/`+12` 分别解释为 BankID/BankType，`+16` 为 BankTypeMaskBits；当前插件 `Identity` 保存前两个字段的组合。按 BankID 筛选后仍需当前角色配置区分 BankType/Mask，不能遇到多个候选就取第一项。选中 MOTLIST 后必须匹配 `FREMotionClip.MotionId`，不能把 MotionID 当作 SlotIndex。

本次保留 condition 的 ID/GUID/Expression 字节，但没有求值 UVAR 表达式，也没有移植游戏 action 实现、MTRE 行为和运行时 bank 选择。metadata 的 `uninterpretedSections` 额外保存 userdataPaths、variable、baseVariable、referencePrefabGameObjects 四区块的精确十六进制字节、绝对偏移和长度；边界来自已校验的节偏移表，`evaluated=false` 明确表示没有执行这些数据。后续生成的 UE 走跑图必须明确标注为可编辑的近似实现，不能称为原 FSM 的自动等价转换。
