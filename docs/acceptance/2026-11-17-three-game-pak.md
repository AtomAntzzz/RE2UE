# 三游戏实际 Steam PAK 验证（2026-11-17）

本报告只覆盖实际安装包、独立解码以及原生提取测试准备。C++ 原生测试已执行成功；可见提取界面和块内运行中取消仍须记录实际结果，不能将原生读取与提取成功计作 B03 全部验收通过。

## 安装包与优先级

安装根目录 `F:/Program Files (x86)/Steam/steamapps/common`，读取源 PAK 时始终使用只读模式。

| 游戏 | Steam app/build | 子目录 | PAK 数 | 总字节 | 目录记录 | 版本 |
| --- | --- | --- | ---: | ---: | ---: | --- |
| MHW | 2246340 / 25921695 | MonsterHunterWilds | 32 | 130,328,019,428 | 787,680 | 4.1, 4.2 |
| PRAGMATA | 3357650 / 24543093 | PRAGMATA | 10 | 36,385,702,237 | 107,192 | 4.2 |
| OnimushaWOTS | 2638890 / 24769601 | OnimushaWotS | 25 | 59,037,536,184 | 151,025 | 4.2 |

`FREPakSet::ScanDirectory` 的实际顺序：根目录非 patch 包按路径排序；patch 按最后一个 `patch_` 后的数字升序，同号再按路径；一级 DLC 子目录的 `re_dlc*.pak` 最后按路径排序。同一哈希最后一个包覆盖前一个包。独立 manifest 保存全部 67 个包的精确顺序。

67 包共 1,045,897 条目录记录，独立核对存储范围、分块索引/范围、分块存储长度和，边界错误 0。目录均以 RSA 派生密钥加 XOR 编码；features=8 或 40（0x28）。带分块表的包使用 524,288 字节块，块地址 42 位、存储长度 22 位。

| 游戏 | 原始 | Zstd | 资源 RSA 1 + Zstd | 分块 | 原始长度元数据不等 |
| --- | ---: | ---: | ---: | ---: | ---: |
| MHW | 108,491 | 674,795 | 818 | 3,576 | 85,941 |
| PRAGMATA | 23,790 | 80,064 | 0 | 3,338 | 22,544 |
| OnimushaWOTS | 3,891 | 142,179 | 0 | 4,955 | 0 |

## 真实故障与修正

原读取器要求非压缩条目的 `CompressedSize == UncompressedSize`。实际 Wilds 85,941 条、PRAGMATA 22,544 条 raw 元数据不等，主要在 sub 包的 TEX。必须复制 `CompressedSize` 个存储字节，不能猜成尾部填充并按 `UncompressedSize` 截取。

直接反证：Wilds `re_chunk_000.pak.sub_000.pak.patch_013.pak` 某 TEX 的 offset=3,686,276，CompressedSize=1,944，UncompressedSize=7,816；包总长 3,688,220，只剩 1,944 字节且以 TEX 魔数开始。按 7,816 读取会越过包尾。另有 576/568 和 1,052/3,160 的两方向差值。

本机 Ekey `REE.Unpacker/REE.Unpacker/FileSystem/Package/PakUnpack.cs:130`、NSACloud `modules/pak/re_pak_extract_mp.py:59` 均按存储长度复制 raw；REE-Lib `PakFile.cs:474` 的 raw 解压长度假设与这些实际样本不一致，未采用。

`REPakReader.cpp` 仅在无压缩、无资源加密、非分块的边界将有效输出长度规范为存储长度；原始存储范围校验不变。这样预览总字节、内存限制、提取进度与最终文件一致。加密、Zstd、Deflate 与分块仍验证原来的解压长度。新增 `RE2UE.Pak.RawStorageSize` 覆盖两方向元数据差值；原损坏解压长度用例改用真正的 Deflate 条目，继续拒绝错误输出长度。

## 独立参考与测试入口

本机证据目录：`C:/Users/14382/Documents/Codex/2026-11-17/re2ue-re-steam-worktree/work/pak-actual`。源码包和参考二进制不提交。

- `inventory.json`：67 包大小、优先级、版本、features、编码计数、分块数和边界检查。
- `references/*.json` 与同名 `.bin`：99 份独立参考；46 Zstd、31 raw、13 RSA 1 + Zstd、9 分块，含跨多个块的资源。每份 SHA-256 已复核。
- `workflow.json`：逐游戏最新 owner、源资源路径、独立输出与大小；除了小 SCN、CHAIN2、对应 MESH，还覆盖当前包中可解析的编码与多块资源。
- `../pak_actual_prepare.py`：只读目录解码与代表生成脚本，使用 Python struct/numpy、zstandard、NSACloud UTF-16 Murmur3 DLL。资源名来自现有提取文件和 Ekey MHW list；不是字符串扫描猜资源名。

在 Editor 进程启动前或其 Python 环境中设置：

```text
RE2UE_TEST_PAK_REFERENCE_DIR=<证据目录>/references
RE2UE_TEST_PAK_WORKFLOW=<证据目录>/workflow.json
```

运行 `RE2UE.Pak.`。其中：

- `RealArchives` 打开实际包，逐字节比较 99 份独立解码结果。
- `RealGameWorkflow` 核对实际扫描顺序和最终 owner，预览路径去重及缺失项，选择提取并比较全部文件和总字节，确认没有额外文件，重复运行跳过已有文件，预取消不创建输出目录。
- 输出保留在 `G004/Saved/RE2UE/Tests/RealPakWorkflow/<guid>/<game>/Extracted`，不覆盖游戏安装或既有提取源。

2026-11-17 03:34:20–03:34:23 UTC，主代理在 G004 实际 Editor 运行 `RE2UE.Pak.`，23 项状态均为 Success，其中 `RealArchives`、`RealGameWorkflow`、`RawStorageSize` 和 `DependencySceneRecursive` 均执行成功。日志 `F:/UEProject/G004/Saved/Logs/G004.log` 第 8534、8540、8546 行分别记录核心新增测试成功；其中 `LargeResourceExtraction` 因未设置 `RE2UE_TEST_LARGE_PAK=1` 明确跳过，`DD2DependencySurvey` 也因未配置样本跳过，故本轮 23 项 Success 是 21 项实际执行 + 2 项跳过，不计 >2 GiB 或 DD2 survey 验证。

本次原生提取输出位于 `F:/UEProject/G004/Saved/RE2UE/Tests/RealPakWorkflow/83D765684BA8766044BA8DA9EA02EA43`。独立再次读取 MHW 9、PRAG 8、Oni 7 个文件，共 24 文件 / 9,563,523 字节，全部 SHA-256 与独立参考一致，结果存 `native-output-verification.json`。包含两个受影响游戏的 raw 长度差值用例。预取消测试不能证明块内运行中取消，尚需真实界面操作与临时文件清理证据。

## 来源差异与后续界面检查

原固定小样本中，PRAGMATA/Oni 的 scene、chain、mesh 均与当前安装 PAK 一致；MHW chain 一致，小 SCN 和 MESH 与 `F:/Reverse/REEngine/MHW` 既有提取副本不一致。测试按当前获胜 PAK 字节作为预期，不能把不同构建的副本混为一份来源。

提取窗口入口为 `SREGameExtractor`，不存在可从 `URE2UESubsystem` 调用的公开 StartExtract Python 接口。现有 `RE2UE.UI.GameExtractorSelectionAndOutput` 测真实 Slate 控件委托但使用合成包，`RE2UE.UI.GameExtractorDD2` 仅针对 DD2。新增 `RE2UE.UI.GameExtractorActualGames` 以 `RE2UE_TEST_GAME_EXTRACTOR_MANIFEST=<证据目录>/ui-workflow.json` 配置三游戏真实库与三个代表路径，真实 Slate 对象执行预览、选择提取及依赖、重跑、任务取消和待发布预览取消。库先复制 Saved 后加载，缓存与输出均隔离；2026-11-17 03:41:05 UTC，主代理运行该测试 Success（G004.log 第 9968 行）。真实 UI 对象共提取 MHW 30 文件 / 8,485,338 字节、PRAG 75 / 120,276,753、Oni 72 / 54,222,020；重跑全部 skip，取消输出均 0 文件、无临时残留，待发布预览取消未留下可提取计划。它不等于可见窗口目测，也不承诺请求取消的瞬间正在解码某一块。三游戏可见界面仍须主代理核对。

本次修复深化 B03 原生提取能力，交付标准和三游戏差距表由主代理统一更新，避免并发修改总标准。

## 补充执行与完整输出复核

- 2026-11-17 03:40:56 UTC，主代理显式设置 `RE2UE_TEST_LARGE_PAK=1` 后，`RE2UE.Pak.LargeResourceExtraction` 实际运行 5.5 秒并 Success。故本次 PAK 核心 23 项中已有 22 项实际通过，仍仅旧 DD2DependencySurvey 未执行，不计入三游戏验证。
- UI 输出根为 `F:/UEProject/G004/Saved/RE2UE/Tests/ActualExtractor/73EF731849E7DF72E219D2A4197E6A86`。独立再次从最新获胜包读取/解码全部 177 文件，共 182,984,111 字节，与 UI 输出全部逐字节一致；SHA/owner 清单保存于 `ui-output-verification.json`。
- 成功报告分别是 `G004/Saved/RE2UE/ExtractionReports/20261117-114059-699300094363D72A2E1BD4916AAE2C90.txt`、`20261117-114102-93BB1B924B026483EF02B1ADF24D2266.txt`、`20261117-114104-93FFC91B4749487D1A656CBBD360C29B.txt`。取消报告分别以同时间戳的 `D8B0D4B546B0FB592A35AF8C12AB863C`、`3777CF9A49BF86A6467A36AA1555377C`、`50F25E78446F79A843ED57A5ADF4A46F` 结尾。
- MHW 报告保留一条明确诊断：`systems/rendering/nullnormal.tex` 在源库有 241106027 和 143221013 两个版本，无法唯一确定，报告 `Ambiguous source versions`。其余两游戏无该诊断。0 missing 不等于没有预览诊断，不能省略此差异。
- MHW 小场景缺失的 morihako_enkei01 与 ms_sj0jahwa_00_nrrc 两个 TEX，regular + streaming 共 4 文件，实际版本均 241106027，owner 均为 `re_chunk_000.pak.sub_000.pak`；通过正常 SCN→MDF→TEX 提取流程补出，独立比对一致。完整输出路径/SHA 在 `mhw-small-missing-textures-ui-output.json`，仅供补齐缺失文件，不覆盖原有源文件。

## 复杂场景精确缺失依赖补提

04:09:58 UTC，单独 `mhw-complex-workflow.json` 的 513 个精确 TEX 依赖通过现有 `RE2UE.Pak.RealGameWorkflow`：独立参考总计 297,689,864 字节，真实提取、预览大小、字节核对、重跑与预取消均成功。来源为旧场景任务明确缺失的257个 `.241106027` 资源及256个存在的streaming同伴，不提取或替换场景/MDF/MESH。

04:14:51–54 UTC，经明确授权后，按 manifest 对真实提取结果逐个检查SHA、大小、resolved目标边界，然后以 `xb` 仅创建缺失文件：513文件全部新增，0覆盖，写后SHA一致；日志 `work/pak-actual/mhw-complex-source-supplement.json`。5个系统Null TEX 的本地双版本歧义没有被当前PAK存在性擅自消解。
