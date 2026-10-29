# DD2 首轮覆盖记录

范围：DD2（解压文件的 Steam build 未知）× 两组既有样本 A/B × 读取与 UE 导入 × MESH 内部 230517984、外部 240423143，MDF40，TEX760230703 × 计划 evidence/2026-10-29。

来源根由 scripts/Test.local.json 的 source_root 设置（测试脚本传入 RE2UE_TEST_SOURCE_ROOT），插件使用用户的本机绑定，不内置机器路径。

## 当前证据

- 已验证：真实库包索引、JP2 引擎解码、已盘点纹理的 BC7 mip 经 Oodle 解码；对应自动化日志在实施记录中。
- 既有独立解析和样本库存复用计划中的证据，不重新盘点、不逐阶段重新哈希。
- A/B 的 MESH/MDF/TEX 插件解析、坐标转换、原路径/Flat 导入、保存重开与原生编辑器显示已验证。A 为 StaticMesh（9,199 三角形），B 为 SkeletalMesh/Skeleton（4,352 三角形、4 骨骼）；真实蒙皮姿态/恢复误差小于 0.01 cm。
- 只声明上述样本、版本及 DD2BasicV1 基础材质范围的导入支持。特殊着色保持警告；全游戏资源不在该支持声明内。最终验收与环境限制见 docs/acceptance/2026-10-29.md。

## 参考与边界

主要参考 fmt_RE_MESH-public-main 的已记录提交；拆分版仅用于核对布局差异。格式实现依据样本字节、字段解释和独立解析输出重新编写 C++，不复制 GPL 源码或节点实现。RE-Mesh-Editor 仅为进程外比较工具。暂不发布插件或作整体许可证声明。

排除：其他游戏、动画、额外 LOD、Morph、MPLY、完整皮肤/毛发、写回 RE 与游戏运行时验证。010 Editor 和 Binary Template 不在本次实现范围。新的插件没有既有其他游戏支持需要回归；所有已建立的 RE2UE 自动化测试作为回归集。
