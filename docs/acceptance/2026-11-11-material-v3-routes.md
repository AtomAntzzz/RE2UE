# DD2 V3 母材质与 MR 中继实例

日期：2026-11-11。对应上一轮材质盘点和用户新增的 MR 命名、继承要求。

## 资产组织

新增九个母材质：`M_DD2SurfaceV3`、`_Layered`、`_Foliage`、`_Skin`、`_Hair`、`_Eye`、`_Water`、`_Decal`、`_Unlit`，位于 `/RE2UE/Materials`。六个共享函数位于 `/RE2UE/Materials/FunctionsV3`，负责 UV、法线解码、法线混合、Detail、染色、分层。参数按用途分组，函数输入输出显式连接，不使用 Custom HLSL。

新导入的继承关系是：

```text
M_DD2SurfaceV3_<用途>
  └─ MR_DD2SurfaceV3_<用途>_<混合模式>_<单双面>_<配置摘要>
       └─ MI_<具体资产材质>
```

MR 放在导入目标根下的 `MaterialRoutes`。原路径导入共用 `ImportRoot/MaterialRoutes`；平铺导入共用 `FlatTarget/MaterialRoutes`。名称以 `MR_` 开头，配置摘要由母材质、排序后的固定开关、混合模式、双面和有效遮罩阈值生成。同一配置、不同颜色或贴图会复用 MR；不同结构配置创建不同 MR，不预生成理论上的全部开关组合。

MR 只保存图中适用的静态开关及基础属性，不保存资产贴图。MI 保存具体贴图、颜色、粗糙度和其他连续数值，不覆盖静态开关、BlendMode、TwoSided 或 OpacityMaskClipValue。重导入会清掉旧 MI 的这些覆盖，并重新指向对应 MR。已有 MR 配置不会被普通 MI 重导入重写；失败后保留但尚未落盘的 MR 会在重试时保存。

旧 V1/V2 的材质接口继续保留。已有 MI 不自动批量改父级；通过启用 Override 重新导入进入新继承关系。只需重新导入需要更新的资产，无需为材质结构改动重新解包游戏。

## 图结构变化

下表是母材质自身图中的 Lerp 数，不包括被调用函数内部的连续混合，也不是 GPU 指令数量。

| 母材质用途 | Lerp | 主要功能 |
| --- | ---: | --- |
| Surface | 2 | 基础表面、Detail、七区域染色、局部第二颜色 |
| Layered | 1 | 第二层颜色/法线/粗糙度/金属度与遮罩混合 |
| Foliage | 1 | Two Sided Foliage、透光遮罩 |
| Skin | 1 | Subsurface、Detail、染色 |
| Hair | 2 | Hair 着色、mesh tangent、发根/发梢颜色 |
| Eye | 1 | Clear Coat 与虹膜颜色近似 |
| Water | 2 | 透明基础表面，可手动启用原生深度和 UV 流动 |
| Decal | 1 | Deferred Decal 域及透明混合 |
| Unlit | 0 | 无光照颜色、透明和发光 |

原 V2 通用图有 20 个 Lerp。导入时已确定的贴图有无、解码格式、通道和 UV 选择现在使用静态参数。AO 强度、发梢渐变和层覆盖等连续变化继续使用 Lerp 或 BlendMaterialAttributes。细节法线使用重定向法线混合，层间表面混合后的法线归一化。

## 源数据处理

- 支持已确认的 DetailMap 与独立 Detail 遮罩、Character_Recolor 的两个 RGB 遮罩和 Color0–6、Env_ColorVariation 的局部第二颜色、基于 LDOA/顶点红通道的第二层。
- 额外贴图按颜色/线性数据分别解码、导入和绑定。缺失或不可解码时关闭相应功能并记录问题，主材质继续导入。
- 非 0/1 的 UV 选择不静默阈值化：报告源值尚无法解释，并明确使用 UV0；源 MDF 不修改。
- Decal 不被源 Mask 标志误改为 Opaque/Masked。遮罩阈值接受 `AlphaTestRef`、`AlphaMask_Threshold`、`AlphaMaskThreshold` 三种实际字段。
- 按源 Master 和输入选择用途，不把名字带 eye 的任意材质归为眼睛，也不把 SpeedTree 树皮统一归为叶片。

## 验证记录

最终验证结果与保存资产检查写入 `Saved/Acceptance/materials-v3-2026-11-11`；构建和执行日志位于 `Saved/Acceptance/material-audit-2026-11-11/v3-*.log`。

真实导入覆盖羽毛、草、胡须、角色表面，以及独立的 Detail、染色、颜色变化、分层 mesh。测试检查 MR 继承、同配置复用、静态参数和基础属性归属、重导入清理、额外纹理绑定及颜色空间。另有隔离缺贴图测试、失败保存后重试测试，以及开启可选功能的九种家族 RHI 编译测试。

最终结果：

- UE 5.8 G004Editor 构建成功；六项离线函数/生成接口测试通过。
- `RE2UE.Materials` 九项报告无失败，其中八项执行材质/导入检查，RHI 专用项在 NullRHI 下明确跳过。真实导入合计八个 mesh 样本。
- `RE2UE.Materials.V3CompiledRoutes` 单独在 D3D12 / SM6 下通过：九个家族各一个开启可选功能的配置，显式启动并等待编译，检查编译错误、shader map 非空和完成状态。这不覆盖所有互斥开关的笛卡尔积。
- `RE2UE.Import.FailedBuildCleanup` 使用当前 DD2 数据单独通过，包含保留的新 MR 在重试后确实落盘的断言。
- 全新 commandlet 重载核对九个母材质、70 个 MR、117 个 MI（含本轮各次验收样本）：全部 MI 为两层父链，无自身静态开关或基础属性覆盖；MR 不持有资产贴图。
- 两个旧 V2 特殊母材质各清理 71 个不可达节点，总计 142 个。根输出连接保持不变，仍各有 107 个连接节点。普通 V2 无残留可删。

额外尝试的旧版 `RE2UE.Import` 全套报告有五项因测试数据准备失败而未通过：默认配置仍指向不存在的 `F:/Reverse/REEngine/DD2Game`，部分用例固定要求 MESH 240423143 / MDF 40。没有把它报告为全套通过；本轮修改涉及的失败清理用例已改用当前数据并独立通过。其余旧数据用例不属于本次材质验证范围。

UE 5.8 的 `DeleteAllMaterialExpressions*` 在遍历时删除集合，会留下部分旧节点。本轮生成器改为先取得节点列表快照再逐个删除；清空后验证无残留，生成后验证数量、函数输入名唯一。保留旧 V2 创建入口也修正同一问题。

新增 C++ 文件改变 unity 编译顺序后暴露了旧浏览器函数 `LoadLibrary` 与 Windows 宏同名的问题，已将该内部函数及调用点统一改名为 `LoadAssetLibrary`；浏览器行为不变。全部修改保留在工作区，未提交或推送。

## 还原范围

这是 UE 原生材质表达，并非游戏着色器的逐指令复刻。世界空间颜色投射/HSBC、高度分层、积雪顶面、HairMap 专用通道、眼球视差/动态瞳孔、植被风动、运行时皮肤定制以及水的纹理序列/泡沫/波纹仍未完整还原。水的原生深度和流动开关已提供，但不会猜测 DD2 的单位自动开启。

Detail 粗糙度、染色区域、眼睛和头发的响应仍有近似；未做游戏对照的画面验收或 GPU 性能对比。编译通过只能证明对应配置可用，不能据此宣称视觉完全一致或给出性能提升百分比。

2026-11-28 修正 Skin、Layered 两个家族的生成报告文件名。离线检查覆盖两个家族的 graph 和 compile 文件名，原有 8 项脚本测试通过。再次运行生成器会以母材质名写报告，已有 UE 资产无需迁移。本项修复不改变材质图或游戏接入标准。
