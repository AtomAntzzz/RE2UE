# 《鬼武者：剑之道》命名试验库与样本对照

试验库选自 build 24769601 的正式库，包含 **27 个模型**：武藏 6 件、三名重要人物各 1 件、敌人与对手 12 件、武器与刀鞘 6 件。每条保留原逻辑路径、平台、语言、实际版本及同一张原库缩略图。正式库中这 27 条的 DisplayName 都是文件名，原始分类列均为空，浏览器按已有规则分别将它们显示在 `Characters` 和 `Items`。试验库让 26 张卡片获得新名称，保留静御前的 1 张原名作为只确认归属的对照。

[独立试验库（本机）](F:/Reverse/REEngine/output/Onimusha-Naming-Pilot/ONIMUSHA_NAMING_PILOT.reassetlib) · [中英文词表与 Wiki 来源](2026-11-26-onimusha-naming-glossary.md) · [逐条证据、源路径、版本和缩略图哈希](evidence/2026-11-26-onimusha-naming-sources.json)

## 怎样确认身份

- 武藏和三名重要人物用游戏发言人编号和简中字幕确定姓名，再读取各自预制体对模型的实际引用。武藏的头部、头发、身体和笼手另外核对了玩家部件槽。对静御前，目前能确认预制体使用这件模型，尚未取得具体装束的名称，试验保留原卡片名。其他两名 NPC 的卡片同时显示姓名和原模型编号。
- 三套武藏身体都核对了“游戏内物品名 → 装束表身体 ID → 身体部件清单 → 预制体 → 网格”。例如物品 `14134` 指定身体部件 `1505`，它引用 `ch001_20_00.pfb`。核实了这一层，才能把这件外观写成“装束【熊猫玩偶装】”。
- 敌人与对手使用图鉴的同一条预览记录：敌人 ID 对应游戏内名称，预制体引用对应模型。抽取的是每个图鉴人物实际使用的一件模型；图鉴预制体还可以装配其他网格。
- 刀装用游戏物品的名称 GUID、装束表的物品 ID 和武器外观 ID 连到刀身及刀鞘各自的预制体。比如“无铭”的物品 ID 是 `17802`，刀和鞘两张部件表都使用外观 ID `27540`；“刀装【封咒】”对应的两级 ID 是 `29992 → 2500`。两种情况下都逐项核实了预制体网格字段。鬼之笼手同样有物品 ID 到装备部件的直接关联。
- 两把弓的预制体不同。外观配置确认 `it000_2001` 是默认弓，`it000_2005` 配给武者大铠及其第二套装束。物品表中“鬼之刚弓”的名称也确定了，但其物品 ID 与这两个模型尚未直接连上。卡片显示已证实的配装用途，并保留型号。

下表第一列是源路径，也是按原文件名回查的依据。所列模型文件的实际版本后缀均为 `.260209350`。每条从预制体读出的 `via.render.Mesh` 网格字段，均已与这一列逐条核对。

## 角色与部件

| 原逻辑路径 | 试验目录 | 卡片显示名 |
| --- | --- | --- |
| `art/model/character/ch0/ch004_00/00/ch004_00_00.mesh` | 角色/出云阿国 | 出云阿国（ch004_00_00） |
| `art/model/character/ch0/ch001_00/00/ch001_00_00.mesh` | 角色/宫本武藏 | 宫本武藏 · 轻装 |
| `art/model/character/ch0/ch001_00/10/ch001_00_10.mesh` | 角色/宫本武藏 | 宫本武藏 · 头部 |
| `art/model/character/ch0/ch001_00/20/ch001_00_20.mesh` | 角色/宫本武藏 | 宫本武藏 · 头发 |
| `art/model/character/ch0/ch001_00/60/ch001_00_60.mesh` | 角色/宫本武藏 | 宫本武藏 · 鬼之笼手 |
| `art/model/character/ch0/ch001_01/00/ch001_01_00.mesh` | 角色/宫本武藏 | 宫本武藏 · 装束【束袖带】 |
| `art/model/character/ch0/ch001_20/00/ch001_20_00.mesh` | 角色/宫本武藏 | 宫本武藏 · 装束【熊猫玩偶装】 |
| `art/model/character/ch0/ch003_00/00/ch003_00_00.mesh` | 角色/小野篁 | 小野篁（ch003_00_00） |
| `art/model/character/ch0/ch002_00/00/ch002_00_00.mesh` | 角色/静御前 | ch002_00_00.mesh |

## 敌人与对手

| 原逻辑路径 | 试验目录 | 卡片显示名 |
| --- | --- | --- |
| `art/model/character/ch0/ch011_00/00/ch011_00_00.mesh` | 敌人与对手 | 弁庆 |
| `art/model/character/ch0/ch031_00/00/ch031_00_00.mesh` | 敌人与对手 | 大唾拉 |
| `art/model/character/ch0/ch033_00/00/ch033_00_00.mesh` | 敌人与对手 | 佐佐木岩流 |
| `art/model/character/ch0/ch035_00/00/ch035_00_00.mesh` | 敌人与对手 | 罗掌愿 |
| `art/model/character/ch0/ch037_00/00/ch037_00_00.mesh` | 敌人与对手 | 大鵺 |
| `art/model/character/ch0/ch040_00/00/ch040_00_00.mesh` | 敌人与对手 | 酒吞童子 |
| `art/model/character/ch0/ch051_00/00/ch051_00_00.mesh` | 敌人与对手 | 怒伐天 |
| `art/model/character/ch0/ch052_00/00/ch052_00_00.mesh` | 敌人与对手 | 百秽 |
| `art/model/character/ch0/ch053_00/00/ch053_00_00.mesh` | 敌人与对手 | 鵺兽 |
| `art/model/character/ch1/ch111_00/00/ch111_00_00.mesh` | 敌人与对手 | 首灯 |
| `art/model/character/ch1/ch114_00/00/ch114_00_00.mesh` | 敌人与对手 | 血儿固 |
| `art/model/character/ch1/ch115_00/00/ch115_00_00.mesh` | 敌人与对手 | 鳍姬 |

## 武器与刀鞘

| 原逻辑路径 | 试验目录 | 卡片显示名 |
| --- | --- | --- |
| `art/model/item/it0/it000_0000/it000_0000_00.mesh` | 武器/佩刀 | 无铭 · 刀身 |
| `art/model/item/it0/it000_0000/it000_0000_10.mesh` | 武器/佩刀 | 无铭 · 刀鞘 |
| `art/model/item/it0/it000_0210/it000_0210_00.mesh` | 武器/佩刀 | 刀装【封咒】 · 刀身 |
| `art/model/item/it0/it000_0210/it000_0210_10.mesh` | 武器/佩刀 | 刀装【封咒】 · 刀鞘 |
| `art/model/item/it0/it000_2001/it000_2001_00.mesh` | 武器/弓 | 玩家默认弓（it000_2001） |
| `art/model/item/it0/it000_2005/it000_2005_00.mesh` | 武器/弓 | 武者大铠配弓（it000_2005） |

## 在 RE Asset Browser 中复核

在 UE 5.8.4 的独立测试工程使用实际 Slate 浏览器加载试验包，核对目录、网格图片、中文名及原文件名查询。截图使用 D3D12。以宫本武藏的头部为例，在相同搜索范围下，“宫本武藏 · 头部”和 `ch001_00_10.mesh` 两次打开后都只返回同一条资产，条目键完全相同。原文件名检索使用浏览器的资产路径搜索。两次加载均得到 27 个唯一条目、9 个非根目录和 27 张可绘制缩略图。独立工程自动化 RE2UE.Pilot.Naming 通过，0 错误、0 警告。已按哈希确认正式包与试点前相同。[本机 UE 测试报告](F:/Reverse/_temp/RE2UENamingPilotHost/report/index.json)

![武藏分组实窗](evidence/2026-11-26-onimusha-naming-category.png)

![无铭与封咒的刀身、刀鞘](evidence/2026-11-26-onimusha-naming-weapons.png)

[目录总览](evidence/2026-11-26-onimusha-naming-overview.png) · [按中文显示名查找](evidence/2026-11-26-onimusha-naming-chinese.png) · [按原文件名查找](evidence/2026-11-26-onimusha-naming-source.png)

试验范围只涉及这份独立样本包。正式库保持原来的文件、分类和显示名，B01 是否采用本次方法留待试点讨论。
