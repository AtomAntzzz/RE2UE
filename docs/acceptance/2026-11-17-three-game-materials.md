# 三游戏 MDF 材质映射与验收边界

2026-11-17。本报告对应 B06；区分源元数据可读、原生材质近似、实际着色器完整、可见画面及游戏对照，不把已有九张母材质图当成三游戏的所有着色用途已还原。交付总范围仍按[新游戏标准](../re-engine-games/delivery-standard.md)。

## 全量源盘点

[Master 与全部纹理槽盘点](evidence/2026-11-17-material-master-inventory.json)来自三个 `natives/stm` 主文件集合，不含 streaming 伴随缓冲。独立 MDF 读取使用文件真实 100/104/108 字节记录布局，属性的 float 数量为低 16 位，高 16 位是标志；MHW 四个带标志的真实文件未被误读成超大数量。

| 游戏 | MDF 文件 | 材质记录 | Master 路径 | 不同纹理槽名 |
| --- | ---: | ---: | ---: | ---: |
| MHW | 9,863 | 21,078 | 467 | 206 |
| Onimusha WOTS | 6,279 | 19,640 | 543 | 367 |
| PRAGMATA | 13,032 | 53,427 | 229 | 227 |

独立盘点 29,174 文件无解析错误；这是元数据盘点，不是 94,145 个材质的全部槽都已接入图或渲染通过。盘点保留每个 Master 的槽名和频次，并给出真实来源。未明确映射的动态、分层、特殊用途仍保留在源数据中。

## 已有证据的通道与原生映射

沿用 `M_` 母图→`MR_` 静态开关/混合模式/双面/裁剪阈值→`MI_` 实际纹理与连续参数。旧 `DD2SurfaceV3` 名字是现有资产标识，不能据此忽略三游戏的实际 Master 和槽。

| 实际输入 | 已实现行为 | 仍需区分的边界 |
| --- | --- | --- |
| ALBD、NRRO/NRRC、ATOS | 基色、反向介电金属度、AG 法线、R 粗糙度；ATOS 的 R 透明、G 透射、B 遮蔽 | BaseAlphaMap 存在时优先使用其透明度；PRAG Use_STOC 不把 R 误作透明 |
| MHW 皮肤 ATOS + SSSProfile=1 | Alpha 散射遮罩、SSSParam 强度，原生皮肤母图 | 游戏散射轮廓和角色自定义/烘焙不复现 |
| Onimusha 皮肤 | 槽与 Master 同时符合时选择皮肤，保留 SSSScale | 专有 SSSTranslucentCavityDetailMaskMap/SSSChannel 和距离散射仍未还原 |
| PRAG LYMO | A 遮蔽、R/G 额外层；有独立 BaseAlphaMap 时 B 混合基础层；无独立底图时基础层直接作底色 | DirtWear、磨损、亮度/高度混合和复杂 UV 仍未还原 |
| 三游戏 NRRT 植被 | AG 法线、R 粗糙度、B 透射；保留 TranslucentParam/TranslucentScale/TLS_Intensity 的原生强度近似 | 明确识别 MHW 的真实拼写 Tranlucent；仅 SpeedTree 名字不能把无透射树皮判为植被 |
| MHW/Onimusha UseMSDF=1 | MSDFMap/AlphaMap 的 RGB 中位数用于静态 0.5 裁剪 | 不按贴图文件名猜；游戏导数过滤与 AlphaAdjust 不复现；源 UseMSDF=0 保持单通道分支 |
| 头发 | 实际 HairFlowMap 与 Master 选择原生 Hair | 源方向流、高光响应、动态效果未还原 |
| 眼睛 | MHW Base_eye、Onimusha 带 UseEyeRefraction 的真实眼球变体及 PRAG EyeballShader_Master 使用原生 clear-coat 近似；PRAG 静态虹膜/巩膜公式已接入，新增静态映射已实导/当前SM6通过，画面待验 | PRAG UV0 虹膜和 UV1 三层血丝已有源 shader 证据；LensDepth、角膜/瞳孔/视差不冒称还原 |
| MHW Base_Detail、鬼 V_Env_Base_Detail2Layer / V_Env_GB_Detail3Layer | 已接 RGBA DetailMask、ALBD 颜色/介电、NRRH 的 R 粗糙度/B 高度/G+A 特殊法线、独立颜色/缩放/旋转开关；新增静态映射已实导/当前SM6通过，画面待验 | 精确限定已反汇编的 Master，不按名字近似扩大到全部 Detail 变体；混合法线、逐层 overlay/前层高度、ground blend 仍是近似或未实现 |
| 水 | 三游戏已观察 Master 与具体槽/颜色参数选择 Water；MHW VFX_River_Standard 用 ColorParam | 常量水色近似；流、泡沫、深度和涟漪未复现；不能仅因 VFX 前缀归 Unlit |
| Decal / Unlit | 已观察贴花 Master 与 EmissiveMap 分支进入对应母图；VFX_Default_Simple、鬼 M_LP_Emissive 保留实际强度别名并只输出自发光，新增静态映射已实导/当前SM6通过，画面待验 | 源体积贴花、粒子加法/扭曲等游戏渲染行为不等同于原生表面；曝光/Detonemap 补偿未复现 |

LYMO/NRRT 的通道依据来自 RE-Mesh-Editor 提交 `622daa75b41ec622c3444ecb44ef31a651692687` 的 `blender_re_mesh_mdf.py` 与 `blender_nodes_re_mdf.py`。无独立底图的首层语义由其 `dynamicColorMixLayerNodeGroup.addMixLayer` 明确直接采用首层输出。ATOS/STM8 MSDF 另对照 fmt_RE_MESH-onimusha-wots 提交 `4c003f66486ddf5e774a5c01a3ff7d865985702f` 的独立预览语义；使用观察到的布局与数学事实，未复制其无许可实现。MSDF 参考本身也明确限定为静态近似。

新增 LYMO/MSDF 静态开关默认关闭，未启用的开关不加入旧 MR 身份，避免只因升级图就改变已有 DD2 MR 名字。缺失额外输入时关闭完整效果；缺 MSDF 遮罩同时关闭中位数与透明分支，不让默认白图假装来源有效。

## 新增源着色器数学证据

本轮只读提取实际 MMTR 中的 DXIL 容器，以本机 Windows SDK `dxc -dumpbin` 查看 `PS_GBuffer`；MDF 属性物理偏移与 shader 反射常量表关联，纹理描述符按源 MDF 顺序核对。没有把 Master 名字当作通道证据，也未复制第三方无许可代码。[源文件/像素着色器 SHA-256、精确偏移与数值结果](evidence/2026-11-17-material-source-shader-math.json)留在仓库，游戏 shader 原始字节不入库。

- MHW `Base_Detail` 与鬼上述 Detail2/3 的 NRRH 法线不同于普通 AG XY：令 `p=(2G-1)*abs(2G-1)`、`q=(2A-1)*abs(2A-1)`，`x=(p+q)/2`、`y=(p-q)/2`、`z=1-abs(x)-abs(y)`，再归一化。MHW `Base_simple` 的实际 NRRO 也已从其独立 PS_GBuffer 确认同一编码。直接执行四组源 DXIL 指令，并数值执行产品 `build_normal_decode` 表达式图，各 1,006 组边界/固定随机输入，最大绝对误差 `2.23e-16`。这是双精度离线数学核对，不是 GPU 像素误差声明。Base_simple 的开关和独立 `UseAOSecondaryUV` 修正已在 fullbuild7 后通过 `ObservedShaderProfiles`；其他 Master 不按相似名字扩大解码范围。
- ALBD 颜色为 `(2*tint*sqrt(sample))²`，高度阈值为带零宽度特例的饱和三次 smoothstep。鬼 Detail2 的源指令与实现公式另外核对 1,006 组，最大误差 `1.12e-16`。鬼缩放以 UV 中心为原点，MHW 使用原点缩放和可选源 ScaleOffset。产品仍用 UE 重定向法线混合近似源的多层合成，保留具体告警。
- PRAG `EyeballShader_Master` 的顶点/像素接口共同证明 UV0 用于虹膜、UV1 用于巩膜。静态图实现虹膜半径/旋转/纹理区间、RGB 三层血丝的独立旋转/强度、红润度和正弦虹膜边缘；视线依赖的晶状体形变、焦散、瞳孔动画及多层角膜法线仍未实现。此部分已通过实际材质构建与当前SM6编译；仍无 UE 像素数值/游戏画面对照通过声明。
- PRAG 实际敌人 `ch5800_00_RedWeak_NoStamp` 引用的 `systems/materialShader/effect/VFX_Default_Simple` 再次独立核对：`EmissiveIntensity=300`、`use_Detonemap=0`，源自发光为贴图 RGB 乘强度，漫反射输出为零。鬼灯具 `M_LP_Emissive` 真实样本强度为零，黑色是该样本的源值，不以此误判贴图未加载。MHW 原清单中的 `M_LP_Unlit` 同样经真实 MMTR 确认是纯自发光，保留 `Tiling_U/V`，修正原图额外加白底的问题。

以上新增代码在 `full-build-5` 完整构建通过，`ObservedShaderProfiles` 单项与独立新增 9 个真实 MDF 样本在同轮通过。生成器第一次实际执行暴露 UE API 的 Power 输入短名差异：C++ 属性叫 `Exponent`，但 MaterialEditingLibrary 经 `UMaterialGraphNode::GetShortenPinName` 要求 `Exp`；按 UE5.8 源码修正后完整重跑成功，不能将失败前保存的部分图当完整成功。

## 九类样本选择与实际导入边界

原清单 32 项不变；另加 9 项：MHW Detail 一项、鬼 Detail2/3 两项、PRAG 左右眼两项、鬼灯具/坐标轴两项、PRAG 坐标轴/实际敌人自发光两项。合计 41 个 MDF 材质槽声明，三游戏各覆盖普通表面、分层、植被、皮肤、头发、眼睛、水、贴花、自发光九类。[逐槽 MDF、Master、真实网格与预期家族](evidence/2026-11-17-material-source-selection.json)保留两批来源。MHW/鬼/PRAG 分别为 12/15/14 个槽；这是已选源样本数量，不是已渲染成功数量。

每项候选模型按实际文件头读取材质名并逐槽匹配。原 32 项的 `surface-final-import-selection.json` 和新增 9 项的 `surface-extra-import-selection.json` 分开保留于验收工作目录。叶片使用真实 `.stmesh` 入口，不能用同名普通 mesh 代替；鬼 `sm11_0051_00` 的 `_b.mdf2` 是雪变体，不能让自动发现的 `_a` 替代其验证。贴花要直接导入指定 MDF 并用 DecalActor 验证投射，普通网格槽存在不构成贴花通过。PRAG 左右眼共享模型，可一次导入但必须分别检查两个 MI。

## 当前执行证据

- `RE2UE.MultiGame.SurfaceProfiles`：07:29:54 UTC 原 32 项与 07:31:55 UTC 额外 9 项均通过家族、参数和额外槽断言。此前22/27项通过是历史子集，不与本次重复相加。`ObservedShaderProfiles`、`ObservedFoliageProfiles`、`RouteIdentity`、`V3LayerInputs` 同轮通过。
- 九类母图在 `surface-generator-final-4.log` 所记完整运行中生成并保存成功，即时编译错误全部为 false。最终节点数：Surface107、Layered458、Foliage79、Skin109、Hair72、Eye289、Water85、Decal70、Unlit44。即时图检查仍不代替实际导入 MR 的完整 RHI 编译。
- 主验收已导入 19 个表面代表、81 个材质槽、45 个 MR，并检查 MI→MR→母图继承。已有 SM6 资源统计、零错误和可见 Unlit 内容不能单独证明全部质量档完成或游戏画面一致。
- 新 `RE2UE.Materials.RealCompiledInstances` 接收实际导入快照，针对当前 SM6/实际质量的 MI 与 MR 调用 CacheShaders、FinishAllCompilation，再断言完成、可渲染、非零 shader 和真实 MI 资源归属。它检查真实 MR 实例，不用只编译母图代替；未请求的其他质量档不算当前验收。09:52:29 UTC 在用户 Editor PID104140 实际通过：41个 MI /40个 MR，各 MR 的资源均归属自身，shader map 完整、可渲染且编译完成，每份24–124个 shader。报告的平台值49、质量值4为本次实际资源记录，不扩大成所有质量档均已单独编译。[实际 shader 证据](evidence/2026-11-17-material-shaders-41.json)。
- `MaterialResourceAssociation`、`MaterialResourceBoundary`、`MaterialResourceVersions`、`SiblingMaterialAmbiguity` 在04:07 UTC全部通过。曾失败的合成 MDF fixture 已按真实 MDF51 首纹理表顺序修正，原行为断言保留，未放宽产品边界。

最终39组/41槽的指定MDF独立实导和明确绑定现已完成（MHW12槽、鬼15槽、PRAG14槽），全部主要输入必须是实际源纹理。[原生快照](evidence/2026-11-17-material-native-41.json)包含36个原模型组与3个独立贴花材质组。最后一次SaveLoadedAsset触发Slate回调重入，产生一条完全相同的Extra08重复记录；保留失败checkpoint后修正重入保护，再逐一检查全部41个MI/源文件/参数/模型槽，仅移除一致重复行，未跳过失败或缺组。[重核记录](evidence/2026-11-17-material-reconciled-41.json)独立保留此过程。贴花材料已构建不等于DecalActor投射通过，九用途可见画面和独立重载仍待验。

## 尚未闭合与更新方式

最终41槽实导 runner 的第一组最初在独立 MDF 入口停止：既有 `REAssetBuilder` 明确拒绝 standalone MDF。不能仅因 Prepare/Targets 已能处理材料就假设 Import 可用。后续代码已复用现有纹理→MR→MI 构建路径开放非空 MDF，并保留空 MDF 的明确拒绝；MDF 作为多输出检查全部保存项，缺前一个 MI 时不会因末个 MI 存在而跳过。独立材料没有 mesh 布局，保留其源 UV0/UV1 引用；有真实 mesh 时仍按实际 UV 数检查。fullbuild7 后 `Import.StandaloneMDF` 通过，第一组实际模型、独立 MDF 与纹理绑定也已完成。`Operations.StandaloneMDFUV` 首跑因夹具用了未支持的游戏标识 `MDFUV` 而失败；现已保留独立库 Id 并把游戏改为夹具实际 MDF40 所属的 `DD2`，fullbuild9 后已于 09:39:24 UTC 在用户 Editor PID104140 通过，原断言保持。[独立 MDF 专项](2026-11-17-standalone-mdf.md)记录两项回归与具体边界。

完整39份选定MDF共158条材质记录、566个独立纹理引用（560 TEX、6 RTEX运行时目标）。补提前缺30个MHW普通TEX，其中16个是41个被测槽的实际主要输入；主流程实际PAK测试补入58个主/streaming文件后，当前准确版本的普通TEX未缺文件。离线盘点最初将6个RTEX误套TEX版本而误报缺失，已按真实扩展名和库声明改正，6个 `.rtex.6` 均存在，且不是被测主要输入。

5个MHW null纹理各同时有143221013和241106027，保留版本歧义，其中NRRO/ATOS/nullwhite分别影响一个主要被测输入。runner已经改为绑定前检查实际纹理参数和AssetImportData的源文件存在，缺输入后的常量/平法线不能计入本轮完整验收。精确补提与歧义列表保存在验收工作目录 `surface-final-missing-textures.json`；补提源哈希记录为 `pak-actual/surface-source-supplement.json`。

第二组真实执行因此停在 `it5610_0000_M1` 的 `PackedMap` 缺失，未跳过断言。随后独立扫描当前 Steam 的全部32个PAK，五种 null 的 `.241106027` 各出现一次、`.143221013` 均未出现，且当前版本源文件逐字节匹配 PAK 解包结果。[PAK 归属与独立 Oodle 像素证据](evidence/2026-11-17-mhw-null-current-build.json)记录两个磁盘版本及全部档案信息。当前 NRRO、ATOS、white、gray、black 的唯一 RGBA8 像素分别为 `(128,127,255,127)`、`(255,0,255,255)`、`(255,255,255,255)`、`(129,128,129,255)`、`(0,0,0,255)`；旧 NRRO 红通道与旧 gray 绿通道分别相差1，不能将两个版本声称完全等价。已按该明确的 PAK 来源安装独立验收库 `MHWILDS_PakVerifiedNulls`，只删除五个已证实不在当前包中的历史目录项，原包不改；第二组重导后已检查实际 PackedMap 源为 `.241106027`，真实序列继续执行。混合历史库与原文件保留，产品解析器继续拒绝歧义，不以取最大版本或常量代替来源。

多通道 Detail 的高级混合、三平面与顶层混合、PRAG 专用眼球的视线/光学部分、MSDF 游戏过滤、角色湿润/泥血/自定义、动态风/水/毛发/VFX 等仍有未复现语义。全部 Master/槽可盘点不等于这些效果已交付。真实 Lit 场景需要固定曝光并做可见结果检查；独立进程重载及与游戏对照须另附证据。

已有 UE 资产不会自动重导。先更新母图，再对明确目标执行 Override，保留用户其他资产；更新后的 MI 继承新 MR，并再次检查当前 RHI 的实际 shader map 与纹理槽。外部文件缺失、歧义或未支持输入继续明确报告，不扫描其他版本偷偷替代。

## R10 增量：PRAGMATA 眼壳透明近似

一个真实 `EyeshellShader_Master` 已从普通不透明表面改为源UV0遮蔽驱动的专属透明母图。源shader与实际图3024例、指定MDF服务实导/仅index5绑定、原两眼球保留、3MI/2MR真实RHI、三张有效可见近似截图及PID82224→131716独立重载通过。新增的是眼睛用途内专属父图，九用途不变；原41槽报告保留原快照，不冒称41槽再次全面验收。未还原HDR模糊/深度门控/源高光等，旧MDF/mesh需显式Override或重绑。详见[EyeShell验收](2026-11-17-pragmata-eyeshell.md)。

共享Hair的源alpha4000例、三张compiled图与六MF/十母图的匹配资产提交范围，另见[Hair修复与资产依赖](2026-11-18-material-repair-assets.md)。毛领不作为头发验收，其他既有视觉问题继续保留。

## MHW Initial07 暗色发光复核（无能力变更）

[独立源、保存纹理与 GPU 数值核对](2026-11-18-mhw-unlit-screen.md)确认该样本全部 2,097,152 个源/保存纹理像素，以及实际材质输出的 4,096 个 GPU 像素，RGB 均精确为 `0.003955841064453125`；有效发光强度为 1。旧近黑截图不证明缺图或映射错误。GPU 验证使用非归一化 float16 render target，不是场景曝光或游戏视觉对照；未修改产品或提亮参数，R10 及其他视觉边界保持不变。
