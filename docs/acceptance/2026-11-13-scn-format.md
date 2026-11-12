# DD2 SCN21 scene reader

Scope: extracted DD2 collection under `natives/stm`, SCN21 / RSZ16, import/read direction, UE 5.8.4. The game executable build ID is not independently recorded. This report does not claim scene rendering or gameplay parity.

## Evidence

- 53,345 / 53,345 source files readable; 0 failed, 0 cancelled. Native reader identifies 416,626 scene/folder nodes, 153,734 mesh components, and 55,653 nested scene references.
- An independent Python sequential decoder using the source schema also consumed every file exactly to EOF. Native decoding additionally validates object references, parent cycles, transforms and resource paths.
- `RE2UE.Scene.Reader` and `RE2UE.Survey.SceneReader`: 2 passed, 0 failed. The reader test was first observed failing with the unimplemented reader, then passing; it covers actual HLOD references, changed position/scale, truncated data, invalid RSZ pointer, and self-parent cycle.
- Build succeeded. Evidence: `Saved/Acceptance/scn-2026-11-12/{native-survey.json,test-reader.log,build-reader.log}`; detailed research data is local/ignored.

## Format decisions

SCN21 object/folder records point into the RSZ object table, which maps to instance IDs. Components follow their owner in that object table. RSZ instances have no length prefix; unsupported layouts cannot safely be skipped by searching for the next name. Strings are length-prefixed UTF16. Field alignment is relative to the entire file; the RSZ base itself can be unaligned.

The local alphaZomega DD2 dump predates this collection. The newer [REasy dump at commit 955cfdc](https://github.com/kagenocookie/REasy/blob/955cfdcc90c4f621c367e31010a2c1e71326af3e/resources/data/dumps/rszdd2.json) covers all 2,246 observed types. Its MIT license is included. Four observed CRC differences share layouts confirmed by complete sequential parsing; their names and update procedure are recorded in `Config/RSZ/README.md`. The bundled table accepts observed CRCs only. The latest dump at research time changes some CRCs again and is not substituted automatically.

The NSACloud `rszmini` implementation was used to independently check outer headers and resource tables; its disabled instance-decoding code is not a complete scene placement implementation.

Coordinates use the existing proper rotation `(-x,z,y)` and meters to centimeters, including the quaternion vector part. Scale axes reorder to `(x,z,y)`. Folder universal offsets use source doubles. Explicit mesh/MDF pairs and nested scene paths are retained. Unsupported components are counted by class; joint constraints produce a diagnostic rather than being silently treated as restored.

## Remaining work / limits

At the reader-only checkpoint this part was `readable`, not yet `previewable`. The subsequent [independent level import report](2026-11-13-scn-import.md) records completed level generation, nested scene expansion, representative mesh/material imports, save/reload and visible verification. This does not implement source scripts, AI, physics, lights, audio, VFX, runtime streaming or per-instance material overrides. Other games and future type/CRC profiles remain unverified.
