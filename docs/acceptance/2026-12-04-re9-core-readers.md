# RE9 第二阶段 · 核心读取器与依赖补提

Steam Win64 Build 23634047，插件分支 `feature/re9-requiem`，起点 `435de7c`，宿主 G004 / UE 5.8。以下数量只覆盖本机 PAK 按第一阶段优先级选出的具名资源。游戏目录以只读方式打开，84,009 个核心文件提取至 D 盘。服务层对 RE9 开放 mesh、mdf2、tex 三种条目；MPLY 通过 mesh 条目的文件头分派。

| 验收层次 | 实测集合 | 结果 |
| --- | --- | --- |
| Python 结构盘点 | 11,490 个主模型、13,513 个 MDF、48,637 个 TEX | 三组均无结构盘点失败。另有 10,369 个网格配套缓冲，单独计数。 |
| 原生读取与独立数值对照 | 174 个模型、353 个 MDF、42 个 TEX | 569 个文件。模型核对全部源 LOD，MDF 核对每条材质，TEX 核对最高分辨率的每个切片。 |
| B04 依赖发现和提取 | 24 个独立空目录，24 个起始模型 | 实际输出 660 份，563 个不同路径。与独立预期集合和 SHA-256 逐一相符。 |
| 统一 Validate | 24 个模型、22 个独立 MDF、22 个独立 TEX | 68/68 返回 Validated。22 个 TEX 无问题记录；模型和 MDF 均有材质相关提示。 |
| Import、保存重载、正常 RHI、游戏画面对照 | 0 个 RE9 资产 | 尚未执行。无需更新旧 UE 资产。 |

## MESH 与 MPLY

2,681 个 MESH 和 8,809 个 MPLY 共用路径后缀 250925211，内部版本均为 250904410。MESH 的主缓冲描述占 96 字节，外部缓冲描述占 80 字节。LOD 子网格的缓冲编号与文件内的 streaming 范围表一起定位顶点和索引。声明 6 的步长为 4 字节，存储第三套半精度 UV。RE9 的常规蒙皮记录为 8 个字节骨索引加 8 个字节权重，骨索引经调色板映射到骨架。全量主头中，1,863 个 MESH 有非空骨调色板，另有两个仅存遮挡几何的 MESH。

MPLY 的几何在主文件内按 LOD 和小簇排列。Python 复核 1,165,298 个簇、134,045,898 个簇顶点的属性长度，对每个有后继簇的记录核对结束位置。8、10、16 位量化位置结合簇中心与缩放重建。簇材质编号经名称索引反查材质槽。8,809 个 MPLY 中只有一个具有非空骨调色板，`sm11_037_00` 已列入数值样本。

数值样本包含 B04 的 24 个模型，并从全量盘点中补选 MESH 的声明、骨调色板、LOD 数、streaming 范围数、遮挡组合，以及 MPLY 的逐簇属性标记和 LOD 组合。Python 直接按声明和缓冲区解码，每个 LOD 按原顺序计算摘要；G004 从原生读取结果独立计算。对照位置、法线、切线及符号、三套 UV、颜色、骨索引与归一化权重、三角索引、材质名称顺序和每个子网格的槽号。比较覆盖 41 个 MESH 的 106 个 LOD、1,053,027 个顶点，以及 133 个 MPLY 的 204 个 LOD、9,990,778 个顶点。重复出现在不同 LOD 或子网格的顶点分别计数。

## TEX.250813143

48,629 条清单路径，加上第一阶段通过哈希确认的 8 条补充路径，共 48,637 个。26,381 个主文件、22,256 个 streaming 文件均带 TEX 头。40 字节头之后是每图像、每 mip 的 16 字节逻辑记录，随后为每记录 8 字节的存储长度与相对偏移。362,407 条 mip 记录已逐一核对逻辑连续性、物理表及文件末端。块内使用原样数据或 GDeflate。形状分布为 47,554 个 2D、14 个数组、977 个立方体、92 个体纹理。

按形状、DXGI、普通或 streaming 路径和存储布局选出 42 个样本，覆盖 DXGI 10、28、29、49、61、71、72、77、80、83、95、96、98、99。Python 使用独立 GDeflateWrapper 解压，去除行填充，按图层、立方体面或深度切片重组；压缩像素使用 Oodle 解码作参考。样本内检查 551 个压缩块及 33 个原样块。原生侧以 ReadTex 和 DecodeTexture 输出核对顶级数据块、整图和切片。共 514 个切片、15,072,547 个像素。

`chap3_nighta.tex.250813143` 是本组唯一的有符号 BC6H。其 8,388,608 个像素中有两个红色分量，Oodle 的半精度结果为 0x8000，插件为 0x0000。完整切片的原始字节摘要有 1/514 不同；这张图逐分量数值差异为 0，零值统一为正零后所有 514 个像素摘要相同。压缩块摘要全部相同。该差异与 GDeflate 和切片顺序无关。

## MDF2.51

13,513 个文件均为内部版本 1、108 字节记录，未发现 104 字节布局。首张贴图表紧接记录数组。相对材质记录起点，属性数位于 16，纹理数位于 20，flags 位于 40，属性表、纹理表、值区和 Master 路径指针分别位于 60、68、84、92。属性记录宽 24 字节，其中偏移 20 为 16 位分量数；纹理记录宽 32 字节。已有 MDF51 读取器可直接处理。

Python 全量读取 41,681 条材质、302,281 个具名纹理槽、1,426,351 个具名参数以及 2,075,629 个浮点分量。样本按母材质路径补全，353 个 MDF 覆盖全部 405 个路径；原生侧逐字段比对 1,401 条材质的名称、Master、flags、16,088 个贴图槽及引用、86,841 个参数与 131,409 个浮点分量。下方清单按原始 Master 路径统计引用它的材质记录数；同一 MDF 内的多条记录分别计数。UE 母材质的分组及通道语义留待第三阶段。

## B04 与服务层

测试使用具名 MDF 同目录索引和实际游戏版本配置，直接打开 12 个 PAK。没有安装 RE9 正式浏览库。24 个模型按固定种子抽取，覆盖 8 个 MPLY、8 个有骨架头和 8 个无骨架头的 MESH，其中 14 个模型带 streaming 网格文件。每例独立建立空目录，调用 MakePlan、AddExtractionDependencies、Extract，再在提取目录上调用 Prepare。独立预期来自原始模型槽名、可匹配 MDF 的材质和纹理引用、实际 PAK 哈希及层覆盖关系；比较整个落盘集合，可发现多提、漏提和内容不一致。

660 份输出有 564 份 TEX 来自 sub_000 系列 PAK（按各空目录重复计数）。可命名预期文件的缺失、多出、SHA-256 不符均为 0。8 个模型的同名材质在多个匹配 MDF 中定义不同，插件保留全部候选并报告歧义。另有 `lib_20_liquid_splash_023_00` 和 `lib_cube` 未匹配到 MDF，保留了模型本身。此结果只说明所测目录、具名候选和本机 PAK 的关系，未用游戏画面裁决绑定。

Validate 另有 5 次 MissingSource，均指向与模型同名的 MDF。独立对 12 个 PAK 查哈希，这 5 条精确路径的命中数为 0。除上述两个 VFX 模型，另三件是 ch0100_02_00、ch4000_10_08 和 ch0200_45_00，它们有其他命名的候选 MDF。原始路径及查询结果在 missing_exact_mdf.json。

## 复验与证据

本机证据根为 `F:/Reverse/REEngine/RE9/23634047`。批量源在 `D:/REEngine/RE9/23634047/source`，独立样本在相邻的 `oracle`，逐次空目录在 `B04`。PAK 解码和优先级依据见[第一阶段验收](2026-12-04-re9-pak.md)。各脚本和报告均保留在证据根。

| 内容 | 脚本 | 输出 |
| --- | --- | --- |
| 提取最终层核心文件 | `core_extract.py`、`pak_reference.py` | D 盘 source |
| 网格布局与逐顶点参照 | `mesh_census.py`、`mesh_oracle.py` | `mesh_census.json`、`readers.json` |
| MDF 全字段与家族 | `mdf_census.py` | `mdf_census.json`、`mdf_samples.json` |
| TEX 表、切片与有符号零 | `tex_census.py`、`tex_pixels.py`、`signed_compare.py` | `tex_census.json`、`texture-shape-oracle.json`、D 盘 signed-bc6 |
| B04 独立预期与逐文件复核 | `b04_oracle.py`、`b04_verify.py` | `dependencies.json`、`dependencies.json.output`、`b04_sha256.json` |

常规命令为 `./scripts/build.ps1 -ProjectRoot F:/UEProject/G004`。本机 UBT 在轮换用户目录中的 Trace.uba 备份时遇到写权限限制。实际使用 `build_core.ps1` 对同一 G004Editor Win64 Development 目标导出动作，再执行 `python build_actions.py`。导出进程在 UBA 初始化时返回 6，编译器、DLL/导入库链接器和目标元数据动作全部成功，G004 随后从当前插件加载新测试。命令、动作清单和输出分别见 `build_core.ps1`、G004 的 `Saved/RE9Build/actions.json`、`build-plan.log` 和 `build-actions.log`。

最终使用刚构建的 DLL 在 G004 的 UnrealEditor-Cmd 中运行 NullRHI 自动化。执行命令如下，位置为本机证据根。

```powershell
./core_tests.ps1 'RE2UE.MultiGame.Readers+RE2UE.RE9.CoreDependencies+RE2UE.Pak.+RE2UE.Formats.TextureShapes.+RE2UE.Formats.CurrentDD2Mesh+RE2UE.Mesh.MPLY.MaterialNameIndex+RE2UE.Formats.DependencyMaterialNames+RE2UE.Formats.MdfVersion+RE2UE.Formats.RGBA8.PixelsAndRows+RE2UE.Formats.RGBA8.RejectInvalidInput' acceptance
python -B b04_verify.py
python -B summarize_core.py
```

最终报告 `acceptance/index.json` 共 36 项，34 项成功、2 项带警告成功、0 项失败、0 项未运行。两项警告分别为 EOS 连接失败和 HTTP 探测超时。其中 DD2DependencySurvey 和 ExtractMissingDependencies 仅提示未配置各自的专项输入，故有 34 项实际执行检查。RE9 的 527 个 MESH/MPLY/MDF 样本使用合并清单 combined.json；另有 42 个 TEX 在 RealSources 中逐切片核对。既有回归覆盖当前 DD2 MESH、ONIMUSHA 的 MPLY 材质编号、MDF 版本拒绝、TEX 行与切片边界、实际 PAK 及失败恢复。第一次运行旧回归时 DD2 与 PRAGMATA 样本根未正确配置，两项失败；最终使用 F:/Reverse/REEngine/DD2 与 F:/Reverse/REEngine/PRAGMATA 重跑。

该批次不包含正式库 UI、导入 UE 资产、保存重载、shader、RHI 或游戏画面对照。下一阶段可按下表的 Master 数量挑选材质样本，并优先检查 B04 中材质候选有歧义的模型。本次沿用 R42 的模型、纹理、材质与依赖验收层次，未修改通用交付标准。

## 全部 Master 路径

<details>
<summary>展开 405 个 Master 路径与材质记录数</summary>

| Master 路径 | 材质记录数 |
| --- | ---: |
| `MaterialShader/Master/Env_Default.mmtr` | 19,323 |
| `MaterialShader/Master/Env_Default_CoverMaterial.mmtr` | 5,657 |
| `MaterialShader/Master/Env_Default_RainWall2.mmtr` | 2,824 |
| `MaterialShader/Master/Env_Default_DecalBlend.mmtr` | 1,202 |
| `MaterialShader/Master/Glass_RoughTransparent.mmtr` | 866 |
| `MaterialShader/Master/Env_Default_Emissive.mmtr` | 793 |
| `@MaterialShader/Master/Ch_Detail_Record_Zombie_Cloth.mmtr` | 651 |
| `@MaterialShader/Master/Ch_Detail_Record_Wet_Burnt.mmtr` | 610 |
| `@MaterialShader/Master/Ch_Hair_Record_Zombie.mmtr` | 499 |
| `MaterialShader/Master/Env_Default_ColorMask.mmtr` | 349 |
| `MaterialShader/Master/Env_Default_ColorMask_CoverMaterial.mmtr` | 345 |
| `MaterialShader/Master/Env_Default_DecalBlend_CoverMaterial.mmtr` | 322 |
| `MaterialShader/Master/Env_Default_Cloth.mmtr` | 249 |
| `MaterialShader/Master/EyeBallShader_Lite_Title.mmtr` | 249 |
| `MaterialShader/Master/Env_Default_AlphaTest_CoverMaterial.mmtr` | 234 |
| `MaterialShader/Master/Env_Default_InteriorMap.mmtr` | 217 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_Zombie.mmtr` | 213 |
| `@MaterialShader/Master/Ch_Default.mmtr` | 198 |
| `@MaterialShader/Master/Ch_Detail_SSS_Record_Zombie_Cloth.mmtr` | 192 |
| `@MaterialShader/Master/Ch_Detail_Record_Zombie.mmtr` | 177 |
| `MaterialShader/Master/ChWp_Default.mmtr` | 169 |
| `MaterialShader/Master/Env_Detail.mmtr` | 168 |
| `MaterialShader/Master/EyeShellShader_Title.mmtr` | 167 |
| `@MaterialShader/Master/Ch_Detail.mmtr` | 167 |
| `@MaterialShader/Master/Ch_Skin.mmtr` | 166 |
| `MaterialShader/Master/Env_Detail_ColorMask.mmtr` | 165 |
| `MaterialShader/Master/ChWp_Default_Wet.mmtr` | 143 |
| `MaterialShader/Master/Env_Default_DecalBlend_Rain.mmtr` | 143 |
| `MaterialShader/Master/Env_Default_ParallaxMapBlend_ClearCoat.mmtr` | 142 |
| `@MaterialShader/Master/Ch_Default_Record_Wet.mmtr` | 142 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_Wet.mmtr` | 139 |
| `MaterialShader/Master/Env_Detail_CoverMaterial.mmtr` | 128 |
| `MaterialShader/Master/Env_Default_WaterLine.mmtr` | 128 |
| `@MaterialShader/Master/Ch_Glass_RoughTransparent_Record_Zombie.mmtr` | 122 |
| `@MaterialShader/Master/Ch_Default_Record_Wet_Brunt.mmtr` | 121 |
| `MaterialShader/Master/Ch_Mouth_Common_Record_Zombie.mmtr` | 118 |
| `@MaterialShader/Master/Ch_Glass_RoughTransparent.mmtr` | 111 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_Wet_Burnt.mmtr` | 105 |
| `MaterialShader/Master/Env_Default_ParallaxMapBlend.mmtr` | 97 |
| `MaterialShader/Master/vfx/efd/vfx_customdecal_simple_blood.mmtr` | 97 |
| `MaterialShader/Master/Env_2Layer_Common_Dirt.mmtr` | 96 |
| `@MaterialShader/Master/Ch_Detail_Parallax_Record_Wet_Burnt.mmtr` | 94 |
| `@MaterialShader/Master/Ch_Hair.mmtr` | 94 |
| `@MaterialShader/Master/Ch_Stitch_Record_Wet_Burnt.mmtr` | 92 |
| `@MaterialShader/Master/Ch_Detail_Leather_ShellFur.mmtr` | 83 |
| `@MaterialShader/Master/Ch_Default_Record_Zombie_Cloth.mmtr` | 82 |
| `MaterialShader/Master/Env_2Layer_Common_Dirt_CoverMaterial.mmtr` | 82 |
| `@MaterialShader/Master/Ch_Hair_Record_Wet_Burnt.mmtr` | 80 |
| `MaterialShader/Master/Ch_Detail_Record_Zombie_Mask_B.mmtr` | 69 |
| `@MaterialShader/Master/Ch_Default_Record_Zombie.mmtr` | 65 |
| `systems/rendering/defaultShader.mmtr` | 64 |
| `@MaterialShader/Master/Ch_Detail_Record_Wet_Burnt_Cloth.mmtr` | 63 |
| `MaterialShader/Master/Env_HLOD.mmtr` | 62 |
| `@MaterialShader/Master/Ch_Detail_Record.mmtr` | 59 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record.mmtr` | 56 |
| `MaterialShader/Master/Env_Default_ClothWave.mmtr` | 54 |
| `@MaterialShader/Master/Ch_Detail_Record_Wet.mmtr` | 54 |
| `MaterialShader/Master/EyeBallShader_Title.mmtr` | 54 |
| `@MaterialShader/Master/Ch_Hair_Record_Wet.mmtr` | 50 |
| `@MaterialShader/Master/Ch_ShellFur_SSS_Record_Wet_Burnt.mmtr` | 49 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_Record_Wet_Burnt.mmtr` | 47 |
| `@MaterialShader/Master/Ch_Skin_Detail.mmtr` | 47 |
| `@MaterialShader/Master/Ch_Detail_Wet.mmtr` | 47 |
| `MaterialShader/Master/Env_Default_Parallax.mmtr` | 47 |
| `MaterialShader/Master/ChWp_Detail_Wet.mmtr` | 43 |
| `@MaterialShader/Master/Ch_Detail_Leather_Record_Wet_Burnt.mmtr` | 43 |
| `MaterialShader/Master/Env_Default_Leaf2.mmtr` | 42 |
| `MaterialShader/Master/Env_HLOD_Cd.mmtr` | 42 |
| `@MaterialShader/Master/Ch_Glass_Transparent_Record_Wet_Burnt.mmtr` | 40 |
| `@MaterialShader/Master/Ch_Default_Record.mmtr` | 37 |
| `MaterialShader/Master/Character_Default.mmtr` | 35 |
| `MaterialShader/Master/Env_Default_LightBox.mmtr` | 34 |
| `MaterialShader/Master/Env_Detail_RainWall.mmtr` | 34 |
| `@MaterialShader/Master/Ch_Skin_Record.mmtr` | 32 |
| `@MaterialShader/Master/Ch_Default_Wet.mmtr` | 31 |
| `MaterialShader/Master/Env_Default_ClothWave_RainWall.mmtr` | 29 |
| `@MaterialShader/Master/Ch_Detail_Leather_Record_Wet.mmtr` | 28 |
| `@MaterialShader/Master/Ch_Detail_Record_Wet_Mask_B.mmtr` | 28 |
| `@MaterialShader/Master/Ch_Stitch_Record_Wet_Burnt_Cloth.mmtr` | 27 |
| `MaterialShader/Master/Env_Default_FakeGem.mmtr` | 26 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_Wet_Burnt_Ampoule.mmtr` | 26 |
| `@MaterialShader/Master/Ch_Stitch_Record.mmtr` | 26 |
| `MaterialShader/Master/Env_Default_Tree2.mmtr` | 25 |
| `MaterialShader/Master/EyeballShader_Title_FakeHighlight.mmtr` | 24 |
| `@MaterialShader/Master/Ch_Detail_Parallax_Record_Wet_Burnt_Cloth.mmtr` | 24 |
| `@MaterialShader/Master/Ch_Glass_Transparent.mmtr` | 23 |
| `MaterialShader/Master/Env_2Layer_Dirt.mmtr` | 23 |
| `@MaterialShader/Master/Ch_ShellFur_Dust_SSS_Record_Wet_Burnt_Cloth.mmtr` | 22 |
| `@MaterialShader/Master/Ch_ShellFur_Dust_Record_Wet_Burnt.mmtr` | 22 |
| `MaterialShader/Master/vfx/efd/vfx_customdecal_simple_burnt.mmtr` | 22 |
| `MaterialShader/Master/vfx/efd/vfx_ch1210_lightdamege_00.mmtr` | 22 |
| `MaterialShader/Master/Glass_Transparent.mmtr` | 21 |
| `MaterialShader/Master/StrandHairShader_GradientTexture.mmtr` | 21 |
| `@MaterialShader/Master/Ch_Detail_Leather_ShellFur_Wet.mmtr` | 21 |
| `MaterialShader/Master/Env_2Layer_Dirt_CoverMaterial.mmtr` | 21 |
| `MaterialShader/Master/vfx/efd/vfx_fake_liquid_02.mmtr` | 20 |
| `@MaterialShader/Master/Ch_Detail_Leather_ShellFur_Record.mmtr` | 19 |
| `MaterialShader/Master/Env_Default_TVScreen.mmtr` | 19 |
| `MaterialShader/Master/ChWp_Default_Wet_Burnt.mmtr` | 18 |
| `MaterialShader/Master/EyeballShader_Customizable.mmtr` | 18 |
| `MaterialShader/Master/Glass_RoughTransparent_Reaction.mmtr` | 18 |
| `MaterialShader/Master/Env_HLOD_BendNormal.mmtr` | 18 |
| `MaterialShader/Master/ChWp_Detail.mmtr` | 17 |
| `MaterialShader/Master/vfx/efd/vfx_basic_standard_00.mmtr` | 16 |
| `@MaterialShader/Master/Ch_Stitch.mmtr` | 16 |
| `@MaterialShader/Master/Ch_Skin_Record_Wet_Burnt.mmtr` | 16 |
| `@MaterialShader/Master/Ch_Detail_SSS.mmtr` | 16 |
| `@MaterialShader/Master/Ch_Detail_Leather_Record.mmtr` | 16 |
| `@MaterialShader/Master/Ch_Detail_SSS_Record_Wet_Burnt.mmtr` | 16 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_WaveAnimation.mmtr` | 16 |
| `MaterialShader/Master/Env_Default_RainWindow.mmtr` | 16 |
| `@MaterialShader/Master/Ch_Stitch_Record_Wet.mmtr` | 15 |
| `@MaterialShader/Master/Ch_Detail_Leather_Wet.mmtr` | 15 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_ch12.mmtr` | 15 |
| `@MaterialShader/Master/Ch_Eye.mmtr` | 15 |
| `MaterialShader/Master/Env_Default_ColorMask_RainWall.mmtr` | 14 |
| `MaterialShader/Master/Env_Default_Cloth_CoverMaterial.mmtr` | 14 |
| `MaterialShader/Master/Env_Default_DecalBlend_WaterLine.mmtr` | 14 |
| `@MaterialShader/Master/Ch_Default_ch51.mmtr` | 13 |
| `MaterialShader/Master/Env_1Layer_Common_Dirt.mmtr` | 13 |
| `MaterialShader/Master/ChWp_Emissive.mmtr` | 12 |
| `MaterialShader/Master/Character_Detail_Light.mmtr` | 12 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_Fat.mmtr` | 12 |
| `MaterialShader/Master/Env_Grass_BAB.mmtr` | 12 |
| `MaterialShader/Master/Env_Default_Emissive_RainWall.mmtr` | 12 |
| `MaterialShader/Master/Env_Highway_2Layer_YProjection.mmtr` | 12 |
| `MaterialShader/Master/ChWp_Glass_RoughTransparent_Wet.mmtr` | 11 |
| `@MaterialShader/Master/Ch_Detail_Leather.mmtr` | 11 |
| `@MaterialShader/Master/Ch_Detail_Parallax_Record_Wet.mmtr` | 11 |
| `MaterialShader/Master/Env_Default_ColorMask_WaterLine.mmtr` | 11 |
| `@MaterialShader/Master/Ch_ShellFur_SSS_Record_Wet_Burnt_Cloth.mmtr` | 10 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_Record_Wet.mmtr` | 10 |
| `@MaterialShader/Master/Ch_Detail_Parallax_Record_Zombie_Cloth.mmtr` | 10 |
| `@MaterialShader/Master/Ch_TransparentReflective.mmtr` | 10 |
| `@MaterialShader/Master/Ch_Hair_Record.mmtr` | 10 |
| `@MaterialShader/Master/Ch_Detail_Record_Mask_B.mmtr` | 10 |
| `MaterialShader/Master/Env_Grass_RainWall_BAB.mmtr` | 10 |
| `MaterialShader/Master/vfx/obj/vfx_shallowwater_02.mmtr` | 10 |
| `@MaterialShader/Master/Ch_ShellFur_Dust_SSS_Record_Wet_Burnt.mmtr` | 9 |
| `@MaterialShader/Master/Ch_Detail_Parallax.mmtr` | 9 |
| `@MaterialShader/Master/Ch_Stitch_Wet.mmtr` | 9 |
| `@MaterialShader/Master/Ch_Skin_Detail_Wet.mmtr` | 9 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_ch12_Event.mmtr` | 9 |
| `MaterialShader/Master/Env_2Layer_Common_Dirt_Rainwall.mmtr` | 9 |
| `MaterialShader/Master/Env_Default_Curtain.mmtr` | 9 |
| `MaterialShader/Master/ChWp_Glass_Transparent.mmtr` | 8 |
| `@MaterialShader/Master/Ch_ShellFur_SSS_Record_Wet.mmtr` | 8 |
| `MaterialShader/Master/ChWp_Glass_RoughTransparent.mmtr` | 8 |
| `MaterialShader/Master/Character_Detail_umbllera.mmtr` | 8 |
| `MasterMaterial/Master/Character_Default.mmtr` | 8 |
| `MaterialShader/Master/Env_CandleFire_Transparent_Variation.mmtr` | 8 |
| `MaterialShader/Master/Env_Default_CarDamage.mmtr` | 8 |
| `@MaterialShader/Master/Ch_Detail_SSS_Record.mmtr` | 7 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_decalcustom_01.mmtr` | 7 |
| `@MaterialShader/Master/Ch_Detail_Parallax_SSS_Record_Cloth.mmtr` | 7 |
| `MaterialShader/Master/vfx/efd/vfx_event_ch1210_00_01.mmtr` | 7 |
| `MaterialShader/Master/Character_Eye_Inner.mmtr` | 6 |
| `@MaterialShader/Master/Ch_Detail_Record_Cloth_Mask_B.mmtr` | 6 |
| `@MaterialShader/Master/Ch_Detail_SSS_Record_Wet.mmtr` | 6 |
| `@MaterialShader/Master/Ch_Skin_Record_Wet.mmtr` | 6 |
| `MaterialShader/Master/ChWp_DotSight_Reticle.mmtr` | 6 |
| `@MaterialShader/Master/Ch_ShellFur_Record_Wet_Burnt.mmtr` | 6 |
| `MaterialShader/Master/ChWp_Detail_Wet_Burnt.mmtr` | 6 |
| `@MaterialShader/Master/Ch_Skin_BaseBlend_Bruise.mmtr` | 6 |
| `MaterialShader/Master/Env_1Layer_Dirt.mmtr` | 6 |
| `MaterialShader/Master/Env_Default_WiperAnim2.mmtr` | 6 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_blood.mmtr` | 5 |
| `@MaterialShader/Master/Ch_TransparentReflective_Record_Wet.mmtr` | 5 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_Event.mmtr` | 5 |
| `@MaterialShader/Master/Ch_Detail_Parallax_Record.mmtr` | 5 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_Wet.mmtr` | 5 |
| `MaterialShader/Master/ChWp_Default_ClearCoat.mmtr` | 5 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_Record_Zombie.mmtr` | 5 |
| `@MaterialShader/Master/Ch_Detail_Record_Zombie_Cloth_2.mmtr` | 5 |
| `MaterialShader/Master/ENV_SpecialCar_DirtWetSurface.mmtr` | 5 |
| `MaterialShader/Master/Glass_RoughTransparent_CarRainWet.mmtr` | 5 |
| `MaterialShader/Master/Env_Default_Cloth_RainWall.mmtr` | 5 |
| `MaterialShader/Master/Env_Default_CarGlassCrack.mmtr` | 5 |
| `MaterialShader/Master/Glass_RoughTransparent_BloodTank.mmtr` | 5 |
| `@MaterialShader/Master/Ch_Default_ch51_Pus.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Detail_Leather_Record_Wet_Burnt_Cloth.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Detail_Parallax_SSS_Record_Wet_Burnt_Cloth.mmtr` | 4 |
| `MaterialShader/Master/Character_Hair_Dirt.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_Record.mmtr` | 4 |
| `RE_ENGINE_LIBRARY/MaterialShader/MasterMaterial/Master/Env_Alpha.mmtr` | 4 |
| `MaterialShader/Master/vfx/efd/vfx_fake_sand_00.mmtr` | 4 |
| `MaterialShader/Master/FakeShade.mmtr` | 4 |
| `MaterialShader/Master/ChWp_VertexAnimationTexture.mmtr` | 4 |
| `MaterialShader/Master/EyePostprocess_Master.mmtr` | 4 |
| `MaterialShader/Master/EyeballShader_tapetum.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Eye_ch12_Event.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Hair_ch12_Event.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Skin_Detail_Event_Mutation.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_Record_Wet_BaseBlend_Bruise.mmtr` | 4 |
| `@MaterialShader/Master/Ch_ShellFur_Record_Wet.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Default_FakeGem.mmtr` | 4 |
| `@MaterialShader/Master/Ch_Default_SSS_Dither_Wet.mmtr` | 4 |
| `MaterialShader/Master/Env_Default_LightBox_RainWall.mmtr` | 4 |
| `MaterialShader/Master/Glass_RoughTransparent_RainWindow_RTT.mmtr` | 4 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_decalcustom_00.mmtr` | 4 |
| `MaterialShader/Master/ChWp_Emissive_PhoneScreen.mmtr` | 4 |
| `MaterialShader/Master/Env_Default_CarLight.mmtr` | 4 |
| `MaterialShader/Master/vfx/efd/vfx_primitivematerial_blood_00_var.mmtr` | 4 |
| `VFX/VolumetricFog/VolumetricFog_MaterialAsset/VolumetricFog_000_00_Var_001.mmtr` | 4 |
| `MaterialShader/Master/Env_Default_VertexAnimationTexture_Simple.mmtr` | 4 |
| `MaterialShader/Master/vfx/efd/vfx_debris_meat_lerge_000_bone.mmtr` | 4 |
| `MaterialShader/Master/ENV_SpecialCar_Dirt.mmtr` | 4 |
| `MaterialShader/Master/Env_Default_CarDirt.mmtr` | 4 |
| `MaterialShader/Master/vfx/efd/vfx_event_c510s900_s00_ch8000_00.mmtr` | 4 |
| `MaterialShader/Master/vfx/efd/vfx_basic_primitive_distortion_00.mmtr` | 3 |
| `MaterialShader/Master/Character_ReflectiveTransparent.mmtr` | 3 |
| `@MaterialShader/Master/Ch_Skin_Record_Zombie.mmtr` | 3 |
| `MaterialShader/Master/ChWp_Default_Wet_Dirt.mmtr` | 3 |
| `MaterialShader/Master/ChWp_Scope_Lens.mmtr` | 3 |
| `MaterialShader/Master/Env_Default_BloodyGuts_Dissolve.mmtr` | 3 |
| `MaterialShader/Master/Env_CarPaint_RainWall.mmtr` | 3 |
| `Gui/Material/Common/GUIRoughTransparent_ms.mmtr` | 3 |
| `@MaterialShader/Master/Ch_ShellFur_Dust_Record_Wet.mmtr` | 3 |
| `@MaterialShader/Master/Ch_ShellFur_Dust_SSS.mmtr` | 3 |
| `@MaterialShader/Master/Ch_ShellFur_SSS.mmtr` | 3 |
| `@MaterialShader/Master/Ch_Detail_Double_Record.mmtr` | 3 |
| `@MaterialShader/Master/Ch_ShellFur_Dust_SSS_Record_Wet.mmtr` | 3 |
| `@MaterialShader/Master/Ch_Detail_Record_ch8620_Event.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_screenemitter_decalcustom_00.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_internal_fluids.mmtr` | 3 |
| `MaterialShader/Master/vfx/obj/vfx_Env_DecalBlend.mmtr` | 3 |
| `MaterialShader/Master/vfx/obj/vfx_ch0100_44_00_Amor_00.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_debris_meat_lerge_000_gore.mmtr` | 3 |
| `MaterialShader/Master/Glass_RoughTransparent_Rain_01.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_basic_primitive_00.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_environment_3-03_DropInBlood_distortion_00.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_water_watermesh_00_var.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_tap water.mmtr` | 3 |
| `MaterialShader/Master/Env_2Layer_Common_Dirt_WaterLine.mmtr` | 3 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_watermesh_ch4_50_waterfall_00.mmtr` | 3 |
| `MaterialShader/Master/Env_Default_TVScreen_Event.mmtr` | 3 |
| `MaterialShader/Master/MatCapShader.mmtr` | 2 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_microbubble_var.mmtr` | 2 |
| `MaterialShader/Master/Character_Alpha.mmtr` | 2 |
| `MaterialShader/Master/Character_EyeTear.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Detail_SSS_Wet.mmtr` | 2 |
| `@MaterialShader/Master/Ch_TransparentReflective_Wet.mmtr` | 2 |
| `MaterialShader/Master/Env_Vinyl_Prop_FixBloodMask.mmtr` | 2 |
| `MaterialShader/Master/ChWp_Default_ClearCoat_Wet.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_fake_sand_tube_00.mmtr` | 2 |
| `MaterialShader/Master/Env_CarPaint_IBLCoat.mmtr` | 2 |
| `MaterialShader/Master/StrandHairShader_GradientTexture_stamp.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_customdecal_simple.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Default_ClearCoat_Record_Wet_Burnt.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Default_Record_Emissive.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Hair_EdgeAwareAA.mmtr` | 2 |
| `@MaterialShader/Master/Ch_DetailBlending_ShellFur_Record.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Detail_Double_Record_Fat.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_ch8620_Pulsation.mmtr` | 2 |
| `MaterialShader/Master/Ch_GlassKnife.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Detail_Double_Record_ch12_Event.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_BaseBlend_Wet.mmtr` | 2 |
| `MaterialShader/Master/StrandHairShader_GradientTexture_stamp_Double.mmtr` | 2 |
| `Gui/Material/ui2260/ui2260_ms.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_customdecal_puddle_rtt_00.mmtr` | 2 |
| `MasterMaterial/Master/Env_Emissive.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_customdecal_puddle_simple_00.mmtr` | 2 |
| `MaterialShader/Master/vfx/obj/vfx_throwsight_00.mmtr` | 2 |
| `MaterialShader/Master/vfx/obj/vfx_throwtarget_00.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_rain_meshmaterial_00.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_ui_damage_blood_00.mmtr` | 2 |
| `MaterialShader/Master/ENV_SpecialCar_WetSurface.mmtr` | 2 |
| `@MaterialShader/Master/Ch_Detail_Record_Cloth.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_water_watermesh_00.mmtr` | 2 |
| `MasterMaterial/Master/Env_Default.mmtr` | 2 |
| `MaterialShader/Master/Env_2Layer_Dirt_Rainwall.mmtr` | 2 |
| `MaterialShader/Master/Glass_RoughTransparent_Crack.mmtr` | 2 |
| `MaterialShader/Master/Glass_RoughTransparent_Crack_PTTransparent.mmtr` | 2 |
| `MaterialShader/Master/vfx/obj/vfx_shallowwater_partial_transparent02_var.mmtr` | 2 |
| `MaterialShader/Master/vfx/obj/vfx_Ch3_04_WaterStream_00.mmtr` | 2 |
| `MaterialShader/Master/vfx/efd/vfx_customdecal_simple_burnt_emissive.mmtr` | 2 |
| `MaterialShader/Master/Glass_RoughTransparent_CarDirt.mmtr` | 2 |
| `MaterialShader/Master/ChWp_VertexAnimationTexture_Simple.mmtr` | 2 |
| `MaterialShader/Master/Env_Default_Emissive_CoverMaterial.mmtr` | 2 |
| `MaterialShader/Master/Env_1Layer_Common_Dirt_CoverMaterial.mmtr` | 2 |
| `MaterialShader/Master/Glass_RoughTransparent_Elpis.mmtr` | 2 |
| `systems/effect/VFX_Default_Simple.mmtr` | 1 |
| `systems/effect/DefaultPrimitiveMesh_pbr.mmtr` | 1 |
| `Gui/Material/GUIBuffer/GUITexEditor.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_other_shell_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_net_part_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_break.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_topsurface.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_floq_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_injury_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_moss_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_side_plane_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_smoke_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_topmoss_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_gm99_004_top_side_moss_var.mmtr` | 1 |
| `MaterialShader/Master/CustomFilter/CustomFilter_SceneColorToRenderTarget.mmtr` | 1 |
| `MaterialShader/Master/CustomFilter/CustomFilter_ScaledInput.mmtr` | 1 |
| `Gui/Material/Scope0/Scope0_ms.mmtr` | 1 |
| `MaterialShader/Master/CustomFilter/CustomFilter_FilmGrain.mmtr` | 1 |
| `MaterialShader/Master/CustomFilter/CustomFilter_SurveillanceCamera.mmtr` | 1 |
| `MaterialShader/Master/Light/Post_FIlter_Event_000_00.mmtr` | 1 |
| `MaterialShader/Master/Light/Post_FIlter_Event_000_00_LDRPostProcess.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Skin_Detail_Event_Cole.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Detail_Parallax_Event.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Skin_Wet.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_fake_liquid_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_fake_liquid_01.mmtr` | 1 |
| `Gui/Material/Common/GUIMonochrome_DS_ms.mmtr` | 1 |
| `GameAssets/Shop/Prefab/CustomizeBackground.mmtr` | 1 |
| `Gui/Material/Common/GUIBtnGlassCover_ms.mmtr` | 1 |
| `Gui/Material/ui2600/ui2600_ms.mmtr` | 1 |
| `Gui/Material/ui2220/ui2220_GlassCover_ms.mmtr` | 1 |
| `Gui/Material/Common/GUIMonochrome_ms.mmtr` | 1 |
| `Gui/Material/Common/GUIGlassCover_ms.mmtr` | 1 |
| `Gui/Material/ui2061/ui2061_ms.mmtr` | 1 |
| `Gui/Material/ui2060/ui2060_ms.mmtr` | 1 |
| `Gui/Material/ui0301/ui0301_ms.mmtr` | 1 |
| `Gui/Material/ui0322/ui0322_ms.mmtr` | 1 |
| `Gui/Material/ui2100/ui2100_ms.mmtr` | 1 |
| `Gui/Material/ui2100/ui2100_loop_ms.mmtr` | 1 |
| `Gui/Material/ui2004/ui2004_ms.mmtr` | 1 |
| `Gui/Material/ui1020/ui1020_ms.mmtr` | 1 |
| `Gui/Material/ui0342/ui0342_ms.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Detail_SSS_Record_Zombie.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Detail_Double_ParallaxMapBlend_Record_Wet_Burnt.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_Pulsation.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Detail_Record_Zombie_Cloth_Mask_B.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Detail_Parallax_Wet.mmtr` | 1 |
| `systems/materialShader/rendering/EyeShader/EyeshellShader_Master.mmtr` | 1 |
| `@MaterialShader/Master/Ch_ShellFur_Dust_SSS_Record.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_ch13_Event.mmtr` | 1 |
| `@MaterialShader/Master/Ch_ShellFur_Record_Zombie.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Detail_Double_ParallaxMapBlend.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Skin_Facial_Detail_BaseBlend_1stZombie.mmtr` | 1 |
| `@MaterialShader/Master/Ch_Skin_Detail_Record_ch8620_Event.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_basic_primitive_distortion_screen_brightness_mask_00.mmtr` | 1 |
| `Gui/Material/Scope1/Scope1_ms.mmtr` | 1 |
| `Gui/Material/Scope2/Scope2_ms.mmtr` | 1 |
| `MaterialShader/Master/StrandHairShader_GradientTexture_Double.mmtr` | 1 |
| `MaterialShader/Master/InvisibleShader.mmtr` | 1 |
| `AppSystem/AppBenchmark/PerformanceBenchmark.mmtr` | 1 |
| `MaterialShader/Master/pg/TitleDiorama/TitleDiorama_TransitionShader.mmtr` | 1 |
| `MaterialShader/Master/VolumeDecal_FakePointLight.mmtr` | 1 |
| `Light/Prefab/Cloudmesh/MaterialShader/Cloud_shader3.mmtr` | 1 |
| `MaterialShader/Master/Weapon_Emissive.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_master.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_creature_maggot_00_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_creature_maggot_01_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_waterdecal_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_other_volumetricfog_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_bloodsplash_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_ch7600_00_00_ChildSpider_00.mmtr` | 1 |
| `MaterialShader/Master/Light/ProjectionSpotLight.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_smoke_primitive_material_01_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_water_01.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_smoke_primitive_00_01_var.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_bin_liquid_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_fake_liquid_drip_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_fake_liquid_00_lipple.mmtr` | 1 |
| `Light/Prefab/CustomVolumetricFog/MaterialShader/VolumetricFog_Light_000_00_Var_001.mmtr` | 1 |
| `Gui/Material/ui1610_003/ui1610_00_1_ms.mmtr` | 1 |
| `Gui/Material/ui1610_003/ui1610_00_0_ms.mmtr` | 1 |
| `Gui/Material/ui1610_003/ui1610_00_2_ms.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_liquid_standard_pond_00.mmtr` | 1 |
| `Gui/Material/ui1630/ui1630_ms.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_event_ch1210_00_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_event_ch1210_00_02.mmtr` | 1 |
| `MaterialShader/Master/Env_Default_WaterLevel.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_water_00.mmtr` | 1 |
| `MaterialShader/Master/Env_Default_BloodMask.mmtr` | 1 |
| `MaterialShader/Master/Env_Default_Write2.mmtr` | 1 |
| `MaterialShader/Master/Env_Default_Padlock_Melt.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_shallowwater_forward_02.mmtr` | 1 |
| `Light/Prefab/CustomVolumetricFog/MaterialShader/VolumetricFog_002_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_standard_vtxanim_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_shallowwater_partial_transparent02.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_water_03.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_environment_3-03_DropInBlood_Fade_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_environment_3-03_DropInBlood_Purity_00.mmtr` | 1 |
| `MaterialShader/Master/Character_Emissive.mmtr` | 1 |
| `MaterialShader/Master/Env_1Layer_Common_Dirt_AlphaTest2.mmtr` | 1 |
| `MaterialShader/Master/Env_Default_Emissive_JointConst.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_primitive_raindrop_YFixbillbord_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_meshscroll_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_water_01_var.mmtr` | 1 |
| `MaterialShader/Master/Light/ProjectionSpotLight_Water.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_shallowwater_basic_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_environment_3-05__Waterfall_00.mmtr` | 1 |
| `MaterialShader/Master/Glass_RoughTransparent_CarDirt_TransparentForPT.mmtr` | 1 |
| `Light/Prefab/CustomVolumetricFog/MaterialShader/VolumetricFog_Light_000_00_Var_002.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_basic_standard_vtxanim_00.mmtr` | 1 |
| `RE_ENGINE_LIBRARY/VFX_Library/Shader/shader_basic_standard_alpha.mmtr` | 1 |
| `Gui/Material/ui1645/ui1645_ms.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_event_sm87_200_00_00.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_customdecal_simple_crack.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_throwtarget_01.mmtr` | 1 |
| `MaterialShader/Master/vfx/obj/vfx_throwside_01.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_meshscroll_01.mmtr` | 1 |
| `MaterialShader/Master/Env_Detail_WaterLine.mmtr` | 1 |
| `Gui/Material/ui1642/ui1642_00_ms.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_liquid_meshscroll_00_var.mmtr` | 1 |
| `Gui/Material/ui1506/ui1506_ms.mmtr` | 1 |
| `MaterialShader/Master/LifeSupportMonitor.mmtr` | 1 |
| `MaterialShader/Master/vfx/efd/vfx_elpis_00.mmtr` | 1 |

</details>
