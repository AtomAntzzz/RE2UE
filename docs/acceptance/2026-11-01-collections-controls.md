# Collections 搜索与高度调整

## 原生实现与原因

- UE 5.8 `ContentBrowser/Private/Widgets/SContentBrowserSourceTree.cpp` 使用 `SSearchToggleButton`，显示搜索时展开面板，折叠面板时关闭搜索。`ToolWidgets/Private/SSearchToggleButton.cpp` 提供原生放大镜、焦点处理和隐藏时清空文字的行为。
- `SContentBrowser.cpp` 的 Collections 分隔槽在展开时使用 `FractionOfParent`，折叠时使用 `SizeToContent`。新版 SourceTree 的空面板默认也按比例分配。
- RE2UE 之前未添加搜索开关，并将空集合面板设为 `SizeToContent`，同时强制 `Resizable(true)`。`Slate/Private/Widgets/Layout/SSplitter.cpp` 对定高槽回调的是像素长度，对比例槽回调的才是比例；旧回调将两者均存入 `CollectionsFraction`，因此拖动没有预期效果，还会影响后续分配。

## 修改

- Collections 标题右侧增加与 Favorites 相同的原生搜索开关，使用相同的搜索栏底色和边距；展开搜索会展开面板，隐藏搜索会清空筛选，折叠面板会同时关闭搜索。
- 展开的 Collections 始终按比例分配高度，空集合也能拖动；取消强制可调整设置，让折叠状态使用原生不可拖动行为。
- 保留原有比例保存方式，移除不再用于布局的集合数量字段。没有新增模块依赖、配置开关或保存格式。

## 验证

扩展 `RE2UE.UI.BrowserSources`，直接查找实际搜索控件，并向实际 `SSplitter` 发送鼠标事件。覆盖搜索显隐、清空筛选、面板折叠联动、空/非空集合的高度变化、比例保存，以及折叠状态不能拖动。检查前按 Slate 的正常流程刷新布局与绑定属性。

旧实现的回归出现缺少搜索开关和高度不变化的失败。最终编译通过（`build-tested.log`），5 项浏览器回归通过：4 项无警告，1 项含刻意读取不存在库的警告，0 失败/未执行/运行中（`tests-final.json`）。测试覆盖真实 Slate 控件的鼠标事件与布局，不等同于实窗截图验收。测试后恢复宿主 SourceControl 配置。

证据目录：`Saved/Acceptance/2026-11-01-collections-controls/`。
