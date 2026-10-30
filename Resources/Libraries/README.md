# 安装窗口官方图片

每款游戏两张独立 PNG：`*_Thumbnail.png`（256×256，卡片）与 `*_Screenshot.png`（Steam 原尺寸 460×215，详情）。16 个库对应 14 款游戏；RE2、RE3 的 RT / DX11 版本分别共用所属游戏图片。

另按用户要求预留《鬼武者：剑之道》的 `ONIWOTS_Thumbnail.png` / `ONIWOTS_Screenshot.png`，供后续新库使用；`ONIWOTS` 只是本地素材文件前缀，尚未写入库下载配置，也不代表已接入导入支持。包含预留素材共 15 款游戏、30 张 PNG。

Thumbnail 保留 [Capcom France 官方游戏页](https://www.capcomfrance.fr/jeux/) 的原有图片。Screenshot 改用各游戏 Steam 商店页面中 `img.game_header_image_full` 的 `src`，包含预留的《鬼武者：剑之道》；MHRSB 的 Screenshot 使用 Monster Hunter Rise 本体页面（Steam app 1446780），Thumbnail 保留原有官方方图。每张图的原始 URL、页面、SHA-256、裁切框和输出尺寸见 [sources.json](sources.json)：游戏层 `page` 为 Thumbnail 来源，`Screenshot.page` 为 Steam 来源。游戏美术和 logo 的版权属于 CAPCOM，不随插件代码许可证授权。

方图采用官网已有方形宣传图；MHS3 原图为 1024×1052，上下各裁 14 像素；其他方图不裁主体。Thumbnail 文件与来源记录保持不变。Steam 主图均按原始 460×215 转为 PNG，不缩放、不裁切、不添加黑边。详情预览框固定为原尺寸 460×215，UI 不缩放、不做居中裁切。默认窗口为详情栏保留图片和滚动条所需宽度。窗口变窄时预览仍保持固定尺寸，超出可用区域的部分被裁掉，不挤压或缩放。没有生成式改图、重绘 logo 或拉伸比例。

安装 Pillow 后运行 `python scripts/prepare-library-art.py` 可按记录重建；只重建详情图使用 `--role Screenshot`。原文件缓存于忽略目录 `Saved/OfficialLibraryArt/originals`，文件名包含源图 SHA-256，避免更换来源后复用旧缓存。插件运行时只读取本目录 PNG，不下载网页图片。
