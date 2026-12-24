# Programs that do not win every time (no Auto button)

These are kept for a later try. A level gets a button only when its program wins on 12 of 12 seeds, or on 11 when the miss is a flaw of the
stock level itself (exercise 4.3 and challenge 2.1: the crazy bot that stops for good; they are in `auto/levels/`
and the page offers "Try again" when it happens).

| File | Level | Seeds won | What goes wrong |
|---|---|---|---|
| `exercises405.txt` | Exercise 4.5 "Shadow" (and its twin, challenge 2.2) | 7 of 12 | The target bot drives into the follower: its route planning passes a standing bot too closely, and a moving one it does not see. |
| `challenges204-steering.txt` | Challenge 2.4, the way its help text describes (steer between the cross and the way off the mine) | 12 of 12 headless, 2 of 3 in the browser | On the browser's variable step it ran into a mine once. The level has the map-planning program of challenge 2.5 instead. |
