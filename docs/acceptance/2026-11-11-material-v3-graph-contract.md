# DD2 V3 材质图输入约定

日期：2026-11-11。生成入口：`scripts/create_surface_materials_v3.py`。这是源数据驱动的 UE 原生表达，不代表 RE 游戏着色器完整还原。该生成入口不重建旧 V1/V2，新增 `/RE2UE/Materials/M_DD2SurfaceV3` 及 `_Layered`、`_Foliage`、`_Skin`、`_Hair`、`_Eye`、`_Water`、`_Decal`、`_Unlit`。旧 V2 的不可达节点另在验收中清理，根输出连接保持不变，详见同日 MR 验收报告。

## 生成与证据

在 UE 5.8 Python 中运行：

```python
import runpy
runpy.run_path(r'<RE2UE plugin>/scripts/create_surface_materials_v3.py', run_name='__main__')
```

输出在脚本所属插件的 `Saved/Acceptance/materials-v3-2026-11-11/authoring/`。`materials.json` 按实际创建的每个父材质列出所有参数的名称、类型、默认值、Group，以及 `static_switches`、输出连接、局限。每个 Material/Function 各有 AGL 原始图导出，Material 有即时编译错误快照。即时快照不等于所有 shader 编译已完成；运行、最终编译、效果验收由主流程另外执行。

## 分工与复用

| 资产 | 实际内容 |
| --- | --- |
| MF_DD2V3_UV | UV × XY tiling + ZW offset；Vector4 显式传入 Alpha |
| MF_DD2V3_NormalDecode | RGB signed / AG derive-Z / RG derive-Z 三个输出；不翻转绿通道 |
| MF_DD2V3_NormalBlend | 重定向法线混合 RNM；平坦法线保持原法线，结果归一化 |
| MF_DD2V3_Detail | Texture2D 对象输入，RG 细节法线、mask 权重、RNM；粗糙度有明示近似 |
| MF_DD2V3_Recolor | 两个线性 RGB 区域遮罩、七色；剩余区域 Color0，重叠权重归一化 |
| MF_DD2V3_Layer | 两组 Material Attributes 按连续权重混合；父图归一化混合法线 |

Texture 参数使用 TextureObjectParameter；TextureSample 使用与源用途一致的 Color/LinearColor 类型。函数只声明输入输出，不藏实例参数。父图按 UV、Base、Mask、Emission、Normal and PBR 及各适用功能分区，参数有 Group，分区有说明注释。Lerp 仅用于 AOIntensity、细节粗糙度、颜色渐变及真实层混合。

Surface 有 Detail、Recolor、Color Variation。Skin 有 Detail、Recolor、原生 Subsurface。Layered 有第二层属性混合。Foliage 有原生 Two Sided Foliage 和透光遮罩。Hair 使用原生 Hair、世界空间 mesh tangent 与 UV.V 发根/发梢渐变。Eye 使用原生 Clear Coat 与虹膜颜色近似；隐藏 ClearCoat 根通过 Material Attributes 接入。Water 有可选原生深度颜色/岸边透明渐变和 UV 时间流动；两块默认关闭。Decal 是 Deferred Decal 域。Unlit 只接颜色/发光/透明输出，不创建法线解码、AO 或金属度控制。

## 旧参数迁移

下列旧 Scalar 改为同名 StaticSwitchParameter，仅在实际使用的家族创建：

`UseBaseMap`, `NormalPacking`, `NormalRG`, `UseNormalMap`, `UsePackedRoughness`, `UseBaseOpacity`, `UsePackedOpacity`, `UseMaskOpacity`, `UseMaskAO`, `UsePackedAO`, `UseEmissiveMap`, `UseUV1`, `UseBaseUV1`, `UseAOUV1`, `UseMaskTranslucency`, `UsePackedTranslucency`。

- `MetallicFromBase=0/1/2` 改为 `UseMetallicMap=false/true/true` 与 `InvertMetallic=false/true/false`；原来的 Metallic 缩放仍生效。
- `MaskOpacityChannel` 改为 `MaskOpacityAlpha`：false=R、true=A。
- `MaskAOChannel` 改为 `MaskAORed`：false=B、true=R。
- `MaskTranslucencyChannel` 改为 `MaskTranslucencyAlpha`：false=G、true=A。
- NormalRG 与 NormalPacking 的合法组合由路由决定，不能开放任意组合。NormalPacking 同时选 packed roughness 的 A/R。
- 仍适用的连续 Scalar/Vector 保留原名。AO 使用独立通道约定：`UseAOUV1=false/true` 选择 UV0/UV1，`UVTilingOffset` 决定变换。Hair 的源 Color_Base 由 HairRootColor 承载，不再重复乘 BaseColor。

## 新输入

| 功能 | 类型和参数 | 使用约定 |
| --- | --- | --- |
| Detail | Texture: `DetailMap`, `DetailMaskMap`; Bool: `UseDetail`, `UseDetailUV1`, `UseDetailMask`, `UseDetailMaskUV1`; Vector: `DetailUVTilingOffset`, `DetailMaskUVTilingOffset`; Scalar: `DetailNormalStrength`, `DetailRoughnessStrength` | Detail RG=XY，MaskMap.R 乘权重；两个 UV 各自选择。未确认的旋转单位不映射 |
| Recolor | Texture: `RecolorMaskMap`, `RecolorMaskMap2`; Bool: `UseRecolor`; Vector: `RecolorColor0`…`RecolorColor6` | 双 RGB 区域；剩余 Color0；函数输出再乘一次全局 BaseColor，不重复乘原颜色纹理。导入器要求完整输入，不能缺第二图仍假装完整染色。未明确的 Roughness0…6 不映射 |
| Color Variation | Texture: `VariationBaseMap`, `VariationMaskMap`; Bool: `UseColorVariation` | 局部 mask.R 将原色混合到第二张颜色图，使用 base UV。世界遮罩与 HSBC 未实现 |
| Layer | Texture: `LayerBaseMap`, `LayerPackedMap`, `LayerMaskMap`; Bool: `UseLayer`, `UseLayerUV1`, `UseLayerMaskUV1`, `UseLayerVertexColor`; Vector: `LayerBaseColor`, `LayerUVTilingOffset`, `LayerMaskUVTilingOffset`; Scalar: `LayerRoughness`, `LayerBlend` | 第二层 AG 法线、R roughness，base alpha dielectric；LayerMask.R **或** vertex.R 二选一。LayerBlend=1，不把 HeightBlend 当常量权重 |
| Hair | Bool: `UseHairTipUV1`; Vector: `HairRootColor`, `HairTipColor`; Scalar: `HairTipStart`, `HairTipEnd`, `HairTipOpacity` | 原生 UV.V 渐变；未确定的 Color_TipRange 不映射到起止位置。end-start 最小 0.0001，避免相同起止值除零 |
| Eye | Texture: `IrisMaskMap`; Bool: `UseIrisColor`; Vector: `IrisColor1`…`IrisColor4`; Scalar: `EyeCoatRoughness` | 当前为局部 RGB+剩余区域的四色近似；不宣称 MSK4 精确通道/角膜还原 |
| Water | Bool: `UseWaterDepth`, `UseWaterFlow`; Vector: `WaterShallowColor`, `WaterDeepColor`, `WaterFlowSpeed`; Scalar: `WaterDepthRange` | 深度范围为 UE cm；流速 RG 为 UV/sec。源单位未知时两个开关保持 false，原 Opacity 不受深度影响 |

完整新增 Bool 名单：`UseDetail`, `UseDetailUV1`, `UseDetailMask`, `UseDetailMaskUV1`, `UseRecolor`, `UseColorVariation`, `UseLayer`, `UseLayerUV1`, `UseLayerMaskUV1`, `UseLayerVertexColor`, `UseHairTipUV1`, `UseIrisColor`, `UseWaterDepth`, `UseWaterFlow`。

## 证据与限制

源结构来自已批准的 `2026-11-11-material-organization-review.md` 与 `Saved/Acceptance/material-audit-2026-11-11/` 完整 MDF 盘点。Detail RG/MaskMap.R 对照本地 `RE-Mesh-Editor/modules/mdf/blender_re_mesh_mdf.py` 1069–1129；其实现明确将粗糙度写成近似：`baseRoughness * saturate(detail.A + 0.4)`，再按强度/遮罩连续混合。本图保持这一已标注近似，不把它写成游戏公式。

染色权重、Hair UV 渐变、Eye clear coat、Water depth/flow 是明示的原生近似。动态天气、状态效果、顶面雪/世界投射、高度层混合、HairMap 未确认的打包通道与双高光、眼睛 POM/瞳孔动画/眼睑关节遮蔽、水 normal sequence/RT modifier/SDF 泡沫/折射均未声称完成。父材质 `limitations` 字段保留这些区别。

离线测试 `python scripts/test_surface_materials_v3.py` 检查实际节点构造算法的 RGB/AG/RG 选择、RNM 平坦法线恒等与单位长度、UV ZW 偏移，以及 UE StaticSwitchParameter 的 True/False 连线接口。`py_compile` 仅检查 Python 语法。离线通过不能替代 UE API 和 shader 验证。


## UE 5.8 重建时的已验证边界

本轮真实重跑发现 `DeleteAllMaterialExpressions` 和 `DeleteAllMaterialExpressionsInFunction` 遍历正在被删改的表达式数组，留下约一半旧节点；函数出现重复输入名后，按名连线可能命中旧输入，而启用功能的 shader 编译报 Missing function input。脚本改用 UE 5.8 原生 `get_material_expressions` / `get_material_function_expressions` 返回的节点快照逐个删除，清空后断言节点数为 0。重建后再次核对 AGL 实际节点数，并核对函数输入名唯一。

commandlet 进入 Python 时，已挂载插件的资产注册可能仍未完成；因此入口在创建任何资产前同步扫描一次 `/RE2UE/Materials`。此处不是逐层增加兼容处理，而是针对实际出现的“文件已存在、注册表却尚未发现”故障。

离线回归同时检查重建 Material/MF 时旧节点全部删除，以及染色启用后全局 BaseColor 恰好乘一次、未重复乘旧基础颜色。

## 2026-11-17：UE 5.8 连线使用缩短后的 pin 名

PRAG 眼球图首次实际生成在 Power 连线失败：`MaterialExpressionPower` 的 C++ 属性为 `Exponent`，但 `MaterialEditingLibrary::GetExpressionInputByName` 会先调用 `UMaterialGraphNode::GetShortenPinName`，真实连线名为 `Exp`。同一接口还将 Coordinates→UVs、TextureObject→Tex、Input→空名称转换；应查询 `get_material_expression_input_names` 或核对本机源码，不能照搬 C++ 字段名。生成器已使用 `Exp`；完整重跑九图成功，不能把 `py_compile` 或失败前保存的部分图当作 API 验收。

新增 SourceOct 数学测试保留与普通 RGB/AG/RG 解码的区别，检查源 NRRH 的坐标轴和 signed-square 非线性样本；离线执行器补齐 Abs/OneMinus，七个既有及新增数学/连线/重建用例通过。三游戏独立源 shader 数值与实际41槽映射范围见[本轮材质报告](2026-11-17-three-game-materials.md)。

## R10 EyeShell 专属父图补充

`M_DD2SurfaceV3_EyeShell` 属于眼睛用途内的背景合成薄壳近似，采用 DefaultLit / Translucent / SurfaceForwardShading。UV0四侧Outline/Fill产生 `T=saturate(1-OcclusionStrength+M)^2`，黑色BaseColor与Opacity=`1-T`保留背景；MR管理混合模式，MI保留连续源参数。实体Eyeball仍走原Eye父图，不扩为十种用途。实际验证和未还原范围见[EyeShell验收](2026-11-17-pragmata-eyeshell.md)。
