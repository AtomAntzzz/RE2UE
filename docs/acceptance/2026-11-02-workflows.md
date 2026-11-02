# 3.2 配置与选择性解压、3.3 新建资产库

用户确认以 NSACloud/RE-Asset-Library 的配置、选择性解压和创建库流程为功能基准，使用 UE C++ / Slate 实现。本记录取代此前对 3.2/3.3 的延期安排；原 Excalidraw 文件未修改。

## 已实现的流程

- Add 菜单接入 Set Game Extract Paths、Extract Game Files、Open Extract Folder 和 Create New Asset Library。配置绑定当前库的游戏标识，保存 EXE、文件大小/时间、平台和解压根目录；EXE 对已有解压目录可选。修改绑定不移动文件、不创建目录。
- 解压窗口选择 PAK、文件类型、路径过滤或仅选中的资产；先预览数量、大小和缺失项，再后台解压。按补丁优先级选择来源，附加存在的 streaming 文件，支持进度、取消、重跑、跳过已有文件或显式覆盖。完成或部分取消后刷新浏览器来源状态。
- 从 natives 目录或文件清单预览完整索引、平台、语言与版本；浏览类型为 mesh/chain/chain2，依赖索引保留。同类型混用版本明确报错。生成可重新安装的 .reassetlib，校验临时包后发布，不覆盖已有包，取消清理临时文件。缺名称用文件名，缺缩略图用类型图标。
- 可选复用已有 JP2，或为本地单平台目录中现有解析器支持的 DD2 mesh 生成 256×256 缩略图。使用临时 StaticMesh 和默认材质，不生成永久 uasset，不承诺还原游戏材质。单模型构建/渲染仍在主线程执行，大模型可能短暂阻塞界面。
- 中英文资源已生成；新增和变化的 94 条中文已翻译，保留旧译文。运行不依赖 Blender、Noesis、Python 或外部解包进程。

## 验证与审查

最终功能构建成功；全套 46 项测试为 41 项成功、5 项带警告成功，失败/未执行/运行中均为 0。警告包含故意的失败输入和宿主 HTTP/文件占用情况，不把所有警告都归为预期注入。另在 D3D12 SM6 下执行 `RE2UE.UI.LibraryCreatorModelThumbnails`，1 项无警告通过，真实模型生成非单色 JP2 并打包回读。

新增测试覆盖配置持久化、不搬迁文件，解压窗口实际 Slate 控件回调、过滤/仅选择/streaming/取消/覆盖，以及目录和清单建库、版本冲突、包回读、已有目标保护、缩略图与关闭窗口生命周期。独立审查发现建库窗口析构时后台编码可能尚未结束，已补取消后等待，并以确定性测试验证，复核通过。

真实 PAK 提取与独立参考逐字节一致：DMC5 Deflate 1568 字节、Monster Hunter Wilds RSA 加密目录与 Zstd 408 字节、Onimusha WOTS 分块 920 字节、PRAGMATA 双块 866326 字节。游戏样本和参考输出保留在仓库外，不提交。原子覆盖失败测试锁住目标文件，验证失败时旧文件仍完整。

实窗检查了 Add 菜单、配置窗口、新建库窗口、StaticMesh 默认卡片图标、集合展开和上分隔条拖动。下分隔条和八种折叠组合以自动化结果为准；没有把本次实窗检查记为完整手工流程回归。配置窗口实测发现英文 EXE 说明截断，补充标签换行后单独构建验证。

本机证据位于 `Saved/Acceptance/2026-11-02-workflows/`：`build-verified.log`、`tests-verified.json`、`test-verified.log`、`render-tests/index.json`、`tests-render.json`、`localize-final.log`、`build-label-wrap.log`。真实 PAK 参考目录为 `F:/Reverse/REEngine/build/re2ue-pak-reference`；可设置 `RE2UE_TEST_PAK_REFERENCE_DIR` 后运行 `scripts/test.ps1 -ProjectRoot F:/UEProject/G004`。

## 支持边界

- PAK 支持 v2.0、v4.0/4.1、v4.2 的已验证 `0x28` 分块布局，raw/Deflate/Zstd 和 RSA 目录解密。
- **本机 DD2 新版 PAK 的 `0x68` 布局尚不支持，会明确报错。** 已有解压目录仍可建库和导入；不能据此宣称本机 DD2 已能直接解包。
- 资源正文加密不支持，单文件约 2 GiB 上限，尚未校验 PAK checksum。未验证的游戏和模型格式不计入支持范围。
- Zstd 使用官方 v1.5.7 单文件解码器；来源、版本和许可证见 `Source/ThirdParty/zstd/README.txt`。
