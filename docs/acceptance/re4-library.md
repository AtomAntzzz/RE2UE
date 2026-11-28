# RE4 正式库与资源浏览器

Resident Evil 4，Steam build 22377325，Win64/stm，G004 / UE 5.8。本机正式包是 [RE4.reassetlib](<F:/Reverse/REEngine/RE4/22377325/formal/RE4.reassetlib>)，SHA-256 为 `473aa46a287e8d7f4b3d94c0843b88982f4bc6e25d4f0a3210e0fdb7b10802d0`。源绑定为 `F:/Reverse/REEngine/RE4/22377325/source`，目标为 `/Game/RE4`。

## 目录、分类与原图

NSACloud 上游目录共 154,022 行。规范化路径、平台、语言和版本后，`systems/shader/volumetricrendering.sdf` 有两行仅大小写不同的相同记录，本机七列版本库保留一条。正式十列目录保留全部 154,021 个有效条目的原路径、显示名、标签、平台、语言和源版本。目录基线 `packedAssetCat_RE4.zst` 解压后与 TSV 字节一致。白名单补入 `mot` 与 `fsmv2`，相应目录含 455 和 8 条。白名单控制可见类型，各格式实导另按对应能力验收。[正式包与逐项核验](evidence/2026-11-28-re4-library.json)

目录有 7,161 条 MESH 和 54 条 STMESH。7,215/7,215 个模型具有中英文分类，覆盖 47 个目录；6,786 个保留上游人工分类，428 个空分类和 1 个通用 STMESH 分类依据实际路径细分为界面、光照、代理、特效、渲染或开发测试。157 个已有角色名分类的模型增加中英文角色检索词，41 个已有武器名的模型增加中文检索别名。每个模型可检索原文件名。中文是资源浏览器用的翻译，保留 NSACloud 英文显示名，包括尚未定名的 `UNKNOWN`。

角色与物件归属另核对 5 个实际 PFB17 的启用 Mesh 组件以及 5 条 SCN20 资源表引用。例：`cha000_00.pfb.17` 的对象 0 指向上游归在 Leon 的 `cha000_00.mesh`；手提箱的 `ac_itemmodel_sm72_505.pfb.17` 解析到上游命名 SG-09 R 的 `wp4000_00.mesh`，事件 `cse130/flow/fl00/props.scn.20` 也明确列出该模型。场景资源表只证明引用关系。身份来源、模型路径、预制体对象和源文件校验值在验收 JSON 中保留。

包内 7,473 张 JP2，包括逐张与上游原件比对相同的 7,156 张，以及从本 build 模型渲染的 317 张。两个仅有旧目录行的模型没有当前源文件。模型图覆盖 7,213/7,215，上游图均予保留。另对 6 张原图和新渲染做左右方向检查。[模型补图与对照](re4-thumbnails.md)

[正式库制作脚本](../../scripts/build_re4_catalog.py) 接受已去重的七列库、317 张渲染图所在目录、一个新包输出路径、审计输出路径。依赖 Python 和 `zstandard`。生成时核对原成员、图像成员和 packed TSV。

## 两种启动方式

先从普通 Windows 桌面启动独立 G004 进程安装正式包，校验其 SHA-256 后，把本任务原先安装的 Codex 缓存副本移入 `Archived-RE4-22377325`。旧版本的 SHA-256 为 `15d849ae37b830ab80aa21b3857dab1f3f88e04d9a2c9cf3ca1b7a993d14cd8e`，保留[安装前七列包](<F:/Reverse/REEngine/RE4/22377325/RE4.reassetlib>)。随后由 Codex 另起 G004 读取。两个进程通过文件句柄检查，均打开 `C:/Users/14382/AppData/Local/RE2UE/Libraries/RE4.reassetlib`，文件 ID `55732045388897489`，大小 213,389,895 字节、SHA-256 相同，均无应用缓存重定向。普通进程 PID 46176，Codex 进程 PID 5492。两者分别用正式绑定提交 `ac3400_10.chain` 的 Validate，均返回 Validated。

现有项目重开资源浏览器后可查看新目录和图片。安装包和绑定的变化不要求覆盖重导现有 UE 资产。

## 普通 Windows 启动的浏览界面

从桌面会话以原生 D3D12 启动 G004，运行 `RE2UE.RE4.Library.FormalCatalog` 和 `RE2UE.RE4.Library.Browser`，两项均通过，0 个测试错误。资源浏览器读取已安装的正式包；原生检索验证“里昂”“红九”“Red9”和原文件名均可找到对应模型，MESH 与 STMESH 筛选返回 7,215 项。在真实 Slate 面板切换语言后，分别进入“武器/手枪”与 Weapons/Pistols，使用面板搜索框输入“红九”与 Red9，网格均显示 1 张有缩略图的卡片。收藏后关闭面板并重新创建，在新面板确认手枪目录仍在收藏；测试只撤回本次新增的收藏。截屏已逐张查看。[中文界面](evidence/2026-11-28-re4-browser-zh.png) · [英文界面](evidence/2026-11-28-re4-browser-en.png)

## 内容浏览器拖放与显式放置

普通桌面 G004 的 D3D12 测试 `RE2UE.RE4.Browser.DropAndPlace` 通过，0 个测试错误。测试从 Props 目录选中真实 `sm23_352_00.mesh` 卡片，模拟左键拖动，由内容浏览器检查目标文件夹可接受该操作，再调用平铺导入回调。结果保存在 `/Game/RE4Acceptance/Operations/BrowserDrop/SM_sm23_352_00`。随后走资源浏览器的显式放置入口，在编辑器世界找到引用同一已保存网格的 StaticMeshActor，任务报告 “Static mesh placed”。本项覆盖原生拖动操作、目标检查、平铺回调和显式放置；未人工点选拖放弹出菜单。
