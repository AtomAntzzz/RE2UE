# G004 本机正式库合并和验收库归档

2026-11-25，在用户正在运行的 G004 编辑器（PID 34076）安装并读回四个正式库。平台均为 `stm`，库目录为 `%LOCALAPPDATA%/RE2UE/Libraries`。下表的 JP2 是合并时包内已有的缩略图。

| 正式库 | 目录记录 | 包内 JP2 | 已绑定的解包源目录 |
| --- | ---: | ---: | --- |
| DD2 | 304,575 条原始行 | 5,392 | `F:/Reverse/REEngine/DD2` |
| MHWILDS | 282,038 | 11,128 | `F:/Reverse/REEngine/MHW` |
| ONIMUSHA | 108,743 | 1 | `F:/Reverse/REEngine/OnimushaWOTS` |
| PRAGMATA | 79,151 | 1 | `F:/Reverse/REEngine/PRAGMATA` |

荒野保留 NSACloud 的 280,817 个不同来源标识（来自 293,953 行，以路径、平台和语言区分），沿用原分类、标签和名称，并逐张比较全部 11,128 个 JP2 的内容。新版包含 `MHWILDS_SystemModels_20261118` 的全部 192,832 条带版本记录，白名单合并为 12 种类型。重名的本地版本按行保存。旧库中被当前 PAK 排除的 12 个版本留在备份中。已逐行验证来源键和有效版本唯一，压缩的目录基线解码后与新版 TSV 完全一致。[荒野当前版本的依据](2026-11-18-mhw-system-models.md)

鬼武者的 72 个 DLC 源文件中，38 个已在正式解包目录，另补入 34 个，全部逐字节核对一致。PRAGMATA 纳入 112 条视频记录。两款游戏各自保留了一张模型实渲验收图。DD2 使用用户编辑器原包，SHA256 和项目导入目标均与操作前一致。正式库绑定经编辑器接口逐项读回，荒野的 `STMESH Files` 收藏和历史目录已迁移，项目设置移除与已归档库对应的 18 个配置段。[鬼武者 DLC](2026-11-18-onimusha-dlc-motion-owners.md) · [PRAGMATA 视频](2026-11-18-pragmata-movies.md)

**两个 AppData 视图。** 操作前，Codex 的同名路径会读到 Windows 应用缓存里的旧库；用户编辑器的原生目录也缺少三个较新的补充库和 `Bindings.ini`。从编辑器进程及 Codex 各自备份后，经编辑器发布正式库，并移出覆盖旧内容的缓存文件。最终从两个进程检查打开文件的实际路径与 SHA256，均指向相同的四个包。四个 ZIP 均通过完整性检查。本轮验证了库、版本、配置和已有图片；覆盖全部模型的渲染单独验收，插件支持标准无需修订。

## 本机证据和回退

[本机备份和发布目录](<F:/Reverse/REEngine/output/LibraryMerge-20261125-003735/>) 内有 `NativeBefore`（编辑器看到的原库、索引、工作区和项目设置）、`CodexBefore`（操作前 Codex 看到的合并视图）、`CodexBindings.ini` 及 `Merged`（发布内容）。[校验记录](<F:/Reverse/REEngine/output/LibraryMerge-20261125-003735/merge_evidence.json>) 包含四个正式包哈希。

1. 如需回退，先关闭 G004 编辑器，另存当前库、配置和缩略图，以保留这次合并后的用户修改。用不受应用缓存重定向的普通终端，将 `NativeBefore/Libraries` 还原到原生库目录，并还原 `NativeBefore/Settings.ini` 到 `F:/UEProject/G004/Saved/RE2UE/Settings.ini`。原生目录以前没有 `Bindings.ini`，将新建的该文件移到回退备份中。
2. 需一并恢复 Codex 原视图时，将 `%LOCALAPPDATA%/Packages/OpenAI.Codex_2p2nqsd0c76g0/LocalCache/Local/RE2UE/Archived-Overlay-20261125-003735` 中的库文件还原到其同级 `Libraries`，`Bindings.ini` 还原到同级 `RE2UE` 目录。原生旧库另有一份保存在 `%LOCALAPPDATA%/RE2UE/Archived-LibraryMerge-20261125-003735`。
3. [补入的 DLC 文件清单](<F:/Reverse/REEngine/output/LibraryMerge-20261125-003735/added_DLC_sources.json>) 只列出 34 个本次新建的源文件。若还要还原解包目录，对照独立 DLC 源核实内容仍相同后，将清单中的文件移出正式解包目录。打开编辑器，核对还原后的库、绑定和收藏。
