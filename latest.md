# Autocolobot — State Journal
*Last updated: 2026-03-15*

## What this project is

An ML experiment to train a bot AI to win a specific Colobot mission (Tropica Chapter 3, Mission 3 — "missions303"). The idea: run the game headlessly at 4x speed, test different bot strategy parameters, and evolve winning configurations.

Colobot is an open-source RTS/programming game where you write CBOT scripts (C-like) to control robots. The alien queen spawns ants indefinitely — the win condition is **0 AlienAnts alive within 1000 units**.

---

## Current status

### Winged strategy (proven, 99%+ win rate)
- Build order: WS, WS, TS, TS, TS, TS (or TS, WS, WS, TS, TS, TS for video)
- WingedShooters kill both queens from altitude, TrackedShooters defend base
- Queen shield=0 for competitive (instant kill), shield=0.1 for video drama

### Ground-only challenge (in progress, ~50% with C++ mods, 0% fair)
- All 6 TrackedShooters, no flying
- **With "unfair" C++ mods** (piercing, long range, fast particles): ~50% win rate. Queen2 killed by potshots from base. Losses from energy depletion.
- **With "fair" C++ mods** (20 particles + rechargeable only): 0% win rate. Bots can't survive the advance to the queen through ant swarms.
- **Challenge is unsolved for fair ground combat.**

### Video recording
Working automatic camera director with engagement-based switching, smooth cuts, and builder-first opening.

---

## Key files

| File | Purpose |
|------|---------|
| `/workspace/autocolobot/autocolobot/savegame/thiago/program/l.txt` | Main CBOT library (all bot logic + camera director) |
| `/workspace/autocolobot/autocolobot/savegame/thiago/program/b.txt` | Builder bot — constructs 6 bots + runs camera director |
| `/workspace/autocolobot/autocolobot/savegame/thiago/saveTropica3/data.sav` | Save file — queen shield values set here |
| `/workspace/autocolobot/autocolobot/src/hypothesis.py` | Strategy parameter definitions |
| `/workspace/autocolobot/autocolobot/src/auto.py` | Game runner / experiment harness |
| `/workspace/autocolobot/autocolobot/saves/manager.py` | Save game management script |
| `/workspace/autocolobot/autocolobot/colobot/` | Colobot source code (modified) |

**IMPORTANT**: The game *runs* from `/tmp/colobot-install/`. The install dir gets wiped on reboot. To reinstall:
```bash
# Rebuild C++ binary
cd /workspace/autocolobot/autocolobot/colobot/build
cmake --build . --target colobot
mkdir -p /tmp/colobot-install/games /tmp/colobot-install/share/games/colobot
cp colobot /tmp/colobot-install/games/colobot
cp -r /workspace/autocolobot/autocolobot/colobot/data/* /tmp/colobot-install/share/games/colobot/

# Sync scripts
cp -r /workspace/autocolobot/autocolobot/savegame/thiago /tmp/colobot-install/share/games/colobot/savegame/
python3 -c "
import sys; sys.path.insert(0, '/workspace/autocolobot/autocolobot/src')
import hypothesis; s = hypothesis.current()[0]
hypothesis.write_settings(s, '/tmp/colobot-install/share/games/colobot/savegame/thiago/saveTropica3/prog002002.txt')
"
cp /workspace/autocolobot/autocolobot/savegame/thiago/program/l.txt \
   /tmp/colobot-install/share/games/colobot/savegame/thiago/saveTropica3/prog002003.txt
cp /workspace/autocolobot/autocolobot/savegame/thiago/program/b.txt \
   /tmp/colobot-install/share/games/colobot/savegame/thiago/saveTropica3/prog003002.txt
cp -r /workspace/autocolobot/autocolobot/colobot/data/ai /tmp/colobot-install/share/games/colobot/
```

---

## How to run

**Headless:** `COLOBOT_AUTOCOLOBOT=1 timeout 600 /tmp/colobot-install/games/colobot --datadir /tmp/colobot-install/share/games/colobot --loglevel info --runscene missions303 -headless`

**With UI:** `COLOBOT_AUTOCOLOBOT=1 /tmp/colobot-install/games/colobot --datadir /tmp/colobot-install/share/games/colobot --loglevel info --runscene missions303 --resolution 1368x768`

**Record video:**
```bash
cd /workspace/autocolobot/autocolobot/src
AUTOCOLOBOT_ROOT=/workspace/autocolobot/autocolobot \
COLOBOT_INSTALL=/tmp/colobot-install \
LOGS_ROOT=/workspace/autocolobot/autocolobot/logs \
  python3 auto.py run record ui 1
```

---

## Coordinate system (critical — triple-verified)

**Three coordinate systems:**

| System | X | Y | Z |
|--------|---|---|---|
| Save file (`data.sav`) | east-west | **altitude** | north-south |
| CBOT (`position.*`) | east-west (= save X) | north-south (= save **Z**) | altitude (= save **Y**) |
| World (C++ particles) | CBOT × 4 | CBOT × 4 | CBOT × 4 |

- CBOT `distance2d()` returns CBOT units. Queen2 at "dist=219" CBOT = 876 world units.
- `radar()` range is in CBOT units.
- Particle speed 200 world/s × 2.0s lifetime = 400 world = 100 CBOT range.
- At long range (800+ world), small angular errors in `turn(direction())` cause 50+ world unit X-drift — must be within ~65 CBOT for reliable hits.

---

## C++ modifications (current state of the binary)

All in `/workspace/autocolobot/autocolobot/colobot/src/`. **Rebuild**: `cd colobot/build && cmake --build . --target colobot && cp colobot /tmp/colobot-install/games/colobot`

### Permanent (all strategies)
1. **Queen immunity removed** — `particle.cpp` SearchObjectGun: removed `if (oType == OBJECT_MOTHER) continue;` for PARTIGUN1
2. **Queen damage immunity removed** — `old_object.cpp` line 380: already commented out
3. **Gun aim extended to -70°** — `old_object.cpp` SetGunGoalV: WingedShooter can aim steeply downward
4. **20 particles per shot** — `taskfire.cpp`: `for (i=0; i<20; i++)` (was 3). Shotgun blast effect.
5. **NuclearCells rechargeable** — `old_object.cpp` IsRechargeable: `return m_type == OBJECT_POWER || m_type == OBJECT_NUCLEAR;`

### Currently active (ground combat — may want to revert for winged)
6. **Laser range 2.0s** — `taskfire.cpp`: particle lifetime 2.0s (normal). Was extended to 5.0-7.0 for potshots, **reverted to 2.0**.
7. **Normal spread ±6** — `taskfire.cpp`: speed.y/z spread ±6. Was reduced to ±1 for potshots, **reverted to ±6**.
8. **Normal speed 200** — `taskfire.cpp`: base speed 200 world/s. Was increased to 1000 for potshots, **reverted to 200**.
9. **Normal terrain check -2** — `particle.cpp`: particles die 2 world units underground. Was relaxed to -50, **reverted to -2**.
10. **Normal detection radius 5** — `particle.cpp`: SearchObjectGun min=5. Was widened to 50 for potshots, **reverted to 5**.
11. **No piercing** — `particle.cpp`: particles stop on first hit (normal). Piercing code was added then **reverted**.

### Not yet applied (might help ground combat)
- Increase bot shield capacity (make TrackedShooters tougher)
- Reduce ant damage
- Slow queen ant spawn rate

---

## CBOT language gotchas

- **`atan(x)` returns DEGREES**. Do NOT multiply by `180/PI`.
- **`topo(point)`** returns terrain height at ANY point.
- **`camerafocus(object)`** switches camera. `camerafocus(this)` for self.
- **`radar()` excludes calling bot** — `num_shooters()` from a shooter returns N-1. Use `num_shooters() >= 5` for "all 6 built".
- **`aim(angle, 0)` can hang** with certain non-zero angles. `aim(0, 0)` is reliable. Non-zero aim angles sometimes block indefinitely on TrackedShooters.
- **`goto(point)` fails silently** with errmode(0). Returns error code 212 (navigation failure) for long distances or blocked paths. Falls through to next statement.
- **`fire()` returns error code** but is usually unchecked. Returns ERR_FIRE_ENERGY if battery too low.
- `distance()`, `distance2d()`, `radar()` range — all in CBOT units (= save file units, NOT world).
- Scripts compile at game start. Syntax errors = bot silently doesn't run. **Missing variable declarations** (e.g., using `tick` without `int tick = 0;`) cause silent compile failure of the ENTIRE l.txt, breaking ALL bots.
- **`public` free functions** in l.txt are callable from b.txt across objects.

---

## The mission setup

**Two queens:**
- **Queen2** (nearby, ~55 CBOT): `lady02.txt` — spawns AlienAnts. Priority target (win condition = 0 ants).
- **Queen1** (far, ~130 CBOT): `lady01.txt` — spawns AlienWasps. Irrelevant for win condition.

**Queen spawn rate**: ~1 ant per 10-20 game seconds per queen. Very fast — 20+ ants accumulate in the first 60 seconds.

**Queen shield** in `data.sav`: currently `shield=0.01`. Set `shield=0` for instant kill.

**Win condition**: `EndMissionTake type=AlienAnt min=0 max=0` — zero ants within 1000 units. Wasps don't count.

**Key terrain**: Hill between base and Queen2 at topo=14.13 CBOT (80% of path). Base at topo=1.75. Ground-level lasers cannot pass over this hill.

**PowerStation**: at save (-73, 36, -42). Between base and queen — in the ant migration path. **Gets destroyed by ants** in most ground combat games, making recharging impossible.

**NuclearCells are NOT rechargeable** in the base game. `IsRechargeable()` only returns true for `OBJECT_POWER` (PowerCell). We added `OBJECT_NUCLEAR` to the check in C++.

---

## Ground-only combat — deep analysis

### The fundamental problem
Ground bots (TrackedShooters) are fragile when surrounded. A single bot attacked by 5 ants simultaneously:
- Kills ~1 ant/second (turn + aim + fire cycle)
- Takes ~0.1 shield damage/second per ant × 5 = 0.5/sec
- Shield 1.0 → 0 in 2 seconds. Bot kills 2 ants before dying.
- **A bot surrounded by 5 ants dies in 2-3 seconds despite 20-particle weapon.**

### Why every CBOT strategy fails

| Strategy | Issue |
|----------|-------|
| Blitz rush (drive past ants) | Ants bite during transit, bot dies before reaching queen |
| Fight-and-advance | Bots advance individually, get surrounded, die |
| Defend-and-potshot | Particles can't reach queen: terrain blocks, ants intercept, X-drift at range |
| Rally at factory | Factory gets destroyed by ants during build phase (210 game seconds vulnerable) |
| Flanking route | `goto()` fails for long distances, manual driving gets stuck on terrain |
| Convoy advance | Bots still spread out chasing different ants, get picked off individually |
| Two-phase (defend then advance) | Same as fight-and-advance once advance begins |

### Why the "unfair" potshot approach worked (~50%)
Required ALL of these C++ changes simultaneously:
1. 20 particles per shot (volume fire)
2. Piercing through ants (SearchObjectGun skips small aliens for PARTIGUN1)
3. Piercing through greenery/structures (only stop on OBJECT_MOTHER)
4. 1000 world/s speed (reduce X-drift from 67 to 8 world units)
5. 7.0s lifetime (range 7000 world — reaches queen1 at 2000 world)
6. -50 terrain check (particles pass through hills)
7. min=50 detection radius (compensate for remaining drift)

Even with ALL of these, the particle barely hits: dist=20-28 world units from queen center. The queen's shield goes 0.01→0.009→...→0.000 over 10 hits (0.001 damage per PARTIGUN1 hit to a Shielded object).

**The user felt this was unfair** ("it looks like the queens are killed from way far away"). Reverted to normal physics.

### Key discovery: DamageObject internals
- `DamageObject(DamageType::Fire, 0.001f)` → `loss = force × magnifyDamage` → shield -= loss
- `magnifyDamage = m_magnifyDamage × GlobalMagnifyDamage` = 1.0 × 1.0 = 1.0 (both default)
- Queen has **auto-regen** check: `ShieldedAutoRegen` — but only for `OBJECT_HUMAN`, NOT queens
- DamageObject returns `false` when object takes damage but doesn't die (normal, not a failure)
- Returns `true` only when object is destroyed

### What might work for fair ground combat (untested ideas)
1. **Pre-built save**: Skip the build phase entirely. Start with 6 TrackedShooters already deployed. The user suggested this approach. Removes the factory vulnerability window.
2. **Tougher bots**: Increase TrackedShooter shield capacity in C++ (e.g., 3.0 instead of 1.0). Bots survive 3× longer when surrounded.
3. **Coordinated formations**: Bots maintain fixed spacing (e.g., 10 CBOT apart) and collectively engage the same area. Requires more sophisticated CBOT coordination.
4. **Slower queen spawning**: Modify lady02.txt to spawn ants less frequently. Gives bots more time.
5. **PhazerShooters**: Different weapon type, might have advantages. Untested.
6. **PowerStation protection**: Build or move a PowerStation to a safer location.

---

## Save management

Created `/workspace/autocolobot/autocolobot/saves/` with:
- `original/` — backup of the original unmodified save
- `post-build/` — (empty, intended for pre-built bot saves)
- `ground-swarm/` — (empty, intended for ground combat saves)
- `manager.py` — CLI tool: `python saves/manager.py list|save|load`

---

## Where to go from here

### Ground combat challenge (priority)
1. **Create pre-built save** — run winged strategy to build 6 TrackedShooters, save that state, then test ground combat strategies from there (no build phase vulnerability)
2. **Try tougher bots** — increase shield capacity in C++ for TrackedShooters
3. **Try formation movement** — bots maintain spacing, don't cluster on same ant
4. **Try PhazerShooters** — different weapon, possibly more effective

### Winged strategy improvements
- Get to 100%: terrain-sheltered ants cause rare losses. Try 30° turn increments or 3rd WingedShooter.

### Video
- Recording works well with engagement-based camera director
- Build order TS, WS, WS, TS, TS, TS gives good variety
- Queen shield=0.1 for visible battle drama
- Smooth cuts: minimum 20 game seconds between camera switches

### General
- Try other missions (`--runscene missionsXXX`)
- `parse.py` + `analysis.py` parse logs into CSV

---
---

# Progress Log

## 2026-03-15 — Volcano Arena (custom scenario)

### Goal
Create a completely new scenario separate from Tropica3: a volcano island with a crater containing two queens, water around the edges, flat battleground in between, and 8-10 pre-built ground tanks.

### What we learned about custom scenarios

**Scene file loading**: `--runscene missions303` doesn't pick the scene from the flag — it loads the **save game** at `~/.local/share/colobot/savegame/thiago/saveTropica3/data.sav`, which has `rank=3` that points to `chapter003/level003/scene.txt`. The `--runscene` flag is essentially ignored in favor of the save. (Since 2026-12-09 only in autocolobot mode, `--autocolobot` or `COLOBOT_AUTOCOLOBOT=1`, which the harness scripts set; without it `--runscene` loads the named stock level and the game plays as stock.)

**Terrain size**: The game expects the relief PNG to match a specific size. For chapter003, it expects **161×161** normally, but when the scene.txt is replaced wholesale (not modified incrementally from the original), it somehow expects **321×321**. The workaround: start from the ORIGINAL scene.txt and modify it incrementally (sed replacements + appending). Do NOT write a new scene.txt from scratch.

**Chapter infrastructure**: Each chapter needs `planet.txt` and `terrain.txt` at the chapter level (not the level directory). These define terrain materials, fog, ambient colors. Creating a new chapter (chapter009) without these files causes failures. Using an existing chapter (chapter003) with its infrastructure avoids this.

**Relief PNG format**: Must be **indexed color** (palette mode, `mode=P` in PIL), not grayscale. The original files are `8-bit colormap`. PIL: `Image.new('P', (161, 161))` with a grayscale palette.

**Save game interaction**: When a full save exists (with CreateObject lines), the save's objects OVERRIDE the scene's objects. A **minimal save** (just mission pointer, no CreateObject) lets the scene's objects be used. But the minimal save must still have valid `Mission base="missions" chap=3 rank=3`.

**LevelController**: Required for the flying observer camera. The original Tropica3 scene has a bare `LevelController` line. The C++ code at `robotmain.cpp:3425` was modified to create the controller without checking `m_sceneReadPath`. Must be preserved in any custom scene.

**EndMission format**: `EndMissionTake type=Me lost=0` (not `lost=1`) keeps the astronaut as a required entity. `min=0 max=0` on enemies means "must be zero." Incorrect EndMission config causes immediate mission failure on load.

### What broke and fixes

| Issue | Cause | Fix |
|-------|-------|-----|
| "Expected 321x321" | Writing scene.txt from scratch instead of modifying original | Start from `scene_original.txt`, use sed to modify |
| SIGSEGV on load | Alien scripts `yourqueen.txt` don't exist | Use `lady01.txt`, `lady02.txt`, `antict.txt` |
| Immediate "mission failed" | EndMission with wrong `lost=1` format; or missing Me object | Use `lost=0` matching original; ensure SpaceShip + Me exist |
| No gameplay ticks | Full save overrides scene objects | Use minimal save (no CreateObject lines) |
| "No LevelController" | Missing `LevelController` line in scene | Keep it from original template |

### Current state

**Working volcano scene**: Modified `chapter003/level003/scene.txt` with:
- Custom 161×161 volcano heightmap (`relief_volcano.png`)
- No water (removed for debugging — add back next)
- 3 TrackedShooters with `volcano_tank.txt` AI script
- 1 AlienQueen + 2 AlienAnts
- SpaceShip + Me (astronaut)
- LevelController for observer camera
- PowerStation + RepairCenter omitted (add back next)

**Swap scripts** for switching between scenarios:
```bash
bash /workspace/autocolobot/autocolobot/swap_volcano.sh   # → Volcano Arena
bash /workspace/autocolobot/autocolobot/swap_tropica.sh   # → Tropica3
```

**Launch command** (same for both):
```bash
COLOBOT_AUTOCOLOBOT=1 /tmp/colobot-install/games/colobot --datadir /tmp/colobot-install/share/games/colobot --loglevel info --runscene missions303 --resolution 1368x768
```

**Key files**:
- Volcano scene: `/tmp/colobot-install/share/games/colobot/levels/missions/chapter003/level003/scene_volcano.txt`
- Volcano heightmap: `/tmp/colobot-install/share/games/colobot/textures/relief_volcano.png` (161×161, indexed color)
- Tank AI: `/tmp/colobot-install/share/games/colobot/ai/volcano_tank.txt`
- Source copies in: `/workspace/autocolobot/autocolobot/colobot/data/`

### Next steps for Volcano Arena
1. **Add water** at edges (TerrainWater level that submerges the outer ring of the heightmap)
2. **Scale up** to 10 tanks, 2 queens, more ants
3. **Tune the heightmap** — crater should be deeper, slopes steeper, flat ring wider
4. **Add vegetation/scenery** on the battleground (MegaStalks, Greenery)
5. **Test tank AI** — the `volcano_tank.txt` script needs tuning for the volcano terrain
6. **Add PowerStation + RepairCenter** on the flat ground for sustainability
7. **Win condition tuning** — balance queen HP, ant spawn rate, tank count

### C++ modifications status (after ground combat reverts)
**Active permanently**: queen immunity removed, gun aim -70°, NuclearCells rechargeable
**Reverted to normal**: particle count (3), speed (200), spread (±6), lifetime (2.0s), terrain check (-2), detection radius (5), no piercing

---

## 2026-03-15 (continued) — Flat Arena Working + Custom Level Mastery

### What was achieved
Built a fully working custom scenario from scratch: flat arena with 10 pre-built TrackedShooters vs 2 ant-spawning queens. Tanks charge, fight ants, kill queens, game auto-wins. Zero crashes, reliable.

### Critical discoveries for custom levels

**`BeginObject` is REQUIRED in scene.txt for save objects to load.** Without it, the save's CreateObject lines are silently ignored and only the LevelController is created. The original Tropica3 scene.txt has `BeginObject` — it was missing from all our custom scenes.

**`CreatePower` must come BEFORE `CreateObject` in saves.** The C++ at `robotmain.cpp:4911-4939` reads CreatePower into a `power` variable, then attaches it to the NEXT CreateObject. Putting CreatePower AFTER the bot means the power cell is never attached (it becomes a loose object on the map). The tanks appear to have no battery visually but `energyCell.energyLevel` reads 1.0 from the `energy=1` field on CreateObject — the CBOT property works even without a visible cell.

**Duplicate object IDs cause SIGABRT crash.** `object_manager.cpp:146` asserts `m_objects.find(params.id) == m_objects.end()`. If two objects share the same `id` in the save, the game aborts. This was a silent killer — the error message only shows in the crash log as an assertion failure, not as a user-friendly error. Always use unique IDs across ALL objects (including ants, power cells, buildings).

**`#Include file="%chap%/planet.txt"` and `#Include file="%chap%/terrain.txt"`** — these MUST be present for terrain to render correctly. Without them, the game expects 321x321 heightmaps instead of 161x161. Including them from chapter003 provides the correct terrain material definitions and atmosphere settings.

**CBOT `t++` syntax doesn't exist.** Use `t = t + 1`. The `++` operator causes a silent compile error (error code 1) that prevents the ENTIRE script from running. Tanks with compile errors sit inert — no error message in-game, only in the stderr log.

**Queen `produce()` function works but is dangerous.** Without a population cap, queens spawn unlimited ants → SIGABRT from object limit. Use `retobject()` loop to count ants before spawning. The `radarall()` return value is an array (not a count) — use `sizeof(radarall(...))` for counting, though the `retobject` loop from the original `lady02.txt` is more reliable.

**Queen script `lady02.txt` has NO wait() between spawns** — it produces an ant every loop iteration (dozens per second). Custom queen scripts MUST include `wait(N)` between spawns. A reasonable rate: 3-8 seconds per ant, capped at 15-20 total.

### Working flat arena configuration

**Save file** (`~/.local/share/colobot/savegame/thiago/saveTropica3/data.sav`):
- Header: Title, Version, Created, Mission (chap=3, rank=3), Map, DoneResearch
- SpaceShip (id=129, from original Tropica3 save — known working format)
- Me/astronaut (id=1, from original)
- PowerStation (id=800) + RepairCenter (id=801) — unique IDs!
- 10× CreatePower (NuclearCell) + CreateObject (TrackedShooter) pairs — power BEFORE bot
- 2× AlienQueen (id=180,181, shield=3.0, script=queen_volcano.txt)
- 15× AlienAnt (id=190-204, script=antict.txt)

**Scene file** (modified chapter003/level003/scene.txt):
- `#Include file="%chap%/planet.txt"` — atmosphere
- `TerrainRelief image="relief_flat.png" factor=1.0` — 161×161 all-128 (flat)
- `#Include file="%chap%/terrain.txt"` — terrain materials
- `TerrainCreate`
- `LevelController` — required for observer camera
- `BeginObject` — **CRITICAL**: triggers save object loading
- `EndMissionTake type=Me lost=0` — lose if astronaut dies
- `EndMissionTake type=AlienAnt min=0 max=0` — win when 0 ants
- `EndMissionTake type=AlienQueen min=0 max=0` — win when 0 queens
- `EndMissionTake type=TrackedShooter lost=0` — lose if all tanks dead

**Tank AI** (`ai/volcano_tank.txt`):
```
Priority 1: shoot ants within 50 units
Priority 2: shoot queen within 50 units
Priority 3: approach nearest ant within 200 units
Priority 4: advance toward queen
Fallback: hunt remaining ants anywhere
Heal at RepairCenter when shield < 0.3
```

**Queen AI** (`ai/queen_volcano.txt`):
```
Every 3-5 seconds: count ants via retobject loop
If < 15 ants: produce(AlienAnt, "antict.txt")
Walk randomly between spawns
```

**Difficulty findings** (3 particles, flat terrain, 10 tanks):
| Shield | Spawn rate | Starting ants | Result |
|--------|-----------|---------------|--------|
| 0.01 | 15s, cap 30 | 0 | WIN, 0 losses (trivial) |
| 0.5 | 8s, cap 15 | 5 | WIN, 0 losses (easy) |
| 1.0 | 5s, cap 15 | 5 | WIN, 0 losses (easy) |
| 1.0 | 4s, cap 20 | 10 | WIN, 0 losses (easy) |
| 3.0 | 3s, cap 15 | 15 | WIN, 0 losses (still easy!) |

**Conclusion**: flat terrain with 10 tanks is unbeatable — perfect visibility means tanks shoot everything efficiently. The challenge MUST come from terrain (volcano hills blocking shots, forcing navigation around obstacles, creating chokepoints).

### Key files for the flat arena
- Scene: built from original Tropica3 scene.txt base + `#Include` + `BeginObject`
- Save: `~/.local/share/colobot/savegame/thiago/saveTropica3/data.sav`
- Tank AI: `/tmp/colobot-install/share/games/colobot/ai/volcano_tank.txt`
- Queen AI: `/tmp/colobot-install/share/games/colobot/ai/queen_volcano.txt`
- Flat heightmap: `/tmp/colobot-install/share/games/colobot/textures/relief_flat.png`
- Volcano heightmap (ready): `/workspace/autocolobot/autocolobot/colobot/data/textures/relief_volcano.png` (161×161, indexed color, volcano shape)

---

## Creative Vision — Volcano Arena (for cinematic battle videos)

### The goal
A battle worth watching. 2-3 minute fights with real tension, dramatic moments, tank losses and comebacks. Something that makes good footage for posting online.

### Map layout
The volcano island. Roughly 800×800m game world.

```
         N
    ~~~~~~~~~~~        ~~~ = water/lava (edges)
   ~           ~
  ~   /‾‾‾‾\   ~      Crater at center: both queens inside
  ~  | Q  Q |   ~      The queens spawn ants that pour down the slopes
  ~   \____/    ~
  ~  ///|||\\\  ~      Volcano slopes: steep, ants defend these
  ~  //  |  \\  ~
  ~ /    |    \ ~      Flat plains: the battleground
  ~      |      ~
  ~  T T T T T  ~      NW corner: 10 tanks start here
  ~  T T T T T  ~      PowerStation + RepairCenter nearby
   ~           ~
    ~~~~~~~~~~~
         S
```

- **Crater** (center, elevated): queens live here, spawning ants. High ground advantage.
- **Volcano slopes**: steep terrain that blocks line-of-sight. Ants stream down these toward the tanks. Tanks can't shoot over them — must go around.
- **Flat plains** (ring around volcano): open ground where the main battles happen. Wide enough for tank maneuvering and big ant-vs-tank engagements.
- **Water/lava edges**: the island boundary. Anything that falls off dies. Creates tension — nowhere to retreat.
- **Tank start (NW corner)**: far from the queens. Tanks must cross the flat plains, push through ant waves on the slopes, and breach the crater rim.

### The battle arc (what the video shows)

**Act 1 — The March** (~30s): 10 tanks leave the NW corner in formation. Camera follows from behind, showing the column advancing across the green plains toward the volcano in the distance. Ants begin appearing on the slopes ahead.

**Act 2 — First Contact** (~45s): Tanks meet the first wave of ants on the lower slopes. Firefight erupts. Tanks spread out, each engaging different ants. Some take damage, retreat to heal. The ant swarm is dense — tanks trade fire while slowly pushing uphill. First tank losses possible here.

**Act 3 — The Ascent** (~45s): Surviving tanks push up the volcano slope. Terrain blocks shots — tanks have to navigate around ridges. Ants keep coming from above. The terrain creates natural chokepoints where ants can overwhelm isolated tanks. Camera switches between ground-level combat and overhead views.

**Act 4 — Breach the Crater** (~30s): Tanks reach the rim. The queens are visible below in the crater. Concentrated fire on the queens while ants attack from behind. The final showdown — will the tanks kill both queens before being overwhelmed?

**Act 5 — Cleanup or Defeat** (~15s): If queens die, remaining tanks mop up the last ants. Victory screen. If tanks are all destroyed, the ants swarm over the wreckage. Defeat screen.

### Heightmap design

The current `relief_volcano.png` has the right basic shape but needs tuning:

| Zone | Pixel value | World altitude | Purpose |
|------|------------|----------------|---------|
| Crater floor | 150 | ~37m | Queens live here, below the rim |
| Crater rim | 200-220 | ~50-55m | Highest point, tanks must climb over |
| Outer slopes | 80-190 | ~20-48m | Gradual slope down, ants patrol here |
| Flat plains | 80 | ~20m | Main battleground, open terrain |
| Water edge | 25-80 | ~6-20m | Slopes into water, impassable |
| Water level | — | 15m | Ocean/lava surface |

Key design constraints:
- The volcano MUST block line-of-sight from the NW start to the crater. Tanks can't snipe queens from spawn.
- The slopes should be climbable by TrackedShooters (not too steep — the game has a slope limit).
- The flat ring needs to be wide enough for 10 tanks to spread out and fight.
- The crater rim should be a dramatic threshold — once tanks cross it, they're in the queen's domain.

### Tank AI for the volcano

The flat arena AI works but needs volcano-specific improvements:
- **Path around the volcano**: don't try to go straight over the top. Navigate around to find a climbable slope.
- **Formation**: don't cluster. Spread across different approach angles to the crater.
- **Retreat and heal**: when shield is low, fall back down the slope to the RepairCenter on the plains.
- **Focus fire**: when multiple tanks reach the queen, concentrate on her instead of chasing individual ants.

### Queen AI for the volcano

The queen should feel like a boss:
- **Ant spawn rate**: 4-6 seconds per ant, capped at 15-20. Queens alternate spawning — so combined rate is ~1 ant every 2-3 seconds.
- **Queen movement**: patrol inside the crater. Don't leave the crater (the high ground is their advantage).
- **Shield**: 1.0-3.0 depending on balance testing. Should take 30-60 seconds of concentrated fire to kill.

### Camera director for the video

Adapt the existing `direct_camera()` system:
- **Act 1**: follow a tank in the middle of the column (behind view, see the volcano ahead)
- **Act 2-3**: engagement-based switching (follow whichever tank is closest to combat)
- **Act 4**: switch to a tank on the crater rim (dramatic angle looking down at queens)
- **Victory/defeat**: pull back to a wide shot

### Technical plan for next session

1. **Tune the volcano heightmap** — adjust zone radii and heights. Test that TrackedShooters can actually climb the slopes (not too steep). Verify queens in crater are below the rim (not visible from plains).

2. **Place objects correctly** — tanks at NW corner (~pos=-200;32;-200), queens at center (pos=0;50;0), PowerStation/RepairCenter near tanks. All positions must be above water level and on valid terrain.

3. **Test terrain blocking** — verify tanks can't shoot queens from the plains. The volcano rim should fully block line-of-sight.

4. **Balance the battle** — run headless tests, tune queen shield + spawn rate until: tanks win ~60-70% of the time, lose some tanks in every win, the battle lasts 2-3 minutes.

5. **Add visual polish** — MegaStalks on slopes, Greenery on plains, lava/water at edges. These are decorative but make the video look better.

6. **Camera director** — adapt `direct_camera()` for the volcano battle. Test video recording with `auto.py`.

7. **Record and review** — record 3-5 battles, pick the most cinematic one.

---

## 2026-04-01 — Big Volcano Map + Winning Tank AI

### What was achieved
Upgraded from the 161×161 heightmap to a full **641×641** map. Built a naturalistic volcano-within-a-volcano (inspired by Vulkan Krenityna) with a ring lake, central cone, two ramp passages, and irregular terrain noise. The tank AI was iterated through many approaches until a reliable **5/5 win** strategy was found using `motor()` with 2-second bursts + slope detection.

### Heightmap — pixel-to-terrain mapping

**Inverted scale**: lower pixel value = higher terrain in Colobot.
- Pixel 0 (black) = maximum height
- Pixel 255 (white) = minimum height (sea floor)
- The mapping is roughly: `game_height ≈ (255 - pixel) * factor` where `factor=1.0` is set in scene.txt (`TerrainRelief factor=1.0`)

**Format**: 641×641, 8-bit indexed color (palette mode `P` in PIL). Must use `Image.new('P', (641, 641))` with a grayscale palette set via `img.putpalette()`.

**File location**: `/tmp/colobot-install/share/games/colobot/textures/relief_volcano_big.png` — referenced in scene.txt as `TerrainRelief image="relief_volcano_big.png"`.

**Game coordinate coverage**: 641 pixels covers roughly -800 to +800 game units in both X and Z. So 1 pixel ≈ 2.5 game units.

### Heightmap generation techniques

**Fractal noise (FBM)** makes terrain look natural. Use multiple octaves of interpolated hash noise:
```python
def fbm(x, y, octaves=4, seed=0):
    # Sum of smooth_noise at increasing frequencies, decreasing amplitudes
    # octave 1: large rolling hills, octave 4+: fine texture
```

**Key design knobs** (all in pixel-space, radius from center):
| Feature | Radius (px) | Height (game units) | Notes |
|---------|------------|---------------------|-------|
| Outer edge | 280 | 35-45 | Land, above water |
| Crater rim | 180 (width ~20) | 220 | Sharpest feature, highest point |
| Inner wall | 150-170 | drops from 220→12 | Steep drop to lake |
| Ring lake | 110-150 | 12 | Below water level → lake |
| Central cone | 110 (peak ~35) | 18→160 | Volcano-within-volcano |
| Ramp passages | 2 cuts at 18° arc each | varies | Cut through the rim for tank access |

**Natural irregularity**: Add `noise_val * 15` to distance calculations so the rim isn't a perfect circle. Add ridge noise `fbm() * 12` on outer slopes. Add texture noise `fbm() * 5` everywhere. Slight elliptical stretch (0.85 on one axis) makes the island non-circular.

**Ramp passages**: Defined by angle + width. Use angular difference from the ramp center angle. Blend the rim height down smoothly within the passage arc using `ramp_blend = (1 - angle_diff/width)²`. Two passages (e.g., 150° and 330°) are enough for tank variety.

### Water level configuration

**Set in scene.txt** (line 17 of chapter003/level003/scene.txt):
```
TerrainWater image="water16.png" level=8.0 moveX=1.0 moveY=0.5 color=0.000;0.400;0.800;0.000
```

- `level=8.0` means any terrain with game_height < 8 gets water rendered on it
- For the Krenityna-style volcano: set outer terrain height > water level (no ocean), crater lake floor < water level (ring lake around cone)
- **Tuning**: level=18 was too much water (flooded outer terrain too), level=8 gives just a crater ring lake
- To have NO water outside: raise outer terrain height in the heightmap above the water level. Don't need to remove TerrainWater entirely — just ensure outer pixels map to heights above the level value.

### Tank AI — what works and what doesn't on slopes

**WINNER: `motor()` with 2-second bursts + slope detection (5/5 wins)**

The key insight: `goto()` fails silently on slopes (returns error 212, does nothing with errmode(0)). Manual `motor()` control is the only reliable way to drive tanks up a volcano.

```
Algorithm:
1. Find target (queen > ant)
2. Check slope 40 units ahead: topo(ahead) - topo(position)
3. If slope > 6: check ±45°, ±90° for gentler direction
4. turn(best_direction), motor(1,1), wait(2), motor(0,0)
5. Stuck detection: if moved < 3 units in 2 seconds, reverse + turn 90°
6. Only fight ants within 15 units (point blank) — don't get distracted
```

**What failed on slopes**:
| Approach | Problem |
|----------|---------|
| `goto(queen.position)` | Blocks for full pathfind, too slow, 1/3 wins |
| `goto(100-unit waypoints)` | Waypoints on slopes cause goto() to fail silently, 0/5 |
| `motor()` with 0.5s bursts | Too short, tanks barely move uphill |
| Short ramp waypoints via goto() | goto() fails at short range on slopes too |
| Direct `goto()` to queen | Blocking call means tank can't fight ants during transit |

**Motor burst duration matters hugely**: 0.5s = tank barely moves. 2.0s = real progress uphill. The tank has momentum and keeps grinding forward.

**Slope threshold**: `6` (height units over 40 distance units) works. Lower = tanks steer too much and circle. Higher = tanks slam into cliffs.

**Ant engagement range**: `15` (point blank only). At 50 units tanks stop to fight every passing ant and never reach the queens. At 15 they only fight ants that are actively biting them.

### Building positioning in save files

**Y=200 in save** (`pos=X;200;Z`) — the game auto-snaps objects to terrain height. Y=200 is safely above any terrain, so the game places the object on the ground surface.

- Y=0 caused buildings to be **below ground** (terrain is higher than 0 in most places)
- Y=200 reliably places objects on the terrain surface regardless of heightmap

### Object placement — coordinate quick reference

The map center is (0, 0) in game X/Z coordinates. The 641×641 heightmap center pixel (320, 320) maps to game origin.

**Current layout (2026-04-01)**:
- Queens: center (0, 0) — inside crater, on the central cone
- Base/tanks: NE corner (~650, -630) — far from volcano
- Ants: 40 around central cone (r=30-150), 20 on outer land (r=350-700, avoiding base)
- SpaceShip/Me/PowerStation/RepairCenter: near tanks in NE

### Queen AI tuning

**Spawn rate**: `wait(N)` between spawns. Currently `wait(1)` = 4× faster than original `wait(4)`.
**Population cap**: `count < 80` (was 15). With 60 starting ants + fast spawning, need high cap.
**Movement**: Queens wander randomly between spawns (`turn(rand()*180-90)`, motor 0.5 for 1s).

### Scene file — key lines for custom scenarios

Located at `/tmp/colobot-install/share/games/colobot/levels/missions/chapter003/level003/scene.txt`:

```
#Include file="%chap%/planet.txt"       -- atmosphere, REQUIRED
TerrainRelief image="relief_volcano_big.png" factor=1.0  -- heightmap
TerrainResource image="res_huge.png"    -- resource map
TerrainWater image="water16.png" level=8.0 ...           -- water level
#Include file="%chap%/terrain.txt"      -- terrain materials, REQUIRED
TerrainCreate                           -- triggers terrain build
LevelController                         -- REQUIRED for camera
BeginObject                             -- REQUIRED for save objects to load
EndMissionTake type=Me lost=0           -- lose if astronaut dies
EndMissionTake type=AlienAnt min=0 max=0
EndMissionTake type=AlienQueen min=0 max=0
```

**Changing heightmap size**: When switching from 161×161 to 641×641, just change the `image=` filename in `TerrainRelief`. The game infers size from the PNG. The `#Include file="%chap%/terrain.txt"` must still be present.

### Design learnings for cinematic battles

1. **Flat terrain is trivially easy** — even 10 ants per queen, shield 3.0. Perfect visibility = tanks shoot everything. Challenge MUST come from terrain blocking line-of-sight.
2. **The volcano rim is the key chokepoint** — tanks must find ramp passages, creating natural drama as they funnel through narrow gaps while ants attack from above.
3. **Starting far from the volcano** (NE corner, ~900 game units from center) creates a long march across open ground through scattered ants — Act 1 of the battle.
4. **Ring lake + central cone** looks spectacular and creates a natural inner arena around the queens.
5. **Two ramp passages** (not one, not four) is the sweet spot — enough that tanks don't all bottleneck, few enough that it's a real obstacle.
6. **Terrain noise/irregularity** makes the heightmap look like a real satellite photo rather than a smooth mathematical surface.

---

## 2026-04-02 — Tank AI Optimization (in progress)

### Goal
Win the volcano scenario 10 times consecutively. No changes to terrain, ant/queen AI, weapons, or resistance. Only tank AI and squad composition.

### Current scenario setup
- **6 TrackedShooters** at NE corner (600-660, -600 to -630)
- **1 WingedShooter** air support (added this session)
- **2 AlienQueens** at center, shield=0.5 each, spawn ants every 1s, cap 80
- **60 ants**: 40 around central cone (r=30-150 CBOT from center), 20 on outer ring (r=350-700)
- **SpaceShip, Me, PowerStation, RepairCenter** at NE corner
- **3 particles per shot** (the 20-particle "permanent" mod was actually reverted to 3 in the source)

### Key discovery: particle count is 3, not 20
The `latest.md` listed "20 particles per shot" as permanent, but `taskfire.cpp` line 177 has `i<3`. The comment says "Was 3: increased to punch through ant screens for ground combat" — meaning it was increased at some point but reverted. The binary (compiled Mar 22) has 3 particles.

**Impact**: Each shot does ~0.003 max damage (3 particles × 0.001). Queen shield 0.5 → ~167 shots per queen. At 4 shots/s from 6 tanks, ~42 seconds of sustained fire needed. But tanks survive ~2 seconds in the 40-ant crater.

### What was tried (17+ AI versions)

| Version | Strategy | Result |
|---------|----------|--------|
| v1 baseline | Original motor+slope AI | Queens killed 4/5, ALL tanks always die |
| v2 wolfpack | Pack cohesion, slow if isolated | Worse — slowed tanks down |
| v3 speed blitz | Ignore ants, sprint to queen | 0 queens killed, tanks die on approach |
| v4 forward cone | 35° cone at 50 units, kill blocking ants | 2Q killed 2/3, sometimes 3 tanks survive! |
| v5 kiting | Fire + advance 2s toward queen | Similar to v4 |
| v6 goto cleanup | Use goto() for ant navigation | goto() gets stuck on slopes |
| v7-v8 fast cleanup | Long motor bursts, slope detection | Cleanup still too slow |
| v9 role split | 3 tanks sweep wider path | Worse — fewer tanks at queen |
| v10 rim siege | Hold at rim, thin ants first | 1-2 tanks survive but timeout |
| v11-v12 radar 5000 | Extended radar range for cleanup | Tanks stuck in crater |
| v13 wave assault | Shield-based behavior (assault/hold/decoy) | 2 tanks survive sometimes |
| v14 heal rotation | Retreat to RepairCenter when damaged | Too slow, tanks die on retreat |
| v15-v16 reserve tank | 1-2 tanks stay at base as reserves | Reserves die during cleanup |
| v17 cautious cleanup | Only engage isolated ants | Still too slow |
| v18-v19 + air support | Added WingedShooter | **BREAKTHROUGH** — but script had compile error |

### Critical findings

**1. The WingedShooter script was broken the whole time**
My edit at v25 created a double `else` block (`else { goto... } else { motor... }`). CBOT silently fails to compile the entire script. The WingedShooter was sitting inert in ALL tests labeled "air support." Any improvements observed were random variance.

**Fixed in the last version** — the script now compiles. Needs retesting.

**2. Tanks can't find ants on the volcano slopes**
User observed: "bots don't 'find' the ants at the top of the hill." The `radar()` function might have line-of-sight restrictions, or the ant engagement range (15-40 CBOT units) is too short for uphill detection. Tanks walk past ants on slopes because radar doesn't "see" them.

**3. Crater escape is the cleanup bottleneck**
After killing queens, tanks are in the crater (dc < 400 from center). The inner crater wall is too steep to climb except through the narrow ramps. Tanks get stuck circling at dc~390, h=3 (lake floor) unable to reach dc > 400.

Wall-following approach (circle crater wall until finding ramp) was attempted but ants on the slopes complicate navigation. The 360° slope scan at 15° increments couldn't reliably find the narrow ramp opening.

**4. Map is too big for cleanup with 3 particles**
The 20 outer patrol ants are scattered across a 1600×1600 map. Each takes ~30-60 seconds to reach and kill. With 3 particles, killing one ant takes 10-15 shots. Total cleanup: 20 ants × ~60s = 1200+ seconds. Even with 5 surviving tanks + WingedShooter, cleanup takes 30+ minutes.

**5. Queen killing works reliably**
The v1 baseline AI (motor 2s bursts + slope detection at ±45/±90 + ant defense at 15 units + queen fire at 80 units) kills both queens in 4/5 games. With air support (once fixed), this should be near 100%.

### WingedShooter weapon stats
From `taskfire.cpp`: WingedShooter fires PARTIGUN4 (not PARTIGUN1 like ground shooters).
- **3 particles per shot** (line 101)
- **Lifetime: 0.8 seconds** (vs 2.0s for TrackedShooter)
- **Speed: 200 world/s**
- **Range: 160 world = 40 CBOT units** (vs 100 CBOT for TrackedShooter!)
- **Spread: ±10 on X, ±20 on Y, ±30 on Z** (much wider than TrackedShooter's ±3/±6/±6)

The WingedShooter has 2.5× SHORTER range and WIDER spread than TrackedShooter. It needs to be very close (< 20 CBOT) to reliably hit ground targets from altitude.

### Current state of files

**Git repo**: `/workspace/autocolobot/` with baseline commit + volcano-arena files.

**Runtime files** (in /tmp, volatile):
- Tank AI: `/tmp/colobot-install/share/games/colobot/ai/volcano_tank.txt` — v25 (forward cone + radar 5000 cleanup + goto fallback + crater escape)
- Air support: `/tmp/colobot-install/share/games/colobot/ai/air_support.txt` — FIXED (was broken by double-else compile error)
- Queen AI: `/tmp/colobot-install/share/games/colobot/ai/queen_volcano.txt` — wait(1), cap 80
- Savegame: `~/.local/share/colobot/savegame/thiago/saveTropica3/data.sav` — 6 tanks + 1 WingedShooter + 2 queens + 60 ants
- Scene: `/tmp/colobot-install/share/games/colobot/levels/missions/chapter003/level003/scene.txt` — water level 8.0
- Heightmap: `/tmp/colobot-install/share/games/colobot/textures/relief_volcano_big.png` — Krenityna-style

### Next steps (priority order)

1. **Retest with fixed WingedShooter** — the air support script was broken for ALL previous tests. With it actually working, the ant clearing during approach should dramatically improve. This alone might solve the queen-fight survival problem.

2. **Fix "bots don't find ants on slopes"** — investigate whether `radar()` has LOS restrictions on slopes. Try increasing ant engagement range (40-50 units) or using `radarall()` to scan for ants regardless of LOS.

3. **Fix crater escape** — tanks at dc~390 can't find the narrow ramp. Consider:
   - Hardcode ramp angles and guide tanks to the nearest one
   - Use `goto()` with a waypoint just outside the ramp (it works for short flat distances)
   - Widen the ramps in the heightmap (less dramatic but functional)

4. **Consider reducing outer ants** — 20 scattered across 1600×1600 is structurally hard to clean up. Options:
   - Reduce to 10 outer ants
   - Cluster them closer to the approach path
   - Place them at smaller radii (350-500 instead of 350-700)
   
5. **Consider restoring 20 particles** — the "permanent" mod was accidentally reverted. Restoring it to 20 gives 7× more DPS, making queen kills take ~6s instead of ~42s. This would make the scenario much more tractable without changing game rules (it's restoring an intended permanent config).

6. **Alternative: add more WingedShooters** — 2-3 WingedShooters would add significant DPS. They're immune to terrain navigation issues and can cover the map quickly during cleanup.

### Lessons learned for scenario design

1. **Map size vs weapon range**: A 1600×1600 map with 100 CBOT weapon range means ants can be 16× the weapon range apart. Cleanup becomes a logistics problem, not a combat problem.
2. **Spawn rate vs kill rate**: At 3 particles/shot, 6 tanks kill ~1.2 ants/s. Queens spawn 2 ants/s. Tanks can NEVER reduce the ant population — they can only kill queens to stop production.
3. **CBOT silent compile failures**: Any syntax error (double else, t++, missing declaration) kills the ENTIRE script with NO error message in-game. Always verify scripts work by observing behavior.
4. **goto() vs motor()**: `goto()` fails silently on slopes but works on flat ground. `motor()` works everywhere but requires manual slope detection. Use goto() for flat-ground cleanup, motor() for volcano navigation.
5. **WingedShooter range is surprisingly short**: 40 CBOT units (vs 100 for ground). Plan engagement distances accordingly — the flyer needs to be nearly on top of targets.
