# DD2 MOTFSM2 导入与 ch00 移动配置

环境：DD2 当前解压样本，Steam build 未记录；MOTFSM2.45、MOTBANK.4、MOTLIST.1057 / MOT.993；UE 5.8.4 / Win64。格式独立证据见 [MOTFSM2 reader](2026-11-13-motfsm-format.md)。

## 导入行为

浏览器支持 `motfsm2` 类型，提取沿资源路径、ReferenceTree 和 MOTBANK 继续收集依赖。Validate 读取真实结构并跟踪依赖文件大小/时间；缺失依赖后来补齐也会使缓存失效。普通 FSM 无需选 Skeleton，导入为编辑器专用 `UREMotionFsmSource`，保存源路径、完整 GraphJson 和说明。它不参与运行时动画求值。

仅 `appsystem/ch/ch000/motionfsm/ch000000.motfsm2` 启用 ch00 移动配置。额外读取 upperbody 图、humancommon bank 与两份动作列表；调用者选择 Skeletal Mesh，使用该网格的 Skeleton。请求字段为 `locomotionTargetMesh` / Python `locomotion_target_mesh`。其他 FSM 不自动生成可执行状态机。

ch00 一次生成 29 件配置资产：源图数据资产 1、AnimSequence 24、Blend Space 2、动画蓝图 1、角色蓝图 1。目标模型与其 Skeleton/材质不计入这 29 件。输出保留真实来源和 motion ID；同一片段可承担多个角色，共 27 个角色映射。

## 可运行内容

- `ABP_Locomotion`：普通/持武器两套状态机，待机、起步、移动、停止、左右转向、起跳、下落、落地；速度、方向、竖向速度和转身量来自 CharacterMovement/角色变换。
- `BS_Move`：方向/速度二维混合，16 个采样，包括前后左右走跑与前向冲刺。`BS_WeaponMove` 为速度一维混合，上身从 `Spine_0` 分层混合，腿部保留普通方向移动。
- `BP_LocomotionCharacter`：原生 Character、相机和 SpringArm；WASD、MouseX、Ctrl 慢走、Shift 前向冲刺、Space 跳跃、Q 切换姿态。速度为 150/350/600 cm/s，跳跃初速度 500 cm/s。
- 动画启用首帧根锁定，位移由 UE CharacterMovement 驱动。蓝图运行节点没有 RE2UEEditor 类型/函数依赖；源图数据资产则明确为 EditorOnly。

这是一套使用真实动作的 UE 移动配置，不是游戏代码的自动翻译。源 `NormalLocomotion` 委托 `app.HumanNormalLocomotionAction` 选择动作；游戏 UVAR、条件脚本、MTRE、武器职业控制器没有被完整重建。通用战斗姿态取 `comBM`，持武器冲刺/起步/停止复用普通动作；不生成武器模型、完整头发脸部或装备。

## 骨架与覆盖规则

普通动作与目标 body 骨架父链兼容。`comBM` 的 `L_Prop_HipA` / `R_Prop_HipA` 两个源叶骨父级不同；仅在两骨对目标全部 LOD 都没有非零蒙皮时省略这两个源骨/轨道，再执行原严格动画骨架检查。目标 Mesh/Skeleton 不改，其他不匹配或有权重的对应骨明确拒绝。此处理不能用于其他未知骨架差异。

已有完整输出且 Override 关闭时跳过；部分输出集合拒绝继续写入，以免覆盖用户编辑。已有生成图不支持原位 Override，重新生成必须换目录。写入失败清理本轮新建资产，旧对象修改则明确报告不能回滚。新增保护均有实际写入/生命周期或源数据依据。

## 验证证据

机器证据位于插件 `Saved/Acceptance/motfsm-2026-11-13/`，不提交游戏资产或机器路径依赖。

| 层次 | 证据 | 实际范围 |
| --- | --- | --- |
| 结构 | `test-core-4.log/json`，Survey | 265/280 可读，15 个 schema CRC 不符，其他解析失败 0；66,621 节点，不代表全库可执行 |
| 单元及实导 | `test-core-4.log/json` | 11/11：Input、NativeGraph、3 个骨架适配用例、InlineStruct、Reader、RealImport、SourceAsset、Survey、DependencyMotfsm |
| 保存重载 | `test-reload-runtime-1.log` 的 Reload | 独立进程加载已保存动画、Blend Space、ABP、角色 BP；该轮 Runtime 失败不计通过 |
| 图运行 | `test-runtime-3.log/json` | 已保存蓝图的 Idle/Move/Jump/Fall/Land 和 Q 切换；持武器骨骼姿态相对正常控制组变化，关闭后恢复 |
| 真实移动 | `test-movement-regression-1.log/json`、`movement-manifest.json` | 6/6；真实按键委托→生成 BP→CharacterMovement→地面碰撞/重力，另含 ReferenceStamps、MOTBANK Reader/Prepare/Dependency、CompressedPose 回归 |

真实移动测试没有直接写 Velocity、MovementMode 或角色位置：前进 492.12 cm，慢走/跑/冲刺速度 150/350/600，左移方向 -90°，对角线限制为跑步，跳跃最高 127.53 cm 后落地；Q 打开/关闭均验证。它仍不是桌面键盘操作的证据。

`real-import-manifest.json` 记录 24 段动画和实际路径，当前产物根为 `/Game/RE2UEAcceptance/Ch00Locomotion_F5771F8F4361A477EBD05C944F7D6F57`。测试导入 body 基体、使用默认材质，并非完整角色外观导入。

格式化后的 `build-11.log` 编译成功，`test-final-integration` 的 4 项（SourceAsset、ReferenceStamps、DependencyMotfsm、Movement）与 `test-final-graphs` 的 Input/NativeGraph 两项再次通过。测试报告中未匹配的筛选不计为执行过的测试。

收尾去除了没有生产调用场景的普通 1D 备用生成路径：普通移动固定二维，8 方向与起步/停止/转向均为必需输入。武器一维混合及实际使用的普通空中动作复用保留，当前 ch00 输出不变。`build-12.log` 成功；`test-final-12.log/json` 的 Input、NativeGraph、Movement 共 3/3 再次通过，覆盖缺少必需角色时拒绝写入以及普通/武器 16/4 样本。最终本地化资源已重新收集和编译。

## 实际 Editor 与演示关卡

在普通用户环境启动的 G004 Editor（本轮 PID 16340）核对了库的实际文件句柄，没有 AppData 重定向；白名单包含 motfsm2，库中的 `MOTFSM2_VERSION=45`，绑定根为当前 DD2 目录。通过同一个 `RE2UESubsystem` 完成 ch00 Validate（1/1，保留近似警告）和实际 Import（29 输出），证据 `editor-validate.txt`、`editor-import.txt`。窗口打开命令已调用，但桌面控制连续返回 `failed to activate captured window`，本轮不宣称新增筛选项/选择弹窗已完成界面目测。

用户产物位于 `/Game/RE2UE/DD2/Ch00Locomotion`：

- `L_Ch00Locomotion`：地面、40/80/120 cm 跳跃台阶、灯光和已放置角色；实例显式设置 Auto Possess Player 0。
- `LOC_ch000000/ABP_Locomotion`、`BP_LocomotionCharacter`、`BS_Move`、`BS_WeaponMove` 和 24 段动画；`FSM_ch000000` 在父目录。
- 模型/Skeleton 引用上述已验证的 Acceptance 目录资产，不要单独删除该依赖目录。关卡、动画和角色在 G004 项目中保存，不属于插件 Git 提交。

已在实际 Editor 通过接口启动 PIE，确认 PlayerController 接管生成角色、ABP 实例正确、角色落到 Z=92.15 cm 并待机，随后退出 PIE。`editor-pie.json` 和 `demo-manifest.json` 记录路径。此检查不冒充桌面按键或玩法效果的人工体验。打开该关卡点 Play 即可使用前述按键。

最终构建后重新启动普通用户 Editor（PID 74104），重新加载演示关卡，核对角色实例的 Player0 接管、Mesh/ABP 引用和零未保存包，保留关卡打开。证据 `editor-final.json`；可编辑 ABP 已在 Content Browser 中定位。

## D3D12 渲染与目测

`test-render-four-lights.log` / `render-four-lights-tests/index.json` 的 `RE2UE.MotionFSMRender.Real` 通过。`render/` 下 `ch00_normal_move.png`、`ch00_weapon_move.png`、`ch00_jump.png`、`ch00_fall.png` 四张实际 D3D12 捕获均已目测：身体连续，姿态有区别，未见先前胸腹/腿部的大黑块。捕获是四个受控状态时刻，不是所有动作全过程、完整移动物理或游戏效果对照；物理另由 Movement 测试覆盖。

原三灯均从上方照明且没有环境填充，初始图出现大片黑区。诊断保留 `render-shadow-baseline/`、BaseColor/Normal 输出及 no-shadow/no-GI/no-AO 日志：底色中几何完整，法线画面连续；关阴影/AO 后黑区仍在，项目 GI/反射本来就是关闭状态，不能把同值复核说成解决。最终保持原默认阴影/AO配置，仅增加方向为 `(30,-135,0)`、亮度 2 的无阴影低位补光，四张图的黑区消失。因此本次只修正测试照明，没有据此改网格法线、索引或骨骼转换。

测试明确使用 `/Engine/EngineMaterials/WorldGridMaterial` 默认预览表面，并非源 MDF 肤质还原；body 基体无头部是样本范围，未用截图证明完整角色外观。像素检查改为 RGB 平均值大于 64 的 `bright_pixels`，只判断非空亮内容，不称几何覆盖率。`render-manifest.json` 记录实际网格、动画类、材质、相机、灯光和状态。自动化 Success 与上述有限范围目测分别成立，不代表原游戏 locomotion 等价。

## 交付与维护

插件代码、测试、中文界面资源和本报告提交到 RE2UE；G004 中生成的动画/关卡、机器日志及来源游戏数据不提交。仓库外接入技能的动画、DD2 和 UE 已验证问题参考同步了新边界，不能把这些个人技能修改算进插件 Git 提交。升级旧生成图仍使用新目录，不覆盖用户编辑。
