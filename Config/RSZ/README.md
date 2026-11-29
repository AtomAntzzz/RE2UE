# DD2 scene layouts

`DD2Scene.json` contains 2,246 object layouts observed in the extracted DD2 SCN21 collection. Field records are `[size, alignment, is_array, is_utf16_string]`. Alignment is relative to the **whole SCN file**, not the RSZ start (the latter need not be aligned).

Source: [kagenocookie/REasy RSZ dump](https://github.com/kagenocookie/REasy/blob/955cfdcc90c4f621c367e31010a2c1e71326af3e/resources/data/dumps/rszdd2.json), commit `955cfdcc90c4f621c367e31010a2c1e71326af3e`, MIT; license retained alongside the data. The newer dump changes some layouts/CRCs, so updates must be validated rather than replacing this file blindly.

CRCs are the actual observed values in the corpus. Four types differ from that dump's recorded CRC: `app.CharacterLookAt`, the HitController request/stop dictionary, `app.WwiseResidentContainerRegister`, and `app.TitleEnvController`. Sequential decoding of all 53,345 source files consumes the entire data with these layouts; native parser validation is recorded in the acceptance report. Unknown type/CRC pairs are rejected, not guessed or skipped by scanning for strings.

Regenerate with `scripts/build_scene_schema.py DUMP_JSON EXTRACTED_ROOT Config/RSZ/DD2Scene.json`, then build and run `RE2UE.Scene.Reader` and `RE2UE.Survey.SceneReader` with the same source root. Keep new profile evidence and licensing with any update. This table does not enable other games.

## DD2 MOTFSM2.45 layouts

`DD2Motfsm.json` contains the 1,488 types observed across the 280 extracted `.motfsm2.45` files. It retains field names, types, sizes, alignments and array flags from the same MIT REasy commit `955cfdcc90c4f621c367e31010a2c1e71326af3e` linked above; `LICENSE.txt` applies. There are no CRC overrides or fallback layouts. All type/CRC pairs match in 265 files; 15 files use `app.HumanLivRolFacialRequestOnTalk` CRC `cc49e96b` instead of the dump's `bfd95585` and remain unsupported.

The initial ch00 samples contain 6,640 and 2,798 action-section instances respectively, plus separate selector/condition sections. The original 766-type subset passed native Reader/Dependency tests and parsed 25/280 files in the first native survey. The expanded subset now passes independent sequential decoding, section-end padding and all reference checks on 265/280 files. The expanded native Reader, InlineStruct and Survey tests passed in test-core-4: 265 readable files, 15 rejected CRC mismatches, and no other structural failures. The tests also cover the inline `(uint32,string)` tuple, static-action binding and raw-UVAR preservation. Unknown type/CRC pairs and unknown inline struct layouts are rejected. The old alphaZomega DD2 dump must not be used as an automatic fallback.

The format, sample SHA256 values and declared limitations are in [MOTFSM format evidence](../../docs/acceptance/2026-11-13-motfsm-format.md). The table provides serialized data, not game action implementations or evaluated UVAR logic. A schema update requires repeating CRC, section-end and reference validation on the declared sample set before widening support.
## 三游戏 SCN21 精确布局（2026-11-17）

`AdditionalScenes.json` 增加本轮荒野、PRAGMATA、鬼武者实际场景中出现的 3,192 个精确 `(type, CRC)` 布局。读者不按路径或 `.scn.21` 后缀猜游戏，同一个 type 的不同 CRC 可以有不同字段表；未知组合仍拒绝。DD2 既有表保留，新增表不覆盖其组合。

来源为 REasy 的对应当前或历史 dump，完整 commit URL、SHA-256、每个布局的来源见 `AdditionalScenes.sources.json`。沿用本目录 REasy MIT 许可证。不能用当前最新 dump 替换旧 CRC：荒野本集合同时保留了 2025 年多个版本的类。

- 鬼武者与荒野这批灯光布局缺少 DD2 第 23 项 `NotBeautyIntensityScale`。从 `Unit`/`Direction` 起字段向前移动一项，表中明确记录 `lightFieldOffset=-1`；荒野局部光还缺少 `InfluenceRadiusTail`，从 `UseCustomAttenuation` 起再向前移动一项，记录 `lightAttenuationOffset=-1`。PRAGMATA 的对应字段位置与 DD2 相同。灯光本身仍使用现有 UE 近似。
- 荒野 `app.FoliageSetting` CRC `95afa203` 第 28 项 `_MaterialValues` 是内嵌 `app.FoliageBAB.VALUE` 数组。dump 原来的 `size=1` 是未展开结构占位。其精确子类型 CRC `ad0cf490` 的固定字段占 39 字节、对齐 4 字节；生成器从子字段重新计算，不扫描字符串或猜下一个实例位置。
- DD2 与新 dump 的 `via.physics.SphereShape` 同一 CRC 使用不同的固定字段分组，但总存储相同；保留 DD2 已验证的字段表，没有替换已有支持。

使用 `scripts/build_additional_scene_schema.py --sources Config/RSZ/AdditionalScenes.sources.json --dump-directory DUMPS --base-schema Config/RSZ/DD2Scene.json --profile GAME_SCENE_PROFILE.json [--profile ...] --output Config/RSZ/AdditionalScenes.json` 可重建。输入 profile 是实际 SCN 实例头得到的 type → CRC 列表；输入 dump 必须匹配已记录哈希。生成后用 `scripts/survey_scene_profiles.py` 和原生 Reader 测试复查同一集合。独立读取、原生读取、真实导入与重载分别见[本轮报告](../../docs/acceptance/2026-11-17-three-game-scene-chain.md)。

## 模型所属 PFB18 的物理链（2026-11-26）

`ChainOwners.json` 保存两款游戏实际拥有者中出现的 33 种精确 type/CRC 布局，只保留串行读取所需的字段元数据。鬼武者来自本目录 `AdditionalScenes.sources.json` 所列 `oniws-rsz-0.json`，PRAGMATA 来自同一清单的 `pragmata-c244f86.json`。原始文件的 SHA-256 与清单一致，沿用本目录 MIT 许可证。组件字段、完整源文件读取以及原生资产回归见[模型自动关联物理链](../../docs/acceptance/2026-11-26-mesh-chain-owners.md)。

## DMC5 SCN19 / PFB16

`DMC5Scene.json` selects exact local instance type and CRC pairs observed in build 24901913. The source is the MIT [REasy DMC5 dump](https://github.com/seifhassine/REasy/blob/dda637f10ebc57a0ecd4ca22affc49b65f0e511c/resources/data/dumps/rszdmc5.json) at commit `dda637f10ebc57a0ecd4ca22affc49b65f0e511c`. Regenerate with `python scripts/build_scene_schema.py --dmc5 DUMP_JSON EXTRACTED_ROOT Config/RSZ/DMC5Scene.json`. Unmatched CRCs are excluded. The 24-byte RSZ8 embedded-user-data records refer to bounded embedded blocks. Scene actors are decoded from the outer instance stream.


`DMC5SceneRecords.json` contains the lengths and SHA-1 fingerprints of 31 distinct serialized records for seven legacy type/CRC pairs in 196 scene and prefab files. The exact-byte reader preserves the instance ID, type, CRC and byte payload in the saved level's `RE2UE.Scene.PreservedRecords` metadata. Unseen payloads fail validation. The array `app.EstimationManager.EstimationSaveData.unadaptedEstimation` uses per-member alignment from the child layout `c009b3cc/bad02a94`; its size-one dump entry is a placeholder. See the [DMC5 scene acceptance report](../../docs/acceptance/2026-11-27-dmc5-scenes.md) for how the record boundaries were verified.


## RE4 SCN20 / PFB17 and MOTFSM43

The RE4 tables use the [MIT REasy RE4 dump](https://github.com/kagenocookie/REasy/blob/955cfdcc90c4f621c367e31010a2c1e71326af3e/resources/data/dumps/rszre4.json), SHA-256 5f841b5eddf9c7f5767a0971cc5fe5f46b1f0b1fec73c691c17ddb4533e15792. Regenerate the full scene subset with `python scripts/build_scene_schema.py --re4 --re4-history RE_RSZ_CHECKOUT DUMP SOURCE OUTPUT`. The type-plus-CRC scene keys also cover historical layouts with exact CRCs from the [pre-DLC dump](https://github.com/alphazolam/RE_RSZ/blob/56f45a82001a05d6fc9f6c2dc2b97f00a64acf6e/rszre4.json) and the [later RE_RSZ dump](https://github.com/alphazolam/RE_RSZ/blob/33a5bdede5e050a5e66cbf33f90e4126161475bf/rszre4.json). The gun component of two prefabs uses [another pinned RE_RSZ revision](https://github.com/alphazolam/RE_RSZ/blob/208fbcf031ff48ff54fbe3d87aef075e1af575cc/rszre4.json). Their MIT notice is in LICENSE-RE_RSZ.txt. Source counts and native results are recorded on the [RE4 support page](../../docs/re-engine-games/re4-support.md).

## PRAGMATA 毛发装扮 PFB18

PragmataGroomPrefabs.json 描述六款发型的八个装扮预制体使用的 RSZ 布局。字段顺序与实际类型 CRC 匹配；via.render.Strands 的第 13 项保存曲线路径，第 1 项保存启用状态。RE4 的 PFB17 使用 RE4Scene.json，相应字段为第 11 项和第 1 项。

除 app.CharacterHairParts 外，字段取自 [REasy 3fe0ad9](https://github.com/seifhassine/REasy/blob/3fe0ad9baa168bdea1b48fb133080a6e9c0a9aea/resources/data/dumps/rszpragmata.json)。app.CharacterHairParts 的实际 CRC 为 6a350fe6，采用 [RE_RSZ 871a1d5](https://github.com/alphazolam/RE_RSZ/blob/871a1d5c4c7b81c60c966d73ee63f4c4413ab56e/rszpragmata.json)。许可证见同目录 LICENSE.txt 与 LICENSE-RE_RSZ.txt。
