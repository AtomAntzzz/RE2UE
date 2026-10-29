# 首轮实施记录

用户已批准 S1–S12，连续执行 T1–T8。实现已接通，最后的原生拖放和交付审查仍在进行。

- T1/T2：独立仓库与 G004 链接；真实 ZIP/JP2、BC7、全库索引、安装替换保护、缓存及原生虚拟目录转换通过。武器缩略图透明背景和朝向已在窗口检查。
- T3：真实在线 DD2 下载和中途取消通过（test-19-network），旧库保留、临时文件删除。目录树、查询、筛选、绑定、下载/本地安装、任务结果接入；3.2/3.3 保持禁用。全库 239,411 条，40 次查询和排序 p95 56.9 ms，热索引读取 1.16 秒；原生窗口观察加载 1.59 秒。滚动帧时间尚待记录。
- T4：来源/检查状态、依赖解析、文件时间和大小缓存、绑定与库安装失效、队列、取消、反射及控制台入口已实现。test-49 验证准确后缀、缺必需 streaming、未知/不支持/未配置、混合结果。配置采用 UE 原生 FConfigFile；单独文件需显式注册为可写。
- T5：MESH/MDF/TEX 与异常边界通过。DD2 `.240423143` 子网格记录 28 字节，旧 `.231011879` 的 24 字节不能混用。test-22 比较独立解析器的全部 LOD0 位置/法线/UV/拓扑/材质名/骨矩阵；BC7 BGRA 最大字节差 0。
- T6：实际保存 A StaticMesh 和 B SkeletalMesh/Skeleton、材质与纹理；渲染三角形 9,199 / 4,352，B 4 骨骼。原生编辑器已重开两者并看到纹理表面、正确朝向和尺寸。test-45 起使用 UPoseableMeshComponent 计算全部渲染顶点的真实蒙皮，移动 Main 骨骼及恢复姿态误差小于 0.01 cm，权重和误差小于 1e-4。
- 母材质：用 G004 MaterialEditingLibrary 创建插件内 NRMR/NRRA 两个母材质及两张自行生成的中性打包贴图；AgentGraphMaterialLibrary 查询编译错误均为 0。游戏图像只生成在验收工程内，未纳入插件。
- T7：原路径和 Flat A+B 混合批量保存通过；两模式映射并存。Override 关闭保留主资产、复用兼容依赖而不要求其源仍存在；开启时保留对象引用并更新。类型冲突阻塞。新建失败清理、文件保存失败、覆盖失败保留对象并报告、解析后取消及主资产之间取消通过。直接调用 UAssetImportData::Update()，允许引擎原生 MD5。
- T8：UI 实际按钮成功导入 B 到 UIOriginal；原生窗口复开资产与来源/映射持久化已验证。已发现并修复 Content Browser 传入虚拟路径导致拖放拒绝的问题，原生虚拟路径自动化测试通过，实际拖放复测待做。显式放置成功、复用放置、失败不放置及关卡改变不放置通过 test-49。

最新完整测试 build-49 / test-49：22 项通过（21 无警告、1 故障注入带预期警告）。在线测试本次跳过，以 test-19-network 的真实执行为证据。G004 启动时已有 RPGFramework 属性初始化日志错误，不属于 RE2UE 测试失败。

## 坐标及材质决定

方向映射 `(RE x,y,z) -> (UE z,x,y)`；位置乘 100，骨骼局部矩阵作同一基变换。独立参考图与数据在本机 `.superpowers/reference/coordinate-reference.*`；源 +Y 向上，武器弓身转换后沿 UE +Z。A 范围约 `[-18.889,-35.773,-124.041]` 到 `[27.015,33.451,139.226]` cm；B 约 `[-4.088,-9.634,-46.591]` 到 `[11.396,9.634,46.591]` cm。

UE 几何法线约定要求交换源三角形第 2/3 顶点。UV 保持源值；独立 Blender 解析器翻转 V，比较时反转该处理。UE binormal sign 取源符号相反数；保留源法线、切线，不额外翻法线绿通道。

基础材质用 ALBD RGB、`1-A` 金属度；NRMR RGB 映射到 [-1,1]，A 粗糙度；NRRA A/G 重建法线、R 粗糙度、B 裁切。裁切/双面由 MDF 位决定。颜色 sRGB，打包数据线性，BC7 保留 alpha。Dirt、Detail、特殊着色与动态效果明确警告，不能视为游戏着色完全复刻。

首轮样本核心材质贴图均有 streaming，当前 DD2BasicV1 核心槽要求其存在；独立 TEX 支持仅基础文件。这不代表 DD2 所有材质都要求 streaming。

## 复现

在被忽略的 `scripts/Test.local.json` 指定 `source_root`；运行 `prepare_codec_fixture.py` 和 `prepare_reference.py <RE-Mesh-Editor 仓库>` 生成本机基准。参考解析器、texture2ddecoder 和 Python 均非插件运行依赖。`build.ps1 -ProjectRoot <G004>` 和 `test.ps1 -ProjectRoot <G004>` 读取工程配置。后者检查 JSON 的失败、未执行及完成数，包含 succeededWithWarnings，不能只看进程退出码。
