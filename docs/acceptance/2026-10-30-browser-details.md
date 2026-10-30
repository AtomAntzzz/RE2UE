# 浏览器四项视觉修正（2026-10-30）

用户要求默认资产状态用问号、启用筛选后显示红点、去掉工具栏溢出菜单、导航按钮边距对齐原生。沿用当前服务、过滤条件和历史导航。

## 源码依据及修改

- 未知/未检查的卡片和 Tooltip 通过共用 StatusIcon 显示 `FAppStyle` 的 `SourceControl.StatusIcon.Unknown`。`EditorStyle/Private/StarshipStyle.cpp:8273` 注册该问号 SVG，无需 SourceControl 模块依赖。警告/通过仍显示原有状态；底部库入口保持 RevisionControl 图标。
- `ToolWidgets/Public/Filters/SBasicFilterBar.h:263/914` 使用 SLayeredImage，在 `Icons.Filter` 上叠 `Icons.BadgeModified`，只在至少一个筛选启用时显示；已固定但全部禁用不会显示。RE 复用该叠图方式及 SimpleComboButtonWithIcon、ContentPadding=(1,0)。
- `ContentBrowserStyle.cpp:359` 明确 `SetAllowWrapButton(false)`，注释 “Never show the wrap button, just clip”。删除 RE 强制开启的行为，窄窗按 Slate 裁切。此前溢出菜单的验收截图作为历史证据，已不代表本次目标行为。
- `ContentBrowserMenus.cpp:252–284` 的前进/后退使用 `SActionButton(Simple)`。RE 改用同款控件，按钮及路径外边距读取 `ContentBrowser.ToolBar.BlockPadding`（水平2、垂直0），取消手写 SButton 的2像素内边距。

## 验证

证据目录：`Saved/Acceptance/2026-10-30-browser-details/`。

- `build.log`：最终构建成功。首次编译缺少 ToolBarStyle.h，补上后通过，首次日志保留为 build-missing-include.log。
- `test-index.json` / `test.log`：最终编译后运行 BrowserNavigationAndZoom，1 项带警告通过、0 失败。唯一警告是用例故意读取 does-not-exist.reassetlib.index，验证失败加载保留原导航；不是新增错误。
- `default-no-overflow.jpg`：正常编辑器中的 RE 浏览器与原生 Content Browser 并排；默认资产为问号，窄栏动作由 Slate 裁切，没有收纳箭头；前后退采用同款控件并读取同一边距。没有另做 Widget Reflector 像素测量。
- `filter-enabled.jpg`、`filter-disabled.jpg`、`filter-removed.jpg`：实际点击已知本地可用筛选，启用显示红点；固定标签仍在但停用后红点消失；中键移除后回到原视图。检查后已移除该临时筛选。
- `unknown-tooltip.jpg`：实际未检查条目的卡片与 Tooltip 同时显示问号和准确状态文字。可用筛选下已存在的异常条目仍显示警告图形。

此处仅记录四项修改，不将 U6 整体状态改为已完成。

## 追加：工具栏溢出按钮仍出现（复现后修正）

用户实测发现溢出菜单仍存在，窄窗时叠到 Add 下方。上面的 `default-no-overflow.jpg` 观察及导航测试不足以证明此项完成，原“没有收纳箭头”的验收结论撤回，以本次验证为准。

根因：UE 5.8 `SClippingHorizontalBox::OnArrangeChildren` 在关闭 wrap 开关后仍调用 `PrioritizedResize`，传入零按钮宽度及索引 0；每项默认 `VisibleInOverflow=true`，裁掉按钮时仍产生 WrapButtonX，后续按这个位置安排溢出按钮，落到工具栏起点。RE 现在给 Add、Validate、Import、Flat Import 都传入 `VisibleInOverflow=false`，同时保留 `SetAllowWrapButton(false)` 和正常裁切。未修改引擎源码或加入额外布局框架。

证据目录：`Saved/Acceptance/2026-10-30-toolbar-overflow/`。

- 新增 `RE2UE.UI.BrowserToolbarClipping`：遍历实际浏览器的工具栏，执行 1000→250→100→1→1000 宽度布局，检查溢出按钮不参加布局、Add 在可容纳宽度可见、其他按钮被裁切且拉宽后恢复。
- `test-red.json` / `test-red.log`：旧实现于 250、100、1 三种宽度检出溢出按钮；测试失败。
- `build-green.log`：最终构建成功（23.48 秒）。`test-green.json` / `test-green.log`：修复后 1 项通过、0 警告、0 失败。仅运行本项布局回归，没有重新运行全量导入验收。测试宿主启动阶段仍有其他插件的既有错误日志，不归入此用例的通过范围。
- `before.jpg`：修复前浮动浏览器；`narrow.jpg`：缩窄后 Import/Flat Import 被裁切，Add 下没有额外按钮；`narrow-add-menu.jpg`：实际点击 Add，弹出正确的添加菜单；`expanded.jpg`：随后最大化窗口，四个按钮全部恢复。结束时回到浮动窗口。

测试临时更改的宿主 SourceControl 设置已从本轮备份恢复。此次不扩大 U6 的整体完成状态。

## 追加：部分越界时保留按钮可见部分

上一轮的测试只验证“不出现溢出菜单”，还明确断言窄栏减少按钮数量，因此没有覆盖本轮要求的部分裁切。该断言现已改为逐个切到四个按钮中间，保留四项布局及原尺寸、位置，仅通过边界裁切隐藏越界像素。

源码核对：原生新版 `Menus/ContentBrowserMenus.cpp:130` 注册 `SlimWrappingToolBar`，`MultiBox.cpp:1208` 构建 `SPrioritizedWrapBox`，后者 `Construct` 设置 `ClipToBounds`。旧 `SClippingHorizontalBox::PrioritizedResize` 的 `AllowClipping` 控制整项移除，并非像素裁切。最终保留 RE 现有 builder，对四项设置 `AllowClipping=false`、`VisibleInOverflow=false`，工具栏根 Widget 设置 `ClipToBounds`；不更改按钮动作、导航或引擎源码。

曾直接尝试原生新版类型，但本机 UE 5.8 的 `SPrioritizedWrapBox` 在只有不可换行按钮组时，`GetDesiredSize` 的循环受 `HasMoreRemovableBlocks()` 限制，生成空布局；测试和实际编辑器均观察到四项按钮消失。原生完整工具栏含可换行导航组，不走此组合。最终没有保留该尝试、局部 builder 子类或诊断输出，也未为此扩大整条导航栏的修改范围。

证据目录：`Saved/Acceptance/2026-10-30-toolbar-partial/`。

- `test-red.json` / `test-red.log`：旧实现分别将四项从边界处整项移除，新的部分裁切测试失败。
- `test-first-layout.json` / `test-wrapping-attempt.log`：直接替换新版布局的失败证据，未作为最终实现。
- `build-green.log`：最终构建成功（23.10 秒）。`test-green.json` / `test-green.log`：`RE2UE.UI.BrowserToolbarClipping` 1 项通过、0 警告、0 失败；逐项切到按钮中间，不移除、不压缩、不换行、不新增溢出按钮，重新拉宽保留全部按钮。未重跑全量导入测试。

宿主 SourceControl 设置已恢复本轮备份，其他已有工作区修改保留。

实际窗口验证：`partial-import.png` 中 Import 保留图标及开头文字，右侧越界部分被切掉，没有整项消失，也没有画到前进/后退按钮上；`expanded.png` 中最大化后四个按钮恢复完整显示。随后恢复浮动窗口，编辑器运行最终版本。
