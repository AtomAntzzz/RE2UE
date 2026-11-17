# GDeflate 纹理解码

Win64 解码器来自本机已构建并交付的 `fmt_RE_MESH` GDeflate 工具，SHA-256：`1a0a0e834658571f6a7c23e7c73db30d62507c18331c76e8dcb374ab04aaaa7d`。

底层为 Microsoft DirectStorage 提交 `c53f1499d5f67a61b69a1a348d22dcd2b4cb4ede` 的 GDeflate（Apache-2.0）与 libdeflate（MIT），许可证与 notices 随本目录保留。导出函数 `pragmata_gdeflate_decompress(output, outputSize, input, inputSize)` 返回 1 表示成功，使用单线程解码；`pragmata_gdeflate_abi_version()` 为 1。

RE2UE 在调用前验证 tile header、解压长度、全部 tile 的物理范围，并为末块预留完整 64 KiB 输出空间。上游解码器自身不会验证这些边界，不能直接把未验证文件传进去。该文件名是既有 ABI 名称，不限定 PRAGMATA 游戏。

本目录提供相同 ABI 的最小包装源代码和 CMake 工程。使用上述固定提交的 DirectStorage 源码，在 Visual Studio 2022 x64 环境构建：

```powershell
cmake -S Source/ThirdParty/GDeflate -B work/gdeflate-build -A x64 -DDIRECTSTORAGE_ROOT=<DirectStorage checkout>
cmake --build work/gdeflate-build --config Release
```

输出为 `work/gdeflate-build/Release/pragmata_gdeflate_x64.dll`。重新构建后应重新运行真实纹理解压、块数据与像素对照；工具链变化不保证 DLL 文件哈希相同。
