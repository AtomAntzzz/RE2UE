# RE2UE

UE 5.8 / Win64 编辑器插件：浏览 `.reassetlib` 索引和缩略图，从已经解压的 RE Engine 文件直接创建 UE 资产。

当前 DD2 接入包括普通 MESH / MPLY 全部源 LOD、V3 材质与 MR/MI 继承、MOTLIST / MOTBANK 骨骼动画、MOTFSM2 源状态图与 ch00 移动配置、CHAIN/CHAIN2 初步物理，以及带层级、模型和近似灯光的 SCN 独立关卡。另支持库浏览、PAK 提取与创建库。各功能的版本、实测范围和未还原项见 [DD2 当前覆盖记录](docs/re-engine-games/dd2-support.md)；不代表其他游戏或原游戏效果完整还原。

《鬼泣 5》Steam build 24901913 支持从 x64 游戏包提取模型、材质、纹理、动作、物理链、预制体和场景，并在 G004 打开尼禄移动演示关卡。真实样本、旧资产更新方式和源文件限制见 [DMC5 支持页](docs/re-engine-games/dmc5-support.md)。

《生化危机 4》重制版已在 Windows Steam Build 22377325 和 G004 / UE 5.8 上验证。资源浏览器选择 RE4，可检索本机正式库并导入模型、材质、动作、物理链与场景。在 G004 打开 `/Game/RE4Acceptance/Player/L_LeonMovement` 可运行里昂移动演示。版本、B01–B13 验收与已知的源文件限制见 [RE4 支持页](docs/re-engine-games/re4-support.md)。

开发和继续接入时先读 [AGENTS.md](AGENTS.md)，按任务进入对应资料。首轮范围与过程保留在 [历史实施记录](docs/implementation-progress.md) 中，不作为当前功能清单。

要求接入一款新游戏时，默认以 [新游戏交付标准](docs/re-engine-games/delivery-standard.md) 为最低范围：至少覆盖当前 DD2 的全部适用能力和验证深度，不能只做 mesh 后称整款游戏接入完成。后续新增格式或深化已有格式支持，必须同步提升该标准。历史要求与范围演进见 [DD2 跨对话盘点](docs/acceptance/2026-11-13-dd2-delivery-baseline.md)。

## 使用

1. 把插件放入项目 `Plugins/RE2UE`，同时安装 `AgentGraphTools`，编译 Development Editor；随附 `Content/Materials` 必须保留。编辑器的 PATH 须包含 Node.js，在 `AgentGraphTools/Tools/GraphLayout` 执行一次 `npm ci --ignore-scripts --no-audit --no-fund` 安装锁定的 ELK 依赖。
2. 在 **Window** 菜单的 **Get Content** 分组打开 **RE Asset Browser**，也可运行编辑器命令 `RE2UE.Open`。Add 支持在线下载 DD2 索引或安装本地 `.reassetlib`。
3. 选择“绑定已有目录”，填写游戏 DD2、平台 stm、解压根目录（其下有 `natives/stm`）和项目内 ImportRoot。
4. 搜索并选择资源。Validate 检查来源和必需依赖；Import 自动做相同必要检查，无需先 Validate。
5. Import 在 ImportRoot 下保留原目录；从工具栏使用 Flat Import 时需先确认目标目录，主资产和新依赖都会写入所选目录。拖入内容浏览器时沿用放下资源的目录。拖入原生 Content Browser 后也可以选这两种模式，菜单显示最终目标。

Import、Flat Import 和拖放共用同一个导入窗口。单选直接显示该格式的选项；混合选择可在“通用”和各格式页签之间切换，需要补充设置的页签会标出警告，窗口底部会列出原因。填写完成后，点“导入”或按回车确认。“替换已有资产”每次打开都默认勾选。已有依赖默认跟随主资产覆盖，也可选择保留已有依赖，例如重建模型时保留已经调过的材质。点“导入”会记住该格式的常用设置；具体资产、动作片段和场景节点只用于本批。

| 导入对象 | 窗口里可调整的内容 |
| --- | --- |
| MESH、STMESH | 共用骨架、将蒙皮网格作为静态网格导入、LOD 数量、独立阴影网格、材质处理方式（导入材质、仅绑定已有材质、跳过材质）、贴图与构建设置。单选网格可指定同目录的变体 MDF。选择共用骨架后，窗口先核对骨名和父子关系。 |
| MDF2 | 单选时可勾选材质记录，收起列表后可查看已选数和总数，也可调整引用贴图的导入、高清来源和压缩。 |
| TEX | 高清流式来源、颜色空间、压缩方式和多级纹理生成。 |
| MOT、MOTLIST、MOTBANK | 动画骨架、动作片段、源动作数据、根运动和采样帧率。片段列表显示帧数、源帧率和所选骨架的兼容性。单个 MOT 可指定源帧范围；支持的玩家动作库可切换为角色移动配置。 |
| MOTFSM2、FSMV2 | 普通状态机保留源图和引用。支持的 ch00 可只保存源图，或指定角色网格、移动速度和上半身混合骨骼，生成可操控角色。 |
| CHAIN、CHAIN2 | 目标网格、可搜索的链组、各组与目标网格的骨骼匹配结果、生成或挂载物理资产、后处理动画蓝图和模拟参数。 |
| SCN、PFB | 搜索和勾选场景子树、展开嵌套场景、导入网格和灯光、指定依赖目录、碰撞和灯光移动性。 |

MOTLIST / MOTBANK 导入可播放动画时选择已有角色 Skeleton。MOTBANK 展开所引用的动作列表，每个兼容动作生成 AnimSequence；重复引用保留独立输出。提取会补充 MOTLIST、UVAR 和 JMAP 依赖，已解析元数据、动作树、空动作和未绑定曲线保存为 `ML_` 源数据资产；仅有这些数据的源可不选 Skeleton。`ML_` 可在 Details 中查看 JSON，不是运行时动画库；未绑定曲线不生成动画。当前不执行动作库的选择、混合、变量或骨骼映射规则。旧资产需 Override 重导（或换目录），详见[离线支持与验收](docs/acceptance/2026-11-17-motion-offline.md)；游戏行为采集与 UE 规则对照见 [TODO](docs/TODO.md)。

MOTFSM2 导入保留节点、条件、动作参数和引用到 `FSM_` 数据资产。DD2 的 `appsystem/ch/ch000/motionfsm/ch000000.motfsm2` 另提供 ch00 移动配置：选择兼容 Skeletal Mesh，生成 24 段动画、两个 Blend Space、可编辑 `ABP_Locomotion` 和 `BP_LocomotionCharacter`。普通地面移动、通用持武器姿态、跳跃与落地可运行，但不自动翻译游戏 action 代码。WASD 移动，鼠标横向转身，Ctrl 慢走，Shift 前向冲刺，Space 跳跃，Q 切换持武器姿态。已有生成图需要保留编辑，重新生成请换目录；不支持原位 Override 图。详见 [MOTFSM2 与移动配置验收](docs/acceptance/2026-11-13-motfsm-locomotion.md)。

结果窗口按请求资源计数。展开一项可查看实际执行阶段、阶段内进度、依赖、生成路径和诊断。取消剩余项会保留当前项及其最终结果。关闭窗口后任务仍继续。新建失败会清理本次产物；覆盖失败明确报告已修改/已保存对象，不能保证恢复覆盖前内容。

“更多操作”可以重检、打开已导入的 UE 资产，或显式导入并放置网格（面板默认当前关卡原点；接口可指定变换）。关卡改变时保留导入资产但不放置。

## 自动化

移动配置生成器与 `create_materials.py`、`create_surface_materials.py`、`create_surface_materials_v3.py` 已接入统一图表布局：按真实节点大小、连线方向及功能组排列，完成后沿原流程保存。布局依赖只用于有 Slate 界面的编辑器生成阶段，游戏运行不依赖 Node/ELK。缺依赖会明确报错，不退回固定列数网格。已有资产不会因打开或保存而自动重排；这项改动不要求以后每次导入增加截图或验收报告。范围、旧资产整理方式与本次测试见 [布局接入记录](docs/acceptance/2026-11-14-graph-layout.md)。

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
