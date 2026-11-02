# NSACloud workflow alignment and tolerant extraction

## Implemented behavior

- Extraction uses NSACloud's 12 functional categories, with every category initially selected. Unknown suffixes belong to Other Files. Catalog browse whitelist does not restrict extraction. Preview shows selected resource counts and uncompressed sizes by category/archive.
- Extraction continues after individual archive, resource, path or output failures. Completed outputs remain available. The UI distinguishes written, existing/skipped, failed and missing counts, with a saved detailed report under the project's `Saved/RE2UE/ExtractionReports` directory. Cancellation remains explicit.
- Resource encryption types 1–5 use the reference algorithm. raw/Deflate/Zstd/chunked resources are streamed to temporary files before atomic publication; disk extraction no longer uses a single int32-sized output array.
- Creation defaults to a RETool list, provides the reference game selector and list download link, and exposes the browse whitelist. Names include platform/language labels; Prefab/UserData/Scene categories match the converter. Type versions follow the reference's sorted input order: each later record replaces the previous type version, including duplicate logical paths.
- Bad individual list records and optional JP2 files are reported without discarding the valid library. Safe unknown suffixes remain in the catalog and source paths. Quoted source paths are accepted.
- Created libraries have an editable catalog workspace. Library tools support editing names/categories/tags, saving and reloading, separate package export, upstream-format diff ZIP export, and independent thumbnail import/render/reload. Hidden catalog entries and variants are preserved. Original package members and custom metadata survive export.
- Workspace saving uses atomic replacement. Optional broken thumbnails keep the original packaged thumbnail. A broken diff baseline disables only diff export; editing and repackaging remain available.
- Saved catalogs are isolated by source package size and modification time. Updating a package at the same path preserves old edits in their previous workspace and loads the new catalog with a warning, rather than silently replacing the new catalog with stale edits. An already-open old editor can still save its edits, but must reopen before packaging against the updated source.

## Verification evidence

Evidence directory: `Saved/Acceptance/2026-11-03-workflow/` (local, not source-controlled).

- Final `build-final2.log`: G004Editor build succeeded. `test-final.log` / `tests-final.json`: 49 selected tests passed (47 without warnings, 2 with warnings), 0 failed, 0 not run. Selection is recorded in `tests-selection.txt`; scope includes extraction, creation, workspace, Slate workflow delegates, browser regressions and localization. This is not the full model import suite.
- `localize.log`: localization gather/compile succeeded. New untranslated Chinese entries fall back to English; this does not establish complete Chinese translation coverage.
- GUI smoke check with the final DLL: Create New Asset Library shows list-file default, game selector, download link, browse whitelist and optional thumbnail controls. Edit Library Catalog loads all 239,411 DD2 records and exposes Save / Generate Diff / Package. Extract Game Files shows all 12 categories selected, archive selection, completion-folder option and report entry. GUI inspection did not launch a full-game extraction; automated real-DD2 extraction covers five selected resources, including the encrypted USER resource below.
- `test-red.log`: observed failures before fixes for category controls, mixed type versions, reference labels, malformed record continuation, resource encryption and continue-after-error.
- `test-workspace-red.log`: workspace open failed before implementation.
- `test-second-red.log`: observed missing standalone thumbnail initialization and optional JP2 abort behavior.
- `test-integrated.log`: real archive decoding, encrypted resources, continued extraction, streamed codecs and a real 2 GiB + 16 byte resource passed. The remaining failures were the intentionally pending unknown-suffix/quoted-path changes and an invalid 4x4 JP2 test fixture, later changed to 64x64. Do not treat the latter as a behavior-level red test.
- Independent DD2 type-1 oracle: `F:/Reverse/REEngine/build/re2ue-pak-reference/dd2-resource-cipher.json` and `.bin`, 2692 bytes, SHA256 `f902e0ee8562cbe6ba8387536d8d495ea30affcc4415341e2b12a90aff3daae8`. Resource: `natives/stm/appsystem/item/itemshopdata/itemshopadditionaldata.user.3`. Verified against plugin output; subsequent UI workflow also includes this resource.

## Deliberate remaining boundaries

- Unknown archive layout/version or an unreadable directory cannot supply reliable offsets: report that archive and continue with others. Unknown resource compression/encryption is reported for that resource, without stopping the batch or publishing undecoded bytes.
- Path traversal, reserved device paths, junction destinations, failed writes and failed atomic replacement remain errors for the affected file. These checks protect actual output integrity.
- `Read(TArray<uint8>)` remains constrained by its in-memory API; extraction streams to disk. Directory tables still use UE int32 containers.
- Encryption types 2–5 have synthetic independent fixtures; real game evidence currently covers type 1. No claim of exhaustive validation across every game or every PAK entry.
- Thumbnail rendering uses the existing supported mesh importer and neutral material renderer. This work adds the independent maintenance workflow, not universal game-format/material support. Unsupported model formats remain per-model thumbnail failures; valid JP2 import and library creation still work.
- Latest DD2 extraction does not establish latest DD2 model/material/texture import compatibility. Old import acceptance tests needing the currently empty `F:/Reverse/REEngine/DD2Game` sample directory are excluded from this run; this is not a full import-suite pass.
