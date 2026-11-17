# PRAGMATA wakeup FSM 精确 schema 补齐

两个 `wakeuplogoflow_fsm.fsmv2.42`（默认及 `.ja`）已通过独立逐字段对照、Build14 原生测试和真实导入服务的 Validate 重检。随后在 Build19 正常 Editor 完成 2/2 真实源数据资产导入与独立进程保存重载；**未执行原游戏流程，语言纹理引用仍有诊断。** 本项补齐既有 R2/R8 的 exact schema 能力，不增加工作类别或验收层级，当前 R13 无需因本轮样本补验提升；整体游戏支持仍未完成。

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

1. `MotionFsmReferenceMissing`：`ui/asset/ui1200/texture/ui1220_70.tex.251111100` 缺失或版本未声明。后续已查询当前安装全部 10 个 PAK：精确无语言后缀路径及 streaming 路径无命中；14 个语言后缀版本均存在且与本地逐字相同。不能据此断言所有历史版本或未知路径均不存在。
2. `MotionFsmGameLogic`：源节点与条件保留，原游戏 action 代码和 MTRE 行为不执行。诊断提及的 ch00 可编辑 UE 近似不表示这两份启动标志流程已运行或还原。

两源各有一条原始 `@UI/Asset/ui1200/texture/ui1220_70.tex`。oracle 保存原 UTF16 字符串及字节；测试按既有 `Resource()` 约定核对去单个前导 `@`、转小写后的值，本次没有新增路径策略。

## 复现与旧资产

测试源为 `Source/RE2UEEditor/Private/Tests/REPragmataWakeupSchemaTests.cpp`。将 `RE2UE_TEST_PRAG_WAKEUP_ORACLE` 设为本报告证据 JSON 的绝对路径，运行上述测试；JSON 顶层保留测试所需的 `files`。两份实际源仍须位于证据中的本机路径。`FFsmSchema` 为进程内静态缓存，更新 JSON 后需要新进程验证。

原全量失败记录保持原样，本次 service 重检另存追加证据。源文件只读。更新 schema 不会自动更新既有 UE 资产；这两源的实际导入与保存重载结果见下方追加验收，未执行游戏流程。后续生成或刷新源数据资产需通过正常导入服务，保留依赖及游戏逻辑诊断。

## Build19 实导与独立进程重载追加验收

正常 Editor PID140544 使用统一导入服务将默认和 `.ja` 两源分别导入 `/Game/RE2UE/ThreeGameAcceptance/WakeupFSM/Neutral`、`/Game/RE2UE/ThreeGameAcceptance/WakeupFSM/ja`，各生成一个 `FSM_wakeuplogoflow_fsm`。合计 Imported 2、Failed 0、Skipped 0、Cancelled 0；2/2 带诊断可用，0/2 无诊断完整通过。二者均为 `UREMotionFsmSource`，不是可运行的开场流程或角色蓝图。

实际资产的 22 段、42 实例、67 字段（含身份、偏移、object 表、dataEnd）与上述独立 oracle 一致；Resource 按原有去单个 `@`、小写约定比较。保存后正常关闭 Editor，在新 PID141872 重新加载，两资产的完整 graph_json、source_path、import_notes 和全部来源 metadata 与保存快照逐值一致。JSON 图长度分别为 15,788 和 17,526 个字符。该重载检查覆盖完整持久化内容；独立语义 oracle 仅覆盖 RSZ 字段，不声称独立验证整个 BHVT 算法。

两份 FSM 本体及 14 个语言纹理均独立解包核对为当前 10 个 PAK 的胜出字节（16/16 相等）。无语言后缀版本未命中，不属于本地漏提一份同名无语言文件。现有解析会去掉 `@`，但依赖查找没有运行时语言上下文；尚未证明原游戏的选择顺序，故保留 `MotionFsmReferenceMissing`，没有把 `.ja` 或其他语言改名成无后缀文件，也没有静默选替代图。

本轮只补验已存在的源数据资产交付层级，产品代码和交付标准 R13 不变。知识回顾：区分真实漏提与语言上下文未解析；具体证据保留于本报告，不推导通用语言备用规则。
