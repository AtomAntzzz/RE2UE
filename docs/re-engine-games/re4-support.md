# Resident Evil 4 重制版支持页

2026-11-28 本地库补齐角色动作、状态机与里昂、阿什莉的 DLC 装束目录。[目录与安装验收](../acceptance/2026-11-28-local-motion-catalogs.md)

本页对应 [R36 交付标准](delivery-standard.md)，接入起点 `84afb62`，宿主 G004 / UE 5.8 Win64。2026-11-28 实测 Windows Steam App 2050650，Build 22377325，re4.exe 文件及产品版本 1.5.9.0。本页按本机安装内容验收。

## 版本、输入和复核方法

Steam 清单 `appmanifest_2050650.acf` 的 buildid 与 TargetBuildID 一致。安装在 `F:/Program Files (x86)/Steam/steamapps/common/RESIDENT EVIL 4  BIOHAZARD RE4`，目录名中间有两个空格。只读扫描本体 1 包、patch_001–006、dlc 下 11 包，18 个均为 PAK 4.0。按 RE2UE 的顺序处理本体、数字升序补丁、文件名升序 DLC；同路径取后层。路径按 natives/stm 解析。

文件名来自 [Ekey 的 Steam 正式版清单](https://github.com/Ekey/REE.PAK.Tool/blob/6cc78c6082856bd4f08a602f30881aed9cf0e262/Projects/RE4_STM_Release.list)，SHA-256 为 `11880f8bedbf1033d9694eedbf8bd773e307444a475e5568078b36651d592211`。清单中 167,618 个独立路径哈希有 166,954 个在本机包中命中。另有 1,583 个包内哈希没有对应名称。下表数量按命名命中、跨层去重后的路径统计，包括 streaming 和语言路径。

本机证据目录 `F:/Reverse/REEngine/RE4/22377325`。其中 inventory.json 记录每个包的条目、编码与边界检查；workflow.json 记录 77 个独立样本的源路径、获胜包、字节数和 SHA-256。使用独立解包结果与插件输出逐字节比较。重跑方法为设置 RE2UE_TEST_PAK_WORKFLOW 指向 workflow.json，在 G004 运行 RE2UE.Pak.RealGameWorkflow。原始报告在 pak-test/automation/index.json。

## B01–B13 对照表

|编号|能力与真实输入|已执行与证据|适用范围与边界|
|---|---|---|---|
|B01|RE4 上游目录、STM 游戏库|正式十列库 154,021 条。普通启动和 Codex 启动的 G004 均打开同一文件。7,156 张上游图保留，另补 317 张模型图及 61 张场景、动作和视频图，最终共 7,534 张。48 段视频已按有效画幅生成预览。模型可按双语分类与原名检索。[正式库](../acceptance/re4-library.md)|按本机版本交付；sm75_600_00_dl.mesh 和 sm77_621_00_tu1.mesh 保留目录并注明本机缺源。上游目录共有 7,215 个模型图像键，其中 7,213 个有图|
|B02|编辑器浏览和双语交互|普通桌面 G004 的原生面板中英文各实拍一次，搜索同一目标、加入收藏、关闭后重新打开，收藏仍在。[运行记录](../acceptance/re4-library.md)|角色实名覆盖以有证据的条目为限|
|B03|18 个 PAK，跨层选择提取|18 个 PAK 均提供过获胜条目。78 个文件与独立解包一致，含 957,743,697 字节视频。用途筛选 144 项核对通过。[PAK 验收](../acceptance/re4-pak.md)|一个故意写入失败的目标被单独报告，其余 13 个文件成功|
|B04|模型、MDF、高清纹理、PFB.17（5,257）|空目录从 20 个模型补出 525 个依赖。全部 545 个文件共 727,975,434 字节，与独立解包的 SHA-256 逐项一致，0 缺依赖。[数据](../acceptance/evidence/2026-11-28-re4-scenes.json)|样本中两项有多组候选，不能仅凭同名材质槽确定游戏选用的变体|
|B05|MESH.221108797（7,153）、STMESH.221108255（54）|54 个 STMESH、127 个独立影子网格有完整几何对照；另测 25 个边界蒙皮样本。静态和骨骼影子实导并跨进程重载。[模型验收](../acceptance/2026-11-28-re4-models.md)|全库 7,215 项中，7,204 项可导入且有提示；3 项源 UV 无效，8 项缺本机源模型|
|B06|MDF2.32（7,539）、TEX.143221013（44,070）|7,539 个 MDF 含 28,072 条材质、275 个母材质路径。原生读取全部完成，九类表面均有真实输入。另有 3 个 MDF 和 3 个 TEX 与独立解码逐项比对|九类真实网格已独立 D3D12 重载，42 个纹理样本覆盖 29 种形状与格式组合。8 件数值纹理实际从显卡读回，256 层数组的全部采样与源值一致。[材质](../acceptance/re4-materials.md) · [表面细节](../acceptance/re4-surface-effects.md) · [纹理](../acceptance/re4-textures.md)|
|B07|MOTLIST.663（3,736）、MOT.613（455）|3,736 个列表、455 个独立 MOT 全部读取。54,891 个槽位逐项分类，54 种编码、331 个关键帧数值独立核对。真实生成 66 段动画并跨进程重载。[动作验收](../acceptance/2026-11-28-re4-motion.md)|非全权重、骨路径不唯一等槽保留源曲线，部分仅可离线检查|
|B08|MOTBANK.3（857）、JMAP.19（57）|857 个库共 2,728 个条目。空库、非空库和带权重库均实导并在另一进程重载。[动作库验收](../acceptance/2026-11-28-re4-motbank.md)|原游戏运行时的权重混合不在可播放范围|
|B09|MOTFSM2.43（891）、FSMV2.41（8）|891 个 MOTFSM、8 个 FSM 的 60,869 个节点逐文件独立核对，10 份源图离线重载。Leon 演示含 16 段真实动作及 25 个角色映射，已实际移动和跳跃。[状态机](../acceptance/2026-11-28-re4-fsm.md) · [里昂实机演示](../acceptance/2026-11-28-re4-player.md)|场景 /Game/RE4Acceptance/Player/L_LeonMovement 使用 UE 运动逻辑|
|B10|CHAIN.53（177）|177 个 CHAIN 全量对照和 Validate。三个网格自动挂接，逐骨核对胶囊和球。独立进程 120 步摆动 2.226 cm，锚点和对照均为 0。[物理](../acceptance/re4-chain.md)|UE 物理近似。原游戏求解轨迹尚未比对|
|B11|SCN.20（24,550）、PFB.17|24,550 个 SCN、5,257 个 PFB 原生全读，0 结构失败。十个代表关卡实际导入并独立重载，含嵌套入口、历史记录以及有 1,848 节点的大型入口。[场景验收](../acceptance/re4-scenes.md)|保留节点层级及诊断，未实现的游戏控制器、特效等按组件报告|
|B12|SCN.20 内灯光|四种灯光均从游戏场景实际导入。D3D12 固定曝光，改变单灯开关，四组分别有 33,271 至 66,837 个像素变化。[灯光实拍](../acceptance/evidence/2026-11-28-re4-light-pairs.jpg)|投影聚光灯使用 UE 聚光灯近似；此项验收对照单灯照射，不代表整关画面与原游戏相同|
|B13|统一导入服务、源数据保护|已从普通编辑器原生资源卡片拖入内容浏览器，生成静态网格并显式放置，Actor 引用已保存资产。分批同名不同来源曾能覆盖，修复后已实测阻止|不同进程写入后读回 11 个目标，已验取消、失败清理及四类缓存失效。[数据保护](../acceptance/re4-operations.md)|

在 G004 打开 RE2UE 资源浏览器，选择 **RE4**。正式库已绑定到 `F:/Reverse/REEngine/RE4/22377325/source`，默认导入目标是 `/Game/RE4`。可在 `/Game/RE4Acceptance/Player/L_LeonMovement` 运行里昂移动演示，在 `/Game/RE4Acceptance/Materials/L_RE4MaterialLookDev` 查看九类源材质。已有模型或材质需要更新时，在确认目标来源后启用 Override 重新导入。

模型目录中的 8 项缺源，其中 6 项仍有上游预览，另两项既缺源也缺图。三个 UV 无效的源模型带有无法表示的纹理坐标，校验会报告文件名和偏移。里昂完整头部重导后能看到眼球边缘，整眼仍偏灰；逐层开关和原着色器对照将差异定位到角膜反射近似。[逐层实拍](../acceptance/evidence/2026-11-28-re4-surface-effects/eyes-shell-by-shell.jpg)

## 外部资料及证据边界

Capcom 确认这是 2005 年作品的重制版，Steam 对应 App 2050650。Wiki 将 Leon S. Kennedy、Ashley Graham 和 Separate Ways 的 Ada Wong 区分为不同角色和内容，可用于筛选后续名称候选；具体模型归属仍须逐个核实预制体引用或游戏文本。[Capcom 公告](https://www.capcom.co.jp/ir/english/news/pdf/e220603.pdf) · [Steam](https://store.steampowered.com/app/2050650/) · [游戏 Wiki](https://en.wikipedia.org/wiki/Resident_Evil_4_(2023_video_game))

NSACloud 将 RE4 列为模型编辑器和链编辑器支持游戏。资源库目录中 RE4 项的发布时间字段为 2026-04-07 11:39:50，压缩大小 209,691,405 字节，CRC32 为 3739804996；未注明 Steam Build ID。上游的工具支持只作为格式对照。[资源库目录](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/main/REAssetLib_directory.json) · [模型及材质](https://github.com/NSACloud/RE-Mesh-Editor) · [物理链](https://github.com/NSACloud/RE-Chain-Editor)

## 文件位置与统计口径

本机证据目录中的 source 是解包根，按获胜层提取 138,834 个具名文件。source-manifest.jsonl 逐文件记录路径、层号、长度和 SHA-256。集合覆盖模型、材质、纹理、动画、PFB、SCN 和用户数据。影音与未知哈希另计。

最终可安装文件在证据目录的 formal-release/RE4.reassetlib，共 214,319,172 字节。SHA-256 为 `86da722927ef012770322f91a9afdc6b58cba40ed94931538f9c263da429611b`。上游两条仅大小写不同的 volumetricRendering.sdf 记录合并为一条。普通用户与 Codex 启动的编辑器从 `C:/Users/14382/AppData/Local/RE2UE/Libraries/RE4.reassetlib` 读回同一文件，文件 ID 为 `110338190870728958`。两个进程均实测源绑定并验证 CHAIN 成功。

B06 的首轮独立输入在 materials.json，原生结果在 first-native/automation/index.json。同时执行 Chain53Boundaries、ChainSourceOracle 和 Motbank.Reader，四个测试通过。真实模型已在独立编辑器重新打开；材质局部取景、逐槽绑定及对照图见上表 B05、B06。

## 正式构建复验

G004Editor Win64 Development 编译成功，常规启动模块为 `UnrealEditor-RE2UEEditor.dll`。在新进程中从当前用户已安装的正式库重新验证目录与双语查找、20 个按依赖提取的模型，以及全部 7,539 份 MDF 的九类材质统计。三项测试均通过，0 个断言错误，编辑器网络探测记录一次超时。构建日志和结果分别位于本机证据目录的 `build-release-final.log` 和 `release-final-tests/index.json`。材质输出的 SHA-256 与之前独立运行一致。

## 2026-11-29 原生 Groom

本机 Steam build 22377325 的 12 份 STRANDS v20 与 12 份 SBD v7 已逐项验证，支持独立导入及随角色 mesh 生成 Groom。[角色关联、缩略图及已验证范围](../acceptance/2026-11-29-strands-groom.md)

本机 12 款毛发分别使用 3 种源模板，通过原生 Hair 母材质生成 MR 和可编辑的 MI。装扮物理采用 5 个子步、5 次迭代。11 个装扮声明 30 个随骨骼运动的胶囊，可生成 Groom 专用碰撞资产。[毛发材质与物理记录](../acceptance/2026-11-29-strands-groom.md#毛发材质和物理)
