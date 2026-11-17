# 鬼武者中性眼球源输入

Way of the Sword build24769601，UE5.8/Win64，标准R15。只接入精确 `MaterialShader/Master/Character/Variation/PL/V_Chara_PL_Eye.mmtr` 的中性输入；完整眼睛仍黑，视觉未通过。[机器证据](evidence/2026-11-18-onimusha-eye-neutral.json)。

## 来源与实现

当前25个安装PAK内，头部MDF、Eye_AO/Cornea/PL_Eye三个Master及相关纹理共38份胜出内容，均与本地逐字相同。PL_Eye的PS_GBuffer在0x1674e3，配套VS_SkinningMesh8Velocity在0x1f9edf；原始shader摘要列在证据中。

基础颜色为 `base = sample.rgb * max(BaseColor.rgb, 0.001) * (1 + BaseColor_BlendMode)`；虹膜为 `lerp(base, 2 * Eye_ColorChange.rgb * base, 1 - saturate(sample.a * 1.023399949))`。透明通道不是金属度，UE Metallic为0。NRRO的G/A按源带符号平方八面体公式解码，R供粗糙度，B供遮蔽；照明仍采用UE清漆近似。实际觉醒混合值为0，非零觉醒值仅保留元数据并明确提示按中性状态显示。

沿VS→PS核对后，`Eye_SecondaryUVBlend` 的第二组坐标实际来自顶点颜色R/G，而非TEXCOORD1。母图按这个来源混合；不实现混合前的视角折射。六个源LOD的UV0有效，UV1均为零，但这不用于推断第二组坐标。源颜色128组、法线64组、坐标64组共256组独立指令切片对照通过。

复用现有Eye母材质（310节点）和NormalDecode函数。源结构开关属于MR，颜色和连续参数属于MI；不启用新开关时保留原路由身份。缺基础贴图只使用基础颜色，缺NRRO只关闭其法线、粗糙度和AO，源文件不改动。

## 验证与结果

- 23项相关离线测试通过；6项原生测试通过，包括真实MDF/纹理隔离副本的完整、缺基础图、缺NRRO三种情况，Eye_AO回归、路由身份和通用材质语义。
- 首轮原生测试5过1失败，暴露精确Master仍依赖UseEyeRefraction存在的分类问题；已修复并重跑为6过0失败。最终C++构建成功，完整记录保留。
- 1份真实MDF导入为Imported，带5条近似诊断；只把头部slot2换成新眼球MI，其他9槽绑定与材质完整快照保持一致。目标位于 `/Game/RE2UE/ThreeGameAcceptance/FinalMaterials41/ONIMUSHA/Initial29/EyeNeutralRepair/Materials`。
- 头部10槽和既有PRAG头部6槽合计15个不同MI/12个MR，实际SM6 shader map全部完成且可渲染。首次实导PID140500，最终母图保存PID145328，独立正常进程PID141528完整重载通过；新进程重新检查全部实际shader。
- 1/1眼球静态输入近似导入可用；0/1整眼视觉通过。强制LOD0仍暗。此前“隐藏角膜/阴影后仍暗”的临时诊断撤回：换材质与截图在同一次脚本调用，可能仍使用上一帧渲染状态。分两次调用、让Editor更新后再拍的白色Unlit诊断已正常显示白眼；这只验证诊断方式，不能证明正式眼球或角膜已经正确。PRAG回归眼球仍可见，原颈部/眉部问题未改变，不称整个头部通过。

![最终鬼武者画面，黑眼仍未通过](evidence/2026-11-18-onimusha-eye-neutral.png)

## 边界与更新

角膜遮挡、完整眼睛外观、视角折射、焦散、觉醒、运行形变和原游戏散射/光照尚未还原。该映射不外推其他游戏或同名不同路径Master；本轮未重新跑全库，也不以代表样本替代完整接入。

旧资产需要显式重导准确MDF并绑定新MI，或用Override更新；本次用独立目录后只重绑确认的眼球槽，避免改写其他槽。源码/母图/测试/文档在本次本地提交；个人skill的“坐标来源须沿VS→PS核对”更新在仓库外，不冒称包含在Git中。

2026-11-18诊断更正：正式保存并在独立进程重载后的黑眼截图仍有效；以上时序问题仅影响同次调用换材质后立即截图的临时诊断。后续槽位隔离须先应用覆盖，再等Editor更新后另次捕获。[更正证据](evidence/2026-11-18-eye-diagnostic-timing.json)。交付能力无变化，标准无需改动。
