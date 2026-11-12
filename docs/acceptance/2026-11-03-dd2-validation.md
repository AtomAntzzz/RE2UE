# RE2UE DD2 Validate 验收（2026-11-03）

环境：UE 5.8 / G004，插件工作区 `F:/Reverse/REEngine/AtomAntzzz/RE2UE`。已安装库为 `%LOCALAPPDATA%/RE2UE/Libraries/DD2.reassetlib`，来源根为 `F:/Reverse/REEngine/DD2`，使用已有 `DD2` 绑定。Steam build 未记录，不将结果推广到所有 DD2 版本。

## 最终结果

执行跨2026-11-03/04。随机20件修复后20/20通过；最终全库 **12,354 / 12,354（100%）通过 Validate，阻塞失败0、取消0**。最终一轮在补齐全部纹理后通过真实 `URE2UESubsystem::StartValidate` 执行，强制重查源文件并更新已有DD2卡片缓存；不是仅统计文件存在。任务ID `7F2DAF0F44976EDC2944B88A3F8F94F7`。

全部资产仍带基础材质近似警告；100%表示当前输入可读取并准备导入，不表示外观100%还原。原始逐项记录、汇总与自动化结果：`Saved/Acceptance/validation/final-complete/results.jsonl`、`summary.json`、`automation/index.json`。

该最终自动化用例为SuccessWithWarnings，唯一自动化日志警告是引擎联网探测超时；逐项Validate失败计数为0。材质警告保存在逐项结果中，另见下表。

| 剩余情况 | 影响的mesh数量 | 实际处理 |
| --- | ---: | --- |
| 阻塞 Validate | 0 | 无剩余无法通过的mesh |
| 基础材质近似 | 12,354 | 使用DD2基础材质，保留未复刻效果说明 |
| 未找到某些槽的材质定义 | 2,515 | 5,743个槽保留名称并使用默认材质；例如VFX fogwall的lambert2 |
| 材质缺少受支持的base或normal槽 | 1,200 | 1,910条槽警告，使用母材质默认值；例如head_204_m的eyelash_upper_mat |
| 无受支持的透明遮罩 | 1,359 | 按不透明材质导入并明确提示；例如helm_035_m的羽毛材质 |
| 匹配到共享MDF | 1,697 | 按材质名采用同目录共享定义；没有要求必须同名 |

上表不同警告可能落在同一个mesh上，不能相加。4,194个同名 `.mdf2.51` 缺失记录仍保留供排查；主包/DLC核查未发现这些同名MDF的51/40/32版本，部分已由共享MDF解决，其余使用默认材质。**本轮所需base/streaming纹理的缺失文件警告已清零**；没有把未实现的额外材质效果误记成已验证可用。

## UI 与状态

- Validate/Import 结果使用 UE 原生 Slate 控件，汇总展示可导入/已导入、警告、失败、待处理、取消的数量/总数；导入另含跳过。警告数是成功项中的子集，不作为额外成功数量相加。
- `Validation Log` / `Import Log` 使用原生 `SExpandableArea`，默认收起，展开后显示逐项原因和必需/可选依赖。运行时按进度刷新，结束后停止刷新；收起时不反复构建整库日志。
- 卡片按能否导入与导入映射状态选择引擎实际的 `SourceControl.StatusIcon.On/Off/Unknown`、`Perforce.CheckedOut/MarkedForDelete/NotAtHeadRevision` 等图标。材质近似警告不再把可导入资产统一显示成感叹号；详情仍保留警告。
- 新显示文案使用 `NSLOCTEXT` 和 `FText::Format`，更新英文与简体中文资源。已有用户修改保留。
- 原生图形RHI离屏截图已检查：收起866×257，展开866×509；没有文字裁切，日志有独立滚动区域。截图使用20项受控UI数据，其中3项警告，不作为实际抽样结果。见 `Saved/Acceptance/validation/ui/task-results-collapsed.png` 和 `task-results-expanded.png`，对应自动化报告 `ui/automation/index.json`。未抢占前台应用进行手动点击验收。

## 格式与依赖修复

| 已证实的问题 | 处理 |
| --- | --- |
| 原验证器只接受旧版组合 | 根据真实文件头选择支持的读取布局，不因库版本号更新而统一拒绝 |
| 普通 MESH 新表偏移、子网格步长、外部分流 | 支持内部251205828及旧230517984，读取实际外部顶点流 |
| MPLY 之前不支持 | 增加 LOD0：8/10/16位位置、法线/切线、三套UV、颜色、材质、骨骼权重 |
| 六件含骨骼表但没有实际蒙皮的刚性对象 | 保留几何，按静态网格处理；真正缺失蒙皮数据仍拒绝 |
| MDF51记录与旧版不同 | 使用108字节记录，保留MDF40的100字节布局 |
| TEX新版本号 | 支持251211553实际原始mip布局；无效主纹理仍报告错误 |
| 可恢复的材质/纹理问题阻断几何 | 按材质名匹配共享MDF；缺失槽使用母材质默认值；无效streaming保留有效base；缺少透明数据时明确报告不透明近似 |
| 发布清单漏掉PAK中真实存在的纹理 | 解包预览从已选MDF收集引用并补入base/streaming文件，按原生PAK优先级解析并去重 |

保持二进制边界、索引、有限数值、无效蒙皮及目标路径检查；没有将读取失败直接改为验证成功。旧验证缓存签名更新。Validate 完成每项读取后释放仅用于构建资产的几何/贴图数据，避免整库验证累积全部模型内存。

## 已执行证据

- 固定随机种子 `20261103`，先按键排序再打乱抽20件。修复前20/20因不支持当前版本组合失败；修复后20/20通过。原始记录：`Saved/Acceptance/validation/random20-before.jsonl`、`random20-after1/results.jsonl`。
- 全库独立盘点：普通 MESH 4,781件，42,478,304顶点、56,296,312三角；MPLY 7,573件，81,333,391顶点、91,262,080三角。MPLY与独立参考对照索引完全相同，位置最大差1.90e-6；参考提交 `8d1a1d196f640f79d6544d99598bd0c036bf24b8`，用于布局核对，不复制GPL实现。
- 实际原生PAK提取：合计1,527件，2,478,330,312字节，0失败。首轮包含765件base纹理及759件streaming伴随文件；补查原先几何未通过的样本后，额外提取 `tx_033_nrrc` 的base/streaming与 `13_mud_000_00_nrmr` 的base共3件。主包及13个DLC包均参与核对。`Saved/Acceptance/validation/extract/automation/index.json`、`extract-final/automation/index.json`、`missing-dependencies-all-paks.json`、`final-two-textures-probe.json`。
- `RE2UE.Import.CurrentDD2Native` 已通过：sm50_029_00真实MPLY/MDF51/TEX251211553生成3骨骼的SkeletalMesh/Skeleton；sm62_772_00生成三套UV的StaticMesh（4,498三角）；121顶点普通MESH生成StaticMesh（200三角）。后两件使用隔离的无MDF场景，验证默认材质导入。原生产物目录 `/Game/RE2UEAcceptance/Current_8C85D06B4CF4058BDDC806B60A2680AC`。
- 编译成功：`Saved/Acceptance/validation-build4.log`。最终针对性套件7项通过（6项Success，1项SuccessWithWarnings），0失败：`Saved/Acceptance/validation/final/automation/index.json`。覆盖当前MESH/MDF、MPLY、可选依赖容错、真实整库任务、卡片状态和结果汇总。
- 完整套件69项：56项Success、3项SuccessWithWarnings、10项Fail，无未运行项；`Saved/Acceptance/validation-full-suite2.json` / `.log`。十项失败均依赖当前根缺失的MESH240423143/MDF40/TEX760230703旧样本：`Formats.MaterialAndTexture`、`Formats.MeshLOD0`、`Import.FailedBuildCleanup`、`Import.Geometry`、`Import.OverwriteAndConflicts`、`Import.SaveAssets`、`Operations.FlatCollision`、`Operations.QueuedImport`、`Operations.TaskLifecycle`、`Operations.Validation`。不能宣称这些旧样本回归通过。已修复旧排队导入测试在前提失败后继续使用空路径导致的测试进程崩溃，缺样本仍正常报告失败。

## 范围限制

Validate 验证可读取并准备导入；不等同于全库已生成原生UE资产，也不等同于逐件视觉验收。整库尚未执行贴图像素解码/原生资产构建，真实导入只覆盖上述样本及针对性的默认材质测试。

基础材质对游戏专有分层、皮肤/毛发、动态/透明效果仍是近似。无法从同名或共享MDF找到的槽位明确使用默认材质，不能声称其外观已还原。动画、额外LOD、Morph、RE写回和游戏运行时验证不在本轮范围。
