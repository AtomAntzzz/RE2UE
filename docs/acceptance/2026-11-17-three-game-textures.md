# 三游戏 TEX 读取与解码验收

本轮接入 `.143221013`、`.241106027`、`.251111100` 的已确认二维纹理布局，保留 DD2 既有版本。新布局区分逻辑 mip 表与物理 chunk 表；支持真实出现的 GDeflate 和完整连续 raw 数据，未知或不完整布局明确拒绝。高清 streaming 仍通过统一依赖准备流程选择，并保留所用源路径。

DXGI 格式覆盖 10、28、29、61、71、72、77、78、80、83、95、96、98、99，即 RGBA16F、RGBA8、R8、BC1/3/4/5/6/7 及相应颜色空间。BC6 的有符号标记从读取器传到像素解码，不把 signed 数据按 unsigned 解码。颜色空间保留实际格式与材质用途的区分。

## 实际验证

以三游戏目录盘点中的每个格式/版本组合选最小二维文件，共 48 份。独立 Python 解析器生成尺寸和紧密排列后的块数据 SHA-1，原生 `RE2UE.MultiGame.Readers` 逐文件核对并执行像素解码，48/48 通过。有符号 BC6 的全部 RGBA16F 像素另与 UE 附带的 Oodle 解码结果逐字节 SHA-1 一致；其余格式不扩大为独立逐像素验证。

对应 manifest 与原生结果保存在本次会话 `work/tex-formats.json` 和 `.results.json`。使用仓库 CMake 包装重新构建 GDeflate DLL，再生成全部 48 份参考，其记录与原 DLL 完全相同。交付 DLL 的 SHA-256 为 `1a0a0e834658571f6a7c23e7c73db30d62507c18331c76e8dcb374ab04aaaa7d`，本轮未用重建文件替换它。上游固定提交、ABI、源代码构建方式和许可证见 [GDeflate 说明](../../Source/ThirdParty/GDeflate/README.md)。signed BC6 使用随库保留许可的 bcdec 实现。

GDeflate 边界验证覆盖头、声明解压长度、tile 表和每块物理范围。上游解码器的末 tile 写入要求完整 64 KiB 缓冲，调用方按完整 tile 分配后再裁为有效长度；不能仅按最后有效字节数分配。

## 范围与更新

目前导入器仍接收单 image、depth=1 的二维纹理并生成 UE Texture2D；盘点中确有 cube、volume、array 和其他非二维形状，这些仍明确拒绝，不能称为全 TEX 支持。二维解码通过也不等于材质通道、实际 shader 或游戏画面对照通过，后者见[三游戏材质验收](2026-11-17-three-game-materials.md)。

旧纹理资产需显式 Override 或在新目录重建，读取器更新不会修改已保存资产。标准 B06 增加压缩纹理真实块数据对照和 signed/unsigned 区分，二维以外输出不计已接入。

2026-11-18后续：本文记录当时的二维支持范围。数组、单cube与volume已完成新的独立切片、原生资产、重载和GPU代表验收，当前范围与剩余限制见[非二维纹理报告](2026-11-18-three-game-texture-shapes.md)，不改写本报告原始样本或结论。
