# DD2 Chain Import Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans for integration; independent format and UE builder work is delegated under dispatching-parallel-agents.

**Goal:** Import DD2 chain.55 / chain2.17 onto an explicitly selected existing Skeletal Mesh, producing native UE physics and animation assets through RE Asset Browser.

**Architecture:** A bounded source reader preserves settings, chain groups and collision records. A game-thread builder matches source bones to the selected mesh and creates a dedicated Physics Asset plus a post-process Animation Blueprint using the native RigidBody node. Existing Validate, import planning, overwrite and mapping paths own task execution and persistence.

**Tech Stack:** C++ / UE 5.8 G004, native PhysicsAsset / AnimBlueprint, DD2 extracted sources; NSACloud format documentation and independent sample checks.

**Spec:** User approved the three-part proposal in this chat: parse/validate, generate physics assets, then connect animation and verify representative simulation. This document records the implementation details of that approved approach.

## Global Constraints

- Scope is the current local DD2 collection (355 chain.55 and 13 chain2.17), import only. No claim of the original RE physics solver or game export.
- Preserve independently usable chains and diagnose skipped groups/colliders; malformed container structure must fail clearly.
- Select an existing Skeletal Mesh to obtain skeleton and reference transforms. Do not guess missing bone identities.
- Output PA_ and ABP_ assets; retain source metadata and distinguish approximate or unimplemented parameter mappings.
- Preserve the selected mesh's existing Physics Asset and post-process blueprint. Generated ABP can be assigned explicitly to use the imported simulation.
- Finish each independently verified part with a local Git commit. Do not push.

## Review Focus

- Missing or ambiguous bone mappings must not produce wrongly attached bodies.
- Source axes, meter-to-centimeter conversion and collision offsets must agree with imported meshes.
- Existing outputs with another target mesh must be rejected unless Override is enabled; deleting one output must allow it to be recreated.
- Graph compilation and disk save/reload must preserve the chosen mesh and physics asset, including after reimport.
- A compiling graph is not simulation evidence; check finite poses and time-varying motion on representative DD2 inputs.

## Part 1: Format reader

Files: `Private/Formats/REChainReader.h/.cpp`, `Private/Tests/REChainReaderTests.cpp`.
Interface: `RE2UE::ReadChain(Bytes, Source, FREChainFile&, Error)`; source-space values remain in original units.

- [x] Establish pinned upstream format evidence and local version/sample inventory.
- [x] Test bad headers, truncated tables, independent group errors and representative numeric fields.
- [x] Implement bounded readers and scan all local chain sources, retaining per-record diagnostics.
- [x] Build and run reader tests; document supported structures and commit.

## Part 2: Native asset builder

Files: `Private/Import/REChainBuilder.h/.cpp`, `Private/Tests/REChainBuilderTests.cpp`, module dependencies.
Interfaces: check target mesh binding; populate supplied PhysicsAsset; compile supplied post-process AnimBlueprint.

- [x] Verify UE APIs and bone/constraint mapping with isolated fixtures.
- [x] Implement anchored chain bodies, supported collision shapes and constraint limits; record approximations.
- [x] Create Input Pose → Local To Component → RigidBody → Component To Local → Result graph.
- [x] Test graph compilation, body binding and saved output; commit the builder.

## Part 3: Browser integration and real acceptance

Files: `REValidation`, `REAssetBuilder`, `RE2UESubsystem`, `RE2UETypes`, `SREAssetBrowser`, dedicated chain task tests and acceptance report.

- [x] Extend Validate and import targets; add explicit target Skeletal Mesh selection using the existing options-dialog pattern.
- [x] Preserve multi-output mappings, overwrite behavior, source metadata and partial-success diagnostics.
- [x] Test representative source Validate/import, target mismatch, missing output repair and independent reload.
- [x] Verify native simulation on representative real mesh/chain inputs and report remaining limitations.
- [x] Update localization and onboarding knowledge, restore interactive Editor, verify final build/tests and commit.

The initial window activation failure was resolved when the user unlocked the desktop. Follow-up inspection verified the browser icon/status, native mesh picker, actual UI import, collapsed/expanded result log, generated AnimGraph, and Physics Asset simulation. A RigidBody/Component To Local node overlap was fixed in the generator and verified after successful Live Coding and real overwrite import. See `docs/acceptance/2026-11-12-chain-import.md` for the observed scope and remaining limitations.
