# NSACloud workflow alignment and tolerant extraction

## Implemented behavior

- Extraction uses NSACloud's 12 functional categories, with every category initially selected. Unknown suffixes belong to Other Files. Catalog browse whitelist does not restrict extraction. Preview shows selected resource counts and uncompressed sizes by category/archive.
- Extraction continues after individual archive, resource, path or output failures. Completed outputs remain available. The UI distinguishes written, existing/skipped, failed and missing counts, with a saved detailed report under the project's `Saved/RE2UE/ExtractionReports` directory. Cancellation remains explicit.
- Resource encryption types 1–5 use the reference algorithm. raw/Deflate/Zstd/chunked resources are streamed to temporary files before atomic publication; disk extraction no longer uses a single int32-sized output array.
- Creation defaults to a RETool list, provides the reference game selector and list download link, and exposes the browse whitelist. Names include platform/language labels; Prefab/UserData/Scene categories match the converter. Type versions follow the reference's sorted input order: each later record replaces the previous type version, including duplicate logical paths.
- Bad individual list records and optional JP2 files are reported without discarding the valid library. Safe unknown suffixes remain in the catalog and source paths. Quoted source paths are accepted.
- Created libraries have an editable catalog workspace. Library tools support editing names/categories/tags, saving and reloading, separate package export, upstream-format diff ZIP export, and independent thumbnail import/render/reload. Hidden catalog entries and variants are preserved. Original package members and custom metadata survive export.
- Workspace saving uses atomic replacement. Optional broken thumbnails keep the original packaged thumbnail. A broken diff baseline disables only diff export; editing and repackaging remain available.
- Saved catalogs are isolated by source package size and modification time. Updating a package at the same path preserves old edits in their previous workspace and loads the new catalog with a warning, rather than silently replacing the new catalog with stale edits. An already-open old editor can still save its edits, but must reopen before packaging against the updated source.

## Verification evidence

Evidence directory: `Saved/Acceptance/2026-11-03-workflow/` (local, not source-controlled).

- Final `build-final2.log`: G004Editor build succeeded. `test-final.log` / `tests-final.json`: 49 selected tests passed (47 without warnings, 2 with warnings), 0 failed, 0 not run. Selection is recorded in `tests-selection.txt`; scope includes extraction, creation, workspace, Slate workflow delegates, browser regressions and localization. This is not the full model import suite.
- `localize.log`: localization gather/compile succeeded. New untranslated Chinese entries fall back to English; this does not establish complete Chinese translation coverage.
- GUI smoke check with the final DLL: Create New Asset Library shows list-file default, game selector, download link, browse whitelist and optional thumbnail controls. Edit Library Catalog loads all 239,411 DD2 records and exposes Save / Generate Diff / Package. Extract Game Files shows all 12 categories selected, archive selection, completion-folder option and report entry. GUI inspection did not launch a full-game extraction; automated real-DD2 extraction covers five selected resources, including the encrypted USER resource below.
- `test-red.log`: observed failures before fixes for category controls, mixed type versions, reference labels, malformed record continuation, resource encryption and continue-after-error.
- `test-workspace-red.log`: workspace open failed before implementation.
- `test-second-red.log`: observed missing standalone thumbnail initialization and optional JP2 abort behavior.
- `test-integrated.log`: real archive decoding, encrypted resources, continued extraction, streamed codecs and a real 2 GiB + 16 byte resource passed. The remaining failures were the intentionally pending unknown-suffix/quoted-path changes and an invalid 4x4 JP2 test fixture, later changed to 64x64. Do not treat the latter as a behavior-level red test.
- Independent DD2 type-1 oracle: `F:/Reverse/REEngine/build/re2ue-pak-reference/dd2-resource-cipher.json` and `.bin`, 2692 bytes, SHA256 `f902e0ee8562cbe6ba8387536d8d495ea30affcc4415341e2b12a90aff3daae8`. Resource: `natives/stm/appsystem/item/itemshopdata/itemshopadditionaldata.user.3`. Verified against plugin output; subsequent UI workflow also includes this resource.

## Deliberate remaining boundaries

- Unknown archive layout/version or an unreadable directory cannot supply reliable offsets: report that archive and continue with others. Unknown resource compression/encryption is reported for that resource, without stopping the batch or publishing undecoded bytes.
- Path traversal, reserved device paths, junction destinations, failed writes and failed atomic replacement remain errors for the affected file. These checks protect actual output integrity.
- `Read(TArray<uint8>)` remains constrained by its in-memory API; extraction streams to disk. Directory tables still use UE int32 containers.
- Encryption types 2–5 have synthetic independent fixtures; real game evidence currently covers type 1. No claim of exhaustive validation across every game or every PAK entry.
- Thumbnail rendering uses the existing supported mesh importer and neutral material renderer. This work adds the independent maintenance workflow, not universal game-format/material support. Unsupported model formats remain per-model thumbnail failures; valid JP2 import and library creation still work.
- Latest DD2 extraction does not establish latest DD2 model/material/texture import compatibility. Old import acceptance tests needing the currently empty `F:/Reverse/REEngine/DD2Game` sample directory are excluded from this run; this is not a full import-suite pass.

## 2026-11-24 模型缩略图

NSACloud 的 RE-Asset-Library 在 `Resources/Scripts/renderAssets.py` 中用 Blender EEVEE 导入首级模型和材质，绕包围盒中心取景，距离取最大边长的 1.7 倍。它旋转 HDR 环境贴图照明，设置透明背景，隐藏 fake AO 等辅助网格，默认输出 256 × 256 的 JP2。

RE2UE 的创建库和“渲染 / 导入缩略图”窗口共用一个临时 UE 预览场景。相机俯视 35°，按模型包围盒在画面中的宽高取景。预览场景使用引擎自带的 EpicQuadPanorama 环境贴图、主光和补光，直接渲染最高细节模型，512 × 512 采样后缩到 256 × 256 并保留透明度。它可以在没有宿主项目 ExampleLookDev 关卡及其依赖的情况下工作。

对于已支持材质导入的 stm 游戏库，预览沿用导入器的 MDF 关联、贴图选择与材质参数，并在拍摄前编译临时材质。缺少源材质的槽位使用默认材质。其他平台或尚未接入材质的游戏沿用几何预览。生成结果写到原有 JP2 目录，不会写入内容浏览器。已有本地或库内缩略图继续跳过；要比较旧图，可在创建新库时选择空的缩略图目录。

UE 5.8 / Win64 / D3D12 实测 `RE2UE.UI.LibraryCreator` 下 3 项测试均通过。DD2 MESH 260421070、MDF 51、TEX 251211553 样本生成了 3 张图，包括道具 `sm82_025_00` 的带材质与缺材质对照，以及武器 `wp02_000`。三张 JP2 均有透明背景；道具两张图在共同的不透明区域中有 5,764 个像素的红色通道相差超过 16。坏模型单独报告，打包后维护入口跳过已有图。PRAGMATA 的回归覆盖模型读取；本轮没有做其他游戏的画面或全库性能验收。游戏导入格式的支持范围沿用已有交付标准。

![DD2 道具和武器的实际 JP2 对照](evidence/2026-11-24-library-thumbnails.png)

## 2026-11-25 按用途组织资源库

NSACloud 的 Blender 插件读取 TSV 的 Category 列，按斜线拆出目录层级。发行库的用途分类来自另一个仓库的逐游戏脚本。《荒野》先选择最具体的路径匹配，再按资源名细分防具部位，最后应用逐文件修订。PRAG 的发布脚本按路径识别 Hugh、Diana、其他角色、道具和场景。上游 PRAG 库针对 Sketchbook 试玩版，RE2UE 也将相同规则用于 PRAGMATA 正式版中匹配的路径。参考 [Wilds 脚本](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/ExtraUtils/Scripts/MHWilds/generateCatalogOverrides_MHWILDS.py) 和 [PRAG 脚本](https://github.com/NSACloud/RE-Asset-Library-Collection/blob/545c768e5123e72790c23c7e1567cbeec42c26f0/ExtraUtils/Scripts/PRAG/generateCatalogOverrides_PRAG.py)。

RE2UE 读取目录时，对空分类和对应文件类型的默认分类应用用途规则。手工分类优先；没有匹配的记录保留原值。Wilds 另外收录了上游发布库与自动规则不同的 238 个明确路径。上游本次核对的版本没有《鬼武者：剑之道》脚本，该游戏采用本机源目录中明确区分的角色、物品、场景、动画、特效和其他用途。分类只改变资源浏览器的虚拟目录，来源路径、版本、标签和资产标识保持原值。

现有库在重新加载时生效，已有索引缓存同样重建分类树。新建库将用途目录写入同一 TSV 分类列，供其他读取该格式的工具使用。无需修改原游戏目录或重新提取。本次调整属于浏览器分类，游戏导入格式标准沿用原范围。

对本机库目录记录的统计如下。分母为该库文件类型白名单可见的记录；其余保留文件类型目录或库根。

| 已安装库 | 具有用途分类的可见记录 | 示例目录 |
| --- | ---: | --- |
| MHWILDS_Local | 24,561 / 40,885 | Weapons/Great Sword、Armors/Male/Helmet |
| PRAGMATA | 28,522 / 45,356 | Characters/Hugh、Characters/Diana、Props |
| ONIMUSHA | 37,811 / 49,708 | Characters、Stage/Set Models、Animations/Enemies |

Wilds 以资源路径、平台和语言与上游发布包交叉核对。本地目录中与上游非默认分类重叠的 83,183 条记录全部得到相同的分类。该数量包含白名单外的记录。鬼武者的目录依据来自本地文件布局，PRAGMATA 的目录依据来自上游脚本，两者没有做正式版上游包逐项对照。

UE 5.8 Win64 构建通过。建库、工作区和重复行回归共 10 项通过。用途分类用例分别从本机的 3 个原包和旧索引查询同一文件夹，结果一致；《荒野》大剑目录 46 条，鬼武者场景模型目录 11,549 条，PRAGMATA 的 Hugh 目录 267 条。新包测试另外直接读取压缩包内 TSV，核对用途路径确实写入。此次验证覆盖目录和查询数据，没有逐个打开 Slate 界面做目测。

## 2026-11-25 模型缩略图批量渲染

创建库窗口和维护库窗口使用同一套静态预览。三种模型格式均只读取第一个 LOD。静态画面不需要骨骼权重，遇到非有限 UV 时将该坐标置零并记录数量。完整导入保留原有校验。预览按 512 像素选择源纹理层级，基础纹理尺寸足够时跳过高分辨率配套文件。同批模型复用已经编译的材质组合，仅创建临时网格的渲染数据。

同名 MDF 缺失且有多套配色时，缩略图按 NSACloud 的顺序查找同名加 `_mat`、`_v00`、`_a` 的材质。普通导入仍会报告有歧义的绑定。已用《荒野》的 `it8002_0000_0`、`it8003_0000_0` 和 `it8004_0000_0` 验证，补齐所选配色实际引用的纹理后，三张图的可见像素呈现叶片颜色。与上游原图的取景和亮度对照见[两个模型的实测](2026-11-25-thumbnail-reference.md)。

批处理可在有渲染设备的 UE 编辑器中执行以下控制台命令。清单每行是一个模型在库内的完整 Key，输出目录中已有的同名 JP2 会跳过。要对照原图，请使用独立的空输出目录。正式库维护补图时可将输出保存在库的 `.workspace/Thumbnails`，并在编制清单时排除包内已有的图。

```text
RE2UE.RenderThumbnailList "<库文件>" "<解包目录>" stm "<缩略图目录>" "<模型清单>"
```

命令按编辑器帧推进，完成后日志输出生成、已有和失败数量。交互会话继续运行。无人值守时可单独启动一个有渲染设备的编辑器进程，清单完成后自动退出。下面的示例使用无空格的路径。

```powershell
UnrealEditor-Cmd.exe D:/Project/Game.uproject /Engine/Maps/Entry -unattended -RenderOffscreen -d3d12 -RE2UEExitAfterThumbnailList '-ExecCmds=RE2UE.RenderThumbnailList D:/Libraries/Game.reassetlib D:/Sources/Game stm D:/Previews D:/Lists/keys.txt'
```

每个进程同时处理一份清单。请单独提交渲染命令，附加的 `QUIT` 会在任务完成前关闭编辑器。同时传入 `-unattended` 和 `-RE2UEExitAfterThumbnailList` 时，整份清单成功返回 0，参数错误或任一模型失败返回 1。个别模型失败时，进程仍会处理其余模型、释放批任务并写出日志。

已在 UE 5.8 / Win64 / D3D12 运行 `RE2UE.UI.LibraryCreator` 三项回归。全链路用例生成并解码 JP2，读取用例包含真实 MESH、MPLY 和 STMESH。两个 PRAGMATA 反例在完整读取时仍拒绝坏输入，静态读取记录了 48 个无骨权顶点和 11,761 对无效纹理坐标。实际缺图、源依赖补提与正式库覆盖另行统计。

逐帧批处理实测中，《鬼武者》一个 384 项清单生成 384 张，0 项失败，进程返回 0，记录的进程专用内存峰值为 8.61 GiB。另一份清单先给出一个不存在的模型 Key，再给出《荒野》的骨头；该进程记录一项失败，继续生成骨头，随后返回 1。批量运行时会在不同编辑器帧记录进度，打开窗口手工维护仍可使用原入口。

## 2026-11-25 · Window 菜单中的资源浏览器

UE 5.8 的 Window 菜单在内部以 `GetContent` 标识 Get Content 分组。RE Asset Browser 现与 Fab、Quixel Bridge 同组。Tools 中仍可打开同一个标签页，控制台命令为 `RE2UE.Open`。

在隔离编辑器用 D3D12 生成实际关卡编辑器的 Window 菜单，核对该分组和条目数并目测截图。菜单内只有一个 RE Asset Browser 入口；从标签页已关闭的状态执行该菜单项，打开了内容为 `SREAssetBrowser` 的标签页。Tools 原分组中也查到了入口。自动化 `MenuCheck.WindowGetContent` 通过，0 个警告、0 个错误。G004 部署文件与本次受测模块哈希相同，重启编辑器后使用新位置。[Window 菜单实图](evidence/2026-11-25-window-get-content.png)

## 2026-11-26 · 资源库的双语名称

库作者可以在 TSV 的 `Version` 列后依次加上 `Display Name (zh-Hans)`、`Category (zh-Hans)`、`Aliases` 三列。使用这种表头时每行都要补足十列。没有译名或别名的格子留空。旧版六列目录和带版本的七列目录均可直接读取。

`Display Name` 和 `Category` 保存原名。双语库在这两列放英文，中文分类填写同样层数的完整路径。例如英文 `Characters/Miyamoto Musashi` 对应 `Characters/宫本武藏`。同一个英文目录及其上级只能对应一套中文名。切换编辑器语言不改变目录筛选值、条目标识和游戏文件路径。

搜索匹配中英文条目名、原始文件名和别名，多个别名用分号分隔。关闭资源路径搜索仍可按原始文件名查找。保存工作区、打包和导出差异都会保留双语字段；只改别名也能生成差异。没有任何双语数据的库仍按七列导出。包路径、大小和时间戳匹配时沿用已有第三版索引。双语库写入第四版索引，库包变更后从包中重建。

在独立 ThumbHost 工程用 UE 5.8 / Win64 / NullRHI 运行 `RE2UE.Library.Workspace.`，四项均通过，测试报告中警告和错误均为零。双语用例覆盖库作者创建、读取索引、同一库内切换简中与英文、关闭路径搜索后查询两种名称和原始文件名、别名编辑、工作区重载和重新打包。另三项覆盖旧六列目录、压缩差异基线和包更新后的工作区隔离。报告在本机 `Saved/Acceptance/2026-11-26-localized-catalog/report/index.json`。

## 2026-11-28 导入选项与网格共享骨骼

原路径、平铺、拖放和导入后放置均在提交任务前打开同一个导入窗口。窗口按所选格式显示网格骨骼、动画骨骼、角色移动网格和物理目标网格。关闭窗口会取消本次导入。“替换已有资产”按批次选择，默认开启。自动化调用继续由请求中的 `bReplaceExisting` 决定。

UE 5.8 / Win64 / D3D12 隔离工程进行了五项回归。混选 MESH、MOTLIST、CHAIN2 和 ch00 MOTFSM2 时同窗显示四个选择器，缺少必选网格时导入按钮禁用；单选 MESH 可留空确认。中文窗口已目测。DD2 的 `sm50_029_00.mesh.260421070` 首次生成骨骼，再导入另一目录时两份网格引用同一个 Skeleton，目标目录没有副本；修改夹具骨名会在覆盖前报告不兼容。DMC5、RE4 的实际拖放和平铺放置回归通过，中英文切换回归通过。已有网格可勾选替换并指定骨骼重导；原有独立 Skeleton 保留。
