# PRAGMATA EyeShell 源公式与透明近似

更新：2026-11-18（以下测试时间均为 2026-11-17 UTC）。R10 B06 当前状态：**一个真实 EyeShell 材质的透明近似已通过数值、原生实导、真实 RHI 编译、可见画面与独立进程重载。** 不据此称 PRAGMATA 眼睛、完整角色或游戏着色器完全还原。

Extra03 的 `EyeShell_Mat` 使用 `systems/materialShader/rendering/EyeShader/EyeshellShader_Master.mmtr`，没有基础颜色图。此前它落入默认不透明 Surface，白色壳遮住底层 Eyeball。此次单独匹配该 master 与已观察输入，新增 `M_DD2SurfaceV3_EyeShell`；既有 Eyeball 与 Hair 路由保持原逻辑。它是眼睛用途中的专属母材质，标准仍为九种材质用途。

## 确切源依据

源 MMTR 版本 `251112995`、SHA256 `5cae61906fd1f053e24e732f72e3d8e9477f8a06721ab2ff71aa7182d5d64175`。独立提取的 `PS_EyeballPostProcess` 位于文件偏移 `330851`，68768 字节，shader SHA256 `6e21c45d05042b106da185bbf824d570043ce127510ed1a12d851281e5a75356`。证据摘要和原 MDF 参数见 [compact evidence](evidence/2026-11-17-pragmata-eyeshell.json)。反汇编中 `%290–%339` 合成四侧 Outline/Fill，`%435–%438` 与 `%498` 得到透射系数：

```
outline = max(four side outline ramps)
fill = min(four side fill ramps)
M = saturate(max(outline, fill))
T = saturate(1 - OcclusionStrength + M)^2
```

源四侧斜坡保留各自 Area/Smooth，未以统一圆形遮罩替代。配对 `VS_StaticMeshVelocity` 在偏移 `403971`、8856 字节：TEXCOORD0.xy 原样写至 INTERPOLATOR0.w / INTERPOLATOR1.x；像素 shader 读作 `%61/%54`，因此遮蔽使用 UV0。

源 `%505–%517` 判断深度差，失配直接输出 HDR0；匹配时读取/模糊背景，再计算高光和假高光，最终将合成色乘 T。它是对已渲染背景的处理，不能作为白色不透明眼球。代表的 `FakeSpecularIntensity=0`，`OcclusionStrength=.5`，`Roughness=.01`，`Specular=.5`，`NormalStrength=.2`。

## UE 实现与边界

使用原生 DefaultLit、Translucent、Surface ForwardShading。黑色 BaseColor、Opacity=`1-T` 恰好提供背景乘 T 的透明混合，连续遮蔽参数归 MI，混合模式仍归 MR。保留源 Roughness/Specular，采用 UE 透明表面高光；NormalMap 沿原 RGB 解码并按源 NormalStrength 与平法线插值后归一化。

**近似范围**：未重现 RE HDR 背景模糊、深度门控、原灯光列表/SpecularClamp、FakeSpecular、调试视图；法线归一化也不等价于源偏置。真实代表 FakeSpecular 强度为零，并不证明非零分支已支持。材质诊断明确报告这些限制。未隐藏或删除壳，也未修改底层 Eyeball 或 Hair。

## 本轮验证

- `scripts/test_eyeshell_material.py`：3 个离线测试通过，覆盖源数值、零遮蔽全透明和九用途加专属 EyeShell。
- `scripts/test_surface_materials_v3.py`：现有 8 个测试通过，含已修 Hair 数值测试。
- 独立执行原 DXIL 算术，再对照实际产品节点：8 个固定 UV + 1000 个固定随机 UV，分别取遮蔽强度 0、.5、1，共 3024 例，最大绝对误差 `1.1102230246251565e-16`。这是遮蔽算术检查，不是 GPU 浮点一致性或画面验收。
- Build14 的 `RE2UE.Materials.PragmataEyeShell.Route` 于 16:32:04 UTC 通过，零警告：检查父链/透明模式、源数值、近似诊断、缺可选法线和相邻名称不误路由。此路由测试为 NullRHI，下面另有真实 RHI 门。

正常 RHI Editor PID 82224 只用统一生成器和布局创建新 EyeShell 母图；已有六个函数、六个默认纹理只读加载，未重建其他母图。真实 `ch0000_10_mat.mdf2.51` 通过服务显式 Override 导入独立 `Extra03/EyeShellRepair/Materials`，任务 `EC0A72924C9E8575EF8C5383036E4CC5` 成功。整份 MDF 的其他输出未替换原模型材质；只将 **index 5（第六槽）EyeShell_Mat** 绑定到新 MI。六个槽的其他五个路径保持原值，尤其 index3/4 的原左右 Eyeball MI 及父链、标量、纹理逐项前后一致。

实际 Shell 为 `M_DD2SurfaceV3_EyeShell → MR_…_Translucent_OneSided → MI_EyeShell_Mat`；Roughness、Specular、NormalStrength 和 16 个 Outline/Fill 参数均核对源值。`Opacity` 不是一个常数：实际 MI 参数代入已核对公式后，UV0中心 `(0.5,0.5)` 的不透明度为 `0.0752743901`、`(1,0.5)` 为 `0.2902514694`。这是实际参数的 CPU 公式核对，不能称 GPU 像素读回；图中未接到输出的通用 `Opacity=1` 参数不代表壳仍不透明。

16:43:49.070 UTC，`RE2UE.Materials.RealCompiledInstances` 在真实 RHI 检查新 Shell 与两个旧 Eyeball 共 **3 MI / 2 MR**：两个 MR 的 shader map 均完整、可渲染并完成编译；Shell 100 个 shader，原 Eye 60 个。保存后在正常启动的新 Editor **PID 131716** 于 17:09:08.112 UTC 重新加载，来源保存 PID 82224 不同；六槽、新 Shell 的父链/参数/纹理、两个原 Eyeball 的全部记录一致。

两张真实 `context-lit.png` / `near-eye-lit.png` 已由主代理和独立代理分别查看：双眼虹膜/瞳孔可见，原不透明白壳不再遮住眼球。近图仍有俯视角，较远眼受上睑部分遮挡；结果只支持这份源模型在固定 EV0、sun3 和明确 fill5/2 下的**可见透明近似**，不证明原游戏视觉还原。睫毛、皮肤和其他未验细节不随 EyeShell 通过。正常新进程 PID131716 的首张正面补拍在尚未等待全六槽 shader 完成时显示 WorldGrid 占位材质，已原样保留并明确排除。17:18:03.258 UTC 全六槽（6 MI / 4 MR）的真实 shader 检查通过后，在独立目录重新拍摄水平正面图；主代理和独立代理均可清楚辨认双眼虹膜环与深色瞳孔，未见不透明白壳。该第三张有效图继续只证明可见近似，不证明原游戏还原。

## 旧资产更新与范围

插件必须包含新 `Content/Materials/M_DD2SurfaceV3_EyeShell.uasset`，生成器继续使用统一 layout；仅更新 C++ 或 Reload 旧资产不会自动切换旧 MI/MR。用户需要对已确认源 MDF/mesh **显式 Override 重导**，或在新目录生成并明确重绑 Shell 槽。此次验收采用独立 MDF 输出后只重绑 index5，避免整份 MDF Override 改写原眼球资产；模型保存、新进程重载均已验证。源数据仍只读，近似诊断保留。

本次支持深化已同步 R10 B06 与三游戏/DD2差距。知识规则同步到本机 `onboard-re2ue-game/references/materials.md`；个人 skill 位于仓库外，不作为项目提交内容。

提交资产依赖须保持匹配：新EyeShell直接引用UV/NormalDecode，Hair直接引用UV；本轮实际函数接口与旧二进制不同，须连同六个共享MF及全部十张匹配母图提交。理由、清单与其他视觉未解决项见[匹配资产与Hair增量](2026-11-18-material-repair-assets.md)。
