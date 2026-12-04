# Kochi Rush: one racer, three engines

Kochi Rush is a small open-world arcade racer: about 1 km × 1 km of a coastal city loosely inspired by Kochi. It has a downtown grid, a canal, a beach road, a port and a ring road. The same game is built three times, in **Godot 4**, **Unity 6 (URP)** and **Unreal Engine 5**, so you can compare the engines on equal terms.

All three load the same `world.json` from `worldgen/gen_world.py`, so the roads, buildings, props, events and car tuning match exactly. Only the engine differs.

![Overview](screenshots/beauty_0_overview.png)

## Features (all three versions)

- **Handling:** arcade car with ray-cast suspension, a drift state machine (handbrake or flick to start, counter-steer to hold) and nitro boost that refills from drifts, near misses and air.
- **Skill chains:** drifts, near misses, jumps, takedowns, speed and smashed props build a multiplier of up to 5×. The chain banks after 4 s of no new skill, and you lose it if you crash.
- **Police pursuits:** reckless driving near a cop starts a chase. Heat rises from 1 to 3 and the bounty grows. Stop near cops and you are **busted**; stay out of sight and you **escape**. Ramming cops disables them.
- **Traffic and takedowns:** hit civilian cars hard enough to wreck them.
- **Races:** a circuit race and a sprint against AI rivals, with a countdown, checkpoints, laps, results and cash rewards.
- **Speed traps:** each trap keeps your best speed.
- **Also included:** a rotating minimap, a day-to-dusk look with street lights, a synthesised engine sound with siren, and automatic resets from water or a flipped car.

## Controls

| Action | Keyboard | Gamepad |
|---|---|---|
| Throttle / brake-reverse | W / S or ↑ / ↓ | RT / LT |
| Steer | A / D or ← / → | Left stick |
| Handbrake (drift) | Space | A / Cross |
| Nitro | Shift | X / Square or RB |
| Start event (at a marker) | Enter or E | B / Circle |
| Camera | C | Y / Triangle |
| Reset car | R | Back / Select |
| Help | H | — |
| Pause | P (Esc too, except in Unreal's editor) | Start / Menu |

## How to run each one

### Godot (tested here)

1. Install **Godot 4.4 or newer** (the project was made with 4.7, standard build, no .NET needed).
2. Open `racing/godot/project.godot` and press **F5**.

### Unity (compile-checked here, not run)

1. With **Unity 6** (2022.3 LTS should also work), create a new **Universal 3D (URP)** project.
2. Copy `racing/unity/Assets/KochiRush` into its `Assets/` folder.
3. The setup script then runs by itself; you can also run it from the menu **Kochi Rush → Set Up Project**. It creates the materials, switches URP to Forward+, and creates and opens `Assets/KochiRush/KochiRush.unity`.
4. Press **Play**. The scripts work with either the new Input System or the old Input Manager.

### Unreal (written, not yet compiled)

1. Install **Unreal Engine 5.4 or 5.5** and **Visual Studio 2022** with the "Game development with C++" workload (or JetBrains Rider).
2. Right-click `racing/unreal/KochiRush.uproject` → *Generate Visual Studio project files*. Then open the project and let it build the C++ module.
3. On the first editor start, `Content/Python/init_unreal.py` creates three materials in `/Game/KochiRush/Materials`. Restart the editor once if the cars look plain grey. Until the materials exist, the game uses a basic engine material.
4. Press **Play**. The game mode builds everything at runtime, so no map needs to be opened. In the editor, **Esc ends Play-In-Editor**, so use **P** to pause.

## Regenerating the world

```bash
python3 racing/worldgen/gen_world.py          # writes world.json into all three projects
```

The JSON uses Godot's axes (x east, y up, z south, metres). Unity flips z, and Unreal maps it to X = -z, Y = x, Z = y in centimetres.

## Layout

```
racing/
  worldgen/gen_world.py     shared world, props, events, car tuning -> world.json
  godot/                    Godot 4 project (GDScript)
  unity/Assets/KochiRush/   Unity scripts + editor setup + world.json
  unreal/                   UE5 C++ project + Python material setup + world.json
  screenshots/              Godot captures
  WHATS_LEFT.md             status and remaining work
```

## First impressions of the three engines

- **Godot:** smallest and quickest to iterate. The whole project is text, opens in seconds and has no build step. The graphics are good, with glow, fog, SSAO and screen-space reflections, but less polished than Unreal's. It is the easiest of the three to keep developing on alone.
- **Unity:** the middle ground. URP gives solid visuals, C# is pleasant to work in, and the Asset Store is the biggest. Setup takes more steps (render pipeline, input system, scene setup).
- **Unreal:** best lighting out of the box (Lumen, sky atmosphere, volumetric clouds, TSR), but needs a C++ toolchain, long compiles and a powerful PC. Most worthwhile if you aim for high-end visuals.

See `WHATS_LEFT.md` for what is verified and what still needs doing.
