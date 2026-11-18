# 鬼武者 DLC 手甲和剑鞘的动作与配套骨架

2026-11-18，鬼武者 Steam build 24769601，G004 / UE 5.8。两个 DLC 的 20 个动作均已在各自装备模型上导入和独立重载。14 个源动作包含变化，14 个在对应 UE 装备骨架上均测到变化；另 6 个源动作为常量姿势，UE 采样也保持不变。[源、PAK、UE 任务与逐动作采样](evidence/2026-11-18-onimusha-dlc-motion-owners.json)

**本机可使用的交付**位于 `F:/Reverse/REEngine/output/ONIMUSHA-DLC-Motion-20261118/`。RE Asset Browser 可本地安装 `ONIMUSHA_DLCMotionOwners_20261118.reassetlib`，绑定同目录的 `Extracted`。库 SHA256 为 `0eb30947c80c9f36363edd218b6b15f807d94681689617eb6c6768c1a369fd71`。G004 已保存的装备模型和 20 个动画位于 `/Game/RE2UE/ThreeGameAcceptance/DLCMotionOwners/gauntlet` 及 `/Game/RE2UE/ThreeGameAcceptance/DLCMotionOwners/sheath`，剑鞘模型在该目录下的原始资源子目录。

## 找到实际使用这两个 bank 的装备

[上一轮动作验收](2026-11-18-motion-source-reloads.md)在玩家身体骨架生成 8+12 个序列，但压缩动画五点采样均未见变化。此次逐字段解码普通及高清四个 PFB 的 `via.render.Mesh` 和 `via.motion.Motion`，并独立核对 PFB 与当前胜出 PAK 字节。普通手甲 PFB 同时引用 `@Art/Model/Character/ch0/ch001_32/60/ch001_32_60.mesh` 和 `ch001_32_60.motbank`；普通剑鞘 PFB 同时引用 `Art/Model/Item/it0/it000_0230/it000_0230_10.mesh`、`it000_0230_10_A.mdf2` 和 `it000_0230_10.motbank`。高清剑鞘指向另一模型，本轮交付使用普通 PFB 的组合。

按这两组明确引用及 MDF 纹理表查 25 个当前 PAK，原生提取 `RE2UE.UI.GameExtractorActualGames` 已通过。2 MESH、2 MDF、40 基础 TEX、24 streaming TEX、2 MOTBANK、2 MOTLIST，共 72 个文件、115,797,884 字节，全部与独立解码逐字节相同。原生提取产物经再次核对后放入新的独立目录和库，保持原游戏及既有源库。两模型分别来自 `re_dlc_stm_3935760.pak` 和 `re_dlc_stm_3935660.pak`。

## 导入、重载和数值

- 手甲模型和 bank 均在 Flat 模式实导。8 个序列含 4 个变化动作、4 个常量姿势；变化动作在装备骨架上分别有 26、26、2、2 个局部骨姿发生变化。8 个动作仍明确报告目标装备省略 50 个源骨分支，前四个各跳过 11 条轨道、后四个跳过 0 条。
- 剑鞘模型首次 Flat 导入因不同源映射到同名目标遭拒，改为 Original Path 后生成配套 SkeletalMesh 和 Skeleton。以此骨架导入其 bank，12 个序列中 10 个各有 1 个局部骨姿变化，另 2 个为常量。模型报告精确同名 MDF 缺失、通过材质名匹配 `_10_a.mdf2` 和材质近似；对应材质名与普通 PFB 的显式引用一致。
- 两个模型和两个 bank 共 4 次带诊断通过，另保留首次 Flat 失败 1 次，未执行/取消 0 次。新进程 PID67120 从两个导入进程的结果重载 63 份资产，包括 2 个模型、2 个骨架、2 个 ML_、20 个动画和 37 份材质/贴图输出。两个源 JSON 哈希、每段时长及目标骨架一致。

独立 MOT 解码先按源关键帧区分变化与常量，再对 20 段 UE 压缩动画逐骨取五点姿势。另对每段至少一个由源轨道选出的实际骨和键做数值对照：共 14 个位移键、20 个旋转键，最大位移单分量差约 0.00000036 cm；四元数归一化并取最短角后最大旋转差约 0.148°。这是抽取的关键帧误差，未遍历全部键，也未采集游戏实机装备效果。用户已生成的身体骨架动画可保留，使用装备骨架的新结果需从以上独立目录打开或显式重导。

本轮为 B04、B07、B08 既有能力的实际装备验收，标准维持 R17。配套资源应由组件字段或其它真实归属证据确认；仅凭生成序列、骨数或名字重合不足以认定装备动画已动。已在本机 onboarding skill 的动画参考补充此复核方法，个人文件位于仓库提交之外。
