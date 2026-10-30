# RE2UE 下一阶段：原生界面对齐与首轮遗漏修复

> 当前状态：2026-10-30 用户已明确授权修订图标方案后直接实施。U1–U5 的代码已修改；U6 已完成构建、30 项自动化回归和部分实窗对照；尚未将视觉状态矩阵标为全部验收。三张 RevisionControl SVG 直接引用 EngineContentDir，不复制、不增加 SourceControl 模块依赖。原 R0–R6 保留为历史需求及回归依据，冲突处以下文 UI 精修为准。此前证据见 [实施验收](../../acceptance/2026-10-30-fixes.md)。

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
| 明确不随样式扩展 | 不因参考窗口有按钮就复制全部能力；不增加集合、多实例、资源编辑、列表/列视图、预览轮播或新配置体系。收藏与左侧搜索已由用户后续明确加入，取代原“不增加收藏”；历史前进后退及路径历史下拉见 U1。结果窗口内一键重试暂不列必做，保留现有显式重跑 |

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

## UI 精修：本次源码核对与执行计划（U1–U5 已实施，U6 部分验证）

### 需求来源、基线与替换关系

- **本次用户明确要求：** 三列布局；右列工具栏/路径/设置同排，下一排搜索，再下为资产；前进后退及路径历史；Tab、Window、Tools 图标；文件夹专用卡片；资产描边/底色/阴影；缩略图左下角 Revision Control 式状态及 Tooltip 图文；修正排序方向；Ctrl+滚轮和 Thumbnail Size 菜单；删除绑定提示及底部库描述；Revision Control Login 式绑定窗、游戏/平台下拉、路径同行选择按钮；原生筛选标签；齿轮无箭头；下载卡片选中框与两个窗口各自单实例；底部当前库下拉及绑定入口。
- **继续有效：** Category 树、白名单浏览、现有查询和下载服务、Validate/Import/Flat、Override、原生来源记录和正常 MD5、单浏览器 Tab。3.2/3.3、全游戏/平台支持没有随下拉框扩大。
- **本计划建议：** 绑定窗删除“来源备注”输入但保留已有数据；“导入根目录”移到 Settings → 导入选项并改称“UE 导入目标”；底部库按钮放右侧、数量放左侧；无筛选条件时中列跟原生一样收起；导航历史按当前库保存会话栈，切库成功后重置，最近路径按库存入已有项目配置。这些是实现选择，不冒充用户逐项指定。
- **替换旧计划：** 不做历史导航 → U1 必做；独立路径行/搜索行设置按钮/横排删除标签 → 三列及同排路径/齿轮、纵向可切换筛选标签；滑条 → U2；卡片状态文字行 → U3 图标；绑定窗内备注/导入目标、树上未绑定提示 → U4；任意重复打开窗口 → U4/U5 单实例。R1/R4/R5 后端已验证部分不重做。

核对基线：实现 `5c5b3a6`、文档 `3922cc1`，本轮开始 Git 工作区干净。引擎为 `F:/Program Files/Epic Games/UE_5.8/Engine`，以下 `Engine/` 指该根，`Private/` 指插件 `Source/RE2UEEditor/Private/`。使用本机源码及已有 `Saved/Acceptance/2026-10-30-fixes/ui/native-and-re-docked.png`，图中原生三列、右上路径/工具栏与本轮目标一致。**本轮未启动编辑器、未做新的 Widget Reflector 实测，也未运行构建/测试；下列数值是源码值，单位为 Slate 逻辑单位，不是截图像素测量。**

原生有新/旧 UI 分支。本版统一以 `ContentBrowser.EnableNewStyle` 对应的新样式为参照，右列搜索按用户指定独立一排，不照搬原生可随宽度换行的全部策略。不能再将旧卡片底色、不同分支字号和新布局随意混用；不新增双风格开关。

### 2026-10-30 四项视觉修正（用户追加，优先于下方旧条款）

1. 资产默认未知/未检查状态使用 EditorStyle 已注册的 `SourceControl.StatusIcon.Unknown`（Starship/Common/help 问号）；卡片和 Tooltip 共用。已确认警告/通过状态保持原有图形和说明；底部库入口继续使用 RevisionControl 图标。不新增 SourceControl 依赖。
2. 筛选按钮照 `SBasicFilterBar.h::MakeAddFilterButton/GetFilterBadgeIcon`：`Icons.Filter` 上叠 `Icons.BadgeModified`，只有至少一个筛选启用时显示红点；已固定但全部禁用时不显示。使用 `SimpleComboButtonWithIcon` 和 ContentPadding=(1,0)。
3. 工具栏按原生新版 Content Browser 的边界裁切效果处理：四项保留自身尺寸和位置，只遮住超出工具栏边界的部分。保留现有 builder，逐项 `AllowClipping=false` 关闭整项移除，`VisibleInOverflow=false` 禁止收纳，并在工具栏 Widget 设置 `ClipToBounds`，不增加溢出菜单。原生新版使用 `SlimWrappingToolBar` / `SPrioritizedWrapBox`，但本机 UE 5.8 在只有不换行按钮组、没有可换行导航组时生成空布局；不为此迁移整条导航栏或修改引擎。回归测试逐个将边界切到四个按钮中间，验证不移除、不缩放、不换行，拉宽后恢复完整显示。
4. 前进/后退复用 `ContentBrowserMenus.cpp:252–284` 同款 `SActionButton(Simple)`，不再手写 SButton ContentPadding=2。按钮和路径外层读取 `ContentBrowser.ToolBar.BlockPadding`（当前水平2、垂直0），由原生 ActionButton 决定图标内边距。

验证：编译及既有导航/筛选回归；实窗查看问号和 Tooltip、筛选开启/禁用/清除的红点、窄窗无溢出箭头，以及导航按钮边距。纯样式不增加模拟实现的测试。

### U1. 三列容器、同排导航及入口图标

**2026-10-30 用户追加：路径伸展、搜索宽度与左侧 Favorites。** 这是明确变更，覆盖原先不做收藏的范围约定，不扩大为 Collections 或跨库资产搜索。

- 原生 `Menus/ContentBrowserMenus.cpp:321–322` 将路径设为 `StretchContent / FillSize=1`。移除现有动作栏/路径的 45%/55% 分配：动作栏使用内容宽度且允许窄窗裁切，路径占满剩余空间直至齿轮；保留上一轮四按钮只裁像素、不整项隐藏的修复。
- 原生同文件 `381–405` 的常规搜索最大宽度为 640。RE 资产搜索保持用户要求的独立第二排，最大 640 Slate 单位，窄窗收缩；不加入原生极长查询时突破常规上限的扩展策略。
- 原生 `SContentBrowser.cpp:3568–3573` 的 Favorites/Paths 比例为 0.2/0.8。参考 `Widgets/SContentBrowserSourceTree.cpp` 的可折叠分区：`ContentBrowser.AssetTreeExpandableArea`、Header/BodyBrush、标题内缩(10,4)、Bold、公开 `SSearchToggleButton`；展开最小124、折叠36、空收藏提示区88。该源树类位于 Private，使用公开 Slate 控件组合，不复制引擎私有类。
- 两个分区各有搜索开关；目录搜索保留匹配项父链，清空时恢复展开状态；收藏搜索匹配库/分类路径。右键加入/移除收藏，点击导航，跨库点击复用现有异步加载后跳转。收藏按库 ID + Category 路径存入已有项目 `RE2UE/Settings.ini`，分区展开与比例一起保存，不增加服务、模块依赖或配置开关。
- 验证范围：宽/窄布局、原按钮裁切回归、搜索及清空、同路径不同库的收藏身份、收藏增删/跳转/保存，并在实际窗口检查。证据另记 `docs/acceptance/2026-10-30-browser-sources.md`；不据此宣称 U6 全部完成。

**修改：** `Private/UI/SREAssetBrowser.h/.cpp`、`SREAssetBrowserMenus.cpp`、`Private/RE2UEEditorModule.cpp`。沿用 `Navigate`、`LoadLibrary`、`SyncTreeSelection`、`UpdateNavigation`；不改变库索引。

| 组件 / 用户项 | 已读原生源码与具体依据 | 当前偏差及本次动作 |
| --- | --- | --- |
| 三列（1） | `Engine/Source/Editor/ContentBrowser/Private/SContentBrowser.cpp::OnFilterBarLayoutChanging`（741 起）将 VerticalFilterView 插在索引 1；最小宽 95、可拖分隔、无筛选时 Collapsed。`SContentBrowser.h` 默认树宽 230、筛选宽 180 | 改为树 / Filters / 右资产容器三列，初始宽用 230/180，按窗口空间可调；用户后续要求左列新增 Favorites 与搜索，见下方追加项；Collections 仍不加入 |
| 层级及边距（1、11） | `SContentBrowser.cpp::CreateLegacyAssetViewWidgets`（3550 起）新样式：顶部 Separator=2，分隔及面板内缩=2，树面板 Padding=2；工具栏 Padding=(3,4)，内部左留白5，按钮高24、总高约36；右端 ViewOptions 顶部2、左5 | 右列第1排 Add/Validate/Import/Flat → 后退/前进 → 可伸缩路径框 → 齿轮；第2排 Filter 入口、唯一资产搜索框、Sort；第3排虚拟化资产区。路径不能再独占第2排，也不能覆盖左两列 |
| 工具栏样式 | `ContentBrowserStyle.cpp:348` 的 `ContentBrowser.ToolBar` 基于 SlimToolBar；新样式 icon16、block(2,0)、background(4,2,4,2)、分隔无图。`Menus/ContentBrowserMenus.cpp:114` 使用 SlimWrappingToolBar；Add=`SPositiveActionButton` / `Icons.Plus` | 继续用已注册 ContentBrowser 样式及公开工具栏控件。四个动作与现有业务绑定不变；按本次用户修正关闭 wrap-button，窄窗直接采用 Slate 裁切，路径与齿轮仍同排，不缩小字体或另造收纳菜单 |
| 路径和前后退（1） | `Menus/ContentBrowserMenus.cpp:233` History 使用 `SActionButton(Simple)`、`Icons.CircleArrowLeft/Right`；Path DesiredHeight=24、StretchContent=1。`SNavigationBar.h/.cpp` 使用 ComboBox、ComboBox.Row、NormalText、SimpleButton、crumb padding(2,2)、Icons.ChevronRight，历史项 Icons.Recent | 当前为普通按钮拼接 `›`，无路径框和历史。用公开 `SComboButton` + `SBreadcrumbTrail` + 列表复刻；`SNavigationBar` 位于引擎 Private，不能 include。路径仅表示库/Category；每段可跳转、分隔箭头列直接子分类、总下拉列最近路径；本次不新增手工路径编辑/补全 |
| 历史数据与可用性 | `HistoryManager.cpp` 前后退、截断前进分支、上限300；`SContentBrowser.cpp::GetRecentPaths` 过滤不存在目录，JumpMRU 存项目配置。`Public/HistoryManager.h` 的类没有模块导出，且数据绑定原生 ContentSources，不能因为头文件在 Public 就直接跨模块使用 | 浏览器内最小数组+游标，记录当前库分类及选中稳定键；成功导航追加、相同路径不重复，回退后新导航截断前进；遍历历史不再次入栈。按钮显示目标 Tooltip，到边界禁用；Alt+左右、鼠标前后键走同入口。切库成功重置会话栈，失败/取消不提交；库更新剔除已消失分类/选择。最近路径按库去重持久化到现有项目配置，不增加配置开关或历史服务 |
| 齿轮（11） | `SContentBrowser.cpp:3509` 新样式 ViewOptions=`SActionButton` Simple + Icons.Settings；旧分支明确 `.HasDownArrow(false)` | 移到路径最右，使用无下拉箭头的原生控件，保留现有 Override、递归与新增尺寸/导入目标菜单 |
| Tab / Window / Tools（2） | `ContentBrowserSingleton.cpp:101/121` 注册 `.SetIcon`；`ContentBrowserStyle.cpp:52` 的 `ContentBrowser.TabIcon` 为16×16 SVG | 模块目前 Tab 无 SetIcon、Window 用空 FSlateIcon，而且**没有注册 Tools 入口**。三处统一用 ContentBrowser 样式集的同款 TabIcon；新增 Tools 菜单命令也调用既有 TryInvokeTab，始终聚焦同一个 Tab |
| 树行（补查） | `SourcesViewWidgets.cpp:140/146/161/208/220`：根顶部3、图标后2、行内文字和 expander；ContainingBox(2,0,4,0)。图标由展开/选择状态决定；树行使用原生表格状态 | 当前统一 row padding(2,3) 和图标后6。按原生分开处理根/子行间距、展开箭头、关闭/打开文件夹、选中/悬浮和长名称；不加入重命名/删除 |

**字体核对纠正：** 本机 `ContentBrowserStyle.cpp:58–59` 的 SourceTreeRootItemFont 与 SourceTreeItemFont **都指向 Core NormalFont**。上一条回复把两个键的区别直接当作粗细差异原因，证据不足；本次按最终样式定义和实际 Slate 继承核对，不强行给根目录加粗。Filters 标题则明确是 NormalFontBold。

- [ ] 先补导航行为验证：A→B→C→后退→D 后不能再前进到 C；重复点击不重复入栈；树/路径/文件夹双击/历史一致；失败切库、取消和更新删除分类不留下错位历史。
- [x] 实施上述结构、导航与三个图标入口；每个入口保留当前任务禁用逻辑，长路径收缩而不挤掉设置/历史按钮。
- [ ] 同尺度检查三列、有/无条件、两种宽度、长路径和窄窗无溢出按钮；连续从 Window/Tools 打开只出现一个 Tab。路径变化不得改变原游戏导入目标规则。

### U2. 原生筛选标签、排序和缩略图缩放

**修改：** `SREAssetBrowser.h/.cpp`、`SREAssetBrowserMenus.cpp`；行为测试在 `Private/Tests/REIntegrationTests.cpp`。继续将选中条件转换为 `FRELibraryQuery`，不引入第二个查询引擎。

| 组件 / 用户项 | 原生依据 | 本次动作 |
| --- | --- | --- |
| 中列标题及背景（10） | `ContentBrowserStyle.cpp:443`：HeaderPadding=(10,4)、TextHeight=24；`SContentBrowser.cpp:811` 标题 NormalFontBold，外部上下2；Header/Body 使用 `ContentBrowser.VerticalFilterView*Brush` | 使用同一注册样式，标签填列宽并纵向滚动；替换当前 SWrapBox 中的普通文本“×”按钮 |
| 标签样式和操作（10） | 公开 `Engine/Source/Developer/ToolWidgets/Public/Filters/SBasicFilterBar.h::SFilter::Construct_Internal`（494 起）：FilterBar.FilterButton、FilterBackground、FilterImage；背景 Padding=1，文字未按下(4,1,4,1)/按下(4,2,4,0)。单击切启用，双击仅启用本项，中键删除，右键移除/仅启用/启用全部/禁用全部/清除 | 优先复用此公开 SFilter 标签（小型本地派生仅提供名称/颜色），绑定现有类型/分类/标签/可用性条件。记录“已加入但禁用”与“移除”的区别；各维度仍最多一个值，换值替换同维度，不扩大为多值 OR/自定义查询。颜色区分条件类别，禁用态按原生；Ctrl/Alt 点击随公开控件实现，不另造快捷键逻辑 |
| 排序（6） | `Menus/AssetViewMenus.cpp:603` **Ascending→Icons.SortDown，Descending→Icons.SortUp** | 当前映射反向。修正图标而不颠倒查询结果；保留源路径升/降序单选，图标、选中菜单和实际顺序一致，不固定成永远向下 |
| 尺寸菜单（7） | `Menus/AssetViewMenus.cpp:249` Thumbnail Size 子菜单为 RadioButton，新样式含 Tiny/Small/Medium/Large/X Large/Huge；旧样式才跳过 X Large | 删除 SSlider。六个候选项调用同一尺寸更新入口，菜单勾选与 Ctrl+滚轮结果一致；尺寸/分隔宽度沿用已有项目配置存储方式，不加设置体系 |
| Ctrl+滚轮（7） | `SAssetView.cpp::OnMouseWheel`（2948）新 Tile 样式：ZoomScale 每格±0.4，达到端点后跨尺寸档；Ctrl+Shift 每格跨一档。`UpdateThumbnailSizeValue`（6175）六档区间为64–80、80–96、96–112、112–128、128–136、136–160 | 在资产区处理 Ctrl+滚轮，普通滚轮仍滚动；复刻档内缩放及边界，Ctrl+Shift 跨档。最低/最高钳制，不复制原生自动切换 List 的分支（列表视图仍延期）。尺寸是逻辑值，不自己重复乘 DPI |
| 卡片排布随尺寸 | `SAssetView.cpp:6226/6281/6296`、`Public/SAssetView.h:1095`：宽=缩略图尺寸+8；高=尺寸+9+名称区（Tiny为0，其余67）；LeftAligned | 替换当前 `+16/+68` 和任意64–192滑条。Tiny隐藏名称区，文件夹 Tiny 名称改叠加；保持多选/拖放与列表虚拟化 |

- [ ] 验证标签禁用后仍可重新启用、移除后从栏消失、清除恢复当前分类；同维度替换不残留旧筛选。将 UI 条件与服务查询结果对比，包含空结果和白名单隐藏类型。
- [ ] 验证升/降序图标对应实际结果；六档和连续 Ctrl+滚轮上下限、Ctrl+Shift、菜单互相同步，普通滚轮不缩放。
- [ ] 检查标签默认/按下/禁用/右键、尺寸 Tiny/Medium/Huge、滚动后选择保留和 JP2 缓存预算；不为纯留白编写控件结构测试。

### U3. 文件夹、资产卡片与 Tooltip 的完整视觉层级

**修改：** `SREAssetBrowser.cpp::MakeTile`、`SREAssetToolTip.h/.cpp`。共享状态呈现只需浏览器内一个小函数，供卡片和 Tooltip 使用；继续从 `GetEntryStatus` / `GetMappingDetails` 读取现有状态，不另存一套检查结果。

| 组件 / 用户项 | 源码事实 | 实施要求 |
| --- | --- | --- |
| 资产外框/底垫/投影（4） | `AssetViewWidgets.cpp::SAssetTileItem::Construct`（2638）：外(1,1,0,1)、阴影(3,3,4,4)、内容边距0；`GetNameAreaBackgroundImage` 新样式用 `AssetContent*`，不是旧 `NameArea*`。`GetAssetAreaOverlayBackgroundImage`（3147）普通态 **AssetThumbnail.AssetBorder**；`StarshipStyle.cpp:1321/7231` 描边2、圆角4、普通Secondary/悬浮Hover/选中Primary/选中悬浮PrimaryHover；DropShadow为现成brush | 当前普通态NoBrush、内容使用旧NameArea且缩略图额外Padding4。按原生三层组织：完整内容底色+外阴影、缩略图内2边距、同区域描边覆盖；覆盖边距-2与内边距配套（`AssetThumbnail.cpp::GetOverlayThumbnailBorderPadding`），避免叠出双框或缩略图比例改变。选中框不能包围槽位空白或状态区外空白 |
| 文件夹独立卡片（3） | `FAssetViewItemHelper::CreateListTileItemContents`（149）：ListViewFolderIcon + FolderItem.DropShadow、内部(0,0,2,2)、外5；`GetFolderBackgroundImage/ShadowImage`（3076）普通外背景/外阴影NoBrush，悬浮/选中才出现；缩略图区内缩2、尺寸比资产小4 | 复用分类数据但走独立视觉分支；只有文件夹图与居中名称，无“分类”副标题、无资产类型栏、无资产检查徽标。普通态不能是带资产深色底座的通用卡片；Tiny按原生 TinyFolderTextBorder(4,2) 叠字。双击仍只改变Category |
| 名称/类型字体（补查） | `AssetViewWidgets.cpp:2720/3187` 名称区(4,6,4,4)、名称高42、类型高14；`StarshipStyle.cpp:7042–7043` 名称Regular9、类型Regular7；名称 MultilineEllipsis，按CamelCase断行。新样式 Tiny 收起名称区 | 保留只读文本，复用准确font/style、行高、断行/省略，不启用重命名。删除当前额外“未配置/未检查”文字行；类型只表达源类型，不把所有mesh伪称SkeletalMesh，不为识别类型而悬浮解析模型 |
| 类型色条与装饰层（补查） | `AssetThumbnail.cpp:346` 底边色条为SColorBlock、厚2，颜色来自真实UE资产定义；描边Overlay为HitTestInvisible。`StarshipStyle.cpp:1327` 状态底板为Panel色alpha0.75、圆角2 | 复刻2厚底边色条和不可拦截鼠标的装饰层；RE条目并非UE资产，建议色条使用主题Foreground中性色，不猜测Static/Skeletal类型颜色。文件夹不加资产色条；状态色仍只用于检查图标。已有JP2缺图处理保留，不能因此伪造UE类型 |
| 左下状态（5） | `AssetThumbnail.cpp:462` 状态左下，StatusPadding=4、StatusBorderPadding=2、默认图标16，背景 `AssetThumbnail.AssetThumbnailStatusBar`；`CreateStatusWidget` 使用 SLayeredImage。`RevisionControlStyle.cpp:93` 提供 RevisionControl.Icon 与 ConnectedBadge/WarningBadge | 使用 RevisionControl 原生图形表达 RE 来源/检查状态，位置/底板照原生。图标语义由下方映射明确规定，**不接入版本控制 Provider、不查询/修改 Git/Perforce**。不复制被锁定/检出等无关含义 |
| Tooltip（5及补查） | `AssetThumbnail.cpp::GetDefaultToolTip`（751）：标题→16类型图标+类型→16状态图标+说明→分隔/更多信息；各行下6、图标后4；扩展行 `AddToExtendedToolTipInfoBox`（1004）也是16图标、后4、值白色Wrap700。分隔线1、颜色#484848、下6；更多信息居中、顶部2。`AssetThumbnail.Tooltip.Border` 外框2；现有 SToolTip TextMargin(1,-3)、SDocumentationToolTip已接通 | 补状态图标与对应说明，普通和详细态沿用同一状态映射；详细态仍显示分类/源路径/实际路径/映射及依赖摘要。取消当前固定95宽标签与560宽值的自造排列，按原生列和最大宽700排；长内容可滚动限制保留。Ctrl+Alt提示采用原生键帽样式 `AssetThumbnail.ToolTip.CommandBorder`，不只写纯文本。原生 AlwaysExpand 设置继续生效 |

**状态映射（本计划建议，使用现有枚举而非新增服务状态）：** 原生基底参考 `RevisionControl.Icon`。按用户最新四项修正，未配置/来源未知/未检查：使用 `FAppStyle` 的 `SourceControl.StatusIcon.Unknown` 问号，用 Tooltip 分别写“未绑定已有解压目录”“尚未检查”及下一步；来源缺失/检查阻塞/不支持/警告/映射缺失、类型不符或需重导入：WarningBadge，Tooltip保留准确原因；来源可用且检查通过、无映射疑点：ConnectedBadge。通过不代表已经导入，映射数与目标仍另行说明。优先展示真实异常，不让“未检查”覆盖已有映射疑点。卡片不每帧全库读取映射；在已有结果变更/Refresh刷新可见呈现，Tooltip打开时重读。多个问题在Tooltip分别列出，不靠颜色表达全部信息。

**用户最新调整并授权实施：** 不新增 `SourceControl` 模块依赖，也不复制图标。用 `FPaths::EngineContentDir()` 拼接 `Slate/Starship/SourceControl/Status/` 中的 `RevisionControl.svg`、`RevisionControlBadgeConnected.svg`、`RevisionControlBadgeWarning.svg`；通过插件内小型 Slate 样式集注册这三个 SVG brush，16×16，徽标分别采用原生 Success/Warning 主题色。使用引擎相对路径，不硬编码本机安装盘符，不添加备用图标路径。上文 `FRevisionControlStyleManager` 是原生源码依据，实现直接引用引擎图片；卡片、Tooltip、底部库按钮共同使用，不复制 Provider 或状态控制逻辑。用户已要求改完此处直接实施 U1–U6，不再等待确认。

- [ ] 检查普通/悬浮/选中/选中悬浮/失焦选择、长名称、文件夹Tiny和资产Tiny；记录独立底色、2单位描边及投影的对照图，不能只检查选中截图。
- [ ] 验证未配置、未检查、通过、警告、不支持、来源缺失、映射失效/需重导入各状态的图标和文字一致；外部Validate/Import后刷新，成功检查不冒充已导入。
- [ ] 检查Tooltip普通/按住Ctrl+Alt/松开/始终展开、屏幕边缘、长路径及多映射；无来源解析和导入副作用，悬浮不产生新的任务。

### U4. 来源绑定窗口与底部当前库按钮

**修改：** `SREAssetBrowser.h/.cpp`（BindSource、窗口引用与底部）、`SREAssetBrowserMenus.cpp`（导入目标及库菜单）；来源校验继续由 `URE2UESubsystem::SetBinding` 承担。

**已核对的字段与调用链：**

- NSACloud `modules/asset/blender_re_asset.py::getChunkPathList/addChunkPath` 按 `gameName/path` 存取 RE Mesh Editor 的 chunk路径；`modules/pak/re_pak_operators.py::WM_OT_SetExtractInfo` 为EXE、Extract Path和平台枚举x64/STM/MSG，注册路径为 `<extract>/natives/<platform>`。这是上游完整解压流程，**本轮只参考字段用途，不移植EXE/PAK或多根目录搜索**。
- RE2UE 的 `FREAssetLibrary::SourcePath` 用 `<Root>/natives/<Platform>/<Entry.Path>.<版本>`；因此目录选择仍是**含natives的根**，不能改成上游已进入平台层的chunkPath。
- `FRESourceBinding::Note` 除UI输入外仅随结构序列化，未参与解析/验证/导入；移除输入，不清空旧值，不做迁移。
- `ImportRoot` 经 `SetBinding` 存项目配置 → `GetBinding` → `SelectionRequest` → 原路径Import和原路径拖放目标；Flat独立用目标选择。建议移到Settings → 导入选项 → **UE 导入目标**，用已有Content Browser `CreatePathPicker`选择 `/Game` 内路径，说明“按原游戏目录导入的根目录；Flat另选目标”。保存仍用GetBinding副本+SetBinding，保留已有值；首次绑定未设时沿用既有默认`/Game/<游戏>`，不静默改写已配置项目。
- `SetBinding` 当前仅接受 **DD2/stm**。游戏下拉当前只有DD2，平台下拉只有Steam(stm)，与当前库及后端能力一致；不添加看似可选但保存必失败的游戏/MSG/x64，不借本次UI需求扩展解析支持。

| 组件 / 用户项 | 原生依据 | 本次动作 |
| --- | --- | --- |
| 绑定窗布局（9） | `Engine/Source/Developer/SourceControl/Private/SSourceControlLogin.cpp:49` MinDesiredWidth480、Panel、外padding0、表单(16,16,16,0)，底栏(8,16,8,16)，按钮左右5；主按钮PrimaryButton+DialogButtonText。`SSourceControlPicker.cpp:20` 标签右对齐/值1:2，标签右16、每行底10 | 采用同款两列表单：游戏、平台、解压根目录；路径输入后紧接浏览按钮（原生文件夹图标、Tooltip），不另占整行。右下“保存绑定”主按钮及“取消”；错误在表单内显示。AutoSized，最小480，长路径输入水平滚动；不复制登录、禁用版本控制或日志面板 |
| 路径选择 | 现有FDesktopPlatformModule::OpenDirectoryDialog已可用 | 复用已有调用，传所属SWindow的原生句柄作为父窗口；取消不改输入，保存前只由既有边界校验，提示根目录应含natives；不自动搜索另一个根 |
| 单实例（9） | `SourceControlModule.cpp::ShowLoginDialog:155` 已有窗口BringToFront，否则创建；关闭清空引用 | 给绑定窗一个专用TWeakPtr<SWindow>；重复点击只置前，不丢未保存输入。绑定草稿捕获当时LibraryId/BindingId，窗口标题显示库；切库后打开已有窗仍显示其明确绑定对象，不能把旧草稿写入新的当前库。保存/取消/X关闭清引用；继续纳入现有Shutdown清理 |
| 去提示/库描述（8及末尾补充） | 当前Construct额外插入未绑定SButton，Tick把库名/可浏览数/加载秒数写Status | 删除树上方整条未绑定提示。底部左侧仅项数/选中数、进行中任务或错误；加载成功后不常驻“DD2·9726可浏览·加载x秒”句子，耗时写日志。保留任务错误和取消入口，不把错误一起清空 |
| 底部库下拉（末尾补充） | `Engine/Source/Editor/StatusBar/Private/SourceControlMenuHelpers.cpp::MakeSourceControlStatusWidget:457`：SLayeredImage RevisionControl.Icon，SimpleComboButton，ContentPadding(6,0)、文字前5、NormalText、MenuPlacement_AboveAnchor | 同一底栏右侧显示 `[原生图标 当前库名称 ▾]`，未选显示“未选择资产库”。上弹菜单显示当前库/来源状态，提供次级“来源”菜单→绑定已有解压目录；已安装库切换复用LoadLibrary。主按钮含库名已满足识别，不再左下重复一段描述；无库时绑定禁用。复用造型，不复制提交/同步/签出功能 |

保留 Add→Unpack 和库根右键绑定入口，均聚焦同一窗口；用户要求删除的是提示条，不删除已批准操作。`ActionHint`同步改说明：未绑定时提示底部库菜单入口；导入提示显示UE目标及Override状态，不再引导用户找已移除的输入框。

- [ ] 验证首次默认/已有目标保留、修改目标后实际Import/原路径拖放使用新值、Flat独立；Note旧值未丢失；两个下拉不会提交不支持组合。
- [ ] 从底栏/Add/树右键连续打开绑定窗只有一个；输入未保存时重复打开不重置，取消/关闭不写配置，再开能保存；切库不串绑定。
- [ ] 检查表单同列对齐、路径浏览按钮、保存/取消/错误、长路径及窗口置前；底栏无重复库描述，有数量和可达绑定入口。

### U5. 下载窗口卡片、详情及单实例

**2026-10-30 来源与尺寸追加调整（已实施）：** 全部 15 款游戏（含《鬼武者：剑之道》预留）的 Screenshot 改取对应 Steam 商店页面 `img.game_header_image_full` 的实际 `src`；覆盖下文原先对详情图使用 Capcom 官网页内截图的要求。Thumbnail 官方方图及来源保持不变。按用户最新要求取消补边，Steam 主图按原始 460×215 转为 PNG，不裁切、不缩放；来源页面、URL、哈希及原尺寸记入 sources.json。UI 图片 Brush 保持 460×215。按用户最新调整，详情预览框固定为 Steam 原尺寸 460×215，移除 ScaleToFill 居中裁切，直接显示完整图片；外层 SScaleBox::None 保留内部固定尺寸，空间不足时只裁切、不挤压或缩放。详情栏按固定 480 宽分配空间，包含 460 宽原图及滚动条，左侧卡片使用剩余宽度。MHRSB 的 Screenshot 改为 Rise 本体 Steam app 1446780 的主图，替代误选的 Sunbreak DLC。图片文件不做离线裁切，Thumbnail 不变。更新图片、重建脚本、详情尺寸及记录，不改下载或导入功能。文件与实际窗口检查见 `docs/acceptance/2026-10-30-library-art.md` 的追加验收。

**2026-10-30 用户追加并授权实施：** 与原生 Add Content 一样分开配置卡片 `Thumbnail` 和详情 `Screenshot`。原生 `SAddContentWidget` 分别读取 `GetIconBrush()` / `GetScreenshotBrushes()`，`FeaturePackContentSource` 分开加载 manifest 的 Thumbnail / Screenshots；不是同一张图换排版。本次每库仅一张详情图，不添加轮播。全部 16 个库使用 Capcom 官方游戏页素材，共 14 款游戏、28 张 PNG（RE2/RE3 版本共用所属游戏图片）。方图 256×256、详情 800×450，保留原图比例及 logo，按用户批准用脚本裁切/缩放；来源及裁切框记录于 `Resources/Libraries/sources.json`。替换旧 PreviewImage/PreviewMember，安装前后都显示官方图片，移除安装窗的 JP2 预览缓存；资产浏览器 JP2 缩略图不变。

**修改：** `SRELibraryInstaller.h/.cpp`、`SREAssetBrowser.h/.cpp::AddMenu`。复用ConfiguredCards/Start/Tick/Cancel及既有安装事件，不重写下载后端。

| 部件 / 用户项 | 已读源码 | 当前偏差与本次动作 |
| --- | --- | --- |
| 窗口/分栏（12及补查） | `Engine/Source/Editor/AddContentDialog/Private/SAddContentDialog.cpp:20` 900×500、UserSized、无最小/最大化、Panel水平10；`SAddContentWidget.cpp::Construct` 左区搜索下8，中央线厚2/左边距18，底部分隔2、操作栏上下16、次按钮前8 | 保留900×500；修正当前中央10/10、搜索下10、底栏上下10等近似值。保留单库搜索与单张预览，去掉不适用Blueprint/C++页签后不保留空页签高度；不造新分类 |
| 网格选中框（12） | `CreateContentSourceTileView:300` LeftAligned、ClearSelectionOnClick(false)、102×153；`CreateContentSourceIconTile:322` ProjectBrowser.TableRow、row padding2；`SGenericThumbnailTile:85` 外阴影(0,0,5,5)，**阴影里面的Overlay**才放选中/悬浮框 | 当前row无2留白、阴影四边5，最外层Overlay的选中框包住阴影和空白，槽高177。改成原生层级与边界，恢复102×153槽和左对齐；选中框只包实际图/名称内容，不包阴影和槽底余量 |
| 状态行保留 | 原需求R3要求名称下彩色状态，原生无RE下载状态 | 在原生名称区容纳名称+一行状态，名称长时限制行数/省略并用Tooltip显示全名；状态不再撑高外选中框。进度仍覆盖图片区，已有已安装/可更新/失败颜色与文字保留。长名和全部状态实测，不以删状态换取对齐 |
| 图片/名称/详情（补查） | 缩略图框宽高均102，Image居中；名称padding3、ProjectBrowser.ProjectTile.Font=Regular9、WordBreak、Foreground。详情独立ScrollBox slot：图下5且左对齐，标题/说明(10,0,0,5)，HeadingExtraSmall+DialogButtonText+ForegroundHover，AutoWrap | 当前只限制图片高度，名称padding4，详情一整个VBox、标题上下10。补固定宽高、等比展示，按原生槽位排版；本地预览按其宽高比展示，不用固定210高拉伸。单图不增加Carousel/网络图片框架 |
| 单实例（12） | `AddContentDialogModule.cpp::ShowDialog` 持有TWeakPtr<SWindow>，已有不重建 | 下载窗独立弱引用；重复打开BringToFront，保留选择和下载进度，不重复创建Job或重新查询。关闭按现有取消/提交边界处理；下载中仍只允许一个活动下载，不把单窗改成后台任务框架 |

- [ ] 两张卡片夹具验证默认/悬浮/选中/选中悬浮、长名、键盘选择、单击空白不丢选中；截图标出框、阴影、内容边界，槽底不得出现多出的一截选中框。夹具不能冒充真实上游存在第二个库。
- [ ] 未安装/查询中/下载中/已安装/可更新/失败状态逐一检查，圆环比例和无总量动画语义不变；切卡不串状态。
- [ ] 连续打开只保留一个窗口与下载任务；关闭再开正常，已安装浏览和取消/安装提交行为回归；真实更新仍按实际发生情况记录。

### U6. 组件核对闭合与原生窗口验收

顺序 **U1 → U2 → U3 → U4 → U5 → U6**。U1只先留出中列和底栏容器，U2接筛选、U4接库按钮，避免同一容器反复重搭。下方复合验收项只有全部条件有证据时才勾选；未勾选不等于代码未写。最终构建成功，30 项自动化回归通过（26 无警告、4 带警告），下载状态渲染夹具 1 项通过。新实窗及 Reflector 证据、剩余矩阵见 [UI 精修验收](../../acceptance/2026-10-30-ui-refinement.md)；旧28项通过仅作后端基线。

- [ ] 构建：`scripts/build.ps1 -ProjectRoot F:/UEProject/G004`；行为：`scripts/test.ps1 -ProjectRoot F:/UEProject/G004`。新增行为用例覆盖历史、筛选开关、尺寸边界、状态呈现和绑定目标；纯字体/间距使用实窗对照，禁止测试只断言源码有某个样式字符串。
- [ ] 同主题、同应用缩放/系统DPI、相同可用区域记录原生与RE：三列/工具栏/路径/历史/搜索/Filters/Sort/Settings/树/文件夹/资产/状态/Tooltip/底栏；绑定窗另对Revision Control Login，下载窗另对Add Content。主浏览器1200×700及800×500，下载900×500及缩放后，绑定AutoSized及长路径。记录实际像素与逻辑尺寸，不把近似尺寸写成精确值。
- [ ] 使用Widget Reflector检查仍无法从源码或图片解释的字体、Margin、DesiredSize、实际Geometry、可见性和样式继承，记录控件类型/源码位置。它用于定位和实测，不当作自动完成视觉对齐的工具；不能在未用时写成已验证。至少抓取一个原生/RE卡片、筛选标签、路径框的控件链供复核。
- [ ] 每个组件有默认、悬浮、按下/选中、选中悬浮、失焦、禁用中适用状态；覆盖空库、无筛选、空结果、长名称/路径、缺缩略图、滚动、加载/取消和错误提示。菜单键盘导航、Esc关闭、焦点、图标点击区域与Tooltip不得被装饰Overlay拦截。
- [ ] 另查现有Add/资产右键菜单、Flat目录选择、任务结果窗口：入口仍可达、真实禁用理由、DialogButtonText和主题一致、错误可读。不借“所有组件”增加资产编辑、List/Column、收藏、集合、资源锁定、SaveAll/Fab、模板安装或版本控制后端。
- [ ] 回归DD2 A/B原路径与Flat、两种Content Browser拖放、保存重开、Override、映射/来源记录和外部任务刷新；恢复临时修改的项目目标、测试偏好。性能要求沿用R6：热加载≤3秒、查询p95≤500ms、滚动无>200ms阻塞、缩略图像素缓存≤128MiB。
- [ ] 保存新的原生/RE同尺度图及差异清单到 `Saved/Acceptance/2026-10-30-ui-refinement/`；每项标“已实现/已验证/仍差异”，未验过的状态保留未完成。旧截图只作为修复前证据，不重新命名成通过图。同步本计划、复核和实施记录后再说明完成范围。

**用户已明确授权直接实施本计划。** 导入目标移至Settings、备注移出UI并保留旧值、只列DD2/stm、无条件时收起Filters、RE类型色条用中性色均已实施；三张SVG改为直接引用引擎路径。没有待确认的设计问题。U6 未验完的交互/状态仍保留未完成，不把代码完成写成整体视觉验收完成。

---

## R0. 主浏览器样式与功能入口对齐（首轮修复历史方案；UI 以 U1–U6 为准）

**修改文件：** `Source/RE2UEEditor/Private/UI/SREAssetBrowser.h/.cpp`；只有实际使用新的公开控件所属模块时才调整 `Source/RE2UEEditor/RE2UEEditor.Build.cs`。行为测试复用 `Private/Tests/REIntegrationTests.cpp`；不新建通用 UI 框架或整套样式库。

**对照后的修改清单：**

| 区域 | 现有问题 | 本版拟定行为 |
| --- | --- | --- |
| 主工具栏 | 普通文本按钮平铺，绑定/更多操作/Override 与四个主动作挤在一行 | 按原生紧凑工具栏的图标、字号、间距和分隔组织 Add / Validate / Import / Flat Import；按钮可用性由 R4 负责 |
| 额外操作 | “更多操作”重复资产右键菜单；“绑定已有目录”长期占主工具栏 | 首轮迁移到库根右键及 Add → Unpack；本次 U4 再加入底部库菜单并删除未绑定提示条，所有入口聚焦同一 `BindSource` 窗口；仍不是完整 3.2 |
| Override | 是已批准的导入选项，不能因原生没有而删掉 | 移到 Settings 中明确的“导入选项”组，继续用现有偏好持久化；Import/Flat Import 的提示及任务结果写明当前覆盖状态，避免隐藏关键写入行为 |
| 搜索与筛选 | 一行主搜索外，又有类型、分类、标签三个常驻输入框；可用性复选框独立散放 | 保留一个资产名称/源路径搜索框；类型、分类、标签和已知本地可用移入 Filters 菜单，并显示可清除的已启用条件；类型/分类/标签值仅取通过白名单的浏览集合元数据，不增加搜索语言。分类树决定范围，筛选只在该范围缩小结果 |
| 导航与目录 | 底部拼接范围文字，缺少可操作的当前路径；树只有文字 | 在原生导航位置显示“库 / 分类 / 子分类”的可点击路径；树用原生文件夹图标、缩进、行高、悬浮及选中态。树选择、路径导航、双击文件夹用同一浏览范围；不添加第二棵原始目录树或目录模式开关 |
| 递归与排序 | 主搜索旁独立“递归”和“排序 ↑↓”按钮 | 递归移入 Settings 的搜索选项，默认开启沿用 S12；排序按原生新样式改为搜索框后的图标下拉入口，保留现有路径升/降序。上一版“排序移入 Settings”是建议，本版按源码更正；不增加多字段排序系统 |
| 资产区 | 固定 160×190 的裸缩略图与多行文字，缺少完整的卡片视觉层级 | 按本机原生 Tile 的背景、边框、选中/悬浮、字体、名称省略和文件夹外观对齐；继续虚拟化显示并复用 `FREThumbnailCache`，保留轻量状态及 Tooltip；设置中提供缩略图尺寸调整，不增加模型实时预览 |
| 底部与窗口缩放 | 底部主要显示查询毫秒，窄窗顶栏挤压 | 底部以结果数量、选择数量和当前任务/错误为主；计时留日志/验收；分隔条可调；按本次用户修正，窄窗按钮允许由 Slate 裁切，不增加溢出菜单 |

### R0 源码到修改点的逐项对照

以下位置均相对 `Engine/Source/Editor/ContentBrowser/Private/`，行号为本机 UE 5.8 当前源码。上表中的绑定/Override 迁移是 RE2UE 业务安排；下表才是原生可见结构和样式的直接依据，不能混称为原生已有 RE 操作。

| 原生源码定位 | 原生行为 | 对应 RE2UE 修改 |
| --- | --- | --- |
| `Menus/ContentBrowserMenus.cpp:114`，`SContentBrowser.cpp:691` | 注册 `ContentBrowser.ToolBar`，新样式 `SlimWrappingToolBar`；Add 为 `SPositiveActionButton` + `Icons.Plus`，而非普通文字按钮 | `Construct` 的第一排改紧凑原生工具栏，Add 保留主动作样式；其余三个命令替换原功能，不复制 Save All/Fab |
| `SContentBrowser.cpp:995`、`:1046`；`Menus/ContentBrowserMenus.cpp:328`、`:370`、`:438` | 一个资产搜索框、独立 Filters 菜单、已启用筛选条件；搜索延迟发送输入通知；新样式搜索区域随宽度伸缩/换行 | 去掉类型/分类/标签三常驻输入框，合并为菜单+条件；搜索仅作用于白名单及当前分类，输入过程中采用现有 Slate 延迟通知属性，不新增任务调度器 |
| `SContentBrowser.cpp:1061`，`Menus/ContentBrowserMenus.cpp` 的 Path 区域 | 新样式使用 `SNavigationBar`，路径点击与导航处理分开；路径按钮按 24px 工具栏对齐 | 首轮只实现可点击分类路径；本次 U1 明确增加前后退和最近路径，仍不增加手工路径编辑/补全 |
| `SPathView.cpp:2192` → `SourcesViewWidgets.cpp:90`；`ContentBrowserStyle.cpp:55` | `STableRow` 内承载 `SAssetTreeItem`，关联展开/选中/文字高亮；根/子项字体与文件夹开闭图标由原生样式定义 | `MakeDirectory` 补同类图标、行内排布及展开选中态，用 Category 路径作为数据，不移植重命名/删除行为 |
| `AssetViewWidgets.cpp:2514`、`:3062`、`:3114`、`:3147`；`SAssetView.cpp:1296` | `SAssetTileItem` 区分文件夹、图片、名称区与边框；`ContentBrowser.AssetTileItem.*` 根据普通/悬浮/选中/选中悬浮取对应背景；缩略图尺寸影响排布 | `MakeTile` 复刻这些视觉层级与状态，继续使用预生成 JP2；不能只调用 `SImage` 加几行文字就算原生对齐 |
| `Menus/AssetViewMenus.cpp:241`、`:390`、`:576`；`SContentBrowser.cpp:3509` | Settings 有缩略图尺寸及递归过滤；新样式在搜索框后注册 Sort 图标菜单，用 `Icons.SortDown/SortUp` 表示方向 | 缩略图尺寸/递归归 Settings，排序用原生位置的图标下拉；只实现现有路径升降序，不复制原生全部设置 |
| `SContentBrowser.cpp:3550` 起；`SAssetView.cpp:1601` 起 | 新/旧样式容器排布和底部数量显示有差异；新样式支持工具栏换行，旧样式底部有数量文字 | 以 G004 当前实际样式核对间距和数量位置；显示可见/筛选/选中条目数，不把 239,411 原始索引数当可见数；窄窗不挤成多排无分组按钮 |

样式访问继续优先使用 `FAppStyle` 的字体、颜色和 `ContentBrowser.AssetTileItem.*`；工具栏另有注册名为 `ContentBrowser` 的样式集（`ContentBrowserStyle.cpp:15`），不假设它所有键都属于 FAppStyle。需要时通过公开样式注册表取得已注册样式，不 include/移植引擎 Private 类，不新建完整皮肤系统。视觉最终一致性仍需实施时并排窗口验收，实施前仅完成源码比对；本轮已完成部分窗口对照，具体范围见当日验收。

**接口约束：** UI 改排布继续使用 `FRELibraryQuery`、`SelectionRequest`、`RunSelection`、`BindSource` 和 `SelectionMenu`，不新增第二套命令服务。分类范围来自 R5。表格中调整入口是建议方案；原本已确认的操作不能随按钮清理消失。Filters 中“分类”与左树不是两种目录模式。

- [ ] 实施前在 G004 打开原生 Content Browser，记录实际样式、菜单/搜索/路径位置、主题和 DPI，与 RE2UE 同尺度截取对照图；源码存在不等于视觉验收。
- [ ] 完成上述布局对齐。首轮仅实现入口迁移及部分样式，元数据选项/查询复用已实现；用户本次指出的三列、导航、卡片和字体细节仍需 U1–U3，不将旧代码写入视为视觉完成。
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

## R2. 复刻原生资产 Tooltip、按需依赖和定位（历史方案；视觉补齐见 U3）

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

## R3. 依据 Add Content 源码复刻下载窗口（历史方案；精修及单实例见 U5）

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

### 用户后续追加：中英文与下载大小（2026-10-30）

- 已授权直接实施：主浏览器、菜单、收藏、Tooltip、下载/绑定窗口和任务反馈采用 UE 原生 `NSLOCTEXT`、`FText::Format` 与插件语言资源，提供英文及简体中文，跟随编辑器语言。保留原数据标识和报告结构，不增加自定义语言开关或运行时翻译表。
- 核对 NSACloud 下载页及元数据：下载大小复用已有 `compressedSize`；补读 `uncompressedSize` 并保留超过 2 GiB 的数值。界面命名“库包解压大小”，附说明其不是 RE2UE 实际占用、不含游戏解压资源。元数据未返回时显示“未知”。
- 下载卡片颜色读取任务状态，不再比较中文状态消息。游戏名称、上游发布说明、分类/标签及底层格式诊断保留原文；历史报告不追溯翻译。
- 验证语言资源自动加载、英语与 `zh-Hans`/`zh-CN`、格式参数及真实大小字段，复跑浏览/导入回归，并检查实际下载窗口。结果记录在当日的本地化验收文档，不据此勾选尚未完成的 U6/R6。

首轮修复顺序为 R5 → R0 → R3 → R1 → R2 → R4 → R6，已有实现和证据保留。本次执行顺序为上方 **U1 → U2 → U3 → U4 → U5 → U6**；不得重新实施已完成的 R1/R4/R5 后端。沿用当前仓库和 G004 链接，执行前检查当时 Git 状态，保护用户新增修改。

不纳入：3.2、3.3、PAK、GDeflate 空接、动画、额外 LOD/Morph、特殊材质、更广游戏或纹理格式、跨库资产搜索、多实例、集合、直接拖入关卡、双击资产打开、写回 RE、游戏运行时验证。收藏已由后续用户要求加入；左侧搜索只筛选现有库根、已加载分类与已保存收藏，不后台加载所有库。没有证据表明其余内容曾被承诺在首轮全部实现，不把它们伪装成漏项。

## 首轮修复实施记录（历史；不表示 U1–U6 已实施）

用户此前明确要求“开始实施计划”，首轮 R0–R5 已进入实施。源码与部分界面调整已写入；当时测试 28 项成功（25 无警告、3 预期警告），包括实际在线下载和取消。详细证据已汇总到 [当日实施验收记录](../../acceptance/2026-10-30-fixes.md)。本次先核对源码并修订计划，随后用户明确授权实施，U1–U5 已修改，U6 部分验证；视觉缺口不能仅凭既有自动化测试勾选。

R4 的创建和保存沿用现有同步 UE API，在进入调用前显示“创建与保存资产”，不宣称主线程调用中间有单独的绘制帧。

计划整理时曾误运行基线，20 无警告成功、2 带警告成功、3 保存失败，原始日志保留。随后确认当时 G004 正加载同批测试资产，Windows 错误 32 导致保存受阻；关闭编辑器后同套测试通过。实施期间另发现浏览器退出时访问已销毁服务的问题，已移除多余的弱委托解绑；这与历史 Persona 问题分开记录并单独验证。

首轮窗口回归补充：Add Content 对照后修正部分字号/卡片文字；两种 Content Browser 拖放实际保存成功；重启后 A/B 原生编辑器、来源路径正常；三个入口同一 Validate 请求除任务 ID 外结果完全一致。详情见当日验收。**本次复核确认普通布局、描边、阴影、菜单和单实例仍有实际实现缺口，不能都归为“未测”。**
