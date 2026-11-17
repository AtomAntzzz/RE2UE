# 鬼武者角膜主透明度输入

Way of the Sword build24769601，UE5.8 / Win64，标准R16。精确 `MaterialShader/Master/Character/Variation/V_Chara_Cornea.mmtr` 的主透明度与法线近似已实导、保存重载；角膜能够透出下方眼球，正式整眼仍偏暗，完整视觉未通过。[机器证据](evidence/2026-11-18-onimusha-cornea.json)。

## 源依据与实现

沿用当前25个PAK的38份眼部依赖胜出字节核对，其中包含本次头部MDF、Cornea Master与纹理；这不是全库PAK覆盖。实际MDF的human_cornea_Mat为index3，UE头部slot3；BaseColor.a=0、AlphaAdjust=0.5、Use2ndAlphaMap=0、AlphaMap为NullWhite。

源PS_Forward位于0x266e73，静态主alpha为 `saturate(lerp(saturate(2a-1),saturate(2a),AlphaAdjust)) * saturate(BaseColor.a + float32(0.1))`。零BaseColor.a不代表完全透明；本样本主输入为约0.1。VS_SkinningMesh8NoVelocity位于0x450f3b，TEXCOORD0的%25/%26经INTERPOLATOR0.w/1.x传到PS %76/%69，供主AlphaMap与NRRO采样。NRRO的G/A沿用已验证的源带符号平方八面体解码，R供粗糙度、B供遮蔽。

复用EyeShell母材质，更新后183节点；开关与半透明模式归MR，连续参数与纹理归MI。缺AlphaMap时只让该角膜层透明；缺NRRO时关闭其法线、打包粗糙度和AO，保留主透明度。该路径不外推其他同名Master。源假高光、SSRO实际开启，本次仅使用UE原生高光/半透明近似，并明确报告尚未还原；第二alpha抖动、单眼遮罩、运行特效也未实现。

## 分层验证

- 144组alpha、64组法线的独立源指令数值对照与20项相关离线回归通过；这是数值容差比较，不称GPU float32逐位等价。首次主alpha测试因实现缺失失败，补齐后通过。
- 最终构建成功；9项原生测试全部通过，0错误/0警告。包括实际MDF/纹理隔离副本的完整、缺AlphaMap、缺NRRO，以及原EyeAO、眼球、路由和缓存回归。
- 1份真实MDF导入为Imported，带6条既有或新增近似诊断；只替换头部slot3，其他9槽与完整材质快照不变。新MI位于 `/Game/RE2UE/ThreeGameAcceptance/FinalMaterials41/ONIMUSHA/Initial29/CorneaRepair/Materials`。
- 头部10槽与既有PRAG头部6槽，共15个不同MI/12个MR，实际SM6 shader均完整、编译完成并可渲染。保存PID146204 → 独立正常PID148924重载后，10槽与材质快照一致，实际RHI再次通过。
- 分帧临时诊断：相同白色Unlit眼球、隐藏同一阴影层，新角膜下可见白眼，替换回旧角膜则遮黑。换材质与截图分两次远程调用；覆盖已恢复，没有保存临时诊断地图。这证明角膜透明近似实际生效，不能替代正式整眼通过。
- 1/1精确角膜静态输入近似可用，0/1完整眼部视觉通过。正式新进程截图仍偏暗；PRAG眼球保持可见，既有眉部/颈部问题仍在。只读代码审查未发现确定的新缺陷。

![独立重载后的正式画面，整眼仍未通过](evidence/2026-11-18-onimusha-cornea-final.png)

## 更新方式与剩余范围

更新插件母材质后，显式重导精确MDF并绑定新MI，或用Override更新；已有旧Opaque角膜不会仅凭替换母图自动改成正确路由。本次采用独立目录并只重绑确认的角膜槽。主透明度与UE混合可用不等于源高光/光照或整眼外观完全还原，三游戏B01–B13仍未完整交付。

主标准、三游戏差距页、原生/离线回归和机器证据同步更新。本机onboard-re2ue-game相关知识另行更新；个人skill位于仓库外，不包含在Git提交中。
