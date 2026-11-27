# 2026-11-28 RE2UE 审查修复

## 格式读取

UE 5.8 G004、Win64、NullRHI 下通过 6 项定向测试。损坏的 CHAIN2.17 LOD 路径被拒绝，空 RSZ 实例表给出原因，要求 PFB 的两个入口会拒绝 USER 容器。MDF 识别版本 10、32、40、45、51，并允许版本号后附平台或语言。JMAP26 按 112 字节头检查，偏移 72 的保留字段不再截短扩展段。

以 DMC5 实际预制体和链文件建立隔离副本，将预制体命名为 `.pfb.16.x64` 后，能够通过网格找到声明的链。该用例覆盖带后缀的匹配路径。原游戏文件保持只读。

测试为 `Formats.ChainBoundaries`、`Scene.Reader`、`ModelParts.OnimushaHead`、`Formats.MdfVersion`、`MotionMetadata.Jmap26Sections` 与 `OwnedChain.DMC5PlatformSuffix`，各项名称均以 `RE2UE.` 开头。本次修复既有格式与导入路径，游戏接入标准沿用现行版本。

## 场景与移动动画导入

用 DD2 实际场景和三切片数组贴图验证延迟读取。修复前，导入没有生成贴图，准备阶段的一条警告出现两次。修复后生成了三切片 UE 贴图，警告仅出现一次。另测了贴图不可读时保留场景几何，以及独立贴图导入。用例为 `RE2UE.Scene.DeferredTexture`、`RE2UE.Scene.TextureFailure` 和 `RE2UE.Import.TextureShapes.NativeAssets`。已有场景需要重新导入才能生成先前遗漏的贴图。

移动动画导入会在保存前确认动画序列已生成有效的压缩播放数据。`RE2UE.MotionFSM.RealImport` 使用 DD2 实际角色及 24 个动作片段通过。以上均为 NullRHI 检查，未进行画面对比。

## 收藏与资源库缩略图

首次打开没有收藏文件的项目仍可创建收藏。已有文件读坏时，界面提示修复并重新打开浏览器，此时编辑不会覆盖原文件。正常编辑先把完整内容写入同目录的临时文件，替换成功才更新内存；只读目标的写入失败会反馈给调用者。原有收藏沿用相同的路径和 JSON 格式。

创建资源库时，预览和打包各枚举一次 JP2 目录。语言变体共用的图片只计一次，预览后新加的图片会在打包时重新发现。通过 `RE2UE.UI.CollectionPersistence`、`RE2UE.UI.BrowserSources` 和 `RE2UE.Library.Creation.ThumbnailRoundTrip`。覆盖损坏文件保留、编辑成功后重载、写入失败时保留原状态，以及缺图目录、共享缩略图等情况。
