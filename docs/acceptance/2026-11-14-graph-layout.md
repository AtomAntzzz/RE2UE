# UE 图表布局接入

日期：2026-11-14。范围是编辑器生成图的排列，不改变 DD2 格式解析或游戏行为覆盖，因此无需修改新游戏交付标准。用户明确要求不增加未来每次生成的人工验收流程。

## 改动

- `RELocomotionBuilder` 完成 ABP 和 Character 建图后调用 `UAgentGraphLayoutLibrary::LayoutObject`，移除固定六列坐标。
- 三个材质生成脚本调用 `layout_asset`，V3 将已有业务分组名传为注释组，移除固定五列坐标。
- RE2UE 编辑器显式依赖 AgentGraphTools；本机 Node.js + 固定 elkjs 0.12.1 是生成依赖。安装见 README。资产在游戏运行时没有该依赖。
- 不在打开或保存时重排已有资产。本次只整理 `/Game/AgentGraphLayoutTest` 副本，原有 ch00 和母材质未批量重写。旧资产可通过同一接口显式整理，不需要重新导入游戏数据。

完整 API 和限制由目标项目 `ue_agent/modules/agent-graph-layout.md` 维护；G004 实现位于 `Plugins/AgentGraphTools`。仅写节点坐标和注释边界，不导入 ELK 连线路径、不自动创建 reroute。

## 本次验证

环境：G004 / UE 5.8 / Win64 / Node 24.14.0。针对改动编译 AgentGraphTools、RE2UEEditor 模块成功。没有将其他未改模块的全工程构建当成本轮必要条件。

| 检查 | 结果 |
| --- | --- |
| JS 布局测试 | 8/8，包括循环、自环、共享输入、非统一尺寸、重复稳定、嵌套标题、交叉注释拒绝 |
| V3 材质离线测试 | 6/6 |
| Editor Automation | `RE2UE.MotionFSM.Locomotion.Input`、`NativeGraph` 和同前缀匹配到的三个 LocomotionSkeleton 测试，共 5/5 |
| ch00 ABP 副本 | 84 图、396 节点 |
| ch00 Character 副本 | 2 图、65 节点 |
| Layered V3 母材质副本 | 1 图、99 节点；6 个功能组 |
| NormalDecode MF 副本 | 1 图、13 节点 |

四份资产合计 88 图、573 节点：排版后无节点矩形重叠，重复调用位置稳定，连接和引脚默认值不变；非法节点响应在写回前拒绝，位置未部分变化；编译/材质更新和保存完成。显式重新加载四个包后，坐标、注释边界、连接和引脚默认值保持。功能组写回、重读、再次布局稳定。

实际打开 UE 材质编辑器，观察到了按功能框、连线方向展开的原生图。动画蓝图窗口已打开，但本次桌面捕获被前台全屏应用影响，未完成事件图和状态机逐图目测；其几何、拓扑、保存重载由上面的 Editor 检查覆盖。不能将这些检查解释为每条长连线均无交叉。

开发脚本在 AgentGraphTools 的 `Tools/GraphLayout/verify*_in_editor.py`；详细 JSON 在 G004 `Saved/AgentGraphLayout/verification`，日志在 `Saved/Logs/G004.log`。这些脚本用于本次开发，不插入日常导入验收步骤。

## 使用限制

Material/MF 必须先保存并关闭自身编辑器再整理，以免覆盖未应用的材质预览。严格嵌套注释可排，交叉成员或相同成员集合的注释会明确报错。PCG、Niagara、第三方图表未承诺支持。个人 ue-py-run / ue-python-bridge skill 已增加项目布局文档路由；它们在仓库外，不包含在本仓库提交中。
