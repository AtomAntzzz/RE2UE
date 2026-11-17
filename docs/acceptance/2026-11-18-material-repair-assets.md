# Hair 修复增量与匹配材质资产提交

日期：2026-11-18。本文记录共享生成器的 Hair 修复、EyeShell 提交依赖及有限视觉检查；不是九种用途全部视觉通过。[EyeShell R10 验收](2026-11-17-pragmata-eyeshell.md)另列完整源公式与分层证据。

## Hair 独立增量

MHW `Base_ATOS_VFX_Hair_NoPDO` 的源 shadow DXIL 明确含 AlphaAdjust、ColorParam alpha、AO/Fade、EdgeFade/Width 和 DefaultAlpha 分支。对实际 shader 指令与产品原生节点进行 4,000 组独立算术对照，误差为零；源 MMTR SHA256为 `4888c290ef3ea14652ba746fed75cff2ba8ce2ab3f8698466e111de92f3166d4`，shader偏移649204、11268字节。场景消融/时间抖动不在此次静态覆盖范围。

源覆盖值经AO整形可以超过1，不能为让头发出现就把源clip=1改低或提前saturate。当前精确来源的真实MI保留clip=1、AlphaAdjust=.5、Occlusion=1、AOFadeAlpha=1、EdgeFade≈.7、EdgeWidth=1、ColorAlpha=1。`UseWildsHairAlpha`启用，`UseWildsHairDefaultAlpha`关闭，源AO使用UV1；共享Hair图保留UE原生Hair散射输入。MHW真实MDF通过任务 `AFE7AD0448FA22D1BC1C07B2A7E1B756` 在PID124456导入，并明确重绑该头发槽。此处的源alpha映射仅声明已观察的Wilds分支，不套给另两游戏。

原41槽实际shader检查在修复快照中覆盖41MI/40MR，均有完整可渲染shader map。其后三张 **compiled** Lit截图由本代理独立查看：

- MHW Initial03：头发细条/剪裁轮廓可见，但画面很浅，不据此称源颜色/高光还原。
- OnimushaWOTS Initial10：尖状发束可见，仍有灰色条片外观；不提升为原游戏毛发效果已还原。
- PRAGMATA Initial19：实际为**毛领**，可见深色毛簇；不能称头发或完整角色发型通过。

上述截图只记录已编译后的可见性。旧未编译截图和原始42图审阅 `work/material-visual-review-scene-agent.json` 保留，未解决项不被本轮改写。尤其原审阅中的发光屏幕、MHW贴花、Onimusha异常角色、弱点高曝光等，不能因Hair/EyeShell修复自动通过。[Hair精简证据](evidence/2026-11-18-hair-repair.json)保存源SHA、真实MI值、三图SHA及旧审阅SHA；无原游戏对照，不称颜色、动态毛发或方向高光等价。

## 为什么不能只提交 EyeShell/Hair 二进制

实际导出图中的函数调用如下，而不是把helper加载的六个对象都算直接依赖：

- EyeShell：3个UV调用、1个NormalDecode调用。
- Hair：3个UV调用。
- 当前其他母图共同引用六个函数；Detail函数还引用NormalBlend。

当前提交基线的 `MF_DD2V3_NormalDecode.uasset` 最后来自 `b8c9d98`，只有RGB/AG/RG。基线二进制没有`SourceOct`名称，当前函数新增该输出，新母图已引用；仅提交调用者会缺少真实接口。统一生成器还删除旧表达式并重建函数输入/输出，不能因名字和公式相同就假定序列化接口ID兼容。UE5.8 `MaterialExpressions.cpp` 16123按InputId保留输入连接，16217按OutputId修复引用，未找到输出时断开；16647/17034负责函数输入/输出ID生成。只更新共享函数又留下旧调用者也不能视为已验组合。

因此提交**当前已配套生成、分别经过现有RHI门的六个MF与十张母图**，与共享生成器代码一起组成匹配资产集。正常 RHI Editor PID131716 于日志时间 2026.11.17 17:29:33.610 UTC（本地11月18日）完成合并检查：42个实际MI、41个MR全部shader map完整、可渲染且编译结束，测试无事件警告；[同轮证据](evidence/2026-11-18-matched-material-shaders.json)保留每个MR结果及清单/报告SHA。它证明这组资产可编译渲染，不代表所有槽的画面均已验收。此处是依赖完整性，不是十种用途；原九用途增加一个眼壳专属父图。

六个函数位于 `Content/Materials/FunctionsV3/`：

- `MF_DD2V3_UV.uasset`
- `MF_DD2V3_NormalDecode.uasset`
- `MF_DD2V3_NormalBlend.uasset`
- `MF_DD2V3_Detail.uasset`
- `MF_DD2V3_Recolor.uasset`
- `MF_DD2V3_Layer.uasset`

十张母图位于 `Content/Materials/`：`M_DD2SurfaceV3.uasset`，以及同名前缀的 `_Layered`、`_Foliage`、`_Skin`、`_Hair`、`_Eye`、`_EyeShell`、`_Water`、`_Decal`、`_Unlit`。完整16文件列表在本次工作记录 `work/matched-material-assets.txt`；当前/基线SHA和实际调用边见[资产依赖证据](evidence/2026-11-18-material-asset-dependencies.json)。没有回滚资产或靠兼容兜底隐藏接口差异。

## 截图前的编译门

新Editor加载已保存mesh/MI不等于当前shader已就绪。PID131716首张正面图显示WorldGrid占位材质，已保留且排除；在该模型**全部六个实际槽**对应的6MI/4MR完成真实RHI检查（17:18:03.258 UTC）后另目录补拍，双眼虹膜/瞳孔清楚可见。只等待选中的眼睛三MI不足以证明脸部其他槽已就绪。截图需要记录所有目标可见槽、编译完成、相机/曝光/灯光和人工审阅，不能以“已加载”“有PNG”替代。
