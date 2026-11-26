# 《鬼武者：剑之道》正式库双语命名验收

适用游戏 build 24769601，UE 5.8 / Win64。G004 使用原库标识 ONIMUSHA 和原安装位置。全库有 108,743 条源记录，项目默认显示类型下可浏览 26,234 条。本次给 220 个已核实的模型分组，共 29 个人物模型、168 个敌人模型和 23 个武器模型。187 张卡片有新的中英文名称，另 33 件只确认了归属，按原文件名显示。其他 108,523 条沿用现有目录和名称。

[中英文词表和 Wiki 来源](2026-11-26-onimusha-naming-glossary.md) · [逐条模型证据和共享外观](2026-11-26-onimusha-formal-names.md) · [正式安装与读回记录](evidence/2026-11-26-onimusha-formal-install.json) · [12 张中英文界面实拍](evidence/2026-11-26-onimusha-formal-browser/README.md)

## 编辑器里的结果

| 浏览位置 | 英文界面 | 简体中文界面 |
| --- | --- | --- |
| 通用分类 | Characters、Enemies、Weapons/Swords | Characters、Enemies、Weapons/Swords |
| 武藏的目录和一张卡片 | Characters/Miyamoto Musashi → Miyamoto Musashi · Head | Characters/宫本武藏 → 宫本武藏 · 头部 |
| 岩流的目录 | Enemies/Sasaki Ganryu，12 件 | Enemies/佐佐木岩流，12 件 |

同一窗口切换语言后，目录选择仍指向同一人物。用 Ganryu、岩流或佐佐木小次郎搜索都得到同一组 12 个条目。用 ch033_00_00.mesh 在两种界面都能唯一命中同一个模型。悬停显示中英文名称和原逻辑路径。另实测武藏目录 14 件，刀剑目录 21 件。界面实拍来自使用相同正式包与原缩略图的独立 D3D12 工程。

## 发布与复核

- 在 Windows 用户实际使用的库目录安装，发布后从普通用户进程核对打开文件的物理路径。正式包 SHA-256 为 `3adcdaeed48a1a75489acec65e5a89b266065ef9bdf9ee148b7c5dedae8a9104`。首次命令行写入落到 Codex 的 Windows 重定向目录，复核时发现后改由普通用户进程发布，并把那份临时副本移出了活动目录。
- 全部 108,743 行的源路径、平台、语言、版本和标签逐行一致。包内只有目录 TSV 有差异。现有工作区 5,661 张缩略图文件名、数量和 SHA-256 全部一致。正式库仍为 DD2、MHWILDS、ONIMUSHA、PRAGMATA 四个。
- 编译后检查旧库读写、双语工作区保存、差异导出、重新打包、首次打开与缓存命中。最终模块同时读取《荒野》仍有效的第三版索引（282,038 条）和《鬼武者》的双语目录。插件读取原版六列、七列及双语十列目录，双语正式库需使用更新后的插件。
- G004 实际加载更新后的 DLL，进入 RE Asset Browser，按当前正式库位置打开全部记录，核对武藏头部的两种显示名、别名和原文件名。首次从旧库切换时重建了第四版索引；正式包再次打开可直接读取。工作区四项回归及隔离工程双语实窗断言均通过。G004 启动日志另有网络探测超时和 DD2 既有工作区提示。
- 验收后恢复了 G004 原浏览历史，逐文件核对项目设置与导入映射。发布时插件按既有逻辑刷新了《鬼武者》的 Validate 状态缓存，刷新后只剩绑定标记。备份未包含这份缓存，无法核实此前有几条状态。后续仍可重新 Validate。给其他游戏沿用有效的第三版索引，避免这次格式升级触发同样的刷新。

## 备份与恢复

本机保留[发布前的库包、索引、工作区及设置备份](F:/Reverse/REEngine/output/Onimusha-Formal-Bilingual/Backup)及[完整发布与测试记录](F:/Reverse/REEngine/output/Onimusha-Formal-Bilingual)。原包 SHA-256 为 `b952cfac8488ef94aeb15746235020039bfa7f45cb170d66ff2ca1732a197b2b`。若恢复本次发布前的版本，在编辑器关闭时将备份中的同名包及索引恢复到用户实际的 `%LOCALAPPDATA%/RE2UE/Libraries`。将 `G004-before-2026112603.modules` 恢复为 G004 插件 `Binaries/Win64/UnrealEditor.modules`，它指向保留的原 DLL `2026112602`。

该命名方法已进入[交付标准 R27](../re-engine-games/delivery-standard.md)。本轮覆盖当前正式库内有身份依据的模型。其他游戏的词表、未收录的 DLC 和其余模型均未在这次发布中命名；已有 UE 资产无需重导。
