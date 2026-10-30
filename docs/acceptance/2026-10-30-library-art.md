# 安装窗口官方图片验收（2026-10-30）

用户要求按 UE 原生 Add Content 分开卡片图和详情图，并明确批准用脚本精确裁切。原生 `SAddContentWidget` 分别读取 `GetIconBrush()` 与 `GetScreenshotBrushes()`；本次每库一张详情图，不增加轮播。

## 已修改

- 全部 16 个库配置 `Thumbnail` / `Screenshot`，分别读取 256×256、800×450 PNG；显示为左侧方形卡片和右侧 400×225 详情。
- 共 14 款游戏、28 个文件；RE2、RE3 的 RT / DX11 版本共用游戏图片。素材来自 Capcom France 对应游戏页，详见 [来源与裁切记录](../../Resources/Libraries/sources.json) 和 [重建方法](../../Resources/Libraries/README.md)。不是 AI 重绘，也没有更换原图中的 logo 字样。
- 删除 PreviewImage / PreviewMember、旧通用 SVG，以及安装窗口从库包解码 JP2 的逻辑。安装前后图片相同；资产浏览器自身的缩略图缓存保留。
- 图片使用现有 Slate 动态图片 Brush 读取本地文件，没有新模块依赖或运行时网络图片服务。

## 验证证据

证据目录：`Saved/Acceptance/2026-10-30-library-art/`。

- `build.log`：最终构建 Succeeded。
- `test-download-index.json` / `test-download.log`：下载元数据、完整性、本地状态 3 项通过，0 警告/失败；没有重新执行真实网络下载。
- `visual-report/index.json`：渲染模式 D3D12 的 InstallerVisualFixture，最终 1 项通过、0 警告/失败；截图 `ui/fixture-*.png` 覆盖六种合成状态，`ui/<库ID>.png` 覆盖全部 16 个库的选择、滚动和详情图片。这些截图是测试状态，不代表相应库已经安装。
- `ui/actual-installed.jpg`：重新打开正常编辑器后，真实 DD2 已安装状态仍显示官方双图；其他库显示可下载。窗口已留给用户查看。
- `config-images-check.txt`：16 组配置路径有效，28 张 PNG 解码成功，尺寸符合要求。
- `art-contact.png`：28 张成品图总览，已人工查看原图及成品构图；MHS3 上下各裁 14 像素，其余保留完整构图后等比缩小。

本次验证图片加载和切换，不扩展导入支持，不改变库安装清单，也不替代 U6 尚未闭合的全组件视觉矩阵、真实更新及完整拖放回归。

## 后续库预留素材

按用户追加要求，已制作《鬼武者：剑之道》官方方图 `ONIWOTS_Thumbnail.png`（256×256）及详情图 `ONIWOTS_Screenshot.png`（800×450），来源与原图 SHA-256 已追加到 sources.json。已检查原图及成品，验证 PNG 格式和尺寸；没有新增库配置或运行时代码，因此本项未重新编译、未做 UE 新库窗口验收。现有 16 库保持不变，资源目录包含预留图共 30 张 PNG。

## 追加：Screenshot 改用 Steam 商店主图（首次替换，补边已由下项取消）

用户最新要求覆盖前述 Screenshot 来源：全部 15 张详情图改用各游戏 Steam 商店页 `img.game_header_image_full` 的实际 `src`，包含 ONIWOTS 预留。Thumbnail 仍是原 Capcom 官方方图，未重新生成。RE2/RE3 的版本继续共用图片；MHRSB 使用 Sunbreak 页面，与原有素材主题一致。

原图均为 460×215。保留完整构图及 logo，等比缩放到 800×374，上下各补 38 像素 RGB(26,26,26)，输出现有 800×450 PNG。来源页面、选择器、URL、SHA-256、裁切框和留边色记录到 sources.json。重建脚本支持 `--role Screenshot`，原图缓存名称包含源哈希，避免新的来源误读旧缓存。

本次证据位于 `Saved/SteamLibraryArt/`：

- `*.html`、`pages.json`、`*_Screenshot.jpg`：15 个实际商店页面、提取结果及原图；没有拼接猜测图片 URL。
- `sources-before.json`、`thumbnails-before.json`、`verification.txt`：15 张详情图的 URL 与 HTML 指定元素一致，原图哈希、PNG 尺寸和缩放后像素检查通过；15 张 Thumbnail 的来源记录与文件 SHA-256 均与修改前相同。
- `screenshots-contact.png`：已查看全部 15 张成品，没有裁掉标题或拉伸构图。
- `ui-dd2.jpg`、`ui-mhwilds.jpg`：在当前 UE 编辑器重新打开下载窗口，确认 DD2 与 Monster Hunter Wilds 的 Steam 主图加载和切换正常，左侧官方方图保持原样。没有逐库重新执行窗口验收；ONIWOTS 仍只是预留图片。

本次没有修改 C++ 或库配置，没有重新编译、执行导入测试，也没有将历史测试结果当作本轮回归。

## 追加：恢复原图尺寸并调整 UI（本节 UI 比例已由下项调整）

用户明确要求取消扩展黑边、保持原图尺寸。全部 15 张 Screenshot 现为 460×215 PNG，直接保留下载 JPEG 解码后的完整像素，不再裁切、缩放或补边。sources.json 删除留边参数并记录原尺寸，重建脚本移除补边步骤；15 张 Thumbnail 未改动。

`SRELibraryInstaller` 的 Screenshot Brush 同步改为 460×215，详情显示从 400×225 改为 400×(215/460×400)，即约 400×187；标题和说明随实际图片高度上移。没有增加依赖、配置或图片处理服务。

证据目录 `Saved/Acceptance/2026-10-30-steam-native-size/`：`build.log` 构建 Succeeded；`images-check.txt` 验证 15 张 PNG 尺寸、逐像素与原图一致，以及所有 Thumbnail 哈希未变；`ui-dd2.jpg` / `ui-mhwilds.jpg` 是编译后重开编辑器的实际窗口，已确认无补边、无拉伸、切库正常，标题没有保留旧图片高度的空隙。本项未重新运行自动化或导入回归，不将历史测试计入本轮验证。

## 追加：固定 16:9、居中填满及窄窗口裁切（16:9 已由下项取代）

用户最新要求只调整 UI：保留原尺寸 PNG，预览框固定 400×225（16:9），按原比例撑满高度并居中裁掉左右；窗口空间不足时保持内部布局尺寸，裁掉超出显示区域的部分，不挤压或缩小图片。

已核对 UE 5.8 `SScaleBox.cpp`：`ScaleToFill` 使用两轴缩放比的较大值并自动裁切；`None` 保持缩放为 1，非 Fill 对齐安排子组件时不受父尺寸夹紧。实现为外层 `SScaleBox(None, Left, Top, ClipToBounds)` → 固定 400×225 的 `SBox` → `SScaleBox(ScaleToFill, Center, Center)` → 原尺寸 `SImage`。不引入自定义布局类、配置或图片缓存。

证据目录 `Saved/Acceptance/2026-10-30-steam-cover/`：

- `build.log`：构建 Succeeded。
- `images-check.txt`：全部 15 张 Screenshot 仍与下载原图解码像素一致，15 张 Thumbnail 哈希未变。
- `wide.jpg`、`narrow.jpg`、`narrow-short.jpg`：实际窗口分别约 906×540、606×540、606×310（含窗框）；预览人物、logo 的大小与比例不变，右侧及底部超出区域被裁掉。正常窗口显示 400×225 的居中裁切画面。

本项验证构建、实际窗口布局及源图不变，未重新运行自动化或导入测试。

## 追加：固定原图预览框、纠正 Rise 主图

用户最新要求取代 16:9 居中裁切：预览框固定 460×215，直接按 Steam 原尺寸显示，不再使用 ScaleToFill。保留外层 SScaleBox::None，空间不足时不挤压图片。详情栏按 480 固定宽度分配，容纳原图及滚动条；左侧卡片使用剩余宽度，默认窗口仍为 900×500。

MHRSB 的 Screenshot 来源纠正为 Monster Hunter Rise 本体商店页（Steam app 1446780）的 `img.game_header_image_full`，替换误选的 Sunbreak DLC 主图。原图为 460×215，直接转换为 PNG；来源页面、URL 和哈希已更新。Thumbnail 保留原有方图，其余游戏的 Screenshot 也未改动。

证据目录：`Saved/Acceptance/2026-10-30-steam-rise/`。`rise.html` / `rise-header.jpg` 保存实际页面及主图；`images-before.json` / `images-check.txt` 确认只有 MHRSB_Screenshot.png 改动，其余 29 张 PNG 哈希相同；PNG 与下载 JPEG 解码后的像素一致。最终 `build.log` 构建 Succeeded。本项未运行自动化或导入回归。

最终构建后重开编辑器，`ui-dd2.jpg` / `ui-rise.jpg` 已确认默认窗口完整显示 460×215 原图、无补边或居中裁切，切换到 Rise 后显示本体主图。默认宽度下左侧卡片为三列，为右侧完整原图留出空间。本轮没有重新实测极窄窗口；固定预览布局与外层不缩放设置保留。
