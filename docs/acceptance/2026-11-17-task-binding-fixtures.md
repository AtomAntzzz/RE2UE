# 动画任务测试的临时绑定清理

`RE2UE.Animation.TaskImport.Motlist` 与 `Motbank` 原先每次留下一个 `MotlistTask_<GUID>` 本机目录绑定。现由共享生命周期夹具覆盖准备、异步任务、失败返回和超时路径，结束时仅移除本次 GUID 在 `Bindings.ini` 和项目 `Settings.ini` 中的节，不恢复整个文件，不覆盖其他配置。

夹具逐项检查原有节的键、保存值及重复键顺序在内存和磁盘中仍一致。UE 5.8 的 `FConfigFile` 使用公开 `FindSection`；`FConfigSection::operator==` 没有模块导出，不能从插件直接链接，比较使用公开条目。

2026-11-17，完整构建 13c 成功。NullRHI PID 105528 的两个真实任务测试均 Success；测试前后独立比较，`Bindings.ini` 的 9 节和 `Settings.ini` 的 36 节及值完全一致，没有留下本次 GUID。两项测试有 UE 网络连通性检查警告，导入与配置断言均未失败。证据为本轮 `build13-tests-index.json`、`build13-tests.log`、`build13-config-preservation.json`。

这是测试隔离修正，交付能力无变化，标准无需改动。没有证据证明旧测试删除了三个游戏的绑定。另一次从资源管理器启动的 PID 124456 读到物理本机目录中没有 `Bindings.ini`，而终端启动进程读到隔离目录中的文件；本轮明确恢复了正常编辑器的四个已知游戏绑定。这是两个进程文件视图的差异，不能用本测试通过代替正常启动时的配置持久化验收。
