# 鬼武者正式候选库的双语浏览验收

2026-11-26，使用 UE 5.8、D3D12 和资源浏览器实际 Slate 控件。隔离宿主从项目 Saved 目录读取与发布候选相同的 ONIMUSHA 包，使用原有的 5,661 个工作区缩略图文件。候选包 SHA-256 为 `3adcdaeed48a1a75489acec65e5a89b266065ef9bdf9ee148b7c5dedae8a9104`，包含 108,743 条记录，其中 220 条使用本轮整理的双语目录或名称。宿主默认可浏览 26,234 条记录。

| 界面检查 | 英文 | 简体中文 |
| --- | --- | --- |
| Characters 下的角色文件夹和左侧树 | [文件夹](en-folders.png) | [文件夹](zh-Hans-folders.png) |
| 双击武藏文件夹后的目录、面包屑和 14 项资产 | [武藏](en-costumes.png) | [武藏](zh-Hans-costumes.png) |
| 佐佐木岩流的 12 项资产，保留未命名部件的文件名 | [岩流](en-ganryu.png) | [岩流](zh-Hans-ganryu.png) |
| Weapons/Swords 的 21 项资产 | [刀剑](en-swords.png) | [刀剑](zh-Hans-swords.png) |
| 英文界面搜“佐佐木小次郎”，中文界面搜“Ganryu” | [搜索](en-cross-search.png) | [搜索](zh-Hans-cross-search.png) |
| 从卡片取得的实际悬停提示，同时列出两种名称和原始逻辑路径 | [悬停提示](en-tooltip.png) | [悬停提示](zh-Hans-tooltip.png) |

宿主专用测试 `RE2UE.Pilot.FormalBilingual` 对同一浏览器切换 `en` 和 `zh-Hans`，核对当前目录标识、文件夹卡片双击、筛选项文字和筛选结果，在网格、列表、分栏三种视图中读取已生成控件的文字。悬停截图取自实际卡片绑定的提示控件，单独打开以便完整截取。

两个界面分别使用搜索栏查询 `Ganryu`、`岩流`、`佐佐木小次郎`，均返回同一组 12 项。用 `ch033_00_00.mesh` 查询均返回唯一一项，路径为 `art/model/character/ch0/ch033_00/00/ch033_00_00.mesh`。筛选 `Enemies/Sasaki Ganryu` 在两种语言下均保留 12 项。
