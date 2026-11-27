# 2026-11-28 RE2UE 审查修复

## 格式读取

UE 5.8 G004、Win64、NullRHI 下通过 6 项定向测试。损坏的 CHAIN2.17 LOD 路径被拒绝，空 RSZ 实例表给出原因，要求 PFB 的两个入口会拒绝 USER 容器。MDF 识别版本 10、32、40、45、51，并允许版本号后附平台或语言。JMAP26 按 112 字节头检查，偏移 72 的保留字段不再截短扩展段。

以 DMC5 实际预制体和链文件建立隔离副本，将预制体命名为 `.pfb.16.x64` 后，能够通过网格找到声明的链。该用例覆盖带后缀的匹配路径。原游戏文件保持只读。

测试为 `Formats.ChainBoundaries`、`Scene.Reader`、`ModelParts.OnimushaHead`、`Formats.MdfVersion`、`MotionMetadata.Jmap26Sections` 与 `OwnedChain.DMC5PlatformSuffix`，各项名称均以 `RE2UE.` 开头。本次修复既有格式与导入路径，游戏接入标准沿用现行版本。

## 场景与移动动画导入

用 DD2 实际场景和三切片数组贴图验证延迟读取。修复前，导入没有生成贴图，准备阶段的一条警告出现两次。修复后生成了三切片 UE 贴图，警告仅出现一次。另测了贴图不可读时保留场景几何，以及独立贴图导入。用例为 `RE2UE.Scene.DeferredTexture`、`RE2UE.Scene.TextureFailure` 和 `RE2UE.Import.TextureShapes.NativeAssets`。已有场景需要重新导入才能生成先前遗漏的贴图。

移动动画导入会在保存前确认动画序列已生成有效的压缩播放数据。`RE2UE.MotionFSM.RealImport` 使用 DD2 实际角色及 24 个动作片段通过。以上均为 NullRHI 检查，未进行画面对比。
