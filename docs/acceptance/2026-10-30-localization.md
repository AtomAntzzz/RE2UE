# 中英文与下载大小（2026-10-30）

本次按用户追加要求实施；保留此前未提交修改。没有改变首轮整体验收的“部分完成”状态。

## 实现

- 使用 UE 原生 `NSLOCTEXT`、`FText::Format`、插件 `LocalizationTargets` 和 `.locres/.locmeta`，共 294 条英文/简体中文文本。覆盖主浏览器与入口、收藏/搜索、筛选/设置、Tooltip、下载/绑定窗口、拖放及任务反馈。按编辑器语言加载，不增加独立语言开关。
- UI 直接使用 `FText`；已有服务的 `FString` 消息在产生时转为当前语言，不改动请求、配置、枚举标识和报告格式。旧检查缓存/任务报告保留生成时的语言；游戏名称、外部分类/标签/发布说明、底层文件格式诊断及错误代码保留原文。
- 下载卡片颜色改读任务状态，消除对中文状态消息的比较。
- 下载详情增加“下载大小 / 库包解压大小”，分别读取已有 `compressedSize` 和新增 `uncompressedSize`，使用 `int64` 保存、`FText::AsMemory` 显示。未知显示“未知”，不显示误导性的零。后者不是 RE2UE 实际占用，也不含解压的游戏文件，Tooltip 中有说明。
- `scripts/localize.ps1` 通过 UE 命令行收集源码、更新 archive 并生成资源，校验格式参数；运行时不依赖 Python。维护说明在 `Content/Localization/RE2UE/README.md`。

## 来源核对

本地 NSACloud `RE-Asset-Library/__init__.py:402–403` 分别显示两项大小，`modules/asset/re_asset_operators.py` 将索引、gameinfo、blend 和缩略图等库文件求和得到 `uncompressedSize`。在线目录的 16 项均有两字段。真实 DD2 为 160884421 / 2807646331 字节；部分库解压大小超过 2 GiB，因此不沿用压缩包读取的 32 位大小上限。

## 已验证

- `build-complete.log`：最终 C++ 构建成功。宿主其他插件有既有依赖声明警告。
- `localize-complete.log`：UE 原生收集/编译退出码 0；294 条中文译文无空项，格式参数集合与英文一致。`git diff --check` 通过。
- 全套自动化 `tests.json`：34 项报告成功，28 项无警告、6 项带警告，0 失败/未执行。警告包含故障注入保存失败、刻意缺失的缓存以及宿主其他插件的网络请求。在线下载验收开关未启用；渲染截图夹具在 NullRHI 下跳过，不能计为本次实窗证据。
- 新增 `RE2UE.Localization.EditorLanguages`：不手动载入测试资源，验证插件描述符自动加载；`zh-Hans`、`en`、`zh-CN` 均正确显示按钮、收藏、实际服务错误和大小/计数格式，并恢复原语言。
- 扩展元数据测试：真实 DD2 的压缩大小及超过 2 GiB 的解压大小正确保留；缺失、负数、零、小数及超出 JSON 精确整数范围的大小被拒绝；RE2 DX11/RT 的显式来源选择仍正确。
- 中文实窗 `installer-zh.jpg`：在线查询 DD2，显示 153.431 MiB / 2.614 GiB；按钮、搜索、收藏、下载状态等为中文。图片仍保持 460×215，新增两行文字在默认窗口可见。
- 补齐标签页名称及拖放文案后，重新构建与生成语言资源；`tests-final.json` 的 6 项针对性回归全部通过，0 警告/失败。
- 英文实窗 `installer-en.jpg`：英文浏览器、收藏及下载窗口显示正确，实际在线查询同样显示 `Download size: 153.431 MiB` 和 `Unpacked library size: 2.614 GiB`；默认窗口中两行大小和操作按钮均可见。未遍历每条错误提示的实窗表现。

证据目录：`Saved/Acceptance/2026-10-30-localization/`。首次用 G004 执行语言收集时，宿主构造函数打印错误造成命令行退出码 1；已改为无工程的引擎命令行，最终成功，未忽略退出码。

## 2026-11-26 导入与资产库按钮

在 UE 5.8 隔离编辑器中，使用 D3D12 分别显示英文和简体中文的设置菜单、建库窗口、缩略图维护窗口。六处按钮文字均可见，默认窗口宽度下没有截断。

| 位置 | 英文 | 简体中文 |
| --- | --- | --- |
| 设置 · 导入选项 | Replace Existing Assets | 替换已有资产 |
| 设置 · 导入选项 | Import Folder… | 导入文件夹… |
| 建库窗口主按钮 | Create Library | 创建资产库 |
| 缩略图维护 · 源目录 | Browse… | 浏览… |
| 缩略图维护 · JP2 文件夹 | Import Thumbnails… | 导入缩略图… |
| 缩略图维护窗口主按钮 | Generate Missing | 生成缺失缩略图 |

提示中说明了按原路径导入的目标目录、替换开关影响的资产及依赖、导入 JP2 时保留已有图片，以及按游戏源文件生成缺失缩略图的范围。此次变更涉及的 17 个英文键与简体中文翻译已逐项核对并编译为 UE 语言资源。

隔离主机通过了三项自动化检查（EditorLanguages、BrowserChromeLayout、LibraryCreatorState）。其中布局检查期间编辑器的联网状态探测超时一次，三项均无失败。截图使用临时测试入口采集，发布构建已移除该入口。[双语窗口截图](<F:/Reverse/REEngine/output/RE2UE-20261126-ui/captures/overview.jpg>) · [自动化报告](<F:/Reverse/REEngine/output/RE2UE-20261126-ui/tests/index.json>)
