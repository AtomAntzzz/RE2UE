# DD2 CHAIN / CHAIN2 接入验收

日期：2026-11-12；G004 / UE 5.8.4；源库 `F:/Reverse/REEngine/DD2`。本轮支持 `chain.55` 与 `chain2.17`，生成原生 UE 物理资产和后处理动画蓝图。实现依据与格式边界见 [源读取报告](2026-11-12-chain-format.md)，物理映射见 [生成器报告](2026-11-12-chain-builder.md)。

## 使用方式

1. 在 RE Asset Browser 的 DD2 库中选择 `chain` 或 `chain2`，可以先 Validate。
2. 点击 Import，在 **Chain Import Options** 中选择已导入角色对应的 **Skeletal Mesh**。需要网格体的参考姿势，不能只提供 Skeleton。
3. 导入生成 `PA_名称` 和 `ABP_名称`。在目标骨骼网格体的 **Post Process Anim Blueprint** 属性中指定该 `ABP_`，即可启用模拟；ABP 的 RigidBody 已显式引用对应 PA。
4. 已有后处理蓝图的角色应把生成图中的模拟逻辑整合到自己的后处理流程。导入不会自动替换网格体原有的物理或后处理设置。

原生物理资产图标用于列表和默认缩略图；导入窗口使用原生资产选择控件，英文/简体中文文本已生成并编译。当前安装库已包含两种类型及正确版本，不需要重新 Extract。

恢复后的实际编辑器已从安装库完成 368 项整批 Validate，任务状态 `Completed`，368 项均为 `Validated` 且带 `Warning`，0 阻断。该检查使用已注册的 DD2 库、现有绑定和普通任务接口，记录见 `installed-validation-result.json`；不是只在测试中构造临时库。

关闭 Override 时保留已有输出；缺一个输出会单独补建。PA 缺失时会恢复保留 ABP 的 PA 引用，但保留用户图设置，包括重力，并提示如需按源重新生成应启用 Override。目标网格体不同或来源未记录时，要求 Override 或换目录。两个输出分别记录导入来源；保留输出的旧来源和 NeedsRecheck 不会被静默重写。

## 验证范围

| 层级 | 集合与结果 |
| --- | --- |
| 源读取 | 355 chain + 13 chain2，共 368/368；独立对照 455 settings、1,137 groups、3,689 nodes、54 colliders、119 links；0 解析失败 |
| 全库 Validate | 368/368 可用、0 阻断、0 未执行；全部 368 项带原生物理近似提示，不能计为原游戏行为完全还原 |
| 真实导入/覆盖/保存 | 2/2：ch54_000.chain2.17 生成 25 bodies / 19 constraints；wp20_000_04.chain.55 生成 5 bodies / 4 constraints |
| 独立进程重载 | 上述两套 PA/ABP 均通过，骨骼、来源、生成类和物理引用保持正确 |
| 任务与补建 | 分别删除测试 PA、测试 ABP 后补建成功；来源保留、两条独立映射和只读 ABP 前置拦截通过 |
| 实际后处理运行 | ch54 真实网格，19 模拟骨、6 个运动学骨；120 步、每步 1/60 秒；全部骨骼姿势有限，锚点最大漂移 0 cm，骨段最大长度误差 0.245313 cm（验收上限 1 cm）；静止对照无平移 |
| 回归 | 16 项独立自动化测试各自最近一次结果全部通过；包括读取、生成、源 Validate、真实导入/重载/运行、任务补建、MOTLIST 任务、坐标转换和语言资源 |

ch54 的尾链参考长度约 663 cm，颈链约 245 cm，尾端最大位移约 823 cm 属于长链的大幅摆动。本次检查确认其连接长度稳定；没有把该摆动视为与原游戏相同。真实网格导入测试使用默认材质，隔离了材质依赖，不承担本轮材质验收。

## 保留的限制

- 当前使用 Chaos 原生近似，UE 默认质量/阻尼。RE 的弹簧、摩擦、风、jiggle、subgroups、links 和特殊碰撞过滤尚未转换；原始完整文件保存在 PA 元数据中。
- 角度模式用对称角限制近似；不实现原始所有方向性限制。链之间自碰撞关闭。外部球/胶囊可转换；OBB、平面、锥形胶囊等逐项跳过并报告。跨骨胶囊的第二端使用参考姿势相对第一根骨骼计算。
- 缺骨、歧义、重复控制和 shooter 组只跳过受影响的组；全部组无法绑定时才阻止导入。Validate 只判断源数据，目标网格体兼容性在选择网格体后检查。
- 本轮没有剩余无法读取或 Validate 的源文件。全库逐文件绑定对应角色、长时间游戏场景稳定性、原版效果对照和 RE 写回未执行。实际运行覆盖为上表所列，不能推广成 368 个文件全库运行通过。

## 解锁后的界面目测补验

2026-11-12，用户解锁窗口后，在运行中的 G004 英文编辑器完成以下检查，截图观察保留在本次会话中：

- RE Asset Browser 搜索 `ch54_000.chain2`，可见 CHAIN2 标签、原生 Physics Asset 默认图标和状态图标；导入完成后状态更新。
- 实际点击 Import 打开 Chain Import Options：说明完整、无截断，未选网格体时 Import 禁用；原生资产选择器能搜索并选中 `SK_ch54_000`，随后导入成功。
- RE2UE Task Results 显示 Imported 1/1、Warnings 1/1、Failed 0/1；Import Log 默认收起，展开后能查看近似提示、输出路径及滚动内容。警告来自物理行为近似，不是导入失败。
- 生成 ABP 编译状态正常。发现 RigidBody 与 Component To Local 节点重叠，已拉开生成位置；Live Coding 成功后覆盖重导，重新打开确认五个节点和连线完整、无重叠。重导任务 `26C7C4984D23B96034F33AA7BED02C7F` 为 Completed / Imported 1 / Failed 0。
- PA 编辑器显示 25 bodies、4 spheres + 21 capsules、19 constraints；选择 Tail_6 可见其相邻 Tail_5 / Tail_7 约束和 Simulated 属性。侧视下启动 Simulate，颈链与尾链从参考姿势向下运动；停止后恢复参考姿势。ABP 侧面预览也可见尾链下垂。观察期间未见链条脱离或飞散，不能代替全库或长时间运行验收。

本次 UI 导入输出位于 `/Game/RE2UEAcceptance/UIOriginal/character/ch/ch54_000/`。使用默认材质验收网格，未对游戏材质和原游戏摆动效果作对照；简体中文界面本次未切换目测。此次代码仅调整节点位置，验证采用编译、真实重导和界面复查，没有重复运行整套 16 项测试。

## 复现与本机证据

构建：`scripts/build.ps1 -ProjectRoot F:/UEProject/G004`。专项脚本：`scripts/test.ps1 -ProjectRoot F:/UEProject/G004 -SourceRoot F:/Reverse/REEngine/DD2 -Filter <filter>`。

先运行 `RE2UE.Chain.RealImport+RE2UE.Chain.TaskImport` 生成真实资产和 manifest，再单独启动进程运行 `RE2UE.ChainReload.Real+RE2UE.Chain.Runtime.RealPostProcess`。UE 按测试分组排序，合在一个 filter 内不保证 Runtime 在 RealImport 之后；首次缺 manifest 是测试执行顺序错误。读取器独立对照需要显式设置 `RE2UE_CHAIN_ORACLE`。

证据目录为 `Saved/Acceptance/chain-2026-11-12/`：`validation-survey.json`、`real-import-manifest.json`、`task-import.json`、`runtime-postprocess.json`、`verified-tests.json` 及各阶段日志/测试结果。失败历史保留，其中测试临时对象 GC、ImmediatePhysics 初始化和枚举覆盖问题均已修正并通过对应回归。最终完整编译见 `build7.log`，语言生成见 `localize2.log`。

真实验收资产位于 `/Game/RE2UEAcceptance/Chain_5AE84F354C0C0F336F8E0588D9610CA0`；没有修改已有角色默认指派。G004 已加载本轮插件，恢复到 `/Game/RE2UERecovery/BeforeChain_20261112_160934`（重启前保存的未命名场景），并执行 `RE2UE.Open`。恢复后查询无脏地图、无脏内容资产。

知识已更新到本机 `onboard-re2ue-game` 的 `references/chain.md`、`dd2.md`、`ue-pitfalls.md`。个人 skill 位于仓库外，不包含在项目 Git 提交中；项目提交包含本报告和测试代码。
