# DD2 validation and native task results

> **For agentic workers:** Use superpowers:executing-plans. Continue in the existing checkout linked into G004; preserve pre-existing UI/localization edits.

**Goal:** Implement the user's native UE validation summary/log, accurate status icons, and repair DD2 library validation based on a reproducible random 20 followed by the full catalog.

**Architecture:** Keep the shared Prepare pipeline for validation/import. Resolve recoverable material/texture dependencies without discarding usable geometry; preserve errors for invalid geometry and unsafe paths. Display readiness separately from appearance warnings using existing UE revision-control brushes and SExpandableArea.

**Tech Stack:** UE 5.8 C++, Slate, Automation Framework, existing localization gather.

**Spec:** User request dated 2026-11-03 in this chat; scope is DD2 local catalog/source root, MESH/MDF/TEX reading and Validate. Full shader fidelity, export and game runtime are not implied.

## Global Constraints

- Reuse UE native widgets/icons. English source uses stable NSLOCTEXT keys and FText::Format; logs collapse initially like Revision Control Login.
- Report exact numerator/denominator and remaining causes. More than ten independent root causes permits stopping at >=85%; ten or fewer are all to be investigated and repaired where input exists.
- Keep missing source geometry and malformed binary ranges explicit. Missing optional appearance data uses documented defaults and remains visible in diagnostics.
- Preserve existing user edits and source game files. No speculative compatibility frameworks.

## Review Focus

- Optional missing MDF/texture must preserve usable mesh and material-slot order.
- A present but incompatible streaming texture must retain the valid base texture.
- Successful validation with appearance warnings must be visibly ready to import.
- Corrupt geometry must not be counted as success.
- Cache from the previous validation rules must be invalidated.

### Task 1: Reproducible native validation survey

- [x] Add `Tests/RELibraryValidationTests.cpp`: load installed catalog, fixed-seed shuffle, random 20 or complete mesh population, call StartValidate through the actual subsystem and installed DD2 binding, save per-item JSONL results and aggregate counts. Release mesh payload per item during validation.
- [x] Run random 20 on current code and record actual failures before changing validators.

### Task 2: Repair evidenced format/dependency problems

- [x] Inspect bytes/reference layouts for observed mesh failures; add focused regressions, repair parser semantics without removing bounds checks.
- [x] Repair material lookup, missing slots and optional streaming behavior; ensure ImportPrepared supports the exact defaults validation chooses.
- [x] Re-run random 20, then full catalog. Group failures by root cause and iterate according to the user's threshold; record degraded appearance separately.

### Task 3: Native task UI and truthful state

- [x] Update `SREAssetBrowser.cpp`: localized summary rows, native expandable log, native revision-control status brushes, explicit readiness and warning text.
- [x] Advance validation cache signature, test status behavior and refresh localization.

### Task 4: Verify and report

- [x] Build G004Editor, run relevant and full RE2UE automation suites with real DD2 root, inspect actual UI where available.
- [x] Review changes; update DD2 support and acceptance report with exact survey counts, warnings, remaining failures and evidence paths.
