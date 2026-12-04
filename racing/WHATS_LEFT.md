# Kochi Rush: where we stand and what's left

*Status as of 4 Dec 2026, branch `claude/upbeat-curie-hipd4o`.*

## Where we stand

| Part | Code | Verified? | Notes |
|---|---|---|---|
| Shared world generator (`worldgen/gen_world.py`) | ✅ Done | ✅ Run | Writes the same `world.json` (6.2 MB) into all three projects. |
| **Godot 4** version (`godot/`) | ✅ Done | ✅ **Run and tested** | Ran headless with automated tests for driving, racing and pursuit, plus screenshot captures (`screenshots/`). |
| **Unity 6 URP** version (`unity/Assets/KochiRush/`) | ✅ Done | ⚠️ **Compile-checked only** | Every script compiles against Unity's own DLLs, for both the new and old input systems. Never opened in the Unity editor. |
| **Unreal 5** version (`unreal/`) | ✅ Written | ❌ **Not compiled** | All of the C++, configs and the Python material script are written. This machine has no Unreal Engine, so none of it has been built yet. |
| README with run steps | ✅ Done | — | `racing/README.md` |

All three versions have the same game: open-world free roam, drifting, nitro, skill chains, traffic takedowns, police pursuits with heat levels and busted/escaped outcomes, two races against AI, speed traps, a minimap HUD and synthesised engine and siren sound.

## What's left

### 1. First run on a real machine (needs you, because it needs a PC with the engines)
- [ ] **Godot:** open `racing/godot/project.godot` in Godot 4.4+ and press F5. This one should just work.
- [ ] **Unity:** make a Universal 3D (URP) project in Unity 6, copy `Assets/KochiRush` in and press Play. Expect at most small fixes, such as a deprecated-API warning or a URP setting.
- [ ] **Unreal:** open `KochiRush.uproject` in UE 5.4/5.5 and build. This version is the most likely to need fixes. Compile errors from typos or engine API differences are likely, because this code has never been through a compiler. Send me the error log and I'll fix it.
- [ ] **Unreal:** check that `init_unreal.py` created `M_KR_Opaque`, `M_KR_TwoSided` and `M_KR_Translucent` in `/Game/KochiRush/Materials`. If the Python API differs in your version, create the materials by hand:
  - **Opaque and two-sided:** vector parameters `BaseColor` and `Emissive`, scalar parameters `Roughness` and `Metallic`.
  - **Translucent unlit:** vector parameter `Color` and scalar parameter `Opacity`.

### 2. Tuning after the first run (all three)
- [ ] Driving feel: grip, drift angle, boost strength and camera distance. Each engine's physics behaves a little differently, so the same numbers may feel different.
- [ ] Lighting and exposure per engine, especially Unreal: Lumen can make the procedural materials too bright or too dark.
- [ ] Performance check: Unreal builds 1,590 collision boxes and many point lights. Turn the light count down if it's slow.
- [ ] Unity: shadow distance and cascade split on the URP asset.

### 3. Known gaps and simplifications (all three, by design for a prototype)
- [ ] Cars and buildings are simple procedural shapes. There are no imported 3D models or textures yet.
- [ ] No menus, garage, save game or car selection; the game starts straight into free roam.
- [ ] Sound is synthesised in code; there are no recorded engine samples or music.
- [ ] One car model per role (player, rival, cop, traffic) with colour variations.
- [ ] Police AI is simple: it chases or patrols and does not use roadblocks or helicopters.
- [ ] No mobile or touch controls (keyboard and gamepad only).

### 4. Once you pick an engine
- [ ] Delete or archive the other two versions.
- [ ] Replace the procedural meshes with real car and building models (Blender, or store assets).
- [ ] Add a main menu, a garage with upgrades, save and load, and more events.
- [ ] Grow the map beyond 1 km, or add detail: interiors, shortcuts, jumps, destructibles.
- [ ] Add a build or export pipeline for the target platform (PC, Android, etc.).

## My suggestion for the comparison
Try **Godot first**: it is the only version tested end to end and it opens in seconds. Then try **Unity**. Leave **Unreal** for last, because it needs Visual Studio and a long first compile and will likely need a round of fixes from me.
