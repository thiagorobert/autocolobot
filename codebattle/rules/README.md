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
