# MHW Initial07：暗色发光输入与 GPU 数值核对

2026-11-18，UE 5.8 / Win64，当前安装 build 25921695。只检查已导入的一个材质 `lambert2_Mat__P_Env_BaseSimple`；[紧凑证据](evidence/2026-11-18-mhw-unlit-screen.json)保存来源、哈希、有效参数和实际读回结果。三游戏整体边界仍见[材质验收](2026-11-17-three-game-materials.md)。

**结论：这份源纹理本来就是恒定暗灰；保存后的纹理和实际 GPU 发光输出都精确保留了源数值。** Initial07 旧 Lit 截图近黑，不能据此判定缺图或发光映射错误。本次没有修改产品、材质参数或资产，不增加能力，交付标准维持 R10；无需更新旧资产。

## 来源与着色公式

源为 `art/light/light_assets/mesh/st001_a27/st001_a27_screen_00.mesh.241111606`，指定 `_screen_00_a.mdf2.45`，Master 为 `Art/Library/Light/LightPostLibrary/LP_Assets/Material/Master/M_LP_Unlit.mmtr`。MDF 的 EmissiveMap 指向 `Art/Light/Light_Assets/IBL/IBL_st001_a27_Default.tex`；Tiling_U、Tiling_V、Emissive_Intensity 均为 1。

扫描当前 32 个 PAK 后，mesh、MDF、TEX 的胜出字节与本地逐字一致；精确 streaming TEX 路径没有命中。本地 MMTR 是旧 base 副本，因此另从当前 `patch_015` 解码到调查目录，未覆盖源文件。其 `PS_GBuffer` 位于 `0x123541`：先采样 RGB，乘 Emissive_Intensity，再进入全局曝光与 GBuffer 编码；没有 Alpha 发光通道或漏读的 MDF 亮度倍率。源平面只有四顶点、两三角形，UV0 覆盖 0..1，旧图库相机位于正面；恒定纹理也不会因 UV 变化产生画面内容。

TEX 为 2048×1024、DXGI95 unsigned BC6。独立 GDeflate/Oodle 解码的全部 **2,097,152 个像素** RGB 均严格等于 `0.003955841064453125`，无零像素，唯一 RGB 值为 1 个。来源与块数据、半精度输出 SHA256 均保存在证据中。

## 已保存 UE 资产与实际 GPU 输出

正常 Editor PID118924 检查实际 MI `/Game/RE2UE/ThreeGameAcceptance/FinalMaterials41/MHWILDS/Initial07/Materials/MI_lambert2_Mat__P_Env_BaseSimple`，及其绑定的 `T_ibl_st001_a27_default`。

| 检查 | 实测结果 |
| --- | --- |
| 保存纹理 | sRGB=false，TC_HDR；导出 Source EXR 为 float16、2048×1024；OpenEXR 3.5.2 读回全部 2,097,152 像素 RGB 精确等于独立源值 |
| 有效静态开关 | UseEmissiveMap=true，UseEmissionOnly=true，UseUV1=false |
| 有效连续参数 | EmissiveStrength=1；EmissiveColor=[1,1,1,1]；UVTilingOffset=[1,1,0,0] |
| GPU 材质发光 | DrawMaterialToRenderTarget，64×64 float16 目标；raw readback 的 bNormalize=false，全部 4,096 像素 RGB 精确等于独立源值 |

两组像素集合全部一致，数值不一致项为零。GPU 结果的 Alpha 为零，但此检查比较的是材质发光 RGB，不能用 render target 的 Alpha 推断源网格透明度。测试没有提高强度、换通道或借归一化放大暗值。

## 保留的边界与后续使用

DrawMaterialToRenderTarget 证明的是实际材质发光输出，不是场景线性截图，也不经过本次游戏场景曝光/色调映射对照。旧截图记录为 FinalColorLDR、固定 EV100=0；本次没有重拍或将旧图改判为游戏视觉通过。原游戏的运行时覆盖、全局曝光以及最终显示亮度仍未验证，其他九类材质的既有视觉问题也没有因此解除。

这一个样本无需通过产品补丁“变亮”。若需要审查场景表现，应保持源强度，另做注明曝光条件的场景对照；不能把人为提亮结果计为源语义还原。本轮可复用的核对顺序是独立源像素 → 保存纹理像素 → 有效参数 → 非归一化 GPU 输出 → 场景/游戏视觉，前一级通过不替代后一级。
