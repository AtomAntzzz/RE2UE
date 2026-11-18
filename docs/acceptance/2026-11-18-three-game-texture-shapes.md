# 三游戏数组、立方体与体积纹理

本轮完成 B06 的非二维 TEX 原生资产增量，**三游戏整体仍未达到 B01–B13 完整交付**。代码基于 `b186415`，UE 5.8 / Win64 / D3D12 SM6。当前安装 build：Wilds 25921695、鬼武者 24769601、PRAGMATA 24543093；旧提取集与当前 PAK 的来源区别如下，不将历史文件自动归入当前 build。

## 实现与来源

沿现有 TEX → Prepare → Import 流程增加 `Texture2DArray`、`TextureCube`、`VolumeTexture`。marker 4 仅接受深度 1、六个正方形面；marker 0 的六层仍是数组。保留原二维导入、命名、颜色空间与 Override 规则。RG8 保留 R/G，输出 B=0、A=255。

image-major mip 表有 images×mips 条；volume 的 mip Size 是单深度切片长度，完整跨度为 Size×max(depth>>mip,1)。逐 mip 校验范围并解压，顶层逐图像/深度切片去除行填充。深度与数组同时大于 1、零尺寸/零 images、错误 cube、缺表、截断或错误压缩数据继续拒绝。不支持 cube array 或猜测性的未知 marker。

独立 Python 按源字节解压和切片，BC 像素用 Oodle 解码，原始格式直接解码；不调用 RE2UE 读取器。121 条样本记录、4,245 个顶层切片逐一核对紧密块数据与解码像素 SHA1，覆盖 13 种 DXGI：10、28、29、49、61、71、72、77、80、83、95、98、99。原有 48 份 TEX 回归另含 signed BC6，未将它混入新集合。

| 游戏 | 新集合记录 | 存储 | 来源范围 |
| --- | ---: | --- | --- |
| Wilds | 49 | 20 legacy raw、29 current chunk | 原 34 份中 14 份与当前 PAK 一致，20 份旧 v143221013 不在当前 PAK；另按确切路径找到 15 个 v241106027 当前对应版本，复制到隔离验证目录。部分当前对应版本与原集合是同一资源的不同路径副本，49 不称独立当前资源数 |
| 鬼武者 | 27 | v251111100 raw | 27 份与当前 25 层 PAK 的胜出字节一致 |
| PRAGMATA | 45 | v251111100 chunk | 45 份与当前 10 层 PAK 的胜出字节一致 |

[完整像素基准](evidence/2026-11-18-texture-shapes-oracle.json)保留每条源路径、源 SHA256、块/整图/逐切片 SHA1；[验收证据](evidence/2026-11-18-texture-shapes.json)保留 PAK 核对、代表资产、测试、任务和重载结果。原游戏目录全程只读，补提只写验证副本。

## 原生资产与正常 GPU

从当前 PAK 对齐的来源中选 13 份：Wilds 4、鬼武者 5、PRAGMATA 4，三游戏均包含 volume、array、cube；覆盖非方形体积、33 层深度、64 层数组、RGBA8/RG8/BC4/BC5/BC7/RGBA16F/BC6。代表为 volumenoise、bluenoise、beach_cross、materialeditor cube、Perlin3D、commonhdr、ch001 detail、projection lightmask、menu cube、cloud base、sm69 cube，完整资源名在证据中。

- 正常 Editor PID146516 首次服务导入 13/13；PID146680 独立加载后，原生类型、完整 Source 像素摘要、切片数与实际 GPU 类型/尺寸全部通过。
- PID146680 将 13 个隔离源副本暂时改名，关闭 Override 后 13/13 Skipped，已有资产保留；恢复副本后显式 Override 13/13 Imported。没有改动原游戏文件。
- 原始 RG8/RGBA8 非二维数据使用无损存储，避免现有 BC7 重压缩破坏噪声/LUT。真实 GPU 数值检查发现旧 RGBA8 Perlin3D 最大 RGB 误差约 0.8275；修复后四份原始格式代表误差均小于 0.00049。此误差范围包含 RGBA16F 渲染目标采样/读回精度，不宣称 GPU 浮点逐位相同。
- 其余 BC 来源仍沿用原有重压缩策略，三份受测 LDR BC 代表最大误差分别约 0.02006、0.04322、0.05501，属于近似；六份受测 HDR 代表 RGB 读回最大误差为 0。
- 13 个诊断材质按全部 281 个有效切片/面采样 mip0。每层与源层顺序、方形八种/矩形四种方向比较，identity 均为最优；cube 按 D3D +X、-X、+Y、-Y、+Z、-Z 面方向核对。GPU 只比较 RGB；alpha 由完整 Source 像素摘要检查。该结果不证明游戏世界中的环境光旋转、原 mip 链或游戏特殊 shader 一致。

覆盖保存后，PID150176 独立重载并再次采样全部 281 层/面，结果一致；审查修复构建的 PID146764 再次独立检查 13 资产的 Source、实际 RHI 和保存的 CompressionNone，全部通过。结果见证据中的 `final_reload` 与 `gpu` 字段。图中未使用的平铺格统一置黑，不参与数值比较。

![独立源像素与 UE GPU 采样对照](evidence/2026-11-18-texture-shapes-gpu.png)

原生资产位置：`/Game/RE2UE/TextureShapesAcceptance/20261118/{MHWILDS,ONIMUSHA,PRAGMATA}`；诊断材质在 `/Game/RE2UE/TextureShapesAcceptance/Diagnostics`。这些是本机验收产物，不随插件分发。

## 材质边界与必要失败

现有二维材质输入不能直接采样数组、cube 或 volume：保留依赖纹理独立导入，关闭受影响输入并报告 `IncompatibleTextureShape`，已有非二维资产复用也检查确切类型。不假装把某一层当普通二维图。streaming 的形状、数组层数、编码与颜色空间必须兼容，尺寸不能比 base 小，否则保留有效 base 并报告。

新增原生回归覆盖 padded volume/array/cube、六层非 cube、下级 mip 截断、错误深度跨度、类型冲突、Override/用户值保留、streaming 形状/层数不兼容、已有数组不能绑定 BaseMap，以及同源其他有效线性用途保留。真实 RHI 检查先等待全部 mip 驻留：首次检查一个源 128² 数组只驻留 64²，等待 streaming 后通过；没有修改生产资产的 NeverStream 策略。

只读代码审查发现旧版 raw 记录可以互相重叠而未被拒绝；先用 legacy array/cube 各一个反例确认测试失败，再增加 raw 范围非重叠检查，允许对齐空隙，回归通过。额外只读审计 Wilds 18,252 个 v143221013 文件（含 17,728 streaming）与 DD2 65,125 个 v251211553 文件（含 27,204 streaming）：除前述 Wilds 零 images 输入外，83,376 份有效表均无跨 mip/层重叠。该审计只证明新边界检查与这些真实表兼容，不冒充全部像素解码或实导。

## 固定全库集合与失败重验

初次全库任务的每批结果原样保留。随后将这三个固定任务集合的全部 Failed/Cancelled 项按原 key 重验，共 1,421 项；不是重新挑一组易通过样本，也不把 Validate 当作实导/画面通过。

| 游戏 | 初次总项 | 初次 Validated / Failed / Cancelled | 本次重验 Validated / Failed | 合并最新 Validated / Failed |
| --- | ---: | --- | --- | --- |
| Wilds | 60,526 | 60,311 / 209 / 6 | 195 / 20 | 60,506 / 20 |
| 鬼武者 | 49,708 | 49,382 / 326 / 0 | 312 / 14 | 49,694 / 14 |
| PRAGMATA | 45,356 | 44,476 / 880 / 0 | 871 / 9 | 45,347 / 9 |
| 合计 | 155,590 | 154,169 / 1,415 / 6 | 1,378 / 43 | 155,547 / 43 |

初次 `InvalidTexture` 的 1,220 项中，本次 1,219 项变为 Validated，剩 1 个 Wilds `debugsplatindex.tex.143221013` 的 images=0 输入仍拒绝。重验成功总数还包含此前动画/FSM 等修复，不能全部归因于本次 TEX 改动。Validated 可能包含材质或链的降级警告；本表没有统计“完整视觉还原”数量，也没有把未区分的警告资产称为无降级通过。

剩余 43 项全部保留 key 与诊断：Wilds 8 个无可导入链组、6 个 MDF 源版本歧义、5 个异常 mesh、1 个零 images TEX；鬼武者 11 个无可导入链组、2 个冲突骨身份动作、1 个异常 mesh；PRAGMATA 9 个异常 mesh。没有删掉声明项或编造备用值来提升成功率。最新汇总覆盖上述固定库任务，不表示未知 hash 或全部当前 PAK 文件完成检查。

## 回归、更新与限制

最终构建成功；所选 10 项自动化均 Success（9 项无警告，1 项记录引擎联网探测 `generate_204` 超时，0 失败/0 未运行）。NullRHI 只计结构/导入回归，不代替前述正常 GPU 与重载。测试包括 `RE2UE.Formats.TextureShapes.*`、`RE2UE.Import.TextureShapes.*`、`RE2UE.Materials.TextureShapes.*`、`RE2UE.Formats.RGBA8.*`、`RE2UE.MultiGame.Readers`、`RE2UE.Materials.TextureColorSpaceUsage`。真实基准通过 `RE2UE_TEST_TEXTURE_SHAPES` 指向完整像素基准；既有多游戏基准由 `RE2UE_TEST_MULTIGAME_MANIFEST` 指定；DD2 source root 使用实际存在的 `F:/Reverse/REEngine/DD2`。

更新插件后重新 Validate；已有纹理需显式 Override 才会更新类型/压缩设置，关闭 Override 会保留用户资产。目标已有不同类型会明确冲突，应选择新的目标目录或由用户处理旧资产，不能静默替换。Reload 库不会迁移已有资产。普通二维材质的非二维输入仍关闭，后续需要按实际 shader 另行实现采样语义。

本轮将主标准提升到 R17，更新三游戏支持页；个人 `onboard-re2ue-game` 的材质/UE 已知问题参考同步更新，个人 skill 在仓库外，不包含于项目 Git 提交。完整九用途画面、其他 B01–B13 欠项与游戏效果对照继续按各游戏页记录，不因本增量自动通过。
