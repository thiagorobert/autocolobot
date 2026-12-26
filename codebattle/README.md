# Colobot code battles: both sides scripted (research + draft code, 2026-12-08)

**Status (2026-12-08, run 20261209-015304):** it runs. Every game below ended with a logged `CBRESULT`, 0 runtime
script errors, and research flags equal on both teams. See §6 for what each open question turned out to be, and §7 for
results. File:line references are to `/workspace/autocolobot/autocolobot/colobot/src`. All six CBOT programs also compile
offline with the game's own CBOT library (`tools/cbotcheck`, below).

## 1. How the mode works (stock)

- **Levels.** `levels/battles/`: `chapter001` "Code battle" (vs aliens / vs computer / vs other player),
  `chapter002` "Shooting battle" (1 WingedShooter each). All of them `#Include %cat%/level_common.txt`:
  - the map is `relief.png` + `res.png`, 161x161 px at 5 m/px (±400 m);
  - team colours (`VehicleColor team=1` blue, `team=2` red), `TeamName`;
  - every building and research is enabled (EnableBuild / EnableResearch), and none is done.
- **Start objects** (chapter001 level002/003 `scene.txt`), per team:
  - one WheeledGrabber (with its own power cell), with 1 Titanium right in front of it;
  - a **neutral** (no `team=`), indestructible (`magnifyDamage=0`) Derrick on the team's TitaniumSpot.
  - Nothing else is pre-built. The team builds Converter / BotFactory / PowerPlant / PowerStation /
    ResearchCenter itself and researches what it needs.
- **The map** (measured from `relief.png` / `res.png`):
  - Blue's base plateau is x∈[-30,30], y∈[-90,-30] and Red's is y∈[30,90]; both are flat at height 10.5,
    2.5 m above the water.
  - Each plateau is exactly the team's underground power source (green in `res.png`): PowerPlant and
    PowerStation work only there (`autopowerplant.cpp:505`, `autopowerstation.cpp:300`).
  - The TitaniumSpots are at (0,-60) and (0,55); the grabbers start at (0,∓40), 80 m apart.
  - A river (|y| < 25, ground height 0–8) splits the map. The terrain mirrors itself only near the
    bases: the mean height difference is 1.8 m there and 11 m elsewhere, so swap sides.
- **The engine side.**
  - `Level type=CODE_BATTLE` → `MISSION_CODE_BATTLE` (`parserparam.cpp:1051`).
  - After the first frame the engine **pauses** (`m_userPause = PAUSE_ENGINE`, `robotmain.cpp:2797–2802`)
    until the player presses the Start button (`EVENT_CODE_BATTLE_START`, `robotmain.cpp:789`).
  - After Start the player can't interact (`CanPlayerInteract`, `robotmain.cpp:5933`), and selecting a
    unit only moves the camera (spectator mode, `robotmain.cpp:2074`).
  - The stock levels set `magnifyDamage=10`: a PARTIGUN1 particle does 0.001 × 10 = 0.01 shield
    (`particle.cpp` ~1200, `old_object.cpp:393`), so a bot or a building dies after 100 hits.
- **Where programs come from.**
  - "vs computer": team 2's grabber has `script1="%lvl%/program.txt" scriptReadOnly1=true run=1` in the
    scene. That is a full developer AI (build → research → WingedShooters).
  - "vs player": nobody's program is in the scene. Before Start, the player(s) select each team's grabber
    and write or import its program. Those programs are stored as per-level user files,
    `savegame/<player>/b001003NNNMMM.txt` (`program_storage_impl.cpp:252`, `LoadAllProgramsForLevel`).
  - **Both sides can be ours** in either of two ways. One is scene `script1=` lines. The other, which is
    what this harness needs because `--runscene` in autocolobot mode (`COLOBOT_AUTOCOLOBOT=1`, set by `run_cb.sh`) always loads `savegame/thiago/saveTropica3/data.sav`
    (`controller.cpp:58`), is **save** `script1="x.txt"` lines, which resolve to `ai/x.txt`
    (`LoadAllProgramsForSavedScene`).
  - `object.factory(cat, "ai/y.txt")` loads a unit's program from a file. A bare name instead wraps a
    **public** function: `autofactory.cpp:402–420`.
  - New bots inherit the factory's team (`autofactory.cpp:655`). New buildings inherit the grabber's team
    (`taskbuild.cpp:96`).
- **Win/lose.** `EndMissionTake` with `team`: `team=N` counts team N's objects; `team=-N` counts objects
  whose team is neither N nor 0 (`scene_conditions.cpp:70`). Type `Any` includes **buildings**.
  - **level003**: `type=Any team=-1 max=0 winTeam=1` and the same for team 2. With `winTeam` set, the
    team that finishes logs `Team N finished`, and its objects are removed. With no team left: no
    `Scoreboard` → `INFO_LOST` (YOU LOSE); with a Scoreboard → a dialog that waits for a click
    (`robotmain.cpp:5229–5390`).
  - **level002**: classic single-player conditions. `team=1 lost=0` = lose; `team=-1 max=0` = win.
  - No time limit (`EndMissionTimeout` exists but no battle uses it). The camera is free/spectator; there
    is no Me.
- **Harness conflicts I found.**
  1. **The CODE_BATTLE pause never ends headless.** Nobody presses Start, and autocolobot mode hides the
     HUD (`invui`).
  2. **The autocolobot `all` cheat** (`ToggleAutocolobot`, `robotmain.cpp:6586`) marks every research
     done for team 0. Teams copy team 0's research the first time anyone asks
     (`IsResearchDone`, `robotmain.cpp:6016`), so **both teams start with everything researched**. The
     exception is a team object that is `select=1` in the save: selecting it queries research before
     the cheat runs, so that team keeps the save's bits. That is why our saves select nothing.
  3. **The engine mod "no explosion underwater"** (`physics.cpp:1851`; vanilla blows up any bot more
     than 0.5 m under water, `water.cpp:593`) makes the river **passable** for ground units. In vanilla
     only flyers can cross it, which is why both developer AIs build WingedShooters.
  4. The "NuclearCells are rechargeable" mod (`old_object.cpp:2441`) tests `OBJECT_NUCLEAR`, which is
     the NuclearPlant, not `OBJECT_ATOMIC` (NuclearCell). It is a **no-op**. This is a side finding for
     the volcano work; `state.md` §4 says otherwise.

## 2. What a strong strategy needs

- **Economy** (`object/auto`). The rates, in game-s:
  - The Derrick yields 1 TitaniumOre per ~20 s (excavate 10 + ascend 5 + export 5) and waits until it
    is taken.
  - The Converter turns ore into 1 Titanium in 14.5 s. The ore must lie within 1.25 m of the
    converter's centre, and no vehicle may be within 2 m.
  - The PowerPlant makes 1 Titanium → 1 PowerCell in 12 s (on the power spot only).
  - The BotFactory takes 1 Titanium within 2 m of its centre and no vehicle within 2.5 m, and builds a
    bot in 25 s. The bot is created **without a power cell**, facing into the factory, back to the
    door. The grabber drops a cell into it from the door, then the bot backs out (the stock AI does
    exactly this).
  - Building a building takes ~13 s and 1 Titanium.
  - Research needs a ResearchCenter and a **full** regular PowerCell. Tracked and Winged take 9 s,
    Shooter and the others 30 s (`autoresearch.cpp:102–147`).
  - Unit prerequisites (`robotmain.cpp:6053`):
    - WheeledShooter: Shooter only;
    - TrackedShooter: Tracked + Shooter;
    - WingedShooter: Winged + Shooter;
    - PhazerShooter: Phazer.
  - **One grabber and one derrick ≈ 1 Titanium per 40 s. An armed unit costs 2 Titanium** (body + cell),
    so about 1 unit per 80 s. Killing the enemy grabber stops its whole economy.
- **Energy.**
  - Firing drains 0.1/s of a 1.0 cell (`taskfire.cpp:34`), so a regular cell = 10 s of fire.
  - Driving drains 0.005/s at full motor (`physics.cpp:1018`), so a cell = 200 s of driving.
  - A PowerStation charges 0.2/s, free and without Titanium, from a battery that refills 0.01/s on the
    spot (sustained ≈ 1 cell per 25 s). Build it early.
- **Units.**
  - Every shooter has shield 1 with no per-type armour. Speeds are wheeled 5 m/s, tracked/legged
    3.75 m/s, winged 12.5 m/s (motionvehicle.cpp).
  - Wheeled/Tracked/Winged/LeggedShooter all fire PARTIGUN1: 3 particles every 0.05 s, 50 m/s for 2 s
    (100 m range).
  - **Bullets per burst (measured 12-10).** A `fire(d)` burst emits 3 particles each time 0.05 s have passed since
    the last emission, counted from the frame that emitted it (`taskfire.cpp`: `m_lastParticle = m_time`), so the
    frame overshoot accumulates and a burst gives fewer emissions than d / 0.05. Our scripts call only `fire(0.5)`
    (Blitz's shooter, Hawk's guard) and `fire(0.4)` (Hawk's flyer). In the 12-09 late probe's 40 logs (native
    variable step, 0.0007–0.0012 game-s per frame) every measurable `fire(0.5)` burst gave **9 emissions = 27
    particles** (452 bursts) and `fire(0.4)` **7 = 21** (351 bursts; one burst in one game gave 8). So bursts do
    not vary between games or teams here (`$RT/logs/cb6/tools/bursts.py`). Short bursts do: `fire(0.1)` gives 1 or
    2 emissions depending on frame timing.
  - **Gun elevation is -70..+10 deg** (`old_object.cpp:2751`). So a flyer hovering H m up can't be hit by
    a ground shooter closer than ~5.7·H. **Flyers dominate ground units at close range.**
  - **DefenseTowers are useless here**: their ray damages only aliens (`particle.cpp:3697`).
  - PhazerShooter damage is applied per *frame* (`particle.cpp:964`), so it depends on frame rate and
    the bot is slow: avoid it.
- **Targeting.**
  - `radar/radarall(cat, angle, focus, min, max, sens, filter)`. `filter` is `FilterEnemy`,
    `FilterFriendly` or `FilterNeutral`, or a team number in the low byte (`object_manager.cpp:343`).
  - Calling `busy()` / `factory()` / `research()` on an enemy-team object raises `ERR_ENEMY_OBJECT`, a
    script **exception** even under errmode(0). So only call them on objects found with
    FilterFriendly.
  - Aim (the volcano lessons, `state.md` §7) applies to bots unchanged:
    - Face the target, re-read it, and lead by velocity × (flight time + reaction).
    - Use elevation `atan2(dz, dh) − pitch`, with the muzzle +1.6 m.
    - Aim at the body (+0.8 m bots, +2.5 m buildings), because every particle step is terrain-tested
      before the hit test.
    - **Friendly fire is on** (bots *and* buildings): check the line of fire.
- **CBOT namespace trap** (found with the offline checker):
  - `public` functions and classes are global across all programs, i.e. across both teams.
  - A *private* helper with the same name as anyone's public function fails to compile, and
    then the whole program is dead.
  - So: no `public` at all. Every helper is prefixed (`bz…` team A, `hk…` team B, `rf…` referee), and
    unit programs are self-contained files loaded by `factory(cat, "ai/…txt")`. A grabber's death never
    unloads a library that units depend on.

## 3. The strategies (in `ai/`)

Blitz and Hawk below, Thieves (12-12) after the table. All are team-agnostic: they use FilterFriendly/FilterEnemy, and "home" is the start position. So either
can play either side.

| | **A "Blitz"** (rush) | **B "Hawk"** (economy, then air) |
|---|---|---|
| base | `cb_a_base.txt` (`CB_A_Base`) | `cb_b_base.txt` (`CB_B_Base`) |
| build order | Converter → BotFactory → PowerPlant → [research Shooter if needed] → shooter → PowerStation → shooters | (12-09) Converter → BotFactory → PowerPlant → [research Shooter, Winged] → guard → PowerStation → flyers; RepairCenter after 3 units; keeps 2 guards. (Until 12-09 the PowerStation came second, so the first guard was finished ~55 s after Blitz's first shooter and was shot inside the factory.) |
| units | WheeledShooter (`cb_a_shooter.txt`): attacks the moment it is powered; priority: armed enemies within 45 m > **enemy grabber** > BotFactory > power buildings > rest; anti-air back-off; (12-10) opens fire at armed ground enemies from up to 45 m on a clear line (shared opening range, below) | guard (`cb_b_guard.txt`, Tracked or Wheeled): never leaves the base (70-m leash around its factory), kills raiders. (12-09) Its post is at the edge of our plateau, where the line-of-fire check sees the most of the river crossing (`hkPickPost`, logged `post= clear=n/18`); from the post it fires at targets up to 45 m away when the line is clear instead of driving down the bank. Flyer (`cb_b_flyer.txt`, WingedShooter): hovers 14 m up, rallies in pairs, then hunts (armed > grabber > factory > …) from 16–34 m |
| grabber | (since 12-10, brief-06 lever 1) Hawk's flee rule, the same code (until 12-10: always working) | runs to the back of the base while an armed enemy is within 30 m |

**C "Thieves"** (12-12, brief-12; the human's idea of 12-11, "for fun, to watch"): `cb_c_base.txt` (`CB_C_Base`). The team's
first robot (its grabber, the only one at the start) skips the build-up and drives straight to the enemy base to steal
power cells, carries the loot home, then plays Blitz's economy with it (Converter → BotFactory → PowerPlant → shooter →
PowerStation → shooters; units = Blitz's WheeledShooter program under the Thieves' log tag, `cb_c_shooter.txt`, which
`install_cb.sh` makes from the installed `cb_a_shooter.txt` with every switch and shared block; the grabber's flee rule after
the heist). Stock start: the Titanium in front first becomes the Converter (13 s), because after the referee's 60-s grace
a grabber without one is not live (rule (a)).
- **The heist** (`thHeist`): cross the river, shadow the enemy grabber 10 m behind it, and when it has stood still for 2.5 s
  (building, waiting at its Converter, Derrick or factory; its own grab/drop stops are shorter) drive to 4 m behind it and
  `grab()` the cell out of its back. If that grabber can't be robbed after 12 tries (or `ThTarget()` 2): a loose charged
  cell in the enemy base, else the cell waiting in its PowerPlant. It ends when an armed enemy that can fire comes within
  40 m, after 150 s, or below 0.3 of its own cell (0.6 while we have no PowerStation: the stock grabber's one cell must last
  until it builds one). Knobs at the top of the file; `HEIST=0|1` and `THTARGET=1|2` at install.
- **Why it can work (engine, `object/task/taskmanip.cpp`, `script/scriptfunc.cpp` rGrab):** `grab()` has no team check
  (`busy()`/`factory()`/`research()` on an enemy object raise `ERR_ENEMY_OBJECT`; `grab()`/`drop()` don't). A grabber
  takes (a) any loose Titanium, PowerCell or ore, and (b) the cell out of the slot of any **powered** object — vehicles,
  PowerPlant, ResearchCenter (not the PowerStation, BotFactory or Converter, which have no slot) — when it stands within
  45° of that object's rear axis (the PowerPlant: 90° in front), facing the slot within 60°, its centre 1.5 ± 1 m from the
  slot (the task's own advance reaches from up to 5 m). A vehicle's slot is 0.8 m behind its centre (power position
  (−3.2, 3, 0) engine units; **CBOT metres = engine units / 4**). The task takes ~3 s and fails (ERR_MANIP_NIL 103) if the
  target is out of that window or moves meanwhile.
- **What the victim loses:** a grabber without its cell can't move again (only a grabber can carry a cell), so the
  team's economy stops for good, and the KO rule ends the game 20 s later unless it already has an armed unit with a cell
  (a robbed shooter could still recharge at its own PowerStation). A stolen loose cell or plant cell only delays it.
- Log: `CBTEAM … side=C strategy=thieves … heist= target=`, `CBC team= heist start|t=…|snatch n= victim= r=<0|1|2> <why>
  off= ds= face= …|take loose|plant …|end why=stole|loot|armed …|time|energy`, `CBC team= stole cell from= e= t= at=`,
  `CBC team= loot home e= t=`; units `CBC unit …` and `CBUNIT side=C`. `cbresult.py`'s `won` column names the winner.

What both do:
- **Line of fire (12-09, shared `ai/shared/cb_lof.txt`, appended to `cb_a_shooter.txt` and `cb_b_guard.txt`
  by `tools/install_cb.sh`).** The human saw Blitz units in the river fire into the bank. A PARTIGUN1
  particle flies straight and dies 0.5 m under the terrain (tested every 2.5 m, before the hit test), so from
  below a bank the line to a target standing back from the edge always ends in the bank. Before each burst
  the ground shooters sample `topo()` every 2 m along the muzzle→aim-point line. If the terrain cuts it they
  hold fire and drive (≤ 12 s) to the nearest dry spot 14–30 m from the target with a clear line and the gun
  in range (B's guard: inside its leash); after 3 blocked tries on one target it is skipped for 20 s.
  `LOF=0 tools/run_cb.sh ...` = log only (fires as before; the "before" measurement). Logs: `CBLOF ...` for
  the first 6 blocked bursts per unit, `lof= rep= skip=` in the 30-s unit lines.
- **Opening range (12-10, brief-07, the human: "equal opening range"; shared `ai/shared/cb_range.txt`, appended to
  `cb_a_shooter.txt` and `cb_b_guard.txt` after `cb_lof.txt`).** A ground shooter stops to fire at a ground target
  within 34 m (40 m for buildings); beyond that and closer than 45 m (`OpenRange()`) it stops and fires too when the
  line of fire to the aim point is clear of terrain (`lofClearLine`), else it keeps closing. Hawk's guard applies it
  only at its post (any ground target; its 12-09 rule, `HkPostRange()` = `OpenRange()`), Blitz's shooter against armed
  enemies (`BzOpenRange()`; false = drive on to 34 m first, as before 12-10). While it holds, it fires burst after
  burst, re-checking target, range and line before each. Log-only: `CBA unit <id> firstshot tid= cat= d= open=` and
  `CBB guard <id> firstshot tid= cat= d= post= raid=` (first burst at an armed enemy), `open=` (Blitz bursts at armed
  ground targets from beyond 34 m) in Blitz's 30-s unit lines.
- **Rebuild anything destroyed**, in priority order.
- (12-09) Serving a cell: after the drive to the factory the grabber checks again that the new unit is still
  there (a unit shot meanwhile burns, invisible to radar). Before, the grabber dropped the cell into the burning
  bot, which destroyed it ("unit powered" was logged for a dead unit).
- Every wait has a time limit. Every object is re-found after a blocking call (a destroyed object reads
  as `null`). Every loop yields.
- **Energy (12-09, brief-04 §3).** `fire(0.5)` needs a cell of 0.10 (`taskfire.cpp`: 0.5 x 0.1 + 0.05) and under
  `errmode(0)` fails silently (one Hawk guard at 7% "fired" 133,889 times). Blitz's shooter and Hawk's guard
  never fire below 0.11 (Hawk's flyer below 0.10): they recharge if a PowerStation of theirs exists, otherwise
  they hold (log `noenergy`; the flyer lands at its rally point and waits for a station); `fire()`'s return is
  checked (`nofire=` in the 30-s unit lines, `hold=` = 2-s waits for lack of energy).

Hawk only (12-09, brief-04 §2b; the human: "red team's second tank just sat there waiting after killing team
blue's tank"):
- **Counterattack window** (`cb_b_guard.txt`, knobs `HkRaid*`): after the guard kills an armed enemy it raids the
  enemy base - any time until the enemy has an armed unit that can fire again (cap 600 s; a fixed 60 s, the first
  version, missed the usual opening: Hawk's factory restarts ~100 s after a win) - if no enemy armed unit that can
  fire is left anywhere, its cell is >= 0.5, and our base is
  covered: another armed unit of ours is home, our factory is producing, or (`HkRaidNoEco`) we have no grabber
  left (nothing to cover, nothing more to build: the 13:56 show's situation). Targets: grabber > units at their
  BotFactory door (no cell yet) > Converter > PowerStation, self-defence first (an armed enemy within 45 m), with
  the line-of-fire check and no leash. It returns below 0.3 energy or 0.4 shield, when an armed enemy that can
  fire comes within 50 m of our base (`HkRaidHomeR`; the river axis is ~40 m from home), or when no target is
  left. Logs `CBB guard <id> raid start cover=… | raid end why=…`, `kill tid= cat= raid=0|1`. (12-09 evening) No raid
  starts with the shield below 0.4 (`HkRaidShield`; `raid skip why=shield`, once per window): see §4b.
- **Post trip around our own buildings**: on the south side the straight motor drive from the factory to the post
  jammed the guard against our own Converter (all 6 stock-B1 games of 12-09 before the fix, at t=270: (-2,-38),
  2 m from the Converter's centre); Blitz then shot the Converter to ruins in 2 of them (no Titanium ever again,
  1 unit built in the whole game). Now, when the straight line passes within 7 m of one of our buildings, the guard
  first drives to a detour point. (A goto() version was tried first and dropped.) The 12-09 probe used a fixed corner
  (the factory's x, the post's y), which made the south guard meet Blitz's first shooter while still driving (it won
  its first fight in 4/20 games, the north one in 18/20). **Since 12-09 evening (`HkDetour()` 2, the default)** the
  detour point is 9 m from the blocking building on the side the line already passes, recomputed every drive step,
  and the guard's drives toward a target go around our buildings the same way (`hkGo`; the quick-B1 smoke had the
  south guard grind along our Converter for ~45 s while chasing Blitz's first shooter). `HkDetour()` 1 = the corner.
  Log-only: `detour mode= wp= from=`, `atpost at=` (first arrival), `stuck at=` (first 6 unsticks), `rskip= stuck=`
  in the 30-s lines.
- **Trap found on the way (12-09):** reading `energyCell` of an object without a power slot (Converter, ...) is a
  CBOT runtime error (the engine never sets that field), and under `errmode(0)` a runtime error ends the program with
  NO log line (the engine logs script errors only in ERM_STOP mode). The first raid code did that and froze the
  guard after its first won fight. Symptom: a unit's 30-s status lines stop while it is alive.
- **The grabber's flee check runs inside its long waits** (ore, Converter, PowerPlant, factory), not only between
  jobs: in the 13:56 show it was shot at home in the middle of a job, which ended Hawk's economy.
- **(12-10, brief-06 lever 1) Both grabbers flee by one rule**, the shared block `ai/shared/cb_flee.txt` that
  `tools/install_cb.sh` appends to both bases (Hawk's 12-09 code and constants, moved there unchanged): an armed enemy
  (flyers included) within 30 m → `goto` the back of the base (20 m to the side, 48 m back from home) and wait there
  while one is within 35 m, at most 30 s; checked between jobs and inside the long waits. Switches `BzFlee()` /
  `HkFlee()` in the bases (false = Blitz before 12-10). Logs `CBA|CBB team= grabber flees d= cat= at=` and
  `... grabber flee end why=clear|time dur= at=`. Note: a raiding guard stops to fire at 34 m (40 m for buildings),
  outside the 30-m trigger.
- Units recharge at their own PowerStation (and B's also repair at its RepairCenter).

`cb_referee.txt` (`CB_Referee`) runs in the scene's LevelController (team 0). It is a neutral logger and
judge plus an optional camera director (`camerafocus` on the shooter in the closest fight, every 8 s).
It decides the result in three ways:
- **wipe**: a team has no objects left (the stock rule);
- **ko**: a team has had no **live** unit for 20 s while the other team has one. Since 12-09 (the human's rule (a)
  for the stalemates): an armed unit is live only with a cell >= 0.10 (`RfFireE()`, the engine's `fire(0.5)`
  minimum: it can fire); a grabber is live while its cell is above 2% **and** its team can still make a fighter
  (a Converter, or a Titanium in its claw, or a charged PowerCell in its claw while an armed unit of the team waits
  without a cell; always during the first `RfEcoGrace()` = 60 s, before the opening Converter exists). Without the grabber clause every game would end at t=20, because no team has an armed unit
  before ~67 s (quick) / ~189 s (stock). The result says why: `reason=ko` (the loser had no powered unit),
  `ko-energy` (it still had armed units with a cell too weak to fire), `ko-eco` (only grabbers that can't
  make Titanium: Converter lost); `kod=T<n>:weak<k>,noeco<m>`. Before 12-09: any bot with a cell above 2%;
- **timeout**: after 25 game-min, by score (10/shooter, 6/grabber, 3/building).

Then it calls `endmission()`. Knobs are one-line functions at the top of the file: `RfLimit`,
`RfKoDelay`, `RfCam`, and `RfStockResearch` (true = clear research on frame 1 so both teams start
with nothing; see open question 4).

## 4. The custom level

| File | What it is |
|---|---|
| `level/levels/battles/chapter001/level004/scene.txt` | The stock map via `level_common.txt`, `Level magnifyDamage=10`, **no `type=CODE_BATTLE`** (MISSION_NORMAL: teams, colours and filters work the same), **`WreckDecay delay=8`** (12-09, see §7: wrecks of destroyed bots vanish 8 game-s after they form; an autocolobot engine line, stock = wrecks stay), `LevelController script="cb_referee.txt"`, `BeginObject`, and backup EndMissionTakes (team 1 = "you"). `help/help.E.txt`. |
| `saves/{stock,quick}-{A1,B1}/data.sav` | Generated by `tools/make_saves.py`. **stock** = the stock vs-player objects. **quick** = stock plus a Converter, a BotFactory (door to the river), a PowerStation, 2 Titanium and 1 PowerCell per team. **A1** = A plays team 1 (Blue, south); **B1** = swapped. Ids from 1000; fixed objects at the heightmap height; nothing `select=1`. |

### 4b. Level rules (as built; approved by the human 12-09 evening, brief-05)

The referee's rules (`cb_referee.txt`) and the level's settings, which both strategies play under:
1. **Wipe:** a team with no objects left loses (stock).
2. **KO (rule (a), as built):** a team loses when it has had no **live** unit for 20 game-s (`RfKoDelay`) while the
   other team has one.
   - An armed unit is live only with a cell ≥ 0.10 (`RfFireE()`: the engine's minimum for `fire(0.5)`, i.e. it can
     fire).
   - A grabber is live while its cell is above 2 % **and** its team can still make a fighter: it has a Converter, or
     the grabber carries a Titanium, or it carries a PowerCell of ≥ 0.10 while one of the team's armed units waits
     without a cell. During the first 60 game-s (`RfEcoGrace()`, before the opening Converter exists) every grabber
     with a cell counts.
   - Flyers (WingedShooter) are armed units (the 0.10 rule). Other bots (none in this battle) count with a cell
     above 2 %, as before. Buildings never count.
   - The result names the case: `ko` (no powered unit), `ko-energy` (armed units too weak to fire), `ko-eco` (only
     grabbers that can't make Titanium).
3. **Timeout:** after 25 game-min (`RfLimit`), by score (10 per shooter, 6 per grabber, 3 per building).
4. **Wrecks vanish** 8 game-s after they form (scene `WreckDecay delay=8`, an autocolobot engine line; stock: the wreck
   of a bot destroyed by fire stays), so a wreck can't block a BotFactory for good.

Hawk's counterattack rules (`cb_b_guard.txt`; the human approved all three on 12-09 evening):
5. **Top-up before a raid:** once the other raid gates hold, a guard below 85 % (`HkRaidTopUp`) recharges at our
   PowerStation first (one top-up per window).
6. **Raid with no grabber left** (`HkRaidNoEco`): having no grabber counts as "the base is covered": there is
   nothing left to guard and nothing more will be built.
7. **Shield gate** (`HkRaidShield`, 0.4): a raid is **skipped** when the guard's shield is below 0.4 (checked before
   the top-up; logged once per window, `raid skip why=shield`; the window stays open in case a repair comes), and
   a raid in progress **ends** when the shield drops below 0.4 (`raid end why=shield`, as since 2b). I built the
   skip at the start because the abort already existed: in the 12-09 probe 5 of 22 raids started below 0.4, and
   each one only cost a top-up trip away from the post before the abort sent the guard home. Shields only recover
   at a RepairCenter, so waiting inside the window does not help either.
   The other raid gates are unchanged: a raid needs a won fight (the guard killed an armed enemy), no armed enemy
   able to fire anywhere, a covered base, a cell ≥ 0.5 and a target; it ends below 0.3 energy, on an armed enemy
   within 50 m of our base, or when no target is left.
8. **(12-10, brief-06 lever 2; measured, the human decides) Cover = a powered unit** (`HkRaidCover()` 2): a
   raid starts only while another armed unit of ours that can fire (cell ≥ 0.10) is within 70 m of home, or we have no
   grabber left (rule 6). "Our factory is producing" and "a finished unit waits for its cell" no longer count
   (`HkRaidCover()` 1 = rules 5–7 as before). All 27 raids of the 12-09 late probe had started on "factory" cover.
   Measured (40 games, with lever 1): raids 30 → 11, raid kills of Blitz's grabber 21 → 1, Hawk 35/39 → 31/40. Hawk's
   flyer then kills the grabber outside raids (23 games). On the branch it is on (2); the human decides (brief-06 report).
   **(12-10, brief-07) The human turned lever 2 off: `HkRaidCover()` is 1 again** (rules 5–7, as before lever 2). Why:
   no significant gain (Blitz 4/39 → 9/40, p ≈ 0.23), longer stock games (median 436 → 529 game-s, two over 1,250), and
   only Hawk south ever raided under it (11/0). Lever 1 (the shared flee rule) stays.

Level rule since 12-11 (brief-09 §4, the human's option (b)):
9. **First-order delay** (`ai/shared/cb_fodelay.txt`, appended to both bases and the referee): right before a team's
   **first** `factory()` order its grabber waits `3 × rand()` game-s (uniform 0–3 s; each team draws its own delay; later
   orders are not delayed). `rand()` is the engine's generator, seeded at start-up from `COLOBOT_SEED`: since master
   154dc1c an unseeded game takes its seed from OS entropy and logs `Random seed: COLOBOT_SEED=<n> (from entropy)`, and
   `COLOBOT_SEED=<n>` replays that game. Why: on the fixed step the openings were identical per start type whatever the seed
   (40 games = 13–19 distinct outcomes, §4f/§4g). `FODELAY=0` at install = off (no `rand()` call, the opening of before).
   Logs: `CBA|CBB team=<n> firstorder delay=<s> t=<s>`; CBSTART `fodelay= fomax=`.

### 4c. Balance probes of 12-10 (brief-06), N = 10 per start type, LOF=1, decay 8 s
| | 12-09 late (eddfefd) | lever 1: Blitz grabber flees (4b58490) | lever 1 + 2: raid cover = a powered unit (2fea2ce) |
|---|---|---|---|
| Hawk / Blitz | 32 / 8 | **35 / 4** (N=39) | **31 / 9** |
| south / north wins (p) | 22 / 18 (0.64) | 19 / 20 (1.0) | 21 / 19 (0.88) |
| Hawk's first guard wins the first fight | 31/40 | 34/39 | 33/40 |
| raids (grabber kills in them) | 27 (17) | 30 (22) | 11 (5) |
| Blitz's grabber killed by: raid guard / flyer outside raids / survived | 17 / 15 / 8 | 22 / 13 / 4 | 0 (5 in raids, all with the flyer) / 23 / 12 |
| Blitz grabber flights (games) | 0 | 14 (14) | 27 (24) |

Neither lever reaches "no strategy ≥ 30/40". The first fight decides the game: Hawk's guard fires from its post at up to 45 m
(`HkPostRange()`), Blitz's shooter only once within 34 m, so Blitz's first shooter dies a median 12.5 s after leaving its
factory, having fired one burst (27 particles) against the guard's seven. Tools: `$RT/logs/cb6/tools/` (probe.py,
firstfight.py, grabkill.py).

### 4d. Equal opening range, 12-10 (brief-07), N = 10 per start type, lever 1 on, lever 2 off, LOF=1, decay 8 s
Blitz's shooter fires at an armed ground enemy from up to 45 m on a clear line, by the guard's rule (shared `cb_range.txt`).
Binary: the §7 build (facb456's engine, native variable step), as the 12-10 lever probes.

| | lever 1 (4b58490) | lever 1 + 2 (2fea2ce) | **lever 1 + equal range, lever 2 off (6cb550d)** |
|---|---|---|---|
| Hawk / Blitz | 35 / 4 (N=39) | 31 / 9 | **19 / 21** (p = 0.88) |
| south / north wins (p) | 19 / 20 (1.0) | 21 / 19 (0.88) | **37 / 3** (p < 0.0001) |
| per start: quick-A1 / quick-B1 / stock-A1 / stock-B1 | H9 / H10 / H9 / H7 | H9 / H10 / H6 / H6 | **B9 / H9 / B10 / H9** |
| Hawk's first guard wins the first fight: as south / as north | 16/19, 18/20 | 17/20, 16/20 | **15/20, 1/20** |
| range at the first shot at an armed enemy, median: Blitz / guard | – / – | – / – | 41 / 39 m (Hawk north), 33.5 / 33 m (Hawk south) |
| Blitz's first shooter never fired at an armed enemy | – | – | 0/20 (Hawk north), 10/20 (Hawk south) |
| raids (Blitz grabber killed in them) | 30 (22) | 11 (5) | 13 (10) |

**Strategies are even, but the side decides (each strategy wins 18–19 of 20 as south, 1–2 of 20 as north).** Two map effects:
1. **Hawk north:** its guard reaches its post (x = -16, 24 m from its factory) before Blitz's first shooter arrives
   (posted in 16/20). Blitz, crossing near x = -8, sees that post at ~41 m on a clear line, stops and fires first (14/20).
   Firing **down** from the bank edge at a unit in the river bed, the guard puts 59–68 of a typical first 81 particles into
   the river bed (13–22 hits; 65 % of its first-fight particles over the 20 games), while Blitz, firing **up**, loses 6 %
   and lands 101 (= the kill). The posted north guard lost all 16 such fights.
2. **Hawk south:** its post is at x = +4, 32 m from its factory behind the Converter detour (94 unsticks in 20 games, north
   5). The guard meets Blitz before it is posted (12/20) and wins 10 of those 12. Blitz, low in the deeper river (topo -6 at
   x = 4 vs -3 at x = -16), has no clear line up the south bank: in 10/20 games it never fired at the guard.
The map itself is nearly mirror-symmetric (|dh| 0.5 m on average); the guards' posts (chosen by `hkPickPost`'s score) are not.
Next steps proposed, not run (the human decides): a shared downhill aim point (aim higher at a target well below the gun,
both teams), then symmetric guard posts. Tools: `$RT/logs/cb7/tools/` (probe.py, firstfight.py with ranges and posts).

### 4e. The same scripts on the new binary (master 13b53de: fixed step 5/1024 s by default + CTaskFire fix), 12-10
N = 10 per start type, same config as §4d (lever 1, equal range, lever 2 off, LOF=1, decay 8). Every game logs
`Fixed simulation step ... source: default (autocolobot mode)` and its `COLOBOT_SEED` (replay: `COLOBOT_SEED=<n> tools/run_cb.sh ...`).

| | §4d, old binary (variable step, ~4,800 fps headless) | **new binary (fixed step, 819 steps/s)** | Fisher p |
|---|---|---|---|
| Hawk / Blitz | 19 / 21 | **10 / 30** (binomial p = 0.002) | 0.06 |
| south / north | 37 / 3 | **14 / 26** (p = 0.08) | < 0.0001 |
| per start: quick-A1 / quick-B1 / stock-A1 / stock-B1 | B9 / H9 / B10 / H9 | **B10 / B10 / H8 / B8** | quick Blitz 10→20 of 20: 0.0004 |
| median game-s quick / stock | 207 / 545 | 145 / 454 | |
| Hawk's first guard wins the first fight, as south / as north | 15/20, 1/20 | 2/20, 8/20 | |
| Blitz shooter out / Hawk guard out (quick, median game-s) | 90.4 / 93.2 | 90.3 / 95.2 | |
| ACFIRE empty / late bursts | – | 0 / 0 | |

**Why it moved:** headless code battles used to run ~5,000 frames per real s (step ~0.0008 game-s); under the fixed step they
run 819 steps per real s (step 0.0049). The scripts run `ipf(1000)` instructions **per step**, so they now get ~6× fewer
instructions per game-second. Hawk's guard picks its post (`hkPickPost`, thousands of `topo()` samples) before it leaves the
factory and now comes out ~2 game-s later (median 93.2 → 95.2 game-s, Blitz's shooter 90.4 → 90.3); quick games go to Blitz every time, at
~145 game-s, on both sides. Proposed, not run: raise the code battle's `ipf()` ~6× (both teams alike) to give the scripts their
old instructions per game-second, then re-probe; balance work from now on on the new binary.

### 4f. The scripts' old instructions per game-second on the fixed step: `ipf() × 7` (brief-08 §3), 12-10
Binary: master d0d7d1a (fixed step + exact game clock). All six programs get the shared `ai/shared/cb_ipf.txt`
(`int CbIpfFactor() { return 7; }`, appended by `install_cb.sh`; `IPF=<factor>` overrides it at install), and every
`ipf(n)` became `ipf(n * CbIpfFactor())` - the same factor for both teams and the referee. **How 7 was chosen:** the §4d
logs (old binary) give the frame count per game-second (`stepsps.py`): 1,488 steps per game-s in the opening (until the
first units leave the factories) = 7.3× the fixed step's 204.8; over whole games 5.9× (quick 6.8, stock 8.2 in the opening).
The opening is where the guard's `hkPickPost` runs, so the opening ratio, rounded down, was used. Config as §4d/§4e.

| | §4d, old binary | §4e, 13b53de, `ipf(1000)` | **d0d7d1a, `ipf(1000 × 7)` (87b6726)** | Fisher p vs §4e / vs §4d |
|---|---|---|---|---|
| Hawk / Blitz | 19 / 21 | 10 / 30 | **7 / 33** (binomial p < 0.0001) | 0.59 / 0.008 |
| south / north | 37 / 3 | 14 / 26 | **17 / 23** (p = 0.43) | 0.65 / < 0.0001 |
| per start: quick-A1 / quick-B1 / stock-A1 / stock-B1 | B9 / H9 / B10 / H9 | B10 / B10 / H8 / B8 | **B9 / B10 / B6 / B8** | |
| Hawk's guard leaves the factory (quick, median game-s; Blitz's shooter) | 93.20 (90.40) | 95.15 (90.27) | **92.44** (90.26) | |
| Hawk's first guard wins the first fight, as south / as north | 15/20, 1/20 | 2/20, 8/20 | **2/20, 4/20** | |
| ... when at its post at its first shot / when not | 5/24, 11/16 | 0/10, 10/30 | **0/24, 6/16** | |
| guard's burst climb after its first particle, median (`rise.py`, bank shooters) | +4.2° (n=33) | +4.0° (n=20) | +4.1° (n=39) | |
| median game-s quick / stock | 207 / 545 | 145 / 454 | 144 / 444 | |
| reasons | | | ko 29, ko-eco 10, ko-energy 1; 0 script errors; 819 steps/s | |

**Timing is back, the balance is not.** The guard now leaves 0.8 game-s *earlier* than on the old binary, and the side bias is
gone (17 / 23), but Blitz wins 33 of 40, all quick games but one. Blitz fired first in only 1 of 35 first fights and still
wins them. The guard won only when it met Blitz before reaching its post (6/16). At its post it lost all 24 (all 34 on the
fixed step), because from there it fires down at a unit in the river bed. In the deterministic quick first fights the guard
puts **35 of its first 81** particles into Blitz from the north post (37 m) and 62 from the south post (31 m). It dies at
101 Blitz hits after 3 bursts (81 particles; 27 per 0.5-s burst) to Blitz's 5–6 (135–162). Two causes of the misses:
1. A **TrackedShooter's burst climbs ~4.1°** after its first particle (GUN1 lines, `$RT/logs/cb8/tools/rise.py`). Stock
   `CTaskFire` tilts the gun 7.2° for 80 % of a burst. A WheeledShooter's wheels re-set its tilt every step (0 ± 1.3°, 41
   bursts), so Blitz's shots stay where they were aimed. The climb is the same on all three binaries (table). It explains
   the guard's misses, not the shift since §4d.
2. **The aim point is too low for a target below.** Hits count up to ~3.1 m above the target's base (crash sphere 0.75 m
   up, radius 1.125 m, plus the gun's 1.25 m). The ground kills a particle 0.5 m under the surface, *before* its hit test.
   An aim point 0.8 m up, fired downhill, loses much of the burst into the river bed.
§4g tests the shared aim rule for targets below.

### 4g. Shared aim rule for a target below (brief-08 §4), 12-10
`ai/shared/cb_aim.txt`, appended by `install_cb.sh` to both ground shooters (`bzShoot`, `hkShoot`), so both teams aim by one
rule. `AIM=0` at install reverts it, `AIM=2` also applies the climb compensation at every target. **The rule:** when the aim
point is ≥ 2 m under the muzzle, (1) aim 2.6 m above the target's base instead of 0.8 m (the middle of the hit volume, above
the ground kill), and (2) lower the gun by the shooter's own burst climb (`AimRiseDeg`: TrackedShooter 4.1°, wheels 0), so
every emission after the first leaves on the aim point. Blitz's shooter mostly fires up from the river bed, so the rule
mostly changes the guard's shots (how often it fires per team is not logged). Versions, smoked on the deterministic quick
first fights (guard hits of its first 81 particles, quick-A1 north post at 37 m / quick-B1 south at 31 m, −16°): none 35 / 62; (2) only (8b7a0a8) 72 / 48; (1)+(2) at +2.0 m
(771b707) 75 / 54; **at +2.6 m (163946f) 78 / 57**. Smokes: v1 B3/H1, v2 B3/H1, +2.6 B2 (quick); 0 script errors.
Probe: 163946f, same config as §4f, N = 10 per start type.

| | §4d, old binary | §4f, `ipf × 7` | **§4f + aim rule (163946f)** | Fisher p vs §4f |
|---|---|---|---|---|
| Hawk / Blitz | 19 / 21 | 7 / 33 | **16 / 24** (binomial p = 0.27) | 0.047 |
| south / north | 37 / 3 | 17 / 23 | **20 / 20** (p = 1.0) | |
| per start: quick-A1 / quick-B1 / stock-A1 / stock-B1 | B9 / H9 / B10 / H9 | B9 / B10 / B6 / B8 | **B10 / B10 / H8 / H8** | stock Hawk 6 → 16 of 20: 0.004 |
| Hawk's first guard wins the first fight, as south / as north | 15/20, 1/20 | 2/20, 4/20 | **9/20, 8/20** | 17 vs 6 of 40: 0.013 |
| ... at its post, south / north | 5/8, 0/16 | 0/8, 0/16 | **6/7, 1/13** | south 0.001 |
| guard's hits of its first 81, quick-A1 (north, posted) / quick-B1 (south) | | 27–42 / 59–63 | **76–81 / 57–59** | |
| raids (Blitz grabber killed) | 13 (10) | 5 (3) | 10 (10) | |
| reasons; median game-s quick / stock | | ko 29, ko-eco 10, ko-energy 1; 144 / 444 | ko 35, ko-eco 5; 144 / 447 | |

**The aggregate is back near the old balance, with even sides, but by start type, not by play.**
- **Quick games are Blitz's, 20 of 20, in both probes.** The quick first fight is deterministic and the guard loses it on
  rate, not aim. North it now lands 76–81 of 81 (was 27–42), but in every quick first fight it gets **3 bursts off to Blitz's
  6** (quick-B1: 5), and 81 particles can't make the 101 hits a kill takes. Both fire 0.5-s bursts with the same `xxShoot`
  code, so the guard loses the time between bursts (turning a tracked chassis, aiming, its loop). Not measured yet.
- **Stock games are Hawk's, 16 of 20** (was 6). The south post's fight at ~41 m now goes to the guard (6/7; was 0/8). In 10
  Hawk wins, a raid then kills Blitz's grabber (Hawk won all 10 such games).
- The rule costs the unposted south guard in quick-B1 ~2 hits (60 → 58; the target is below, at 31 m). The north post still
  loses its fights (1/13): quick-A1 on rate, and stock-A1 after 2 bursts to Blitz's 4.
- **Caveat: games within a start type are near-replicas** under the fixed step (openings identical whatever
  `COLOBOT_SEED`): all 10 quick-B1 end at 143–144 game-s, 8 of 10 stock-A1 at 442–447. Counting games with the same start,
  winner and end (±3 s) once, the 40 games are 13 distinct outcomes (§4f 19, §4e 15, the old binary's §4d 28). The p-values
  above assume independent games, so they are optimistic.
- Symmetric guard posts (brief-08: only if the side bias persists): not needed by the side count (20 / 20). The posts still
  differ in their first fights (south posted 6/7, north 1/13).

### 4h. Burst timing (brief-09 §3, log-only), 12-11: the guard backs off after every burst but its first (a bug since 6cb550d)
`ai/shared/cb_btime.txt` (both ground shooters; `BTLOG=<n>` at install logs the first n shoot calls per unit, default off):
`bzShoot`/`hkShoot` stamp `abstime()` after each step, one line per call: `CBBT <CBA|CBB> id= n= r= tid= d= t0= turn1=
turn2= chk= aim= fire= a1= a2= av= p0= p1=`. The time between two calls (next `t0` minus this call's end) is the main
loop. Analysis: `$RT/logs/cb9/tools/btime.py -v <logs>` (not in git). Two deterministic smokes (FODELAY=0, master
binary d0d7d1a, branch scripts; outcomes as on 12-10: quick-A1 Blitz 146, quick-B1 Blitz 144):

| quick first fight | Blitz's shooter | Hawk's guard |
|---|---|---|
| quick-A1 (guard at the north post, 37 m) | 6 bursts, one every **0.52 s** (fire 0.503 + aim 0.015 + turn ~0.005; loop 0) | first emission at 99.28 game-s (Blitz 99.26); bursts at 99.06, 99.78, **1.00 s gap**, 101.30; dead before a 4th |
| quick-B1 (south guard, off its post, 31 m) | 3 × target above its +10° gun → 1-s back-off each, then 5 bursts at 0.52 s | bursts at 100.00, 100.95, **2.80 s gap** (1-s back-off, then driving back into 34 m), 104.30; dead ~107 |

The firing itself costs both units the same: fire 0.503 s, aim 0.015 s when the elevation holds (0.2–0.3 s for the first
burst, 1 rad/s), turns ~0 when stationary. A tracked chassis is not slower here.

**Cause (a debug game logging the guard loop's branches confirmed it was no threat/drive branch): a regression in
`cb_b_guard.txt` since 6cb550d (12-10, brief-07, "log-only firstshot lines").** The shoot result is handled by one if/else
chain, and the log-only block was put at its head:
`if ((r == 1 or r == 5) and !firstArmed and hkIsArmed(tc)) {log} else if (r == 6) … else if (r == 4) … else { hkBackOff(tp); }`.
After the first logged burst, every burst that fired (r = 1) falls through to the last `else`: **`hkBackOff`, 1 s reversing away
from the target, after every burst but the guard's first**, in every game since 6cb550d. Blitz's shooter nests its firstshot
log inside `if (r == 1 or r == 5)` and is fine. Before 6cb550d the guard's chain was `if (r == 1 or r == 5) {...} else if (r == 6)`.
So the probes of §4d, §4e, §4f and §4g all ran with it; §4c and earlier did not.

**Fix (proposed here; applied 12-11 by brief-10 in 3da60a8, results in §4j):** nest the log as Blitz does (restores the guard's behaviour of
before 6cb550d). Measured in a scratch copy (not in git), FODELAY=0, the same two deterministic games:
- quick-A1: the guard fires 5 bursts, one every 0.50 s, against Blitz's 5; Blitz's shooter dies; **Hawk wins, ko at 293**
  (all 20 quick-A1 games of §4f/§4g: Blitz at ~146).
- quick-B1: the guard fires 5 bursts in a row and kills Blitz's shooter at 103.7 (Blitz fired none: three back-offs from a
  target above its gun); **Hawk wins, ko at 601** (§4f/§4g: Blitz 20/20 at 143–144).
- Expected: quick games go to Hawk, stock games were already Hawk 16/20 (§4g), so the balance moves back toward Hawk (§4c's
  pre-bug probes: Hawk 31–35 of 40). A 40-game probe with the fix (+ the first-order delay) measures it (~75 min).

### 4i. Seeded first-order delay (level rule 9, brief-09 §4): 40 games, 12-11
Scripts eba75d4 (= §4g's + rule 9 + the log-only burst timing, off), **with the guard bug of §4h still in**. Binary master
154dc1c (unseeded games seed from OS entropy: all 40 logs `Random seed: COLOBOT_SEED=<n> (from entropy)`, 40 different seeds).
LOF=1, decay 8 s, `ipf × 7`, AIM=1, FODELAY on, N = 10 per start type; 0 CONCURRENT, 0 script errors. The 80 delays: 0.03–2.97 s,
mean 1.41. Each game replays with `COLOBOT_SEED=<its seed>` (checked on one game, even on the d0d7d1a binary).

| | §4g (12-10, no delay) | **§4i (rule 9)** | p |
|---|---|---|---|
| Hawk / Blitz | 16 / 24 | **21 / 19** (binomial p = 0.87) | Fisher vs §4g 0.37 |
| south / north | 20 / 20 | **25 / 15** (p = 0.15) | |
| per start: quick-A1 / quick-B1 / stock-A1 / stock-B1 | B10 / B10 / H8 / H8 | **B7 / B5·H5 / B5·H5 / H8** | quick Blitz 20 → 12 of 20: 0.003 |
| distinct outcomes (start, winner, end ± 3 s; single linkage) | 13 | **20** | |
| ... with end ± 0.5 s (the referee's tick) | 22 | **35** | |
| largest groups of near-replicas | 10, 8, 7 | 5, 5, 5, 4 | |
| Hawk's first guard wins the first fight | 17 / 40 | 23 / 40 | 0.26 |
| reasons; median game-s quick / stock | ko 35, ko-eco 5; 144 / 447 | ko 38, ko-eco 2; 171 / 454 | |
| raids (Blitz grabber killed) | 10 (10) | 18 (16; Hawk won all 16) | |

**The delay decides the first fight where the openings used to be identical, through whether the guard is on its post:**
- **A1 starts (Hawk's guard posts north):** in 8 of the 11 games where Hawk's first order came later than Blitz's, its guard
  met Blitz's shooter before reaching its post (its first burst at 29–34 m) and won the first fight and the game (8/8). In the other 12 games (all 9
  where Hawk's order came first, and 3 with Hawk later by only 0.30–0.99 s) the guard was on the north post and Blitz won
  all 12. Hawk wins, Hawk later vs earlier: 8/11 vs 0/9, Fisher p = 0.001. This matches §4g's "north post loses" (1/13 there).
- **quick-B1 (south guard, never on its post in a quick game):** Hawk won the 5 games where the two orders came within
  −0.36…+0.92 s of each other, Blitz the 5 with a larger gap. A post-hoc split of 10 games, so a hypothesis only.
- **stock-B1:** Hawk 8/10, no pattern with the delay.
- Pooled, the team whose first order came later won 26 of 40 (A1 17/20, B1 9/20).

Games are no longer replicas, but outcomes still come in a few modes: 20 distinct of 40 at ± 3 s, with ends clustered at
141–149, 193–198, 315–318 and 444–458 game-s. The p-values treat games as independent, which still holds only loosely. All of
this ran with the guard bug of §4h. With the fix, posted guards fire every 0.5 s, which may change the north post's results (not tested).

### 4j. The guard fix (brief-10): 40 games, 12-11 — Hawk 35 / Blitz 5
Scripts **3da60a8** (= §4i's + the guard fix of §4h), binary master 154dc1c (40 different entropy seeds), LOF=1, decay 8 s,
`ipf × 7`, AIM=1, FODELAY=1 (rule 9 on), N = 10 per start type, rounds alternating starts; 0 CONCURRENT, 0 script errors.
Smokes first (FODELAY=0): quick-A1 Hawk ko 288, quick-B1 Hawk ko 187. Both matched the scratch fix line for line through the first fight
(64–66 CB lines), then split on the seed (12-11's scratch games ended 293 / 601); the guard fired 5 bursts back to back in both.

| | §4i (bug, rule 9) | **§4j (fix, rule 9)** | p |
|---|---|---|---|
| Hawk / Blitz | 21 / 19 | **35 / 5** (binomial p < 0.0001) | Fisher vs §4i 0.001 |
| south / north | 25 / 15 | **23 / 17** (p = 0.43) | |
| per start: quick-A1 / quick-B1 / stock-A1 / stock-B1 | B7·H3 / B5·H5 / B5·H5 / H8·B2 | **H7·B3 / H9·B1 / H9·B1 / H10** | quick Hawk 8 → 16 of 20: 0.02; stock 13 → 19: 0.04 |
| distinct outcomes (± 3 s) / (± 0.5 s) | 20 / 35 | **22 / 35** | |
| reasons; median game-s quick / stock | ko 38, ko-eco 2; 171 / 454 | ko 39, ko-eco 1; 278 / 466 | |
| raids (Blitz grabber killed) | 18 (16) | 24 (22; Hawk won 18 of the 18 games with a raid kill) | |

Back to the pre-bug balance (§4c: Hawk 35/39 and 31/40), as §4h expected. The first fight, with **trades** (both first units
lost within 1 s, the referee's tick: a mutual kill) split out (`$RT/logs/cb10/tools/ff2.py`, not in git; the old firstfight.py
counted a trade as a guard loss):

| Hawk's guard at its first burst | games | guard wins | trade | Blitz wins | game: Hawk / Blitz |
|---|---|---|---|---|---|
| off its post (meets Blitz's shooter at 30–34 m) | 16 | **16** | 0 | 0 | 16 / 0 |
| on the north post (A1) | 13 | 1 | **12** | 0 | 9 / 4 |
| on the south post (B1) | 7 | **6** | 1 | 0 | 7 / 0 |
| never fired (Blitz opened at 44 m on an off-post guard; 3 stock-B1 with no first fight) | 4 | 3 | 0 | 1 | 3 / 1 |

- **The north post no longer loses** (0/13 outright losses; with the bug 0/12 wins). It trades: both units fire every 0.5 s
  from 35–43 m, their first bursts within 0.5 s of each other (−0.45 … +0.10 s), and both die on the same tick. The south post still wins outright (6/7;
  Fisher vs north 1/13: p = 0.001), so the posts still differ, but the game-level sides are even (23/17) because Hawk wins
  most trades too (9/13).
- **Why the guard wins every off-post fight and the south post: the shooter's gun can't aim above +10° of its own body**
  (stock `SetGunGoalV`, old_object.cpp; down to −70° with this project's mod, but these fights use −11 to −16°). Seed replays with
  `BTLOG=40` (all 4 with the original's winner and end to 0.1 s; 3 identical in every CB line, the quick-A1 one up to ~270 s) show every one of Blitz's shoot calls returning 2 (target above the
  gun → 1-s back-off), while the guard fires 5 bursts in a row downhill:
  - off-post (quick-B1 seed 1735260532, stock-A1 641226014): Blitz's shooter is nose-down on the slope (pitch −1.6 … −4.9°), the guard 30–33 m
    away and above it;
  - south post (stock-B1 935092256): Blitz's shooter is pitched −16 … −25°;
  - north post (quick-A1 1371417871): both near level (Blitz +4°, guard −11°), both fire 5 bursts at 0.5 s: a trade.
  Blitz's first shooter fired no burst at an armed enemy in 20 of 40 games.
- **After a trade** Hawk's second unit fights at home: in stock games its second guard (out 7–9 s after Blitz's second shooter)
  meets that shooter off post and wins (as above), then raids; in quick games its second unit is the flyer, which wins 4 of 7
  quick-A1 trades. Blitz's 5 wins: 4 after trades (3 quick-A1, 1 stock-A1 ko-eco), where Blitz's next shooter killed Hawk's flyer and
  then its grabber, plus 1 quick-B1 where Blitz's shooter opened at 44 m on an off-post guard, which engages only within 34 m.
- Rule 9's delay no longer decides A1 games (§4i: Hawk 8/11 when its first order came later, 0/9 when earlier; now 7/9 and 9/11).
  The fixed guard also wins off its post when it is caught early (d = −1.09 … +1.64 s). All starts: 15/17 vs 20/23 (p = 1.0).
- Outliers (replay with `COLOBOT_SEED=<seed>`): Blitz wins quick-A1 108110307 (280), 1539384330 (275), 555486296 (286), quick-B1
  1492330129 (143), stock-A1 1941043787 (643, ko-eco); long games quick-B1 2022900651 (731: Blitz kills Hawk's guard, flyer and
  grabber, Hawk's second flyer then picks off four Blitz shooters) and stock-A1 1209345997 (676).

Tables: `$RT/logs/cb10/probe-{tables,distinct,delay,firstfight,ff2}.txt`, list `cb10/probe.list`, replays `cb10/replay-bt.txt`.

**Proposed re-tests (brief-10 §3: Hawk 35/40 is past the 30/40 mark of 12-10; not run, the human decides):**
1. **AIM=0 with the fix** (40 games, ~70 min). The aim rule acts only on a target ≥ 2 m below the muzzle. In all 4 replayed
   fights that is the guard firing down (−11 … −16°); Blitz fires level or up. So it now helps only Hawk, and it was adopted while the guard was
   crippled (§4g). Expected: more of the guard's downhill particles miss (§4d, before the rule: 65 % of a posted guard's into the
   river bed), mostly at the south post and off post. It leaves the +10° limit alone, so Blitz still can't answer from below.
2. **The 45-m opening range** decided 1 game here (the quick-B1 above). A symmetric rule (the guard opens at 45 m off its post too)
   would favour Hawk. 34 m for both brings Blitz's shooter closer and lower, likely more target-above-gun calls. Low expected
   effect; second, if at all.
The asymmetry that decides most games is the +10° limit for the unit below, which neither re-test touches. Strategy options
(AI changes, human's call): Blitz's shooter (a) holds on its own bank and opens at 45 m when the guard comes over (Hawk-like:
changes Blitz's character), (b) on a target above its gun drives to a flatter line instead of straight back, (c) crosses where
the posts can't see it.

### 4k. Blitz handles the slope (brief-11, the human's option (c) of §4j): 40 games, 12-11 — Hawk 29 / Blitz 11
**The change** (`ai/cb_a_shooter.txt`, one rule, `SLOPE=0|1` at install, default 1). When `bzShoot` returns 2 (target above
the gun's +10° body-relative limit) at a ground target, the shooter no longer backs straight off for 1 s. It drives to the
nearest-in-time firing spot instead (`bzSlopeSpot`). The search covers rings of 14, 20, … m around the target, up to the
range − 3 m (34 m for buildings, 45 m for armed units with the open range), at 24 bearings. A spot qualifies when the gun can
reach the target from it, with the elevation the gun needs ≤ +6° body-relative at the centre and at ±2 m on four sides. The body
pitch for that check comes from the terrain (`bzPitchAt`, the engine's `FloorAngle`: wheels 0.75 m ahead and 1.0 m behind). The
spot must also be ≥ 3 m from where the shooter stands, have no building within 7 m, and have a clear line of fire (`lofClearLine`).
Spots are ranked by the estimated drive time (`bzGoTime`: 5 m/s forward plus the turns at 144°/s, 2.5 m/s in reverse for a spot
within 10 m behind). `bzSlopeGo` drives there for at most 8 s. It stops early at any point within range where the gun can reach
and the line is clear, and returns 1 = firing position, 2 = timeout, 3 = target gone. With no spot, the 1-s back-off runs as
before. After 3 drives in a row at one target that still end in r = 2, one back-off runs. Flyers are unchanged. The log lines are `CBSLOPE id= n= tid= tc= d= me= p=
spot= r= el= go= tt=` / `… none` / `… end= dur= at= p= d=` (12 per unit), plus `slope= sfound= snone= sreach=` on the 30-s line.
`cbotcheck` passes all six programs with SLOPE=1 and SLOPE=0.

Smokes (FODELAY=0, `BTLOG=40`, 1 game each): the first version ranked spots by distance, so it chose spots behind the shooter and reversed
to them (quick-B1: its first shooter died 12 m into a reverse drive). With the drive-time ranking, quick-B1's first shooter (r = 2
at 32 m, pitch −4°) drove 15 m forward in 3.6 s, arrived pitched +23° and fired at 20 m (before: 0 bursts); Hawk still won
(ko 292). quick-A1: Blitz ko 272 (a north-post trade, no r = 2).

**Probe:** scripts **5447dc8**, binary master 154dc1c, same settings as §4j (FODELAY=1, LOF=1, decay 8 s, `ipf × 7`, AIM=1,
40 entropy seeds, N = 10 per start type, rounds alternating), 0 CONCURRENT, 0 script errors.

| | §4j | **§4k (slope rule)** | p |
|---|---|---|---|
| Hawk / Blitz | 35 / 5 | **29 / 11** (binomial p = 0.006) | Fisher vs §4j 0.16 |
| south / north | 23 / 17 | 15 / 25 (p = 0.15) | |
| per start: quick-A1 / quick-B1 / stock-A1 / stock-B1 | H7·B3 / H9·B1 / H9·B1 / H10 | **H7·B3 / H6·B4 / H10 / H6·B4** | |
| Blitz wins with Blitz north (B1 starts) / south (A1) | 1 / 20, 4 / 20 | **8 / 20**, 3 / 20 | B1: 0.02; A1: 1.0 |
| Blitz's first shooter fires at an armed enemy | 20 / 40 | **30 / 40** | 0.037 |
| … per start (qA1 / qB1 / sA1 / sB1) | 10 / 4 / 5 / 1 | 9 / 7 / 7 / 7 | B1 starts 5/20 → 14/20: 0.01 |
| distinct outcomes (± 3 s) / (± 0.5 s) | 22 / 35 | 23 / 36 | |
| reasons; median game-s quick / stock | ko 39, ko-eco 1; 278 / 466 | ko 37, ko-eco 3; 285 / 439 | |
| raids (Blitz grabber killed) | 24 (22) | 20 (15; Hawk won all 15) | |

First fight (trade = both first units lost within 1 s, `ff2.py` as in §4j):

| Hawk's guard at its first burst | games | guard wins | trade | Blitz wins | game: Hawk / Blitz |
|---|---|---|---|---|---|
| north post (A1) | 15 | 1 | **14** | 0 | 12 / 3 |
| north, off its post | 5 | **5** | 0 | 0 | 5 / 0 |
| south post (B1) | 5 | 2 | 0 | **3** | 2 / 3 |
| south, off its post | 14 | 9 | 1 | **4** | 10 / 4 |
| south, never fired | 1 | 0 | 0 | 1 | 0 / 1 |

- **The needle moved on one bank only.** With Blitz north and attacking down onto the south bank (B1), its first shooter now
  wins 8 of 20 first fights (§4j: 1 of 20). The south post lost 3 of 5 (§4j 0 of 7, p = 0.045), and off-post guards
  failed to win 5 of 19 first fights (4 lost, 1 trade; §4j 0 of 16, p = 0.049). A first fight won by Blitz decides the game: 7 of 8. A1 (Blitz south, attacking the
  north bank) did not change: the north post still trades (14 of 15), and Hawk's second unit then wins at home (11 of 15 trades
  overall). Hawk wins all 17 games whose first fight the guard won.
- **Slope drives:** 37 searches (33 at armed units, 3 at grabbers, 1 at a building), a spot every time (0 none). 31 reached
  a firing position, 0 timed out, 6 died on the way. Spots were a median 18 m away (6–27 m), with a median estimated drive of 3.9 s.
  Reached / searched by start: quick-B1 10 / 10, stock-B1 10 / 11, stock-A1 8 / 12, quick-A1 3 / 4. On the north bank (A1) the
  best spot was often 6–9 m *behind* the shooter (reversing at 2.5 m/s in the guard's fire): stock-A1 213614, 7 m back, died on arrival;
  quick-A1 214210, 9 m back, died on the way. In B1 the shooter meets r = 2 in the river bed, nose down (pitch −5 … −17°).
  Its spots are 11–27 m away: across the bed to the foot of the south bank, where it arrives pitched up +12 … +27° at 13–22 m
  from the guard (15 drives), or west along the bed (4 stock-B1 drives: stopped early after 2.5 s, pitch +12°, 41 m). stock-B1 213959 stopped
  early after 1.2 s at pitch +7.9°, fired and traded.
- First-order delay (rule 9) still decides nothing: Hawk 13/17 when its first order came later, 16/23 when earlier (p = 0.73).
- Outliers (replay headless with `COLOBOT_SEED=<seed>`, §4l): Blitz wins quick-A1 193665190 (272), 1944361959 (273), 635081631
  (414); stock-B1 Blitz wins in 317–516 s; quick-A1 568618465 Hawk 185 (the off-post guard kills Blitz's first shooter on a
  9-m reverse drive).

Tables: `$RT/logs/cb11/probe-{cbresult,tables,distinct,delay,firstfight,ff2,slope}.txt`, list `cb11/probe.list`; tools
`cb11/tools/slope.py` (searches, spots, drive ends, the first shooter's firstshot), `sight.py` (which crossing lines a post can
hit), `spots2.py` (the spot model on the engine's floor triangles).

**Next option (brief-11 §3: proposed, not run; the human decides).** Hawk still wins 29/40, and the A1 half is unchanged. That half
is decided by the north post's trade, not by the slope: Blitz's first shooter already fires in 16 of 20 A1 games.
1. **(Recommended) Attack the north bank from out of the post's sight**, in A1 only, and keep this rule. `sight.py` (crossing
   lines at fixed x that a post can hit within 45 m along a clear line): the north post (−16, 30) sees 11 of 31 points at x = +20 and
   none at x ≥ +30. The south post (4, −30) sees 5 of 31 at x = −40 and none at x ≤ −50; the map is not symmetric. A shooter that crosses at x ≈ +30
   reaches the north plateau out of the guard's fire. It then meets the guard on level ground at a range it picks, or the guard
   comes off its post to it. North off-post guards won all 5 of their first fights here, but in 4 of them Blitz's shooter had
   the target above its gun; on level ground the duel is even (the north-post trades). Cost: a longer route (estimated, not
   measured: ~25 m and ~5 s more). The B1 route would need x ≤ −50, further still, so A1 only.
2. **Hold its own bank and fire at 45 m** when the guard comes over (Hawk-like, which changes Blitz's character). In A1 the north guard
   stays on its post, so the game would wait for Hawk's flyers and raids. Second.
3. Smaller, within this rule: no reverse drives to a spot in the guard's line of fire (A1: 5 of 16 drives died on the way, short
   reverses among them). This might save a few A1 first shooters but leaves the trade.

### 4l. Seeded replays on screen (12-11, Chief request after the human's watch): a UI game is a different game, but a fixed one
The human watched the three "worth watching" seeds of §4j with `DISPLAY=:0 UI=1` on §4j's scripts (3da60a8). None replayed
the probe's game: 2022900651 quick-B1 (probe: Hawk 731) → Blitz ko 187; 1371417871 quick-A1 (Hawk 287.4) → Hawk 286;
1735260532 quick-B1 (Hawk 188.2) → Blitz ko 147. Headless replays of the same seeds are exact (§4j, 4 of 4).
- **Not the environment.** The UI logs' CBSTART matches the probe's (`ipfx=7 fodelay=1 fomax=3`; LOF, decay and AIM are the defaults
  in both), and the seed line reads `(from COLOBOT_SEED)` with the right seed. Not `colobot.ini` either: the shared savedir's ini
  (audio 0, shadow mapping off) and a fresh default one (audio 100, shadow mapping on) give the same game in both modes.
- **The random stream differs before t = 48.** The first-order delays (rule 9: CBOT `rand()` at t = 48.44, the scripts' first
  `rand()`) differ: 2.966 / 0.302 s headless vs 2.248 / 0.520 s on screen. CBOT `rand()` and the engine's `Math::Rand()` both
  read the C library's `rand()`. Regenerating glibc's stream for the seed (`cb11/tools/randscan`) puts the headless delays at
  call 1,722,787, which matches the engine's own count (`COLOBOT_DETTRACE=1`: 1,722,767 `Math::Rand` calls before that step,
  then 20 in it). The UI game's delays are at call 1,735,586. The other two seeds: +2,362 and −116 calls.
- **Where it parts** (`COLOBOT_DETTRACE=1`, one UI game on a private Xvfb `:93` against the headless game; `cb11/xtrace.sh`,
  `cb11/tools/detcmp.py`):
  - Start-up is identical: the same `rand()` count (4,976 calls by step 11), objects and particles.
  - From **step 12** (t = 0.054 s) the particle state hash differs (positions, speeds or ages), with the same particle count and
    the same `rand()` count.
  - At **step 393** (t = 1.91 s) one particle lives on in the UI game (506 vs 505). From step 394 the UI game draws one extra
    `Math::Rand` per step (the wind jitter that every world particle draws each step). More follow: +9,162 calls by t = 4.9 s
    and +12,767 at t = 48.44.
  - The objects stay identical until **t = 48.75**, the first step after the two different first-order delays.
  So it is the headless mode itself (null graphics device, stub sound that returns channel 0, no window/input), acting through
  the particle simulation. The exact particle path is not pinned yet: that needs a per-particle trace, i.e. an engine change.
- **A UI game is reproducible.** The human's run on `:0` (real GPU, fullscreen 2560x1440) and the Xvfb run (software, 1920x1080)
  give **the same game**: the same delays (2.248 / 0.520), the same losses at 104.1 and 167.2 s, the same `CBRESULT … t=187.2`
  line. Xvfb at 1920x1080 and at 1368x768 match at every step (19,244 steps, 94 game-s: `rand()` count, object and particle hashes).
  The game speed doesn't matter either, headless or UI: headless with `COLOBOT_MAX_FPS=60` (13.7 steps per frame) and with
  `COLOBOT_SPEED=1 COLOBOT_MAX_FPS=60` (3.4 steps per frame) match plain headless at every step (19,533 steps), and UI at speed 1
  matches UI at speed 4 at every step (13,002 steps, 63 game-s).
- **Exact rule until the engine is fixed:**
  - `COLOBOT_SEED=<n> tools/run_cb.sh <start> 1 900` replays a **headless** probe game exactly, on the same binary (154dc1c),
    from the same scripts (the probe's snapshot tree or commit), with the same switches.
  - With `UI=1` the same seed gives a different but fixed game, the same on any display, resolution or speed. So a seed "worth
    watching" must be picked from a **UI** run. The agent can screen seeds with `UI=1` on a private Xvfb (`cb11/xtrace.sh xvfb
    <name> <timeout>`, one game ~1 min); what it sees there is what `:0` shows.
- **Proposed engine fix (not applied; the Chief takes it to the human).** (1) Re-seed `rand()` with the game's seed at the
  mission's first simulation step. That removes start-up differences, but not this one, which happens in-game. (2) Find the
  particle path that differs (a per-particle DETTRACE on Xvfb vs headless, then a code fix), or move the particle system's own
  per-step draws (the wind jitter above) to their own generator, as for the ray particles since worker-08. Then a particle's
  lifetime no longer shifts the game's stream. (2) is the one that makes the UI and headless games the same.
- **Fixed in the engine (12-12, branch `ac/20261212-particle-rng`, worker brief-10), with a corrected cause.** The split started
  before step 1. A windowed game opens a real sound device, and PipeWire's audio converter (`libspa-audioconvert.so`, under
  OpenAL) calls glibc's `random()` 32 times then, after `srand(seed)`. `random()` shares `rand()`'s state, so the windowed
  game's stream ran 32 values ahead with the same counted draws (randscan's +12,799 vs DETTRACE's +12,767). The particles
  created at step 11 then got other values (the hash from step 12), one lived a step longer at 1.9 s, and so on. Headless (stub
  sound) makes no such call (`LD_PRELOAD` trace of every `rand()`/`random()` caller, both modes). The engine now re-seeds
  `rand()` at the mission's first step (start-up draws no longer count), draws every visual effect (particles, glints, camera
  shake, lava vapours) from its own generator (which particles live no longer moves the game's stream), and reaps finished
  tasks on simulation steps only. **Verified on that engine** (`COLOBOT_DETTRACE`, headless vs private Xvfb 1920x1080, same
  binary): seed 2022900651 quick-B1 identical at every step over the whole game (192 s, the same `CBRESULT`); volcano v5-duo
  seed 918525549 identical over the whole game (402 s); quick-A1 972977902 identical to t = 271.5 s and stock-B1 1845497739 to
  t = 509 s. Those two late splits happen between **two headless runs** too: they are run-to-run, not the display. They stay
  with `COLOBOT_FIXED_FRAME`, with ASLR off and with zero-initialised stack variables (open; the worker's result-10 has the
  repro). So on that engine the headless probe game of a seed is the game the screen shows, up to such a split.
  Every seed is a new game there: tables recorded before it don't replay.

### 4m. The Thieves (brief-12, 12-12): 20 games, Thieves 20 / 0 — the heist ends every game within 1 min 41 s
The strategy and the engine facts are in §3. Binary 154dc1c (master), FODELAY=1, headless, entropy seeds.
- **Development smokes** (1 game each):
  - v1 (9.5 m behind, `goto()`) and v2 (the same distance, own steering): quick-CB, both lost (Hawk 125, Hawk 263). Every
    `grab()` failed with ERR_MANIP_NIL, even from "exactly behind": I had read the engine's units as metres; the slot is
    0.8 m behind the centre and the reach ~1.5 m.
  - v3 (4 m behind, geometry logged): quick 5/5 Thieves (thefts at 63–83 s, after 4 tries in 4 of them).
  - Stock 0/3 (Hawk 271, Hawk 661, Blitz 271). Each failed 12 tries, for two reasons:
    - The victim's short stops, with the thief right behind, made it back into the thief; its factory builds failed with
      err 124/130.
    - With no PowerStation the thief's one cell ran down, and it stopped dead at t ≈ 259.
  - v4 (= `cb_c_base.txt` as committed): wait for 2.5 s of standing still, shadow 10 m back, keep ≥ 0.6 of the cell while
    there is no PowerStation. Stock 3/3 and quick 1/1.
- **Probe** (`$RT/logs/cb12/probe.list`; the snapshot `cb12/tree-v4` = fec8497's `codebattle/`), N = 10 vs Hawk + 10 vs Blitz,
  sides alternating:

| start | opponent | Thieves play | N | Thieves won | theft at (game-s) | KO at (game-s) | snatch tries |
|---|---|---|---|---|---|---|---|
| quick-CB | Hawk | south | 3 | 3 | 80.7, 82.9, 81.4 | 99.1, 101.1, 99.1 | 2, 3, 2 |
| quick-BC | Hawk | north | 2 | 2 | 64.8, 72.9 | 83.1, 91.1 | 2, 3 |
| quick-CA | Blitz | south | 3 | 3 | 82.2, 81.4, 81.8 | 100.1 ×3 | 2 ×3 |
| quick-AC | Blitz | north | 2 | 2 | 65.5 ×2 | 84.1 ×2 | 2 ×2 |
| stock-CB | Hawk | south | 2 | 2 | 60.4 ×2 | 79.1 ×2 | 2 ×2 |
| stock-BC | Hawk | north | 3 | 3 | 66.1 ×3 | 84.1 ×3 | 2 ×3 |
| stock-CA | Blitz | south | 2 | 2 | 60.4 ×2 | 79.1 ×2 | 2 ×2 |
| stock-AC | Blitz | north | 3 | 3 | 66.1 ×3 | 84.1 ×3 | 2 ×3 |

- **Totals:**
  - Thieves 20/20: vs Hawk 10/10, vs Blitz 10/10, south 10/10, north 10/10.
  - Every game was a KO 20 s after the theft: the robbed team had no armed unit yet. No shot was fired, and no
    `script error` or `CONCURRENT:`.
- **How the games went:**
  - Stock: the opponent doesn't matter. The game ends before either opponent's first factory order, and Blitz's and
    Hawk's first 80 s are the same. So the 10 stock games are 2 games: Thieves south and Thieves north.
  - Quick: the victim walks away from the first snatch ("moved"). In 2 of 10 games it walks away from the second too.
  - Quick vs Hawk: the guard was on order (ordered at ~64 s) but never got its cell.
- **Pickpocket variant** (`THTARGET=2`: loose cells and the PowerPlant's cell only, the enemy grabber left alone), 2 smokes, both
  lost:
  - quick-CB: stole the loose cell by the enemy base at 28.1 s and was home at 44.1. Its first shooter was powered at
    147 s. After a real fight (north-post trades from 156 s) Hawk won by KO at 382.5.
  - stock-CA: no cell to take within the 150-s limit. The heist ended at (1, 23), the Thieves' build-up started at
    238 s, and Blitz won by KO at 314.3.
- **For watching:** the heist is a short chase, then a checkmate, the same every time. The thief crosses the river,
  tails the grabber around its base, misses once, then snatches. No shot is fired. The options to make it a longer show
  change Blitz's or Hawk's AI or the Thieves' plan, so they are proposals for the human:
  - the victims defend: keep their back away from an enemy grabber;
  - a Thieves-vs-Thieves mirror;
  - a heist only after the enemy's first armed unit is out, so the theft cripples rather than ends the game.
- **Seeds to watch** (UI games screened on the private Xvfb, `$RT/logs/cb12/xshow.sh` → `cb12/xtrace/show-<start>-<seed>`;
  4 screened, 4 won by the Thieves; as §4l says, each UI game differs from the headless game with the same seed):
  - **quick-BC 1545470561**, Thieves (north) vs Hawk. The thief misses twice: the grabber drives off at 32 s, and again
    at 59 s. The third try snatches the cell at its base (10, -47) at 72.9 s, and Hawk is KO'd at 91.1 s.
  - **quick-AC 136422249**, Thieves (north) vs Blitz. The thief misses once at 32 s and snatches at 65.9 s. It gets home
    with the cell at 83.1 s, one second before Blitz is KO'd at 84.1 s.
  - Watch on `:0`: `cd codebattle && WATCH=1 DISPLAY=:0 UI=1 COLOBOT_SEED=1545470561 tools/run_cb.sh quick-BC 1` (or
    `… COLOBOT_SEED=136422249 tools/run_cb.sh quick-AC 1`).
  - Alternates, each one miss then the snatch: quick-CB 1947461493 (Thieves south vs Hawk, 81.3 s / KO 99.1) and
    quick-CA 1683265117 (Thieves south vs Blitz, 82.2 s / KO 100.1).
  - Headless replay of a probe game: `COLOBOT_SEED=<seed> WAIT=3600 tools/run_cb.sh <start> 1 900`, with the seed from
    the log's `Random seed:` line.

### 4n. The out-of-sight A1 crossing (brief-11 option 1, the human's "b", 12-12): 4 smokes, all lost — not adopted
§4k proposed that Blitz's shooter, as the south team (A1), cross the river where Hawk's north guard post (-16, 30) can hit
nothing within 45 m (x >= +30, `cb11/tools/sight.py`), to stop the north-post trades. Built as `bzRoute()` in
`cb_a_shooter.txt` (drive along our plateau to (x, -27), across on the line to (x, 29), then at the target as before;
`CROSS=0|1`; patch kept at `$RT/logs/cb12/cross-v2.patch`, **not committed**). Smokes on 154dc1c, FODELAY=1:
| version | start | crossing x | winner | what happened |
|---|---|---|---|---|
| v1 | quick-A1 | 33 | Hawk 189 | Hawk's guard left its post (it engages anything within 70 m of its BotFactory, `HkLeash()`), drove to the bank edge (1, 25) and shot down at our shooter in the river at (33, 14), whose line was cut by the bank (CBLOF); our first shot (41 m) did not save it |
| v1 | stock-A1 | 33 | Hawk 450 | the same: guard at (2, 25) off its post, shooter killed in the river at (33, 12) |
| v2 | quick-A1 | 52 (75 m from the enemy factory) | Hawk 368 | out of the leash, but the north bank east of x ~ 45 is steep (topo 3.5-6.5 m at y = 30-34): each shooter took ~80 s to reach its foot at (54, 26), never climbed it, and Hawk's flyer killed both |
| v2 | stock-A1 | 52 | Hawk 613 | the same (crossings of 81 and 80 s, both shooters killed at (60, 16-18)) |
- **Why it can't work as stated:** "out of the post's sight" is not out of the guard's reach. The guard leaves its post for
  any target within 70 m of its factory, which covers the river up to x ~ 47 (quick factory (-17, 55); the stock one stands about there too: v2's waypoint
  came out at the same x = 52), and beyond that the north bank is too steep for a WheeledShooter. A shooter in the river is always
  below the guard at the bank edge (the +10° gun limit and the bank cutting its line, §4j/§4k).
- So the 40-game probe was not run (4/4 smokes lost, two clear mechanisms). Options left for A1 are in the run report.

### 4o. Round 4 (12-22): the builders drive themselves and stop waiting; a fourth team, Rush

The human, 12-21: "explore more battle modes ... a Rush team", "the builders have weird pauses", "they bump into
buildings". Tools first: `COLOBOT_UNITTRACE=1` (engine, log only: one `ACTR` line per bot per 0.1 game-s, one `ACHIT`
per collision), `tools/pauses.py <log>` (a builder's time by activity, every standstill), `tools/duel_batch.py`
(seeded batches on the page's WASM engine under Node, ~7 s a game; `--score <dir>` re-reads a batch).

- **Where a builder's time went** (seed 1001 quick-A1, Blitz, 280 s): standing 54 %. `wait` for a machine 57 s,
  `goto()` searching its path 30 s, `goto()` turning on the spot at its target 25 s, the arm 18 s, `build()` 13 s.
- **`ai/shared/cb_drive.txt`** (`DRIVE=0|1` at install): `drGoto(p)` replaces `goto(p)` in the three bases. It steers
  while it rolls, rounds every building, item and bot as a circle along the tangent, docks on the building's own axis
  and stops where `goto()` would; stuck or out of time it hands over to `goto(p)`.
- **`ai/shared/cb_eco.txt`** (`ECO=0|1`): `ecProduce()` does one job per pass instead of a fixed list with a wait at
  each machine: ore into a free Converter or staged beside it, the next ore / Titanium / cell fetched while a machine
  works, the unit's cell brought ~11 s after the order. With an enemy armed unit about and none of ours with a cell,
  the cell waits at the door, and the builder does not flee while a unit is in or at the factory (`EcoAlarm()`).
- **Units**: `cb_lof.txt` `lofAround()` rounds a building in the way (they steered straight at their point).
- **Rush** (side letter R, tag `CBR`, saves `*-RA, AR, RB, BR, RC, CR`): Blitz's base with `BzRush() 1` and Blitz's
  shooter with the enemy's builder as first target, both written by `install_cb.sh` (`cb_r_base.txt`,
  `cb_r_shooter.txt`). Quick start: no PowerPlant first; Titanium into the factory, a TrackedShooter, the loose cell,
  powered at 45 s (Blitz 85 s). Stock start: no loose cell, it opens as Blitz. `RUSHOWN=1`: the builder gives its own
  cell (works, powered at 158 s against 250 s, but the builder then cannot move and blocks the unit's way out: off).

| seeds 1001-1010, both sides | before (b643f00) | after |
|---|---|---|
| builder standing, quick / stock game | 54-56 % / 63-68 % | 22-27 % / 37-46 % |
| builder collisions per quick game | ~26 | 0-5 (loose ore or Titanium touched) |
| first shooter powered, quick / stock | 92 s / 255 s | 85-88 s / 251 s |
| Blitz vs Hawk (N=40) | 8 / 32 | 24 / 16 (quick alone 18 / 2) |
| Thieves vs Blitz and Hawk (N=40) | 20 / 20 (12-12) | 0 / 40: the thief needs a builder that stands still |
| Rush vs Blitz, Hawk, Thieves, quick (N=20 each) | — | 6 / 14, 10 / 10, 7 / 13 |
| Rush vs Blitz, Hawk, stock (N=20 each) | — | 10 / 10, 6 / 14 |

Before the defence rule Rush won all 40 quick games against Blitz and Hawk (the builder dead at 75-90 s).

**Replays.** The shooters lead their target by `t.velocity`, also when it is a building; the engine flagged a building's
velocity "not a number" and left the stored value as it was, so the aim depended on the memory's history and the same
seed gave different games when several ran at once. Fixed in the engine (`script/scriptfunc.cpp`: velocity 0 for a
thing that cannot move). Seed 1001 quick-A1 is now Blue (Blitz) by KO, referee `t=514.7` (was 275.4);
`DRIVE=0 ECO=0` at install does not bring the old game back since Duel 504 (the units' `lofAround()` and the alarm
rule have no switch at install; `LofAvoid()` and `EcoAlarm()` in the blocks).

### 4p. Round 5 (12-22): the thief tailgates, the builders answer; a winged rush, Skyrush; Hawk opens with a flyer

- **The thief** (`cb_c_base.txt`, `thTail()`, `THTAIL=0|1`): it no longer needs a builder that stands still for 2.5 s.
  It holds 2.7 m behind the victim's cell slot and takes the cell during any stop (the arm needs 0.67 s; the engine
  wants the thief within 45 deg of the victim's rear axis, 0.5-2.5 m away). Beside or in front of the victim it circles
  to the rear; with the victim's rear against a building it waits `ThLurkD()` + a seeded 0-2 m in front of it and
  gives up after `ThLurkMax()` s out of sight. With a charged cell at home the first unit comes before the PowerPlant.
  Tailgating alone: Thieves 16 of 16 against Blitz and Hawk, the theft at 42 s.
- **The builders' answer** (`shared/cb_eco.txt` `ecGuard()`, `EcoGuard()`, `GUARD=0|1`): with an enemy grabber within
  25 m of home the Titanium goes into the factory and a unit is ordered at once, the loose cell is taken into the claw,
  and the builder backs into its factory's door (4.2 m: nothing fits behind it) until the hull is out, then hands the
  cell over. Robbed with a cell in the claw it puts that into its own slot (`drop(EnergyCell)`; the arm works without
  energy). Stock start, no factory yet: it backs against its Converter. The thief's waiting distance decides the
  pairing (30 quick games each, Thieves' wins): 7.5 m 30, 8.5 m 29, 9.2 m 23, 10 m 8; the default is 8.6-10.6 m, seeded.
- **`drDock()`** (`shared/cb_drive.txt`): a builder that arrived beyond its dock on the building's axis drove into
  the building for ever (stock games without a winner). It now goes round.
- **Skyrush** (side letter W, tag `CBW`, saves `*-WA, AW, WB, BW, WC, CW, RW, WR`): Rush with a WingedShooter
  (`BzRushCat()`), programs written by `install_cb.sh` (`cb_w_base.txt`, `cb_w_shooter.txt`, `cb_w_flyer.txt` = Hawk's
  flyer with `HkFlRush() 1`: no rally, the enemy's builder first). Over the enemy's base at ~63 s, the builder dead at
  64-68 s (the tracked Rush: 87-90 s). A ground gun cannot aim above +10 deg: with no answer Skyrush won 80 of 80.
- **The answer to a flyer** (`ecAirAlarm()`, `EcoAir()`, `AIR=0|1`): an enemy WingedShooter seen (its hull shows
  ~21 s after its order): the next unit is a WingedShooter with Hawk's flyer program, no first-order delay, and with
  a powered enemy flyer within 70 m the builder keeps moving between two points behind home (a flyer leads a moving
  target badly). Thieves and Rush have the alarm too but lose to Skyrush every time: their one cell is spent.
- **Own battery on the stock start** (`RUSHOWN=1`, off): not possible in this engine. The arm puts a cell into another
  bot's back only from within 45 deg of its rear axis and 2.5 m; there the builder stands in the factory's only exit
  (door 3.5 m wide between walls), and a bot without a cell cannot move or be pushed. From beside the door the reach is
  2.8-2.9 m. A WingedShooter cannot lift off inside either (roof). The cell does arrive (unit powered at 156 s).
- **Hawk on the quick start**: its first unit is ordered before its PowerPlant (`HkGuardFirst()`, `HAWKFIRST=0..3`)
  and is a flyer; a flyer with a burst left does not land to recharge with an enemy ground gun within 48 m of the pad
  (`HkPadGuard()`, `PADGUARD=0|1`; it was shot on the pad). Hawk's wins of 20 against Blitz / Thieves / Rush / Skyrush:
  after the PowerPlant 2 / 5 / 6 / 17, a guard at once 6 / 6 / 6 / 0, a flyer at once 4 / 20 / 11 / 9.

| quick start, seeds 1001-1010, both sides (N=20) | before (5d7cfb2) | after | south / north | median first kill |
|---|---|---|---|---|
| Blitz vs Hawk | 18 / 2 | 16 / 4 | 8 / 12 | 122 s |
| Blitz vs Thieves | 20 / 0 | 9 / 11 | 11 / 9 | 130-161 s |
| Hawk vs Thieves | 20 / 0 | 20 / 0 | 10 / 10 | 110-118 s |
| Blitz vs Rush | 14 / 6 | 17 / 3 | 11 / 9 | 87 s |
| Hawk vs Rush | 10 / 10 | 11 / 9 | 11 / 9 | 78-81 s |
| Rush vs Thieves | 7 / 13 | 11 / 9 | 11 / 9 | 88-147 s |
| Skyrush vs Blitz | — | 3 / 17 | 7 / 13 | 112 s |
| Skyrush vs Hawk | — | 11 / 9 | 7 / 13 | 67 s |
| Skyrush vs Thieves | — | 20 / 0 | 10 / 10 | 84-92 s |
| Skyrush vs Rush | — | 20 / 0 | 10 / 10 | 64 s |

Stock start (N=20 for the first three, N=10 for the rest): Blitz 3 / Hawk 17; Thieves 0 of 60 against Blitz, Hawk
and Rush, every game a KO at 303 s without a shot: the heist finds the builder at its Converter, and at home the
Thieves' own builder then carries one ore between its staging point and its Converter from 197 s until its cell is
flat (open). Rush and Skyrush have no loose cell there and play Blitz's opening: Blitz 5 / Rush 5, Hawk 8 / Rush 2.

**Replays.** 80 quick games (Hawk's four pairings) played 5 at a time and again 8 at a time: the same referee line in
all 80. Seed 1001 quick-A1 is now Blue (Blitz) by KO, referee `t=249.3` (was 514.7).

### 4q. Round 7 (12-22): the Thieves' builder no longer carries one ore to and fro on the stock start

- **The bug** (`cb_c_base.txt`, `thGetTitanium()`): on the stock start the Thieves lost every game (60 of 60) by KO at
  303 s without a shot. Their builder's cell is under 0.45 after the PowerPlant (the heist's drive), so the
  PowerStation comes next, through the old blocking chain. `cb_eco.txt`'s pass had loaded the Converter 12 s before;
  the chain took the ore staged beside it, and at the Converter `drop()` returned 106: the finished Titanium still lay
  in it. The ore stayed in the claw, `grab()` could not take the Titanium, the next call put the ore down in front of
  the Converter, where the next `grab()` took it again. That went on until the cell was flat (~285 s).
- **The fix**: ore already in the claw goes on to the Converter instead of being put down; when the Converter does
  not take it, the ore is put down 7 m beside the Converter's front (`cb_eco.txt`'s staging place) and the Titanium is
  taken. One log line: `CBC team=<n> converter full: ore put aside`.
- **Stock start, seeds 1001-1005 on both sides, N=10 per pairing:** Thieves vs Blitz 0 → 5, vs Hawk 0 → 5, vs Rush
  0 → 5. Now the PowerStation is built at 239 s and the first unit ordered at 298 s.
- **All 15 wins are as south, and none is a fight.** As north the Thieves' builder is shot at ~302 s by a unit powered
  at 267 s: their first order comes ~115 s after Blitz's (the heist's 29 s, then the PowerStation before the first
  unit). As south they win by KO at 326 s because the north team's builder stalls: after a `grab()` at the PowerPlant
  that takes nothing, it takes the Converter's Titanium and drives round the Converter in collision from 271 s until
  its cell is flat (trace: unit 2001, `stock-CA`, seed 1001). That is in the shared `cb_eco.txt` / `cb_drive.txt`,
  used by every team, and was left alone here: this round changes the Thieves' games only.
- Quick start, 20 pairings x seeds 1001-1010: 199 of 200 referee lines as before; `quick-CR` seed 1005 (a Thieves
  game) ends by `ko-eco` at 524.6 s instead of a wipe at 511.6 s, same winner.

### 4r. Round 8 (12-22): the builders' stock-start stall, the two sides made alike, no heist on the stock start

Baseline = round 7's programs (`675c6a6`). All 20 pairings x seeds 1001-1010, quick and stock, 400 games each time,
with `COLOBOT_UNITTRACE=1`; `tools/stalls.py` lists each builder's end, its collisions, long carries and long stands.

- **The stall** (40 of 200 stock games: the north team against Thieves as south, every seed; the builder's cell flat at
  ~312 s, KO without a fight). Not a matter of the side's geometry: the builder's own cell crossed the PowerStation's
  limit (0.28 with a unit waiting) at the moment it had taken the unit's charged cell out of the PowerPlant; as south
  it was 1 % above the limit at that check, as north 1 % below. The base's old chain (`xxBuild` -> `xxGetTitanium`)
  then put the cell down, fetched ore although the Converter was at work, found the finished Titanium in it at
  arrival (`drop()` = 106), kept the ore, could not take the Titanium, put the ore down in front of the Converter
  and took it again at the next `grab()`. 4q's bug, for every team.
  Fix in `shared/cb_eco.txt` (`EcoPrep()`, `PREP=0|1` at install): `ecServeFirst()` (with the unit's charged cell in
  the claw the unit comes first, whatever our own cell holds) and `ecTiPrep()` (before a base's chain runs: ore in the
  claw goes into the Converter or beside it; no ore is fetched while the Converter works). After: 0 of 200.
- **The staging side.** On the stock start home lies on the Converter's axis (the builder builds it right in front of
  itself), so "the side home lies on" was a rounding error's sign: south staged its ore on the BotFactory's side,
  north on the far side, and was 2.5 s later at every unit. `ecStagePt()`: with home within 1 m of the axis, the
  factory's side. The two builders are now exact mirror images on both starts (their claw events fall on the same
  step once the seeded first-order delay is taken off).
- **Under an enemy flyer** the builder's two run points were laid out by turning the "back" vector (a rotation; the
  bases are mirror images): south ran toward its own factory, north away from it. Now the same world axis for both.
  Blitz vs Skyrush, quick: 17 / 3 -> 19 / 1, south / north 7 / 13 -> 9 / 11.
- **Smaller ones**: `ecBack()` backs off after a Titanium delivery only as far as there is room (a unit of ours
  behind us: `move(-6)` pushed against it for 8 s); the BotFactory's ruin (category 606, no name in CBOT) is an
  obstacle in `drScan()`, what lies in it is not fetched (`ecInRuin`), a building spot within 8 m of it is skipped
  (`ecNearRuin`), and a drive never ignores a factory's or a ruin's circle.
- **Thieves on the stock start: no heist** (`ThHeistStock()` 0, `HEISTSTOCK=0|1`): there is no loose cell there and
  the enemy's builder backs against its Converter (0 thefts in 60 games), the trip cost 29 s and a quarter of the
  builder's one cell. First unit ordered at 166 s (was 298 s), as Blitz.

| stock start, N=20 per pairing | before: wins | south / north | no kill | after: wins | south / north | no kill | median first kill |
|---|---|---|---|---|---|---|---|
| Blitz vs Hawk | 3 / 17 | 13 / 7 | 0 | 7 / 13 | 9 / 11 | 0 | 268 s |
| Blitz vs Thieves | 10 / 10 | 20 / 0 | 17 | 13 / 7 | 17 / 3 | 0 | 267 s |
| Blitz vs Rush | 10 / 10 | 14 / 6 | 0 | 10 / 10 | 20 / 0 | 0 | 267 s |
| Blitz vs Skyrush | 10 / 10 | 14 / 6 | 0 | 10 / 10 | 20 / 0 | 0 | 267 s |
| Hawk vs Thieves | 10 / 10 | 20 / 0 | 10 | 9 / 11 | 11 / 9 | 0 | 268 s |
| Hawk vs Rush | 16 / 4 | 12 / 8 | 0 | 12 / 8 | 8 / 12 | 0 | 268 s |
| Hawk vs Skyrush | 16 / 4 | 12 / 8 | 0 | 12 / 8 | 8 / 12 | 0 | 268 s |
| Rush vs Thieves | 10 / 10 | 20 / 0 | 12 | 12 / 8 | 18 / 2 | 0 | 267 s |
| Skyrush vs Thieves | 10 / 10 | 20 / 0 | 12 | 12 / 8 | 18 / 2 | 0 | 267 s |
| Rush vs Skyrush | 10 / 10 | 14 / 6 | 0 | 10 / 10 | 20 / 0 | 0 | 267 s |

"No kill" = a winner although nothing was destroyed. Cell flat with no fight (traces): 40 before, 0 after. On the
stock start Rush and Skyrush have no loose cell and play Blitz's game: the three rows among Blitz, Rush and Skyrush
are the same programs on both sides. The Thieves now open as Blitz too, with their own base program otherwise
(Thieves' wins after, as south / as north: vs Blitz 7 / 0, vs Hawk 6 / 5, vs Rush 8 / 0, vs Skyrush 8 / 0).

| quick start, N=20 per pairing | before: wins | south / north | after: wins | south / north | median first kill |
|---|---|---|---|---|---|
| Blitz vs Hawk | 16 / 4 | 8 / 12 | 15 / 5 | 9 / 11 | 122 s |
| Blitz vs Thieves | 9 / 11 | 11 / 9 | 9 / 11 | 11 / 9 | 154 s |
| Blitz vs Rush | 17 / 3 | 11 / 9 | 17 / 3 | 11 / 9 | 87 s |
| Blitz vs Skyrush | 17 / 3 | 7 / 13 | 19 / 1 | 9 / 11 | 114 s |
| Hawk vs Thieves | 20 / 0 | 10 / 10 | 20 / 0 | 10 / 10 | 110 s |
| Hawk vs Rush | 11 / 9 | 11 / 9 | 11 / 9 | 11 / 9 | 80 s |
| Hawk vs Skyrush | 9 / 11 | 7 / 13 | 9 / 11 | 7 / 13 | 67 s |
| Rush vs Thieves | 11 / 9 | 11 / 9 | 11 / 9 | 11 / 9 | 122 s |
| Skyrush vs Thieves | 20 / 0 | 10 / 10 | 20 / 0 | 10 / 10 | 85 s |
| Rush vs Skyrush | 0 / 20 | 10 / 10 | 0 / 20 | 10 / 10 | 64 s |

Quick: 160 of 200 referee lines as before, the same winner in 189; no game ended without a kill before or after
(one theft-only game before). Stock: 6 of 200 lines as before.

**What the side still decides, and why.**
- *Stock, the same programs on both sides: south 20 of 20* (before 14 of 20, with north 2.5 s late). Both first
  shooters are powered within 0.7 s of each other and meet at the river at ~262 s; in 7 of the 10 seeds the north
  one falls alone at 264-267 s, in the other 3 both fall and south wins a later round; the south one never falls
  alone. (These rows are one sample: with the same programs on both sides the 10 seeds give the same 10 games
  whichever letters play.) The ground is not a mirror image: between 10 and 25 m from the river the north bank lies 0.5-0.9 m lower
  than the south bank at the mirrored point (median -0.86 m at 15-20 m; from the units' own heights in the traces,
  1,208 mirrored half-metre cells; the plateaus the bases stand on are equal). The south unit fires from higher
  ground. Not changed: the relief is the level's (4b).
- *Hawk vs Skyrush, quick: south 7 / north 13* is the seeded first-order delay, not the side: both open with a flyer,
  and the team that orders LATER wins 19 of the 20 games whichever side it plays; team 2 draws the longer delay in 6
  of seeds 1001-1010. (The delays of consecutive seeds are evenly spaced, 0.24 s apart for team 1: ten consecutive
  seeds are a regular sample, not a random one.)
- Blitz vs Skyrush, quick: one game of 20 is still won by Skyrush only as north (seed 1004); units, not traced.

**Left as found** (`tools/stalls.py` on the final batch):
- A shot BotFactory burns for ~15 s, during which the radar sees neither it nor its ruin; a builder sent to rebuild on
  the old spot pushes into it for ~7 s, up to twice (23 cases in 200 stock games, 2 in 200 quick; before 4 and 15:
  the stock games are fights now and factories are shot more often).
- A builder pushes against one of its own units for 3 s or more: 10 cases in 200 stock games (2 before); not traced.
- The pass does not know when the PowerPlant will finish: in the default game (quick-A1, seed 1001) Hawk's builder
  looks 0.1 s before the cell is ready, takes ore to the Converter first, and its second unit is powered 18 s later.
- The thief pushes loose Titanium and the loose cell about in the enemy's yard for 3-7 s (its own driving,
  `cb_c_base.txt`); a robbed builder stands in `goto()` to the end.
- 4 stock games end `ko-energy` after 600-880 s (the units' cells empty, the economy shot): fights, not stalls.

**Replays.** Seed 1001 quick-A1 (the page's default) is now Blue (Blitz) by KO, referee `t=384.6` (was 249.3): the
same game up to the ground fight at 218 s, where both first ground units now fall, then a second round. The picker's
other games at seed 1001: quick-B1, CA, BC, RA, RC, BW unchanged; quick-BR `t=198.2` (was 199.2), quick-WA `t=195.2`
(194.2), quick-WR `t=126.1` (125.1), stock-A1 Red (Hawk) by KO `t=515.6` (was Blue, 700.8).

### 4s. The long map (12-23, brief-38): the bases 170 m apart, ridges and valleys between them

A second level for the same battle, `level/levels/battles/chapter001/level005`, and its saves `saves/long-<start>-<sides>`
(all 20 pairings, both starts). `tools/run_cb.sh`, `tools/duel_batch.py` and the duel page take a `long-...` variant like
any other; the stock map's games are untouched (a stock variant installs byte for byte what it did: md5 of all 17
installed files against the commit before; seed 1001 quick-A1 is still `winner=1 reason=ko t=384.6`).

**The map** (`tools/make_longmap.py` writes relief, resource map and scene from formulas; no stock image is read; the
stock battle planet's textures, sky and water, so the page's look applies as it is). 161 x 161 px at 5 m, water at 8 m.
The north is the exact mirror image of the south (asserted when the file is written); east and west differ.
- Homes at (0, +-85) (stock +-40): 170 m apart instead of 80. Every base object keeps its place relative to home
  (`make_saves.py --map long`: +45 m from the river), so a unit's trip from its factory to the enemy's yard is ~200 m
  instead of ~110: 45 s instead of 25 s for a wheeled shooter (4.4 m/s measured), and ~23 % of a cell instead of ~12 %.
- Plateaus |x| <= 34, |y| 73..141, flat at 12 m with a 9-m bank all round, 2.7 m over the lowland; the power source
  under |x| <= 30, |y| 75..135; Titanium under the Derrick at (0, +-102.5).
- **The middle way** (|x| < ~35): open lowland and a shallow ford. Short, and in full view of the plateau's edge.
- **Two ridges** beside it (x ~ -52 and +52, |y| 30..96, 15-17 m high): too steep to drive over, high enough to stop
  a shot.
- **The west valley** (x -70..-120) behind the west ridge: out of a base's west gate (|y| 104..138), down to its own
  ford, up to the other base's west gate. About twice the middle way, out of sight of the middle way's guns.
- **The east valley**, the same, and the east ridge has a saddle at |y| ~ 58 that a ground unit can cross: a way into
  and out of the middle way half-way down.
- Hills to 35-55 m around all of it. `--preview <png>` draws the map; `--plat <m>` tries another plateau height.

**What the programs needed** (`install_cb.sh`, for a `long-*` variant only, in the installed copies only; `LONGFIX=0`
= none, a control). The programs find nearly everything from their own start and the mirror across the river, so
they carried over: in the first 60 games, with no change at all, every game ended with a result and 0 script errors.
Rewritten, because a stock-map length is written into the program:
1. Hawk's guard chooses its post by what it sees of the ground in front of the base; that ground was "0-16 m from the
   map's axis" (the river). Without the change: `post=-17,85 clear=0/18` (the fallback, 12 m in front of the factory);
   with it `clear=18/18` at the plateau's edge.
2. "Enough cell to drive home": the guard's raid ends at 40 % instead of 30 %, the thief's heist at 40 % / 70 %
   instead of 30 % / 60 % (90 m more to drive = ~10 %).
3. The thief's way out of its own yard: 11 m in front of home (it was `0.72 x home.y`).
4. The builders' thief alarm: an enemy builder within 55 m of home, as on the stock map (`EcoGuardR()` 25 -> 115:
   the number is "the homes' distance less this").
Each is a fixed line; `mapset` stops the install with the line's text if a program no longer has it. Why not knobs
read at run time: a function call costs instructions, and the stock games would move.
Not rewritten (tactics, not lengths): the guard's leash (70 m from its factory: here it ends 30 m short of the river),
the flyers' and the units' thresholds.

**Found on the way, on both maps, not changed:** `bzRecharge()` and `hkRecharge()` call the engine's `goto()` to the
PowerStation, and `goto()` gives up when the station is across the river (trace: `task=goto ph=12` for ~0.6 s, then
nothing). A ground unit that runs low on the enemy's side therefore stands there for good, still "live" above 10 %.
In the page's default game (stock map, seed 1001) Blitz's last unit ends like that at 9 % on Hawk's plateau. A first
version here made Blitz's unit turn home at 22 %: it only stopped firing two bursts sooner, so that was taken out.
The fix is the unit's own driving (as the guard's `hkDrive` or the builders' `cb_drive.txt`): a change to the stock
games, so not made here.

**The plateau's height decides Blitz against Hawk.** On the first relief the plateaus stood 1.2 m over the lowland:
Hawk's guard at the edge then aims at attackers that the shared aim rule (`cb_aim.txt`, "below" = 2 m under the
muzzle) just does not count as below, shoots over them and dies in under 3 s; Hawk lost 24 of 24 games from scratch.
Games at five heights (Blitz : Hawk; quick start 16-20 games, from scratch 8):

| plateau over lowland | 1.2 m | 1.7 m | 2.2 m | **2.7 m** | 3.7 m |
|---|---|---|---|---|---|
| quick | 10 : 10 | 0 : 16 | 3 : 13 | **8 : 8** | 2 : 18 |
| from scratch | 8 : 0 | 6 : 2 | 5 : 3 | **6 : 2** | - |

It does not move steadily with the height (these games are near-replicas that tip as a whole), so 2.7 m is the best
of five tries, not a tuned optimum. (These games had Blitz's unit turning home at 22 %, see above; the final table
below is without that.) It is also the stock plateau's height over the water (2.5 m).

**Balance on the final map** (`duel_batch.py`, the page's engine on Node; quick start seeds 1001-1010, from scratch
1001-1004, every pairing on both sides; 280 games, 0 script errors, every game ended with a result, no timeout):

| pairing | quick, N = 20 | by side (south / north) | from scratch, N = 8 | by side |
|---|---|---|---|---|
| Blitz vs Hawk | 9 / 11 | 9 / 11 | 6 / 2 | 4 / 4 |
| Blitz vs Thieves | 5 / 14 (1 draw) | 7 / 12 | 4 / 4 | 2 / 6 |
| Blitz vs Rush | 17 / 3 | 7 / 13 | 4 / 4 | 4 / 4 |
| Blitz vs Skyrush | 15 / 5 | 11 / 9 | 4 / 4 | 4 / 4 |
| Hawk vs Thieves | 20 / 0 | 10 / 10 | 2 / 6 | 6 / 2 |
| Hawk vs Rush | 20 / 0 | 10 / 10 | 2 / 6 | 4 / 4 |
| Hawk vs Skyrush | 15 / 5 | 11 / 9 | 2 / 6 | 4 / 4 |
| Rush vs Thieves | 20 / 0 | 10 / 10 | 5 / 3 | 3 / 5 |
| Skyrush vs Thieves | 20 / 0 | 10 / 10 | 5 / 3 | 3 / 5 |
| Rush vs Skyrush | 0 / 20 | 10 / 10 | 4 / 4 | 4 / 4 |

- **Sides:** quick start south 95, north 104, 1 draw; from scratch south 38, north 42. No side is favoured (the
  stock map, same engine, quick start, 3 seeds: 30 / 30 overall but Hawk vs Rush 6 / 0 for the south and Hawk vs
  Skyrush 0 / 6; from scratch, 44 games: south 34, north 10). What is left is the engine's order (team 1 moves first)
  and the mirrored base (the factory is on Blue's left and on Red's right).
- **Teams, quick start** (wins of 80): Hawk 66, Skyrush 50, Blitz 46, Rush 23, Thieves 14. On the stock map Blitz
  beat Hawk 6 : 0 in the same seeds; here it is 9 : 11. The Thieves still beat only Blitz (the heist: 14 of 20).
  From scratch Rush and Skyrush are Blitz (one program until the first unit), so those rows are one game three times.
- **Length:** quick start median 158 game-s (stock map 172), longest 526; from scratch median 486, longest 727. The
  longer trip adds ~20 s per sortie, not minutes: the build-up decides the length. 99 distinct outcomes in the 200
  quick games (stock map: 45 in 60).
- One draw (`ko-energy`, long-quick-AC seed 1005): both sides without a unit that can fire.
- On the first relief identical programs mirrored each other to the step from scratch (both first units dead in the
  same instant, again and again): 6 of 80 games ran to the 25-min limit. With the bank it did not happen in 80.

**For the evolution loop** (`tools/evo/evo.py`, branch `ac/20261222-duel-evo`; checked by installing a long game from
that branch's programs with this branch's `install_cb.sh`, level and saves over them: it plays, 0 script errors):
- `evo.py game|install --start long-quick` (or `long-stock`) is all it takes once this branch is merged: `start` goes
  to `install_cb.sh <start>-A1` as it is, and `assemble()` finds the builders by id as before. The level travels in the
  save dir, so the frozen instrument (`BUILD_DIR`) needs no new data.
- For the loop itself, `schedule()` names the starts: add pairings with `'long-quick'` there. The merge changes
  `code_hash()` (it reads `install_cb.sh` and `level/`), so every cached game is played again: merge between runs.
- The flank genes need the map's numbers: `bzApproach()` drives straight from the factory to `(BzFlankX, 12 m short
  of the river)`. Here that line crosses a ridge for every `flankX` on offer. Give it a first leg through the base's
  own gate, `(flankX, |y| = 118)` on its own side, and take `flankX` from -110..-75 or 75..110 (the valleys' floors);
  +-60 is on a ridge, +-140 in the rim's foothills. The east saddle is at `(52, +-58)`.
- `rechargeE` below ~0.25 cannot bring a unit home from the enemy's yard here even once the drive itself works (see
  above: it does not, on either map).

## 5. Run recipe (for the autocolobot agent)

Nothing is installed in the shared datadir. The battle lives in its own `--savedir`
(`$RT/codebattle/save`; PhysFS searches it first). It holds the save, `ai/cb_*.txt`, and the level, so
volcano/Tropica overlays and `~/.local/share/colobot` are untouched. `tools/run_cb.sh` reinstalls the
battle before every game, holds `/tmp/autocolobot-colobot.lock`, refuses while any colobot runs, and uses
nice 10 plus a timeout.

```bash
cd /workspace/autocolobot/codebattle     # on master since e16e68c
tools/cbotcheck/build.sh && tools/cbotcheck/cbotcheck ai/*.txt     # offline compile, no game (the six programs need
#   the ai/shared/ blocks that install_cb.sh appends; installed copies: CB_SAVEDIR=/tmp/cbchk/codebattle/save tools/install_cb.sh
#   quick-A1 && tools/cbotcheck/cbotcheck /tmp/cbchk/codebattle/save/ai/cb_*.txt; IPF=<factor> AIM=0|1|2 also apply here and to run_cb.sh;
#   12-11: FODELAY=0|1 (first-order delay, default on) and BTLOG=<n> (log-only burst timing, default 0 = off) too.
#   12-11 (brief-11): SLOPE=0|1 (Blitz's shooter drives to a firing spot on a target above its gun, §4k; default 1).
#   12-12 (brief-12): the Thieves (C) play <start>-CA|AC|CB|BC (first letter = team 1, south); HEIST=0|1 (the opening heist,
#   default 1) and THTARGET=1|2 (1 = the enemy grabber's cell first, default; 2 = loose/plant cells only), §3 and §4m.
#   Language questions: tools/cbotcheck/cbotcheck --run <file> runs every non-method extern void offline)
# smoke: 1 headless game per side assignment (~0.5-4 min real each)
tools/run_cb.sh quick-A1 1 900; tools/run_cb.sh quick-B1 1 900
tools/run_cb.sh quick-CB 1 900; tools/run_cb.sh quick-AC 1 900     # (12-12) Thieves vs Hawk / Blitz
grep -h "msg: CB\(TEAM\|UNIT\|RESULT\)\|script error\|CScript::" $RT/logs/codebattle/quick-*.log | head -40
# batch: alternate the sides game by game
for i in 1 2 3 4 5; do tools/run_cb.sh quick-A1 1 900; tools/run_cb.sh quick-B1 1 900; done
python3 -I tools/cbresult.py $RT/logs/codebattle/quick-*.log     # winner per STRATEGY, per side, built/blocked
python3 -I tools/factoryblock.py $RT/logs/codebattle/*.log         # factories that stopped after a death at them
WRECK=0 tools/run_cb.sh stock-B1 1 900       # stock wrecks (they stay); WRECK=<s> = another decay delay
# show it: FULLSCREEN at the native mode (AGENT.md rule); the referee directs the camera
DISPLAY=:0 UI=1 tools/run_cb.sh quick-A1 1 900       # AUTOCAM=1 also works but is tuned for the volcano
# a seed replays exactly only in the same mode: headless = the probe's game, UI = another (fixed) game; pick seeds to
#   show from a UI run (private Xvfb, §4l), never from a headless probe
WATCH=1 DISPLAY=:0 UI=1 tools/run_cb.sh quick-A1 1   # real time (game speed 1, default timeout 3600 s): the same game as speed 4 (§4l)
```

- **Headless** = `--resolution 1368x768 -headless`. **UI** = `--resolution <xrandr current mode>` without
  `--windowed`. Both are inside run_cb.sh.
- **Reading the winner.**
  - The line to read is `msg: CBRESULT winner=<team> reason=<wipe|ko|ko-energy|ko-eco|timeout> [kod=…] t=<game-s>
    T1 … | T2 …` (CBSTAT/CBRESULT team parts: `live=` by the rule above, `pw=` powered units = the old live,
    `weak=` armed units below 0.10, `noeco=` grabbers without a Converter).
  - `CBTEAM team=<n> side=<A|B>` maps team → strategy; `cbresult.py` does both.
  - `YOU WIN` = team 1 won and `YOU LOSE` = team 2 won *or a draw*. Trust them only when no CBRESULT
    line exists, because then the referee failed.
  - Exclude games with `CONCURRENT:`.
- **Factories (12-09).** Engine lines `ACFACT t= fac= team= start|err=<370|371> near=…|done id=` (every
  `factory()` call and completion; `near=` lists what stands within 12 m), `ACWRECK … kind=wreck|ruin` and
  `ACWRECK … gone`; referee `CBBUILT`, `CBWRECK`, `CBLOST … dfac=` and `built= wf=` in CBSTAT/CBRESULT; bases
  `CBA/CBB … deliver ti|cell goto= drop= d=`. `cbresult.py` columns: built1/2, blk1/2 (game-s from a failed
  start to the next good one), err1/2, fdead1/2 (units lost within 8 m of their own factory), wf1/2.
- **N.**
  - Smoke first: 1 game per side assignment, quick then stock.
  - Then N = 5 + 5 (A1/B1) per start type as a probe, and 10 + 10 before calling a strategy better.
  - Cost (measured 12-08): quick ≈ 0.5–2 min real per game, stock ≈ 2–4 min; the timeout is 900 s real.
  - 20 games is over an hour, so ask first (AGENT.md guardrail).

## 6. Open questions and risks (status after the first 13 games, 12-08)

Answers first:
1. Grabber hand-offs: **work** (`order` / `unit powered` / CBUNIT in every game).
2. Flyers landing: **not observed yet**. B's flyers never dropped below 0.25 energy before the game ended.
3. Factory doors: **fine**. Units back out of both teams' factories in quick and stock starts.
4. Research: **symmetric**. Both teams log `shooter=1 tracked=1 winged=1` (the `all` cheat; `RfStockResearch()` off).
5. Balance: see §7. N is far too small for a verdict.
6. Runtime errors: **0 `script error`** in 13 games. But see the false KO in §7: an engine-side CBOT read failure.
7. Frame rate: headless ~4800–5600 fps on this tiny map, UI fullscreen ~630. Runs of the same start diverge.
8, 9: unchanged.

The original questions:

1. **Grabber hand-offs.** These copy the stock developer AI: `goto(building.position); drop()` puts
   ore into the Converter, Titanium into the BotFactory or PowerPlant, and a cell into a new bot. That
   AI is marked "TODO: Enable after done debugging" (errmode was left off). Check the `CBA/CBB … order` /
   `unit powered` lines and the CBUNIT count.
2. **Flyers landing.** Do flyers land on the PowerStation / RepairCenter with `goto()` + `jet(-1)`?
   Check `CBB flyer … e=` over time.
3. **Quick saves' BotFactory.** It faces the river (angle 270/90). The door is the factory's local +x
   (`autofactory.cpp:646`), so that is where units exit.
4. **Research.**
   - Both teams' `CBTEAM … researched shooter=1 tracked=1 winged=1` must match. If one team shows 0,
     research is asymmetric (see conflict 2).
   - `RfStockResearch()` relies on the LevelController's script running before the teams' programs in
     frame 1 (map order by id). Verify it with the CBTEAM lines.
5. **Balance is unknown.** A's rush versus B's guard + air could be one-sided either way, and the map is
   only roughly symmetric, so read results per side.
6. **Runtime-only CBOT errors.** The offline checker proves compilation only. A deleted-object access
   (`CBotErrDeletedPtr`) stops a script; grep `script error` / `CScript::Continue`.
7. **Frame rate / instructions per frame.** CBOT runs `m_ipf` instructions per frame per script
   (default 100, `script.cpp:375`). The programs call `ipf(1000)` (referee `ipf(5000)`), so each decision
   finishes in one frame and timing comes from `wait()`/game time, not frame rate. Every loop yields, so
   high ipf costs no CPU while idle. UI (~100–230 fps) vs headless (~750 fps) still changes the physics
   step; compare `fps=` in ACSTATUS.
8. **Vanilla Colobot.** On a vanilla engine the river kills ground units, so A's wheeled rush could only
   shoot across it (the bases are 80 m apart; range is 100 m).
9. **A real CODE_BATTLE.** To run genuine `type=CODE_BATTLE` levels (scoreboard, spectator camera)
   headless, see `patches/codebattle-autostart.diff`: a draft, *uncompiled and unapplied*. It skips the
   start pause and the `all` cheat in autocolobot mode. It is a harness change, not a rule change.

## 7. Results (12-08)

Every game ended with a logged winner. KO = a team had no powered unit for 20 s.

| scripts | game | team 1 | team 2 | winner | reason | game-s |
|---|---|---|---|---|---|---|
| 3485760 | quick-A1 | A | B | B | ko | 246 |
| 3485760 | quick-B1 | B | A | A | ko | 135 |
| 3485760 | stock-A1 | A | B | A | ko | 906 (B's grabber ran dry at t≈200) |
| 3485760 | stock-B1 | B | A | A | ko | 644 |
| 83d2206 | quick-A1 | A | B | B | ko | 406 |
| 83d2206 | quick-B1 | B | A | A | ko | 135 |
| 83d2206 | stock-A1 | A | B | draw | ko | 470 (**false KO**, below) |
| 83d2206 | stock-B1 | B | A | B | ko | 795 |
| 83d2206 | stock-B1, UI fullscreen | B | A | B | ko | 570 |
| 83d2206 | stock-A1, 5 reruns (3 with a debug engine) | A | B | B ×4, draw ×1 | ko | 473 (false KO), 596, 518, 560, 524 |

Bugs:
- **Fixed in 83d2206: grabbers drove their own cell flat.** A grabber empties a full cell in ~200 s of driving, and one
  production job can take that long. Both bases now recharge below 0.5 between jobs and below 0.25 before every trip,
  and log `recharge from= to= dur=`.
- **Open: the false double KO** (2 of 6 stock-A1 runs; never in the 7 other games).
  - From t≈450, every CBOT read of `energyCell` returns `null` for every bot of both teams, in the referee and in the
    units' own scripts.
  - Meanwhile the engine's ACPOS/ACSTATUS show the same bots at 0.75–0.99 energy, and `position` keeps updating.
  - It starts 1–2 s after B's flyer starts its main loop. It is timing-dependent: 0 of 3 debug-engine runs and the
    last release run did not reproduce it.
  - A logging patch for `CScriptFunctions::uObject` is kept outside git
    (`$RT/logs/codebattle/cbdbg-uobject.diff`).
  - Until it is found, read a draw with `live=0` on both teams as suspect. **(Found and fixed 12-09, below.)**

Side bias: team 2 (red, north) won all 4 quick games, whichever strategy it had. The quick save may favour the north
base (N=2 per assignment).

### 12-09: false KO found and fixed; ledge fix; 20-game probe

- **False KO = phantom gun hits on carried PowerCells (engine bug, fixed in ac/20261209-gun-carried, merged here).**
  `CParticle::SearchObjectGun` tested carried objects like free ones. A carried object's `GetPosition()` is its offset in
  the carrier's frame, i.e. near the world origin, which on this map is the river crossing where the fights happen. A
  burst passing near (0,0,0) hit one carried cell per particle: Fragile → `DestroyObject` → its CBOT object marked
  deleted, so every script read `energyCell == null` from then on while the engine still powered the bot. One flyer
  burst took 4–6 cells across the map: a double KO, or a one-sided "KO win" (5 of 6 cells). Backtrace-confirmed
  (`$RT/logs/cb2/cbdbg3.diff`). The fix skips carried objects; with it, a game that recreated the trigger logged 34
  skipped phantom hits and ended normally. `$RT/logs/cb2/tools/falseko.py` flags old logs (3 found: 2 draws + 1 "win").
- **Ledge shots fixed** (`ai/shared/cb_lof.txt`, see §3). Before (LOF=0, N=4): Blitz shooter ground 79% (hits 20%),
  one stock-B1 timed out at 1500 s with every Blitz burst cut by terrain. After (LOF=1, N=4): ground 18% (hits 79%).
- **Probe, N = 5+5 per start type (20 games, LOF=1; 14 on the fixed engine, the other 6 checked free of phantom hits):**

  | start | team 1 (south) | team 2 (north) | winners | median game-s (range) |
  |---|---|---|---|---|
  | quick-A1 | Blitz | Hawk | Blitz 4, Hawk 1 | 250 (149–554) |
  | quick-B1 | Hawk | Blitz | Blitz 5 | 144 (143–551) |
  | stock-A1 | Blitz | Hawk | Blitz 5 | 498 (492–610) |
  | stock-B1 | Hawk | Blitz | Hawk 3, Blitz 2 (1 timeout) | 573 (505–1500) |

  **Blitz 16, Hawk 4; 19 KO + 1 timeout, 0 wipes, 0 draws.** Team 1 won 12, team 2 won 8: no side bias. The old
  "team 2 wins every quick game" was the ledge bug. Blitz's first shooter (stock: arrives ~250 s) now kills Hawk's
  guard as it leaves the factory (~290 s), because Hawk builds a PowerStation before its BotFactory. Hawk wins only from
  the south (stock-B1 3/5). The timeout: Blitz's 9 shooters idle at 8–10% energy around one drained PowerStation while
  Hawk's last grabber hides. Hawk's guard is also often held by its own friendly-fire check (55–57 "blocked" bursts in
  some quick games).

### 12-09 afternoon: wrecks blocked factories (fixed: WreckDecay); Hawk rebalance; 20 games

- **A unit killed inside its own BotFactory blocked that factory for good (stock engine behaviour, confirmed).**
  - A bot killed by gunfire burns for 15 s, then `CPyro::BurnTerminate` turns it into a `Wreck`
    (`OBJECT_RUINmobilew1`, team 0, crash spheres kept, permanent). Explosion kills are deleted instead.
  - A unit waiting for its cell in the factory leaves its wreck 1.0 m from the centre.
  - Then the grabber's `drop()` of the next Titanium returns 106 ("location already occupied"), so no metal
    reaches the factory and every `factory()` fails with 370 ("no metal"), forever.
  - `CAutoFactory` itself never sees the wreck (its metal and vehicle searches skip it).
  - In stock-B1-20261209091210 (decay off), Hawk's guard 2031 was finished at 245 and shot in the factory at 292.
    Its wreck formed at 308.7. Then came 30 failed starts with `near=…,Wreck:2031:1.0`: the factory was blocked
    167 s, until it was destroyed at 494.7.
  - `tools/factoryblock.py` over the 47 older logs: 6 flagged, all Hawk. One was the show game
    (stock-B1-ui-20261209090010). One was the probe's 1500-s timeout (stock-B1-20261209004035: the flyer died
    unstarted at 627, then the grabber lived 873 s more with nothing built). 4 of the 6 also lost a building, so
    the wreck was not the only cause there.
- **Fix: `WreckDecay delay=8` in the level** (engine line, autocolobot mod; stock default = wrecks stay).
  - 8 game-s after a bot wreck forms it shrinks away (`PT_FLDELETE`, 2 s) and is deleted.
  - Building ruins stay.
  - `WRECK=<s>` in `install_cb.sh` overrides it; `WRECK=0` = stock.
  - Simpler options were weighed and decay is the better one:
    - a second BotFactory costs Titanium and time, and it can be blocked the same way;
    - a Recycler needs a working factory first.
    - Decay also clears wrecks on pads and at the crossing.
- **Before/after, 1 game per start, the old Hawk (a38dbb6):**

  | start | decay | team 1 / team 2 | winner | game-s | built 1/2 | blocked s 1/2 | failed starts | lost at own factory 1/2 | wrecks formed / vanished |
  |---|---|---|---|---|---|---|---|---|---|
  | stock-B1 | off | Hawk / Blitz | Blitz ko | 528 | 1 / 3 | **167** / 0 | **30** / 0 | 1 / 0 | 2 / 0 |
  | stock-A1 | off | Blitz / Hawk | Blitz ko | 492 | 2 / 2 | 0 / 0 | 0 | 0 / 1 (its factory was destroyed next) | 3 / 0 |
  | quick-A1 | off | Blitz / Hawk | Hawk ko | 447 | 4 / 3 | 0 / 0 | 0 | 0 / 0 | 6 / 0 |
  | quick-B1 | off | Hawk / Blitz | Blitz ko | 143 | 2 / 2 | 0 / 0 | 0 | 0 / 0 | 2 / 0 |
  | stock-B1 | 8 s | Hawk / Blitz | Blitz ko | 667 | 3 / 4 | 0 / 0 | 0 | 0 / 0 | 6 / 6 |
  | stock-A1 | 8 s | Blitz / Hawk | Blitz ko | 494 | 2 / 2 | 0 / 0 | 0 | 0 / 0 | 2 / 2 |
  | quick-A1 | 8 s | Blitz / Hawk | Blitz ko | 275 | 2 / 2 | 0 / 0 | 0 | 0 / 1 (Hawk's grabber already dead) | 3 / 3 |
  | quick-B1 | 8 s | Hawk / Blitz | Blitz ko | 145 | 2 / 2 | 0 / 0 | 0 | 0 / 0 | 2 / 2 |

  All 13 wrecks in the decay games vanished 8.0 game-s after they formed. No "after" game re-created a wreck in a
  factory while that team's grabber was still alive. Those cases are covered by the 20 games below (0 blocked).
- **Hawk rebalance (ea866fd):**
  - The first guard now comes before the PowerStation (§3). The PowerStation comes after the first unit, or earlier
    if the base is low on energy.
  - The guard holds a post on its bank edge. It was chosen by line of fire: 17 of 18 test lines to the crossing are
    clear. North (−16,30), 22–24 m from home; south (4,−30), 31–32 m.
  - The 70-m leash is unchanged; the post is well inside it.
  - The grabber checks the unit again before dropping a cell (§3).
- **20 games, N = 5+5 per start type (decay 8 s, LOF=1, the new Hawk):**

  | start | team 1 (south) | team 2 (north) | winners | reasons | median game-s (range) |
  |---|---|---|---|---|---|
  | quick-A1 | Blitz | Hawk | Hawk 3, Blitz 2 | 5 ko | 292 (251–425) |
  | quick-B1 | Hawk | Blitz | Blitz 3, Hawk 2 | 5 ko | 306 (302–1206) |
  | stock-A1 | Blitz | Hawk | Hawk 3, Blitz 2 | 4 ko, 1 timeout | 652 (523–1501) |
  | stock-B1 | Hawk | Blitz | Blitz 3, Hawk 2 | 4 ko, 1 timeout | 527 (479–1501) |

  - **Blitz 10, Hawk 10** (the probe: 16/4; Fisher two-sided p = 0.10).
  - Per side: team 1 won 8, team 2 won 12. Each strategy won 4/10 as team 1 and 6/10 as team 2 (binomial
    p = 0.50: no side bias shown).
  - 18 KO, 2 timeouts (both won by Blitz on score), 0 draws, 0 script errors, 0 CONCURRENT.
  - Length: quick 303 game-s median (real 65–303 s); stock 590 (real 122–378 s).
  - Units built per game: Blitz 4.0 (2–10), Hawk 2.5 (1–3).
  - Factory blocked 0 s, failed starts 0, units lost at their own factory 0. `factoryblock.py`: 0 of 20.

  | unit | bursts | hit the ground | hit something |
  |---|---|---|---|
  | Blitz shooter | 7926 | 20.1% | 74.9% |
  | Hawk flyer | 11133 | 62.4% | 37.6% |
  | Hawk guard | 5928 | 47.6% | 49.7% |

  The guard fires about twice as often as in the probe (3006 bursts), but more of it hits the ground (24% then):
  shots from the post travel up to 45 m.
- **Both timeouts were economic dead ends, not wrecks.**
  - Blitz destroyed Hawk's Converter, and a team without a Converter never gets Titanium again.
  - stock-B1-20261209093833: Hawk's last guard sat at 7% energy. `fire(0.5)` needs 10%, so it could not shoot.
    The referee still counted it as live (it counts above 2%). It spun on a failing `fire()`, logging 133,889
    "bursts", because the script ignores fire's return value.
  - Meanwhile Blitz's shooters idled at 6–10% around a drained PowerStation.
  - stock-A1-20261209093215: Hawk's factory was destroyed at 641, rebuilt, destroyed again at 753, and its
    Converter at 755. Its grabber stayed alive.
- Smoke game before the batch (stock-B1-20261209092435, the new Hawk): Hawk won by KO at 714.

### 12-09 evening: stalemate rule (a), energy checks, Hawk 2b; 40 games (brief-04)
- Scripts at f4760cc (branch ac/20261209-stalemate-energy), decay 8 s, LOF=1, N = 10 per start type, 15:03–16:27.
  (4 earlier starts, 23 games, were discarded for guard bugs found in them: raid window open at t=0; the silent
  energyCell runtime error; raids without energy.)

  | start | team 1 (south) | team 2 (north) | winners | reasons | median game-s (range) |
  |---|---|---|---|---|---|
  | quick-A1 | Blitz | Hawk | Hawk 7, Blitz 3 | 8 ko, 2 ko-eco | 183 (143–249) |
  | quick-B1 | Hawk | Blitz | Blitz 8, Hawk 2 | 10 ko | 143 (142–841) |
  | stock-A1 | Blitz | Hawk | Hawk 6, Blitz 4 | 8 ko, 2 ko-eco | 563 (429–631) |
  | stock-B1 | Hawk | Blitz | Blitz 7, Hawk 3 | 4 ko, 6 ko-eco | 448 (304–578) |

- **Blitz 22, Hawk 18; 0 timeouts (was 2/20), 0 draws; ko 30, ko-eco 10 (all Hawk: Converter lost), ko-energy 0.**
- **Team 2 (north) won 28/40 (p = 0.017)**: Hawk's north guard won its first fight in 18/20 games, the south one in 4/20,
  because the fixed detour corner (−17,−30) makes it meet Blitz's first shooter while still driving. `HkDetour()` 2
  (around the blocking building) is the proposed fix, not yet run.
- Raids: 22 (all after a top-up); 16 killed Blitz's grabber, and Hawk won all 16 of those games. Ends: energy 17, shield 5.
- Energy: 6 `noenergy` holds (Blitz shooters), `nofire=0`: no more empty-gun spin.
- Guns: Blitz shooter ground 19% / hit 76%; Hawk guard 27% / 73% (was 48% / 50%); flyer 51% / 50%.

## Files

- `ai/cb_referee.txt`, `ai/cb_a_base.txt`, `ai/cb_a_shooter.txt`, `ai/cb_b_base.txt`, `ai/cb_b_guard.txt`,
  `ai/cb_b_flyer.txt`, (12-12) `ai/cb_c_base.txt` (the Thieves; their shooter `cb_c_shooter.txt` is made at install from
  `cb_a_shooter.txt`): the programs. `ai/shared/cb_lof.txt`: the line-of-fire block both ground shooters
  get at install (not a program by itself); `ai/shared/cb_range.txt` (12-10): the opening range, the same way;
  `ai/shared/cb_flee.txt` (12-10): the grabbers' flee rule, appended to both bases; `ai/shared/cb_ipf.txt` (12-10 eve):
  the instructions-per-step factor (`CbIpfFactor()`), appended to all six programs (`IPF=<factor>` at install);
  `ai/shared/cb_aim.txt` (12-10 eve): the burst-rise aim compensation, appended to both ground shooters (`AIM=0|1|2`).
  `ai/shared/cb_btime.txt` (12-11): log-only burst timing, appended to both ground shooters (`BTLOG=<n>`, default off);
  `ai/shared/cb_fodelay.txt` (12-11): the first-order delay (level rule 9), appended to both bases and the referee
  (`FODELAY=0|1`).
- `level/levels/battles/chapter001/level004/{scene.txt,help/help.E.txt}`: the level.
- (12-23) `level/levels/battles/chapter001/level005/{scene.txt,relief.png,res.png,help/help.E.txt}`: the long map (§4s),
  written by `tools/make_longmap.py`; `saves/long-*/data.sav` by `tools/make_saves.py --map long`.
- `saves/*/data.sav` + `tools/make_saves.py`: the saves (`<quick|stock>-<A1|B1>`; 12-12 also `-<CA|AC|CB|BC>` with the Thieves).
- `tools/install_cb.sh`, `tools/run_cb.sh`, `tools/cbresult.py`: install, run, score.
- `tools/factoryblock.py`: flags games where a factory stopped producing after a unit died at it (new logs: by
  `dfac=` and `near=…Wreck`; older logs: by a heuristic, see its docstring).
- `tools/cbotcheck/{gen_inc.py,cbotcheck.cpp,build.sh}`: the offline CBOT compiler. It links the
  build tree's `libCBot.so`, and its signatures, constants and object class are generated from
  `scriptfunc.cpp` / `cbottoken.cpp`. `--run` executes non-method `extern void` test programs; that
  is how I checked that an array passed to a function is filled only if it already exists.
- `patches/codebattle-autostart.diff`: the optional engine draft.

## 4t. Where the evolved teams' programs live (int13, 12-23)

`codebattle/ai/` holds the hand-written teams as published. The evolution's gene hooks in Blitz's base and shooter
(`BzPlan`, `BzStationAfter`, `BzAirAnswer`, the tower and the rally / flank knobs) are in **`codebattle/evo/ai/`**
(`cb_a_base.txt`, `cb_a_shooter.txt`: the `ac/20261222-duel-evo` copies). `tools/evo/evo.py` installs them over
the stock ones (`install_cb.sh`, `CB_AI_OVERLAY=<dir>`), for every team in an evolved game, Blitz as the opponent
included; `web/build.sh duel` goes through `evo.py install` for the games in `evo/games/`. Why: with the hooks at
Blitz's own values the programs do the same but run a few more instructions, and on the evo branch that moved one
stock picker game (Thieves vs Blitz, seed 1002: 418.5 s for 419.5 s). A change to Blitz's stock programs has to be
carried into `evo/ai/` by hand (`diff codebattle/ai/cb_a_base.txt codebattle/evo/ai/cb_a_base.txt` shows the hooks
alone). The evolved games have no long-map twin (`DUEL_EVO_VARIANTS` in `web/build.sh`).

## 4u. Round 26 (12-23, brief-49): robots that look dumb; the detector `tools/dumb.py`

The human watched two of r18's trial games and saw a builder push against its own new tower for 95 s and a thief stand
beside a free cell without taking it. Both were bugs in the stock programs (the shared files are the same in every tree).

- **`tools/dumb.py <logs or dirs> [--list]`** reads the unit trace (`duel_batch.py --trace`) and lists robots that push
  without moving for more than 3 s, repeat the same failed way (3 pushes at one spot), drive forward and back without
  getting anywhere (armed units), stay beside or follow an enemy robot for more than 20 s without firing or using the
  arm, or stand for more than 30 s (listed apart: mostly units waiting for a cell). A cause = kind, whose robot,
  against what (the ACHIT partner), how it drove. The trace has robots only, no items.
- **The builder's drive (`ai/shared/cb_drive.txt`, `DrSmart()` 1; `SMART=0` at install = before).** The drive dropped
  every circle the goal lies in ("we are going to that building") and every circle the builder stood in when it set
  off. In the fortress game the point in front of the Derrick lay 2.4 m from a tower built beside it, inside the tower's
  3.1-m circle: the tower was no obstacle, the builder drove into it, `goto()` took over and pushed. Now such a circle
  shrinks instead (`drRad`: to just inside the goal; to the body plus our radius for one we stood in). A stuck drive
  backs off and takes the other side, the second time 1.2 m wider, before it gives up (not beside its goal, where no
  way round helps). The side round an obstacle is the one whose tangent leg is free of other circles
  (`drLegFree`). A DefenseTower has a docking rule (3.125 m in front, the engine's hot point): driving at its centre
  from any side made `drop()` fail with error 106 when the slot faced away.
- **The thief (`ai/cb_c_base.txt`, `ThLoose()` 2; `THLOOSE=0|1|2`).** During the heist a loose charged enemy cell
  within 15 m is taken (`thTakeNear`, the shared drive, which stops in front of an item; the tailgate's steering ran
  over the cell and pushed it along) and carried home, unless the builder is within 9 m with its back open. 80 quick
  games per mode (eight pairings, seeds 1001-1010): Thieves 16 wins with the old rule, 28 with the new one, all of the
  gain against Blitz (9 -> 19 of 20). Modes 1 and 2 played the same 80 games.
- **A blocked factory door (`ai/cb_a_shooter.txt` and its `evo/ai/` copy, `BzDoorClear()` 1).** A builder robbed while
  it serves a new unit stays in the door mouth for good. Inside the factory a unit cannot step aside (a wall after
  0.5 m; tried and dropped), so there is no way round: the unit now shoots its dead builder away (4 bursts), waits for
  the wreck to go (about 23 s) and drives straight out (`lofDoorWay` in `cb_lof.txt`). Before, it rammed the builder
  until it was shot in the door (up to 110 s). CBOT trap: a robot that burns is no longer on the radar but its object
  reference is not null yet; find it again by id with `radarall` instead of reading the old reference.
- **Factory ruins (`cb_lof.txt` `lofBuildingR`).** The ground shooters did not know type 606 (RuinBotFactory) as an
  obstacle; a unit from a factory rebuilt beside the ruin drove into it again and again.
- **A goal inside a factory's or a ruin's circle (`cb_drive.txt`).** The stuck drive's three tries were three more
  pushes at the same wall there (builders against a ruin: 5 episodes in 200 games before round 26, 16 with the new
  drive). That case hands over to `goto()` at once, as it always did.
- **A friend in the line of fire (`cb_a_shooter.txt` `bzSidestepFrom`, `BzSideAway()` 1).** The step aside was always
  to the right. A Blitz unit with its own Converter 3 m right of the line stepped into the Converter 60 times in 90 s
  and never fired at an enemy 16 m away. The step now goes away from the friend nearest to the line, and further
  beside a building. Blitz, Rush and Skyrush share this file.
- Logs: `CBDR ... stuck try=` (with `DRLOG=1`), `CBC ... heist take loose id= got= d=`, `CBA unit <id> door blocked by=` /
  `door cleared of= bursts=`.
- Not fixed, the largest cause left: an armed unit on the steep river bank stops to fire, slides 1.5 m back down while
  its motors are off and climbs again (dither); and a unit backing uphill from a flyer (push, touching nothing).

These fixes change game results on purpose: int15's reference lines (`ref-quick.txt`, the long map's, the four evolved
games' times, the live table) do not hold on this branch. New lines, same format, beside the build's logs (not in git, as
the old ones): `/workspace/autocolobot-gfx-build/dumb26/ref/` (`ref-quick-r26.txt`, `ref-long-r26.txt`, `ref-evo-r26.txt`).
The live table is not re-recorded. `SMART=0` at install switches every rule of this round off (drive, thief, door, ruin,
sidestep) but does not bring int15's lines back: 28 of 80 quick games end the same, the others differ from about 170 s
on, already with the drive change alone (cause not traced; the programs are longer, which may shift their timing).
int15's lines come out of int15's files (the 80 quick games of the baseline batch: 80 of 80).

## 4v. Round 28 (12-23, brief-51): the river bank, the unit that stood with a weak cell, the ruin

Round 26's detector left one large cause: armed units going forward and back on the river bank (1,070 s in 200 stock
games). What decides it is in the engine, so the programs now work with it.

- **The engine slides a stopped ground unit on a slope** (`physics.cpp`: along its length at tan(pitch) x 0.9 x 50 - 5
  world units/s for a WheeledShooter, so on anything steeper than 6.3 deg; the first term is halved more than 0.5 m
  under water; a TrackedShooter slides from 15.5 deg). Each bank has two steps. The upper one (10-20 deg, above the
  water, y = 22-30 on the stock map) lies 27-40 m from the enemy's buildings: where a unit stops to fire. It stopped
  nose up, slid 2-3 m back during the turn and the burst, was out of range, climbed in 0.6-s steps and fired again;
  every 4 s the stuck check took that for a rock and added a reverse and a random turn.
- **It holds its place (`cb_a_shooter.txt` `bzStop()`, `BzBank()` 1; `BANK=0` at install = before).** While it stands
  nose up to fire, the motors run forward at (tan(pitch) x 45 - 5) / 20, which cancels the slide. `fire()` and `aim()`
  leave the motors alone; `turn()` stops them, so the hold is set again after each turn and a turn of under 1 deg is
  left out. Only for a WheeledShooter (the constants are its own).
- **A flyer too high for the gun, seen from nose down on a bank:** the unit reversed away from it, which is a reverse
  up the bank at 0.1-1.4 m/s with the nose still down (the detector's "pushes at the bank, touching nothing", and the
  unit "backing uphill from a flyer": one case). Nose down by more than 6 deg it now leaves the flyer alone for 5 s and
  goes on with its next target.
- **A reposition that ends where it began.** `lofReposition()` reads the line to the target, the shot the line to the
  lead point with a raised aim point; they can disagree. Sliding used to end that. A unit that holds asked again
  every 20 ms (134 skips in 30 s), so such a reposition is now followed by one step toward the target.
- **The way home (`bzRecharge()`, `bzHomeDrive()`, `BzHome()` 1; `HOME_=0` at install = before).** The engine's
  `goto()` returns 211 ("too complicated") at once for a long way with the river in it, and the program did not read
  the result: the unit waited 15 s for a charge and asked again, for good. In 200 games 146 such refusals from more than 22 m
  (and 58 with 212, "destination occupied", or 210).
  This is r27's "shooter that stood 236 s": its cell was at 10 %, and a burst needs 11 %. Now the unit steers home
  itself (`bzDrive()`, round a robot or a loose item close ahead), asks `goto()` again from 18 m and, if that fails too, drives onto
  the station.
- **It sets off while the cell covers the trip (`bzHomeNeed()`).** The motors take 0.5 % of a cell per second at full
  speed. Leaving at the old 12 %, a unit ran flat in the river. It now leaves at 8 % + 0.16 % per metre to its station
  (0.22 % for a slower chassis), never under 12 %: 21-26 % from the enemy's yard, about two bursts earlier.
- **Builders and ruins (`EcoRuin2()` 1 in `cb_drive.txt`).** A shot building burns ~15 s, on no radar, before its ruin
  is there. A builder that set off in that time built beside the ruin, and each later delivery ran into it. The
  bases' build loops look for a ruin again on arrival and take the next spot.
- **`tools/dumb.py`:** a unit that keeps its place with the motors while it fires is listed apart (`hold`), not as a
  push; the trace after the game's result is not read (this takes 1 episode, 20 s, off round 26's count).
- `SMART=0` at install switches these rules off too.

200 stock games, the same as round 26's (before = round 26's programs): stuck and aimless 80 episodes in 60 games,
1,442 s -> 17 in 12 games, 193 s. Forward and back on the bank 39 (1,070 s) -> 0; pushing at the bank 20 (181 s) -> 1
(17 s: a TrackedShooter under the bank's edge with its line of fire cut, stepping at the slope); builder into a ruin
11 (96 s) -> 1 (5 s). Left: a builder pushing a loose cell at its factory door (3 episodes, 61 s, one of 48 s); the
blocked door and two units of one team in each other's way (7, 50 s; and once the two drove to and fro in the enemy's
yard, on level ground: 2 episodes, 45 s); a builder against its own robot (3, 14 s). 198 trips home began where
`goto()` had refused: 71 units recharged, 8 were destroyed first, 119 games ended first (a median 15 s later), none
ran flat. Units too weak to fire when the game ended: 103 -> 16. Wins of 80: Blitz 45 -> 36, Hawk 46 -> 49,
Thieves 31 -> 32, Rush 28 -> 38, Skyrush 50 -> 45; 173 of 200 games have the same winner.

- **Found by the video review (`tools/watch`, r27), not by the detector:** a unit on its way home turned back toward the
  enemy 16 m from its station, because the level to go home at falls as the station comes nearer, and came home again
  12 s later. A trip home, once begun, is now finished (`homing`, until the cell is at 60 %). The same review reads a
  unit leaving a fight it is winning, to recharge, as waste: that one is as meant.

These fixes change game results on purpose. New reference lines, beside the build's logs and not in git:
`/workspace/autocolobot-gfx-build/river28/ref/` (`ref-quick-r28.txt`, `ref-long-r28.txt`, `ref-evo-r28.txt`).

## 4w. Round 30 (12-23/24, brief-53): the river crossing; wheels, tracks or legs

The human, watching duels: "the wheeled shooters are useless, they can't get over the river bank and keep spinning in
place there; the teams should build tracked shooters", and on round 28's own "after" game: "two shooters at once are
stuck at the river bank, slipping back". Round 28's detector counted 0 for that game.

- **`tools/dumb.py` kind `cross`, a slow or failed river crossing.** The far bank is the strip between the water and
  the level ground on the enemy's side (stock map 19-31 m past the river's middle, long map the ramp at 62-75 m). An
  attempt begins when an armed ground unit comes up into it and ends on the level ground ("got over"), back below it
  for 5 s ("turned back") or with the unit or the game. Listed when it takes more than 12 s or fails after 6 s, with
  the seconds slid back, with the motor on and no progress, and firing; a table sums every attempt per chassis
  (`--cross` lists them). Round 28's 200 games: 187 such episodes in 110 games, 3,093 s; 46 of 226 attempts got over
  (wheels 24 of 171, median 19.4 s on the bank; Rush's tracked first unit 22 of 55, 9.4 s). The two units the human
  saw (Thieves v Blitz, seed 1004, ids 2014 and 2020, both on the north bank at 194-225 s): 38 s to get over with 13 s
  of sliding, and 46 s without getting over.
- **Why they stopped there.** The bank's upper step is where the enemy's buildings come into range. The first target
  is often the enemy's unit waiting without a cell inside its factory, with the bank cutting the line of fire: the
  unit searched the slope for a clear line, and every turn in place there stops the motors and lets it slide (round
  28's hold covers the burst only).
- **The height map.** Stock map: no line across the dry upper bank is flat enough for a WheeledShooter to stand on
  (it slides from 6.3 deg; every line has 4-10 m steeper than that; the flattest, x = 26-30, peak at 14 deg, the middle
  at 19-24). A TrackedShooter (15.5 deg) can stand anywhere on x = 26-30, a LeggedShooter (29 deg) anywhere within
  |x| <= 38. Long map: the middle ramp is 17-19 deg across |x| <= 36; the side valleys (x about -52, x >= 68) rise
  0-3 deg. A wheeled unit that does not stop climbs all of these at 2.5-3 m/s.
- **Over the bank first (`cb_a_shooter.txt`, `BzOver()` 1; `OVER=0` at install = before).** A unit whose target is not
  an armed robot with a cell does not stop on sloping ground while level, higher ground lies ahead (within 24 m,
  `BzOverShort()` 8 m or more short of the target): it drives on, steering without a stop, until it stands there. The
  same at any target when the bank cuts its line of fire. It gives up when it is being hit (`BzOverHit()`), after
  `BzOverMax()` 12 s or 2 s without progress, and then fights from where it is for `BzOverRest()` 15 s.
- **Where to cross (`BzRoute()` 1; `ROUTE=0` = straight at the target).** More than `BzRouteFar()` 50 m from its
  target the unit reads the ground with `topo()` along the straight line and along parallel lines `BzRouteStep()` 8 m
  apart, up to `BzRouteMax()` 48 m to either side. A line costs its sideways distance x `BzRouteSideW()` 1.5 + the
  metres steeper than its own chassis can stand on (`BzStopDeg()`; twice the tangent under water) x `BzRouteBadW()` 4 +
  `BzRouteGunW()` 20 per armed enemy robot within 45 m of where it comes out on top; a step of more than 50 deg is a
  wall. A line that beats the straight one by `BzRouteGain()` 12 is driven (log `CBROUTE`). It is used about 20 times
  in 200 games and I cannot show that it wins or loses a game: on the stock map the units' own lane is already
  among the flattest.
- **The chassis is a switch** (`BzUnitCat()`, `ThUnitCat()`; `UNITCAT=WheeledShooter|TrackedShooter|LeggedShooter` at
  install, `UNITCAT_A` / `_C` / `_R` / `_W` for one team). The hold on a slope (`bzHoldK()`) knows each chassis. Both
  teams can build a LeggedShooter on both maps as they are.
- `SMART=0` at install switches `BzOver` and `BzRoute` off too.

**The same 200 games, by what the teams build** (0 script errors in every batch; "rules" = the two rules above):

| | Round 28, wheels | Tracks, no rules | Wheels + rules (the default) | Tracks + rules | Legs + rules | Mix + rules |
|---|---|---|---|---|---|---|
| Hawk wins of 80 | 49 | 68 | 54 | 70 | 70 | 56 |
| Skyrush | 45 | 43 | 47 | 43 | 41 | 33 |
| Rush | 38 | 35 | 38 | 37 | 39 | 44 |
| Blitz | 36 | 30 | 30 | 26 | 21 | 30 |
| Thieves | 32 | 24 | 31 | 24 | 29 | 33 |
| Games without a winner | 0 | 0 | 0 | 0 | 0 | 4 |
| Median game, s | 255 | 308 | 252 | 308 | 307 | 253 |
| Attempts at the far bank that got over | 46 of 226 | 49 of 232 | 174 of 189 | 206 of 223 | 216 of 250 | 168 of 187 |
| Slow or failed crossings: episodes / s | 187 / 3,093 | 186 / 2,909 | 7 / 87 | 14 / 193 | 21 / 301 | 11 / 168 |
| Stuck and aimless, s | 193 | 352 | 189 | 330 | 375 | 306 |

"Mix" = Blitz and the Thieves on wheels, Rush on tracks, Skyrush on legs after its flyer. The tracks, legs and mix
columns with rules were played one commit's worth of small changes before the default column (the slope test and the
under-water term of the route), so they compare chassis, not exact programs.

- **Tracks alone do not help**: a tracked unit stops on the bank to fire just as a wheeled one did (49 of 232 got over).
- **With the rules every chassis gets over** (median 3.7-4.7 s on the bank), **but tracks and legs break the balance**:
  3.75 m/s against 5, and Hawk's flyers and guard win 70 of 80, 20-0 against Blitz and against the Thieves.
- **So the default stays wheels** (Rush's first unit tracked, Skyrush's winged, Hawk's guard tracked, as before). Against
  round 28: Blitz 36 -> 30, Hawk 49 -> 54, the rest within 2; Blitz - Thieves 4-16 -> 5-15; the same winner in 178 of
  200 games. Long map: 54 of 63 attempts get up the enemy's ramp (round 28: 1 of 74).
- In the mix the four games without a winner are long-map stock starts with Rush all on tracks (1,500 s, not traced),
  and Skyrush's one legged unit per game reached the far bank once in 80 games.

**Video review** (round 27's `tools/watch` with a prompt that says each shooter should get over the river and asks for
each one's times; a fixed camera on the attacked bank; Thieves v Blitz and Blitz v Thieves, seed 1004; wheels, tracks,
legs; Claude as reviewer, two runs per clip). Every shooter got over in all clips: 2-5 s from the beach to the grass,
legs the cleanest. Left: one wheeled unit takes 10-12 s (trace: 20 s). It is held for 5 s at exactly 0.5 m under water
on the 27-29 deg step at the south bank, x = -21, with the motor full on and touching nothing (the engine halves the
slope's push deeper than 0.5 m; above that it is more than a wheeled motor gives), the rule gives up and rests 15 s,
and the unit fires from the slope. Backing off and going up at a slant made that one 13 s, but over the 200 games
the slow crossings were 8, not 7, so it is not in (`tracks30/followup-slant.patch` beside the batch logs).

Not done: the trip home is not routed and still uses round 28's drive; Hawk's guard and the flyers have neither rule;
the evolution's assembler (`tools/evo/evo.py`) does not write the new numbers yet (chassis is already a gene); the
four evolved games were not replayed; a LeggedShooter's burst rise (`AimRiseDeg`) is not measured.

## 4x. Round 38 (12-24, brief-63): stuck builders under the duel's default rules (flycost, outboth)

With both rules on, 200 stock games had 35 stuck episodes of 10 s or more in 26 games (`tools/dumb.py --list`, kinds
push / repeat / dither / beside / trail). Two causes were builders, and both are fixed; `UNSTUCK=0` at install = as before.

| Cause | Where | Fix |
|---|---|---|
| Under flycost a flyer waits on the ground at its rally point, 20 m in front of the factory. On the stock base that is 1.5 m from where the builder docks at the Converter: the builder pushed into it for 21 s (8 games) | `rules/ai/cb_b_flyer.txt` | `hkPark()`: the nearest flat spot round the rally point clear of every own building and the lane in front of it (stock base: 8 m toward the base's middle); `hkSit()`: it lifts off for a builder heading into it |
| The Thieves' way home from a heist ended with the motors running (`drDrive(.., stop=false)`). A replacement builder (outboth) with nothing to do next rolled on to the map's edge and pushed there, up to 68 s | `ai/cb_c_base.txt` | `motor(0, 0)` at the end of that way (`ThStopHome()`) |

The 200 games after: 19 episodes of 10 s or more in 13 games, none of them a builder; all stuck time 1,419 s -> 861 s.
Wins of 80: Hawk 34 -> 38, Skyrush 40 -> 40, Rush 49 -> 49, Thieves 34 -> 32, Blitz 43 -> 41; 0 script errors; timeouts 2 -> 1.
Left, all armed units: a unit leaving the charging pad pushes into the teammate waiting for it (6), forward and back
at the river bank (6), Hawk's guard against its own PowerStation or RepairCenter (3), a lump of ore pushed along (2),
a factory ruin (1). Also left: a thief and a new builder standing off for up to 85 s (long-quick-RC, seed 1001).

## 4y. Round 39 (12-24, brief-64): armed units that got stuck

The 19 episodes round 38 left were all armed units. Their causes, each read on a trace, and what the units do now
(shared code, the same for every team; `UNSTUCK2=0` or `UNSTUCK=0` at install = as before):

| Cause | Where | Now |
|---|---|---|
| A unit that comes home to a taken charging pad stopped where `goto()` refused it (212), 14 m before the pad on the straight way back to the fight; the charged unit drove out into it (12 s), then the waiting one pushed forward (20 s). The builder did the same 2 m in front of the pad | `shared/cb_lof.txt` `lofPadWait()`, `shared/cb_drive.txt` `drPadWait()` / `drPadGoto()` | It waits 8 m from the pad at a right angle to the line pad - itself, on the side without a building, until the pad is free (40 s at most) |
| The stuck rule backed off 1 s and turned 60-120 deg at random; the next drive step turned straight back, so the unit drove at the same step of the river bank, ruin, lump of ore or standing teammate again (20-50 s) | `cb_lof.txt` `lofUnstick()`, `lofSideTrip()`, called by every drive loop of Blitz's shooter and Hawk's guard | With a thing right ahead or a step in the ground, and in any case the second time at one place, it takes another way: lines 4-20 m to either side (on a bank: straight up it), the one with the gentlest steepest metre, away from the building it stands at; the other side when the first leg ends in something |
| From the pad of its own PowerStation or RepairCenter the guard's way led through the building's tower (3.75 / 2.75 m behind the pad's middle); `lofAround()` knew one circle round the pad's middle, in which the unit stood (38 and 72 s) | `cb_lof.txt` `lofAround()` | On the pad the circle is the tower's |
| Backing off from a flyer overhead (1 s in reverse, again and again) a unit backed into a lump of ore (52 s) or its factory (10 s) | `cb_lof.txt` `lofBehind()`, `bzBackOff()`, `hkBackOff()` | With something right behind it steps to the side |

The same 200 games (`tools/dumb.py --list`, kinds push / repeat / dither / beside / trail):

| | Round 38 | Round 39 |
|---|---|---|
| Stuck episodes of 10 s or more | 19 in 13 games | 4 in 4 games |
| All stuck episodes | 107 in 51 games, 861 s | 75 in 43 games, 412 s |
| Wins of 80: Hawk / Skyrush / Rush / Thieves / Blitz | 38 / 40 / 49 / 32 / 41 | 39 / 40 / 51 / 29 / 41 |
| Script errors, timeouts | 0, 1 | 0, 1 |

Left: three firefights the counter reads as "forward and back" (a unit that backs off from a flyer or an enemy and
comes forward again, firing); one unit between two factory ruins in a 25-minute game (38 s). A wheeled unit still
drives at a bank step twice (16 s on the short map, seed 1003) before it takes the other way: the step is not seen
by `lofUphill()` at the first try. A new unit under a flyer that is too high for its gun backs away in 1-s steps
without firing (20-25 s, `bzBackOff`): 5 of r37's 20 long-map table candidates still show it; it is the fight's
rule, not changed here. Log: `CBPAD id= ... wait at=` and `CBSIDE id= n= at= side= cost=`.

## 4z. Round 32 (12-24, brief-55): movement that evolves, the Phazer, trial rules in the evolution

- **Movement genes** (`tools/evo/evo.py`, table `NEW`). Per attacker: over the bank first or fire from it (`over`,
  `overShort`, `overMax`, `overRest`, `overHit`), where to cross and what a detour may cost (`route`, `routeFar`,
  `routeMax`, `routeStep`, the weights `routeSideW`/`routeBadW`/`routeGunW`, `routeGain`), when to go home (`homeE0`,
  `homeK`). Per team: how far the builder keeps from arriving guns (`fleeR`, `fleeStay`, `fleeMax`, the back slot
  `fleeLat`/`fleeBack`, `fleeMode` 1 = it dodges between two slots, `fleeArm` 0 = it never leaves). The chassis was a
  gene already. **A gene at its default is not written**, so a team without new genes installs byte for byte as
  before (14 of 14 save dirs; int16's reference games 216 of 216 equal).
- **The Phazer** as a fourth role (`mortar`: `variety/ai/cb_v_mortar.txt`, genes `range` and `homeE`), only with
  `evo.py run --phazer`. Off by default and in no release.
- **Score.** A game counts per opponent: win 1, time limit 0.5, loss 0, less up to 0.2 for seconds stuck or on a slow
  crossing (`tools/dumb.py per_team`). Fitness = 0.4 mean + 0.4 share of opponents beaten (stock teams and old
  champions count double) + 0.2 the three worst opponents + novelty. Both maps are in every team's schedule.
  `tree.jsonl` keeps every team ever made with its parents and what changed (`evo.py lineage <id>`).
- **Trial rules in a run:** `evo.py run --rules outboth,towers,flycost --fly <build>,<drain>` (kept in the state dir's
  `rules.json`; `rules/README.md` has the rules). With `towers` a team has tower genes (`towers` 0-2, `tower_after`
  units, `tower_lat`, `tower_back`) and three seeded founders build towers first; with `flycost` the flyer's reserve
  is a gene. Each game record has the tower hits and a kill list (`COLOBOT_KILLLOG=1`, lines `ACKILL`).
- **Tools:** `tools/evo/report.py <run dir>` (champions, genes of founders against the better half, crossings and
  stuck seconds by generation), `tools/evo/towerstats.py <run dir>`, `tools/evo/make_lan.py <built duel page> <out>
  <game.json ...>` (puts exported games on a copy of a page; a game's rules reach the engine through
  `BUILD.variants.env`, read by `autocolobot/web/index.html`), `tools/watch/watch.py --prompt <file>` (the reviewer is
  told what success looks like in this game).
- **What the runs said** (numbers in the round's result file): without a rule all-flyer teams win every generation;
  with the Phazer, Phazer teams and flyer teams trade the top and a single Phazer ends a quick-start game in about
  105 s by shelling the factory and the builder from 45 m; with towers, a tower built first stops a rush, but the same
  team without its towers wins more often (9 against 5 of 20).
- **Stock teams:** not changed. Under flycost (drain x2) they are at 42-58 % with no pairing above 80 % (r24's 200
  games). The Thieves lose the quick start to both rush teams because their builder is away on the heist for 40 s and
  comes home with nothing (the rush robot is armed by then); without the heist they win 9 and 14 of 20 instead of 4
  and 4, but then they are no thieves.

Not done: r31's variety README section is not on this branch (only `codebattle/variety/` was brought over); the
anti-air gun elevation of r24 is not ported; the per-team tune table for `install_cb.sh` was tried outside git only.

## 4zz. Round 40 (12-24/25, brief-65): an evolution on the stuck fixes, the late Phazer, a circle

- **Shared code** (every team). `shared/cb_flee.txt`: the builder also leaves when it is hit, or a thing of ours within
  14 m of it is hit, whatever the range (`flHit()`; each waiting loop keeps the six floats, CBOT has no memory between
  calls; `FLEEHIT=0` at install = as before). It cannot act while the builder is inside `build()`.
  `cb_a_shooter.txt` `bzFinish()`: no enemy builder on the map and the enemy's BotFactory within 75 m: the factory is
  the target and the trip home waits while the cell covers the unit's share of it (`FINISH=0`). 40 games each (20
  pairings, both maps, seed 1001), 0 script errors: finish changes no winner (used 30 times, mean length 305 -> 298 s);
  leaving when hit changes 4 (Hawk 4 -> 7, Rush 10 -> 9, Skyrush 11 -> 9 of 16) and builders lost go 55 -> 63.
- **Trial rule `latephazer`** (engine `common/acrules.h`, not public). `COLOBOT_PHAZER_RESEARCH=0` (the run's): a team
  has the Phazer while a finished ResearchCenter of its own stands; an evolved base builds it after the PowerPlant.
  `=<k>`: the research itself, k x 30 s on a full cell. The duel page must hand the variable on (`web/index.html`).
  Six Phazer teams x 20 games against the stock teams (`tools/evo/phzeval.py`): no rule 79 of 120 with 9 wins under
  2 minutes; k=1 21; k=0 25, where teams that open with a shooter win 10 and 11 of 20 and Phazer-first teams 1.
- **`evo.py`.** Movement genes start at the hand-written values and move by a twentieth of their range
  (`EVO_NEWRANDOM=1` = as round 32); 30 s stuck costs a game's full 0.2. `evo/ai/` has round 39's stuck rules.
  One source for a process's rules (the environment; the duel's defaults when a run names none). `EVO_JOBSFILE`.
- **`tools/evo/circle.py`**: the best teams against each other and the stock teams, every circle of three.
- **Run 4** (`evo/runs/run4/`: flycost, outboth, towers, latephazer; 16 teams, 7 generations, 3,686 games, 0 script
  errors). Three rush teams stand above the rest (wheels that fire from the river bank 84 %, an all-flyer rush 77 %,
  two flyers then a Phazer 75 % of 96 table games). One circle of evolved teams holds on 8 games a pairing:
  a wheeled team beats flyers with towers 6 of 8, which beat flyers-then-Phazers 7 of 8, which beat the wheels 6 of 8.
  Games: `evo/games/evo40-*`.
## 4zzz. Round 42 (12-25, brief-67): the flyers hold their height

Thiago (12-24), of a flyer that keeps going up and down: "jarring, not a good look". Round 41 fixed the volcano
battle's flyer; this is the duel's. One rule for every winged unit of every team: `ai/shared/cb_fly.txt`
(`flHold()`), appended by `tools/install_cb.sh` to the flyers' program (`ai/cb_b_flyer.txt`, under the default rules
`rules/ai/cb_b_flyer.txt`), from which Rush's and Skyrush's flyers, the flyer a team builds against an enemy flyer and
the evolved teams' flyers are made. No engine change.

**Cause.** `hkHold()` had three fixed jet settings: more than 2 m under its height it climbed at 12 m/s (a take-off
carried it to 20-30 m), more than 3 m over it fell at 6 m/s, in between it crept up at 0.75 m/s: a 5 m sawtooth
every 8 s on every straight flight. `turn()` and `move()` set the jet to 0 in this engine, so a step that turned first
flew with no rule. And the engine's `goto()` keeps the program's last jet wish while it looks for its path: a flyer on
its way home rose to 55 m before it came down on the pad.

**Now.** The height aimed at is the program's own (`HkAlt()`, the evolved teams' `alt` gene) less `FlTrim()` (1.5 m)
over the highest of the surface under it and 12 and 25 m ahead (water counts as ground). The jet is in proportion to
the error; from 0.5 m under to `FlOver()` (4.5 m, a river bank's height) over it holds still, so it crosses the
river at the height it left its base with; it sinks at 3 m/s at most and climbs at once; the rule is set again after
a turn, and the jet is 0 before a `goto()`. Not touched: the climb when a target is above the gun, the back-off, the
landings (the engine's and the programs' "down here": full jet), the stay on the pad.
`CALM=0` at install = the three settings as before (12 games end exactly as before); `TRIM=<m>` = another trim.

**Measured** with `tools/flyer_calm.py` (from the unit trace; every moment in the air is a landing or take-off, a
fight, or "on the way"), the 200 stock games under the default rules, 189 flyers and 332 min of flight before:

| | Before | After |
|---|---|---|
| On the way: direction changes of more than 1 m, per minute | 13.5 | **0.0** |
| On the way: up and down, m per minute | 180 | 39 |
| On the way: fastest fall | 6.1 m/s | under 1 m/s |
| Whole flight: direction changes per minute | 5.7 | 1.7 (take-offs and landings) |
| In a fight: direction changes per minute | 3.0 | 0.0 |
| Highest over the ground | 59 m | 17 m |

**The game.** A flyer that holds its height exactly never dips: it fired from 15.4 m in the middle instead of 14.0
(short map; lowest tenth 13.5 for 11.8), ground guns reached it less, and Hawk won 47 of 80 (before 39). With the trim
it fires from 14.0 m (lowest tenth 12.0) again:

| Wins of 80 | Before (= int17) | No trim | **Trim 1.5 m** |
|---|---|---|---|
| Hawk | 39 | 47 | **43** |
| Skyrush | 40 | 39 | **41** |
| Rush | 51 | 46 | **45** |
| Thieves | 29 | 29 | **30** |
| Blitz | 41 | 39 | **41** |

0 script errors, 0 timeouts (before 1), stuck episodes of 10 s or more 3 in 2 games (before 4 in 4), 187 of 200 games
with the same winner. Hawk against Rush went from 8 to 12 of 20; nothing else moved by more than 2.
The stock rules (`COLOBOT_RULES=none`) get the same block, so their installed flyer program is no longer int16's.


## 4zzzz. Round 44 (12-25, brief-69): nobody stands around; the early rush; run 5

**Measured first.** The unit trace (`COLOBOT_UNITTRACE=1`) now says whether a unit has a cell (`ACTR ... e=`, -1 =
none) and, once a game-second, what each base has (`ACOB`: buildings, ore, Titanium, cells). `tools/idle.py <dir>`
counts fighters that stand without a cell, with an empty cell, or with a cell and no job, and what their base did
meanwhile (`--list`, `--min <s>`, `--by team`). Log only: games end line for line as without it.

| | New fighters | Median wait for the cell | Waits over 30 s (games) |
|---|---|---|---|
| Stock teams, 200 games, before | 930 | 61 s | 561 (164) |
| Stock teams, 200 games, after | 768 | 8 s | 19 (19) |
| Run 4's best eight, 40 games, before | 221 | 39 s | 117 (39) |
| Run 4's best eight, 40 games, after | 162 | 10 s | 1 (1) |

**Mends** (programs only: `ai/shared/cb_eco.txt`, the three bases, the evolved teams' base, the flyers' program):
- The cell is made before the unit is ordered (`EcoCellFirst()`; `CELLFIRST=0` at install = as before). The builder
  fetches the cell right after the order and waits with it at the door; while the cell is in the making it waits 8 m
  from the plant (a PowerPlant does not work with a robot within about 4 m).
- A waiting unit comes before the builder's own recharge and before a PowerStation.
- A unit that stands away from the factory, or whose factory or Converter is gone, gets its cell from behind
  (`ecStrayCare()`; 7 of 9 such deliveries worked).
- A flyer waits at the rally point only while a second unit is in the making (`HkRallyMate()`; `RALLYMATE=0`).

Left: a first unit whose start cell the Thieves' thief took (68-102 s: plant and cell have to be made), Hawk's guard
at its post, a Phazer that holds at the bank while an enemy flyer is about, a flyer flat on the ground away from a
station. Stock wins of 80, mends off -> on: Blitz 40 -> 41, Hawk 47 -> 37, Thieves 29 -> 30, Rush 47 -> 49,
Skyrush 37 -> 43; stuck seconds (`dumb.py`) 853 -> 381.

**The early rush.** Run 4's three teams with a first unit before the PowerPlant won 75-84 % of its table. Run 4's best
eight and the five stock teams again, 272 games a table, seed 1001, only the install switches differ:

| Setting | The three rush teams | Rush against non-rush teams | Circles of three |
|---|---|---|---|
| Round 44's mends off | 79 / 71 / 73 % | 44 of 60 | 0 |
| Cell made first, old rally wait | 73 / 75 / 62 % | 35 of 60 | 10 |
| **Kept: both mends** | 52 / 71 / 58 % | 23 of 60 | 8 |
| + `FIRSTCELL=1` (trial, off) | 71 / 77 / 42 %, a non-rush flyer team 90 % | 32 of 60 | 9 |
| + `BUILDSAFE=1` (trial, off) | 52 / 73 / 60 % | 24 of 60 | 7 |

The opening times did not move (rush: first unit powered at 42 s, plant begun at 64 s; others 77 s and 18 s; second
unit about 180 s for all). The defender's first loss moved from 109 s to 203 s (median): the rush used to find units
without cells. So no rule and no new opening. `FIRSTCELL=1` (every team gives the spare start cell to its first unit
before the plant, `EcoFirstCell()`) makes all teams open alike; `BUILDSAFE=1` (no build begun with an enemy gun within
50 m, `EcoBuildSafe()`) saved 8 of 456 builders.

**Run 5** (`evo/runs/run5/`; 16 teams, 7 generations, 3,674 games, rules flycost drain x2, outboth, towers,
latephazer; founders: ten hand-made kinds and run 4's Evo27, 41, 31, 35, 36, 52 under their names:
`EVO_FOUNDERS=<state.json>:<ids>`, new teams are numbered from 100). Table of the best eight and the stock teams,
seeds 1001 and 1337, 544 games, 0 script errors, 96 games a team:

| Team | What it does | Wins |
|---|---|---|
| Evo113 | first unit before the plant; flyers only | 75 % |
| Evo136 | first unit before the plant; two flyers, then Phazers, a tower | 68 % |
| Evo138 "Sky" (champion) | first unit before the plant; two flyers, a Phazer, flyers | 67 % |
| Evo111 | first unit before the plant; two flyers, then tracked guards that raid | 66 % |
| Evo31 "Bank" (run 4) | first unit before the plant; wheels that fire from the river bank | 57 % |
| Evo141 | two flyers, then Phazers | 48 % |
| Evo109 "Column" | wheels and Phazers in turn; a flyer when it sees an enemy flyer | 42 % |
| Evo114 | flyer, tracked guard, flyers | 40 % |

Run 4's table had 84 / 77 / 75 % on top and 33-52 % below. Still open: all four on top open with a unit before the
plant and fly, and Evo113 is over 65 %. Eight circles, all through Column: it loses to every stock team but Blitz and
Skyrush and beats the champion 7 of 8 (its answer flyer shoots the rush flyer down). Column > Sky > Bank > Column
(7/8, 7/8, 6/8). Games: `evo/games/evo44-*`. On a page built by `web/build.sh duel` an evolved game needs its rules
written into the page: `tools/evo/make_lan.py <built page> <out dir> <game.json>...` (without it the browser plays the
default rules and the game differs from Node's).

## 4zzzzz. Round 47 (12-25, brief-72): the builder leaves under fire, answers to the early flyer, the guard's patrol

**The builder leaves when it is shot at** (`ai/shared/cb_flee.txt`, `flFlee2()`; `FLEE2=0` at install = as before).
Before, a builder looked for danger only between two jobs and never during a drive or a 15-second build: of 553 times
under fire it was lost in 52 %, and it stood still for 306 of those seconds. Now:
- A watch runs inside its own driving (`drDrive()` in `cb_drive.txt` asks `flWatch()` every 0.4 s) and before every
  build. It leaves when its shield falls, or when an enemy gun with a cell is in reach and points at it.
- It goes to a friendly armed unit or tower if there is one, else behind its base, in short legs with a turn
  (`FleeLeg()`, `FleeJink()`; `FLEEJINK=<deg>` at install). It comes back when no gun is in reach; a flyer that only
  circles is waited out for `FleeQuiet()` 5 s, a ground gun in reach keeps it away up to `FleeMax()`.
- No build is begun with a gun in reach or a flyer within `FleeBuildAir()` 25 m (`flBuildHold()`).
- The unit trace carries the shield (`ACTR ... sh=`); `tools/builder.py <dir>` counts the times under fire, what the
  builder was doing, how it ended, and Titanium and cells per team-minute (`--by strategy`, `--list`).

| 200 stock games, both sides traced | Before | After |
|---|---|---|
| Builders lost per game | 1.47 | 1.44 |
| Times under fire; lost in | 553; 52 % | 659; 41 % |
| Seconds it stood still under fire | 306 | 144 |
| Times under fire inside a build (lost) | 23 (18) | 16 (11) |
| Titanium / cells per team-minute | 0.72 / 0.33 | 0.68 / 0.31 |
| Seconds away from work per team-game | 14 | 33 |

It saves few builders: a flyer takes 16 shield points a second from a standing builder and 10 from a driving one, a
wheeled gun about 50. The Thieves pay most (cells 0.27 -> 0.23 a minute, 49 s away per game).

**What can hit a flyer** (measured on 200 traced games): a gun on the ground beside the builder never hit the flyer
that attacked it (0 of about 2,900 flyer-seconds within 40 m): the flyer is 15 to 25 degrees up and ground guns reach
about 12. Ground guns shot 17 of 96 lost flyers, all at take-off, on landing or with a flat cell. No ground where
units go is higher than the base, so a shooter placed 35 to 45 m off the base does not reach a flyer over it either.
The answer has to come from the air.

**Answers as genes** (`tools/evo/evo.py`, `evo/ai/cb_a_base.txt`, both flyer programs):
- `repair` (0/1): a RepairCenter once the PowerStation stands and an armed unit of the team has lost 40 % of its
  shield. A flyer under 35 % lands there and flies again at 90 %.
- `airHome` (team, 0-0.7) and `homeSh` (a flyer type, 0-0.7): below this share of its shield a flyer does not leave:
  it goes to the RepairCenter if there is one, else it waits on the ground at the base and fights only what comes
  within 75 m (`HkHomeSh()`, `HkHomeR()`; 0 = as before; stock teams: off).
- `towerFirst` (0/1/2, trial rule towers only): the first tower before the PowerPlant, or as soon as an enemy flyer
  is seen.
Every evolved team already orders a flyer when it sees an enemy flyer and has a spare cell (`ecGuard()`); the `air`
gene only steers later production. A team that rushes has no spare cell, so it gets no answer flyer.

Hand trials, 24 games each against run 5's four top teams (16 on the short map, 8 on the long one), wins:

| Kind | Wins of 24 | Short map of 16 | Long map of 8 |
|---|---|---|---|
| Column with a RepairCenter | 16 | 14 | 2 |
| Column as it is | 15 | 14 | 1 |
| Column, its answer flyer stays home under 50 % | 13 | 12 | 1 |
| Evo141 with a tower once a flyer is seen | 8 | 4 | 4 |
| Column with a tower once a flyer is seen | 3 | 2 | 1 |
| Bank as it is (rushes) | 3 | | |

The long map was lost because the answer flyer won its first air duel with a tenth of its shield, flew on and fell to
the next flyer; with the RepairCenter it is mended and wins the second duel too. The early tower loses: it takes the
cell and the Titanium of the first unit, and once a flyer is over the base the builder cannot stand 15 s to build it.

**The guard's patrol** (`ai/cb_b_guard.txt`, `HkPatrol()`; `PATROL=0` at install = as before): at its post the guard
moves every `HkPatrolStand()` 20 s between the post and two spots `HkPatrolStep()` 12 m along the bank, behind the
edge and clear of buildings. 200 stock games: its longest stand on one spot fell from 814 s to 67 s, stands of two
minutes or more from 19 to 0; Hawk won 39 of 80 (40 without); 197 of 200 games end with the same winner.

**Tools for a run**: `EVO_RUNDIR=<dir>` (the games' temp folder), `EVO_HANDMADE=<dir>` (every `*.json` genome in it
is a founder), `EVO_KEEPTRACE=<dir>` (one game in ten keeps its traced log).

**Run 6** (`evo/runs/run6/`; 7 generations, 16 teams from generation 2, run 5's rules; founders: run 5's best eight
under their numbers and ten hand-made kinds with the new genes, `EVO_HANDMADE`; 634 games of the two tries kept their unit trace).
A first try is `evo/runs/run6a/`: it numbered its new teams from 100 while the kept founders were 109-141, and since
scores are kept by number, two teams of one number shared a score. New teams are now numbered from the next hundred
above every kept founder; the second run reused the cached games. Table of the best eight and the stock teams, seeds
1001 and 1337, 544 games, 0 script errors, 96 games a team:

| Team | What it does | Wins |
|---|---|---|
| Evo113 (run 5's) | opens with a flyer before the plant; flyers only | 80 % |
| Evo207 (hand-made: Sky with a tower) | flyer before the plant, flyers and a Phazer, one tower | 65 % |
| Evo211 | flyer before the plant, flyers and Phazers, one tower | 65 % |
| Evo240 | flyers before the plant, then Phazers | 60 % |
| Evo111 (run 5's) | flyers before the plant, then tracked guards | 58 % |
| Evo239 (a random newcomer) | does not rush: a flyer, then flyers, two towers | 50 % |
| Evo31 "Bank" (run 4's) | a wheeled shooter before the plant, then wheels | 50 % |
| Evo243 | a rush flyer before the plant, then Phazers and guards | 49 % |

The goal is not reached: Evo113 is over 65 % (in run 5's table it had 75 %, the next three 66 to 68 %; now the next are 65, 65 and 60 %), and the four with the most wins all open before
the plant and fly. What holds against it: Evo239, Evo240 and Evo111 each take 4 of 8 from the champion, and so does
Blitz; Evo239 wins all four short-map games against it with its one answer flyer and loses all four long-map ones.
The stock teams fell against the evolved eight: Blitz 30 of 64, Skyrush 19, Hawk 17, Rush 10, Thieves 8 (run 5's
eight: 20, 17, 27, 20, 15). Of the new genes, `repair` is in four teams of the last generation (places 7 to 11 of
16), `airHome` in two, `towerFirst` in one (Evo207); none is in the best five but Evo207's tower.

On the 634 kept traces (`tools/idle.py`, `tools/dumb.py`): 2,701 new fighters, median wait for the cell 9 s, 75 waits
over 30 s with the builder alive and a cell at hand (2.8 %); 182 stands of 30 s or more with a cell and no job, most
of them tracked guards (Evo111's 98, Hawk's 30, Evo114's 26; the longest 368 s: so the patrol does not cover every
place a guard stands);
stuck: 538 episodes in 244 games, 5,555 s of 252,182 game-s (2.2 %), most of it an evolved team's builder steering
into its own DefenseTower (46 times in 19 games, 1,284 s, the longest 99 s).
Games: `evo/games/evo47-*` (the newcomer against the champion; a flyer repaired on the long map; Hawk's guard on
its beat).

## 4zzzzzz. Round 49 (12-26, brief-74): flight has to be researched (trial), the builder flees the right way, run 7

**`flylab`**, a trial rule (off by default, duel only): no team starts with the flight research. How the duel gave
it away, the switch, its one number and the tables are in `rules/README.md` (last section).

**The builder's flight (`ai/shared/cb_flee.txt`, `FleeV3()`; `FLEE3=0` at install = round 47's flight).** Round 47's
video review said four true things: it starts about 1.2 s late, runs to a fixed place behind the base and so
sometimes toward the attacker, and into its own factory. Now:
- *at once*: the bases look four times as often in their waits (`FleeNap()`), the drive every 0.15 s
  (`FleeWatchT()`); when the way out lies behind it the builder backs out in a curve instead of turning on the spot.
- *away*: each leg leads away from the gun that has it, not to a slot; a friend that can shoot that gun is still the
  first choice unless the way to it leads toward the gun.
- *around*: a leg is taken only when its end and its line are clear of every building, bot and item, dry and not
  steep, and within 55 m of home; a builder docked at a building first drives straight out of its circle.
- *brave*: the cell comes first only for a unit that is out and waits, not for one the factory still builds.
- **The own DefenseTower** (46 episodes in 19 of run 6's 634 traces): the tower slot lies on the Converter-Derrick
  axis, and the drive's point before a dock (7.5 m up the axis) lay inside the tower's circle. The point now moves
  nearer until it is outside every other thing's circle (`ai/shared/cb_drive.txt`, `DrDockFree()`; `DOCKFREE=0` at
  install = as before). The game it was found in (Evo210 v Rush, seed 3141: 37 s and 40 s at the tower) has no
  tower episode with it.

Measured as in round 47, 200 stock games (five teams, four starts) before and after, twice after (the second time
with the last line of "around"); 0 script errors:

| | before | after (1) | after (2) |
|---|---|---|---|
| builders lost a game | 1.42 | 1.41 | 1.50 |
| times a builder comes under fire; lost in | 652; 42 % | 680; 37 % | 696; 40 % |
| Titanium / cells per team-minute | 0.68 / 0.31 | 0.66 / 0.30 | 0.68 / 0.31 |
| flights a game; seconds in flight | 3.2; 67 | 3.9; 78 | 3.9; 71 |
| from the first hit to leaving, median (ninth decile) | 1.4 s (4.2) | | 0.7 s (4.5) |
| 3 m away after leaving, median | 1.6 s | | 1.3 s |
| builder pushes its own BotFactory / circles at its own Converter | 16 / 5 episodes | | 0 / 0 |
| builder stuck or standing, all causes | 1,659 s | | 2,029 s |

**Fleeing still saves nobody.** The flight now looks right (at once, away, around), but as many builders are lost a
game as before; the two "after" columns differ from each other as much as from "before". The cause is not the
direction: a builder that is lost is lost a median 2.3 s after its first hit, a wheeled gun reaches 40 to 50 m, a
flyer follows, and the builder drives 5 m/s. Only something that shoots back (a guard, a tower, the team's own
flyer) saves it.

**Found, not fixed:** a builder shot while it builds leaves an unfinished building that no radar sees. The next
builder is sent to the same slot and drives against it (2 of the 200 games, 373 of the 2,029 stuck seconds:
`quick-RW` seeds 1001 and 1003, an unfinished PowerPlant at 17,-76). Older than this round.

### Run 7 (12-26): under `flylab` at the cheap price; the goal is not reached

Rules of run 6 + `flylab`, `COLOBOT_FLY_RESEARCH=0`. 22 founders (run 6's best eight; 14 hand-made, `hand7/` in the
build dir, four of them the stock teams as genomes), 16 teams from generation 1, 7 generations, 4,082 games, 0 script
errors. Numbers from 700 (`EVO_FIRSTID`), one number one team over all runs. 36 games a team: 12 against the five
stock teams, 6 against peers, 18 against a fixed hall of fame (`EVO_HOF`; 25 teams: the best of runs 3 to 6 and five
that are strong under the rule, Evo31, fort-wheels, economy-first and the genome twins of Blitz and Rush; 8 to 10 of
the 18 games are against those five). State: `evo/runs/run7/`, table `evo/runs/run7/circle.md`.

The best eight + the five stock teams, seeds 1001 and 1337, 544 games:

| team | wins | what it is |
|---|---|---|
| Evo31 "Bank" | 80 % | a wheeled gun before the PowerPlant, then wheeled guns (run 4's team, unchanged) |
| Evo712 | 77 % | a wheeled gun before the plant, then wheeled guns and Phazers (hand-made, unchanged) |
| Evo745 | 76 % | a wheeled gun before the plant, then wheels, two flyers, a Phazer (born in generation 6) |
| Evo734 | 76 % | a wheeled gun before the plant, then wheels, a flyer, a Phazer |
| Evo709 | 72 % | a wheeled gun before the plant, then flyers only (hand-made "ground-then-air", unchanged; the run's best by fitness) |
| Rush (stock) | 72 % | a tracked gun before the plant, then wheels; beats four of the five above 7 or 8 of 8 |
| Evo700 (Blitz's genes) | 45 % | plant first, then wheeled guns |
| Blitz / Thieves | 30 / 22 % | |
| Evo207 / Evo717 | 28 / 27 % | flyers first / flyers and a legged gun |
| Skyrush / Hawk | 2 / 0 % | |

- **Goal 1, nobody over about 65 %: not reached.** Five teams are at 72 to 80 %, and the stock Rush at 72 %.
- **Goal 2, three kinds among the best five: not reached by the opening.** All five open with one wheeled gun
  before the PowerPlant. They differ in what follows (wheels only; Phazers; flyers; all three), and that seldom
  shows: the median game is 199 s long and a flyer is built in 28 % of the games.
- **Among the best five the side decides, not the team.** Their 80 games against each other: on the short map
  Blue (team 1) wins 40 of 40, on the long map Red wins 36 of 40. Each side's one gun meets the other's in the
  middle; Blue's is out of the factory 2 s before Red's in every game. Cause not looked for.
- **What the rule did give:** the run's best by fitness is the first team that fights on the ground first and
  flies after (Evo709: ResearchCenter at 107 s, first flyer at 240 to 280 s). Over all 4,082 games of the run a
  flyer is built in 52 %, the first at a median 102 s; in run 6's table it was 96 % and 32 s.
- Standing and stuck over the 461 kept traces (172,227 game-seconds): stuck 2,115 s, standing 20,189 s (61 builder
  episodes with 5,471 s, 107 flyer episodes with 4,556 s). New in the list: a builder pushes against its own Phazer
  at the factory door for 4 to 5 s when it brings its cell (115 times); two flyers of one team fly into each
  other and both are lost (33 flyers in 15 games are lost with no shooter; `evo49-ground-then-air` at 460 s).

Games on the page (`evo/games/evo49-*`, all four end the same in Node and Chrome): `evo49-ground-then-air`,
`evo49-side-decides`, `evo49-side-decides-swapped`, `evo49-rush-beats-champion`.

## 4zzzzzzz. Round 50 (12-26, brief-75): fair sides, three faults a viewer sees, the opening

### Fair sides: what the side was, and `mirrormap` (trial)

Round 49 found that among its best five the side decides (Blue 40 of 40 on the short map, Red 36 of 40 on the long
one, Blue's first gun out 2 s before Red's). Measured here with a team against itself (Blitz, Rush, Hawk, Evo31,
Evo709; both maps; seeds 1001-1040 with `flylab`, 1001-1020 without; all traced; no script error). The table is in
`rules/README.md` (`mirrormap`). Three things were mixed up in "the side":

1. **The ground of the short map.** It is the stock battle map and its halves are not mirror images (12,565 pixels,
   most in the river bed). A team against itself wins as Blue: Blitz 84 %, Evo31 90 %, Evo709 72 %, Rush 60 %,
   Hawk 15 %. With the first-order delay switched off (`FODELAY=0`) the game there is still no mirror game and has a winner (Blitz, Evo709, Rush: Blue; Evo31: Red). **Mended** by the trial
   rule `mirrormap` (Blue's half of the relief copied onto Red's): Blitz 50 %, Evo31 54 %, Evo709 49 %, Rush 55 %,
   Hawk 42 %; without `flylab` 50, 58, 47, 50, 47 %.
2. **The 2 s are the seed's, not the side's.** A seed only feeds `rand()`, and the first thing drawn is each team's
   wait before its first factory order (0 to 3 s, `ai/shared/cb_fodelay.txt`). Seed 1001 draws 0.08 s for Blue and
   2.05 s for Red; until that draw (12.5 s) both builders do the same thing at the same time. Round 49's two table
   seeds, 1001 and 1337, both give Blue the earlier order. Over 40 seeds each side is the earlier one half the time.
3. **On these maps the earlier first gun loses.** Long map, a team against itself: the team whose first order is
   *later* wins 38 of 38 (Evo709), 36 of 40 (Blitz), 33 of 40 (Evo31); on the mirrored short map 38 of 40 (Blitz),
   32 of 39 (Evo31), 32 of 35 (Evo709), 38 of 40 (Rush). In the trace: the earlier gun is already on the slope of
   the river bank and drives on to a place it can fire from (`CBSLOPE`), the later one stands on flat ground and
   fires first, from 41-44 m. A shot is 2.2 s in the air and a gun is lost after 2.2 s of hits; the first shot's lead
   is 2 s (median). That is why Red won the long map in round 49 (Red ordered later in both seeds) and it is no
   property of the side: with the two delays changed over (same seed) the winner changes sides in Blitz 4 of 4,
   Evo31 4 of 4, Rush 14 of 17.

**How much a seed changes.** Without the delay (`FODELAY=0`) a team against itself on the long map plays an exact
mirror game to the time limit (Blitz, Rush, Evo31, Evo709: no winner, units lost in the same second on both sides);
so the engine and the long map have no side. With it, 40 seeds give 15 to 38 different games (winner and end time)
per team and map. Nothing but the delay and three later `rand()` uses (the patrol turn in `cb_lof.txt`, the Thieves,
the mortar) depends on the seed.

**Not reached: Rush on the long map.** Blue wins 37 of 99 games with a winner (seeds 1001-1100); with the two delays
fixed as drawn 39 of 95, with them changed over 43 of 97. So Red keeps about 57 % whoever orders first: neither the
ground (the map is an exact mirror image) nor the draw. Cause not found. The other four teams lie between 46 and 53 %
on the long map over 100 seeds (Evo31 46 %, Hawk 53 %) or 40 seeds (Blitz 50 %, Evo709 53 %).

**For tables.** A pairing played on both sides with the same seed is fair to both teams as to the draw (each is once
the side that orders first), but two seeds that both favour the same side make every close pairing look like "the
side decides". With `mirrormap` the short map adds nothing to that.

Tools: `tools/make_mirrormap.py` (writes `rules/level004/`), `FOD1=<s> FOD2=<s>` at install (fixed first-order
delays for team 1 and 2, for measuring only).

### Three faults a viewer sees: `flyapart`, `nopush`, `buildclean` (trial)

Counted by `tools/faults.py` in the same 200 traced stock games before and after (details, causes and a place to
look at for each: `rules/README.md`):

| fault | before | after |
|---|---|---|
| own flyers fly into each other and explode | 8 flyers in 3 games | 0 |
| a builder pushes its own finished unit | 23 times, 114 s, in 20 games | 8 times, 36 s, in 7 games |
| an unfinished building no radar sees; the next builder drives against it | 2 games (308 s, 283 s) | 0 |

The pushes that are left are at the charging pad, a unit arriving while the builder stands on it. All three rules
are off by default and duel only; `buildclean` is the engine's (a builder lost while it builds takes the half-made
building and its Titanium with it), the other two change the installed programs (`tools/fair_patch.py`).

### The opening: why the first gun fight decides

Measured on the mirror games (a team against itself, mirrored short map and long map, `flylab`; first-fight numbers
from the traces, shot by shot):

| | Blitz | Evo31 | Evo709 |
|---|---|---|---|
| the two first guns meet (short map) | 91 s | 55 s | 55 s |
| a shot is in the air | 2.2 s | 2.2 s | 2.2 s |
| a gun is lost after this long under hits | 2.2 s | 2.2 s | 2.1 s |
| the first shot's lead (median) | 1.9 s | 2.0 s | 2.0 s |
| the gun that fired first survives | 33 of 33 | 30 of 31 | 32 of 33 |
| the survivor's lowest shield afterwards, median (lowest) | 40 % (13 %) | 34 % (1 %) | 34 % (1 %) |
| survivor under 25 % (one burst more would have turned it) | 5 of 33 | 5 of 31 | 6 of 33 |
| the survivor's team wins the game | 33 of 33 | 31 of 31 | 33 of 33 |
| the loser's second gun comes out before the end | never | never | never |

So the fight is two streams of fire that cross: each gun takes 2.2 s of hits, each shot flies 2.2 s, and whoever
fired 2 s earlier is left standing with a third of its shield while the other's last shots are still in the air.
One burst (0.5 s, about a quarter of a shield) more or less turns one game in six; the lead of the first shot turns
the rest. (Both guns are lost in 4 to 8 of 40.)

**What the loser owns then:** its builder, its three buildings of the quick start (BotFactory, Converter,
PowerStation), two pieces of Titanium, no cell: the start's spare cell went into the gun. **What it does:** PowerPlant
(up at 73 s), then it rebuilds what is shot. A second gun needs a cell from that plant (about 50 s) and never comes.
**What it loses first:** the survivor shoots the Converter (66 s), drives home to charge, comes back and needs 2 s
for the BotFactory (Evo31: 71 s after the fight, Evo709 91 s, Blitz 20 s) and 2 s for the builder. One gun with a
third of its shield wins the game alone, in 97 of 97.

### Balanced draws: how a table is played from round 50 on

The two seeds of every table since run 4, 1001 and 1337, both give Blue the earlier first order, and on these maps
that decided close pairings. A seed's draw cannot be chosen once for all teams: the two waits are the first two
`rand()` numbers a game's bases ask for, and how many were asked before differs by team (seed 1001: 0.08 / 2.05 s for
two evolved teams, 0.63 / 1.53 s for Blitz against itself). So the draw is fixed instead:

- **seed 1001, `FOD1=0.5 FOD2=1.5` and `FOD1=1.5 FOD2=0.5`** at install (team 1 = Blue): Blue orders 1 s earlier in
  one half of the games, Red in the other. One second is the mean gap of two draws from 0 to 3 s.
- each pairing on both maps, both sides, both ways round: 8 games a pairing, as many as before.
- on the short map with `mirrormap`.

Round 49's table played this way (run 7's best eight and the five stock teams, 544 games, no script error, every
game with a winner): Blue wins 132 of 272 on the short map and 134 of 272 on the long one; the side that orders first
wins 124 and 146. The ranking moves little: Evo712 79 % (77 before), Evo31 78 % (80), Evo734 77 % (76), Evo745 71 %
(76), Evo709 70 % (72), Evo700 50 % (45), Evo207 24 % (28), Evo717 23 % (27); Rush still beats four of the five
wheeled-rush openers 7 of 8. Scripts of the round: `circ2.sh`, `circtab.py` (build folder), over `tools/evo/circle.py`.

### `holdbank` (trial): the first gun holds the level ground above the bank

The earlier first gun lost because it was already on the slope of the bank, nose down, when the other came into
reach: a gun cannot fire upward from there. With `holdbank` in `COLOBOT_RULES` (`tools/fair_patch.py`; off = the
installed files are byte for byte the old ones) Blitz's shooter program, which Rush, the Thieves and every evolved
ground gun run too, watches the nearest enemy ground gun that has its cell in, whatever its own target is: while that
gun is beyond the 45 m of the open range but coming nearer, and the unit stands on level ground with the ground
falling away in front of it, it stays there and turns to face it (log `CBEDGE`, once per unit). It drives on when
the other has not come nearer for 2.5 s.

A team against itself, 20 seeds, drawn delays, mirrored short map and long map: **the side that orders first wins**

| | Blitz | Rush | Evo31 | Evo709 |
|---|---|---|---|---|
| short map, before (40 seeds) | 2 of 40 | 2 of 40 | 7 of 39 | 3 of 35 |
| short map, `holdbank` | 11 of 20 | 20 of 20 | 13 of 20 | 3 of 6 |
| long map, before (40 seeds) | 4 of 40 | 24 of 40 | 7 of 40 | 0 of 38 |
| long map, `holdbank` | 16 of 20 | 18 of 20 | 17 of 19 | 15 of 17 |

Being earlier is no disadvantage any more; on the long map it is now the advantage (the gun that is first at its
bank holds it and the other drives down into its fire). Blue's share stays between 45 and 65 %. **New with it:**
Evo709 against itself on the short map ends without a winner in 14 of 20 games: both first guns are lost in the same
second, and then each side's flyers, built every 137 s, meet over the river and destroy each other, to the time
limit. In the table (544 games, mixed teams) no game ends without a winner.

### Three single numbers on top of `mirrormap` and `holdbank`: none gives the wanted circle

The table as above (balanced draws, 544 games each, no script error). Share of games won:

| | Evo31 | Evo745 | Evo734 | Evo712 | Evo709 | Evo700 | Evo207 | Evo717 | Blitz | Hawk | Thieves | Rush | Skyrush | median game | games with a flyer | under 2 min |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `mirrormap` alone | 78 | 71 | 77 | 79 | 70 | 50 | 24 | 23 | 38 | 0 | 25 | 78 | 2 | 198 s | 26 % | 14 % |
| + `holdbank` | 86 | 81 | 76 | 77 | 74 | 50 | 26 | 26 | 38 | 0 | 19 | 47 | 2 | 203 s | 30 % | 13 % |
| + the BotFactory stands 10 x (`stand`, `COLOBOT_STAND_FACTORY=10`) | 86 | 77 | 76 | 62 | 61 | 55 | 31 | 30 | 42 | 6 | 28 | 42 | 9 | 491 s | 65 % | 0 % |
| + one more full cell at the start (`START_CELLS=1` at install) | 88 | 79 | 74 | 73 | 74 | 49 | 33 | 30 | 39 | 5 | 9 | 45 | 2 | 185 s | 42 % | 15 % |
| + the builder stands 5 x (`stand`, `COLOBOT_STAND_BUILDER=5`) | 82 | 78 | 73 | 73 | 60 | 50 | 27 | 28 | 38 | 2 | 53 | 47 | 2 | 306 s | 43 % | 9 % |

(The stock teams' shares are against the eight evolved teams only; they do not play each other in this table.)

- **`holdbank`** takes Rush's hold over the wheeled openers away (it beat four of them 7 of 8, now 3 of 8) and puts
  Evo31 "Bank" alone on top (86 %): it is the one whose guns also pick their crossing.
- **A BotFactory that stands ten times as long** (20 s of fire instead of 2) changes what a viewer sees most: no game
  under two minutes, the median game 8 minutes instead of 3.4, a flyer in two games of three. It does not change who
  wins: Evo31 86 %.
- **One more cell** brings the second unit out at 177 s instead of 228 s (median) and nothing else.
- **A builder that stands five times as long** lets the Thieves draw level with the five rushers (4 of 8 against
  each) and takes Evo31 to 82 %.
- **Wanted and not reached:** rush beats economy (yes: the five openers win 6 to 8 of 8 against Evo700, which builds
  its PowerPlant first), early defence beats rush (no team defends early: the one team with a tower, Evo207, wins at
  most 3 of 8 against any rusher under any number), economy beats defence (not testable for the same reason), no team
  over about 65 % (Evo31 82 to 88 %). No single number does it. The teams of run 7 were all bred for the first gun
  fight; what is missing is a team that holds a rush, and that is a matter of an evolution run under the fair rules,
  not of a number.

The two numbers of `stand` are the engine's (`COLOBOT_RULES=stand`, `common/acrules.h`; a team's BotFactory or
WheeledGrabber loses 1/k of the shield a hit would take). `START_CELLS` is the installer's.

## 4zzzzzzzz. int20 (12-26, brief-76): the public rule set, the live table's new teams

**The public rules** are one file, `rules/default` (`rules/README.md`, top): `flycost`, `outboth`, `latephazer`
(factor 0), `towers`, `mirrormap`, `flyapart`, `buildclean`, `nopush`. `holdbank`, `flylab` and `stand` stay trials.
The teams bred under `flylab` or `holdbank` (run 7's) are shown as they play under the public rules, where flight is
free again: Evo709 flies in seven games of ten, and the flyer teams of runs 5 and 6 are back on top.

**The selection round** (build folder `cand.py`, `candtab.py`): eight evolved or hand-made teams and Blitz and Rush,
44 pairings, four games each (both maps, both sides, seed 1001, round 50's balanced draws: each team orders first
once a map), 176 games, no script error. Wins: Swarm (Evo113) 33 of 36, Sky (Evo138) 32, Relay (Evo709) 25, Bank
(Evo31) 21, Keep (Evo239) 19, Fort (fort-wheels) 13, Mender (Evo901) 9, Column (Evo109) 9; Rush 9 of 32, Blitz 6.
Many 3 : 1 results go to the side that orders first; the towers of Fort and Keep hit 6.4 and 5.2 times a game and
shoot flyers and wheeled guns down (26 kills in the 176 games); Phazers make 35.

**The live table's guest games** are `evo/games/t51-<blue>-<red>[-long]`: fourteen pairings that were 2 : 2 or
3 : 1 in the selection round, each on both maps and both ways round (`"mirror"` names the same game with the sides
changed over; `web/live/make_schedule.py` shows a game as even only when its mirror is not one-sided). The names a
viewer sees: Bank, Relay, Fort, Keep, Swarm, Sky, Column, Mender. What the table came to is in
`autocolobot/web/README.md` and in the table itself (`web/live/schedule.json`, `make_schedule.py report`).
