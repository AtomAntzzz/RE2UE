# DD2 MOTBANK 接入

用户确认继续 DD2 的完整流程：浏览、提取依赖、Validate、选择已有 Skeleton 导入动画。

## 设计

沿用 MOTLIST 的动作解析、骨架检查、AnimSequence 生成、Override 和逐动作映射。MOTBANK 是引用容器，不生成新的运行时资产类型；保留 bank 条目序号与原始身份字段，同一 MOTLIST 的重复引用不合并。命名包含 bank 条目序号，避免不同引用的动作互相覆盖。

独立 bank 资产和重做动画导入器没有现有调用需求，不采用。源 UVAR 和条目属性保留、提取，但不执行游戏变量、状态机或混合语义。坏容器失败；缺失或不支持的 MOTLIST 只影响该引用，零可用动作时失败。

版本范围：本机 DD2 的 MOTBANK4 → MOTLIST1057 / MOT993，游戏 build 未记录。独立扫描发现 301 个 bank、1695 个引用、4 个空 bank。旧 alphaZomega 模板未执行且不适用 v4 的计数偏移；以真实字节和独立解码核对。

## 实施与验证

1. Formats/REMotbankReader：解析 v4 头、24 字节条目、UTF16 路径；测试真实样本、空 bank、越界/截断/不安全路径。全体源样本与独立 oracle 比较。
2. Operations/REValidation、Import/REAssetBuilder、RE2UESubsystem：展开引用并保留身份、依赖和文件时间戳，复用动画导入。批量准备释放曲线，重读前核对所有依赖。覆盖缺失引用、重复引用、目标冲突、实导/重载、Override/补导。
3. REExtractionDependencies、库白名单、浏览器：提取 MOTLIST/UVAR/JMAP 引用，复用动画选项与图标，更新实际安装库并在 Editor 检查入口。
4. 编译，运行受影响格式/动画/提取/任务回归、全库 bank Validate；分别记录源解析、实导、保存重载、界面和渲染证据。更新验收与 DD2 摘要、技能知识，检查差异并按功能提交。

继续当前绑定 G004 的插件目录，初始工作区干净，未发现运行中的 Editor；不切换项目插件链接。由当前代理执行，完成后独立审查。

## 进度

- 已完成格式读取、引用展开、逐动作输出与映射、依赖提取、浏览入口及中英文提示。
- 301 个源容器与独立 oracle 对照，291 个有可读动作；实导 371 段兼容动画并在新进程重载，D3D12 姿态渲染通过。35 项相关自动化全部通过，含重复引用、缺依赖、Override/补导与来源变化阻断。
- 用户实际 Editor 的库白名单已更新，MOTBANK 分类 301 条，Validate 与 Skeleton 选择入口已目测；未重新提取已有源文件。
- 独立代码审查未发现可复现正确性问题；主审另清理重复类型条件。验收、当前支持摘要和接入参考同步更新，详见 [验收报告](../../acceptance/2026-11-13-motbank-import.md)。
