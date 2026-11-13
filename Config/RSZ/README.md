# DD2 scene layouts

`DD2Scene.json` contains 2,246 object layouts observed in the extracted DD2 SCN21 collection. Field records are `[size, alignment, is_array, is_utf16_string]`. Alignment is relative to the **whole SCN file**, not the RSZ start (the latter need not be aligned).

Source: [kagenocookie/REasy RSZ dump](https://github.com/kagenocookie/REasy/blob/955cfdcc90c4f621c367e31010a2c1e71326af3e/resources/data/dumps/rszdd2.json), commit `955cfdcc90c4f621c367e31010a2c1e71326af3e`, MIT; license retained alongside the data. The newer dump changes some layouts/CRCs, so updates must be validated rather than replacing this file blindly.

CRCs are the actual observed values in the corpus. Four types differ from that dump's recorded CRC: `app.CharacterLookAt`, the HitController request/stop dictionary, `app.WwiseResidentContainerRegister`, and `app.TitleEnvController`. Sequential decoding of all 53,345 source files consumes the entire data with these layouts; native parser validation is recorded in the acceptance report. Unknown type/CRC pairs are rejected, not guessed or skipped by scanning for strings.

Regenerate with `scripts/build_scene_schema.py DUMP_JSON EXTRACTED_ROOT Config/RSZ/DD2Scene.json`, then build and run `RE2UE.Scene.Reader` and `RE2UE.Survey.SceneReader` with the same source root. Keep new profile evidence and licensing with any update. This table does not enable other games.

## DD2 MOTFSM2.45 layouts

`DD2Motfsm.json` contains the 1,488 types observed across the 280 extracted `.motfsm2.45` files. It retains field names, types, sizes, alignments and array flags from the same MIT REasy commit `955cfdcc90c4f621c367e31010a2c1e71326af3e` linked above; `LICENSE.txt` applies. There are no CRC overrides or fallback layouts. All type/CRC pairs match in 265 files; 15 files use `app.HumanLivRolFacialRequestOnTalk` CRC `cc49e96b` instead of the dump's `bfd95585` and remain unsupported.

The initial ch00 samples contain 6,640 and 2,798 action-section instances respectively, plus separate selector/condition sections. The original 766-type subset passed native Reader/Dependency tests and parsed 25/280 files in the first native survey. The expanded subset now passes independent sequential decoding, section-end padding and all reference checks on 265/280 files. The expanded native Reader, InlineStruct and Survey tests passed in test-core-4: 265 readable files, 15 rejected CRC mismatches, and no other structural failures. The tests also cover the inline `(uint32,string)` tuple, static-action binding and raw-UVAR preservation. Unknown type/CRC pairs and unknown inline struct layouts are rejected. The old alphaZomega DD2 dump must not be used as an automatic fallback.

The format, sample SHA256 values and declared limitations are in [MOTFSM format evidence](../../docs/acceptance/2026-11-13-motfsm-format.md). The table provides serialized data, not game action implementations or evaluated UVAR logic. A schema update requires repeating CRC, section-end and reference validation on the declared sample set before widening support.
