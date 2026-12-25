# Duel co-evolution: progress

Updated 2026-12-24 20:35. Generation 1 (finished: 1). Games in the cache: 440. Code 35a97c1158. Rules: flycost,latephazer,outboth,towers;fly=1,2;phz=0. This run: 440 games, 548 games/hour with 4 jobs.

Stop: `touch <state>/STOP` (it finishes the running games, then exits). Resume: remove STOP and run `evo.py run` again.

## Champions per generation (wins / games against each hand-written team and against evolved teams, both sides)

| gen | champion | kind | fitness | mean | Blitz | Hawk | Thieves | Rush | Skyrush | evolved | opponents beaten | stuck + slow crossing, s a game | got over the bank | strategy |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | Evo3 | air | 0.6042 | 0.369 | 4/6 | 4/4 | 2/4 | 0/4 | 4/4 | 9/12 | 57 % (A B W) | 0.8 + 0.4 | 3 of 5 | flyer(alt 14) > tracked guard(leash 70, raids) > then repeat [flyer(alt 14) + flyer(alt 14)]; station after 1 |

## Hall of fame

- Evo3 (born gen 0, parents []): flyer(alt 14) > tracked guard(leash 70, raids) > then repeat [flyer(alt 14) + flyer(alt 14)]; station after 1

## Current population (last scored order)

- Evo3 [air] fit=0.6042 {'mean': 0.659, 'breadth': 0.571, 'worst': 0.325, 'opponents': 9, 'beaten': ['A', 'B', 'W'], 'stuck_s': 0.8, 'cross_s': 0.4, 'bank': [3, 5]} vs={'evo': [9, 12], 'A': [4, 6], 'B': [4, 4], 'C': [2, 4], 'R': [0, 4], 'W': [4, 4]}: flyer(alt 14) > tracked guard(leash 70, raids) > then repeat [flyer(alt 14) + flyer(alt 14)]; station after 1
- Evo0 [ground] fit=0.5836 {'mean': 0.654, 'breadth': 0.533, 'worst': 0.308, 'opponents': 10, 'beaten': ['B', 'W'], 'stuck_s': 1.7, 'cross_s': 0.6, 'bank': [44, 49]} vs={'A': [3, 6], 'B': [3, 4], 'C': [0, 4], 'R': [2, 4], 'W': [4, 4], 'evo': [9, 10]}: then repeat [wheeled attacker(builder w3, factory w2.5, range 34)]; station after 1
- Evo10 [ground-mortar] fit=0.5592 {'mean': 0.634, 'breadth': 0.5, 'worst': 0.31, 'opponents': 9, 'beaten': ['B', 'W'], 'stuck_s': 1.0, 'cross_s': 1.1, 'bank': [29, 36]} vs={'evo': [7, 8], 'A': [3, 6], 'B': [3, 4], 'C': [0, 4], 'R': [2, 4], 'W': [4, 4]}: wheeled attacker(builder w3, factory w2.5, range 34) > wheeled attacker(builder w3, factory w2.5, range 34) > then repeat [phazer(fires from 44 m, home below 15 %)]; station after 1
- Evo1 [ground-rush] fit=0.5414 {'mean': 0.621, 'breadth': 0.533, 'worst': 0.163, 'opponents': 10, 'beaten': ['B', 'C'], 'stuck_s': 1.5, 'cross_s': 1.0, 'bank': [31, 36]} vs={'A': [3, 6], 'B': [3, 4], 'C': [4, 4], 'R': [2, 4], 'W': [0, 4], 'evo': [8, 10]}: first unit before the PowerPlant; then repeat [tracked attacker(builder w12, factory w2.5, range 34)]; station after 1
- Evo2 [mixed-rush] fit=0.339 {'mean': 0.422, 'breadth': 0.312, 'worst': -0.009, 'opponents': 11, 'beaten': ['C', 'R'], 'stuck_s': 2.7, 'cross_s': 0.2, 'bank': [15, 17]} vs={'A': [0, 6], 'B': [2, 4], 'C': [4, 4], 'R': [3, 4], 'W': [2, 4], 'evo': [4, 16]}: first unit before the PowerPlant; rush flyer(alt 14) > then repeat [wheeled attacker(builder w3, factory w2.5, range 34)]; station after 1
- Evo11 [ground-mortar-rush] fit=0.1289 {'mean': 0.172, 'breadth': 0.053, 'worst': -0.039, 'opponents': 14, 'beaten': [], 'stuck_s': 35.9, 'cross_s': 0.0, 'bank': [0, 0]} vs={'evo': [7, 20], 'A': [0, 6], 'B': [1, 4], 'C': [0, 4], 'R': [1, 4], 'W': [0, 4]}: first unit before the PowerPlant; then repeat [phazer(fires from 37 m, home below 40 %)]; 2 tower(s) after 2 unit(s) at lat 24 back -10; station after 1; no air answer; builder never flees
- Evo16 [ground-rush] fit=-  vs=: first unit before the PowerPlant; then repeat [wheeled attacker(builder w3, factory w2.5, range 34, fires from the bank, home at 7 % + 1.0x the way)]; station after 1; builder never flees
- Evo17 [ground-rush] fit=-  vs=: first unit before the PowerPlant; wheeled attacker(builder w0, factory w1.2, range 34, home at 8 % + 1.0x the way) > wheeled attacker(builder w0, factory w1.2, range 34, home at 8 % + 1.0x the way) > then repeat [tracked guard(leash 70, raids) + tracked guard(leash 70, raids)]; station after 1
- Evo18 [air] fit=-  vs=: flyer(alt 14, reserve 12 %) > tracked guard(leash 70, raids) > then repeat [flyer(alt 14, reserve 12 %) + flyer(alt 14, reserve 12 %)]; station after 1; builder leaves when a gun is within 30 m, to 48 m back / -20 m aside, back after 30 s
- Evo19 [ground-mortar-rush] fit=-  vs=: first unit before the PowerPlant; then repeat [phazer(fires from 37 m, home below 40 %)]; 2 tower(s) after 2 unit(s) at lat 24 back -10; station after 1; no air answer; builder never flees
- Evo20 [ground-rush] fit=-  vs=: first unit before the PowerPlant; then repeat [tracked attacker(builder w12, factory w2.5, range 34, over the bank first (up to 12 s), picks its crossing within 48 m (steep x4, guns x21, must gain 12), home at 8 % + 1.0x the way)]; station after 0
- Evo21 [air] fit=-  vs=: flyer(alt 14) > tracked guard(leash 70) > then repeat [flyer(alt 14) + flyer(alt 14)]; station after 1
- Evo22 [mixed] fit=-  vs=: then repeat [flyer(alt 14, reserve 11 %) + tracked guard(leash 70, raids) + flyer(alt 14, reserve 11 %) + flyer(alt 14, reserve 11 %)]; station after 1; builder leaves when a gun is within 30 m, to 49 m back / -20 m aside, back after 30 s
- Evo23 [mixed] fit=-  vs=: then repeat [flyer(alt 14) + wheeled attacker(builder w3, factory w2.5, range 34, waits for 4, home at 8 % + 1.0x the way)]; station after 1; no air answer; builder leaves when a gun is within 30 m, to 48 m back / -20 m aside, back after 30 s
- Evo24 [ground-mortar-rush] fit=-  vs=: first unit before the PowerPlant; wheeled attacker(builder w10, factory w4.8, range 29, flanks x=60 y=84) > then repeat [wheeled attacker(builder w10, factory w4.8, range 29, flanks x=60 y=84) + phazer(fires from 47 m, home below 11 %) + phazer(fires from 47 m, home below 11 %) + phazer(fires from 47 m, home below 11 %)]; 2 tower(s) after 1 unit(s) at lat 24 back -10; station after 1; no air answer
- Evo25 [air-mortar-rush] fit=-  vs=: first unit before the PowerPlant; flyer(alt 19) > flyer(alt 19) > phazer(fires from 37 m, home below 29 %) > then repeat [flyer(alt 18)]; station after 0; no air answer; builder never flees
