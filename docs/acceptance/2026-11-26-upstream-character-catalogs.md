# RE9、RE4 与 DMC5 的上游目录和显示名

从 NSACloud 发行索引下载三个发布包，逐包校验 CRC32，只读其中的 GameInfo 和目录 TSV。下表按各包自己的 `fileTypeWhiteList` 统计，条目身份为源路径、平台和语言。比较文件名时统一了路径分隔符，并保留扩展名和大小写。三份可见集合均无重复身份。调查没有安装新库或改写游戏条目。[发行索引](https://raw.githubusercontent.com/NSACloud/RE-Asset-Library-Collection/545c768e5123e72790c23c7e1567cbeec42c26f0/REAssetLib_directory.json)

| 发布包 | 索引日期 | CRC32（十进制） | 全目录行数 | 默认可见 | 有分类 | 显示名区别于文件名 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| RE9 | 2026-03-03 | 2214959416 | 149,401 | 11,822 | 11,792 | 347 |
| RE4 | 2026-04-07 | 3739804996 | 154,022 | 7,338 | 6,899 | 172 |
| DMC5 | 2025-02-27 | 3658268177 | 60,573 | 5,264 | 0 | 0 |

## RE9

发布库角色类有 981 条。347 个不同于源文件名的显示名全部出现在角色类。里昂与格蕾丝的目录包含服装，卡片写明角色、服装、部件和变体编号。299 个平民资产则按性别和可复用部件浏览。以下均取自发布包。

| 文件 | 浏览目录 | 卡片显示名 |
| --- | --- | --- |
| `ch0153_40_00.mesh` | Characters / Leon / RPD | Leon RPD (Torso) 00 |
| `ch0250_40_00.mesh` | Characters / Grace / FBI | Grace FBI (Torso) 00 |
| `ch4000_10_00.mesh` | Characters / Civilians / Male / Heads | ch4000_10_00.mesh |

上游生成脚本先按路径最具体的规则分组，再根据已确认的角色、服装和部件编号生成名字，最后允许按完整路径覆盖。发行包与仓库后续修改有日期差异，例如发布包中的 `wp8000_00.mesh` 位于 Weapons / Other，3 月 28 日的覆盖表才将它改成 Items / Other 下的 Hip Pouch。使用上游元数据时应记录其来自哪个版本。[生成脚本](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/ExtraUtils/Scripts/RE9/generateCatalogOverrides_RE9.py) · [后续覆盖表](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/ExtraUtils/Scripts/RE9/Overrides/Diff_REAssetCatalog_RE9_20260328_175628.tsv)

## RE4

570 条角色记录全部沿用文件名。41 条归入 Leon，32 条归入 Ada，30 条归入 Ashley，另有 349 条在 Characters / Other。例如 `cha000_00.mesh` 在 Characters / Leon 下。上游用角色路径划目录，另用游戏物品 ID 表提供部分可搜索名称。默认可见的改名记录全部位于武器（43 条）和物品（129 条）。例如 Weapons / Pistols 下的 `wp4002_00.mesh` 显示为 Red9，Items / Healing Items 下的 `sm71_500_00.mesh` 显示为 Green Herb。物品表中也有废弃占位文字，例如 `sm70_506_00.mesh`，直接导入物品表时需要辨别这些记录。[目录脚本](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/ExtraUtils/Scripts/RE4/generateCatalogOverrides_RE4.py) · [物品 ID 表](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/ExtraUtils/Scripts/RE4/RE4ItemIDDump.json)

## DMC5

5,065 个模型与 199 个物理链的 Category 均为空，Display Name 均为源文件名。源路径已经携带不少可以直接验证的信息，例如 `character/player/pl0000_nero/pl0000_01_head/pl0000_01.mesh` 同时标有 Nero 和 head，其他路径也明确写有 Dante、Vergil、Lady、Trish 或 Nico。原始路径的第一层包括 props（3,519 条）、environments（771 条）与 character（588 条）。这些是源目录线索，不能算作上游已经创建的浏览目录。特别是 `character/player` 之下也有 Nico，单凭此层无法确定某个角色在游戏中可操作。

## 给 RE2UE 的讨论建议

按各游戏可核实的信息决定细分程度。可确认角色、服装、部件时，可以像 RE9 一样让用户直接找到一件可用资产；仅确认归属时，先像 RE4 一样按人物分组并保留原文件名。有游戏物品表时再给武器或道具采用游戏内名称。DMC5 说明缺少上游分类时可以从完整路径开始核对。比如上述 Nero 记录足以建议“角色 / 尼禄”和“尼禄 · 头部”，只有编号的部件则需要角色资产引用或其他游戏内证据。三个游戏的部件编号并不构成跨游戏通用规则。
