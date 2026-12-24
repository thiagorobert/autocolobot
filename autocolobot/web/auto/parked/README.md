# Programs that do not win every time (no Auto button)

These are kept for a later try. A level gets a button only when its program wins on 12 of 12 seeds.

| File | Level | Seeds won | What goes wrong |
|---|---|---|---|
| `exercises403.txt` | Exercise 4.3 "Crazy bot" | 11 of 12 | The stock crazy bot's own program stops on a `goto` error and the bot then stands on its last cross for good. |
| `challenges201.txt` | Challenge 2.1 "Crazy bot 2" | 11 of 12 | The same. |
| `exercises405.txt` | Exercise 4.5 "Shadow" (and its twin, challenge 2.2) | 7 of 12 | The target bot drives into the follower: its route planning passes a standing bot too closely, and a moving one it does not see. |
