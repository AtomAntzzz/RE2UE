# 荒野三个系统模型的当前版本与固定库 43 项复验

2026-11-18，UE 5.8 / Win64。荒野 Steam build 25921695。可独立安装的新目录在本机 `C:/Users/14382/Documents/Codex/2026-11-17/re2ue-re-steam-worktree/outputs/MHWILDS_SystemModels_20261118.reassetlib`，2,123,170 字节，SHA256 `2bbf65d3660dfb46593ca9f6b50c479f94866f421819d3660f1c301c94279e0f`。在 RE Asset Browser 本地安装该文件，绑定已解包目录 `F:/Reverse/REEngine/MHW`，选择有效的 `/Game/...` 导入目录。本机已有模型可直接在 G004 的 `/Game/RE2UE/ThreeGameAcceptance/MHWILDS/SystemModelsVerified20261118` 打开。交付包使用独立库名，用户原生 Editor 中的原库未替换。

## 当前包解除了哪些问题

三个系统模型的同名 MDF 同时有 32、45 两种后缀，其对应模型同时有 221108797、241111606 两个版本。此前已逐一核对 32 个 PAK，当前版本分别是 MDF 45 和 MESH 241111606，数据与磁盘一致。独立目录已有这个选择。[上次目录及依赖验收](2026-11-18-mhw-dependency-reimport.md)

新进程先验证、实导三个当前模型，其中色卡球和材质查看表的五个槽仍报 `NullNormal.tex` 版本歧义。本轮按当前 32 个 PAK 精确查询旧版、当前版和两条 streaming 路径，仅 `natives/stm/systems/rendering/nullnormal.tex.241106027` 命中 `re_chunk_000.pak.sub_000.pak`。248 字节解码结果 SHA256 为 `33bcfe489d02057380d85939d76b488a646fb0f55a303e2ec3c5e7accbc89a4b`，与解包目录一致。

新库从上轮原生验收保留的 192,833 行、SHA256 `336cd41381fffde7ecd1ec1491df0721753b14892787aeffb54a7d9afea9a859` 的副本生成，只去掉 `systems/rendering/nullnormal.tex.143221013` 一行。其余目录行及 ZIP 内其他文件内容逐字节一致，现有 192,832 行。此核对覆盖上述指定资源。原混合库 SHA256 `dc19329d36eb22791b0ee9a17f7514841ed9781c1aeca6ac4d44de1d564528b4`。

## 新库验收

使用 G004 独立 Editor 进程和新库名验证，三 MESH、三 MDF 共 6/6 通过 Validate，3/3 模型实际导入，去重后 16 个 UE 资产。两个阶段均为带材质近似诊断的可用结果，完整无诊断、失败和取消均为零。五个受影响槽的 SourcePath / DefaultMaterialSlot 均已消失。轴模型保留 VFX Unlit 的 SurfaceApproximation，三个模型均保留 ApproximateMaterial。

| 模型 | 重载 LOD / 材质槽 | 重载绑定 |
| --- | --- | --- |
| colorchecker_sphere | 1 / 2 | 两个 MI 均绑定 T_Linear_nullnormal |
| vfx_default_axis | 1 / 1 | VFX 轴贴图，Unlit 母材质 |
| sm00024_vfxlooktable_00 | 1 / 3 | 三个 MI 均绑定 T_Linear_nullnormal |

保存进程 PID62652，独立重载 PID30556。逐项加载任务列出的输出、模型槽和 MI → MR → 母材质关系。独立 D3D12 / SM6 的 `RE2UE.Materials.RealCompiledInstances` 通过一次，6 个 MI、2 个 MR 均核对，两个 shader map 在本机平台值 49 / 质量值 4 分别有 60、24 个编译 shader，均可渲染。此次未对照原游戏画面。

独立验证进程使用 Codex 的 Windows AppData 文件视图。初次对照读取该视图既有的 192,827 行副本；最终验收使用上述独立名称、明确哈希的新包。首次绑定缺少导入根目录，服务明确返回 Unconfigured；填入有效的来源及导入根目录后，重新读回绑定并从头使用新库完成验收。用户现有资产如需采用这一材质版本，应从新库重导对应模型。[逐项结果、源包记录、库哈希与 shader 检查](evidence/2026-11-18-mhw-system-models.json)

## 原固定库仍有 43 项失败

新进程按历史原 key 强制复查 43/43 项，各条目的结果和完整诊断均与上次相同。按原集合，荒野 20 项失败、鬼武者 14 项失败、PRAGMATA 9 项失败，0 取消。该集合仍为 155,547 Validated / 155,590 总项。荒野原库三模型的当前、历史版本各三条，原混合目录仍有歧义；新独立库验收的三个当前版本及三个 MDF 单列。原版三个历史 mesh 没有从当前 PAK 找到配套原始来源。本轮没有依据改变混合库的自动选择规则。[原固定集合说明](2026-11-18-three-game-texture-shapes.md)

对原失败中的 `debugsplatindex.tex` 和 `mesh_capcom_liquid_splash00_24.mesh`，本轮还在全部 32 个当前 PAK 检查目录中该类型的两种已知后缀及对应 streaming 路径，八个精确路径均无命中。保留历史坏输入与拒绝结果。其余 35 项是无可导入组的链、异常模型或骨身份冲突，未得到可用于恢复的新字节证据。该次工作交付已有能力下的新库和实际资产，交付标准 R17 及通用接入规则无新增。
