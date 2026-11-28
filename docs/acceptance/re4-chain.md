# RE4 骨骼链与物理

Resident Evil 4，Steam build 22377325，Win64/stm。CHAIN.53 有 112 字节文件头，设置、主链组、节点、碰撞体分别占 176、120、80、80 字节。头部偏移 56 的未知指针在全部 177 份文件中为零。读取器按设置 ID 关联各组，按源终端骨名和骨架父子关系建立物理链。格式依据来自 [NSACloud CHAIN 读取器固定版本](https://github.com/NSACloud/RE-Chain-Editor/blob/54ed5d41a6360511b4b314c80e9b459032b32688/modules/file_re_chain.py)。

## 源数据与原生读取

177/177 份 CHAIN.53 均由独立上游读取器解码。G004 原生测试 `RE2UE.Formats.Chain53Boundaries` 和 `RE2UE.Formats.ChainSourceOracle` 通过。后者逐文件比较 696 项设置、2,139 组、6,493 个节点、567 个碰撞体、252 个跨组连接的数量和主要物理字段。空组、缺设置、解析失败和未执行均为 0。8 项风设置、25 个 jiggle 节点、跨组连接等保存于原始元数据。原生球和胶囊对应 80 个和 380 个源碰撞体，形状编号 3、4、5 分别有 7、10、90 个，生成器报告近似或跳过。[逐文件验收记录](evidence/2026-11-28-re4-chain.json)

正式库常规 Validate 使用 build 22377325 的绑定路径，177/177 项带物理近似提示通过，失败和未执行均为 0。

复核时用 [独立读取脚本](../../scripts/dmc5_chain_oracle.py) 执行 `python scripts/dmc5_chain_oracle.py SOURCE_ROOT RE_CHAIN_EDITOR ORACLE_JSON --game RE4`，将输出路径填入环境变量 `RE2UE_CHAIN_ORACLE` 后运行上述原生测试。

## 预制体和骨架

对 5,257 份 PFB17 的资源表筛选后，按精确类型及 CRC 顺序读取含网格和链引用的预制体。PFB17 的组件表位于 56 字节文件头之后，内部格式为 RSZ16。与链拥有者有关的文件使用 237 个精确类型布局。Mesh CRC `34e8e772` 的 Enabled、Mesh、SharedSkeleton 与 Chain CRC `0fd51c33` 的 Enabled、ChainAsset、ReduceParentObject 决定同一对象上是否有本地且启用的指派。字段名称和布局取自 [固定版本的 REasy RE4 类型表](https://github.com/kagenocookie/REasy/blob/955cfdcc90c4f621c367e31010a2c1e71326af3e/resources/data/dumps/rszre4.json)。

153 种网格至少有一个同对象启用的非空链候选。103 种在所有候选拥有者中均有唯一一致的本地指派。按源骨架检查，73 种匹配全部组，另外 30 种存在缺终端骨或骨链占用冲突。30 种中 17 种缺终端骨，18 种有重叠或仅根节点，原因可同时出现。其余 50 种保留未确认状态。此处统计以网格种类为分母。

实导样本 `_anotherorder/appsystem/accessory/ac3400_10.pfb.17` 的对象 0 同时启用 `ac3400_10.mesh` 和 `ac3400_10.chain`。网格共有 8 根骨，设置重力为 RE 坐标 (0, −9.8, 0) m/s²。Head 为锚点，动态骨依次为 chain00_00、chain00_01、chain00_02 和 chain00_end。

## 生成、重载和摆动

三个网格的正常导入均生成 Physics Asset 与后处理 Animation Blueprint，三份网格覆盖重导均保留原来的两项指派。另起 G004 进程从磁盘重载三个网格，核对各自引用并通过原生 `RE2UE.Chain.CaptureFixture`。实导采用 Chaos 原生刚体近似。

| 样本 | 链组 | 重载的刚体 / 约束 | 碰撞检查 |
| --- | ---: | ---: | --- |
| ac3400_10 | 1/1 | 5 / 4 | 形状 5 暂不支持，跳过 1 个碰撞体并报告 |
| cha700_01 | 1/1 | 3 / 2 | 骨架缺少源碰撞骨或胶囊第二端，11 项均报告跳过；保留可用的面罩链 |
| chb600_01 | 21/21 | 78 / 51 | `chb600_00.chain` 的 8 项碰撞体均匹配：双侧大腿、肩、上臂各 1 个胶囊，Spine_2 有 2 个球。逐骨核对重载 PA 的记录 |

自动绑定的 ac3400_10 在原生后处理图中运行 120 步，每步 1/60 秒。模拟和对照均在前 60 步沿 5 cm 半径的圆移动，随后停住；比较组件局部空间中的骨骼。最大动态位移 2.226 cm，对照位移及锚点漂移均为 0，最大骨段长度误差 0.02152 cm。另将同一链独立实导到无既有指派的测试网格，保存并重启后验证源数据、PA/ABP 与空指派，静止参考姿势下运行 120 步，动态位移 0.02617 cm，骨段误差 0.01899 cm，对照和锚点位移仍为 0。两次 `RE2UE.Chain.Runtime.RealPostProcess` 及独立 `RE2UE.ChainReload.Real` 均通过。原游戏实机轨迹与 PA 视口尚未对照。

已有模型可启用 Override 后重新导入。有既有 PA 或后处理指派时两项均保留；独立导入链时选择目标 Skeletal Mesh，再按需使用生成的后处理蓝图。
