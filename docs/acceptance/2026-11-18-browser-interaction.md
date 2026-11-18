# 荒野资源浏览器的收藏、集合与多选筛选

2026-11-18，G004 正常渲染的 UE 5.8.4，编辑器 PID 33540。以下结果来自实际界面。正式库和三项小库分别验证，版本与来源沿用[三游戏界面验收](2026-11-18-three-game-library-ui.md)。

| 操作 | 实际结果 |
| --- | --- |
| 打开先前在 PID 96520 收藏的荒野分类 | 点收藏栏的 STMESH Files 后切到 MHWILDS_Local，路径与类型正确，底部显示 293 项。[截图](evidence/2026-11-18-browser-interaction/wilds-favorite.jpg) |
| 打开同一旧进程创建的集合 | 集合随所属正式库加载，点击 RE2UE_ThreeGame_Acceptance 后只显示原先加入的 it8002_0000_0.stmesh。[截图](evidence/2026-11-18-browser-interaction/wilds-collection.jpg) |
| 荒野小库按类型多选 | 初始含 MESH、MDF2、TEX 各一项。依次勾选 mesh 和 tex，两个筛选标记同时可见，留下 Wilds Sample Mesh 和 st001_a14_10_nrro.tex，MDF2 消失。[截图](evidence/2026-11-18-browser-interaction/wilds-types.jpg) |

实际使用浮动资源浏览器时，选择 G004 主窗口作为输入目标，在其截图中点击资源浏览器的弹出项，可以保持菜单可用。直接以浮动窗口为输入目标时，本机工具可能先关闭弹出层。验收按结果区的真实内容判断。

本节三项均通过。类型多选只验证上述组合。旧资产无需更新，本次补验沿用现有交付标准。

## 鬼武者和荒野小库缩略图

同一进程中对两个小库各点击一次 Render Missing Thumbnails。每库仅有一个模型，均生成 1 张、已有 0、跳过 0。关闭维护窗口后，两张浏览器卡片实际显示生成的模型预览。源目录均使用 stm 平台。独立进程重载本节两张图片尚待补验。

| 游戏与样本 | JP2 字节 | SHA-256 | 界面证据 |
| --- | ---: | --- | --- |
| 鬼武者 it143_0010_00.mesh | 16386 | 9dc793a4136f988c20e3acc03fdebcbe7bed608f6e8bb7a4652360dccb06bfd8 | [生成统计](evidence/2026-11-18-browser-interaction/oni-render.jpg) · [模型卡片](evidence/2026-11-18-browser-interaction/oni-card.jpg) |
| 荒野 st101_a08_01.mesh | 16378 | 9c87b486ec7111c5b20c5a199730fe0d63a599c779a7b544ee52c2f31008e304 | [生成统计](evidence/2026-11-18-browser-interaction/wilds-render.jpg) · [模型卡片](evidence/2026-11-18-browser-interaction/wilds-card.jpg) |

两库使用原有验收目录。在鬼武者维护窗口中输入提取目录后按 Enter，平台从 Choose Platform 更新为 stm，生成按钮随即可用。旧库可以补生成缺少的模型预览，材质效果仍按专门的渲染报告验收。

## 三作内容浏览器拖入与关卡放置

将每作的模型卡片拖到 UE 内容浏览器，实际弹出的菜单显示原路径与平铺导入两个目标。选择平铺导入，每次均输出到当前文件夹 `/Game/RE2UE/ThreeGameAcceptance/UI_Drop_20261118`。随后分别在模型卡片右键菜单点击“Import and place at the current level origin”。全部操作在同一空白临时关卡进行。[拖入菜单](evidence/2026-11-18-browser-interaction/wilds-drop-menu.jpg)

| 游戏 | 拖入生成的模型 | 关卡中生成的实例 | 任务结果 |
| --- | --- | --- | --- |
| 荒野 | SM_st101_a08_01 | StaticMeshActor | [拖入](evidence/2026-11-18-browser-interaction/wilds-drop-result.jpg) · [放置](evidence/2026-11-18-browser-interaction/wilds-place-result.jpg) |
| 鬼武者 | SK_it143_0010_00 | SkeletalMeshActor | [拖入](evidence/2026-11-18-browser-interaction/oni-drop-result.jpg) · [放置](evidence/2026-11-18-browser-interaction/oni-place-result.jpg) |
| PRAGMATA | SM_sm26_008_09 | StaticMeshActor | [拖入](evidence/2026-11-18-browser-interaction/prag-drop-result.jpg) · [放置](evidence/2026-11-18-browser-interaction/prag-place-result.jpg) |

六个任务各报告导入 1、警告 1、失败 0。PRAGMATA 的日志显示按材质名找到同目录的共享 MDF，还列出了表面近似处理。三次放置后，场景大纲中出现三个模型，读取其坐标均为 (0, 0, 0)。又从内容浏览器目标目录逐个加载对应模型，三项均成功。临时关卡未保存。[PRAGMATA 日志](evidence/2026-11-18-browser-interaction/prag-place-log.jpg) · [场景截图](evidence/2026-11-18-browser-interaction/placed-actors.jpg) · [实例与资产路径](evidence/2026-11-18-browser-interaction/placed-actors.json)
