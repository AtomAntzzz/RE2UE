# 2026-10-30 UI 精修验收

本记录对应修复计划 U1–U6，保留此前 DD2 导入与重开证据，不把历史通过当作本轮视觉通过。证据目录：`Saved/Acceptance/2026-10-30-ui-refinement/`。

## 已修改

- 主浏览器：三列、可收起的原生筛选标签、同排动作/前后退/路径/设置；路径下拉及最近目录，Alt+左右和鼠标侧键；Window/Tools/Tab 同款图标。
- 六档 Thumbnail Size、资产区域 Ctrl+滚轮及 Ctrl+Shift；升降序图标；文件夹独立样式、资产底色/描边/阴影、左下状态图标和共享 Tooltip 状态。
- 绑定窗口：DD2/stm 下拉、目录选择、保存/取消、单实例；保留旧备注和导入目标。目标移到 Settings，底部当前库菜单提供来源摘要和绑定入口。
- 下载窗口：102×153 卡片、阴影内选中框、名称与状态、等比详情图，单实例复用现有下载任务。
- RevisionControl 三张 SVG 直接由 EngineContentDir 引用；没有复制图片，没有新增 SourceControl 模块依赖。未改来源记录、MD5 或导入后端。

## 行为及审查证据

- `test-red.log`：新增导航/缩放测试实际失败，后退仍在当前目录、Ctrl+滚轮不改变尺寸。
- `test-interaction-index.json`：新增交互测试通过，涵盖历史截断/重复目录、失败切库保持上下文、筛选启停/移除、普通滚轮及缩放边界。
- 独立审查发现工具栏不显示溢出、宽列缩窗挤压、重复路径重载游标错位和文件夹阴影边距层级错误。均已修改；`test-review-red.log` 留有后两项行为问题中的历史/宽度失败证据。
- `test-final-index.json`：交互测试通过，但全套的一项受到宿主工程 SVN 超时错误污染，不计整套通过。`scripts/test.ps1` 改为测试进程使用 `-SCCProvider=None`，不依赖外部版本库；本次运行前后保存并恢复宿主 SourceControlSettings。
- 下载状态截图使用明确标记的双卡片测试夹具。它只能验证状态表现与切换，不代表真实上游新增第二库或发生升级。

## 实窗验收

最终构建 `build-fixture.log` 为 Succeeded。`test-final-sccnone-index.json` 共 30 项：26 成功、4 带警告成功，0 失败、0 未运行。警告分别涉及故障注入的保存失败清理、故意缺失索引的导航测试、缓存重建，以及 QueuedImport 中 Windows Error 32 文件占用；最后一项不是纯粹的预期故障注入，不能把所有警告统称无影响。测试断言通过，文件占用警告仍保留在日志。

渲染测试 `visual-report/index.json`：1 成功，0 警告/失败；已查看六张 `fixture-*.png`。夹具验证未安装、查询、下载、已安装、可更新、失败的卡片表现及双卡状态隔离；下载夹具未设置活动下载对象，因此不证明底部取消按钮或真实取消流程。真实在线下载/取消仍引用上一轮证据。

| 已实测范围 | 新证据（相对于证据目录） |
| --- | --- |
| 无筛选时收起中列；有筛选时三列；工具栏、路径、齿轮同排 | `ui/browser-1200-no-filter.jpg`、`ui/browser-three-columns.jpg` |
| 窄窗口保留三列，Add/Validate/Import/Flat Import 可从溢出菜单访问 | `ui/browser-800-three-columns.jpg`、`ui/browser-800-overflow.jpg` |
| Thumbnail Size 六档，无滑条 | `ui/thumbnail-size-menu.jpg` |
| 底部当前库、来源子菜单及绑定入口，无重复库描述 | `ui/library-source-menu.jpg` |
| 绑定两列、下拉、目录选择、取消；重复打开仍为同一窗口 | `ui/source-binding.jpg`、`ui/binding-single-instance.json`；实际目录选择器打开至 DD2Game，取消未改输入 |
| 下载窗口真实 DD2 已安装表现，无选中框尾部多余区域；重复打开同一窗口 | `ui/installer-installed.jpg`、`ui/installer-single-instance.json` |

宽窗口截图实际为 1202×700，窄窗口为 797×500（含捕获窗口边界），文件名只是目标尺寸简称。绑定捕获为 486×219；下载窗口采用 900×500 客户区，捕获含窗口边框约 906×538。没有把捕获像素与 Slate 逻辑尺寸混为一谈。

Widget Reflector 实际使用，Application Scale=1.0。`ui/reflector-re-filter.jpg` 记录 SREFilter → SFilterCheckBox，DesiredSize=52×24、实际 176×24；原生 `ui/reflector-native-filter.jpg` 记录 SAssetFilter → SFilterCheckBox，定位到公开 SBasicFilterBar.h。`reflector-native-card.jpg` 记录 SAssetTileItem → SBorder → SOverlay，`reflector-re-folder.jpg` 记录 RE 文件夹独立阴影/图像层；`reflector-native-path.jpg` 与 `reflector-re-path.jpg` 记录原生 SNavigationBar 和 RE SComboButton/SBreadcrumbTrail。源码路径与截图一并供复核。`ui/reflector-re-card-before-fix.png` 是修复前记录，不是最终通过图。

## 尚未闭合的 U6 范围

- 未遍历所有组件的悬浮、失焦、禁用、错误和长内容状态；未完成所有来源/映射状态的视觉矩阵，以及 Tooltip 按住 Ctrl+Alt、松开、屏幕边缘的逐项实测。
- Ctrl+滚轮/Shift、历史与筛选行为已有自动化验证，物理组合键滚轮尚未逐档实测；绑定未保存草稿、切库、修改导入目标后的实际拖放仍待本版完整回归。
- 下载六状态为明确标记的夹具；未发生真实上游更新，未在本版重新执行下载中重复打开/取消全部组合。
- 本版没有重新完成两种实际拖放、保存重开及性能采样。旧证据保留原范围；不以本次 30 项通过替代这些实窗验收。原生绑定/下载窗口与全部卡片状态的同尺度截图矩阵仍不完整。

因此 U1–U5 的代码已经实施，U6 为部分验证，不将整体视觉对齐标成全部完成。原画布保持“部分完成”，无须改写历史完成范围。

## 后续：添加全部上游库卡片

用户为多库交互测试要求加入全部已有库。`DefaultRE2UE.ini` 现包含上游目录的 16 个库包：DD2、RE3RT、RE4、MHWILDS、PRAG、RE9、MHRSB、MHS3、ONI2、RE2DX11、RE2RT、RE3、RE7RT、RE8、SF6、DMC5。添加时保留了 DD2 的旧预览设置；随后按用户要求，全部库已换成独立官方卡片图和详情图，见 [图片验收](2026-10-30-library-art.md)。新增库按需下载，本次未下载全部包，也不扩大模型导入支持。已确认本地 MHW/PRAGMATA 有 natives 目录，尚未检查内容完整性或配置其来源绑定。

上游 RE2 DX11 与 RT 两项共用 gameName=RE2RT，所以只对这两张卡片配置明确的 FileId，下载目录解析按游戏与该 ID 选择；其他库仍按唯一游戏项选择。沿用现有 FRELibraryCard.FileId，未新增服务或通用选择框架。在线 DD2 测试改为按 Id 找卡片，不再假定总共只有一张卡片。

证据：`Saved/Acceptance/2026-10-30-multi-library/`。配置逐项覆盖全部 16 项且无重复来源；新增测试实际复现版本选择失败（test-red），修复后构建成功，下载元数据/本地状态/完整性三项测试通过，0 警告/失败。未执行全部游戏包下载或模型导入验收；原有 UI 完整状态矩阵仍保持上方未完成范围。
