# STMESH 业务入口验收（2026-11-17）

`RE2UE.Stmesh.Pipeline` 已于 04:07:39 UTC 在 G004 / UE 5.8 实际 Editor 通过，三游戏各一份真实 STM8 经普通 Prepare(decoded) → 目标规划 → ImportPrepared 生成并保存原生 StaticMesh。格式布局、508 文件独立读取与边界证据见[三游戏网格报告](2026-11-17-three-game-mesh.md)；本报告只说明业务入口与三份实际产物。

## 已接入的入口

- 新建库默认白名单、模型目录分类；现有用户库需要在库维护中加入 `stmesh`，不自动改写已有包。
- 浏览器模型图标、模型缩略图占位及 Import and place 菜单；缩略图生成分发到 ReadStmesh。
- Prepare/Validate、流送伴随文件缓存、MDF 匹配、材质版本清空、导入目标与 Keep Existing 逻辑、StaticMesh 发布。
- PAK 选择提取及 streaming/MDF/材质依赖匹配；SCN/PFB 资源关联也识别 stmesh。
- 已知 via.render.Mesh 的明确 `.stmesh` 资源路径、场景依赖准备和延迟重读；没有猜测未知 RSZ 组件布局。另已找到1份Oni真实SCN使用via.speedtree.SpeedTreeV8（24b89299/45b472cd），精确字段13/14已接静态STMESH/MDF；43样本Oracle已验证新增场景的25节点/7Mesh及精确资源路径。实际SCN任务3C1C731444652D9C3441F686926A810B已完成并保存25节点/7Mesh（含1STMESH），树木已有真实RHI基础色图（含原三槽材质）而独立重载也已精确通过；完整照明仍未核对，详见[场景报告](2026-11-17-three-game-scene-chain.md)。三份Pipeline仍仅为独立模型实导，不替代SCN实导。

## 实际结果

| 游戏 | 源模型 | 原生 LOD | 源材质槽 |
| --- | --- | ---: | ---: |
| MHW | `sm33_039_01.stmesh.241111606` | 6 | 2 |
| OnimushaWOTS | `sm11_0050_00.stmesh.260209350` | 6 | 2 |
| PRAGMATA | `sm16_010_00.stmesh.251008524` | 2 | 1 |

测试检查独立 REasy 期望中的各 LOD 源顶点/三角形数、原生 RenderData 各 LOD 三角形数、原始材质槽名和实际保存文件。三份源均无骨架，输出为 StaticMesh。输出根：`/Game/RE2UEAcceptance/Stmesh_1DE9DCF0476DD27EBF5362BE08B99DE0`；各游戏子目录内分别为 `SM_sm33_039_01`、`SM_sm11_0050_00`、`SM_sm16_010_00`。

日志 `F:/UEProject/G004/Saved/Logs/G004.log:23456` 记录 Success，原生结果在 `G004/Saved/RE2UE/Tests/StmeshPipeline/1DE9DCF0476DD27EBF5362BE08B99DE0/result.json`。完整来源、LOD 数量和输出路径已保存为[结构化证据](evidence/2026-11-17-stmesh-pipeline.json)。

复测环境变量为 `RE2UE_TEST_STMESH_PIPELINE=<本轮 work>/stmesh-pipeline.json`。未配置时测试明确提示未实导，不能把这种返回计作游戏验收。

## 保留的边界

MHW 实际有4组同目录同stem `.mesh` / `.stmesh` 并存，如 `art/model/item/it80/04/0000/it8004_0000_0`。现有目标命名都会得到相同 `SM_` 名；本次不改写旧 MESH 命名，沿用同一任务的目标冲突检查，以及保留已有资产时明确报告未核对来源的规则。同时保留两种来源时需使用不同导入目录，本次代表验证使用独立目录。

三份 Pipeline Success 不包含独立进程重载、可见 RHI 目测、原游戏效果对照，也不声称恢复风、LOD morph 或 Billboard 朝向。缩略图既有3条文案已移除过期 DD2 专属限制，并同步 en/zh-Hans archive；语言资源收集/编译由主代理统一执行。
