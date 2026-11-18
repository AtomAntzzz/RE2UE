# PRAGMATA 视频目录与解包

原库有 79,039 条记录，选择“视频”会得到 0 条。本次合并本机两份发行版文件名清单，核对当前 Steam 版本 24543093 的全部 10 个 PAK。清单中有 112 段可定位的视频，每段各对应一个普通文件和一个流式文件。

新版完整库有 **79,151 条记录**，保留原库的 79,039 条，新增 112 条带实际平台和版本后缀的 MOV。视频内容已放进原提取目录，路径以 `F:/Reverse/REEngine/PRAGMATA/natives/stm/movie` 和 `streaming/movie` 开头。原版安装目录只读。同名已有文件先按源内容核对，相同的保留。

在 UE 的原生提取测试里重新解出 224 个文件，与单独读取游戏包得到的 224 个文件逐字节相同，共 6,073,320,339 字节。再跑一遍，已有的 224 个文件均跳过。这里检查了资源文件，可以用这份库按视频用途提取。原游戏播放器和视频播放效果不在这次测试内。

[安装新版完整库](<F:/Reverse/REEngine/output/PRAGMATA-Movies/PRAGMATA_WithMovies.reassetlib>) · [逐文件来源、大小与校验值](evidence/2026-11-18-pragmata-movies.json)

本机已为新版库建立 `PRAGMATA_WithMovies` 绑定，源目录为 `F:/Reverse/REEngine/PRAGMATA`。原固定库的验证历史保留。这次补的是提取目录，未新增视频格式转换功能。
