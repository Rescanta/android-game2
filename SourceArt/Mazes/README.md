# Mazes of the LABYRINTH levels

Made by `tools/art/mazes.py` (don't edit by hand; `--check` solves all of them again). Levels 2-13 of the game are, in this order:
2 `easy_2_garden`, 3 `easy_3_warm_up`, 4 `hard_1_long_way`, 5 `hard_2_next_door`, 6 `hard_4_round_tower`, 7 `hard_3_roundabouts`, 8 `hard_5_three_keys`, 9 `hard_7_two_storeys`, 10 `hard_9_giant`, 11 `hard_8_three_storeys`, 12 `hard_6_no_way_back`, 13 `hard_10_lost` (`--game` -> `World/LabyrinthSketches.inl`).
The pictures are true maps of those levels, seen from above.
Per maze: `.txt` (the data), `.png`, `_solution.png` (shortest way out in red),
`_dots.txt` (to look at: dots = walls, a gap in the outer wall = entrance / exit). `overview_*.png` show them all.

| Maze | Cells | Shortest way out (steps) | With a map drawn on the way (steps) | Lost player (steps) | Dead ends | Hand on the wall | |
|---|---|---|---|---|---|---|---|
| `hard_1_long_way` | 25 x 25 | 220 | 712 | 9691 | 55 | fails | Exit in the very middle. |
| `hard_2_next_door` | 25 x 25 | 262 | 717 | 11622 | 51 | fails | The exit is only 2 cells from the start. |
| `hard_3_roundabouts` | 27 x 27 | 292 | 930 | 12700 | 46 | fails | Many loops: easy to walk in circles. |
| `hard_4_round_tower` | 29 x 29 | 260 | 851 | 10923 | 51 | fails | Round outline, exit in the middle. |
| `hard_5_three_keys` | 23 x 23 | 273 | - | 8739 | 46 | fails | 3 locked doors on the way out, each needs its key (a opens A, b opens B, c opens C). |
| `hard_6_no_way_back` | 25 x 25 | 249 | 1022 | over 2000000 | 57 | fails | One-way gates: 4 must be taken, 14 throw you far back. |
| `hard_7_two_storeys` | 19 x 19 x 2 floors | 294 | 783 | 14488 | 56 | fails | 2 floors, 9 staircases. |
| `hard_8_three_storeys` | 19 x 19 x 3 floors | 436 | 1438 | 36366 | 106 | fails | 3 floors, 16 staircases; the same size as Labyrinth level 1. |
| `hard_9_giant` | 41 x 41 | 658 | 2508 | 75871 | 209 | fails | The biggest on one floor. |
| `hard_10_lost` | 25 x 25 x 3 floors | 688 | 15353 | over 2000000 | 200 | fails | 6 closed areas that wind through each other on 3 floors, joined only by holes in the floor: 5 holes lead on, 40 that look the same throw you back. |
| `easy_1_first_steps` | 7 x 7 | 18 | 51 | 84 | 9 | works | Hardly any wrong turnings. |
| `easy_2_garden` | 10 x 10 | 26 | 88 | 325 | 27 | works | A few short dead ends. |
| `easy_3_warm_up` | 14 x 14 | 38 | 256 | 722 | 60 | works | The step up to the hard ones. |

*With a map drawn on the way* = average of 24 walks by somebody who draws a perfect map while walking and always goes on to the nearest place
not seen yet (without pen and paper it takes far longer). *Lost player* = average of 100 simulated walks by somebody who remembers nothing, turns at random and turns back only at
dead ends. One step = one cell (5 m in Labyrinth level 1). From every place one can get to, the exit can still be reached.

## Text format

A cell is at column `2x+1`, row `2y+1`; the characters between cells are the walls. Row 0 = the top of the picture;
down the picture is +Y in the game. Floors follow each other from the lowest up, with an empty line in between.

- `#` wall / solid, `.` open, `S` start, `E` exit
- `>` `<` `^` `v` in a wall's place: one-way gate, passable only that way
- `a` `b` `c` keys, `A` `B` `C` the doors they open
- `O` a hole in the floor (a dead end): one falls to the same place on the floor below, or, if there is an `o` (closed all round), through
  that to the floor under it
- `U` bottom of a staircase, `D` its top: one cell further AWAY from `U`'s only opening, on the next floor. Two cells
  long like the staircases of `LabyrinthLayout`; the cell under the top and the one over the bottom are solid here.
