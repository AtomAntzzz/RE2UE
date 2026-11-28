# Resident Evil 4 重制版支持页

本页对应 [R35 交付标准](delivery-standard.md)，代码基线 `84afb62`，宿主 G004 / UE 5.8 Win64。2026-11-28 实测 Windows Steam App 2050650，Build 22377325，re4.exe 文件及产品版本 1.5.9.0。当前为接入阶段。

## 版本、输入和复核方法

Steam 清单 `appmanifest_2050650.acf` 的 buildid 与 TargetBuildID 一致。安装在 `F:/Program Files (x86)/Steam/steamapps/common/RESIDENT EVIL 4  BIOHAZARD RE4`，目录名中间有两个空格。只读扫描本体 1 包、patch_001–006、dlc 下 11 包，18 个均为 PAK 4.0。按 RE2UE 的顺序处理本体、数字升序补丁、文件名升序 DLC；同路径取后层。路径按 natives/stm 解析。

文件名来自 [Ekey 的 Steam 正式版清单](https://github.com/Ekey/REE.PAK.Tool/blob/6cc78c6082856bd4f08a602f30881aed9cf0e262/Projects/RE4_STM_Release.list)，SHA-256 为 `11880f8bedbf1033d9694eedbf8bd773e307444a475e5568078b36651d592211`。清单中 167,618 个独立路径哈希有 166,954 个在本机包中命中。另有 1,583 个包内哈希没有对应名称。下表数量按命名命中、跨层去重后的路径统计，包括 streaming 和语言路径。

本机证据目录 `F:/Reverse/REEngine/RE4/22377325`。其中 inventory.json 记录每个包的条目、编码与边界检查；workflow.json 记录 77 个独立样本的源路径、获胜包、字节数和 SHA-256。使用独立解包结果与插件输出逐字节比较。重跑方法为设置 RE2UE_TEST_PAK_WORKFLOW 指向 workflow.json，在 G004 运行 RE2UE.Pak.RealGameWorkflow。原始报告在 pak-test/automation/index.json。

## B01–B13 对照表

|编号|能力与真实输入|已执行与证据|距 R35 的主要差距|
|---|---|---|---|
|B01|RE4 上游目录、STM 游戏库|上游包 CRC 校验通过，154,021 条正式库记录已从 G004 命令行进程加载|用户常用启动入口、双语名称及 319/7,215 张缺图待验|
|B02|编辑器浏览和双语交互|配置含 Library.RE4|用户实际入口中的搜索、筛选、收藏、任务和重载|
|B03|18 个 PAK，跨层选择提取|原生 PAK 测试通过；77 个文件覆盖全部 18 个获胜来源，合计 8,696,882 字节；已验预览、去重、跳过、覆盖、取消和独立字节对照|用途筛选界面、逐文件失败与大文件验收|
|B04|模型、MDF、高清纹理、PFB.17（5,257）|已确定源路径集合|从空目录补提并验证拥有者、多候选绑定与独立重载|
|B05|MESH.221108797（7,153）、STMESH.221108255（54）|固定种子 22377325 从排序的 MESH 路径随机取 20 个；另取 STMESH|全部主要布局、实导、全部 LOD、朝向、部件材质及 LookDev 实拍|
|B06|MDF2.32（7,539）、TEX.143221013（44,070）|3 个 MDF（6 个材质）逐字段对照、3 个 TEX 顶层字节对照及像素解码通过|字段和图像字节对照、九类适用材质、正式父链、GPU 和画面验收|
|B07|MOTLIST.663（3,736）、MOT.613（455）|已提取动作列表样本|逐槽对账、骨架兼容、生成可播放动画并重载|
|B08|MOTBANK.3（857）、JMAP.19（57）|857/857 原生结构读取，2,728 个条目。空库实导并独立重载。[动作库验收](../acceptance/2026-11-28-re4-motbank.md)|动作列表引用、缺依赖隔离、离线数据重载|
|B09|MOTFSM2.43（891）、FSMV2.41（8）|已提取源图样本|解码状态与规则，确认主角动作，保存并运行移动演示|
|B10|CHAIN.53（177）|已提取真实链样本|链与骨映射、自动绑定、物理摆动及重载|
|B11|SCN.20（24,550）、PFB.17|SCN 全量原生读取 22,866/24,550，另 1,684 个缺精确类型布局|组件结构、复杂场景递归、内存与独立关卡重载|
|B12|SCN.20 内灯光|可定位场景输入，尚无组件验收|核实真实灯类型、参数并在关卡切换比较光照|
|B13|统一导入服务、源数据保护|原包以只读方式打开，测试输出与游戏目录分离|用户入口、冲突、覆盖、取消、多输出及跨进程来源映射|

本轮没有发布旧资产升级，也没有改变共用格式契约。没有建立 RE 写回、Noesis 或游戏运行支持声明。

## 外部资料及证据边界

Capcom 确认这是 2005 年作品的重制版，Steam 对应 App 2050650。Wiki 将 Leon S. Kennedy、Ashley Graham 和 Separate Ways 的 Ada Wong 区分为不同角色和内容，可用于筛选后续名称候选；具体模型归属仍须逐个核实预制体引用或游戏文本。[Capcom 公告](https://www.capcom.co.jp/ir/english/news/pdf/e220603.pdf) · [Steam](https://store.steampowered.com/app/2050650/) · [游戏 Wiki](https://en.wikipedia.org/wiki/Resident_Evil_4_(2023_video_game))

NSACloud 将 RE4 列为模型编辑器和链编辑器支持游戏。资源库目录中 RE4 项的发布时间字段为 2026-04-07 11:39:50，压缩大小 209,691,405 字节，CRC32 为 3739804996；未注明 Steam Build ID。上游的工具支持只作为格式对照。[资源库目录](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/main/REAssetLib_directory.json) · [模型及材质](https://github.com/NSACloud/RE-Mesh-Editor) · [物理链](https://github.com/NSACloud/RE-Chain-Editor)

## 文件位置与统计口径

本机证据目录中的 source 是解包根，按获胜层提取 138,834 个具名文件。source-manifest.jsonl 逐文件记录路径、层号、长度和 SHA-256。集合覆盖模型、材质、纹理、动画、PFB、SCN 和用户数据。影音与未知哈希另计。

正式库候选 RE4.reassetlib 和原包 RE4-upstream.reassetlib 均在证据目录。上游有两条 volumetricRendering.sdf 记录，仅路径、显示名和标签大小写不同，原生加载器因此拒绝整库。保留第一条后加载成功。7,156 张上游 JP2 已逐张比对，7,215 个模型图片键中 6,896 个匹配现有图。绑定 RE4 / stm，目标 /Game/RE4。install-result.json 的 Windows 文件句柄指向 Codex 的 AppData 缓存视图，用户平时启动的 G004 还需单独核对。

B06 的独立输入在 materials.json，原生结果在 first-native/automation/index.json。同时执行 Chain53Boundaries、ChainSourceOracle 和 Motbank.Reader，四个测试通过。模型与材质的实际画面另行验收。
