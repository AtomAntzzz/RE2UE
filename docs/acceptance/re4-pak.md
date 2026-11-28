# RE4 实际 PAK 提取验收

Steam build 22377325，18 个 PAK，Win64/stm，G004 / UE 5.8。包来源及优先级见[游戏支持页](../re-engine-games/re4-support.md)。两个工作流测试均读取真实 PAK，只写入 G004 的 Saved 验收目录。

## 78 个文件与大文件

原 77 个样本覆盖本体、6 个补丁和 11 个 DLC，共 8,696,882 字节，已验证后层覆盖、跳过已有、显式覆盖和取消。另从当前可解析路径中选取最大的文件，来自本体的 `streaming/_chainsaw/movie/mv/mva201/mva201.mov.1.x64`。独立解包得到 957,743,697 字节，原生提取输出 SHA-256 为 `b72693f3b1a6aa175a4915fb6f964cb056277356b75d220d7cc5b081c27686a7`，与独立结果一致。扩展后的 78 个文件共 966,440,579 字节。G004 中 `RE2UE.Pak.RealGameWorkflow` 和 `RE2UE.UI.GameExtractorSelectionAndOutput` 均通过。

## 按用途筛选与单文件失败

从同一套 PAK 选择 MESH、CHAIN、TEX、MOT、USER、PFB、SCN、MSG、EFX、SBNK、MOV、GUI 各一项。G004 的提取器逐一启用界面中的 12 个用途（含 Other），每次核对全部 12 个种子，144 次判断与预期一致。GUI 属于 Other，SBNK 属于声音。

组合预览计划有 14 个文件，在临时输出根目录给其中一个模型建立同名目录。原生逐文件提取记录了该路径及 Windows 183 错误，余下 13 项写入，0 个跳过，0 个缺失。另外 11 个种子均与独立解包逐字节一致。预览还记录了该遮挡模型找不到对应材质的独立提示。2851 模块运行 `RE2UE.RE4.Pak.ExtractorPurposesAndIsolation` 成功，测试错误数为 0。[逐项来源、校验值和提取报告](evidence/2026-11-28-re4-pak.json)
