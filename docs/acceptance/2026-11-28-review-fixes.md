# 2026-11-28 RE2UE 审查修复

## 格式读取

UE 5.8 G004、Win64、NullRHI 下通过 6 项定向测试。损坏的 CHAIN2.17 LOD 路径被拒绝，空 RSZ 实例表给出原因，要求 PFB 的两个入口会拒绝 USER 容器。MDF 识别版本 10、32、40、45、51，并允许版本号后附平台或语言。JMAP26 按 112 字节头检查，偏移 72 的保留字段不再截短扩展段。

以 DMC5 实际预制体和链文件建立隔离副本，将预制体命名为 `.pfb.16.x64` 后，能够通过网格找到声明的链。该用例覆盖带后缀的匹配路径。原游戏文件保持只读。

测试为 `Formats.ChainBoundaries`、`Scene.Reader`、`ModelParts.OnimushaHead`、`Formats.MdfVersion`、`MotionMetadata.Jmap26Sections` 与 `OwnedChain.DMC5PlatformSuffix`，各项名称均以 `RE2UE.` 开头。本次修复既有格式与导入路径，游戏接入标准沿用现行版本。
