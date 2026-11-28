# 鬼泣 5（Devil May Cry 5）接入与验收

2026-11-28 本地库补齐角色动作、状态机与替换配色材质目录。[目录与安装验收](../acceptance/2026-11-28-local-motion-catalogs.md)

适用 Steam Windows build **24901913**、RE2UE 与 G004 / Unreal Engine **5.8.4**。可在普通编辑器安装并浏览正式库、从原游戏包补提依赖、生成并重载 UE 资产、打开尼禄关卡试玩。下表列出 [R34 交付标准](delivery-standard.md) 每项的可用入口、实测分母及原数据限制。[正式库与提取记录](../acceptance/2026-11-27-dmc5-library.md)

按 R34，B01–B13 的适用最低交付项已完成。逐项保留无法修复的源数据、缺失依赖和 UE 的运行近似。本轮交付代码截至 `0c2691c`，正式插件已编译并安装到 G004。模型材质归属为 `dc107f2`，阴影附属资产为 `3ffe3f0`，全精度浮点纹理和 GPU 回读为 `c789296`。正式库 SHA-256 为 `d19ab500b68db66d3e502dbc4e759a4e6aae12b3a628a374116af5fa91b01aec`。

**直接使用。** 在 G004 的 RE Asset Browser 选择 DMC5。正式绑定使用 `ModelSources` 和 `natives/x64`，常规导入目标为 `/Game/DMC5`。在内容浏览器打开 `/Game/RE2UEAcceptance/DMC5_Player24901913/L_NeroMovement`，点击 Play 即可控制尼禄。带独立魔人右臂的四部件展示关卡是 `/Game/RE2UEAcceptance/DMC5_CinematicNero24901913/NeroDevilArm`。[移动角色、动作与输入验收](../acceptance/2026-11-27-dmc5-motion.md)

## 安装与资源位置

Steam 的 `appmanifest_601150.acf` 记录 AppID 601150、安装完成、简体中文、build 与目标 build 均为 24901913。主程序文件版及产品版均为 1.0.0.8。本体 depot 601151 的 manifest 为 7720053908610938491，程序 depot 601152 为 8627312034706131555。

- 安装目录为 `F:/Program Files (x86)/Steam/steamapps/common/Devil May Cry 5`。根目录有本体及 001–008 补丁，13 个数字子目录各有一份 DLC PAK。
- 资源前缀为 `natives/x64/`。提取和验收记录位于 `F:/Reverse/REEngine/DMC5/24901913/`，样本在 `reference/`，逐路径来源在 `owners.json`。游戏文件只读。
- G004 的插件链接指向本仓库。正式库位于当前用户 AppData/Local/RE2UE/Libraries/DMC5.reassetlib；另起普通 G004 进程核对了正式路径、哈希及绑定。

## B01–B13 对照表

|编号|实际交付与验证|范围或源文件限制|
|---|---|---|
|B01 正式库|实际用户目录安装 60,573 条记录。5,065 个模型分入 95 个目录，5,071 张预览经核对，所有模型均有图。[库与重建](../acceptance/2026-11-27-dmc5-library.md)|139 个模型有经源路径或拥有者确认的双语名，其他 4,926 个保留源名。六个非模型预览来自真实场景、影片和动作。|
|B02 浏览|正式 G004 显示 41,266 个可浏览条目，可切换中英文，按部件、别名、原文件名查找尼禄变体和绯红女皇。检查分类、卡片以及原生筛选、收藏和集合。[双语截图](../acceptance/2026-11-27-dmc5-library.md)|项目可见类型设置和库内全部条目分别统计。|
|B03 提取|22 个 PAK 参与来源选择，55 项、557,314,865 字节与独立解码一致，覆盖基础、补丁、DLC、流送大文件、跳过、覆盖及处理中取消。[原生提取](../acceptance/2026-11-27-dmc5-library.md)|同路径冲突按插件明确的包顺序处理。未命名哈希继续保留。|
|B04 补提依赖|从空目录实际补提 PFB → 模型 → 材质 → 纹理；2,163 个状态图的 211 个缺少的直接引用均从包中找回，881 个新路径已发布到绑定补充目录。[图依赖](../acceptance/2026-11-27-dmc5-graphs.md) · [模型材质判定](../acceptance/2026-11-27-dmc5-material-owners.md)|旧 85 项已恢复 32 项。全库 66 个模型有材质歧义，513 个缺少至少一项确定的槽定义。空目录选四个模型，实际补提 68 个依赖，72/72 文件与源字节相同。|
|B05 模型|5,065 个 MESH.1808282334，全库 5,064 个可读，一个在偏移 0x51728 含 NaN UV。22 个模型、42 个主 LOD、204 个分段经实导和独立重载。[主网格](../acceptance/2026-11-27-dmc5-models.md) · [阴影与根骨](../acceptance/2026-11-27-dmc5-geometry.md)|86 个模型使用隐式根骨。1,453 个有独立阴影几何的模型可生成同目录 SH_ 附属网格；主模型与关卡继续采用 UE 常规投影。|
|B06 材质与纹理|6,031 个 MDF2.10、21,700 条材质记录覆盖九类用途。6,031 个独立 MDF 正式 Validate 均可用。24 个实样保存 125 个 MI、62 个 MR，独立 D3D12 进程检查 187 项。19,788 条已命名 TEX.11，正式库 11,348 个基础入口全部 Validate，含 1,001 个非二维基础纹理；13 组实际重载、200 个切片逐字节核对。[材质与眼部实拍](../acceptance/dmc5-materials.md) · [纹理](../acceptance/dmc5-textures.md)|基础表面有 167 个模型需为至少一个输入使用常量。瀑布、地面贴花、武器发光均在真实拥有者关卡中实拍开关；静态材质与游戏运行效果的差异逐类记录。[开关对照](../acceptance/evidence/2026-11-27-dmc5-water-decal-emission.jpg)|
|B07 动作|2,759 个 MOTLIST.85、748 个独立 MOT.65 完成全库准备；真实角色播放，两个列表产出 42 段动画及两份源资产，44/44 独立重载。[动作验收](../acceptance/2026-11-27-dmc5-motion.md)|点形变的 401 份独立 MOT 保留双流和原字节。两个发丝动作因非有限位移被隔离。|
|B08 动作库|188 个 MOTBANK.1 逐个验证。保留旧槽身份及引用，读取 UVAR2、JMAP10 骨骼与掩码。源数据和可绑定动作可分别保存、重导和重载。[源库与缺项](../acceptance/2026-11-27-dmc5-motion.md)|38 份已知 JMAP 可读，20 条源引用在选定 PAK 缺失并逐条报告。|
|B09 状态图与主角|181 个 MOTFSM2.31、1,982 个 FSMV2.30 一次 Validate，三份代表源图独立重载。尼禄用 17 段真实动作、两个混合空间、可编辑角色和动画蓝图完成实际输入及保存关卡试玩。[状态图](../acceptance/2026-11-27-dmc5-graphs.md) · [试玩](../acceptance/2026-11-27-dmc5-motion.md)|两张源图各缺六个过渡表编号。UE 移动、重力和持剑姿态按演示角色控制，保留原状态图供查询。|
|B10 骨骼链|199 个 CHAIN.21，共 6,400 个源节点。可按骨架生成物理资产与后处理蓝图，按预制体明确引用自动挂接。两个真实模型验证重导和重载，运行 120 步，锚点位移为零。[物理验收](../acceptance/dmc5-chain.md)|25 个源组缺设置，逐组报告；其中一份整链无可用组。碰撞和约束采用 UE 近似。|
|B11 场景与预制体|7,923 个 SCN.19、3,800 个 PFB.16 均解析并独立对照，含 155,911 个节点。两个复杂入口实导并重载，大场景含 705 个网格组件。[场景验收](../acceptance/2026-11-27-dmc5-scenes.md)|196 个文件中的历史组件按已核实边界保留原字节。未实现的游戏行为保留诊断。|
|B12 灯光|全库识别 4,702 个受支持灯光实例。对真实关卡的 266 盏灯重载比较，点光、聚光、方向光和投影聚光逐类实拍开关效果。[灯光实拍](../acceptance/evidence/2026-11-27-dmc5-light-toggles.jpg)|投影聚光采用普通聚光近似；光强与衰减按已记录的 UE 参数转换。|
|B13 导入与数据保护|各类资产通过正式库 Validate/Import、Override 和独立重载；72 项请求在准备期间取消，1 项完成、71 项取消。原游戏安装只读，结果写入 G004。[入口与故障验证](../acceptance/2026-11-27-dmc5-library.md)|实际拖放 orb 模型到内容浏览器后，Flat 方式生成网格，显式放置可在关卡找到使用该网格的 Actor。坏模型与有效状态图同批时只生成状态图。已独立验证 171 个验收资产的源路径与实际类型。[来源映射](../acceptance/2026-11-27-dmc5-mapping-recovery.md)|

## 更新已有项目资产

已经安装上轮模型的用户可重新运行 Validate。有专用阴影几何的旧模型重新 Import 会只补缺少的 SH_ 网格；重新生成材质、旧动作源数据或更新原资产时使用 Override。需要保留手调蓝图时，选择新目录生成尼禄角色。原游戏包和既有上游图保留在原处。[阴影补建与覆盖](../acceptance/2026-11-27-dmc5-geometry.md) · [材质实导和重载](../acceptance/dmc5-materials.md)

## 尼禄左右部件对照

从本机 Vergil 开场影片 38.4 秒取正面帧，与 G004 独立进程重新打开的四部件展示关卡对照。尼禄自己的右臂都在画面左侧，左臂的黑手套在画面右侧。UE 用普通展示灯和参考姿势，衣袖及右臂的源动画发光与影片有明显差异。[同侧画面对照](../acceptance/evidence/2026-11-27-dmc5-nero-arms.jpg)

## 来源与首轮命名线索

Steam 产品资料确认 CAPCOM 开发与发行。原作三位主角为 Nero（尼禄）、Dante（但丁）和 V；Vergil（维吉尔）有单独的可玩角色 DLC。实际模型路径还有 Nico（妮可）、Lady（蕾蒂）、Trish（翠西），分组时须区分剧情角色和可操作角色。[官方产品资料](https://store.steampowered.com/app/601150/Devil_May_Cry_5/) · [官方 Vergil DLC](https://store.steampowered.com/app/1432640/) · [游戏 Wiki](https://devilmaycry.fandom.com/wiki/Devil_May_Cry_5)

|实际路径线索（省略 natives/x64/）|首轮目录/显示名候选|依据与限制|
|---|---|---|
|character/player/pl0000_nero/pl0000_01_head/pl0000_01.mesh.1808282334|Characters/Nero，尼禄 · 头部 / Nero · Head|路径同时明确角色和部位，样本已抽提|
|character/enemy/em0000/em0000.mesh.1808282334|Enemies/Hell Caina|同编号行为树含 hell_caina；仍需核对预制体与实际模型|
|scene/menu/gallery/viewer/modelviewer/weapon/wp00_001_viewer_redqueen.scn.19|Weapons/Swords，Red Queen（绯红女皇）|图鉴场景明确命名；须追踪场景引用后再给具体模型命名|
|character/item/it1048_bluerose_bullet_a/it1048.mesh.1808282334|Items，Blue Rose 弹药部件|文件夹写明 bullet_a；整枪对应模型待核实|

NSACloud 发布索引记录压缩包 150,967,055 字节、CRC32 3658268177。已核对本机上游包 SHA-256 为 `197f14c6cb0b7e83958896cab2913e81fc04260133eed2dcf1019a28cd69afaf`。上游的 5,065 个模型及 199 个物理链均无人工分类。以原始反斜杠路径的小写 UTF-8 计算 CRC32，可以定位 5,040 个既有 JP2。NSACloud 模型读取器同样列出了外部版本 1808282334 对应内部版本 386270720。[上游调查](../acceptance/2026-11-26-upstream-character-catalogs.md) · [发行索引](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/REAssetLib_directory.json) · [模型读取器](https://github.com/NSACloud/RE-Mesh-Editor/blob/622daa75b41ec622c3444ecb44ef31a651692687/modules/mesh/file_re_mesh.py)

## 历史记录 · 2026-11-26 包目录与首轮提取

按 Ekey Steam 路径清单对每个规范路径计算 UTF-16LE 大小写双哈希，核对全部 22 个包的索引和存储范围。84,230 条物理记录对应 74,851 个不同标识。清单的 70,771 条路径全部命中，其中 5,540 条有多个来源；4,080 个不同标识仍缺路径。上游 60,573 个目录条目之外的 10,198 个已命名文件全部在 streaming 下，分别为 TEX 8,440、MOV 1,042、PCK 716。[Ekey 路径清单](https://github.com/Ekey/REE.PAK.Tool/blob/6cc78c6082856bd4f08a602f30881aed9cf0e262/Projects/DMC5_STM_Release.list)

从已知 5,065 个模型的排序路径中以 Python Random 种子 24901913 抽 20 个，再补角色、不同格式、各来源包和存储方式样本，去重后共 54 项。按 RE2UE 的本体、数字补丁、DLC 顺序选择来源。其中 54 项实际获选内容来自 21 个包，22 个包均参与扫描。独立参考用原始拷贝、raw DEFLATE 和 Zstandard 解码，记录长度及 SHA-256。原生测试 RE2UE.Pak.RealGameWorkflow 比较全部输出、预览总字节、重复/缺项、跳过已有和开始前取消。[原生测试入口](../../Source/RE2UEEditor/Private/Tests/REPakGameTests.cpp)

54/54 输出逐字节一致，共 45,547,812 字节（原始 1、DEFLATE 35、Zstandard 18），降级 0、失败 0、未执行 0。UE 测试报告为 1 项带警告通过，警告来自 Google 网络探测超时。可用本机 workflow.json 设置 RE2UE_TEST_PAK_WORKFLOW，再运行上述测试。完整日志位于验收目录 native-pak/automation/index.json。

2026-11-26 首轮按整项验收，13 项中完整通过 0 项；游戏级全库 Validate、原生资产实导/独立重载、UI、RHI 和运行均待执行。4,080 个未知标识仍可能含其他格式。没有 RE 写回、Noesis 或游戏内运行声明。现有提取能力在新游戏上得到验证，交付标准维持 R28。

## 2026-11-26 模型、材质和贴图引用的首次批量核对

独立运行 NSACloud RE-Mesh-Editor 的模型与 MDF 读取器，固定提交 622daa75b41ec622c3444ecb44ef31a651692687。模型以归一化统计对照，MDF 按插件提取优先级逐包解码，再读取完整材质表。运行记录在本机验收目录的 mesh-stats/、material-source.jsonl 和 format-survey.json。[逐模型拓扑摘要、Master 分布和尼禄头部贴图槽](../acceptance/evidence/2026-11-26-dmc5-format-survey.json)

- **模型。** 22 个样本全部得到主几何统计，13 个含骨架。主几何有 1 级 LOD 的 14 个、3 级的 4 个、4 级的 4 个。上游对其中 7 个报告独立阴影 LOD 无法导入，逐文件保留诊断。以本次参考读取为口径，15 项无该诊断、7 项部分可读、失败 0、未执行 0。UE 全 LOD 及阴影几何仍待实测。
- **材质。** 6,031/6,031 个已知 MDF 完成上游解析，21,700 条材质记录，空文件、异常中止和未执行均为 0。共 793 个源 Master 路径。把 Master 和有序贴图槽、属性名及宽度组合得到 793 种结构，再区分源 shader 类型与 flags 为 979 种，再计入属性实值为 5,131 种。最多的 Env_Default 占 7,878 条。以上是源数据统计，UE 材质父链和实际编译组合尚待导入后检查。
- **贴图。** 69,971 次 TEX 引用与 197 次 RTEX 引用合计 70,168 次。按源路径及实际后缀 TEX.11、RTEX.4 查询全部 PAK 的双哈希，8,820 个不同引用全部命中基础路径，其中 8,392 个也有同名 streaming 路径。尼禄头部 MESH 的 10 个材质名与同目录 MDF 完全对应，眼部贴图引用实际跨到 pl0000_11_Head_event 目录。这里验证了资源存在性；RTEX 运行时内容、贴图通道和 UE 实际材质绑定另行验收。

R35 的 B08 增加了 RE4 MOTBANK3 的来源记录和重载验收；本游戏已验证版本及范围沿用上表。见[交付标准](delivery-standard.md)。

R36 增加了分批导入同名不同来源时的覆盖保护，并要求按游戏核对同后缀状态机、历史组件和旧式蒙皮。此处沿用本游戏已经验证的输入与范围，RE4 的样本不计入本页覆盖。见[交付标准](delivery-standard.md)。
