# DD2 MOTFSM2 and ch00 locomotion

Approved scope: browse, extract and validate MOTFSM2.45; preserve source graph and RSZ data; create an editable native UE animation blueprint and playable character for ch00, including normal movement, weapon stance, jump and landing.

## Design

MOTFSM2 is a behavior graph, not a self-contained equivalent of an Unreal AnimBlueprint. The ch000000 NormalLocomotion node calls `app.HumanNormalLocomotionAction`, whose movement selection is implemented by the game. Preserve the actual graph/conditions in a source data asset; build a clearly identified DD2 ch00 UE locomotion profile using explicit source motion IDs. Do not claim to translate game code or MTRE automatically.

The format reader validates offsets, counts, references, version and RSZ type CRCs at the file boundary. Use the current matching DD2 schema, not the stale public dump. Unsupported layouts fail explicitly. Parsing and dependency inspection apply to other MOTFSM2 files; runnable profile generation initially applies only to ch000000.

The profile imports source clips against an explicitly selected SkeletalMesh/Skeleton. Ground states cover idle, start, walking/running/dashing, stopping and turning; air states cover jump, fall and landing. A weapon stance uses confirmed battle-mode clips and an editable upper-body layer. It does not reproduce every vocation's combat code or attach weapon meshes. Generated runtime assets use native Engine/AnimGraphRuntime types, with no dependency on an RE2UE runtime module. The demo character exposes movement, jump and stance switching.

## Work and verification

1. Implement MOTFSM2/BHVT reader and matching RSZ schema; synthetic corrupt-input cases plus independent real-file comparisons.
2. Add browsing, dependency extraction, Validate and source data asset import. Preserve exact source fields and report game-code-controlled behavior.
3. Add ch00 profile preparation, explicit clip-role mapping and compatible skeleton validation. Integrate native animation/character builders with existing save, target collision and import mapping behavior.
4. Import real ch00 body, clips, graph and character; compile blueprints, exercise locomotion parameters, save and reload in a separate process. Verify normal-RHI playback and browser UI.
5. Update support/acceptance documents and reusable skill knowledge. Commit independently verified functionality locally, without pushing or merging.

Verification evidence lives in `Saved/Acceptance/motfsm-2026-11-13`. Format readability, actual imports, reload, runtime and rendered inspection are separate claims. This plan records intent, not completed validation.
