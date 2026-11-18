# 三游戏固定资源库的 41 条非动画失败项

原始 155,590 项全库验证中有 43 条失败。下列 41 条保持原 key 和复验结果，其中荒野 20 条、鬼武者 12 条、PRAGMATA 9 条。另 2 条是鬼武者动作。当前独立库另外恢复了荒野的 3 个系统模型，均已实导、保存、重载；本次重新核对其安装包的 SHA256 与交付记录一致。[安装说明及资源路径](2026-11-18-mhw-system-models.md) · [43 条固定 key 和复验结果](evidence/2026-11-18-mhw-system-models.json)

以下按目录行列出。CHAIN2 的组数和节点数取自源二进制；19 个链文件均与当前优先级最高的 PAK 内容逐字节相同。有设置、碰撞或链接的源仍可能没有可生成骨链的节点。[源文件字段和逐文件 SHA256](evidence/2026-11-18-empty-chain-sources.json)

## 荒野

| 原库相对路径 | 逐项核对及处理 |
| --- | --- |
| `art/model/character/ch01/000/0/016/ch01_000_0016.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 1 / 0。无骨链可生成。 |
| `art/model/character/ch01/900/0/004/ch01_900_0004.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/character/ch01/900/0/005/ch01_900_0005.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/character/ch03/069/001/4/ch03_069_0014.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 3 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/character/ch05/026/2000/ch05_026_2000.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/character/ch05/036/1000/ch05_036_1000.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/item/it06/00/0000/it0600_0000_1.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/item/it55/10/0023/it5510_0023_0.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/character/ch03/061/000/4/ch03_061_0004.mesh` | 源数据在 0x316a20 处骨骼权重全零，未取得正确骨绑定，保留拒绝。 |
| `art/model/item/it83/17/0000/it8317_0000_1.mesh` | 源数据在 0x8940e4 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 |
| `art/model/item/it85/76/0000/it8576_0000_0.mesh` | 源数据在 0x86458 处骨骼权重全零，未取得正确骨绑定，保留拒绝。 |
| `art/model/stagemodel/sm45/sm45_062/sm45_062_00.mesh` | 源数据在 0x1442cc 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 |
| `re_engine_library/vfx_library/mesh/mesh_liquid/splash00/mesh_capcom_liquid_splash00_24.mesh` | 源数据在 0xf5a94 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 32 个当前 PAK 的已知路径均无命中。 |
| `systems/develop/colorchecker_sphere.mesh.221108797` | 原混合库存在同名 MDF 版本歧义。当前 32 个 PAK 未找到这版旧模型，保留拒绝。 |
| `systems/develop/colorchecker_sphere.mesh.241111606` | 原混合库存在同名 MDF 版本歧义。当前版通过独立库导入并重载，可直接使用。 |
| `systems/effect/vfx_default_axis.mesh.221108797` | 原混合库存在同名 MDF 版本歧义。当前 32 个 PAK 未找到这版旧模型，保留拒绝。 |
| `systems/effect/vfx_default_axis.mesh.241111606` | 原混合库存在同名 MDF 版本歧义。当前版通过独立库导入并重载，可直接使用。 |
| `systems/rendering/materialeditor/st0000/sm00024_vfxlooktable_00.mesh.221108797` | 原混合库存在同名 MDF 版本歧义。当前 32 个 PAK 未找到这版旧模型，保留拒绝。 |
| `systems/rendering/materialeditor/st0000/sm00024_vfxlooktable_00.mesh.241111606` | 原混合库存在同名 MDF 版本歧义。当前版通过独立库导入并重载，可直接使用。 |
| `systems/develop/ground/debugsplatindex.tex` | 源图像数量为 0。32 个当前 PAK 的两种已知后缀及对应 streaming 路径均无命中，保留拒绝。 |

## 鬼武者

| 原库相对路径 | 逐项核对及处理 |
| --- | --- |
| `art/model/character/ch0/ch010_00/20/ch010_00_20.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/character/ch0/ch031_00/01/ch031_00_01.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 2 / 0 / 3。无骨链可生成。 |
| `art/model/character/ch0/ch031_00/02/ch031_00_02.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 2 / 0 / 3。无骨链可生成。 |
| `art/model/character/ch0/ch033_00/40/ch033_00_40_event_00.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 2 / 13 / 1 / 0。无骨链可生成。 |
| `art/model/character/ch0/ch033_50/40/ch033_50_40.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 1 / 0。无骨链可生成。 |
| `art/model/character/ch0/ch040_00/00/ch040_00_00.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/model/character/ch0/ch040_50/00/ch040_50_00.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 2 / 0 / 1 / 0。无骨链可生成。 |
| `art/model/character/ch1/ch106/10/41/ch106_10_41.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 2 / 2 / 2 / 0。无骨链可生成。 |
| `art/model/character/ch2/ch210/14/30/ch210_14_30.chain2` | 源含 0 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/vfx/resources/_mesh/_category/enemy/em504/19_em504_700_chain2.chain2` | 源含 1 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/vfx/resources/_mesh/_category/enemy/em510/19_em510_010_chain2.chain2` | 源含 1 组、0 节点，设置 / 碰撞 / 风 / 链接数为 1 / 0 / 0 / 0。无骨链可生成。 |
| `art/vfx/resources/_mesh/_category/enemy/em500/19_em500_701.mesh` | 源数据在 0x174b10 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 |

## PRAGMATA

| 原库相对路径 | 逐项核对及处理 |
| --- | --- |
| `character/ch/ch01/ch0150/40/ch0150_40.mesh` | 源数据在 0x4a69ec 处骨骼权重全零，未取得正确骨绑定，保留拒绝。 |
| `character/ch/ch05/ch0545/01/ch0545_01.mesh` | 源数据在 0x1cb20c 处骨骼权重全零，未取得正确骨绑定，保留拒绝。 |
| `character/ch/ch62/ch6200/00/ch6200_00.mesh` | 源数据在 0xda8ee8 处骨骼权重全零，未取得正确骨绑定，保留拒绝。 |
| `character/ch/ch81/ch8100/10/ch8100_10.mesh` | 源数据在 0x5c011c 处骨骼权重全零，未取得正确骨绑定，保留拒绝。 |
| `environment/sm/sm3x/sm32/sm32_041/sm32_041_00.mesh` | 源数据在 0x1e9cac 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 |
| `environment/sm/sm3x/sm33/sm33_029/sm33_029_00.mesh` | 源数据在 0x41e06c 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 |
| `environment/sm/sm3x/sm33/sm33_057/sm33_057_00.mesh` | 源数据在 0x129f60 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 |
| `environment/sm/sm3x/sm36/sm36_040/sm36_040_00.mesh` | 源数据在 0xd33c0 处含非有限 UV，未取得正确纹理坐标，保留拒绝。 |
| `item/model/it02500/wp2700/00/wp2700_00.mesh` | 源数据在 0xb7a60 处骨骼权重全零，未取得正确骨绑定，保留拒绝。 |

三款游戏的异常模型均有源数据证据。PRAGMATA 八项和另外两个模型的三角引用、包版本与原始位型已有逐项记录。荒野的原始样本与更新来源的复验记录按各自来源保留。[PRAGMATA 八项](2026-11-18-pragmata-mesh-refusals.md) · [鬼武者及 PRAGMATA 各一项](2026-11-18-additional-mesh-refusals.md) · [模型源字段](evidence/2026-11-17-mesh-remaining16.json) · [荒野当前包和两个无命中项](2026-11-18-mhw-system-models.md)
