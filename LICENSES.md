# Third-party content

| What | Where | Source | Licence |
|---|---|---|---|
| Realistic people (24 avatars) and everyday animations | `people/`, `source/models/people/rb_*.glb` | [Microsoft Rocketbox Avatar Library](https://github.com/microsoft/Microsoft-Rocketbox), Copyright (c) Microsoft Corporation | MIT |
| Fallback body and fight/gun animations | `source/models/people/quaternius_adventurer_trimmed.glb` | Quaternius (via the `@netforge/asset-library-files` npm package) | CC0 1.0 |
| Fort Kochi street and building model | `source/maps/Fort_Kochi_OSM.glb`, `source/maps/fort_kochi_tiles.json` | Map data © OpenStreetMap contributors | ODbL 1.0 |
| Kerala Game Assets vol. 1 and vol. 2 (107 models) | `source/models/kerala-assets-vol*`, `assets/kerala_lib.txt` | Supplied by the project owner | See the packs' README files |
| three.js r128, GLTFLoader, SkeletonUtils | inlined in `index.html` | three.js authors | MIT |
| meshoptimizer decoder | inlined in `index.html`, `tools/meshopt_decoder.js` | Arseny Kapoulkine | MIT |

Made for this game: the original theme (`source/music/original`, `tools/compose_original_theme.py`), the ground textures (`source/textures`, `tools/ground_textures.py`) and the procedural vehicles, roads and scenes in `index.html`.

**Not cleared for public distribution:** `index.html` also embeds the two "Bachelor Party" film tracks and Malayalam film dialogue clips. They are copyrighted by their owners. Switch to the original theme in the menu, and remove those clips before any public or commercial release.

## Provenance to confirm before any store release

Per the owner (December 2026), these were not made from scratch and their licences are not yet documented:

- `assets/hw_models.txt` (35 "Kochi Today" building and street models): generated or obtained via ChatGPT and other sources. Terms of the original sources are unknown.
- The embedded `tho_*` music tracks in `index.html`: downloaded from the internet. Source and licence unknown.

Until the source and licence of each is recorded here (or the item is replaced), do not publish a Play Store build. A web build on the owner's own site carries the same risk, only smaller.
