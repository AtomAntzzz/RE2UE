# 三游戏建库入口修正

2026-11-18，UE 5.8 / Win64。真实建库窗口发现《鬼武者：Way of the Sword》缺席，只有不同游戏 `ONI2`；Pragmata 选项生成 `PRAG`，而当前导入/Validate 配置要求 `PRAGMATA`，会报 `UnsupportedProfile`。本轮补入 `ONIMUSHA`，修正新 Pragmata 库的标识，保留原 `ONI2` 和 `MHWILDS`。这是已有 B01 入口修错，交付能力无变化，标准仍为 R10。

回归 `RE2UE.UI.LibraryCreatorState` 在修复前准确报出缺少 ONIMUSHA、缺少 PRAGMATA 和仍使用 PRAG 三项错误；修复后 1/1 成功、零测试警告，原有创建、预览搜索、缩略图维护、取消、重复创建保护和工作区检查继续通过。最终构建成功，用时32.11秒；本地化重新收集和编译成功。该测试使用 NullRHI，不当作画面证明。

正常 Explorer 启动的新 Editor PID95840 中，实际下拉列表已显示两款不同的鬼武者。通过可见窗口完成三份真实源清单的小库创建，白名单均为 `mesh, mdf2, tex`：

| 独立验收库 | 游戏标识 | 目录项 | MESH / MDF / TEX 版本 |
| --- | --- | ---: | --- |
| Acceptance_MHW_UI_20261118 | MHWILDS | 3 | 241111606 / 45 / 241106027 |
| Acceptance_ONIMUSHA_UI_20261118 | ONIMUSHA | 5 | 260209350 / 51 / 251111100 |
| Acceptance_PRAGMATA_UI_20261118 | PRAGMATA | 7 | 251121828 / 51 / 251111100 |

荒野库由上一正常进程 PID126500 创建，PID95840 浏览器重载后显示三个条目及对应图标；鬼武者和 PRAGMATA 在 PID95840 创建，窗口分别显示 Created 和实际包路径。同一正常进程只读审计三包的文件句柄、GameInfo、目录、白名单和 SHA，均未发生 AppData 重定向。[机器证据](evidence/2026-11-18-library-game-picker.json)保留原始目录和构建/测试哈希。

此项只证明游戏选择、清单预览、建包和荒野一次跨进程浏览。没有把它计为编辑/分类/标签保存、差异包、缩略图生成、拖放、全部导入流程或全库验收通过；这些仍按各游戏支持页追踪。小库不替换正在全量 Validate 的原库。

旧库不会被自动改写。旧建库工具产生的 `PRAG` 库若需使用当前导入配置，应保留原库及用户编辑，用正确的 Pragmata 选项另建 `PRAGMATA` 库，再绑定实际源目录；不要只把 `.reassetlib` 文件改名。`ONI2` 代表另一款游戏，不应改成 Way of the Sword。
