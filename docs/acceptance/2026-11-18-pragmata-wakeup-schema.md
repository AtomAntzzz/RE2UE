# PRAGMATA wakeup FSM 精确 schema 补齐

两个 `wakeuplogoflow_fsm.fsmv2.42`（默认及 `.ja`）已通过独立逐字段对照、Build14 原生测试和真实导入服务的 Validate 重检。**尚未验证这两份源的实际导入、保存重载或原游戏流程执行。** 本项补齐既有 R2/R8 的 exact schema 能力，不增加工作类别或验收层级，无需升为 R10；整体游戏支持仍未完成。

## 变更及来源

原全量 Validate 的 `batch-00002.json` 在 `f72a1039/245b3e36` 拒绝。完整类型表核对后，为 `Config/RSZ/PragmataMotfsm.json` 补齐以下精确条目：

| 类型 | Type / CRC | 两源实例数 |
| --- | --- | ---: |
| app.WakeupFlowSlideGuiAction | f72a1039 / 245b3e36 | 7 |
| app.WakeupFlowMovieAction | 19f20f4e / f345be4e | 2 |
| via.behaviortree.nodework.ConditionAllActionNodeWorkEnd | d4591c11 / ff6a6f05 | 2 |

前两项原加载集合缺失；第三项此前已被 OnimushaWOTSFsmv2 的共用加载集合覆盖，本次明确纳入 PRAG schema。null 继续使用既有共用条目。未改变布局读取、资源路径规则或未知 CRC 拒绝策略。

布局来自本机 `pragmata-rsz-0.json` 与 `pragmata-c244f86.json` 的 exact type/CRC。两份 dump 的继承字段命名与 Guid `original_type` 元数据有差异，字段顺序、类型、大小、对齐和数组标记一致。两份本机版本的一致不等于两个独立发布者背书。源与 schema 的 SHA256、全字段字节/值/位置均存于[证据 JSON](evidence/2026-11-18-pragmata-wakeup-schema.json)。

独立 Python 按 BHVT 节表及 RSZ 实例表解码两源共 22 段、42 实例（含 22 null）、67 字段：29 Bool、22 U32、9 Guid、7 Resource。两份 schema 分别解码的逐值和字节区间相同；全部段尾只剩 0–15 字节零对齐，不使用字符串扫描或跳过未知布局。此 oracle 覆盖全部 RSZ 字段，不是整个 BHVT 图算法的独立实现。

## 实际验证

- Build14 原生模块构建 `Succeeded`，总耗时 36.66 秒。
- `RE2UE.MotionFsm.PragmataWakeupSchema`：PID 79148、NullRHI，2026-11-17 16:32:04.330 UTC（北京时间 11 月 18 日 00:32:04.330）成功。逐值核对全部 67 字段及实例身份/偏移、object 表、dataEnd；另对两源分别检查两个未知 CRC，共 4 次拒绝，以及 2 次越界资源长度拒绝，均不发布图。
- 原生结果 `errors=0, warnings=1`。唯一警告是 HTTP `generate_204` 探测超时，保留于证据；不是 schema 诊断。NullRHI 结果不证明画面或 shader。
- 真实服务 PID 82224，任务 `94727A684C36D2511C95E7A30C7CF8C2` Completed：Imported 0、Validated 2、Skipped 0、Failed 0、Cancelled 0。两个原始 key 均为 Validated，`main_asset` 为空、`assets=[]`，因此不能称实导通过。

两项各自仍有以下两条诊断，未隐藏或算作已解决：

1. `MotionFsmReferenceMissing`：`ui/asset/ui1200/texture/ui1220_70.tex.251111100` 缺失或版本未声明。本次未核对实际 PAK，不据此断言包中不存在。
2. `MotionFsmGameLogic`：源节点与条件保留，原游戏 action 代码和 MTRE 行为不执行。诊断提及的 ch00 可编辑 UE 近似不表示这两份启动标志流程已运行或还原。

两源各有一条原始 `@UI/Asset/ui1200/texture/ui1220_70.tex`。oracle 保存原 UTF16 字符串及字节；测试按既有 `Resource()` 约定核对去单个前导 `@`、转小写后的值，本次没有新增路径策略。

## 复现与旧资产

测试源为 `Source/RE2UEEditor/Private/Tests/REPragmataWakeupSchemaTests.cpp`。将 `RE2UE_TEST_PRAG_WAKEUP_ORACLE` 设为本报告证据 JSON 的绝对路径，运行上述测试；JSON 顶层保留测试所需的 `files`。两份实际源仍须位于证据中的本机路径。`FFsmSchema` 为进程内静态缓存，更新 JSON 后需要新进程验证。

原全量失败记录保持原样，本次 service 重检另存追加证据。源文件只读。更新 schema 不会自动更新既有 UE 资产；这两源的导入、保存重载仍待单独执行，不以 Validate 替代。后续生成或刷新源数据资产需通过正常导入服务，保留依赖及游戏逻辑诊断。
