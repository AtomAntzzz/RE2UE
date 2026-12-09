# RE2UE

**English** | [简体中文](README.zh-CN.md)

An **Unreal Engine 5.8 (Win64)** editor plugin for browsing RE Engine game asset libraries inside UE's **RE Asset Browser**, selectively unpacking files from local `.pak` archives, and importing models, materials, textures, animations, hair, physics chains, and scenes as native UE assets.

> **Disclaimer**: RE2UE is a read-only extraction and conversion tool for locally owned, legally obtained game files. It ships no game assets or `.pak` files, never modifies game installation directories, and does not write back RE Engine files or replicate original game runtime code.

<!-- Screenshots: add 2-3 UE editor captures under docs/images/ before release -->
<!--
![RE Asset Browser](docs/images/browser-overview.png)
![Imported Assets in UE 5.8](docs/images/ue-import-showcase.png)
-->

## Key Features

- **Native-style Asset Browser**: Bilingual UI (English / Simplified Chinese), thumbnail previews, UE-style asset color bars, favorites/collections, custom `.reassetlib` library creation & editing, and drag-and-drop into Content Browser or **directly into the Level Viewport (Import & Place)**.
- **Selective PAK Unpacking & Auto-Dependencies**: Unpack only selected assets or categories from `.pak` archives (respecting patch/DLC priority) and automatically pull required materials, textures, streaming meshes, and nested references during import.
- **Native UE Asset Conversion**:
  - **Models (`MESH` / `MPLY` / `STMESH`)**: `StaticMesh`, `SkeletalMesh`, `Skeleton`, full source LODs, multiple UVs, default model-part visibility, shadow meshes (`SH_`), and shared-skeleton validation.
  - **Materials & Textures (`MDF2` / `TEX`)**: Built-in `M_ → MR_ → MI_` master material suite (surface, layered, foliage, skin, hair, eye, eyeshell, water, decal) plus 2D / Array / Cube / Volume / float textures.
  - **Animations & Motion Banks (`MOT` / `MOTLIST` / `MOTBANK`)**: `AnimSequence` generation plus read-only `ML_` data assets preserving motion trees, empty slots, and source metadata.
  - **Hair (`STRANDS` / `SBD`) *(Experimental)***: Native UE `GroomAsset`, `GroomBindingAsset`, Hair materials, and capsule collisions via Unreal's built-in `HairStrands` plugin.
  - **State Machines & Playable Character (`MOTFSM2` / `FSMV2`) *(Experimental)***: Source state graph (`FSM_`) preservation and one-click generation of editable `ABP_Locomotion`, `BP_LocomotionCharacter`, and BlendSpaces for supported protagonists.
  - **Physics Chains (`CHAIN` / `CHAIN2`)**: `PhysicsAsset` and post-process AnimBlueprint approximation via Chaos.
  - **Scenes & Lighting (`SCN` / `PFB`) *(Experimental)***: Standalone `L_*.umap` levels with hierarchy, mesh instances, explicit material overrides, nested scenes, and 4–6 direct light approximations.

## Supported Games

Only the **7 Windows Steam titles** below have been verified against real game files; other RE Engine titles or future patches may differ in format versions.

### Full Support (6 Titles)

| Game | Verified Build (Win64) | Highlights | Support Page |
| --- | --- | --- | --- |
| **Resident Evil Requiem (RE9)** | Steam `23634047` (`re9.exe 1.3.1.0`) | Full asset pipeline, Leon locomotion *(Experimental)*, STRANDS v33 Groom *(Experimental)*, 6 direct light types *(Experimental)* | [RE9](docs/re-engine-games/re9-support.md) |
| **Resident Evil 4 (Remake)** | Steam `22377325` (`re4.exe 1.5.9.0`) | Full asset pipeline, Leon locomotion *(Experimental)*, STRANDS v20 / SBD v7 Groom *(Experimental)* | [RE4](docs/re-engine-games/re4-support.md) |
| **Devil May Cry 5** | Steam `24901913` (`1.0.0.8`) | Full asset pipeline, Nero locomotion *(Experimental)*, CHAIN21, SCN/PFB scenes *(Experimental)* | [DMC5](docs/re-engine-games/dmc5-support.md) |
| **Dragon's Dogma 2** | Steam Win64 | Baseline title: full asset pipeline, Arisen locomotion *(Experimental)*, CHAIN/CHAIN2, SCN scenes *(Experimental)* | [DD2](docs/re-engine-games/dd2-support.md) |
| **Onimusha: Way of the Sword** | Build `24769601` | Full asset pipeline, default model-part visibility, protagonist locomotion *(Experimental)* (minor eye shading approximation remains) | [Onimusha](docs/re-engine-games/onimusha-wots-support.md) |
| **Monster Hunter Wilds** | Steam `25921695` | Full asset pipeline (60,506 / 60,526 library entries validated), protagonist locomotion *(Experimental)* (hunter skin tone & river water shading remain approximate) | [MHWilds](docs/re-engine-games/monster-hunter-wilds-support.md) |

### Staged / Partial Support (1 Title)

| Game | Verified Build (Win64) | Current Status & Known Notes | Support Page |
| --- | --- | --- | --- |
| **PRAGMATA** | Build `24543093` | 45,347 / 45,356 validated; GDeflate textures & STRANDS v31 Groom *(Experimental)* supported; one prop UV/texture layout issue (`05`) and external Groom collision shapes remain open | [PRAGMATA](docs/re-engine-games/pragmata-support.md) |

## Requirements & Installation

- **Unreal Engine 5.8 (Win64)** C++ project — **zero external third-party plugins required** (only Unreal's built-in `HairStrands` plugin, enabled automatically by `RE2UE.uplugin`).
- Keep the bundled `Content/Materials/` and `Source/ThirdParty/GDeflate/Win64/pragmata_gdeflate_x64.dll` intact.

1. Place this plugin in `<YourUEProject>/Plugins/RE2UE`.
2. Build the `Development Editor` (`Win64`) target.
3. Launch the editor and open **Window → Get Content → RE Asset Browser** (or run console command `RE2UE.Open`).

## Documentation

- **Quickstart, Import Guide & FAQ**: [docs/quickstart.md](docs/quickstart.md) *(concepts, 5-minute walkthrough, per-asset import behavior, troubleshooting, CLI & Python automation)*
- **Developer & Maintenance Docs**: [AGENTS.md](AGENTS.md) · [Delivery Standard (R43)](docs/re-engine-games/delivery-standard.md) · [Roadmap / TODO](docs/TODO.md)
- **Third-Party Components**: Bundled `zstd` (BSD), `bcdec` (MIT), `REasy` (MIT), and `GDeflate` (DirectStorage Apache-2.0 / libdeflate MIT); see `Source/ThirdParty/` for full notices.

## Acknowledgements

Special thanks to [NSACloud](https://github.com/NSACloud) for the foundational open-source RE Engine tooling and format research that made this project possible, including [RE-Asset-Library](https://github.com/NSACloud/RE-Asset-Library) (`.reassetlib` format and browser workflow), [RE-Mesh-Editor](https://github.com/NSACloud/RE-Mesh-Editor) (`MESH` / `MPLY` / `MDF2` / `TEX` format research), and [RE-Chain-Editor](https://github.com/NSACloud/RE-Chain-Editor) (`CHAIN` / `CHAIN2` format research).
