# DD2 native chain asset builder

Verified with G004 / UE 5.8.4 on 2026-11-12. Builds a native `UPhysicsAsset` and a post-process `UAnimBlueprint`; no custom runtime solver or RE export is added.

## Mapping

The selected Skeletal Mesh supplies reference transforms. Each source group binds its terminal bone and the required parent path. DD2 chain2's `2180083513` joint reference is None-like, not an own-bone identity: all 141 real chain2 nodes use it, and it matches no bone in the real ch54 mesh. Other auxiliary joint values remain explicit unsupported metadata. Missing/ambiguous bones, conflicting ownership and shooter groups are diagnosed independently; other valid groups remain importable.

Parent bones anchor the generated chains. Dynamic bodies use segment capsules and source radii, constrained by locked translation and symmetric swing limits; zero-radius simulation proxies are non-colliding. Supported external shapes are spheres and capsules. Source vectors use the existing DD2 basis `(-x,z,y)` and meters-to-centimeters conversion; active orientation quaternions use the same basis. Uniform source gravity transfers to the RigidBody node, including an explicit zero override. Individual zero-gravity bodies disable gravity. Differing nonzero gravity vectors require a documented world-gravity approximation.

Graph: Input Pose → Local To Component → RigidBody → Component To Local → Result. The RigidBody explicitly refers to its companion Physics Asset. Import does not replace the target mesh's existing physics or post-process assignments. Repairing a missing PA restores the surviving ABP reference while preserving user graph parameters, including gravity.

## Verification

All four `RE2UE.Chain.Builder` tests have passed: `PartialBinding`, `PhysicsGeometry`, `AnimationGraph`, `NativeSimulation`. They cover partial group mapping, actual chain2 sentinel handling, geometry/constraint frames, source metadata, graph compilation/rebuild, reference repair and gravity conversion.

NativeSimulation executes the generated body geometry and constraints in Chaos for 60 steps at 1/120 second. The terminal body moves from `(0,20,50)` cm to approximately `(0,14.118,35.825)` cm, remains finite, and preserves its parent attachment. The kinematic anchor does not move. The test initializes solver settings and activates dynamic bodies exactly as the native RigidBody node does; omitting these steps initially produced disabled bodies or invalid simulation state in the isolated test harness.

Local build evidence: `Saved/Acceptance/chain-2026-11-12/build7.log`. Test evidence: `builder-tests.log`, `runtime-tests.log` (three structural tests pass), and the final isolated `native-final.log` / `native-final-results.json` (NativeSimulation succeeds). Earlier failures are retained rather than rewritten. Real mesh import, disk reload and post-process execution are documented separately in the integration acceptance report.

## Limits

This is a native Chaos approximation, not a reproduction of RE Engine's solver. UE default mass/damping are used. RE springs/friction, wind, jiggle, subgroups, links and collision filter behavior remain source metadata. Directional angle modes use symmetric swing cones; chain self-collision is disabled. OBB/plane/tapered and other unsupported external collider shapes are skipped with diagnostics. Cross-bone capsule endpoints use the target reference pose relative to their first bone. Original source bytes are retained in metadata so these mappings can be extended later.
