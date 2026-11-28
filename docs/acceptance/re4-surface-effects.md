# RE4 表面材质的实际效果与开关对照

从 Steam PC build 22377325 的正式库读取源模型、MDF2.32 和 TEX 后，在 G004 的 UE 5.8 D3D12 编辑器中复查 6 类实际材质。原有九类图仍保留。本次复制插件 ExampleLookDev 关卡到 `/Game/RE4Acceptance/Materials/SurfaceEffects/L_RE4SurfaceEffects`，保存源模型及检查相机。每对图使用相同的几何、相机、光源、曝光和背景。左侧使用已保存的真实材质实例，右侧在临时实例中修改表中列出的单项输入。

| 类型及真实材质槽 | 画面对照 |
| --- | --- |
| Unlit · `systems/effect/vfx_default_axis.mesh` 的 `lambert1` | 源 MDF 指向 `VFX_Default_Simple.mmtr`，彩色轴纹理实际接在 EmissiveMap。源发光强度 1，变为 0 后三根轴的色彩消失，灰底上仍可辨黑色轮廓。[三轴](evidence/2026-11-28-re4-surface-effects/axis.jpg) |
| Layered · `sm82_532_00` 的 `sm30_526_A_Mat__Env_3Layer_Common_Dirt` | 该槽使用 Env_2Layer_Dirt、红色底漆、第二套木材纹理及实际 LYMO 遮罩。LayerBlend 从 1 变为 0 后可见的浅色木纹和斑驳部分消失。只取本槽的 296 个三角形。[木板](evidence/2026-11-28-re4-surface-effects/layered.jpg) |
| Skin · `cha008_00` 的 `Skin_Mat` | 在该槽的实际手指上复查指甲、肤色和皮纹。将材质使用的体表色图替换为白色后肤色消失，指节的几何和法线细节仍在。本源的 SSS_Channel 为 3，Translucency 为 0。本对照只证明肤色贴图的作用。[手指](evidence/2026-11-28-re4-surface-effects/skin.jpg) |
| Eye · `cha000_11` 的 `Eye_inside_mat` | 取内眼球的真实连通几何，源眼纹及虹膜在两图中均保留。将 EyeCoatRoughness 从 0.2 调到 1 后，覆盖虹膜的集中高光消失。该图隔离了内眼球，完整眼部的透明外层另验。[虹膜与高光](evidence/2026-11-28-re4-surface-effects/eye.jpg) |
| Water · `sm01_518_01` 的 `sm01_518_A_Mat` | Lake_Water 的真实表面为褐色，斜上方取景能看清覆盖范围。将 Opacity 从 1 调为 0，后方两根条形参照完全露出。图中未验证水深着色、波浪、泡沫或实时折射。[水面](evidence/2026-11-28-re4-surface-effects/water.jpg) |
| Decal · `st55_103_01` 的 `debris_Decal` | 按该槽最大连通部分的实际地面法向取景。源网格中该部分为窄长贴花，开启时可见暗色线条，将 Opacity 从 1 调为 0 后消失。[真实网格贴花](evidence/2026-11-28-re4-surface-effects/decal.jpg) |

隔离几何来自源模型第一级 LOD 的材质 ID，保留三角形、UV、法线和原材质引用。检查手指、眼球及贴花时使用该槽的连通部分，避免邻槽遮挡。在 720×720 原始帧上，以像素 RGB 绝对差的亮度分量至少 8/255 计数，上述六项依次有 12,768、96,907、108,204、63,002、277,015 和 4,858 个变化像素。图中同时检查了变化发生的具体部位。逐项父链、相机、源和对照图摘要见[检查数据](evidence/2026-11-28-re4-surface-effects/samples.json)。本机完整 D3D12 原始帧位于 `F:/Reverse/REEngine/RE4/22377325/surface-effects`。

## 透明外层的来源

初查中，真实头部的角膜与眼部阴影两个材质槽都走 Opaque 路线。隔离内眼球能看到虹膜，完整头部却有两层不透明材质遮住它。

独立读取正式库所有指向相关母材质的 MDF 条目。361 条 `Character_ReflectiveTransparent` 分布于 241 个文件，均有 shaderType 14、Alpha、FakeGlassMap 和 FakeSphereMap。224 条 `Character_AO` 分布于 220 个文件，均有 shaderType 14、Alpha 和 BaseAlphaMap。前者源 Alpha 范围为 0 至 1，后者为 0.3 至 1。RE4 的这两类已改用 UE 半透明路线，保留实际 Alpha。AO 槽继续使用 BaseAlphaMap 的 alpha 通道。对假玻璃、球形反射和油膜混合提示近似，尚未做游戏端逐像素对照。

## 木板拥有者的三个槽

对同一个保存的 `SM_sm82_532_00`，在新 D3D12 进程中先用源材质拍摄原模型，再依次把一个槽临时标为紫色，逐张确认实际覆盖位置。模型第一级 LOD 有 5,648 个三角形，三个 section 分别使用槽 0、1 和 2。槽 0 为底座与支架，槽 1 为中央竖板，槽 2 为外框和横档。旧画面灰棋盘覆盖的区域正好是槽 1。新进程加载同一个已保存模型后，中央竖板直接显示掉漆木纹，材质实例仍使用源 BaseMap、LayerBaseMap 和 LayerMaskMap。此前灰棋盘出现时的具体原因未复现；本次未改动木板材质路由。[原模型及逐槽标色](evidence/2026-11-28-re4-surface-effects/layer-owner-slots.jpg)

## 实际着色器与独立重载

从本 build 的两个 MMTR 中提取 DXIL，并反汇编实际名为 PS_Forward 的像素着色器。Character_AO 在文件偏移 `0xf101a` 将 BaseAlphaMap 的 A 与常量 Alpha 相乘，直接写入输出 alpha。Character_ReflectiveTransparent 在 `0x15dae7` 的基础项为 ATOC 红通道乘以 Alpha。输出还包含按视角采样的 FakeSphereMap 亮度乘以 FakeSphere_DisTransparent，并有假玻璃和眼神光的条件项。该角膜的 Alpha 为 0.25，FakeSphere_Intensity 为 2.5，FakeSphere_DisTransparent 为 0.3。此轮实现与源基础项一致，未重建这些取景相关的附加项。[源文件和着色器摘要](evidence/2026-11-28-re4-surface-effects/source-shaders.json)

2854 模块通过正式服务将同一头部重新导入新目录。独立进程从磁盘打开新网格、三条眼部材质路线及新实例，角膜为半透明、Opacity 0.25；AO 为半透明、Opacity 1 且启用源贴图 alpha；内眼球保留原来的 Eye / Masked 路线。源角色全部槽都启用。旧路线将眼窝遮黑；新路线可以看见眼球边缘，整眼仍比独立虹膜图偏灰，材质与游戏实机的反射外观尚未对齐。右侧去壳对照只用于显示差异。导入 PID 67452，重新加载和取景 PID 66276。[完整头部的旧新路线](evidence/2026-11-28-re4-surface-effects/eyeowner.jpg) · [完整眼部与零外层透明度](evidence/2026-11-28-re4-surface-effects/eyeshells.jpg)

在独立调查的 122 个 Skin 条目中，有 41 个源 Translucency 大于零。另取 `ch0100_00.mesh` 的实际 `Hand` 槽，其材质在独立进程中读回 SubsurfaceStrength 为 0.07。同一机位关闭散射强度，实际照明图在手部的变化很轻，亮度差至少 8/255 的像素为 448 个。该项验证此实例的 UE 材质响应，未复现 RE 引擎的散射配置。[正强度的皮肤槽](evidence/2026-11-28-re4-surface-effects/skinpositive.jpg)

贴花另使用同一 `MI_debris_Decal` 作为 UE DecalActor 的材质，投射到中性色承接面。开关投射器后，道具贴花纹样与边缘消失，亮度差至少 8/255 的像素为 94,514 个。此项与源模型上窄条几何的实拍分别记录。[投射器对照](evidence/2026-11-28-re4-surface-effects/decalprojection.jpg)

已有 UE 资产需以更新后的插件重新 Validate，并在确认目标后开启 Override 重导对应模型或 MDF，才能刷新原有路线。旧资产照片及原画廊未被替换。复验细小部位时按真实材质 ID 取局部几何，并缩短场景捕获的近裁剪距离；本次眼球半径约 1.5 厘米，默认近裁剪会切掉检查部位。本项区分了源字段、原生绑定、截图效果与仍未验证的游戏效果。

另启 PID 58092 保持完整头部几何，分别将角膜、AO 的 Opacity 单独置零。只留 AO 时虹膜可辨，只留角膜时仍发灰；差异来自当前角膜反射近似。这个结果与源着色器中缺少的取景相关反射项一并记录。四图裁切自同一相机、相同像素区域。[逐层开关对照](evidence/2026-11-28-re4-surface-effects/eyes-shell-by-shell.jpg)
