# Library workflow alignment implementation plan

> Implement the user's approved NSACloud baseline and explicit continue-on-error policy. Use focused parallel implementation and one integrated build/test pass.

**Goal:** Align extraction categories and library creation/maintenance with NSACloud while extracting every independently readable resource.

**Architecture:** Keep native Slate UI and existing RE library ZIP/TSV/GameInfo formats. Collect per-resource and per-archive problems, preserve successful outputs, and report partial completion explicitly. Keep path validation and atomic publication; do not label unsupported bytes as decoded data.

**Tech Stack:** UE 5.8 C++, Slate, existing zlib/Zstandard and cryptography support.

**Spec:** User requests in this chat, NSACloud local reference, Excalidraw sections 3.2/3.3. Later type-version records replace earlier records, as explicitly requested.

## Tasks

- [x] Restore all 12 extraction categories and reference suffix membership, including Other for unknown suffixes. Show preview storage/counts and complete/failed/missing/skipped counts, with a persistent detailed report. Test category selection through Slate delegates.
- [x] Decode resource encryption implemented by the references. Continue after a failed resource or archive, preserve patch priority, and test a bad item between good items, missing files, cancellation, and real DD2 encrypted data. Audit unsupported format/layout/buffer guards.
- [x] Align creation game selection, list download link, configurable browse whitelist, display labels, and later-version overwrite. Report malformed input records without discarding valid records. Test mixed versions and platform/language variants.
- [x] Add editable catalog workspace with save/reload, separate package and diff export, preserving hidden records and thumbnails. Integrate browser maintenance entry and standalone thumbnail actions where supported.
- [x] Build G004Editor; run relevant fixture and UI automation tests plus real DD2 extraction comparisons. Review changed code for unnecessary defensive branches and document remaining format limits. Commit verified changes.

## Review focus

- Unsupported resource in the middle must not prevent later valid resources from being written.
- A missing or corrupt archive must be visible in the report and must not erase healthy archive results.
- Unknown suffixes remain extractable through Other; browse whitelist must never limit extraction.
- Catalog editing must preserve hidden entries and platform/language identities.
- Partial completion and cancellation must never be displayed as full success; large files must not fail solely due to an avoidable 32-bit buffer limit.
