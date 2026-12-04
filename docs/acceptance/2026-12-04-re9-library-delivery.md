# RE9 Build 23634047 正式库与发布验收

2026-12-04，G004 / UE 5.8 Win64，工作区基于 `feature/re9-requiem` 的 `21d853e`。发布包与用户安装包的 SHA-256 均为 `9e1a01e3802bfac89f9375ef2a68f1246e3074fd0f1c27818e65558172d9dcda`。按 [R43 标准](../re-engine-games/delivery-standard.md) 完成 B01、B02、B03、B13 与最终发布复验。[B01–B13 支持对照](../re-engine-games/re9-support.md)

## 正式目录、源与备份

用户 RE2UE 目录整体备份至 [backup-appdata](<F:/Reverse/REEngine/RE9/23634047/backup-appdata/>)。21 个目录、30,309 个文件，共 2,321,645,048 字节。原件与备份逐文件比较 SHA-256 一致。安装前没有 RE9 包。六个既有正式包在发布后分别与安装前哈希核对。新编辑器进程通过文件句柄检查七个实际路径和各库 GameInfo、目录行数，正式目录只出现一个 RE9。源绑定指向 `D:/REEngine/RE9/23634047/source`，游戏绑定指向 Steam 安装的 re9.exe，原生提取窗口解析出 12 个 PAK。[逐库摘要](evidence/2026-12-04-re9-delivery/catalog.json) · [安装前后逐文件核对](evidence/2026-12-04-re9-delivery/post-appdata.json)

原始 NSACloud 包为 342,700,647 字节，CRC32 为 2214959416。原始 149,401 行，以源路径、平台、语言及版本为身份。清单命中 182,275 条，加上 8 条独立哈希确认的 TEX 路径。182,283 条中，148,738 条为基础记录，33,545 条为可逐项配对的 streaming 文件。正式库在保留缺源旧行后共有 149,453 行。TEX 目录含平台和语言变体，配套文件不占第二张卡片。包内另有 2,744 个未具名哈希。这里“缺源”限定在本机具名获胜路径集合。[715 条逐路径名单](evidence/2026-12-04-re9-delivery/missing-source.json)

发布包大小为 345,179,591 字节。正式构建脚本接受原始上游包、每行一条含实际后缀的获胜路径、全新输出包路径、审计 JSON 路径及 `--images` 目录。依赖 Python、Pillow 与 zstandard。输入清单与渲染输出在 [Build 证据目录](<F:/Reverse/REEngine/RE9/23634047/>)，分别为 `named-winners.txt`、`delivery-images`、`delivery-compare`、`delivery-media`、`physics-groom/Previews`。上游输入是 `physics-groom/RE9.upstream.reassetlib`。脚本重开包并验证 Zstandard 目录与十列 TSV 相同。[正式库脚本](../../scripts/build_re9_catalog.py)

保留上游角色、装备和道具分类。Items 下有恢复道具 12 件、手持物品 40 件、可调查物品 43 件、关键物品 86 件。模型中没有独立 Misc 类。25 个无分类模型按实际光照、关卡或开发路径补组。装备只有编号且缺具体武器名证据时保留文件名。按明确编号关联角色与装备动作；有多种归属的编号保留通用类别。角色或装备类下有 976 条 MOTLIST、347 条 MOTBANK、143 条 MOT、3 条 MOTFSM2、114 条 FSMV2。剩余项包含共用、过场及归属未确定的记录。现有证据不能给全部动作或状态机指定具体人物。[按格式与目录统计](evidence/2026-12-04-re9-delivery/catalog.json)

对照商店装束名称后，再以本地 PAK 路径确认有无模型。例如上游的里昂 RE4 九件、里昂 Apocalypse 三件、格蕾丝 Dimitrescu 九件、格蕾丝 Film Noir 六件在本机构建的具名路径中均缺源。上游 Suit 八件也缺源，其名称与 Film Noir 的对应关系未核实。格蕾丝 Apocalypse 六件亦仅在目录中找到。已知上游英文标签和原图予以保留，未据此推断 DLC 安装或授权状态。[发行方 Deluxe Kit 内容](https://store.steampowered.com/app/3990820/) · [本机缺源项](evidence/2026-12-04-re9-delivery/missing-source.json)

## 缩略图

11,581 个独立模型路径中，11,490 个有本机源。其余 91 个均有上游图。插件从有源模型渲染 44 个缺项，日志为 44 generated、0 existing、0 failed。最终包逐模型检查，剩余缺图 0。11,537 张上游图逐成员比较 SHA-256，覆盖 0。所有新增 JP2 均已从发布包重新解码，尺寸为 256×256、RGBA，有可见像素。[每张新增图的哈希与透明边界](evidence/2026-12-04-re9-delivery/previews.json)

里昂右臂的手指位于左下，臂口位于右上，拇指在四指右侧。两张图中轮廓朝向一致。本地渲染用了灰色格纹，皮肤与手套颜色未匹配原图。另一对手枪图中枪口位于左下，握把位于右下，本地图的金属边更亮。两个对照图均在单独目录生成。[右臂](evidence/2026-12-04-re9-delivery/arm-compare.png) · [手枪](evidence/2026-12-04-re9-delivery/wp0100-compare.png)

内置 2 张 SCN、4 张 MOTLIST、3 张 MOTBANK、32 张 STRANDS 和 6 张 MOV。场景缩略图入口现与实导入口使用相同的 RE9 字段表，`st40_392.scn` 和 `chap3_324_light_pt.scn` 已重渲。空 autoplay 场景报告无可见几何，无可画骨架的动作报告槽位状态，均未发布空白卡片。`ch0253` 发丝仅有上游目录项。6 个 MOV 的基础和 streaming 文件均从获胜 PAK 读取，FFprobe 确认可见尺寸为 1920×1080 或 1280×720，全部与预览的 256×144 可见区域相符。[各格式预览拼图](evidence/2026-12-04-re9-delivery/media.png)该集合未观测到需要不同显示比例的样本。[视频逐项对照](evidence/2026-12-04-re9-delivery/movie-aperture.json)

## 原生界面与提取

真实 D3D12 G004 窗口中，以中英文目录、角色名、原文件名和右臂变体检索同一组资源。项目设置临时启用 STRANDS、MOT、SCN，已打开的库随即出现三类条目。逐类打开实际行的 Tooltip，核对无图时使用的 Groom、AnimSequence、World 图标。两种语言均操作多类型筛选，先选 MOT 与 STRANDS 并确认排除 SCN，再加入 SCN。重载正式包后按原始键找回里昂右臂。关闭搜索分类名后用别名“角色”仍可找到这张卡片。中文和英文窗口均实拍；原生收藏和包含指定卡片的集合在第二个独立进程读回。卡片拖入内容浏览器执行 Flat Import，显式放置后，Actor 引用保存的 `SM_sm24_134_00`。验证覆盖拖动对象、目标接受、导入回调和实际放置。批量窗口实选四张武器纹理卡片并确认导入。在首项保存后点击原生取消按钮，窗口记录一个已导入、三个已取消，总数为四。对已完成卡片打开依赖详情，确认来源键、真实 TEX 后缀和保存目标。[中文](evidence/2026-12-04-re9-delivery/zh-Hans.png) · [英文](evidence/2026-12-04-re9-delivery/en.png)

RE9 正式库每个实际提取类别各选一份真实文件并用独立解码结果对照。原生窗口共有 12 类，已包含 Other。12 次类别预览逐个断言选中样本的包含与排除。合并计划有 16 个文件，制造一个同名目录占用文件目的地后报告 1 个失败、15 个成功。撤掉占位后只补写 1 个，跳过 15 个。显式覆盖写回全部 16 个。另从 PAK 独立解码并逐文件比对最终 16 项字节。原生报告按路径给出故障文件、所属 PAK 与 Windows 写入错误。[原生故障报告](evidence/2026-12-04-re9-delivery/extraction-failure.txt) · [逐文件结果及哈希](evidence/2026-12-04-re9-delivery/extraction-files.json)验证运行中取消、路径过滤与选中范围叠加。发布复验在独立进程重新运行实际 12 包工作流，包含 416,725,732 字节的源文件与独立解码数据对照。[逐用途样本及哈希](evidence/2026-12-04-re9-delivery/purposes.json)用两份明确路径清单复验同一张 sm16_222_a_occ 纹理。基础计划只发布 5,300 字节，配对计划另外写出 55,928 字节的高清文件，均逐字节匹配。原生窗口自动加入存在的 streaming 配套文件，目前没有单独的提取开关。[原始 PAK 验收](2026-12-04-re9-pak.md)

## 正式导入与数据保护

同名不同源纹理在同批报告 BatchTargetCollision，分批提交无论开启或关闭覆盖均报告 MappedSourceConflict。同源允许更新。覆盖已有包时故意锁定写入，报告 ModifiedNotRolledBack；阻塞新动作包的保存位置后，失败目标的新资产列表为空。四个纹理运行时取消，1 个 Imported、3 个 Cancelled。原路径导入的嘴部纹理从源记录定位基础文件，Texture2D 的导入数据指向 streaming 文件，重载尺寸为 4096×4096。[逐项结果及映射](evidence/2026-12-04-re9-delivery/operations.json)

写者 PID 64516 和 59720 先后各写两个目标，第三个 PID 64664 读回 14 个保存包及 14 条来源映射。已对照四个新增目标及第一批的全部来源记录。使用独立的验证缓存副本分别更改绑定根、修订、依赖文件大小。未改项读为 Passed，其余三项读为 Unchecked，重新 Validate 后全部为 Passed。[跨进程证据](evidence/2026-12-04-re9-delivery/operations.json)

混合批量提交 MESH 和 TEX 后，用 KeepExisting 再覆盖两个主资产。磁盘哈希显示两个主包更新，12 个依赖包保持一致。独立进程重载单 LOD 的 StaticMesh、关闭 sRGB 的 Texture2D、按选中记录生成的材质实例、指定骨架的 MOTLIST/MOTBANK 动画、独立状态图、PhysicsAsset、合并组的 Groom 及场景关卡。MDF 的三个材质记录只保留 A；独立 MOT 的源终帧为 1，越界 0–3 明确失败，0–1 按 30 fps 导入后为 0.03333 秒。动作库和链最初分别缺少目标骨架与目标模型，指定实际保存的目标后导入通过。[独立进程读回](evidence/2026-12-04-re9-delivery/editor-readback.json)

## 建库、维护与升级

在独立目录从正式库创建工作副本。以里昂右臂为样本，通过原生编辑服务修改英文名、目录、中文目录和标签，保存后导出只含一条变更的差异包，再重打包并重载。用 `build_re9_catalog.py --user-diff` 将差异应用到从原始上游包重建的目录。149,453 行中仅该行不同，平台、语言与版本列保持原值，真实后缀为 `.mesh.250925211`。用户可在升级前从库编辑器导出差异包，供重建时应用。[修改前后十列](evidence/2026-12-04-re9-delivery/upgrade.json)

本次更新 R43 的 B12，增加胶囊聚光与面积光的实导、重载及逐灯画面对照要求。本轮修复场景预览读取 RE9 字段表，已保存的场景资产可继续使用。

## 最终发布复验

G004Editor Win64 Development 正式构建成功，用时 44.94 秒。使用本项目可写的 UBA 缓存。新 D3D12 编辑器从用户 Libraries 安装位置打开正式库，9 项发布验证全部通过，其中 4 项带警告。发布组包括 RE9 原生浏览、卡片批量取消、拖放、维护、提取、RE4 正式目录、版本、任务窗口和 DD2 链数据对照。自动化使用隔离的项目测试状态目录，实际库文件经句柄核实。[构建日志](<F:/Reverse/REEngine/RE9/23634047/build-published.log>) · [发布组 UE 原始报告](<F:/Reverse/REEngine/RE9/23634047/published/index.json>)

本页归档 9 组共 32 次测试执行，失败 0，含不同进程重跑的相同用例。专项覆盖 RE9 实际 12 包、基础/高清路径选择、库维护、收藏和集合跨重启，另复验 DD2、DMC5、RE4 的链数据（分别 368、199、177 文件）、模型、材质版本、纹理形状和大文件处理。独立导入、来源映射以及上文的实拍另计。发布后从相同上游、获胜清单与实渲图重新运行脚本，生成的完整压缩包与发布包、用户安装包三份 SHA-256 完全一致。[各组测试、原报告路径、警告计数及三份哈希](evidence/2026-12-04-re9-delivery/release.json)

窗口提供 12 个用途类别（Other 已计入），并按既有设计自动附加存在的 streaming 配对文件（未设单独关闭开关，底层已分别对照基础与配对流送文件）。缺源资产、未核实装束以及皮肤、灯光、物理的近似按各专项报告保留。
