# DD2 chain source reader

Verified on 2026-11-12 with G004 / UE 5.8.4. This report covers source decoding; it does not claim runtime simulation parity with RE Engine.

## Evidence and scope

The local DD2 collection contains 355 `chain.55` and 13 `chain2.17` files. Both suffixes match the internal header versions. The native reader matches independent Python decoding for all 368 files: 455 settings, 1,137 groups, 3,689 nodes, 54 colliders and 119 links. No source decoding failures occurred.

Format research used [NSACloud RE-Chain-Editor at 54ed5d4](https://github.com/NSACloud/RE-Chain-Editor/tree/54ed5d41a6360511b4b314c80e9b459032b32688). Its chain reader handles version 55 directly. The research adapter reads the reordered DD2 chain2.17 header and delegates records to the upstream >=12 layout. Upstream Python is GPL-3.0 and remains outside product source in ignored research output; the native reader is independently implemented using the project's bounded binary reader and Murmur3 hash.

Version 55 uses header/settings/group/node/collider/link sizes of 112/176/120/80/80/32 bytes. Version 17 uses 112/184/104/96/80/40. Chain2.17 absolute table offsets start at header bytes 16 (collisions), 24 (groups), 32 (links), 40 (free links), 48 (settings), 56 (wind), 64 (extra); counts start at 72.

Source positions remain meters, angles radians, and vectors in source axes. Bone hashes are case-sensitive UTF-16 Murmur3 with seed `0xffffffff`. Terminal bones belong to their group; ancestor traversal reconstructs root-to-tip ordering. Node constraint hashes are attachment references, not node identity.

## Validation

`RE2UE.Formats.ChainBoundaries` and `RE2UE.Formats.ChainSourceOracle` passed in the native Editor automation run. The latter ran with `RE2UE_CHAIN_ORACLE` explicitly pointing to the independent full-corpus JSON. Boundaries cover unsupported versions/magic, truncated root tables, missing settings, damaged individual groups/colliders, nonfinite values, negative radii and zero active orientation quaternions. Invalid independent records are diagnosed and omitted while valid siblings remain available.

Build: `scripts/build.ps1 -ProjectRoot F:/UEProject/G004` succeeded. Local evidence lives in `Saved/Acceptance/chain-2026-11-12/`: `oracle.py`, `oracle.json`, `survey.json`, `reader-tests.log`, `reader-test-results.json`. Oracle generation requires the pinned upstream `modules/file_re_chain.py`, `file_re_chain2.py`, `gen_functions.py` and `pymmh3.py` in that directory's `reference` package.

The same test invocation also ran a separate Validate survey; that test initially enumerated only chain2 because a second `FindFilesRecursive` replaced the first result array. After correcting enumeration, its full 368-file rerun passed; the installed DD2 library also completed 368/368 Validate in the restored editor. See [integration acceptance](2026-11-12-chain-import.md). The enumeration issue did not affect the independent 368-file reader comparison.

## Conversion boundaries

The reader preserves the complete original source bytes in metadata and reports unsupported semantics. Source parsing does not mean that links, subgroups, jiggle, wind, collision filters or RE solver parameters have native UE equivalents. Target bone compatibility and actual simulation are separate builder/import checks.
