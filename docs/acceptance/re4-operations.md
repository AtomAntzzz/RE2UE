# RE4 正式导入服务与数据保护

使用 Steam PC build 22377325 的正式 RE4 库、RE4 绑定和 G004 的 UE 5.8 Win64 编辑器。测试输出均在 `/Game/RE4Acceptance/Operations`。从正式任务服务提交真实条目，使用任务结果、硬盘包和插件保存的来源映射三处核对。逐项结果、包摘要和进程编号见[验收数据](evidence/2026-11-28-re4-operations.json)。

## 同名来源与重复导入

两个来源分别是 `materiallibrary/megascans/custom/surface/tree_bark_sb0lgcp0/ms_sb0lgcp_albd.tex` 和同目录结构下的 `downloaded` 版本。二者基础 TEX 的 SHA-256 分别以 `88e40dd8` 和 `12214c91` 开头，streaming 文件也各不相同。

| 操作 | 正式入口结果 |
| --- | --- |
| 原路径导入 custom | 生成带有完整目录层级的 1024×1024 Texture2D。映射记录基础 TEX，资产的 AssetImportData 记录实际使用的 streaming TEX。 |
| Flat 导入 custom | 在选定目录直接生成 `T_ms_sb0lgcp_albd`。关闭 Override 再次导入返回 Skipped / KeptExisting，磁盘包 SHA-256 与首次导入相同。 |
| 同源开启 Override | 返回 Imported，在原目标更新。记录的源、库修订、绑定和类仍正确。 |
| 同一批次提交 custom 与 downloaded | 两项都报告 BatchTargetCollision，目标目录无输出。 |
| 分两次提交同名来源 | 已有 custom 后，无论开启还是关闭 Override，downloaded 均报告 MappedSourceConflict。原包的 SHA-256 保持为 `94b2b00acbdf357f088e6f3f9ad3f47eb3fec397b85bd81144f13c5bb33e186a`，downloaded 未获该目标的来源映射。 |
| 冲突项与另一正常纹理同批 | 冲突项 Failed，正常项 Imported，两项各有自己的结果。 |

修复前独立复现了分两次导入会错误覆盖的情况，原实现返回 Imported，把 custom 的目标改写成 downloaded。现在正式任务在写入或报告复用已有主要输出前，核对目标的已记录目录条目标识。修复沿用旧版本已经持久化的来源键。2849 模块完成主要验收。2850 模块用 PID 60008 再复验两种跨来源请求，均只报告 MappedSourceConflict，没有主资产。随后同源关闭 Override 请求仍返回 Skipped / KeptExisting。已被旧版本错误覆盖的资产，需要按实际想保留的源文件检查目标和映射，必要时改用新的目标目录重新导入。

## 取消、多输出与失败处理

四个道具纹理由同一任务提交。第一项已完成、其余三项仍等待时调用 CancelTask，返回 true。任务最终计数为 Imported 1、Cancelled 3。独立编辑器能打开完成的纹理，并读取其来源映射。三个取消项在本次目标目录中没有生成包。

同一 `sm61_521.motlist.663` 输出两段 AnimSequence。每段有 10 条骨轨道，共用事先指定的 Skeleton，长度为 1.2 秒、1.8 秒。两个输出都登记到同一源条目。关闭 Override 再次导入返回 Skipped，保留两个映射及磁盘包，新进程分别复核两段动画。

在测试目录中放置普通文件占用原本应创建的输出目录，实际触发动作包保存失败。任务报告 ImportFailed，清理后的资产列表为空，两个预期动画均未生成新的映射。另先导入道具遮蔽纹理，再锁住测试包的文件写权限后开启 Override。任务报告 ImportFailed 与 ModifiedNotRolledBack，原包仍可在新进程中加载，磁盘包摘要与覆盖前相同，映射保留 NeedsRecheck。测试只锁定本次新建的包，未改动源文件权限。

## 并发写入与独立重载

先让两个 G004 编辑器各自读入同一版已有映射，等两边就绪后同时放行。PID 57288 与 58032 各写两个不同目标，两个进程都导入 custom 树皮，各另导入一种道具纹理。两个进程各返回 Imported 2。第三个编辑器 PID 64748 从磁盘读取 11 个不同的包及 11 条有效映射，其中包括两个写者新写的 4 项和之前的 7 项。custom 一条来源同时保留原路径、Flat、ParallelA、ParallelB 四个目标。实测两个编辑器写入不同目标目录。

核对每个目标的源路径、绑定、库修订、UE 类型和包 SHA-256。只有上面故意锁定的覆盖失败包带 NeedsRecheck。13 个实际输入文件的大小、最后修改时间和 SHA-256 在导入前、两个写者结束后以及新进程中均一致。

## 验证记录失效

新 G004 进程 PID 43744 使用独立的 Saved_RE4OpsCache 目录，正式库、RE4 绑定及其物理源文件仍与主测试相同。从 G004 的实际验证记录中复制 5 条，保留 1 条当前记录作为对照，在另外 4 条副本中分别写入旧绑定根目录、旧库修订、不同的 streaming 依赖字节数、不同的依赖修改时间。插件读取时，对照项为 Passed，四个过期项均为 Unchecked。随后在未开启强制重查的情况下，从 StartValidate 提交五个文件，结果均为 Validated / Passed。该过程修改隔离的缓存副本，未修改正式绑定或源文件。各条目的变动字段和读回结果见验收数据中的 cache。

## 桌面入口

普通桌面启动的 G004 使用 D3D12 运行 `RE2UE.RE4.Browser.DropAndPlace`，测试通过且无错误。对 Props 中的 `sm23_352_00.mesh` 发起原生卡片拖动，内容浏览器接受目标文件夹，平铺导入回调生成 StaticMesh。显式放置后，测试在编辑器世界找到了引用该网格的 StaticMeshActor。弹出菜单由测试直接调用对应回调，未人工点击。[正式库的界面验收](re4-library.md)

本机逐项证据位于 `F:/Reverse/REEngine/RE4/22377325/operations`，包括修复前的 `pre-fix.json`、14 个主任务的 `primary.json`、两个并发写者的 `writerA.json` 和 `writerB.json`、独立重载的 `reload.json`、最终冲突复验的 `conflict.json` 及缓存验收的 `cache-result.json`。普通桌面测试报告在同一构建的 `formal/drop/automation/index.json`。
