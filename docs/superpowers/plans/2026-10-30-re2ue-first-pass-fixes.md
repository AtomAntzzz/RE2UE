# RE2UE 下一阶段：原生界面对齐与首轮遗漏修复

> 状态：用户已明确要求“开始实施计划”，2026-10-30 R0–R5 已写入实现，R6 交互验收尚未全部闭合。详见 [本轮实施验收](../../acceptance/2026-10-30-fixes.md)。使用 `superpowers:executing-plans`，逐项保留验证证据；下方未勾选项仍须通过相应行为和原生窗口验收，不以代码已写或构建成功替代完成。

**目标：** 重点对齐 UE Content Browser 和 Add Content to the Project 的样式与适用交互，按 NSACloud 白名单筛选可见类型后构建已整理的库分类树，并补齐原 R1–R5 的浏览、下载、验证、映射与任务反馈；不扩展游戏格式范围。

**架构：** 继续使用现有 Slate 浏览器、库服务和 URE2UESubsystem。来源解析在工作线程，UE 映射检查及编辑器操作在主线程。复用现有请求、结果、配置文件和原生 Asset Registry/Content Browser API，不另建任务或依赖图框架。

**技术：** UE 5.8.1 / G004、C++/Slate、现有自动化测试与原生窗口验收。下文 `Private/`、`Public/` 均相对于 `Source/RE2UEEditor/`。

**依据：** [2026-10-30 逐项复核](../../acceptance/2026-10-30-drawing-audit.md)、原始 Excalidraw 及已批准 S1–S12。下文“已确认缺口”来自原需求或可达的当前错误，“建议”是尚待执行确认的最小处理方法。

## 本次变更、既有需求与方案建议

| 性质 | 内容与边界 |
| --- | --- |
| 既有已确认需求 | 自建 Slate/FAppStyle 扩展浏览器；左树与资产区、无常驻右详情；Add / Validate / Import / Flat Import；名称/源路径搜索、类型/分类/标签/可用状态筛选；下载窗口参考 Add Content；R1–R5 漏项仍须补齐 |
| 用户本次变更 | 前端样式和适用功能对齐作为本轮重点；归并多余按钮/输入框；目录树显示整理后的 library 分类，后续明确要求一并复刻 `fileTypeWhiteList` 类型隐藏；阅读 Add Content 所属源码后复刻窗口结构与样式；资产悬浮 Tooltip 也按 UE 原生专用信息窗复刻，不只补文本字段 |
| 明确替换的旧约定 | 画布 1.1 原文“下级从索引中的原游戏路径构建目录树”被本次要求替换为 TSV Category 分类树；1.2 的目录搜索范围随之改为分类范围；旧 S3“未知类型可浏览”改为只有通过库白名单的类型可浏览，白名单不等于解析器支持。旧 S3 稳定键/来源定位、S8 原路径导入规则不改，不能把分类路径用于磁盘或 UE 输出路径 |
| 本计划建议，随整版计划确认 | 具体按钮迁移位置、筛选菜单/已启用条件、可点击分类路径、卡片视觉细节、未分类条目置于库根、单张本地预览图，以及下列验收尺寸。它们是最小实现方案，不声称用户逐项指定过 |
| 明确不随样式扩展 | 不因参考窗口有按钮就复制全部能力；不增加收藏/集合、多实例、资源编辑、列表/列视图、历史前进后退、预览轮播或新配置体系。结果窗口内一键重试暂不列必做，保留现有显式重跑 |

**已核对的方案选择：** 继续现有自建 Slate 视图，复用公开控件和原生样式，保留现有索引、下载及操作服务。直接嵌入原生 Content Browser 会改变已批准的外部索引路线；直接嵌入 Add Content 的私有控件则携带 Feature Pack 安装业务。两者均不采用，也不复制整个引擎模块。这里的“复刻”指可见布局、视觉状态和适用交互，不是另建一套业务后端。

### 源码与真实数据依据（实施前只读调查）

以下“当前”“现有缺口”描述调查时基线；实施后的事实以末尾实施记录和当日验收为准。

引擎根从 `F:/UEProject/G004/.ue-py-config.json` 的 `engine_root` 读取，以下引擎路径相对该根。记录的是本机 UE 5.8 源码事实，不是本轮 GUI 验收结论。

| 依据 | 已确认事实与使用方式 |
| --- | --- |
| `Source/Editor/ContentBrowser/Private/SContentBrowser.cpp`：`CreateToolBar`、`CreateNavigationToolBar`、`CreateAssetView`、`CreateLegacyAssetViewWidgets`；`Menus/ContentBrowserMenus.cpp` | 原生工具栏、导航路径、资产搜索、筛选入口和 Settings 分工明确；源码同时有新/旧样式分支，实施时以 G004 实际显示为视觉基准，不给 RE2UE 增加双风格兼容开关 |
| 同目录 `SPathView.cpp`、`SAssetView.cpp`、`SFilterList.cpp`、`ContentBrowserStyle.cpp` | 树节点/资产选中态、缩略图、条目数量、筛选状态与菜单的参考；不能把依赖原生资产数据的私有控件直接套在外部索引上 |
| `Source/Editor/AddContentDialog/Private/SAddContentDialog.cpp::Construct` | 窗口标题正是 Add Content to the Project；默认 900×500、可调整大小、无最小化/最大化；`Brushes.Panel` 背景，外层水平留白 10 |
| 同目录 `SAddContentWidget.cpp`：`Construct`、`SGenericThumbnailTile`、`CreateContentSourceTileView`、`CreateContentSourceDetail` | 左侧单选图片网格、右侧可滚动预览详情、中间 2px 分隔线、底部独立操作栏与右对齐主按钮；卡片基准图片 102×102、槽 102×153。`ProjectBrowser.ProjectTile.*`、`ProjectBrowser.TableRow`、`SPrimaryButton`、`DialogButtonText` 可作为明确样式依据 |
| `F:/Reverse/REEngine/NSACloud/RE-Asset-Library/modules/asset/re_asset_operators.py`：`createBlenderCatalog`、`WM_OT_ImportREAssetLibraryFromCatalog` 内建分类和 `asset_data.catalog_id` 赋值 | 从 TSV 第三列 Category（首尾去空白、以 `/` 分层）生成 Blender catalog；File Path 另存为源路径，不能混用 |
| `Private/Library/REAssetLibrary.cpp::ParseCatalog/Query/ReadCache` → `SREAssetBrowser::BuildTree/Refresh` | 当前 Category 已读取且已缓存；树和查询却依赖 `FPaths::GetPath(Entry.Path)`。仅需更改浏览范围与派生分类树，不需新数据格式、重新下载或 Blender 运行依赖 |
| 本地 `docs/superpowers/plans/evidence/2026-10-29/DD2.reassetlib` | 239,411 条，121 个不同 Category 值（含空值），29 条空分类；B `wp05_009.mesh` 在 `Equipment/Weapons`，A `sm82_025_00.mesh` 在 `Items`。这是本轮读包核对，不是新导入测试 |

**类型范围：用户已明确变更。** 本版采用 NSACloud 的 `GameInfo.fileTypeWhiteList`，替换上一版“不跟随白名单”的建议及旧 S3 无条件展示未知类型的约定。`loadREAssetCatalogFile`（`re_asset_operators.py:583`）按 File Path 的小写末尾扩展名匹配白名单，空数组表示不限类型；`WM_OT_ImportREAssetLibraryFromCatalog`（`:805`）先过滤条目、再从剩余 Category 建树。缺失/类型错误的字段不是空白名单，库输入边界明确报错，不静默显示全库。

真实 DD2 包白名单为 `mesh/chain2/chain`：原始 239,411 条 → 浏览可见 **9,726 条**（9,425 mesh、292 chain、9 chain2），隐藏 229,685 条；可见条目有 23 个 Category 值（含空值）、24 个分类树节点（不计库根）、29 条空分类、0 个平台/语言变体条目。这是实施前只读脚本对 TSV 的统计；实施后同一数量已由 RE2UE 自动化验证。

保留完整索引和 `ByKey`，只从浏览集合排除非白名单类型；原因是现有自动化按显式稳定键查 `ByKey`，已有独立 TEX 导入及纹理依赖转换不应因 UI 隐藏被删除。DD2 浏览器不再提供 TEX 条目的搜索、选择或拖放入口；现有显式 API/控制台 TEX 导入与依赖读取继续可用，不新增“显示全部类型”开关。chain/chain2 可以浏览，但当前解析器不支持时仍按原有 Validate/Import 返回不支持，不能以白名单冒充新增格式支持。

## 全局约束与审查重点

- 使用 Reverse 已有解压文件；3.2 完整配置/解压、3.3 创建新库及其他已排除能力继续延期。
- 保留单 Tab、Override 开关、现有格式支持和导入路径规则；直接使用 `UAssetImportData::Update()`，允许引擎原生 MD5。不新增逐依赖指纹、内容去重或哈希配置开关。
- 只校验实际边界：库输入、来源文件、映射对象与安装提交。普通浏览和 Tooltip 不解析完整模型、不加载所有映射 UObject、不在每帧全库检查。
- “来源可用”“可以导入”“已生成 UE 资产且映射有效”分别表达；源文件检查通过不能清掉部分覆盖失败留下的疑点。
- 每项先补能暴露真实问题的行为测试，再写最小修复。纯布局用原生窗口检查，不添加仅复述控件结构的测试。
- 验收时逐项核对原画布，不以构建成功或整套测试通过替代交互要求。完成标准是需求、实现、证据三者一致。

## R0. 主浏览器样式与功能入口对齐（本次新增重点）

**修改文件：** `Source/RE2UEEditor/Private/UI/SREAssetBrowser.h/.cpp`；只有实际使用新的公开控件所属模块时才调整 `Source/RE2UEEditor/RE2UEEditor.Build.cs`。行为测试复用 `Private/Tests/REIntegrationTests.cpp`；不新建通用 UI 框架或整套样式库。

**对照后的修改清单：**

| 区域 | 现有问题 | 本版拟定行为 |
| --- | --- | --- |
| 主工具栏 | 普通文本按钮平铺，绑定/更多操作/Override 与四个主动作挤在一行 | 按原生紧凑工具栏的图标、字号、间距和分隔组织 Add / Validate / Import / Flat Import；按钮可用性由 R4 负责 |
| 额外操作 | “更多操作”重复资产右键菜单；“绑定已有目录”长期占主工具栏 | 删除顶栏重复入口，保留已有右键重查、打开、导入并放置；最小绑定放当前库根右键及 Add → Unpack，未绑定提示直接打开同一 `BindSource` 对话框；明确它只是 S2 已有目录绑定，不是 3.2 |
| Override | 是已批准的导入选项，不能因原生没有而删掉 | 移到 Settings 中明确的“导入选项”组，继续用现有偏好持久化；Import/Flat Import 的提示及任务结果写明当前覆盖状态，避免隐藏关键写入行为 |
| 搜索与筛选 | 一行主搜索外，又有类型、分类、标签三个常驻输入框；可用性复选框独立散放 | 保留一个资产名称/源路径搜索框；类型、分类、标签和已知本地可用移入 Filters 菜单，并显示可清除的已启用条件；类型/分类/标签值仅取通过白名单的浏览集合元数据，不增加搜索语言。分类树决定范围，筛选只在该范围缩小结果 |
| 导航与目录 | 底部拼接范围文字，缺少可操作的当前路径；树只有文字 | 在原生导航位置显示“库 / 分类 / 子分类”的可点击路径；树用原生文件夹图标、缩进、行高、悬浮及选中态。树选择、路径导航、双击文件夹用同一浏览范围；不添加第二棵原始目录树或目录模式开关 |
| 递归与排序 | 主搜索旁独立“递归”和“排序 ↑↓”按钮 | 递归移入 Settings 的搜索选项，默认开启沿用 S12；排序按原生新样式改为搜索框后的图标下拉入口，保留现有路径升/降序。上一版“排序移入 Settings”是建议，本版按源码更正；不增加多字段排序系统 |
| 资产区 | 固定 160×190 的裸缩略图与多行文字，缺少完整的卡片视觉层级 | 按本机原生 Tile 的背景、边框、选中/悬浮、字体、名称省略和文件夹外观对齐；继续虚拟化显示并复用 `FREThumbnailCache`，保留轻量状态及 Tooltip；设置中提供缩略图尺寸调整，不增加模型实时预览 |
| 底部与窗口缩放 | 底部主要显示查询毫秒，窄窗顶栏挤压 | 底部以结果数量、选择数量和当前任务/错误为主；计时留日志/验收；原生式菜单和溢出排布适应窄窗，分隔条可调，控件不覆盖或截断主动作 |

### R0 源码到修改点的逐项对照

以下位置均相对 `Engine/Source/Editor/ContentBrowser/Private/`，行号为本机 UE 5.8 当前源码。上表中的绑定/Override 迁移是 RE2UE 业务安排；下表才是原生可见结构和样式的直接依据，不能混称为原生已有 RE 操作。

| 原生源码定位 | 原生行为 | 对应 RE2UE 修改 |
| --- | --- | --- |
| `Menus/ContentBrowserMenus.cpp:114`，`SContentBrowser.cpp:691` | 注册 `ContentBrowser.ToolBar`，新样式 `SlimWrappingToolBar`；Add 为 `SPositiveActionButton` + `Icons.Plus`，而非普通文字按钮 | `Construct` 的第一排改紧凑原生工具栏，Add 保留主动作样式；其余三个命令替换原功能，不复制 Save All/Fab |
| `SContentBrowser.cpp:995`、`:1046`；`Menus/ContentBrowserMenus.cpp:328`、`:370`、`:438` | 一个资产搜索框、独立 Filters 菜单、已启用筛选条件；搜索延迟发送输入通知；新样式搜索区域随宽度伸缩/换行 | 去掉类型/分类/标签三常驻输入框，合并为菜单+条件；搜索仅作用于白名单及当前分类，输入过程中采用现有 Slate 延迟通知属性，不新增任务调度器 |
| `SContentBrowser.cpp:1061`，`Menus/ContentBrowserMenus.cpp` 的 Path 区域 | 新样式使用 `SNavigationBar`，路径点击与导航处理分开；路径按钮按 24px 工具栏对齐 | 将状态行里的路径变为可点击分类路径，并同步树/列表；仅保留已规划导航，不照搬原生历史记录/路径编辑等全部功能 |
| `SPathView.cpp:2192` → `SourcesViewWidgets.cpp:90`；`ContentBrowserStyle.cpp:55` | `STableRow` 内承载 `SAssetTreeItem`，关联展开/选中/文字高亮；根/子项字体与文件夹开闭图标由原生样式定义 | `MakeDirectory` 补同类图标、行内排布及展开选中态，用 Category 路径作为数据，不移植重命名/删除行为 |
| `AssetViewWidgets.cpp:2514`、`:3062`、`:3114`、`:3147`；`SAssetView.cpp:1296` | `SAssetTileItem` 区分文件夹、图片、名称区与边框；`ContentBrowser.AssetTileItem.*` 根据普通/悬浮/选中/选中悬浮取对应背景；缩略图尺寸影响排布 | `MakeTile` 复刻这些视觉层级与状态，继续使用预生成 JP2；不能只调用 `SImage` 加几行文字就算原生对齐 |
| `Menus/AssetViewMenus.cpp:241`、`:390`、`:576`；`SContentBrowser.cpp:3509` | Settings 有缩略图尺寸及递归过滤；新样式在搜索框后注册 Sort 图标菜单，用 `Icons.SortDown/SortUp` 表示方向 | 缩略图尺寸/递归归 Settings，排序用原生位置的图标下拉；只实现现有路径升降序，不复制原生全部设置 |
| `SContentBrowser.cpp:3550` 起；`SAssetView.cpp:1601` 起 | 新/旧样式容器排布和底部数量显示有差异；新样式支持工具栏换行，旧样式底部有数量文字 | 以 G004 当前实际样式核对间距和数量位置；显示可见/筛选/选中条目数，不把 239,411 原始索引数当可见数；窄窗不挤成多排无分组按钮 |

样式访问继续优先使用 `FAppStyle` 的字体、颜色和 `ContentBrowser.AssetTileItem.*`；工具栏另有注册名为 `ContentBrowser` 的样式集（`ContentBrowserStyle.cpp:15`），不假设它所有键都属于 FAppStyle。需要时通过公开样式注册表取得已注册样式，不 include/移植引擎 Private 类，不新建完整皮肤系统。视觉最终一致性仍需实施时并排窗口验收，实施前仅完成源码比对；本轮已完成部分窗口对照，具体范围见当日验收。

**接口约束：** UI 改排布继续使用 `FRELibraryQuery`、`SelectionRequest`、`RunSelection`、`BindSource` 和 `SelectionMenu`，不新增第二套命令服务。分类范围来自 R5。表格中调整入口是建议方案；原本已确认的操作不能随按钮清理消失。Filters 中“分类”与左树不是两种目录模式。

- [ ] 实施前在 G004 打开原生 Content Browser，记录实际样式、菜单/搜索/路径位置、主题和 DPI，与 RE2UE 同尺度截取对照图；源码存在不等于视觉验收。
- [x] 实现上述布局及入口迁移；筛选、递归、排序仍调用现有查询，元数据选项在库加载后从白名单浏览集合建立，不在每帧重算。
- [ ] 行为验证：菜单筛选与相同白名单/分类范围的等价查询返回同一结果；清除条件恢复当前分类结果；重查/打开/放置/绑定仍可达；更改 Override 后实际请求值与提示一致。
- [ ] 原生窗口检查约 1200×700 和 800×500（可用区域、同 DPI）下的默认/悬浮/选中/禁用状态、长名称、滚动与缩略图大小；重复选择、范围和拖放回归，不用控件结构断言代替截图。
- [ ] 记录实现范围、前后对照和行为证据，再提交本项；只完成布局不能将 R1–R5 标为完成。

## R1. 映射检查、重查标记与导入来源记录

**已确认缺口：** 原画布 4 要检查 UE 导入映射，5.1 要记录游戏/版本/平台/目标/模式。现在失效映射被过滤，NeedsRecheck 只写不读，导入没有发布可供浏览器使用的必要检查结果，历史记录依赖会变化的当前绑定。

**修改文件：**

- `Source/RE2UEEditor/Public/RE2UETypes.h`、`RE2UESubsystem.h`
- `Source/RE2UEEditor/Private/Operations/RE2UESubsystem.cpp`、`REValidation.h/.cpp`
- `Source/RE2UEEditor/Private/Tests/REValidationTests.cpp`、`RETaskImportTests.cpp`

**建议行为与接口：** 在现有映射结果中返回模式、目标和有效/缺失/类型不符/需重查状态，不静默删除历史。主线程用原生资产元数据检查，真正打开时才加载对象。新成功导入存入当时的库修订、游戏、平台/语言、源根和实际使用的格式版本；旧记录缺字段显示“未记录”，不借用当前配置冒充历史。Validate 保留映射疑点并建议重新导入；成功覆盖才清除对应疑点。源检查和映射状态分开，不因旧目标缺失阻止允许的重新导入，也不把直接跳过算成完成了新的来源检查。

- [ ] 补失败用例：有效来源但 UE 主资产删除/类型变化；覆盖失败后再 Validate；两种模式有一项失效；更改绑定后历史仍显示导入当时上下文；跳过不虚构检查。
- [x] 最小实现并沿用现有持久化载体；不迁移或改写用户资产来修复历史。
- [ ] 运行 Validation/TaskImport 相关用例，核对 Import/Validate/Skip 三条路径；重启后疑点和历史仍准确。
- [ ] 记录结果并提交本项代码及测试；未通过不标完成。

## R2. 复刻原生资产 Tooltip、按需依赖和定位（用户补充重点）

**用户本次明确要求：** 资产悬浮信息窗也要复刻 UE 原生的专用 Tooltip。上一版只规定字段和结果窗口，未充分规定 Tooltip 的视觉结构与展开交互，现补齐；不新增常驻详情面板，也不是双击模型预览。

**当前实现与已确认缺口：** `SREAssetBrowser::MakeTile` 使用 `.ToolTipText_Lambda` 拼接路径、Key、分类、标签、状态，且 `StateText` 在卡片创建时捕获。原画布 1.4 的名称/游戏/类型/实际来源/导入位置仍缺失，更没有原生标题、图标、状态分组和详细信息展开。已有打开资产与文本错误信息保留。

### 原生源码依据

以下路径相对本机 `Engine/Source/Editor/`，已读取调用链。原生新/旧样式内容不同，实施时同 R0，以 G004 实际显示为准；不为 RE2UE 增加两套风格或兼容开关。

| 源码位置 | 核对结果与复刻范围 |
| --- | --- |
| `ContentBrowser/Private/AssetViewWidgets.cpp:307`：`SAssetViewItemToolTip`；`:459` 设置条目 Tooltip | 专用 `SToolTip`，在 `OnOpening` 生成内容，`OnClosed` 释放内容，使用弱条目引用；由 Slate 管理悬浮窗口，不是普通字符串提示，也不需要另造独立 `SWindow` |
| 同文件 `SAssetViewItem::CreateToolTipWidget`（`:839`）；新样式缩略图 Tooltip 接入点（`:2592`） | 新样式文件条目转用缩略图的专用内容；旧路径则自行构建名称、类型、路径、标签/来源和状态分区。不能只参考旧 `AddToToolTipInfoBox` 就声称复刻了新版 |
| `UnrealEd/Private/AssetThumbnailToolTip.h`；`AssetThumbnail.cpp:751` 的 `SAssetThumbnail::GetDefaultToolTip` | 新版常规态为名称、16×16 类型图标/类型、状态行、分隔线和更多信息提示；扩展态是图标/字段名/字段值，字段值支持换行。原生主要行距 6、图标与文字间距 4，扩展字段换行宽度 700 为视觉基准 |
| `UnrealEd/Private/AssetThumbnail.cpp:1708` 的 `SAssetThumbnailToolTip` | 使用 `AssetThumbnail.Tooltip.Border`，打开时创建内容，关闭时重置；根据详细态决定是否可交互，不把悬浮窗变为一直停留的详情窗口 |
| `Documentation/Public/SDocumentationToolTip.h`；`Private/SDocumentationToolTip.cpp:614`、`:661` | 公开控件支持自定义常规/扩展内容、提示内容及 `AlwaysExpandTooltip`；已有 Ctrl+Alt 展开/收回和交互行为，可直接复用，不自己写键盘轮询和展开动画 |

### 最小实现方案

**修改文件：** `Private/UI/SREAssetBrowser.h/.cpp`；新增专用 `Private/UI/SREAssetToolTip.h/.cpp` 承担悬浮内容及生命周期；`RE2UEEditor.Build.cs` 增加公开 `Documentation` 模块依赖以复用上述展开控件。R1 的公开结果接口及 `Private/Operations/REValidation.h/.cpp` 继续提供检查/映射数据；行为测试放在 `Private/Tests/REIntegrationTests.cpp`、`REValidationTests.cpp`。不移植引擎 Private 类、不新增通用 Tooltip 框架。

- `MakeTile` 改为附着专用 `SREAssetToolTip : SToolTip`，实现 `OnOpening()`、`OnClosed()`、`IsEmpty()`、`IsInteractive()`；复用公开 `SDocumentationToolTip` 承载常规/扩展内容。通过有效的弱宿主引用和稳定条目键，在打开时取当前条目信息与已有检查结果，关闭后释放本次内容；库切换、列表重建或条目消失后不继续展示旧条目，不强持有已关闭浏览器。
- **常规态：** 资产名称标题；类型图标+实际 RE 类型（未解析 MESH 不能冒充已确定 StaticMesh/SkeletalMesh）；库/游戏；来源状态、导入检查状态及映射异常摘要；原生分隔线与“按住 Ctrl+Alt 查看更多”提示。状态同时用图标和文字表达，不把 Asset Registry、源码管理或 UE 公有/私有资产状态照搬到外部 RE 条目。
- **展开态：** 使用原生字段名/值排布，显示分类、标签、原游戏逻辑路径、可确定的实际源路径、平台/语言、稳定键、验证结果摘要与下一步、按模式/目标分列的 UE 导入位置及映射状态。未知、未记录、尚未检查分别如实表达；不为了填充原生网格统计字段临时解析模型。长路径/多映射按原生换行方式展示，受可用屏幕范围约束，不延伸出屏幕。
- **样式与交互：** 按本机原生常规/展开态对照边框、背景、文字颜色/字号、图标、留白、分隔线和字段对齐。优先复用 `AssetThumbnail.Tooltip.Border`、`AssetThumbnail.Tooltip.MoreInfoText` 等实际原生样式及公开展开控件；沿用原生“始终展开 Tooltip”偏好（`UContentBrowserSettings::GetAlwaysExpandTooltips()`），不新增 RE2UE 设置。悬浮延时、屏幕边缘定位和关闭交给 Slate。Ctrl+Alt 展开仅展示已有信息，不启动 Validate；移走鼠标/释放组合键后的行为与原生对照验证。
- **交互接入细节：** 外层 `SToolTip::IsInteractive()` 仅在内容有效且未开启“始终展开”时委托给 `SDocumentationToolTip::IsInteractive()`；始终展开时返回 false。依据 `SAssetThumbnailToolTip::IsInteractive`（`AssetThumbnail.cpp:1743`），避免仅绑定展开偏好却让悬浮窗错误驻留。它是原生行为复用，不是新增 RE2UE 交互开关。
- **数据开销：** 不因悬浮/展开执行模型解析、来源目录扫描、下载、导入或完整依赖分析；不批量加载映射 UObject。R1 提供的映射元数据和已保留结果用于显示；R4 状态变化后再次悬浮要拿到最新结果，不能沿用 `MakeTile` 捕获的旧 `StateText`。不新增每帧全量状态检查。
- **依赖详情与动作仍为显式操作：** Tooltip 提供已有摘要，完整依赖继续复用结果窗口的“查看检查/依赖结果”，列出已分析的必需/可选依赖及原因；未分析时提供显式 Validate。打开资产和“在 Content Browser 中定位”放资产右键/结果窗口，通过原生编辑器与 `SyncBrowserToAssets`，多映射列出模式和路径供选择；不把难以点击的悬浮按钮作为唯一入口。结果窗口关闭后可重新查看，无需为看错误重跑任务。

- [ ] 实施前同一主题、DPI 下截取 G004 原生 Content Browser 中资产的常规/展开 Tooltip；按实际样式确认原生类的接入分支，不能以源码存在替代 GUI 对照。
- [ ] 测试展示所需数据：未绑定、未知、成功、缺依赖、失效映射、多模式目标、平台/语言；未检查项不伪造完整依赖，原生样式复刻不改变 RE 字段含义。
- [ ] 实现专用悬浮窗及 Ctrl+Alt 扩展、原生始终展开偏好、打开取新结果/关闭释放；验证切换条目/切库、Validate 或 API 任务完成后再次悬浮不会显示旧状态。
- [ ] 原生并排检查常规/展开/始终展开状态，长中文名称、长路径、多映射、屏幕边缘和缩放；记录背景边框、文字层级、图标、行距、分隔线及字段布局截图。纯视觉不添加复述控件结构的测试。
- [ ] 证明普通悬浮和 Ctrl+Alt 展开均未提交检查/导入任务、未解析模型；验证完整依赖与定位仍通过明确操作可达，打开资产继续使用原生编辑器。
- [ ] 记录 Tooltip/依赖详情/定位证据并提交；未完成视觉与交互验收时不能仅凭字段齐全将 R2 标为完成。

## R3. 依据 Add Content 源码复刻下载窗口（本次重点）

**已确认缺口：** 现有 850×460 窗口 + 30/70 可拖分栏 + 文字按钮列表，与原生参考结构不符；图片卡片、卡片覆盖圆形进度、名称下彩色状态、首装预览和状态动作缺失。成功安装后更新标记可能残留。用户本次要求按已找到的原生窗口源码复刻，而非只给现有按钮增加图片。

**修改文件：** `Source/RE2UEEditor/Private/UI/SRELibraryInstaller.h/.cpp`、`SREAssetBrowser.h/.cpp`（窗口创建、安装通知与显式导航）、`Source/RE2UEEditor/Private/Library/RELibraryDownload.h/.cpp`、`Config/DefaultRE2UE.ini`；必要的插件自有预览放 `Resources/`；行为测试在 `Source/RE2UEEditor/Private/Tests/REDownloadTests.cpp`。下文其他 `Private/`、`Public/` 路径也均相对于 `Source/RE2UEEditor/`。

**布局与样式方案：**

- 窗口按原生 900×500 基准、Panel 背景、水平 10 留白；左右近等宽区域，中间固定分隔线，替换现有 30/70 分栏。底部全宽分隔线与右对齐操作栏，不再把四个动作挤在右侧详情底部。
- 左侧为单选 `STileView` 图片卡片，采用 `ProjectBrowser.TableRow` 和 `ProjectBrowser.ProjectTile.*` 的图片区、名称区、阴影及三种悬浮/选中边框。以 102×102 图片为基准，为名称下状态副标题增加必要高度，不把 102×153 原始槽高强套在新增状态行上。圆形下载反馈覆盖正在下载的卡片；已安装用绿色勾选+文字，可更新用蓝色提示+文字。
- 右侧顺序按原生：预览图 → 名称标题 → 可滚动描述/版本/库包说明；不显示与 RE 库无关的 Asset Types Used / C++ Classes 模板内容。首装前即可显示 ini 指定的插件本地预览图，图像使用插件自有或许可明确内容；现有包内 JP2 读取继续复用，不新建网络图片系统或截图轮播。
- 参考窗口的库名搜索保留为左区单一搜索；原生 Blueprint/C++/Content Pack 等分类页签不适用于现有卡片字段，不复制空页签或虚构 RE 分类。
- 底部单一主动作：未安装“下载”、可更新“更新”、已安装且无已知更新“在浏览器中显示”；采用 `SPrimaryButton`。次按钮按原生 `DialogButtonText` 展示关闭，任务中展示取消并遵守 R5 边界。更新查询失败显示“更新状态未知”及显式重查，本地已安装库仍可浏览，不冒充“无更新”。

**复用边界与状态：** `ConfiguredCards`/`Start`/`Tick`/`Cancel` 与 `FREAssetLibrary::Install` 继续承担配置、下载及安装。补齐每张卡片的查询/安装状态，仍只允许一个下载任务；切换卡片不启动下载，不借用上一卡片状态。已知总字节时显示真实比例，查询/无总量时用忙碌动画而非假百分比；不把 `SCircularThrobber` 的动画误称精确下载进度。若需自行绘制比例圆环，仅在该窗口内做局部 Slate 绘制，不引入进度框架。

安装成功后重算状态、清除更新提示并通知主浏览器刷新库根，避免 `Tick` 当前成功回调直接强制切换到另一库；若更新的是当前库，重新注册库快照并保留仍存在的分类，已删除分类回到该库根并提示，旧条目选择清除。用户点击“在浏览器中显示”才导航到对应库。R5 负责安装/加载取消和提交阶段语义，R3 负责显示；不重复实现安装服务。

- [ ] 为未安装、已安装、可更新、成功清除更新状态、失败保留旧库、切换两卡片补状态测试；模拟更新明确标为模拟。
- [ ] 按上述原生构造函数和样式键完成布局；先截取 G004 的 Add Content 原生窗口，再用相同尺寸/DPI 对照 RE2UE，检查边距、卡片选中态、预览顺序和底部按钮。
- [ ] 修复卡片状态、查询失败及成功后的动作；显式“在浏览器中显示”可达，安装完成不会擅自切换用户当前分类。
- [ ] 原生检查五种状态、卡片进度位置/颜色/文字及首装预览；真实下载/取消各一次，保留证据。
- [ ] 提交实现和测试；不因上游没有新版本伪称完成真实上游升级。

## R4. 工具栏、任务反馈与结果刷新

**已确认缺口：** 原画布 2 要按钮随上下文/任务状态变化，5.1/6 要可读进度。当前可重复提交任务、LastTask 覆盖，准备阶段长时间只显示排队/零进度，API 任务完成后当前卡片不刷新。

**修改文件：** `Private/UI/SREAssetBrowser.h/.cpp`、`Private/Operations/RE2UESubsystem.cpp`、`Public/RE2UETypes.h`（仅需阶段信息时），测试在 `Private/Tests/RETaskImportTests.cpp`、`REIntegrationTests.cpp`。

**建议行为与接口：** 浏览器自己的任务进行中禁止重复提交，库未加载或目标未配置时给明确原因；后端自动化队列保留。准备阶段报告真实阶段、当前项/总数，无法估算则不编造百分比。现有操作服务在影响当前条目结果时通知/标记刷新，避免每帧扫全库。本版不增加结果内一键重试；原需求的重试继续通过重新选择未完成条目并显式运行。工具栏位置按 R0，R4 只负责可用条件和反馈，避免两处分别设计。

- [ ] 用例覆盖 UI 重复提交、API Validate 后可见状态刷新、Import 发布结果、准备/创建/保存阶段和取消。
- [ ] 实现按钮条件与事件触发刷新；来源或绑定失效时不得继续显示旧的通过。
- [ ] 验证重新选择失败/取消项显式运行可以重试，历史成功结果保留，不自动重复提交。
- [ ] 在真实批量任务中核对反馈、取消和重试；记录并提交。

## R5. 整理后的库分类树、上下文与安装/加载反馈（本次重点）

**用户本次变更：** 先按每个库 GameInfo 的 `fileTypeWhiteList` 隐藏其他类型，再由剩余条目的 Category 建分类树。

**已确认缺口：** 1.1/1.2/1.5 的可见选中目录与实际查询范围会分离；加载失败留下旧树；首轮计划 S12 要首次安装进度和取消，现有加载/本地安装不可取消；T2 的缓存重建原因未展示。3 的创建新库禁用入口分组错误。

**修改文件：** `Private/UI/SREAssetBrowser.h/.cpp`、`Private/UI/SRELibraryInstaller.cpp`、`Private/Library/REAssetLibrary.h/.cpp`、`RELibraryDownload.h/.cpp`；测试在 `Private/Tests/RELibraryTests.cpp`、`REDownloadTests.cpp`、`REIntegrationTests.cpp`。

**分类数据与调用链：**

- `Load` 在 GameInfo 输入边界读取必需的 `fileTypeWhiteList` 字符串数组，作为 `FREAssetLibrary.FileTypeWhiteList`；匹配规则沿用上游，条目扩展名取小写，空数组表示全部类型。它是库元数据，不是新增用户开关。
- 完整 `Entries/ByKey` 保留，派生 `BrowseEntries` 仅保存白名单条目的共享引用；`Query` 遍历该集合，分类树与筛选候选值也从同一集合构建，避免隐藏类型通过搜索或空分类树重新出现；不复制整套条目数据或建立第二套 Key 索引。
- `ParseCatalog` 已读入 `Entry.Category`，`SaveCache/ReadCache` 已保存/恢复该列。用首尾去空白后的 Category 构造层级及所有父节点，保留上游显示大小写；不从 `Entry.Path` 推测分类，不读取 Blender `.blend` 或 catalog UUID。
- 将仅供浏览使用的 `FRELibraryQuery.Directory` 明确改名为 `CatalogPath`，`FREAssetLibrary.Directories` 改为分类路径集合；`FREAssetEntry.Directory` 当前仅服务浏览，可移除并使用已存 Category，不再新增一个重复分类字段。`BuildTree`、`Refresh`、树点击、双击及 R0 的路径导航统一使用分类范围。
- 选中分类时，非递归只匹配该分类，递归匹配本级及 `分类 + /` 下的后代，避免 `Equipment` 误匹配 `EquipmentOther`；搜索仍匹配名称和原游戏路径，但先受分类范围约束。库根递归包含所有通过白名单的条目，非递归只显示其中的空分类资产及直接子分类。此 DD2 包过滤后仍有 29 条空分类，置于库根，不丢弃、不塞回原始路径树，也不造一个可与真实名称冲突的“未分类”目录。
- 原始 `Entry.Path`、稳定 Key、`SourcePath`、`ThumbnailMember` 与 `RE2UE::TargetPackage` 的原路径输出继续独立使用，不能因树变化失去来源搜索、平台/语言变体、映射或拖放。A 归 `Items`、B 归 `Equipment/Weapons`，导入目标仍是原 `environment/...`、`character/...` 或显式 Flat 目录。
- 当前 schema 1 缓存只保存版本字典及完整条目，未保存 `fileTypeWhiteList`。本次实际新增该元数据，`SaveCache/ReadCache` 升为 schema 2 并序列化白名单，再派生 `BrowseEntries` 和分类树；旧缓存按现有失效重建流程从本地包重建一次，无需重下库或兼容层。上一版“无需变更缓存字段”仅适用于改 Category 的方案，本次已替换。

**上下文与加载方案：** 初次加载选中当前库根；双击分类文件夹、点击分类路径均同步树选择/展开、列表和搜索范围。加载采用现有异步流程，成功后统一切换数据；失败/取消保留上一完整上下文，并明确提示。首次安装/索引读取报告阶段，按文件或条目批次检查取消；替换旧库的短提交阶段可明确显示“正在完成安装，暂不可取消”，禁用取消按钮，避免按钮可点但无效。返回实际缓存失效原因（不存在/版本不符/损坏），不建通用诊断框架。创建新库禁用入口移至 GET，3.2/3.3 继续禁用。未绑定时引导现有最小绑定，不扩成完整配置流程。

- [x] 先补分类行为失败用例：A→`Items`、B→`Equipment/Weapons`；合成 `EquipmentOther` 不被递归误包含；空分类在根可见；分类范围内名称/源路径搜索、筛选、非递归和递归结果准确。将 `RELibraryTests.cpp` 里旧 `Query.Directory` 断言改为分类语义，来源和缩略图精确路径断言保留。
- [x] 增加白名单行为用例：DD2 浏览结果为 9,726 条（9,425 mesh、292 chain、9 chain2），类型筛选没有 tex，按 TEX 名称/路径搜索也不出现；没有仅含隐藏条目的分类，分类节点 24 个且空分类仍在库根。可见链条格式返回不支持，A/B 仍可选中和导入。
- [x] 验证空白名单显示所有条目、缺失/非字符串数组字段明确报错；合成包含未知类型的白名单允许浏览该类型但不虚构导入支持。不新增用户“显示全部”开关。
- [x] 最小实现白名单集合、分类树/查询及 UI 导航；完整索引仍是 239,411 条/7,430 变体，底部数量使用浏览查询结果。显式 API 的独立 TEX 导入及网格纹理依赖继续回归，浏览过滤不用于操作服务的 `ByKey` 查找。
- [x] 验证 schema 2 缓存与直接读包产生同一白名单/可见结果；schema 1 缓存只触发本地重建，报告版本不符；库更新修改白名单后重建可见集合并清除已隐藏条目的旧选择。
- [ ] 测试首载根、双击分类、点击路径、失败切库、取消读取/安装均保持树/列表/游戏/范围一致；成功安装新库只刷新库根列表，显式浏览才切换范围；更新当前库换用新快照并保留有效分类，分类删除则回到库根且不保留旧选择。
- [x] 测试取消保留旧库且清理临时文件、提交阶段取消按钮语义、坏缓存重建及原因；复用现有安装保护，不再引入第二套事务机制。
- [ ] 原生检查首次安装进度/取消、首次未绑定点击、GET/Unpack 分组、再次打开已安装库。
- [ ] 运行库/下载/集成相关测试并提交。

## R6. 整体验收与文档闭合

依赖 R0–R5。此项不是扩大实现范围，而是避免再次把部分验收写成全部完成。

**修改文件：** 原始画布、`docs/acceptance/` 当日验收记录、`docs/implementation-progress.md` 和本计划；证据保存在 `Saved/Acceptance/<执行日期>/`。

- [x] 执行 `scripts/build.ps1 -ProjectRoot F:/UEProject/G004`，确认成功后执行 `scripts/test.ps1 -ProjectRoot F:/UEProject/G004`；检查 JSON 的失败、未运行、预期警告，而非只看进程码。
- [ ] 原生窗口逐项复查 R0–R5；将 Content Browser/Add Content 与 RE2UE 同尺寸/DPI 截图并排核对，包含资产 Tooltip 常规/展开态；再回归 A/B 保存重开、两种拖放、Override 和失败保护，防止界面调整破坏已完成闭环。
- [ ] 使用完整 DD2 库输入、按白名单生成浏览集合，重测热缓存可交互 ≤3 秒、搜索/筛选 p95 ≤500ms、滚动无 >200ms 阻塞及缩略图像素缓存 ≤128 MiB（沿用 S12 目标，记录机器/规模与实际值），不可直接复用旧原始目录树性能结论。
- [x] 用同一请求核对 UI/控制台/可选 Python 的结果字段；普通浏览和导入不引入 Python 依赖。
- [ ] 对照画布逐项附证据，只将实际满足的项目改为完成；未测部分明确保留。既有 Persona 环境问题继续列限制，不顺带修改 UE 源码。
- [ ] 提交最终文档与证据索引；列明实现范围和仍延期内容，再报告阶段完成。

## 执行顺序与明确不做

建议 R5 → R0 → R3 → R1 → R2 → R4 → R6。先确定分类范围，再集中完成主浏览器和下载窗口，最后补齐映射/详情/反馈并整体验收；R3 的取消显示依赖 R5，R2 的映射展示依赖 R1。R0/R3 的界面完成不替代其他修复。沿用当前仓库和 G004 链接，执行前检查当时 Git 状态，保护用户新增修改。

不纳入：3.2、3.3、PAK、GDeflate 空接、动画、额外 LOD/Morph、特殊材质、更广游戏或纹理格式、跨库搜索、多实例、收藏/集合、直接拖入关卡、双击资产打开、写回 RE、游戏运行时验证。没有证据表明这些曾被承诺在首轮全部实现，不把它们伪装成漏项。

## 本轮实施记录

用户随后明确要求“开始实施计划”，R0–R5 已进入实施，不再等待计划确认。源码与界面调整已写入；当前测试 28 项成功（25 无警告、3 预期警告），包括实际在线下载和取消。详细证据已汇总到 [当日实施验收记录](../../acceptance/2026-10-30-fixes.md)；尚未完成的原生交互检查不能仅凭自动化测试勾选。

R4 的创建和保存沿用现有同步 UE API，在进入调用前显示“创建与保存资产”，不宣称主线程调用中间有单独的绘制帧。

计划整理时曾误运行基线，20 无警告成功、2 带警告成功、3 保存失败，原始日志保留。随后确认当时 G004 正加载同批测试资产，Windows 错误 32 导致保存受阻；关闭编辑器后同套测试通过。实施期间另发现浏览器退出时访问已销毁服务的问题，已移除多余的弱委托解绑；这与历史 Persona 问题分开记录并单独验证。

最终窗口回归补充：Add Content 同尺度实际截图对照后修正字号/卡片文字；两种 Content Browser 拖放实际保存成功；重启后 A/B 原生编辑器、来源路径正常；三个入口同一 Validate 请求除任务 ID 外结果完全一致。详情见当日验收。未勾选的复合验收项含尚未覆盖的状态或交互，不表示相关代码仍未实现。
