# 鬼泣 5（Devil May Cry 5）接入状态

截至 2026-11-27，Steam build **24901913** 已在 RE2UE `923626f`、G004 / UE 5.8 Win64 接入 `natives/x64` 绑定和 MESH.1808282334 主模型导入。5,065 个模型全库 Validate 已执行，5,064 个带近似或依赖提示，1 个源 UV 非有限而被拒绝。22 个样本已保存并经独立 D3D12 编辑器重载。按 [R33 交付标准](delivery-standard.md)，整款游戏仍为部分支持。[本轮验收及剩余项](../acceptance/2026-11-27-dmc5-models.md) · [首轮 R28 盘点](../acceptance/evidence/2026-11-26-dmc5-baseline.json)

## 安装与资源位置

Steam 的 `appmanifest_601150.acf` 记录 AppID 601150、安装完成、简体中文、build 与目标 build 均为 24901913。主程序文件版及产品版均为 1.0.0.8。本体 depot 601151 的 manifest 为 7720053908610938491，程序 depot 601152 为 8627312034706131555。

- 安装目录为 `F:/Program Files (x86)/Steam/steamapps/common/Devil May Cry 5`。根目录有本体及 001–008 补丁，13 个数字子目录各有一份 DLC PAK。
- 资源前缀为 `natives/x64/`。提取和验收记录位于 `F:/Reverse/REEngine/DMC5/24901913/`，样本在 `reference/`，逐路径来源在 `owners.json`。游戏文件只读。
- G004 的插件链接指向本仓库。首轮盘点记录的编辑器 PID 为 62784。本轮另用普通 G004 进程核对正式库及绑定。

## B01–B13 对照表

源文件数按已命中 PAK 的独立路径计算，含语言、平台和流送变体。下表适用 build 24901913。正式绑定目标为 `/Game/DMC5`，本轮样本和 LookDev 在 `/Game/RE2UEAcceptance/DMC5_24901913`。[源集合与样本](../acceptance/evidence/2026-11-26-dmc5-baseline.json)

|编号|能力及实际输入|已核查的层级|达到 R33 尚缺的验收|
|---|---|---|---|
|B01|库安装、维护与模型缩略图|正式库 60,573 行；逐图保留 5,040 张上游 JP2，原生渲染补齐 25 张。普通 G004 已从真实 AppData 安装位置读回并 Validate|尼禄身体与桌子的缩略图机位已核对；分类和双语命名、变体检索待验收|
|B02|原生浏览与交互|已在正式 G004 的英文界面打开 DMC5 并核对缩略图、x64 绑定。项目设置下可见 16,977 条；上游库自身白名单可见 5,264 条|实际 Editor 中双语检索、分类、变体、筛选、收藏、批量进度及取消|
|B03|22 个 KPKA 4.0 包|扫描和排序、选择性提取、去重、跳过已有、启动前取消及字节对照通过|用途筛选、界面进度、运行中取消、覆盖及大文件实测；游戏自身的加载顺序另待验证|
|B04|MESH → MDF2 → TEX；PFB、SCN 与动作引用|全库 MDF 共 8,820 个不同纹理引用在包内命中。22 个模型已实导。全库 Validate 中 85 个模型报告材质歧义|歧义逐类处理、从空目录主动补提，验证场景及动作的实际引用|
|B05|5,065 MESH.1808282334，内部版 386270720|5,064 个带提示通过，1 个无效 UV 被拒。22/22 已导入并重载，主 LOD 数与材质名称均与上游一致。尼禄头部实拍、80 骨、4 个主 LOD|独立阴影 LOD、86 项隐式根骨的动态形变、与游戏同机位部件画面对照。尼禄绷带断臂已在重导后正面核对|
|B06|6,031 MDF2.10；19,788 TEX.11|已接入旧版材质记录及贴图头，样本生成 167 张 UE 贴图、115 个 MI 和 11 个 MR。尼禄头部 10 个槽均重载，眼部偏暗|九类材质、源通道/实际 shader、高清流送质量和完整眼部画面对照|
|B07|2,759 MOTLIST.85；748 MOT.65|2 个 MOTLIST 样本头部确认为 85|逐槽分类、曲线数值、源骨架、兼容角色播放及独立重载|
|B08|188 MOTBANK.1|已命名并抽提|完整引用、空库、动作身份、源资产与绑定导入|
|B09|181 MOTFSM2.31|已命名并抽提|状态图、变量与真实角色移动、地面碰撞和运行关卡|
|B10|199 CHAIN.21|已命名并抽提|链组、碰撞、参数近似、绑定骨架与实际物理运行|
|B11|7,923 SCN.19；3,800 PFB.16|已命名并抽提代表文件|RSZ 布局、嵌套引用、变换、大场景导入及独立重载|
|B12|同一 SCN.19 集合中的灯光|灯光组件尚未清点|按灯光类型核实参数、生成 Actor、重载与实际光照对照|
|B13|Validate / Import 服务与源目录绑定|正式 G004 使用 x64；全库验证、22 项实导、另进程重载。DMC5 仅启用 mesh、mdf2、tex|其余类型、批量取消和故障清理、完整 UI 工作流及跨游戏全面回归|

## 来源与命名依据

Steam 产品资料确认 CAPCOM 开发与发行。原作三位主角为 Nero（尼禄）、Dante（但丁）和 V；Vergil（维吉尔）有单独的可玩角色 DLC。实际模型路径还有 Nico（妮可）、Lady（蕾蒂）、Trish（翠西），分组时须区分剧情角色和可操作角色。[官方产品资料](https://store.steampowered.com/app/601150/Devil_May_Cry_5/) · [官方 Vergil DLC](https://store.steampowered.com/app/1432640/) · [游戏 Wiki](https://devilmaycry.fandom.com/wiki/Devil_May_Cry_5)

|实际路径线索（省略 natives/x64/）|目录/显示名候选|依据与限制|
|---|---|---|
|character/player/pl0000_nero/pl0000_01_head/pl0000_01.mesh.1808282334|Characters/Nero，尼禄 · 头部 / Nero · Head|路径同时明确角色和部位，样本已抽提|
|character/enemy/em0000/em0000.mesh.1808282334|Enemies/Hell Caina|同编号行为树含 hell_caina；仍需核对预制体与实际模型|
|scene/menu/gallery/viewer/modelviewer/weapon/wp00_001_viewer_redqueen.scn.19|Weapons/Swords，Red Queen（绯红女皇）|图鉴场景明确命名；须追踪场景引用后再给具体模型命名|
|character/item/it1048_bluerose_bullet_a/it1048.mesh.1808282334|Items，Blue Rose 弹药部件|文件夹写明 bullet_a；整枪对应模型待核实|

NSACloud 发布索引记录压缩包 150,967,055 字节、CRC32 3658268177。已核对本机上游包 SHA-256 为 `197f14c6cb0b7e83958896cab2913e81fc04260133eed2dcf1019a28cd69afaf`。上游的 5,065 个模型及 199 个物理链均无人工分类。以原始反斜杠路径的小写 UTF-8 计算 CRC32，可以定位 5,040 个既有 JP2。NSACloud 模型读取器同样列出了外部版本 1808282334 对应内部版本 386270720。[上游调查](../acceptance/2026-11-26-upstream-character-catalogs.md) · [发行索引](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/REAssetLib_directory.json) · [模型读取器](https://github.com/NSACloud/RE-Mesh-Editor/blob/622daa75b41ec622c3444ecb44ef31a651692687/modules/mesh/file_re_mesh.py)

## 包目录与原生提取验收

按 Ekey Steam 路径清单对每个规范路径计算 UTF-16LE 大小写双哈希，核对全部 22 个包的索引和存储范围。84,230 条物理记录对应 74,851 个不同标识。清单的 70,771 条路径全部命中，其中 5,540 条有多个来源；4,080 个不同标识仍缺路径。上游 60,573 个目录条目之外的 10,198 个已命名文件全部在 streaming 下，分别为 TEX 8,440、MOV 1,042、PCK 716。[Ekey 路径清单](https://github.com/Ekey/REE.PAK.Tool/blob/6cc78c6082856bd4f08a602f30881aed9cf0e262/Projects/DMC5_STM_Release.list)

从已知 5,065 个模型的排序路径中以 Python Random 种子 24901913 抽 20 个，再补角色、不同格式、各来源包和存储方式样本，去重后共 54 项。按 RE2UE 的本体、数字补丁、DLC 顺序选择来源。其中 54 项实际获选内容来自 21 个包，22 个包均参与扫描。独立参考用原始拷贝、raw DEFLATE 和 Zstandard 解码，记录长度及 SHA-256。原生测试 RE2UE.Pak.RealGameWorkflow 比较全部输出、预览总字节、重复/缺项、跳过已有和开始前取消。[原生测试入口](../../Source/RE2UEEditor/Private/Tests/REPakGameTests.cpp)

54/54 输出逐字节一致，共 45,547,812 字节（原始 1、DEFLATE 35、Zstandard 18），降级 0、失败 0、未执行 0。UE 测试报告为 1 项带警告通过，警告来自 Google 网络探测超时。可用本机 workflow.json 设置 RE2UE_TEST_PAK_WORKFLOW，再运行上述测试。完整日志位于验收目录 native-pak/automation/index.json。

2026-11-26 首轮按整项验收，13 项中完整通过 0 项；游戏级全库 Validate、原生资产实导/独立重载、UI、RHI 和运行均待执行。4,080 个未知标识仍可能含其他格式。没有 RE 写回、Noesis 或游戏内运行声明。现有提取能力在新游戏上得到验证，交付标准维持 R28。

## 2026-11-26 模型、材质和贴图引用的首次批量核对

独立运行 NSACloud RE-Mesh-Editor 的模型与 MDF 读取器，固定提交 622daa75b41ec622c3444ecb44ef31a651692687。模型以归一化统计对照，MDF 按插件提取优先级逐包解码，再读取完整材质表。运行记录在本机验收目录的 mesh-stats/、material-source.jsonl 和 format-survey.json。[逐模型拓扑摘要、Master 分布和尼禄头部贴图槽](../acceptance/evidence/2026-11-26-dmc5-format-survey.json)

- **模型。** 22 个样本全部得到主几何统计，13 个含骨架。主几何有 1 级 LOD 的 14 个、3 级的 4 个、4 级的 4 个。上游对其中 7 个报告独立阴影 LOD 无法导入，逐文件保留诊断。以本次参考读取为口径，15 项无该诊断、7 项部分可读、失败 0、未执行 0。UE 全 LOD 及阴影几何仍待实测。
- **材质。** 6,031/6,031 个已知 MDF 完成上游解析，21,700 条材质记录，空文件、异常中止和未执行均为 0。共 793 个源 Master 路径。把 Master 和有序贴图槽、属性名及宽度组合得到 793 种结构，再区分源 shader 类型与 flags 为 979 种，再计入属性实值为 5,131 种。最多的 Env_Default 占 7,878 条。以上是源数据统计，UE 材质父链和实际编译组合尚待导入后检查。
- **贴图。** 69,971 次 TEX 引用与 197 次 RTEX 引用合计 70,168 次。按源路径及实际后缀 TEX.11、RTEX.4 查询全部 PAK 的双哈希，8,820 个不同引用全部命中基础路径，其中 8,392 个也有同名 streaming 路径。尼禄头部 MESH 的 10 个材质名与同目录 MDF 完全对应，眼部贴图引用实际跨到 pl0000_11_Head_event 目录。这里验证了资源存在性；RTEX 运行时内容、贴图通道和 UE 实际材质绑定另行验收。
