# Trial duel rule `flycost` (round 24b, 12-24): flyers cost more. Off by default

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
