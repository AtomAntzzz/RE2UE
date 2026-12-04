# RE9 B09 状态图与里昂移动演示

Steam Build 23634047，G004Editor / UE 5.8 Win64 Development，分支 `feature/re9-requiem`，起点 `437b65d`。本轮沿用 R42。演示关卡为 `/Game/RE9Acceptance/Player/L_RE9PlayerMovement`。打开关卡后点 Play，W/A/S/D 移动，左 Ctrl 慢走，左 Shift 冲刺，鼠标横移转向，空格跳跃，Q 切换持枪姿态。

## 源图全量对照

从 12 个只读 PAK 按补丁优先级提取最终版本，每条记录保留来源包和解码字节的 SHA-256。原生读取器和独立 Python 均按 BHVT 的 18 个声明地址读取。两种格式各有 11 个 RSZ16 对象分区，MOTFSM2 还有外层过渡映射和 40 字节过渡记录。逐文件比对了节点身份、父子关系、选择器、动作绑定、条件、事件及过渡字段，逐实例核对类型、CRC、字段值及结束位置，另核对资源路径池、变量定义、哈希索引、表达式节点与连线以及变量区原始字节。[逐文件结果、来源包和摘要](evidence/2026-12-04-re9-fsm/file-checks.json.gz)

| 集合 | 文件通过 | 节点 | 父子连接 | 状态、入口及全局过渡行 | 节点动作引用 | 条件对象 | 外层映射 / 过渡记录 | 变量 / 表达式 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| MOTFSM2.45 | 178/178 | 62,316 | 62,138 | 64,731 | 85,051 | 38,471 | 39,328 / 16,765 | 605 / 600 |
| FSMV2.42 | 1,279/1,279 | 7,016 | 5,737 | 5,751 | 12,503 | 4,201 | 0 / 0 | 6 / 3 |

两类图合计出现 2,014 种精确的类型与 CRC 组合，含空实例签名。REasy 提交 `3fe0ad9baa168bdea1b48fb133080a6e9c0a9aea` 的 RE9 字段表逐项匹配。另一份本地 RE_RSZ 表有 7 个签名不符，包括 `app.PlayerActionEnd` 的源 CRC `e682edeb`。负例取真实玩家图 `tpsbase`，仅将 `0x29544` 处的该 CRC 改为 `12345678`，原生读取明确拒绝 `e1adb0da/12345678`，未发布图数据。[字段表生成脚本](../../scripts/build_re9_fsm_schema.py)

图中 1,518 条 RSZ userdata 记录指向 152 个不同的 USER.3。这批数据用外部路径保存，目标的 RSZ16 有 50 种签名，与图内签名合并后共 2,028 种。152/152 个目标均完成原生和 Python 逐字段对照。109 个目标在资源表里各有一条 MABA 引用，合计指向两个不同的 MABA.4，另外 43 个资源表为空。152 个目标的嵌套 USER 表均为空。统一服务将可用的外部 USER 字段保存在源图中。独立提取测试分别从空目录处理 `tpsbase`、无映射的 `ch4400g2010_em00` 和 `cp_b004`，实际得到 11、1、97 个文件，逐件 SHA-256 一致，含图 → USER → MABA 的两级依赖。

通过统一服务实导 3 个 MOTFSM2 和 3 个 FSMV2。样本含玩家主图、95 条 userdata 引用的图、有表达式的独立图、无外层映射的动作图和最小节点图。全量 178 个动作图中有 12 个外层映射为空。独立进程从磁盘重载 6/6 个 REMotionFsmSource，将完整保存 JSON 与相应的原生图及外部 USER 快照比较，同时核对源路径。[逐资产重载结果](evidence/2026-12-04-re9-fsm/graph-reload-compare.json)

## ch0100 角色与动作

主角采用里昂。第三人称玩家主图位于 `appsystem/character/characterprefab/playercommon/subtype/tps/motionfsm/tpsbase.motfsm2.45`，包含 Move、Idle、Run、Fall、Landing、QuickTurn、HoldIdle 和 HoldMove 等节点。动作库为 `animation/ch/ch01/ch0100/motbank/ch0100.motbank.4`。下表动作列表均在同角色 `motlist/` 目录，后缀为 `.motlist.1047`。动作库条目 7、17、49 分别引用 GeneralM、Handgun00H、Gimmick。条目 2 引用的 Damage 列表在槽 0 提供额外四个骨骼哈希的源骨架信息。[每种动作对应的列表、槽、ID 和动作全名](evidence/2026-12-04-re9-fsm/role-map.json)

| 演示状态 | 列表 | 源 motion ID |
| --- | --- | --- |
| 待机、起步、停止 | ch0100_generalm | 1、2002、2502 |
| 前、后、左、右走 | ch0100_generalm | 2202、2200、2203、2201 |
| 前、后、左、右跑 | ch0100_generalm | 5102、2200、5103、5101 |
| 冲刺、向左和向右转身 | ch0100_generalm | 5102、314、315 |
| 起跳、空中、落地 | ch0100_gimmick | 2001、2010、2020，来自同组 LongJump 动作 |
| 持枪待机、移动、左右转身 | ch0100_handgun00h | 160、120、165、167 |

角色蓝图 `BP_LocomotionCharacter`、动画蓝图 `ABP_Locomotion`、两个混合空间 `BS_Move`、`BS_WeaponMove` 和 19 个不同的 AnimSequence 保存在 `/Game/RE9Acceptance/Motion/Leon/LOC_ch0100`。身体与 Skeleton 来自 `character/ch/ch01/0100/40/00/ch0100_40_00.mesh.250925211`。保存的关卡还组装了同角色的头部（10）、头发（21）、双手（01、02）和下身（50）。各部件使用同目录 `_00.mdf2.51` 材质变体。导入从统一服务执行，模型、动作、材质及源图的保存重载分别检查。

## 独立进程实机验证

独立 D3D12 进程重开保存的关卡并进入 PIE，Player 0 控制关卡中放置的角色。测试向 PlayerController 发送键盘和鼠标输入事件，使用实际的 CharacterMovement、胶囊碰撞、地板和重力。慢走、跑步、冲刺分别达到 150、350、600 厘米/秒，侧移达到 350 厘米/秒，松键后速度回到 0。空格输入后峰值比站立位置高 127.55 厘米，落地后胶囊回到原先地面高度。Q 两次切换分别启用和关闭上半身持枪姿态。观测到 Idle、Start、Move、Stop、Jump、Fall、Land、TurnLeft 和 TurnRight。另在固定步长测试中持续采样骨骼姿态，检查其变化和数值有效性。[关卡实机记录](evidence/2026-12-04-re9-fsm/pie.json) · [逐阶段运动和姿态](evidence/2026-12-04-re9-fsm/movement-manifest.json)

![里昂在保存的演示关卡中冲刺](evidence/2026-12-04-re9-fsm/run.png)

![里昂在同一运行关卡中切换为双手持枪姿态](evidence/2026-12-04-re9-fsm/stance.png)

两张图均取自运行中角色的 D3D12 场景。冲刺复用正面跑动作，后跑复用后走，持枪移动复用手枪侧移姿态。速度、起跳与落地时机由 UE 移动组件驱动。演示只生成通用持枪姿态，未装配手持枪模型。游戏动作代码、MABA 驱动和原版运行时状态选择未执行。头发、面部及部分材质保留当前 UE 材质近似。

## 构建、回归与复验

G004Editor Win64 Development 构建成功，UBA 缓存位于宿主 `Saved/RE9Build/UBA`。RE9 运行了 `RE2UE.RE9.FSM.Corpus`、`RE2UE.RE9.CoreDependencies`、统一服务导入与重载、`RE2UE.RE9.FSM.SavedPlayer` 和固定步长移动测试。DD2 运行 Reader、InlineStruct、SchemaVariant、VariableSections 和移动测试。DMC5 运行 2,163 文件状态图语料及移动测试。RE4 运行 899 文件状态图语料及移动测试。以上最终回归均为零失败。

本机完整日志、原生图、独立对照及失败复查记录在 `F:/Reverse/REEngine/RE9/23634047/fsm/`。获胜文件清单为 `manifest.json`，对照输入为 `corpus.json`，逐文件结果为 `complete-compare.json`。用以下命令重建字段表并复验，`DUMP` 为 REasy 的 `resources/data/dumps/rszre9.json`，SHA-256 为 `b3372405b286c527883ec5f6361ab0c596e7b1fa1ef9a3b97eb6d2c51e00b0af`。生成表放在插件 Private 目录，随编辑器模块编译。

```powershell
python scripts/build_re9_fsm_schema.py DUMP D:/REEngine/RE9/23634047/source F:/Reverse/REEngine/RE9/23634047/fsm/rebuilt.inl
python scripts/re9_fsm_oracle.py F:/Reverse/REEngine/RE9/23634047/fsm/corpus.json DUMP F:/Reverse/REEngine/RE9/23634047/fsm/rechecked.json
```

此前服务未开放 RE9 状态图。更新插件后重新 Validate，导入目标图即可生成源图资产。刷新已有试验资产时须选择原目标并显式覆盖。更换动作或目标模型后，使用同一角色动作库重新生成移动蓝图及动画。
