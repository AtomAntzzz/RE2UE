# RE2UE 编辑器本地化

原文语言为 `en`，简体中文为 `zh-Hans`。插件通过 `.uplugin` 的 `LocalizationTargets / Editor` 自动加载 UE 原生 `.locmeta` 和 `.locres`，跟随编辑器语言。修改编辑器语言后按 UE 的提示重启；插件不增加单独的语言开关。

## 更新文字

1. 在源码中使用 `NSLOCTEXT("RE2UE", "稳定的键", "English source")`；带参数的文字使用 `FText::Format`。路径、资产键、JSON 字段、配置节名及枚举值等数据标识不翻译。
2. 运行 `./scripts/localize.ps1 -ProjectRoot <宿主工程>`，重新收集源码并更新 manifest/archive。
3. 编辑 `zh-Hans/RE2UE.archive` 对应条目的 `Translation.Text`，保留 `{0}` 等格式参数，再运行同一脚本编译语言资源。提交两个语言的 archive/locres 以及 manifest/locmeta。

脚本读取宿主 `.ue-py-config.json` 确定引擎位置，但收集和编译在无工程的 UE 命令行中运行，不加载宿主游戏插件；不依赖 Python。

翻译文件使用 UTF-8 保存。脚本已显式按 UTF-8 读取 UE 输出，兼容 Windows PowerShell 5.1 与 PowerShell 7；不要省略该编码参数，旧版 PowerShell 会将无 BOM 的 UTF-8 当成本地编码，导致中文和 JSON 引号损坏。只修改中文译文无需重新编译 C++，生成语言资源后重启编辑器即可。

## 范围

主浏览器、收藏/搜索、筛选/设置、下载窗口、绑定窗口、资产提示、任务和检查反馈使用中英文文本。游戏名称、库作者的发布说明、标签、原始资产路径，以及底层文件格式诊断和错误代码保留原文。资产库可以提供简体中文显示名和目录名，界面随编辑器语言选用；未提供译名的记录沿用目录中的原文。名称、别名和原始文件名可在两种界面语言下搜索。既有检查缓存和任务报告中的消息保留生成时的语言；新运行的检查和任务使用当前语言，不改动持久化数据结构。

下载详情的“下载大小”和“库包解压大小”分别来自 NSACloud 目录的 `compressedSize` 和 `uncompressedSize`，用 UE `FText::AsMemory` 显示单位。后者不包含解压的游戏资源，也不是 RE2UE 的实际磁盘占用：本插件保留压缩 `.reassetlib` 包。
