# DD2 材质组合盘点与重组建议

日期：2026-11-11。范围：当前 DD2 解包目录的全部 MDF51、RE2UE 五个已保存母材质、G004 中继承它们的全部已保存材质实例，以及当前导入映射代码。本轮完成只读盘点与建议，没有修改材质资产或产品代码。

## 结论

当前通用图把很多导入时就能确定的选择留成了 Scalar + Lerp，例如贴图有无、法线编码、金属度来源、遮罩来源。更合理的方向是：**按着色用途组织母材质，用 Material Function 复用真正重复的计算，用有限静态选择控制结构，Lerp 保留给连续混合。**

不能只把 20 个 Lerp 全部换成 Static Switch：这会保留万能图的组织问题，还可能增加着色器编译组合。当前更大的功能缺口是 Detail、染色、多层、毛发、眼睛和水等源输入尚未被真正表达。

## 1. MDF 的组合口径与完整清单

重新读取 `F:/Reverse/REEngine/DD2/natives/stm`，发现 13,123 个 MDF51；13,122 个成功，共 37,063 条材质记录。`waterfall_07.mdf2.51` 的属性长度越界，整个文件排除并单列错误。

| 统计口径 | 数量 | 用途 |
| --- | ---: | --- |
| 完整源 Master 路径 | 790 | 保留来源，不直接对应 UE 母材质数量 |
| Master + 贴图槽名集合 + 参数名集合 | 792 | 观察实际输入结构，不包含贴图路径或参数数值变化 |
| 上述输入结构 + shader_type + flags + flags_b | 1,195 | 实际出现的 MDF 元数据联合配置，不是 UE 编译变体数 |
| 独立贴图槽名结构 | 506 | 查可共享的采样与解码输入 |
| 独立参数名结构 | 764 | 查可共享的控制项；加入参数宽度后仍为 764 |
| 原始 shader_type / flags / flags_b 种类 | 17 / 177 / 9 | 保留数据，不直接套用其他游戏的枚举语义 |

这里只统计实际文件中出现的组合，没有对所有开关做理论笛卡尔积。792 种输入结构也不是实际着色器编译变体数。只有 `Env_ColorVariation` 与 `Env_Default_Common_Dirt` 各出现两种参数名结构；前者差 `SpecularReflectance`，后者差 `Translucency`。

常见 Master（按 MDF 材质条目计，不是 mesh 使用次数）：

| Master（省略路径和 .mmtr） | 条目数 | 输入结构数 | 主要用途 |
| --- | ---: | ---: | --- |
| Character_Detail | 7,572 | 1 | 角色基础表面、细节与附加图案 |
| Env_Default | 7,502 | 1 | 环境基础 PBR |
| Character_Recolor | 2,672 | 1 | 角色染色 |
| Env_ColorVariation | 2,329 | 2 | 环境颜色变化 |
| Env_AlphaTest | 844 | 1 | 遮罩表面 |
| Env_Layer_Common_Dirt | 709 | 1 | 分层与污渍 |
| Env_LayerMask_GVT_SnowTop | 624 | 1 | 多层、积雪和顶面控制 |
| VFX_MeshEmitter | 573 | 1 | 特效辅助材质，0 贴图、1 参数 |
| Character_EnemyLarge_Golem | 452 | 1 | 特殊角色分层 |
| Character_Weapon | 413 | 1 | 武器表面 |
| Env_Layer | 411 | 1 | 环境分层 |
| Character_Stitch | 410 | 1 | 刺绣颜色、RG 法线与 Alpha |
| Character_Eye | 384 | 1 | 眼睛 |

例如 `Character_Detail` 有 5,696 种参数值组合，但只有一种输入结构，应主要用材质实例承载这些变化。790 个 Master 中，`VFX/` 路径就占 360 个、599 条记录，不能照着建立数百个普通表面母材质。

完整表位于 `Saved/Acceptance/material-audit-2026-11-11/`：

- `master-families.tsv/json`：全部 790 个 Master、频次、字段分布及代表样本。
- `material-combinations.tsv/json`：全部 792 种输入组合、完整槽名、参数名、数值变体数和样本。
- `material-joint-configurations.tsv/json`：全部 1,195 种联合配置、频次、代表 MDF 与材质。
- `material-record-index.tsv`：全部 37,063 条记录对应的输入结构 ID 和联合配置 ID。
- `material-combinations.md`：全部 Master 的便于阅读清单。
- `texture-slot-coverage.tsv`、`parameter-coverage.tsv`：源输入存在次数与当前映射覆盖。

## 2. 已保存的 UE 母材质与实例

通过 G004 的 AgentGraphTools 实际读取 `.uasset`，不是只根据生成脚本推断。Asset Registry 中共 708 个材质实例，其中 175 个继承 RE2UE 母材质，全部位于 `/Game/RE2UEAcceptance`。它们包含重复验收样本，不能当作全库材质的频次或覆盖率。

| 母材质 | 着色模型 | 保存节点 | 连至输出的节点 | 连至输出的 Lerp | 实例数 |
| --- | --- | ---: | ---: | ---: | ---: |
| M_DD2BasicV1_NRMR | Default Lit | 29 | 20 | 1 | 59 |
| M_DD2BasicV1_NRRA | Default Lit | 32 | 22 | 1 | 25 |
| M_DD2SurfaceV2 | Default Lit | 107 | 107 | 20 | 76 |
| M_DD2SurfaceV2_Foliage | Two Sided Foliage | 178 | 107 | 20 | 12 |
| M_DD2SurfaceV2_Subsurface | Subsurface | 178 | 107 | 20 | 3 |

“连至输出”指从所有已连接的材质属性反向追踪，不是该着色模型最终编译后的指令数。两个特殊 V2 各有 71 个未连接节点；两个 V1 分别有 9、10 个。可以清理图，但不能把这些残留节点直接算成 GPU 成本。

三个 V2 的连接部分各有 24 个 Scalar、8 个 Vector、6 个纹理采样节点，对应 BaseMap、PackedMap、MaskMap、EmissiveMap 四个纹理参数。PackedMap 与 MaskMap 各采样两次，以支持单独的 AO UV。均没有 Material Function 或 Static Switch。

175 个实例实际出现以下九种渲染设置：

| 母材质 | BlendMode | 双面 | 实例数 |
| --- | --- | --- | ---: |
| BasicV1_NRMR | Opaque | 否 | 51 |
| BasicV1_NRMR | Opaque | 是 | 8 |
| BasicV1_NRRA | Opaque | 否 | 25 |
| SurfaceV2 | Opaque | 否 | 62 |
| SurfaceV2 | Opaque | 是 | 2 |
| SurfaceV2 | Masked | 否 | 1 |
| SurfaceV2 | Masked | 是 | 11 |
| SurfaceV2_Foliage | Masked | 是 | 12 |
| SurfaceV2_Subsurface | Opaque | 否 | 3 |

结合主要选择参数和通道选择向量后，共 19 种已保存配置，完整列于 `ue-instance-combinations.tsv`。普通颜色、粗糙度、贴图路径等数值变化没有额外拆成结构组合。当前代码能够为某些 Water 创建 Translucent 实例，但本次已保存实例中没有该组合；不能把代码允许的组合写成已验收覆盖。

## 3. Lerp 应怎样处理

20 个 Lerp 中，16 个由导入器设置的布尔/枚举控制；3 个选择 UV，当前直接接受源浮点值，尚未强制为 0/1；1 个是 AOIntensity 的连续强度混合。当前 UE 样本的三种 UV 参数只观察到 0/1，不能据此替全部源材质规定语义。

| 当前用途 | 重组方式 |
| --- | --- |
| RGB / AG / RG 法线解码 | 拆成语义固定的解码函数；由已确认的格式配置选择，避免先计算三种结果再混合 |
| 金属度标量 / 1−Base.A / Base.A | 明确三种源输入形式，不再用 0/1/2 浮点数加 Saturate 拆成多个 Lerp |
| Base / Packed / 独立 Mask 的透明来源 | 按确认的来源固定通道或静态选择；Opaque 家族不需要完整透明采样逻辑 |
| 贴图开关、Detail/Layer 等整块功能 | 家族固定必选部分；确实可选的结构使用有限 Static Switch |
| UV0 / UV1 | 确认源参数是否离散后采用静态选择；同一纹理且 UV、采样设置相同时共享采样，独立 AO UV 时保留第二次采样 |
| Vector 一热值 + DotProduct 选 RGBA 通道 | 固定 ComponentMask，或确需实例选择时用 StaticComponentMask；无需可任意调节的四维权重 |
| AO 强度、污渍/积雪覆盖、染色、渐变、两层材质混合 | 保留 Lerp/Blend；这些才是连续混合。法线分层使用合适的法线混合方法，不简单逐通道线性插值 |

Material Function 主要解决复用和可读性，本身不保证减少指令。Static Switch 可以在编译时移除未选中的分支，但使用的静态参数组合需要分别编译，应限制实际组合数量。[Epic 参数节点说明](https://dev.epicgames.com/documentation/en-us/unreal-engine/material-parameter-expressions-in-unreal-engine)

## 4. 建议的组织方式

先按以下用途组织，不预先固定母材质的最终数量。Opaque/Masked 等渲染设置作为明确的家族变体或预设实例；不要为每个颜色、每张贴图、每个双面开关重复写一张图。

| 家族 / 模块 | 组合方式 | 源样本 |
| --- | --- | --- |
| 基础表面 | Base + Normal/Roughness + Metallic + 可选 AO/Emissive/Alpha | Env_Default、Character_Default、Character_Weapon |
| Detail / Recolor / Pattern | 在基础表面上附加细节法线、图案或分区染色 | Character_Detail、Character_Recolor、Env_ColorVariation |
| 环境多层 | 基础层与第二层各形成 Material Attributes，再按明确遮罩、顶点色或高度混合 | Env_Layer、Common_Dirt、SnowTop、WorldAligned |
| 草木 | 叶片/草的遮罩、透光、双面法线和风动；树干与 billboard 分别处理 | SwingGrass、SpeedTree 的 Leaf/Tree/Billboard 类型 |
| 皮肤 | 单独定义预烘焙输入与实时捏脸输入，SSS 模型按对照样本选定 | Skin_*_PreBaked、Skin_*_Preview |
| 毛发与眉睫 | 发根/发梢颜色、方向和高光；眉毛/睫毛保留较简单遮罩配置 | Character_Hair、Eyelash、Eyebrow |
| 眼睛 | 虹膜、角膜/表层法线、遮蔽与高光 | Character_Eye、Enemy_Eye |
| 水 | 深度颜色、流动法线、泡沫、折射与动态输入；不能继续套普通透明表面近似 | DungeonWater、River、Waterfall |
| 贴花、特效 | 区分 Decal、透明/加法特效及游戏动态控制 | Env_Decal、VFX_* |

推荐连接层次：

```mermaid
flowchart LR
    A[源 Master 与已确认的输入配置] --> B[选择着色家族与渲染设置]
    B --> C[固定语义的采样与通道解码函数]
    C --> D[基础表面属性]
    D --> E[按需加入 Detail 染色 分层]
    E --> F[对应家族的材质输出]
    G[贴图与普通数值参数] --> C
    G --> E
```

函数只抽取已有复用：UV 变换、几种真实的法线/打包图解码、Base PBR、Detail、染色和层混合。不要把整个万能图原封不动塞进一个“大函数”。母材质画面按 Base、UV、Detail、Layer、Mask、Emission 分组，设置参数 Group、说明和单位；用 reroute 组织跨区域连接。

普通多层优先用 Material Function + Material Attributes。若后续确实需要美术在实例面板自由增删、调整图层顺序，再采用 UE Material Layers；两者都是 UE 支持的组织方式，不必在本次整理时把所有表面改成可编辑图层栈。[Epic 分层材质说明](https://dev.epicgames.com/documentation/en-us/unreal-engine/layering-materials-in-unreal-engine)

## 5. 目前缺失的能力与实施优先级

当前映射每类只选一个 base、normal、mask、emissive。源数据中 `DetailMap` 存在但未选中 11,733 次；第二层 `BaseDielectricMap1`、`NormalRoughnessAlphaMap1` 各 3,044 次。这里表示输入存在和映射未使用，不代表每条记录都开启了对应效果。

SpeedTree Master 没有命中当前仅含 Grass/Foliage/Leaf 的分类条件；Hair/Eye 大多落入通用 Default Lit；Skin 只有基本次表面近似；Water 只有简单透明颜色近似。这些都不是减少 Lerp 数量就能解决的。

建议分三步：

1. 清理未连接节点，保持现有视觉结果；把基础表面的固定通道、UV、法线格式和连续参数理清，整理函数和参数分组。
2. 选择确实启用效果的 Character_Detail、Env_ColorVariation、Env_Layer_Common_Dirt 样本，补 Detail、染色、第二层与混合；根据实际出现的配置控制静态开关组合，不开放任意不合法组合。
3. 独立验收草木、毛发、眼睛、皮肤、水、贴花和特效。保留源 Master 与原始字段，并以验证过的映射规则选家族，减少仅凭字符串包含关系的判断。

每一步应对比同一组模型的画面、相应平台材质统计和实际实例编译组合。着色器性能需要有效 RHI 下的编译统计或运行测量；本次 NullRHI 只用于读图，未给出 GPU 加速百分比。

## 6. 方案取舍

| 方案 | 优点 | 问题 | 建议 |
| --- | --- | --- | --- |
| 只把 Lerp 换成 Static Switch | 修改范围较小 | 万能图和输入缺口仍在，容易增加编译组合 | 仅作局部措施 |
| 家族母材质 + 共享函数 + 有限静态配置 | 结构清楚，能逐步补真实功能，并复用已有导入资产 | 需要整理源输入映射与迁移 | 推荐 |
| 导入时统一烘焙为标准 PBR 贴图 | UE 图最简单 | 增加贴图生成、存储和可能的重压缩；动态效果不能靠烘焙还原 | 后续可选导出模式 |

## 证据与限制

审计文件位于 `Saved/Acceptance/material-audit-2026-11-11`。MDF 重新扫描有逐文件 SHA256 清单，并独立交叉解析 61 个代表文件、303 条材质记录，共用字段全部一致。UE 使用 G004 的 AgentGraphTools 导出五张实际图和 175 个实例，再补读所有相关 MaterialProperty 的根节点做可达分析。

联合配置另核对了全部记录索引、每种配置与结构的计数及各字段分布，并直接读取 66 个 MDF、317 条记录的原始头字段，全部一致。证据保存在 `joint-configuration-verification.json`。

`ue-export-roots.log` 有完成标记与完整 JSON；UE 命令进程退出码为 1，日志中的错误为项目已有 `PlayerStateConstruct` / `PawnConstruct` 构造日志，未发生 Python traceback。该次操作未构建或保存任何材质，不把它视为编译通过或性能测试。所有实例平台统计在 NullRHI 下为空。

`ue-material-summary.json`、`ue-instance-combinations.tsv` 保存 UE 计数和配置；`mapping-review.md` 保存当前 20 个 Lerp 的逐项说明及导入规则；`family-recommendations.md` 保存源家族与遗漏明细。本报告属于重组建议，尚未执行 V3 迁移。
