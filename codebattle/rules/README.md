# The duel's rules (int17, 12-24)

**Since int17 two rules are on by default in the duel and on the live page: `flycost` (drain x2, build x1) and
`outboth`.** The set is one file, `rules/default`. A game is played under it whenever `COLOBOT_RULES` is not set at
all: `tools/install_cb.sh` installs the programs for it, `tools/cbrules.py` gives the engine the same environment in
every runner (`duel_batch.py`, `evo/evo.py`, `web/live/make_schedule.py`), and `web/build.sh duel` writes it into the
page (`ACWEB_BUILD.rules`), which hands it to the engine. `COLOBOT_RULES=` (empty) or `COLOBOT_RULES=none` = the stock
rules: the installed files are then byte for byte int16's (but for the flyers' height rule of round 42,
`ai/shared/cb_fly.txt`, which every flyer gets; `CALM=0` at install takes it out of play, and round 44's mends against
standing units, `ai/shared/cb_eco.txt` and the flyers' rally wait; `CELLFIRST=0 RALLYMATE=0` at install = as before, and round 47's builder that leaves under fire and guard that
patrols, `ai/shared/cb_flee.txt` and `ai/cb_b_guard.txt`; `FLEE2=0 PATROL=0` at install = as before). The battle page and the full game never read any of this.

**outboth** (round 18, measured in round 24: games under two minutes fell from 10 % to 3 %). A team is out only when
its builder **and** its BotFactory are both gone. The referee is a copy, `rules/ai/cb_referee.txt`: a standing
BotFactory keeps its team in, whatever units it has left, and a team without a builder whose factory stands gets a
new one 30 s later: a WheeledGrabber with a full cell at the team's home, running the team's base program from the
top (`RfBase1()` / `RfBase2()`, written by the installer from the save, by the evolution's assembler for its own
teams). No limit on how often. Once the factory is gone the old rules decide (no live unit for 20 s = out). Log:
`CBRESPAWN t= team= n= err= at=`, `CBFACLOST t= team=`. Engine: `produce(pos, angle, cat, program, power, team)`,
an optional sixth argument (no stock program passes it). The pages say the rule in plain words: the duel's controls
box (`?`) and the live page's footer.

Not taken from rounds 18 and 24: towers, the escort genes, the anti-air unit, the length fitness
(branch `ac/20261223-duel-antiair`).

## `flycost` (round 24b, 12-24): flyers cost more

Thiago, 12-24: "make flyers less powerful somehow. Maybe they take a lot longer to build. Maybe they drain their battery
a lot faster so they have to keep coming back to recharge." Two separate numbers behind one switch. With the switch off
nothing changes: the engine's two lines are skipped and the installed programs are the stock ones.

| Setting | What it changes | Where |
|---|---|---|
| `COLOBOT_RULES=flycost` | switches the rule on (duel only; the battle page and the full game never set it) | `src/common/acrules.h` |
| `COLOBOT_FLY_BUILD=<k>` | the BotFactory takes k x 15 s for a winged robot (stock: 15 s for every robot) | `autofactory.cpp` |
| `COLOBOT_FLY_DRAIN=<k>` | a winged robot in the air uses its cell k times as fast, and staying up costs (k - 1) x 0.5 % of a cell per second (stock: hovering is free; 0.5 %/s is full motor) | `physics.cpp` |

Speed, gun, shield and price are stock. On the ground a winged robot pays what it always did.

**The programs.** `tools/install_cb.sh` under the switch installs `rules/ai/cb_b_flyer.txt` (Hawk's flyer; Rush's and
Skyrush's flyers are made from it) with the drain written into `HkDrain()`. That copy
- goes home while the cell still covers the flight: reserve 12 % plus the cost per metre at this drain (stock: at 25 %);
- waits on the ground at its rally point instead of hovering;
- with a cell under 5 % lands where it is, if that is dry land, instead of dropping;
- logs `CBB flyer <id> charge dur= from= to=` after each stay on the PowerStation and `flat` when it lands for good.

One game: `duel_batch.py ... --env COLOBOT_RULES=flycost --env COLOBOT_FLY_BUILD=2 --env COLOBOT_FLY_DRAIN=3`.

**Chosen setting (12-24): drain x2, build x1** (`COLOBOT_RULES=flycost COLOBOT_FLY_DRAIN=2 COLOBOT_FLY_BUILD=1`). Still off
by default. `COLOBOT_FLY_DRAIN` takes one decimal (1-9.9).

Share of its games each team won, the 200 stock games (20 pairings and sides; short map: quick start seeds 1001-1004,
stock start 1001-1003; long map: quick 1001-1002, stock 1001), flyer program as committed. A team has 80 games, so one
number is good to about 11 points.

| build x | drain x | Hawk | Skyrush | Blitz | Thieves | Rush | most one-sided pairing | Hawk short / long map | Skyrush short / long map |
|---|---|---|---|---|---|---|---|---|---|
| off | off | 68 % | 59 % | 38 % | 39 % | 48 % | 85 % (Skyrush over Thieves) | 70 % / 62 % | 57 % / 62 % |
| 1 | 1.5 | 62 % | 51 % | 48 % | 41 % | 48 % | 85 % (Hawk over Skyrush) | 66 % / 54 % | 50 % / 54 % |
| 1 | 1.7 | 59 % | 52 % | 50 % | 40 % | 49 % | 85 % (Skyrush over Thieves) | 66 % / 42 % | 48 % / 62 % |
| **1** | **2** | **42 %** | **52 %** | **54 %** | **44 %** | **58 %** | 80 % (three pairings) | 52 % / 21 % | 46 % / 67 % |
| 1 | 3 | 40 % | 50 % | 40 % | 60 % | 59 % | 90 % (Thieves over Hawk) | 54 % / 8 % | 50 % / 50 % |
| 1.5 | 1.5 | 69 % | 40 % | 26 % | 40 % | 60 % | 90 % (Hawk over Blitz) | 71 % / 62 % | 34 % / 54 % |
| 2 | 1.5 | 76 % | 39 % | 26 % | 39 % | 55 % | 95 % (Hawk over Skyrush) | 80 % / 67 % | 36 % / 46 % |
| 2 | 2 | 68 % | 35 % | 34 % | 39 % | 60 % | 85 % (Skyrush over Thieves) | 80 % / 38 % | 27 % / 54 % |

- A longer build does not weaken Hawk: it delays the other teams' flyers as much (Blitz's answer to a flyer arrives at
  125 s instead of 66 s at build x2), and Hawk then beats Skyrush 19 of 20.
- The long map (24 games per team, 6 of Hawk's lost before it builds a flyer under every setting): a trip there and back
  takes about 50 s of a cell that lasts about 67 s in the air at x2, so a flyer has little time over the enemy's base.
- 0 script errors and no flyer landed with a flat cell in any of these 1,400 games.
