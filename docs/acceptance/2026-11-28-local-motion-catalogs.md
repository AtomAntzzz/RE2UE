# 五个本地库的角色动作与 DLC 目录

2026-11-28 更新 G004 使用的 DD2、DMC5、MHWILDS、PRAGMATA 和 RE4 正式库。鬼武者另见[鬼武者装束与动作目录](2026-11-28-onimusha-costume-motion.md)。

| 库 | 目录总行数 | 动作及状态机归类行数 | 可在浏览器复查的内容 |
|---|---:|---:|---|
| DD2 | 304,575 | 3,514 | 在 Characters/ch20_000 可找到本体及 Animations。ch220000 的预制体同时引用该模型和动作库。通用怪物状态机在 Characters/Shared/State Machines。12 个追加内容包中确认的配置和场景放在相应 DLC 编号下，未确认独立装束模型。 |
| DMC5 | 60,573 | 5,870 | Characters/Nero/Animations 收录尼禄的动作。尼禄、但丁、妮可、蕾蒂和翠西的替换配色收录 130 个材质、117 张贴图和 3 个模型。V 与维吉尔的替换色单列。 |
| MHWILDS | 282,038 | 20,763 | Monsters/Large/Rathian 下有雌火龙本体及动作。男女防具的 DLC 子目录有 Guild Knight、Feudal Soldier、Wyverian Ears，共 32 个模型，并按部位归集贴图、材质等配套文件。 |
| PRAGMATA | 79,274 | 1,620 | Hugh、Diana 和武器目录收录两款已安装 DLC。在原目录补入 22 个模型、25 个材质和 76 张贴图，并归类 29 个已有预制体。Neo Bushido、Neo Kunoichi 使用装束名，Shelter Variety Pack 中能对应到预制体的部件进一步按装束编号归类。 |
| RE4 | 154,021 | 6,148 | Characters/Leon 和 Characters/Ashley 下可查看各自适用的 Casual、Romantic、Hero 或 Villain。四个 DLC 包直接命中 20 个模型，六个已确认装束目录中共有 23 个模型及配套文件。简体中文目录同步更新。 |

动作及状态机一列按正式 TSV 行数计，同一路径的版本、平台或语言变体分别计数。按各库实际格式统计 MOT、MOTLIST、MOTBANK、MOTFSM2、FSM、FSMV2 和 TMLFSM2。角色、共享动作、任务、道具、过场等用途均计入，缺少人名证据时保留来源编号。镜头、道具和共享状态机的目录不表示可绑定到角色骨架。

## 来源和复查

- DD2 和《荒野》从 PFB18 资源表读取模型和动作库路径。在 DD2 中，ch220000 的模型编号为 ch20_000；在《荒野》中，em0001/00 引用 ch90_001_0000。角色名只在引用能唯一确定时使用。《生化危机4》按战役匹配角色编号，《鬼泣5》沿用本库角色模型的中英文名。
- 《鬼泣5》本体资源的 c00 路径记录了角色和替换色。DLC 的角色范围对照发行方说明。单独的授权场景、声音和分镜包不能证明存在专用模型。[男性角色配色](https://store.steampowered.com/app/940500/) · [女性角色配色](https://store.steampowered.com/app/940501/)
- PRAGMATA 按本机已安装包的文件路径核对，每个新增条目对应绑定源目录中的实际版本。仅主模型进入模型列表，流送分片留作依赖。D3D12 生成 22 张模型预览，失败 0 张。逐张解码核对尺寸和图像有可见变化，预览同时收进正式包与预览工作区。[避难所综合包](https://store.steampowered.com/app/3859930/) · [DLC 来源清单](2026-11-28-local-catalog-dlc.tsv)
- 从旧正式包重建时运行 [build_local_motion_catalog.py](../../scripts/build_local_motion_catalog.py)，依次传游戏标识、原库、输出库和 natives/stm（DMC5 用 natives/x64）。PRAGMATA 另传 --previews 指向生成的 JP2 目录。输入为盘点过的源版本和既有命名目录。原行顺序、路径、名称、标签、版本、平台、语言和别名逐项比对。四个已有压缩目录的库，解压结果与更新的 TSV 一致。
- 安装前在用户登录会话内启动 G004，核对六个库的物理路径及五个待更新包的 SHA-256，确认没有待合并的编辑目录。原包和已有索引均已备份。五个正式包替换后由 G004 回读路径、哈希和代表目录。[本机安装与回读记录](F:/Reverse/REEngine/output/Other-Library-Categories/installed.json)
- G004 在用户登录会话中用资源浏览器的库加载器逐个打开正式包和对应工作区，从实际绑定源目录为每库一个模型重新生成预览，五个均成功。逐库检查中文目录与所有上级目录的名称一致性。《鬼泣5》沿用原库的 Props 标签，《生化危机4》沿用“场景道具”。两库从更新后的包再次建库，目录字节一致。[逐库行数、文件摘要及抽查路径](evidence/2026-11-28-local-catalog-install.json)
- 本次验收范围为本地库浏览与模型预览。没有逐个验证动画导入、骨架绑定或游戏内装束画面。未安装的追加内容未计入覆盖数。
