# 鬼武者眼部阴影的源静态透明度

Way of the Sword build24769601，UE5.8/Win64，标准R14。本项只补齐一个真实头部的精确 `MaterialShader/Master/Character/Variation/V_Chara_Eye_AO.mmtr` 静态透明度，不代表整个眼睛或游戏画面还原。最终截图仍有黑眼，视觉缺口没有关闭。[机器证据](evidence/2026-11-18-onimusha-eye-ao.json)。

## 来源与改动

对当前25个安装PAK核对头部MDF、Eye_AO/Cornea两个MMTR及现有相关纹理，共17份胜出内容，全部与本地逐字相同。当前Eye_AO的PS_GBufferDecal位于0x1a0695，PS_Forward位于0x7c589；两段透明度计算独立执行216组输入，结果相同。绑定less参数区比MDF偏移多16字节，已用带名称的Cornea常量缓冲反射交叉检查；此前未扣除该头的调查注释不作为结论。

源公式为：令 `x=2*AlphaMap.R*SecondAlphaMap.R`，则 `alpha=saturate(lerp(saturate(x-1),saturate(x),AlphaAdjust))*max(BaseColor.a,0)`。真实样本 AlphaAdjust=0.5、BaseColor.a=1、第二图为白色，所以保留主图的连续灰度，不切成二值遮罩。VS→PS核对主图UV0、第二图UV1；真实头部六LOD均有这两个通道，阴影槽三角形数为68/55/28/17/7/1，UV1均为零。

沿用已有EyeShell母材质，只为精确完整Master路径开启源图；同名但路径不同不套用。MR保存两个结构开关和透明混合，MI保存线性贴图与连续参数；不用新母材质家族。主图缺失时仅让阴影层透明并报告，第二图缺失时只取消第二图乘数并报告，保留主图。两条新诊断已提供英文和简体中文。

源静态alpha输入已还原；UE透明遮蔽仅近似源GBuffer贴花混合。不执行运行时消隐、变形、单眼遮罩，也未证明源光照/混合完全等价。没有把临时隐藏阴影层用作产品实现。

## 验证

- 新增离线测试先因功能不存在失败，完成实现后3项通过，覆盖216组源值、真实软透明度及零值；原EyeShell 3项、通用材质图8项回归通过，共14项。
- Build20构建Succeeded，46.29秒。前两次因Editor尚未退出、Live Coding占用未进入编译，失败记录保留；未当作成功。
- 原生SourceInputs、RealMissingInputs、RouteIdentity三项均Success，0错误/0警告。RealMissingInputs从真实MDF/贴图字节建立完整、缺主图、缺第二图三份隔离输入；均保持可导入且按范围降级。SurfaceSemantics在正常Editor另执行成功；首次筛选写成Operations前缀未选中该测试，不算已运行。
- 正常PID81016通过统一服务实导整个准确MDF：1 Imported、0 Failed，4条近似诊断，属于带限制可用；只将头部slot4重新绑定到新阴影MI，其余9个绑定和原材质完整快照不变。
- 头部10槽加现有PRAGMATA头部6槽，共15个独立MI/12个MR通过真实RHI编译；没有用NullRHI证明画面。新母图169节点、0编译错误。既有PRAG虹膜/瞳孔在回归截图仍可见，颈部和眉睫问题没有因此通过。
- 保存后正常新进程PID143832重载：全部10槽、新阴影完整MI/MR参数与其他9个绑定/材质逐值一致；在新进程再次执行同一RHI检查后采集截图。

首次刚加载关卡的截图贴图尚未清晰，保留并排除。最终图仍显示黑眼，因此完整头部视觉验收失败；当前角膜与底层眼球映射仍待继续调查。

![独立重载后的头部，黑眼仍未解决](evidence/2026-11-18-onimusha-eye-ao.png)

## 更新已有资产与知识

必须包含本次EyeShell母图、描述代码及本地化资源。旧MI不会由Reload自动更新：明确重导准确MDF并绑定对应阴影槽，或对原目标使用Override；避免顺带覆盖已编辑的眼球材质。本次实测使用独立MDF输出后只重绑slot4。

知识回顾：半透明层须按源VS→PS核对UV，并区分静态alpha、引擎混合与完整画面；源公式通过不能把仍黑的整眼算视觉通过。相关原则已在本地接入skill材质参考维护；仓库外skill不包含在Git提交内。R14深化B06的眼部阴影输入与局部缺图处理，其他用途和游戏不自动继承。
