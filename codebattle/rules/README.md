# The duel's rules (int17, 12-24)

**Since int20 (12-26) the public set is: `flycost` (drain x2, build x1), `outboth`, `latephazer` (research factor 0: the
ResearchCenter alone), `towers`, `mirrormap`, `flyapart`, `buildclean`, `nopush`.** The last four after Thiago's yes of
12-26; the Phazer and the towers were approved for the public the same day. `rules/default` is the one place that
holds it: every game of the duel page and of the live table is installed and played under it, the evolved teams'
guest games as well (their `game.json` names no rules; a game that does is the showpiece of a trial, and
`web/build.sh duel` refuses it unless `DUEL_TRIAL_GAMES=1`, for a LAN page). Still trials, off there: `holdbank`,
`flylab`, `stand`. `tools/install_cb.sh`, `tools/cbrules.py` and `tools/evo/evo.py` read every number of the file
(`COLOBOT_PHAZER_RESEARCH` too). The sections below say "trial rule" where a rule was one when it was written.

**From int17 to int19 two rules were on by default in the duel and on the live page: `flycost` (drain x2, build x1) and
`outboth`.** The set is one file, `rules/default`. A game is played under it whenever `COLOBOT_RULES` is not set at
all: `tools/install_cb.sh` installs the programs for it, `tools/cbrules.py` gives the engine the same environment in
every runner (`duel_batch.py`, `evo/evo.py`, `web/live/make_schedule.py`), and `web/build.sh duel` writes it into the
page (`ACWEB_BUILD.rules`), which hands it to the engine. `COLOBOT_RULES=` (empty) or `COLOBOT_RULES=none` = the stock
rules: the installed files are then byte for byte int16's (but for the flyers' height rule of round 42,
`ai/shared/cb_fly.txt`, which every flyer gets; `CALM=0` at install takes it out of play, and round 44's mends against
standing units, `ai/shared/cb_eco.txt` and the flyers' rally wait; `CELLFIRST=0 RALLYMATE=0` at install = as before, and round 47's builder that leaves under fire and guard that
patrols, `ai/shared/cb_flee.txt` and `ai/cb_b_guard.txt`; `FLEE2=0 PATROL=0` at install = as before, and round 49's flight that goes the right way and the dock that keeps out of another thing's circle; `FLEE3=0 DOCKFREE=0` at install = as before in 63 of 64 reference games tried, the 64th, `long-stock-A1` seed 1001, ends 24 s earlier with the same winner, cause not looked for). The battle page and the full game never read any of this.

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

## `flylab` (round 49, 12-26, a trial rule): flight has to be researched

Off by default, in the duel only; the battle page and the full game never read it. Not on any public page.

**How the duel gave flight away.** The duel's saves say `DoneResearch bits=0`: nothing is researched. The autocolobot
mode then runs the `all` cheat for team 0 (`ToggleAutocolobot()`: every research done), and every other team copies
team 0's researches the first time it is asked (`IsResearchDone`). So no duel team ever researched anything, and a
flyer could be ordered at second 0 (`CBTEAM ... winged=1`).

**The switch.** With `flylab` in `COLOBOT_RULES` each team starts without the flight research (log
`ACFLYLAB team=N starts without the flight research`, `CBTEAM ... winged=0`) and gets it from its own ResearchCenter,
by its own program. One number, `COLOBOT_FLY_RESEARCH=k`:

| k | what a team pays |
|---|---|
| 1 (the original price) | a ResearchCenter (one Titanium), a full cell that is used up, 9 s |
| other k > 0 | the same, k x 9 s |
| 0 (the cheap price) | the ResearchCenter alone: flight is there for good once an own ResearchCenter stands finished |

Engine: `robotmain.cpp` (`IsResearchEnabled`, the two team-init places, `IsResearchDone`), `autoresearch.cpp`,
`acrules.h`; the page hands `COLOBOT_FLY_RESEARCH` on (`web/index.html`'s list of rule variables).

**The programs** learn it at install time and only under the rule (`tools/flylab_patch.py`, `rules/ai/cb_flylab.txt`),
so with the switch off the installed files are the same byte for byte. Blitz's base (Rush and Skyrush come from it,
and the evolution's teams): when the next unit of the plan is winged, or the enemy flies and the team answers the
air, it builds the PowerPlant first, then the ResearchCenter, and holds the factory until the research is done; a
winged guard is a wheeled one until then. Hawk: guard first, research once its plant stands. The Thieves never fly.
The evolution has a gene for it, `labAt` (0 = when a flyer is next, 1 = once the enemy has a ResearchCenter, 2 = once
our PowerPlant stands), and `evo.py --lab k`.

**Why the original price is dear.** The plant needs about 50 s for a cell; the spare cell of the start goes into the
first unit at 34 to 77 s. A team that pays a cell for the research gives up one whole unit: Skyrush's first flyer is
out at 198 s instead of 34 s. At the cheap price it is out at 102 s.

**Measured (run 6's best eight + the five stock teams, seeds 1001 and 1337, 544 games each, 0 script errors):**

| | no rule | cheap price | original price |
|---|---|---|---|
| games with a flyer | 96 % | 75 % | 54 % |
| first flyer, median | 32 s | 102 s | 198 s |
| the first armed unit of the game is a flyer | 81 % | 41 % | 41 % |
| the winner had built a flyer | 89 % | 58 % | 52 % |
| a ground gun destroys something | 49 % of games | 76 % | 80 % |
| Evo113 (flyers only, run 6's winner) wins | 80 % | 60 % | 59 % |
| Evo31 "Bank" (wheeled rush) / Rush / Blitz win | 50 / 16 / 47 % | 92 / 91 / 91 % | 94 / 92 / 91 % |
| Hawk / Skyrush win | 27 / 30 % | 5 / 8 % | 12 / 17 % |

The winner flips: free flight made the early flyer win, the rule makes the wheeled rush win, and more plainly (three
teams over 90 %). Flyers show only in games where nobody rushes: against a rusher the game is over at about 105 s,
before a flyer is out. These thirteen teams were all made for free flight; whether a team can hold a rush and then
fly is what run 7 asks (see the README one folder up).

**Checks with the switch off:** both battle traces equal (67,638 steps `ab6e410a44aa`, 71,406 steps `25b1b2437ae6`);
the duel's reference games equal line for line: 200 of 200 quick, 12 of 12 long, 4 of 4 evolved.

## `mirrormap` (round 50, 12-26, a trial rule): the short map as its own mirror image

Off by default, in the duel only; the battle page and the full game never read it. Not on any public page.

**What was unfair.** The duel's short map is the stock battle map (`levels/battles/relief.png`). Its two halves are
not mirror images: 12,565 of its pixels differ from their mirror pixel, most of them in the river bed between the
bases. A team that plays against itself there is not in an even game (table below: Blitz wins 84 % of its games as
Blue, Evo31 90 %, Hawk 15 %). The long map (level005) is an exact mirror image and needs nothing.

**The switch.** With `mirrormap` in `COLOBOT_RULES` the installer puts `rules/level004/relief.png` and `scene.txt`
over the short map's level folder: Blue's half of the relief (y < 0) copied onto Red's. Nothing else changes: the
resource map stays the stock one (its Titanium spots and power zones already lie at matching places; a mirrored copy
moved Red's derrick off its spot), the bases stand where they stood, no team gets anything. `tools/make_mirrormap.py`
writes the two files again from the stock ones. The engine knows no such rule name; it only reads the files.

**A team against itself, Blue's share of the games with a winner** (seeds 1001-1040 with `flylab` at the cheap
price; 1001-1020 without `flylab`; rules otherwise flycost, outboth, towers, latephazer; no script error):

| team | short map, stock | short map, `mirrormap` | long map | short, stock, no `flylab` | short, `mirrormap`, no `flylab` | long, no `flylab` |
|---|---|---|---|---|---|---|
| Blitz | 84 % (31:6) | **50 %** (20:20) | 50 % (20:20) | 79 % (15:4) | 50 % (10:10) | 40 % (8:12) |
| Rush | 60 % (24:16) | **55 %** (22:18) | 35 % (14:26) | 55 % (11:9) | 50 % (10:10) | 26 % (5:14) |
| Hawk | 15 % (6:34) | **42 %** (17:23) | 64 % (23:13) | 65 % (13:7) | 47 % (9:10) | 63 % (12:7) |
| Evo31 | 90 % (35:4) | **54 %** (21:18) | 42 % (17:23) | 89 % (17:2) | 58 % (11:8) | 40 % (8:12) |
| Evo709 | 72 % (28:11) | **49 %** (17:18) | 53 % (20:18) | 61 % (11:7) | 47 % (8:9) | 44 % (8:10) |

The long map over 100 seeds (1001-1100, `flylab`): Evo31 46 % (46:53), Hawk 53 % (49:43), Rush 37 % (37:62).
What Rush's 37 % is, see the README one folder up (round 50).

**Checks with the switch off:** both battle traces equal (67,638 steps `ab6e410a44aa`, 71,406 steps `25b1b2437ae6`);
the duel's reference games (200 quick, 12 long, 4 evolved) equal line for line to the same games played with round
49's programs on round 49's engine; the installed files are byte for byte round 49's.

## `flyapart`, `nopush`, `buildclean` (round 50, 12-26, trial rules): three faults a viewer sees

Off by default, in the duel only. `flyapart` and `nopush` change the installed programs (`tools/fair_patch.py`, run by
the installer only under these names; without them every installed file is byte for byte what it was); `buildclean`
is the engine's (`common/acrules.h`, `CTaskBuild::CleanUnfinished()`), no program knows it. `tools/faults.py` counts
the three faults in traced logs.

| fault, in the same 200 traced games (20 pairings; default rules) | before | after (the three rules on) |
|---|---|---|
| own flyers lost flying into each other | 8 flyers in 3 games | 0 |
| a builder pushes its own finished unit (2 s or longer) | 23 times, 114 s, in 20 games | 8 times, 36 s, in 7 games |
| an unfinished building that no radar sees, the next builder drives against it | 2 games, 308 s and 283 s | 0 |

**`flyapart`.** Half of the crashes were head on, on the way: one flyer flies home in the engine's `goto()`, the
other comes out under its program, both 14-17 m up at 12 m/s. The other half were at the charging pad: one sits or
lands, another arrives by `goto()`. Now (1) a flyer that sees an own flyer coming toward it within 50 m, in the 120
degrees in front and within 7 m of its own height, leaves that height: the higher one climbs 7 m over the other, the
lower one sinks 7 m under it, never under 5 m over the ground (log `CBLANE`, 34 times in 8 of the 200 games); (2) a
flyer that wants the pad looks first: a unit of ours on it, or an own flyer in the air nearer to it and heading for
it, and it lands 16 m beside the pad and waits for its turn, 30 s at most (log `CBPADTURN`, 19 times in 13 games).
*A place to look at:* `long-quick-A1` seed 1001 (Blitz v Hawk, long map), 6:00: before, two of Hawk's flyers meet
head on at (9, -24) and both explode at 361 s; after, the one coming out sinks under the other at (12, -7).

**`nopush`.** (1) At the factory door: a builder that brings a cell stops 3.8 m short of a unit standing inside, but
its list of what a unit is (`drIsBot`) had no Phazer: it docked at 2.5 m and pushed (129 of the 167 pushes in run 7's
traces). (2) At the charging pad: it looked whether the pad is taken only before it set out, and not at all when it
carried a weak cell there; a unit that reached the pad meanwhile was pushed about 5 s. Now it stops 7 m before the
pad and looks again, and the cell errand goes by the same rule. What is left (8 times, 2 to 7 s each) is all at the
charging pad the other way round: the builder stands on the pad with a cell and a unit of its team arrives, by
`goto()` or on its way in to charge. Not mended.
*A place to look at:* `quick-AW` seed 1002 (Blitz v Skyrush), 3:10, Skyrush's PowerStation at (17, 48): before, the
builder pushes a unit on the pad for 6 s.

**`buildclean`.** Stock: when a builder is lost while its building rises, the half-made building and the Titanium
under it stay locked for good; nothing can use them, no `radar()` returns them, and the next builder sent to the same
place drives against something it cannot see. With the rule both are removed when the builder is lost (log
`ACBUILDCLEAN builder= team= type= building= titanium= x= y=`, 7 times in 7 of the 200 games); the Titanium is lost,
as it was in effect.
*A place to look at:* `quick-RW` seed 1001 (Rush v Skyrush), from 1:02: Rush's builder is shot while it builds the
PowerPlant at (17, -76); before, the next builder bumps into the grey shell from 1:46 for 308 s; after, the place is
free and the next builder has its PowerPlant up at 2:20, at (14, -79).

Wins per team in the 200 games, before / after: Blitz 34 / 31, Hawk 32 / 37, Thieves 35 / 40, Rush 46 / 40, Skyrush
53 / 52. No script error. With the three rules off the games are the old ones (216 of 216 reference games).

## `holdbank`, `stand`, `START_CELLS` (round 50, 12-26, trial)

Off by default, duel only. `holdbank` (the first gun holds the level ground above the bank; `tools/fair_patch.py`),
`stand` with `COLOBOT_STAND_FACTORY=<k>` / `COLOBOT_STAND_BUILDER=<k>` (the engine: a team's BotFactory or builder
loses 1/k of the shield a hit would take) and the installer's `START_CELLS=<n>` (n more full cells at each base, quick
starts only) were tried for the opening. What each did to the table is in the README one folder up (round 50). The
duel page hands the two `stand` numbers to its engine (`web/index.html`).
