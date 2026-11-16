# DD2 动画离线缺口补齐

**目标：** 补齐 MOTLIST、MOTBANK、MOTFSM2 可从现有资产验证的读取与导入缺口，并将已验证提升纳入新游戏交付标准。用户已明确授权执行；游戏行为记录与据此生成 UE 等价规则另记 TODO。

## 设计与边界

- 沿用现有原生读取器、Prepare/Import 服务、真实样本与独立结构核对；不增加另一个导入框架。
- MOT 曲线、MTRE 动作树、MOTBANK 引用和 UVAR/JMAP 数据分别保存。动作树和变量结构可读取不等于执行游戏行为，不能伪装成动画序列。
- MOTLIST 缺骨表、未知编码、占位动作和身份冲突逐项调查；只在有精确结构与变换证据时恢复曲线。不能借目标参考姿势或同名骨猜测原始数据。
- MOTFSM2 CRC 变体必须匹配真实布局，原始变量区尽可能结构化，未解释字段保留明确标识。
- 采用专用源数据资产承载动作库/树/变量/映射，沿用现有保存、来源与覆盖流程。原始游戏文件只读；新数据不覆盖用户编辑的生成图。
- 不选择“跳过校验让全库变绿”；不在本轮制作未经游戏行为验证的 Chooser 或状态机。
- 当前 checkout 是已绑定 G004 的插件工作区，沿用现有分支和本地提交方式。并行任务只编辑各自读取器和测试，主代理统一集成、编译和运行引擎，避免 DLL/测试报告冲突。

## 执行顺序

- [x] MOTLIST：独立核对缺口样本；补失败测试；实现确定的曲线编码/骨架数据处理与占位诊断；重跑全库并逐项比较。
  文件：`Formats/REMotlistReader.*`、`Tests/REMotlistReaderTests.cpp`、必要的独立 oracle。
- [x] MTRE：读取 DD2 MTRE22 的节点、参数、连接、映射和引用；保存源树，不执行；以真实全库和损坏边界验证。
  文件：`Formats/REMotionTreeReader.*`、`Tests/REMotionTreeTests.cpp`；接入 `FREMotionList::Trees`。
- [x] MOTBANK：核对条目字段，解析 UVAR3/JMAP29 依赖；保留未知运行语义；在 Prepare/Import 输出可查询源数据，并检查来源变化、缺失/坏依赖、重复引用。
  文件：`Formats/REMotionMetadataReader.*`、`Tests/REMotionMetadataTests.cpp`、`Operations/REValidation.*`、`Import/REAssetBuilder.cpp`、专用源数据资产。
- [x] MOTFSM2：核实 15 个 CRC 拒绝样本、变量区与嵌入结构，补准确读取及字段保存；保留未知布局拒绝测试。
  文件：`Formats/REMotfsmReader.*`、`Config/RSZ/DD2Motfsm.json`、对应测试。
- [x] 集成验收：先观察新增断言失败，再实现并编译；全库三格式统计、代表性新增动画/源资产实导、独立进程重载；影响姿态的改动补实际渲染检查。保留每轮报告，不覆盖旧验收证据。
- [x] 更新 DD2 支持页、验收报告、交付标准及相关接入知识；标准只纳入本轮已验证能力。按独立功能本地提交，不 push。

## 重点失败路径

损坏偏移/长度、错误 schema CRC、重复 bank 引用、缺少可选元数据、只有 MTRE 没有曲线、目标 Skeleton 不兼容、已存在输出补导、准备后源文件变化，都需要明确结果；不能因为增加源数据资产而将原本无动画的导入假称动画成功。

## 证据目录

`Saved/Acceptance/motion-offline-2026-11-17/`。这是机器验证产物，游戏样本和导出资产不提交。未知内容记录具体样本、失败位置和下一步所需证据，不笼统宣称已完全支持。

## 完成记录

已执行上述离线范围与分层验收，46 项最新测试通过；具体统计、已修复失败、渲染/界面结果和剩余未绑定/未求值边界见 [验收报告](../../acceptance/2026-11-17-motion-offline.md)。待游戏观测的规则未执行，按用户要求保留在 TODO。
