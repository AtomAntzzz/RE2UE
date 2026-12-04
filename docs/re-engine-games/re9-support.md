# 《生化危机：安魂曲》RE9 支持页

2026-12-04，第一阶段。范围为 Windows Steam App 3764200、Build 23634047、re9.exe 1.3.1.0。Steam 清单的 buildid 和 TargetBuildID 一致。仓库起点及盘点时 HEAD 均为 `34288f9`，分支 `feature/re9-requiem`，宿主 G004 / UE 5.8 Win64。验收依据为 [R42 交付标准](delivery-standard.md)。

12 个 PAK 共 80,676,520,324 字节，记录 193,242 条。覆盖后有 185,027 个独立哈希。Ekey 正式版清单的 183,362 个独立路径命中 182,275 个，另有 1,087 个清单路径在本机包中缺失。包内 2,752 个哈希未被这份清单命名，本轮额外匹配到 8 条 TEX 路径，余 2,744 个。这 8 条单列，未计入下表清单数量。具名资源均在 `natives/stm`，其中 `streaming/` 有 33,542 条。[逐包统计、全部格式、样本与复验](../acceptance/2026-12-04-re9-pak.md)

## 核心格式与源码差距

下表数量按 Ekey 命中并取最终层的路径计。对照代码位于 `Source/RE2UEEditor/Private/Formats/`。表中的“已有入口”仅说明读取器接受该版本或容器，RE9 原生资产解析、Validate、实导、重载和画面均待验。

服务端还有一项共同限制。`Operations/REValidation.cpp` 的 `HasImportProfile` 尚未登记 RE9。即使对应读取器已接受文件版本，从正式资源卡片发起的 Validate/Import 仍会受游戏或类型条件限制。独立 MOT 的服务入口当前仅开放给 DMC5 和 RE4。

| 格式 | 路径版本 | 数量 | 实际字节与现有入口 |
| --- | ---: | ---: | --- |
| MESH / MPLY | 250925211 | 21,859 | 全部 11,490 个非 streaming 文件逐头读取，MESH 2,681 个，MPLY 8,809 个，内部版本均为 250904410。另有 10,369 个 streaming 配套文件。REMeshReader、REMplyReader 和 REDependencyReader 都缺该内部版本。 |
| STMESH / 独立 .mply 路径 | — | 0 | MPLY 已在 .mesh 内确认。独立 STMESH 在具名集合无样本。 |
| MDF2 | 51 | 13,513 | REMdfReader 接受内部版本 1、后缀 51，识别 104/108 字节记录。待核对 RE9 材质记录、槽位和母材质。 |
| TEX | 250813143 | 48,629 | 样本 TEX 头的版本与后缀一致，RETexReader 的已知版本缺此值。另有清单外 8 个已匹配路径。 |
| MOTLIST / MOT | 1047 / 983 | 5,464 / 428 | 独立样本头分别为 mlst / mot，REMotlistReader 的两处版本判断均缺对应值。 |
| MOTBANK / JMAP / UVAR | 4 / 28 / 3 | 1,191 / 71 / 39 | 样本头与版本入口吻合，见 REMotbankReader、REMotionMetadataReader。条目、权重、镜像及嵌套变量待对照。 |
| MOTTREE / MOTPACK | 22 / 1012 | 1 / 9 | 实际 mtre / mpck 头。REMotionTreeReader 有 22 入口，MOTPACK 的独立导入待调查。 |
| FBXSKEL / REFSKEL / SKELETON | 8 | 24 / 36 / 3 | 三类样本均为 skln v8。浏览器识别这三种后缀，骨架数据与角色绑定待验。 |
| MOTFSM2 / FSMV2 | 45 / 42 | 178 / 1,279 | REMotfsmReader 接受这两种容器；组件按类型和 CRC 查表，现有表取自其他游戏。需核对 RE9 实际用到的字段。 |
| CHAIN / CHAIN2 | 55 / 15 | 10 / 149 | 样本 chan / chn2 与 REChainReader 版本判断吻合。节点、组、碰撞及角色归属待验。 |
| STRANDS / SBD | 33 / 250925255 | 32 / 26 | 样本 STRD 由后缀选布局，SDBD 含内部版本。REStrandsReader 现接收 STRANDS 20/31、SBD 7/251121870。 |
| GPUS / GPUC | 13 / 250925365 | 7 / 71 | REGroomPhysics 的预设读取入口接收 .gpus.13 和 GSTR 头，需核实这 7 件的归属、曲线与摩擦采样。GPUC 在 PAK 用途分类中可见，尚未验证其布局和角色关联。 |
| SCN / PFB / USER | 21 / 18 / 3 | 5,974 / 8,848 / 50,928 | 样本分别为 SCN、PFB、USR。RESceneReader 接受 SCN.21，PFB.18 受 PRAGMATA 发型路径判断限制。现有 USER 用途按游戏处理，缺 RE9 组件结构验证。 |
| MOV / BK2 / USM | 1 / — / — | 12 / 0 / 0 | 包中有 REMV 描述及 streaming MP4 数据，与 REMovieThumbnail 的配套查找方式相符。12 为路径数。视频缩略图和可见画幅待验。 |

## B01–B13 初始对照

| 项目 | 本轮真实状态 | 下一阶段验收 |
| --- | --- | --- |
| B01 库 | 上游有 RE9 目录记录，本机当前用户 RE2UE/Libraries 无 RE9 正式库。上游未给 Steam Build ID。 | 下载核对 CRC 与压缩大小，按获胜路径比对缺项及版本，建立单一正式库；检查分类、DLC、缩略图、打包及升级保留编辑。 |
| B02 浏览器 | 本轮未安装库或操作面板。 | 在用户实际 G004 验证双语浏览与搜索、多选、分类、收藏、依赖及批量任务状态。 |
| B03 选择提取 | 已完成全索引、分块边界检查和独立解码。原生测试范围与结果见[提取验收](../acceptance/2026-12-04-re9-pak.md)。 | 对正式库验 12 类用途、筛选、实窗进度、运行中取消、显式覆盖和逐文件失败保留。 |
| B04 依赖 | 通过路径哈希找到清单外贴图，尚未运行 RE9 的依赖补提流程。 | 从空目录验证 MESH/MPLY→MDF→普通及 streaming TEX，再验证 PFB/USER、嵌套场景和动作库的递归引用。 |
| B05 模型与毛发 | 已按文件头区分两类模型；两种模型内部版本和两个毛发版本均缺入口。 | 对照几何、蒙皮、独立缓冲、全部 LOD 与材质槽；验证静态/骨骼实导及共享骨架。确认发型拥有者、绑定、缩略图和跟随。 |
| B06 材质与纹理 | MDF51 有入口，TEX 版本有差距；RE9 通道及毛发实例未验。 | 验证 TEX 数组、压缩和 streaming，统计 MDF 家族并核对槽位、MR/MI、分组参数，复制 LookDev 模板后做正常 RHI 和游戏画面对照。 |
| B07 动作 | 已提取列表及独立动作，两种文件版本均缺入口。 | 确认列表槽、轨道编码、曲线与骨骼索引，独立数值对照后导入动画并重载。 |
| B08 动作库 | MOTBANK/JMAP/UVAR 已有对应版本判断，MOTTREE 和 MOTPACK 均有真实输入。 | 核对列表来源、重复条目、权重、镜像与变量引用，验证依赖补提、可用动作及离线数据。 |
| B09 状态机 | 两类容器有入口，RE9 的 RSZ 组件及主角动作映射未验。 | 按类型/CRC 对照图节点与边，核实主角、骨架和动作库，再实测可控移动、跳跃。 |
| B10 物理 | 两类链均有入口；毛发、装扮和碰撞关系未验。 | 全量读取链并抽查节点/碰撞数值，实导角色链和 Groom 预设，验证骨骼跟随、发梢动态及固定步长对照。 |
| B11 场景 | SCN.21 有入口，PFB.18 使用游戏专用条件。RE9 的层级、字段和引用尚未验证。 | 盘点类型/CRC 和精确布局，选空、小、嵌套及大场景核对实例、变换与依赖，然后建关卡、保存重载。 |
| B12 灯光 | 只完成场景容器盘点，RE9 灯类型和字段未知。 | 从已核实组件映射类型、单位、方向及颜色，导入后逐灯开关、固定曝光对照。 |
| B13 导入与保护 | 本轮只写提取测试样本，没有生成 RE9 的 UE 资产。 | 用正式库测试 Validate/Import、分格式选项、重导覆盖、同名不同源、取消与部分失败清理，跨进程重载。 |

上游 RE9 项的时间字段为 2026-03-03 03:44:25，压缩大小 342,700,647 字节，解压大小 3,547,511,558 字节，CRC32 为 2214959416。本轮核对了目录元数据，库内容与此 build 的对应关系待验。[NSACloud 原始目录](https://raw.githubusercontent.com/NSACloud/RE-Asset-Library-Collection/main/REAssetLib_directory.json)

本轮无旧 UE 资产需要更新。此次调查没有改变插件能力和 R42 交付要求。
