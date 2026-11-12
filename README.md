# RE2UE

UE 5.8 / Win64 编辑器插件：浏览 `.reassetlib` 索引和缩略图，从已经解压的 RE Engine 文件直接创建 UE 资产。

首轮验证范围是 DD2：MESH `240423143`、MDF `40`、TEX `760230703`，普通 LOD0 静态/骨骼网格、Skeleton、基础材质实例和 2D BC1/BC4/BC7 贴图。首轮不包含动画、全部游戏格式、完整特殊材质、PAK 解压或创建新库。详细证据与限制见 [实施记录](docs/implementation-progress.md) 和 [执行计划](docs/superpowers/plans/2026-10-29-re2ue-first-pass.md)。

后续接入范围见 [DD2 覆盖记录](docs/re-engine-games/dd2-support.md)。当前普通 MESH 与 MPLY 会把源文件的全部 LOD 导入同一个静态/骨骼网格资产；旧的 LOD0-only 资产需启用 Override 重新导入，详见 [LOD 验收记录](docs/acceptance/2026-11-12-mesh-lods.md)。

## 使用

1. 把插件放入项目 `Plugins/RE2UE`，编译 Development Editor；随附 `Content/Materials` 必须保留。
2. 在 Window 菜单打开 **RE Asset Browser**，也可运行编辑器命令 `RE2UE.Open`。Add 支持在线下载 DD2 索引或安装本地 `.reassetlib`。
3. 选择“绑定已有目录”，填写游戏 DD2、平台 stm、解压根目录（其下有 `natives/stm`）和项目内 ImportRoot。
4. 搜索并选择资源。Validate 检查来源和必需依赖；Import 自动做相同必要检查，无需先 Validate。
5. Import 在 ImportRoot 下保留原目录；Flat Import 把主资产和新依赖放进选定目录。拖入原生 Content Browser 后也可以选这两种模式，菜单显示最终目标。

Override 默认关闭：已有主资产跳过，兼容依赖复用，不比较内容哈希。开启则更新同类型对象，保留引用；类型不匹配和同批不同来源撞目标会阻塞。引擎来源信息直接使用 `UAssetImportData::Update()`，其原生 MD5 不做特殊绕行。

结果窗口逐项显示生成路径、警告和错误。关闭结果窗口不会取消任务；取消在解析后或主资产之间响应，已开始保存的主资产先完成。新建失败会清理本次产物；覆盖失败明确报告已修改/已保存对象，不能保证恢复覆盖前内容。

“更多操作”可以重检、打开已导入的 UE 资产，或显式导入并放置网格（面板默认当前关卡原点；接口可指定变换）。关卡改变时保留导入资产但不放置。

## 自动化

UI、命令与 Python 反射共用 `URE2UESubsystem`。命令输入明确的请求 JSON 文件，不读取窗口选择：

```text
RE2UE.Validate F:/Requests/validate.json
RE2UE.Import F:/Requests/import.json
RE2UE.Task <返回的任务 ID>
RE2UE.Cancel <任务 ID>
```

导入请求示例（AssetKeys 使用 Tooltip 中的完整键；平台/语言字段可能为空，不能省掉分隔符）：

```json
{
  "libraryId": "DD2",
  "bindingId": "DD2",
  "assetKeys": ["DD2|DD2|character/wp/wp05/009/wp05_009.mesh||"],
  "mode": "Flat",
  "flatTarget": "/Game/RE2UEAcceptance/Example",
  "bReplaceExisting": false
}
```

Python 仅为可选调用入口，浏览与导入本身由 C++ 实现：

```python
import unreal
service = unreal.get_editor_subsystem(unreal.RE2UESubsystem)
request = unreal.REOperationRequest()
request.library_id = "DD2"
request.binding_id = "DD2"
request.asset_keys = ["DD2|DD2|character/wp/wp05/009/wp05_009.mesh||"]
request.mode = unreal.REImportMode.FLAT
request.flat_target = "/Game/RE2UEAcceptance/Example"
request.replace_existing = False
task_id = service.start_import(request)  # 查询用 service.get_task(task_id)
```

本机库和绑定位于 `%LOCALAPPDATA%/RE2UE`。项目内偏好、验证缓存、映射和任务报告位于 `Saved/RE2UE`，不提交机器路径。库更新/配置或源文件时间与大小改变后验证缓存失效，缓存不作为覆盖前提。

## 开发与验证

脚本读取项目 `.ue-py-config.json` 中的 `engine_root`、`project_root` 和 `project_name`。本机 `scripts/Test.local.json` 填写 `source_root`，该文件被 Git 忽略。独立参考数据准备方法见实施记录。运行：

```powershell
./scripts/build.ps1 -ProjectRoot F:/UEProject/G004
./scripts/test.ps1 -ProjectRoot F:/UEProject/G004
```

测试向 `/Game/RE2UEAcceptance`、项目 Saved 隔离夹具，以及测试结束删除的专用 RE2UERefreshTest 库安装夹具写入，不改写游戏来源文件。在线下载测试需显式设置环境变量 `RE2UE_RUN_NETWORK=1`，普通测试会跳过联网。自动化报告在 `Saved/Tests/index.json`。
