# DMC5 材质验收

Steam build 24901913 的 6,031 个 MDF2.10 共含 21,700 条材质记录，引用 793 个不同路径的主材质。保留主材质及输入顺序可区分 793 种结构，加入 shader 类型和标志可区分 979 种，再加入实际属性值可区分 5,131 种。G004 对全部记录执行原生读取与材质选择。另从角色、敌人、武器、场景和道具抽取 24 个 MDF，通过资源库 Import 生成 125 个 UE 材质实例。两次计数的对象分别是源材质记录和实际保存的材质实例。[逐模板分布、样本绑定和编译记录](evidence/2026-11-27-dmc5-materials.json)

| UE 父材质 | 源材质记录 | 涉及 MDF | 实导实例 | 原包着色器与转换范围 |
| --- | ---: | ---: | ---: | --- |
| Surface | 20,666 | 5,685 | 96 | `Env_Default` 的 BaseMetalMap 与 NormalRoughnessMap 分别提供颜色/金属及法线/粗糙度。普通表面也承接特殊模板的基本输入，包括尼禄的实际眼球。专用溶解、材质数组及自定义效果仍需逐模板实现。 |
| Unlit | 280 | 192 | 3 | 武器 `shader_03_wp01_010_0000_00_00` 的像素着色器从 AlbedoMaskMap 读取 RGB，用在表面颜色和自发光计算。UE 使用外层贴图、源色与强度，内部深度、薄膜、碳化和动态消失仍有差异。 |
| Hair | 264 | 256 | 4 | `Character_Hair` 的 BaseShiftMap 参与发色。UE 绑定 RGB 及独立遮罩，使用原生毛发着色。源高光沿发丝的偏移、边缘光和时间效果仍有差异。 |
| Decal | 191 | 145 | 4 | `Env_Decal` 的采样包含 BaseMetalMap、NormalRoughnessMap 与 AlphaTranslucentOcclusionSSSMap。UE 实例保留三张贴图并使用原生贴花父材质。游戏运行时投影和接收方混合未按像素核对。 |
| Skin | 172 | 129 | 5 | `Character_Default` 的 ATOS alpha 参与镜面反射，GBuffer 的 o3.w 编码散射配置。具备这组槽位且 SSS_Channel 大于零的源记录进入 Skin。UE 用均匀的原生皮下散射作近似，包含实际带散射的牙齿材质。 |
| Layered | 72 | 58 | 3 | `Env_MaterialBlend` 的两套 BaseMetal/NormalRoughness 与 BlendMaskMap 完整重载。两层分别选 UV0/UV1 和 XY 平铺，遮罩按 UseDissolveAlpha 在红色与 alpha 间混合，再应用 0.01–0.99 smoothstep。两层法线取 RGB，粗糙度与金属值各取相应贴图 alpha 并乘材质系数。原生图先解码法线，法线与游戏反射率输出存在近似。 |
| Eye | 48 | 30 | 3 | `Character_EyeParallax` 的 BaseHightMap 和 NormalRoughnessMap 已绑定，验证了三张独立 NPC 头部 MDF 的实际眼球。UE 保留静态底色与粗糙度。高度视差与原游戏镜片光照仍有差异。 |
| Water | 6 | 2 | 6 | `Env_WaterfallTrans2` 的 WaterBaseAlphaMap 与 WaterNormalRoughnessMap 用于静态水层。两个瀑布 MDF 的全部六个 Water 实例均已重载。源着色器叠加冰层、流动 UV 及动态状态，UE 当前保留静态水色和法线，不透明度为 1。 |
| Foliage | 1 | 1 | 1 | 白草 `sm0687_whitegrass` 的 `Env_Swing` 用 BaseAlphaMap、NormalRoughnessMap，源 Translucency 为 0.5。UE 重载得到两张实际贴图及 0.5 的透光强度。风摆与游戏散射光照仍有差异。 |

统计按 UE 实际选择的父材质归组，同一个 MDF 可以出现在多个组内。真实游戏着色器证据来自包内 MMTR.1808168797 的 DXBC 像素程序。通过 DXBC chunk 的程序类型确定阶段，再用 Windows SDK 10.0.26100 的 FXC 反汇编，将反射表中的槽位、常量位置和实际采样指令对应。证据文件列出 11 个代表程序的源路径、文件 SHA-256、程序偏移、程序 SHA-256 和纹理槽位。其余主材质的行为仅按已验证输入和现有转换规则处理。要复核任一程序，可在对应源文件的 DXBC 偏移处读取 4 字节标识，再按偏移 +24 处的小端 uint32 长度取出整个程序。先核对 SHA-256，再运行 `fxc /dumpbin /Fc output.asm program.dxbc`。

## 尼禄眼部

尼禄 `pl0000_01_head/pl0000_01.mesh` 含 10 个槽。原先眼影和外层反射遮住眼球。原包的 `Character_EyeTransparent` 前向像素程序在偏移 0x07a33a，输出 alpha 为 BaseAlphaMap.a × Transparent × (1 − Vmode_UseTransformRate × TransformRate)。`Character_EyeTransparentEX` 的对应程序在 0x09a6f3，还计算与视角有关的假高光和反射。UE 将两类覆盖层设为半透明，根据源材质恢复静态 alpha。眼球本身仍使用该模型提供的 Character_EmissiveSpreadAnim2。

在独立 G004 进程重新加载整头，10 个槽均指向已保存的 MI。外层 `m_eyeouter` 的实际不透明度为 0.09，湿润层 `m_eyewet` 为 0.04，阴影层 `m_eyeshadow` 为 1 并由底图 alpha 调制。在同一 LookDev 地图、相机和灯光下，修正后可以辨认虹膜与眼白。两个固定眼区的平均显示亮度由 22.89 / 20.15 变为 59.22 / 53.75（8 位 sRGB 加权值）。右图取自同一 build 自带的 Vergil 模式开场 `streaming/movie/vergilmodemovie/op.mov.1` 的 40.4 秒，光照、表情、发型和相机均不同，供外观比较。UE 仍缺少游戏中的视角反射、动态高光与眼周动画。

![前两张为同一机位的 UE 画面，右图为游戏内置过场](evidence/2026-11-27-dmc5-nero-eyes.jpg)

## 保存、重载与编译

- 独立运行 UE 5.8 D3D12 的 `RE2UE.Materials.RealCompiledInstances`，逐项核对已保存的 125 个 MI、62 个 MR 包及其父材质。62 个 MR 各自具有可渲染、编译完成且完整的 shader map。所有九类都在本次真实样本中出现。
- 另一起 G004 进程重新读取 125 个 MI 的实际纹理覆盖。3 个 Layered 实例的两层颜色、两层法线与遮罩均指向已保存的游戏纹理，源专用开关也已启用。`sm1596_battlefloor` 两层粗糙度系数分别重载为 1.12 与 1.40。
- 通用父材质回归 `V3CompiledRoutes`、`V3FamilyAndUV`、`V3LayerInputs` 均通过。该检查覆盖默认路径和原有层叠选项。
- 24 个代表 MDF 均按源引擎到 UE 的近似材质导入。23 个未报告缺失的基础表面输入，1 个 `em0002/em0002.mdf2` 报告两次基础输入降级，共 0 个导入失败或未运行。武器三个 Unlit 样本重载后 BaseMap 和 EmissiveMap 均指向对应的源颜色贴图。
- 在独立目标目录仅预建一个眼部 MI，手工将 Opacity 设为 0.23。关闭 Override 后导入整份 MDF，补齐十个 MI 并保留 0.23。显式开启 Override 再导入，恢复源值 0.09。更新先前导入的尼禄材质需对该模型或 MDF 开启 Override；请先保存希望保留的自定义改动。
- 非二维纹理的原包首级像素、GPU 维度和 streaming 对照另见[非二维 TEX.11 验收](dmc5-textures.md)。

## 瀑布、地面贴花和武器发光

下面三个关卡均由 G004 从原包 SCN/PFB 正常导入，在另一进程用 D3D12 重新打开。相机对准源场景中保存的实际模型与槽位，使用固定检查灯光。每次仅调整指定参数，恢复后再拍一帧。以下像素数按完整 800 × 600 图像计算，任一 8 位颜色通道变化大于 4 即计入。[所有者、源文件哈希、相机、开关数值及截图哈希](evidence/2026-11-27-dmc5-material-scenes.json)

- **瀑布。** 第 16 地点的 `l16_01_start_propslarge.scn` 引用两种瀑布 MESH。场景中共有 48 个 Water 槽，多处与冰柱及相邻模型重叠。在完整道具关卡内把 Water 槽的 Opacity 从源值 1 切换为 0，图中机位有 103,626 个像素变化；重复开启和重复关闭均为 0，第二轮开关差仍为 103,626。单独显示同一源组件和检查衬底时为 234,395 个像素。源水色图本身较暗，UE 保留静态水层；冻结混合、流速、波纹和关卡脚本未还原。
- **贴花。** 第 5 地点的 `l05_12_floor.scn` 直接拥有地面网格。将原网格 `MI_m02_pavement05_mat` 的 Opacity 从 1 调为 0，照明画面中 9,333 个像素变化，接收面基础色中 6,271 个像素变化，启用复拍差异均为 0。地砖仍可见，变化集中在网格线和划痕。另用相同 MI 在实际地面上放置一个临时 UE 原生投影器，以同样方式切换，4,712 个照明像素发生变化，复拍差异为 0。该投影器只用于单独验证 UE 投射路径。
- **武器发光。** `shl01_010_orbgatling.pfb` 直接拥有弹体 `shl01_010_00.mesh`。源组件默认不可见；检查时临时启用显示，再对 `MI_m000` 的 EmissiveStrength 切换 70 与 0。图示机位 269,556 个像素变化，恢复源强度后复拍差异为 0；关闭后仍可见暗红色底图。这里验证激活后的静态表现，游戏中的发射时机、内部深度和消散由专用逻辑控制。

![固定机位下的水层、源地面贴花、UE 投影和武器发光对照](evidence/2026-11-27-dmc5-water-decal-emission.jpg)
