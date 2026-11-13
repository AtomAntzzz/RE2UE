# DD2 MOTBANK 导入验收

## 范围与用法

DD2 `MOTBANK4 → MOTLIST1057 / MOT993` 已接入浏览、依赖提取、Validate 和已有 Skeleton 上的 AnimSequence 导入。环境为 UE 5.8.4 / Win64，游戏 build 未记录；不外推其他游戏或版本，不包含 RE 写回与游戏运行验证。

在 RE Asset Browser 的 **MOTBANK Files** 中选择条目，Import / Flat Import 后选择角色 Skeleton。每个兼容动作独立输出；同一 MOTLIST 在 bank 中重复出现仍保留不同条目身份。输出名含 `_bank<条目序号>`，映射含 bank 序号与 motion 槽位，避免互相覆盖。所选 Skeleton 不被修改；骨名与父链兼容规则沿用 [MOTLIST 导入](2026-11-12-motlist-import.md)。

已存在源文件不需要重新 Extract。新提取计划会读取 bank 并加入准确版本的 MOTLIST、UVAR、JMAP；提取文件去重，但动画输出不合并。缺个别引用或遇到不支持的动作时保留其他可用动作并诊断；容器损坏、版本不符或没有可用动作时失败。

关闭 Override 时保留已有动画并补导缺项；开启后更新同类型动画。Reload 只重载资源目录，不重建旧 UE 资产。以前从 MOTLIST 单独导出的动画保持原样，bank 使用独立命名与映射。批量准备释放关键帧，导入时逐 bank 重读，并核对 bank 与全部依赖的大小和修改时间；准备之后来源改变会阻断该次导入。

## 格式证据

本机源根 `F:/Reverse/REEngine/DD2` 只读。301 个 `.motbank.4` 含 1,695 个 MOTLIST 引用，磁盘上对应 `.motlist.1057` 全部存在；62 个 bank 有 UVAR 路径，60 个有 JMAP 路径。当前库声明 UVAR3、JMAP29，只提取和记录这些依赖，不解释内容。

Little-endian v4 布局：

| 偏移 | 字段 | 验证范围 |
| --- | --- | --- |
| 0 / 4 | uint32 version / magic | 4 / `mbnk` |
| 8 | uint64 reserved | 样本均为 0，不赋予运行含义 |
| 16 | uint64 条目表绝对偏移 | 检查表范围 |
| 24 / 32 | uint64 UVAR / JMAP UTF16 路径偏移 | 0 表示无引用 |
| 40 | uint32 条目数 | 本轮 301 个样本验证 |
| 表内每 24 字节 | uint64 路径偏移、identity、attributes | 路径为 MOTLIST；后两字段原样保留 |

路径需终止、范围有效、资源路径安全且扩展名匹配。没有将 identity / attributes 猜作完整 BankID、标志位定义。输出包元数据保留 `RE2UE.Motbank.Source/Entry/Identity/Attributes`，动画导入来源使用实际 MOTLIST。

独立 Python `scripts/motbank_oracle.py` 直接解包字节并记录 SHA256；C++ 测试逐项核对全部引用路径与原始两个 uint64 字段。oracle JSON 中历史字段名 `bank_id` / `flags` 仅承载原始整数，不表示已确定语义。UVAR/JMAP 提取由独立 PAK 夹具验证。旧 [alphaZomega 模板](https://github.com/alphazolam/RE-Engine-010-Templates/blob/main/RE_Engine_motbank.bt) 仅用于布局参考，未在 010 Editor 执行，旧计数偏移不适用于 v4。

## 验证结果

| 层次 | 结果 | 边界 |
| --- | --- | --- |
| 结构读取 | 301 / 301 | 不代表全部动画或游戏语义可用 |
| 全库源 Validate | 212 个动作全可读、79 个部分、6 个无受支持动作、4 个空 | 291 / 301 有可用动作；所有 bank 均提示运行规则未应用 |
| 可读动作 | 19,565 | 按 bank 引用计，重复引用重复计，不是唯一 MOT 数或实导数 |
| 实际导入 | ch220000 bank 在 ch20_000 Skeleton 上生成 371 段兼容动画 | 此 bank 源可读 640 段；按目标骨架过滤，不能视为全部源动作已导入 |
| 保存重载 | 新 UE 进程检查全部 371 段的关键帧、轨道、有效压缩数据、Skeleton 与来源 | 不是全库所有角色实导 |
| D3D12 渲染 | 一段实际 bank 动画首/中/末姿态及参考姿势共 4 张图 | 默认表面材质，仅检查姿态/蒙皮，不证明游戏材质或玩法效果 |
| 实际 Editor UI | 301 个条目、动画图标、Validate 成功且有提示、Import 弹出 Skeleton 选择 | 界面选项核对后关闭，实际写入由自动化完成 |

源检查共记录 1,129 条 SkippedMotion、301 条 MotbankRuntimeSemantics、10 条 NoAnimationClips。6 个非空但无受支持动作的 bank 为 ch223002、ch224001、ch224002、ch251002、ch256001 和 gmcamp_30_motbank；完整路径与原因在 native-survey.json。未支持的骨表/编码/MTRE 等沿用 MOTLIST 诊断，未虚构曲线。`all_clips_readable` 只说明源曲线，没有覆盖运行语义。

四张渲染图已逐张目测：动画与参考姿势有明确差异，未见整体骨架爆炸；胸腹、膝部已有可见缺口，参考姿势中也存在，不能归因于本次 bank 展开，也不能据此宣称模型画面完全正确。未做原游戏逐帧对照；事件、叠加、状态机、bank 选择/混合、UVAR 变量和 JMAP 映射均不执行。

构建和本地化编译成功。35 项相关自动化通过，0 failed / notRun / inProcess：主回归 29 项，新进程重载及接口/库契约 5 项，真实 D3D12 1 项。覆盖二进制边界、重复引用、缺依赖隔离、目标冲突、文件变化、Override 与缺项补导、逐动画映射、提取依赖及原 MOTLIST 回归。最终简化重复类型条件后重新构建，并复跑受影响的真实 bank 导入、MOTLIST/MOTBANK 任务及新进程 bank 重载共 4 项，全部通过（tests-cleanup.json / tests-cleanup-tasks.json）。旧 Operations.Validation/TaskLifecycle/QueuedImport 依赖缺失的旧 MESH240423143 样本，本轮未计为通过；也未重跑不受影响的整库场景/材质测试。宿主 RPGFramework 启动日志仍有既有 PlayerStateConstruct/PawnConstruct 错误，自动化通过不等于宿主所有日志无错误。

## 本机库与证据

通过用户实际启动的 G004 Editor（PID 78796）运行 `scripts/library_runtime.py`，确认真实 `%LOCALAPPDATA%/RE2UE/Libraries/DD2.reassetlib` 后只加入 `motbank` 白名单。保留备份 `DD2.reassetlib.9a0eb842d75749aca42ee70d3ec341cd.bak`，其他 5,395 个 ZIP 成员未变；库总条目由 68,808 到 69,109。未重复 Extract。Windows AppData 文件视图差异的排查方法沿用 [SCN 报告](2026-11-13-scn-import.md)。

本机证据目录为插件下 `Saved/Acceptance/motbank-2026-11-13/`（忽略提交）：`oracle.json`、`native-survey.json`、`real-import-manifest.json`、`tests-final.json`、`tests-reload.json`、`render-tests/index.json`、构建/测试/本地化日志、`runtime-catalog.json`、`ui-import-options.jpg` 和 `render/` 四张 PNG。每次实导在 `/Game/RE2UEAcceptance/Motbank_<GUID>` 下生成独立样本；最新实导路径与目标 Skeleton 见 real-import-manifest，渲染用的样本路径见 render/render-manifest。

复现时显式传入当前源根，本机 Test.local.json 中旧 DD2Game 路径已过期：

```powershell
python scripts/motbank_oracle.py F:/Reverse/REEngine/DD2 Saved/Acceptance/motbank-2026-11-13/oracle.json
./scripts/build.ps1 -ProjectRoot F:/UEProject/G004
./scripts/test.ps1 -ProjectRoot F:/UEProject/G004 -SourceRoot F:/Reverse/REEngine/DD2 -Filter 'RE2UE.Motbank.+RE2UE.Animation.+RE2UE.Formats.Motlist+RE2UE.Pak.Dependency+RE2UE.Pak.Extract+RE2UE.Library.Creation'
# 保存上一份 Saved/Tests/index.json，再在新进程运行：
./scripts/test.ps1 -ProjectRoot F:/UEProject/G004 -SourceRoot F:/Reverse/REEngine/DD2 -Filter 'RE2UE.MotbankReload.+RE2UE.AnimationReload.+RE2UE.Operations.TaskContract+RE2UE.Library.WhitelistSchema+RE2UE.Library.CatalogAndPaths'
```

渲染需用实际 D3D12、`-RenderOffscreen`，运行 `RE2UE.AnimationRender.Real.Motbank`，不能用 test.ps1 的 NullRHI 代替。测试会生成验收资产；原始游戏文件不改。独立代码审查未发现可复现正确性问题，新增防御仅用于文件边界、失败依赖隔离及准备后来源变化。

接入知识已同步至个人 onboard-re2ue-game 的 animation/dd2 参考；这两份仓库外文件不属于项目 Git 提交。
