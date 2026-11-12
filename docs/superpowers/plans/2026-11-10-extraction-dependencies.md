# Extract 主动依赖补齐实施计划

> 使用 executing-plans 实施，独立的格式读取与界面任务按 dispatching-parallel-agents 分工。用户已授权参考 NSACloud，否则由代理选择合理方案并执行。

**目标：** 提取前检查 mesh → MDF → TEX/streaming 依赖；报告目录遗漏、缺文件和材质候选；保存补充路径供后续预览复用。

**架构：** 继续使用原生 PAK 索引、优先级、读取器和 Extract 窗口。参考 NSACloud 的命名候选和 MDF 引用补提方式，不复制 GPL 代码。采用独立 JSON 补充目录，不改原 ZIP 资产库；每次用当前 PAK 和材质引用复核路径，不把旧补充记录当绑定关系。已存在输出文件也照常检查依赖。

**范围：** 当前 DD2 × MESH230517984/251205828、MPLY251205828、MDF40/51、PFB18/SCN21资源表 × 提取计划与原生提取验证。暂不逆向未知哈希路径、全部特效依赖、MMTR/GPBF导入或游戏运行时效果。

**方案选择：** 直接改 .reassetlib 会混合上游目录与本地发现且需要重打包；只写日志不能复用。采用带游戏/库/平台/版本信息的独立补充目录，并在原生预览显示依赖统计与明细。

## 接口与职责

- `Formats/REDependencyReader.h/.cpp`：只读取材质名和资源引用，不要求顶点流已解包。`ReadMeshMaterialNames(Bytes, Source, Names, Error)`；`ReadResourceReferences(Bytes, Source, References, Error)`。边界错误保留，现有材质 Resolver 复用资源表读取。
- `Operations/REExtractionDependencies.h/.cpp`：`AddDD2ExtractionDependencies(Archives, Library, Binding, SupplementPaths, Plan, State, Report, Error)`。先查同名/已证实变体/同目录材质；不足时扫描已知 PFB/SCN 中的共引用候选，以完整材质名集过滤。候选不唯一时全部进入提取计划并报告，导入时的严格绑定逻辑不变。读取每个 MDF 的全部贴图槽，与当前显示支持无关。
- `FREExtractionDependency` 保存 ResourcePath、ReferencedBy、Kind、Status、bInCatalog；`FREExtractionDependencyReport` 保存 Records、DiscoveredPaths，以及 AddedFiles/MissingFiles/UnresolvedMeshes/AmbiguousMeshes。
- `Operations/REExtractionCatalog.h/.cpp`：Load/Save 显式文件路径，校验库/游戏/平台/版本以及相对资源路径；合并已发现路径，持久化失败明确报告。补充目录只提供路径候选，每次重新读取当前 PAK。
- `UI/SREGameExtractor.*`：预览调用新流程；补充目录加载与保存；显示统计、折叠明细以及打开补充目录按钮。报告在 Extract 前即可查看，取消不发布半成品结果。

## 实施与验收

- [x] 阅读 NSACloud 两轮提取、MDF路径查找、RSZ资源扫描和缓存实现，记录证据与局限。
- [x] 先写回归：只选mesh且目录没有MDF/TEX时仍发现依赖，先证明旧流程遗漏。
- [x] 实现轻量格式读取与边界测试，覆盖当前真实MESH/MPLY与独立合成PFB/SCN。
- [x] 实现PAK依赖扩展，覆盖同名、DD2男女变体、资源共引用、同名歧义、缺图、损坏材质、重复与取消。
- [x] 实现补充目录和原生预览，覆盖版本变化、非法路径、重复合并与界面可用性。
- [x] 构建，运行专项及适用回归；用空输出目录真实提取代表样本并验证文件内容；对全库mesh生成只读提取计划/依赖报告。
- [x] 复核新增分支、性能、源包只读、路径边界和取消；更新中文本地化与验收记录。

最终证据见 `docs/acceptance/2026-11-10-extraction-dependencies.md`。追加覆盖实际发现的 RTEX 版本映射、通用材质名误匹配、目录读取/替换失败；全库发现路径已保存，本机另补提 374 个缺项。测试共 25 项无失败，真实样本 322 文件逐字节一致，全库为只读预览；材质对应关系仍未知的情况明确保留。

## 重点检查

1. 目录缺条目不等于PAK缺文件；只有查过当前选择的包才能标记Missing。
2. 候选集合不代表精确材质绑定；禁止用全局裸材质名任意套用。
3. 补充记录不能绕过当前版本、路径校验、PAK优先级或当前MDF引用。
4. 单个坏依赖不能阻断其他有效文件；取消必须及时终止扫描和发布。
5. 测试使用隔离输出，保留现有用户修改；不提交代码或覆盖原资产库。
