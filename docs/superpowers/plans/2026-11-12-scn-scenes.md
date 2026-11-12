# DD2 SCN scene import implementation plan

> Execute inline using superpowers:executing-plans; commit each verified part.

**Goal:** Import DD2 SCN21 into a separate UE level, preserving scene nodes, hierarchy and mesh placement.

**Architecture:** A native reader decodes RSZ instances using a bundled, attributed DD2 field schema. Scene preparation resolves distinct mesh/material pairs through existing geometry and material preparation. A scene builder saves a standalone world without replacing the user's current level.

**Tech stack:** UE 5.8 C++, existing RE2UE library/task pipeline, JSON schema metadata.

**Spec:** User requested SCN integration and selected independent `.umap`; missing optional inputs must not discard usable scene content.

## Constraints and review focus

- Scope is DD2 SCN21 import, not source export or RE gameplay execution.
- Source coordinates use the established `(-x,z,y)` basis and meters to centimeters.
- Do not read through unknown RSZ layouts by guessing byte offsets.
- Preserve explicit scene MDF bindings; different bindings must not overwrite one shared mesh's materials.
- Missing dependencies produce diagnostics and retained nodes. Invalid structure produces a boundary error.
- Keep the current editor world untouched; replacing an actively edited destination map must fail clearly.
- Exercise folder parents, child transforms, repeated mesh instances, malformed offsets and save/reload.

## Part 1: reader and format evidence

- [x] Compare actual type/CRC pairs and sequential layouts with attributed primary schema sources.
- [x] Add `Formats/RESceneReader.h/.cpp`: `ReadScene(Bytes, Source, Scene, Error)` returns nodes, transforms, explicit resource references and diagnostics.
- [x] Add `Tests/RESceneReaderTests.cpp`: representative source objects plus truncated and invalid hierarchy inputs; verify transform conversion and resource normalization.
- [x] Build, run reader tests and corpus survey; record actual coverage and unknown types.
- [x] Update format knowledge/report and commit.

## Part 2: independent level import

- [x] Extend `REValidation` with scene preparation and explicit MDF selection for child meshes.
- [x] Add `Import/RESceneBuilder.h/.cpp`, integrate target planning and saved world output in `REAssetBuilder`.
- [x] Expose SCN in the library/browser using native World icons; update the installed catalog view as needed.
- [x] Add import tests covering repeated references, missing mesh, hierarchy, current-world preservation, save/reload and keep/override.
- [x] Build and run tests; import representative real scenes and inspect the editor visually.
- [x] Record limitations and user operations, update the onboarding skill, review diff and commit.
