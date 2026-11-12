# DD2 SCN 独立关卡接入验收

范围：当前 DD2 提取库，SCN21 / RSZ16，MESH260421070、MDF51、TEX251211553；G004 / UE 5.8.4。游戏可执行文件 build ID 未独立记录。用户选择输出独立 `.umap`，本轮不声明还原原游戏运行逻辑。

## 已实现

- RE Asset Browser 可浏览、筛选、Validate 和 Import SCN，默认使用 UE World 图标。新库默认白名单包含 `scn`。
- 每个入口 SCN 生成 `L_<名称>` 关卡；保留对象名称、GUID、父子关系、局部位置/旋转/缩放、基础可见性和文件夹偏移。坐标与已有模型导入一致：`(-x,z,y)`、米转厘米。
- 展开引用的子 SCN；同一子场景可出现在不同文件夹，循环引用只停止当前递归分支并报告。缺失或损坏的子场景保留父节点。
- 静态/骨骼模型复用已有导入流程。同一个 mesh+MDF 组合共享资产；不同显式 MDF 组合使用不同模型与 MI 路径，避免同名材质覆盖。MI 继承 MR。
- 缺失模型或模型导入失败时保留节点并报告，不丢弃其余可用内容。未知 RSZ 布局仍明确失败，不猜测跳过无长度字段。
- 创建关卡时不切换或插入当前编辑关卡。Keep 保留已有目标；Override 可重建未打开的关卡，正在编辑的目标会明确提示先打开其他关卡。
- 纯 Validate 完成后释放场景与已解码依赖，避免批量检查持续保留所有模型数据。缓存签名已升级，旧的 SCN Unsupported 结果会重新检查。

## 验证结果

结构读取与实际导入分别统计，不能把前者当作全库完整场景还原率。

| 集合 | 结果 | 范围 |
| --- | --- | --- |
| 源文件结构读取 | 53,345 / 53,345 可读，0 失败、0 取消 | 416,626 个节点，153,734 个 mesh 组件，55,653 个子场景引用；见[格式报告](2026-11-13-scn-format.md) |
| 真实场景 Validate | 0 无警告、4 带警告可用、0 失败、0 取消 | 4 个独立入口；可用率 4/4，不代表材质/组件完全还原 |
| 真实场景实际导入 | 4 / 4 成功，0 失败 | 共 18 个节点、8 个模型组件；均带近似或未支持项 |
| 功能自动化 | 5 普通通过、1 带预期警告通过、0 失败、0 未执行 | Reader、Import、RealSamples、Dependencies、WhitelistSchema、BrowserFilters |
| 独立新进程重载 | 1 / 1 测试通过，0 失败 | 3 张保存地图；节点、父子关系、位置、模型引用、MI→MR 保留 |
| 运行中 Editor | 4 / 4 Validate，1 / 1 实导成功 | 使用实际 DD2 库和子系统任务入口；导入时当前 `/Engine/Maps/Entry` 不变 |

真实场景明细（路径相对 `natives/stm`，省略 `.21`）：

| 场景 | 节点 / 模型组件 | 关键验证与剩余警告 |
| --- | --- | --- |
| `appdata/field/hlod/fieldhlod_52.scn` | 1 / 1 | 独立地图；材质近似 |
| `appdata/contents/twn01_06/env_5959/environment.scn` | 3 / 2 | 两实例共享模型；材质近似、请求 UV2 但源模型只有 UV1、RigidBodyMeshSet 未还原 |
| `appdata/contents/dng_014/extend.scn` | 4 / 2 | 使用显式 `sm52_176_01.mdf2`，未替换成同目录 `_00`；材质近似、VolumeDecal 未还原 |
| `appdata/contents/spot_06/env_5824/env_5824.scn` | 10 / 3 | 展开 `environment.scn`；材质近似、ContentsEnvController、RegisterSMRoot、CompositeRigidBodyMeshSet、CompositeMesh 未还原 |

另外覆盖：人工构造三层父子变换（旋转父节点后孙节点世界位置为 `(80,210,300)`）、重复模型共享、不同 MDF 的模型/MI 隔离、缺模型保留空节点、缺子场景保留文件夹、子场景自引用停止、Keep 与打开目标时禁止 Override。依赖测试故意缺失子 SCN，因此产生一条预期的 `LogStreaming` 文件读取警告。

## 界面目测

运行中的 RE Asset Browser 已确认筛选菜单含 `scn`，搜索 `env_5824.scn` 得到 2 个目录条目，显示原生 World 图标及导入状态。已打开实际生成的 `L_env_5824`，Outliner 显示 10 个场景 Actor 与嵌套层级，视口能看到带贴图的两个木箱实例。

目测使用 Unlit 视图，因为本轮没有导入灯光；不据此声明光照、阴影或原游戏画面一致性。浏览器截图保存在 `Saved/Acceptance/scn-2026-11-12/browser-scn.jpg`。

## 库更新与操作

当前安装的 `DD2.reassetlib` 原本已有 SCN 目录条目，但显示白名单没有 `scn`。已仅更新 `GameInfo_DD2.json` 的白名单，其余 5,395 个 ZIP 成员内容校验不变；目录显示新增 53,346 个 SCN 条目。目录条目数与实际源文件数分开统计，不将多出的目录条目认定为已验证源文件。

备份为 `%LOCALAPPDATA%/RE2UE/Libraries/DD2.reassetlib.pre-scn-20261113.bak`。备份不能仍以 `.reassetlib` 结尾留在自动发现目录，否则浏览器会将它识别成第二个库。

1. 使用当前构建的插件，打开 RE Asset Browser；已有窗口可 Reload，必要时关闭后重新打开，选择 DD2。
2. 搜索场景名或筛选 `scn`，Validate 后查看剩余依赖/组件警告，再 Import。
3. 在 Content Browser 打开输出目录中的 `L_` 关卡。模型及材质依赖位于导入根目录的 `SceneAssets` 下。
4. 更新已导入关卡时开启 Override，并先打开另一个关卡。重导会重建该目标地图的场景节点，手工编辑应保存在另一张地图中。

当前库不需要为了显示 SCN 重新 Extract。其他旧库若白名单没有 `scn`，需更新其库白名单；Reload 不会替用户改写任意库文件。未提取的真实依赖仍需补提取，Validate 会给出具体路径。

## 剩余限制

- 全库结构读取通过，但未对 53,345 个源文件全部执行依赖 Validate / 实导。未测试集合的缺失依赖、资源成本和具体未支持组件分布仍未知。
- 本轮还原场景层级与显式 `via.render.Mesh` 实例。脚本、AI、事件、灯光、音频、VFX、物理碰撞、VolumeDecal、CompositeMesh 专用行为、运行时加载和流送未重建；其节点保留并按组件类报告。
- 源 joint attachment 仅采用记录的局部变换，未建立骨骼约束。逐实例材质/部件覆盖及细分渲染标志未还原；基础节点 Draw 和 mesh Enabled 已读取。
- 材质沿用当前 DD2 材质支持及其近似限制。`env_5959` 缺第二套 UV 使用第一套，不把该情况称为完全还原。
- 其他游戏、其他 SCN/RSZ 版本、未知类型/CRC 布局未验证；不自动换用网上最新 schema。

## Rider 启动后的库配置复查

2026-11-13 用户反馈 Rider 启动后没有 SCN。核对运行进程后，两个 Editor 的工程和插件 DLL 路径相同，但 Rider 进程实际读取的 `DD2.reassetlib` 为 162,825,135 字节，白名单仍没有 `scn`，日志显示 15,462 条可浏览记录；终端检查同名路径得到的则是 162,825,141 字节、包含 `scn` 的文件。此前单独启动的编辑器验证不能代替用户实际进程的验证。当时尚未确定底层原因；后续句柄核对已定位，见下一节。

直接在用户运行的 Editor 进程中备份并更新库白名单，校验其余 5,395 个成员 SHA256 不变。重新打开浏览器后，该进程日志确认 68,808 条总记录，界面筛选 `scn` 显示 53,346 条。另发现该进程 DD2 的源目录绑定为空，已通过子系统补回 `F:/Reverse/REEngine/DD2` / `stm`，保留其现有导入目标。

同一进程中 `fieldhlod_52.scn` Validate：1 项带材质近似提示通过、0 失败、0 取消；源 SCN、mesh、MDF 和相关贴图可读。此次只修复运行环境的库/绑定配置，没有改动插件代码，也未重新解包或编译。证据为 `Saved/Acceptance/scn-2026-11-12/rider-repair.json`、`rider-scn-fixed.jpg` 及 G004 的该进程日志。原库备份名为 `DD2.reassetlib.before-scn-runtime-4dff0bb704714f6384591aca1c8d4100.bak`。

## 根因：Windows 对 Codex 环境的 AppData 重定向

通过打开文件的句柄调用 `GetFinalPathNameByHandleW`，确认两个环境实际访问不同的物理文件：

| 环境 | 请求相同路径后，句柄返回的真实文件 | 文件 ID |
| --- | --- | --- |
| Codex 终端 | `C:/Users/14382/AppData/Local/Packages/OpenAI.Codex_2p2nqsd0c76g0/LocalCache/Local/RE2UE/Libraries/DD2.reassetlib` | 40250921669927083 |
| Rider 启动的 Editor | `C:/Users/14382/AppData/Local/RE2UE/Libraries/DD2.reassetlib` | 15481123720789246 |

`Bindings.ini` 同样发生重定向；F 盘 `G004.uproject` 在两侧的实际路径、文件 ID、SHA256 完全相同。修补后两份库的白名单内容相同，但文件 ID 仍不同，证明此前不是内存缓存未刷新。该行为对应 [Microsoft 的打包桌面应用文件系统说明](https://learn.microsoft.com/en-us/windows/msix/desktop/desktop-to-uwp-behind-the-scenes) 中的 AppData 重定向。无需修改 Rider 编译配置或重新 Extract。

持久修复采用运行进程内维护：新增 `scripts/library_runtime.py`，`enable_types(package, types, expected_pid=...)` 必须在指定 UE 进程执行；通过文件句柄识别重定向并拒绝误写。操作前备份、校验未修改 ZIP 成员，完成后原子替换；已具备类型或空白名单（允许全部类型）时不写入。调用后仍需 Reload；库身份变化对 workspace 的处理沿用浏览器已有规则，原本地目录编辑文件不会删除。

在目标 Editor 的 Python / Remote Execution 中执行（PID 需实时确认）：

```python
import sys
sys.path.insert(0, '<RE2UE插件目录>/scripts')
import library_runtime
print(library_runtime.inspect_library('<实际安装库路径>'))
print(library_runtime.enable_types('<实际安装库路径>', ['scn'], expected_pid=<目标Editor进程ID>))
```

4 个维护专项测试通过：错误 PID、重定向拒绝、备份/其他成员/重复运行保留、空白名单语义。终端实测 `redirected=True`，Rider 中为 `False`。一个新 Python 子进程读到同一真实文件 ID。未删除私有副本或关闭 Windows 隔离；以后白名单修改走该维护入口，机器绑定走目标 Editor 的子系统，不能以终端的同名路径作为验收证据。

注意：`Path.resolve()` 本身会跟随该重定向，比较前使用它会把请求路径也替换为实际路径，导致漏报。`GetCurrentPackageFullName` 在本次子进程返回“无包身份”，同样不能据此断言没有重定向。

本地证据：`terminal-file-view.json`、`rider-file-view.json`、`runtime-maintenance-tests.json`、`fresh-process-file-view.json`，均在本报告证据目录内。

另从用户 Editor 启动独立的 UE 命令行验证进程（没有关闭用户窗口）：Python 检查脚本执行成功，确认同一真实库文件 ID、`motlist/scn` 白名单及持久化 DD2 根目录/`stm` 绑定，结果为 `fresh-editor-file-view.json`。该命令行进程整体退出有错误，因为项目启动时已记录 3 条 `PlayerStateConstruct/PawnConstruct` Error；不能将其声称为整个项目无错误启动。库配置断言全部通过，详见 `fresh-editor.log`。

## 证据与知识更新

本地原始证据：`Saved/Acceptance/scn-2026-11-12/` 中的 `native-survey.json`、`final-tests.json`、`reload-tests.json`、`runtime-validation.json`、`runtime-import.txt`、`build-runtime.log`、`catalog-update.json`。大型数据和生成 UE 验收资产不纳入插件 Git。

已更新本机 `onboard-re2ue-game/references/dd2.md`：SCN 已支持独立地图、显式 MDF 隔离、保存重载/界面范围和剩余限制。该 skill 在插件仓库之外，不包含在项目 Git 提交中。
