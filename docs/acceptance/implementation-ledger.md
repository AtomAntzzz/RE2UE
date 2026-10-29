# SDD ledger — plan: F:/Reverse/REEngine/AtomAntzzz/RE2UE/docs/superpowers/plans/2026-10-29-re2ue-first-pass.md

> 2026-10-30 复核注：以下保留当时执行记录。末尾的完成结论不覆盖原画布所有细节；当前遗漏和状态以 [逐项复核](2026-10-30-drawing-audit.md) 为准。修复现已实施，最新验证与未闭合项见 [本轮验收](2026-10-30-fixes.md)；历史测试成功不等于全部需求完成。

用户已确认 S1–S12 并要求开始实施。顺序 T1 T2 T3 T5 T4 T6 T7 T8。
Ruling: 在用户指定的新独立插件目录及 re2ue-first-pass 分支工作，不额外创建 worktree — 新仓库没有其他实现或共享分支，且 G004 链接位置已经确认 — 无既有代码隔离损失。
Ruling: 在 PowerShell 中维护等价 ledger 和任务记录 — 技能 shell 辅助程序面向另一种计划分节，当前计划已明确 T1–T8 — 每项保留实际命令、结果和提交，不能据脚本状态冒称完成。
Pre-flight: T2 → T3/T4: 稳定键、版本及只读元数据；UI 不负责拼源路径。
Pre-flight: T5 → T4/T6: 必须先解析再验证依赖；执行顺序采用 T5 在 T4 前。
Pre-flight: T4/T6 → T7/T8: UI/自动化/拖放共用请求、覆盖选项和结果；不另建转换路径。
Task T1: in progress. 初始编译前只有模块骨架和会失败的真实库读取测试。
T1/T2 阶段验证：build-05 成功；test-03-red 验证缺实现时两个索引测试失败，test-05 四项测试通过（1.24 秒，不含启动）。真实 ZIP/JP2、静态/骨骼 MeshDescription、BC7 能力查询通过；全索引和边界通过。T1 尚需实际 BC 块/拖放/可视验证；T2 尚需安装缓存/缩略图缓存。静态 API 需先 AddSourceModel，已按引擎源码修正测试前提。UE 5.8 JSON key 为 SharedString，显式转换 FString。
build-13 已编译浏览 UI；test-11 七项自动化全部通过（含真实 BC7、原生拖放目标、真实库安装、坏包保护、缓存）。原生 FPayload 构造未导出，插件仅消费引擎传入对象，测试改对实际提取的路径/操作参数运行同一校验。首次 GUI 截图遇桌面锁定，已请求且用户已解锁；尚未完成 GUI 验收。T3 仅局部实现，RunSelection 仍明确提示未实现，不能视为功能交付。
T5 test-22 全顶点/拓扑/材质名/骨矩阵独立比对通过，BC7像素差0；T4 test-24真实依赖检查通过；T6 test-29真实Static/Skeletal渲染数据通过。母材质已在G004创建保存，两者编译错误0。UI实际搜索wp05_009.mesh返回1条与正确JP2，查询56.9ms。完整状态见docs/implementation-progress.md。T4服务/T6保存/T7/T8仍待完成。
T4/T6/T7/T8 implementation checkpoint: build-49 succeeded; test-49 22/22 success (21 clean, 1 expected save-failure warnings). Saved/reopened real A/B; native skin pose, override/reuse/conflict/cleanup, exact suffix/missing stream, cancellation and level-safe placement verified. GUI original B import passed. Actual drag retest, scroll timing, command/Python equivalence, Python-disabled UI and final fresh review remain. See docs/implementation-progress.md.
Final review: fresh read-only reviewer /root/final_review (gpt-6-astra high), complete source through f8594f7; 4 Important, 1 reported Minor, no Critical.
Final: fixed stale inverse bind matrices — Import.Geometry changed reference pose RED test-51 → GREEN test-52/53/54, suite 24/24.
Final: fixed installed library snapshot retention — Operations.LibraryRefresh RED test-51 → GREEN test-52/53/54; online installer also requests browser reload and thumbnail reset; old jobs retain captured snapshots.
Final: fixed mixed graph failure cleanup — Import.FailedBuildCleanup existing-texture and existing-material cases RED test-51 → GREEN test-52/53/54; native reference enumeration preserves only reachable new dependencies.
Final: fixed independent TEX platform variant — Operations.Validation real 128x128 BC7 .x64 RED test-51 → GREEN test-52/53/54; exact native import source and variant target identity retained.
Final: regraded codec fixture root issue Important — documented Test.local.json relocation otherwise cannot reproduce tests on another source root. Isolated temporary checkout: prior script exit 1, fixed script exit 0 and correct 524288-byte fixture. Fixture moved to Saved/Fixtures so plan scratch cleanup cannot break tests.
Final: Ruling: other games, animation, extra LODs, Morph and special shaders remain excluded — matches approved first pass and supported-sample boundary — expanding claims would require new samples and tests.
Final: Ruling: reviewer did not judge binary material visuals or GUI/Python-disabled behavior — author retains actual GUI and native compile/import acceptance responsibility, with evidence recorded separately — visual fidelity outside these checks remains unproven.
Final: Ruling: no release licensing conclusion — local development only, existing notices retained — publishing still requires separate license review.
Final: Ruling: historical plan checkboxes and Tooltip were excluded from fresh review — author updates both against executed evidence — documentation accuracy depends on that final check.
Final: deferred minors: none; the fixture issue was regraded and fixed because it blocks documented reproduction after moving sources.
Ruling: Python-disabled acceptance uses an isolated blank host enabling only RE2UE — G004 engine plugins Niagara/RigVM/ToolsetRegistry require Python, and changing G004 dependencies would alter the user's project — this proves browser/import independence, not compatibility of every native editor with all engine plugins disabled. B imported and saved, 0 Python modules in process 89096; task 5031D6B845309E3A6C1D96BCEDBEADAA. Opening native skeletal editor in that stripped host asserted after missing ControlRig class warnings; retain log and finish native editor acceptance in G004.
Final GUI: native drag B→UIDropFlat and A→UIOriginal/source-path saved; UI/Python/console Items JSON equal; mapped open shows both B modes in native editors. Unknown wp11_005 status → Validate → Available/Warning without query change, result header Validate.
Final performance: native CSV 4238 frames over 5 scroll actions through full-library mesh filter (9425 entries), FrameTime p95 22.4711 ms/max 44.0793 ms; thumbnail pixel payload max 9.25 MiB, 512 cached entries. Full catalogue query+sort test-58 p95 54.44 ms, package 1.095 s, cache 1.162 s; not full GPU/process thumbnail accounting.
Final shutdown: initial claim of causal root was too strong. Exit queue reentry was removed, but Persona still crashed. With RE2UE disabled and zero RE2UE modules, native DefaultSkeletalMesh alone reproduced the same Persona null read. RE2UE browser-only exit clean. Keep this environment limitation; do not claim Persona fixed.
Ruling: 保留 G004 骨骼编辑器退出问题为环境限制，不改 UE 源码或其他插件 — 禁用 RE2UE 后引擎自带网格同样在 Persona 崩溃，浏览器单独退出正常 — 用户保留骨骼编辑器退出时仍可能遇到该崩溃。
Final integrity coverage: extracted existing downloaded-file integrity/install boundary without changing the policy; DownloadIntegrity rejects incorrect CRC/size and checks old installed bytes survive. build-58/test-58 25/25 pass, 23 clean + 2 expected-warning tests.
Ruling: 保留用户指定目录的本地 re2ue-first-pass 分支，不推送或合并 — 新独立仓库只有该分支且无远程，无可选目标分支 — 远程备份与后续发布需另行安排。
Ruling: 将计划临时工作目录移至 Saved/Acceptance/2026-10-29 保留原始证据，并提交摘要与 ledger — 运行夹具已迁出，原计划临时目录可清空且不丢本机日志 — Saved 受 Git 忽略，换机器只保留已提交的摘要和复现脚本。
Final verification: build-59 succeeded; test-59 25/25 (23 clean, 2 expected-warning tests), 0 failed/notRun/inProcess. Missing and malformed thumbnail failure paths now explicitly tested in Native.LibraryIO. Final source also includes the existing CRC/length install-boundary coverage.
Task T1: complete — plugin/module/native API/link checks, build-59; initial 0c8a63c, implementation f8594f7.
Task T2: complete — real catalog/index/cache/JP2/invalid input, LibraryRefresh; final suite 25/25.
Task T3: complete — browser/install UI, live download/cancel test-19-network, DownloadIntegrity and real scroll CSV; no claim of an upstream version release.
Task T5: complete — independent geometry/material/bone/pixel comparison and malformed binary boundary tests.
Task T4: complete — binding/cache/status/structured explicit interfaces and native GUI Validate refresh.
Task T6: complete — A/B real native assets, G004 mother materials, rendering and skin pose; environment limitations retained.
Task T7: complete — two modes/overwrite/skip/save/mapping/cleanup/cancel, four review fixes verified RED→GREEN.
Task T8: complete — native drag for both modes, native mapped open, explicit placement, interface equality, no-Python UI/import, scoped support documentation.
