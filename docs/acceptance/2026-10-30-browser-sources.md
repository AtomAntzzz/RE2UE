# 路径伸展、搜索宽度与 Favorites（2026-10-30）

本次用户明确要求修改三处 UI；收藏替换之前“不纳入”的约定。没有扩展到 Collections、跨库资产搜索或新的导入能力。

## 源码依据与修改

- UE 5.8 `ContentBrowserMenus.cpp:321–322`：路径为 `StretchContent`、填充系数1。RE 去掉动作/路径的45%/55%分配，动作按内容宽度、路径填充余量；两者统一使用 `FillContentWidth`，窄窗仍只裁掉按钮越界像素。
- 同文件 `381–405`：常规资产搜索上限640。RE 保留独立搜索行，限制为640 Slate单位，窄窗收缩；未复制极长查询突破常规上限的分支。
- `SContentBrowser.cpp:3568–3573`、`Widgets/SContentBrowserSourceTree.cpp`：左侧 Favorites/Paths 采用20%/80%可拖分隔、折叠区域、同款标题/背景/边距及公开 `SSearchToggleButton`。目录搜索保留父链、匹配高亮，清空恢复展开状态；收藏支持右键加入/移除、搜索和导航。库ID+分类路径与分区偏好存入已有项目 Settings.ini。
- 复用现有分类树、导航、异步库加载与 ToolWidgets 依赖；不引入新服务或引擎私有类。

## 验证范围

证据目录：`Saved/Acceptance/2026-10-30-browser-sources/`。

- 构建成功，见 `build.log`。首次新增源文件未被 UBT 目录缓存收录的链接失败保留在 `build-stale-source-cache.log`；刷新 Build.cs 时间戳后已正常编入，无 Build.cs 内容修改。
- 最终针对性自动测试4项通过：BrowserChromeLayout、BrowserSources、BrowserToolbarClipping、BrowserNavigationAndZoom。前三项无警告；导航失败路径故意读取不存在的库索引，产生1条预期警告。见 `test-final.json`、`test-final.log`。
- 布局测试覆盖2000/800/350宽度、路径右边缘、宽窗完整动作栏、搜索640上限与窄窗收缩；既有工具栏逐按钮中点裁切回归保留。首版测试漏查动作栏宽窗下限，实窗发现动作栏被分配为零，修正混用 Stretch/StretchContent 并补断言后通过。
- 数据测试覆盖目录匹配/父链/无结果/清空恢复、同路径不同库的收藏身份、增加/移除、按库保存及同库分类跳转。测试恢复原项目设置，不留下合成收藏。
- 实窗确认：窄窗仍显示部分裁切按钮；最大化时四按钮完整、路径直达右侧设置、资产搜索不再铺满；搜索 Weapons 只保留 DD2/Equipment 下两个匹配分类。截图 `narrow.png`、`wide-search.png`。
- 实窗已看到 Add to Favorites 入口，但自动控制工具在后续输入时切换焦点并关闭菜单，未取得成功鼠标添加的证据。收藏行为目前由自动测试验证；跨库收藏实际点击、编辑器重启后的收藏恢复未做人工闭环，不能写为已验收。
- 最后复查发现清空搜索后重用的树行仍保留旧高亮，改成动态 HighlightText 绑定并重新构建/测试。

本记录只覆盖本次三项修改，U6整体视觉及交互矩阵仍为部分验证。原画布仅同步两处收藏范围表述，保留其他内容与布局；备份及更新脚本在上述证据目录。
