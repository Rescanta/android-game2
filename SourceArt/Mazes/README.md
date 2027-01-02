# Mazes of the LABYRINTH levels

Made by `tools/art/mazes.py` (don't edit by hand; `--check` solves all of them again). Mazes 2-48 of the game are:
2 `easy_2_garden`, 3 `easy_3_warm_up`, 4 `hard_1_long_way`, 5 `hard_2_next_door`, 6 `hard_4_round_tower`, 7 `hard_3_roundabouts`, 8 `hard_5_three_keys`, 9 `hard_7_two_storeys`, 10 `hard_9_giant`, 11 `hard_8_three_storeys`, 12 `hard_6_no_way_back`, 13 `hard_10_lost`, 14 `l14_endless`, 15 `l15_stairways`, 16 `l16_one_way_only`, 17 `l17_trapdoors`, 18 `l18_the_abyss`, 19 `l19_the_park`, 20 `l20_orchard`, 21 `l21_castle_walk`, 22 `l22_old_arena`, 23 `l23_canyon`, 24 `l24_hedges`, 25 `l25_brickyard`, 26 `l26_barn`, 27 `l27_sandcastle`, 28 `l28_quarry`, 29 `l29_moss`, 30 `l30_bunker`, 31 `l31_hollow_tree`, 32 `l32_cobbles`, 33 `l33_old_wall`, 34 `l34_stone_cold`, 35 `l35_two_decks`, 36 `l36_turnstiles`, 37 `l37_the_knot`, 38 `l38_the_coil`, 39 `l39_monastery`, 40 `l40_old_ship`, 41 `l41_red_tower`, 42 `l42_treasury`, 43 `l43_ice_caves`, 44 `l44_night_garden`, 45 `l45_sunken_temple`, 46 `l46_deep_mine`, 47 `l47_storm`, 48 `l48_pits` (`--game` -> `World/LabyrinthSketches.inl`). Which LEVEL a maze is in the menu, easiest first: `LabyrinthRules::MazeOrder`, found with `--rank`.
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
| `l14_endless` | 49 x 49 | 998 | 4214 | 163226 | 267 | fails | Very hard: by far the biggest, 60 loops. |
| `l15_stairways` | 27 x 27 x 3 floors | 896 | 2716 | 133201 | 238 | fails | Very hard: 3 floors, 26 staircases. |
| `l16_one_way_only` | 37 x 37 | 571 | 2460 | over 2000000 | 135 | fails | Very hard: 5 one-way gates must be taken, 24 throw you far back. |
| `l17_trapdoors` | 31 x 31 x 2 floors | 752 | 8895 | over 2000000 | 204 | fails | Very hard: 3 closed areas on 2 floors, joined only by holes in the floor; most of them throw you back. |
| `l18_the_abyss` | 29 x 29 x 3 floors | 948 | 10042 | over 2000000 | 277 | fails | Very hard: 7 closed areas on 3 floors, joined only by holes in the floor; most of them throw you back. |
| `l19_the_park` | 30 x 30 | 174 | 671 | 20647 | 34 | works | Very easy, but big: a broad road, short narrow dead ends. |
| `l20_orchard` | 34 x 26 | 178 | 688 | 22027 | 38 | works | Very easy, but big: a broad road, short narrow dead ends. |
| `l21_castle_walk` | 34 x 34 | 204 | 893 | 27473 | 39 | works | Very easy, but big: a broad road, short narrow dead ends. |
| `l22_old_arena` | 30 x 34 | 192 | 802 | 27203 | 37 | works | Very easy, but big: a broad road, short narrow dead ends. |
| `l23_canyon` | 38 x 30 | 208 | 886 | 30525 | 41 | works | Very easy, but big: a broad road, short narrow dead ends. |
| `l24_hedges` | 16 x 16 | 72 | 154 | 864 | 16 | works | Easy: one road, dead ends without turnings. |
| `l25_brickyard` | 19 x 16 | 87 | 176 | 1123 | 18 | works | Easy: one road, dead ends without turnings. |
| `l26_barn` | 16 x 19 | 87 | 193 | 1277 | 17 | works | Easy: one road, dead ends without turnings. |
| `l27_sandcastle` | 19 x 19 | 102 | 229 | 1890 | 20 | works | Easy: one road, dead ends without turnings. |
| `l28_quarry` | 19 x 19 | 108 | 250 | 1944 | 20 | works | Easy: one road, dead ends without turnings. |
| `l29_moss` | 17 x 17 | 103 | 334 | 2239 | 33 | fails | Medium: exit inside. |
| `l30_bunker` | 18 x 18 | 111 | 344 | 2889 | 47 | fails | Medium: exit inside. |
| `l31_hollow_tree` | 20 x 20 | 131 | 443 | 2795 | 43 | fails | Medium: round outline, exit inside. |
| `l32_cobbles` | 19 x 18 | 136 | 400 | 3636 | 47 | fails | Medium: exit inside. |
| `l33_old_wall` | 20 x 18 | 132 | 365 | 3644 | 53 | fails | Medium: exit inside. |
| `l34_stone_cold` | 26 x 26 | 256 | 805 | 11077 | 60 | fails | Hard. |
| `l35_two_decks` | 19 x 19 x 2 floors | 294 | 765 | 12931 | 61 | fails | Hard: 2 floors, 9 staircases. |
| `l36_turnstiles` | 25 x 25 | 262 | 1044 | over 2000000 | 61 | fails | Hard: 3 one-way gates must be taken, 8 throw you back. |
| `l37_the_knot` | 27 x 27 | 288 | 973 | 11702 | 52 | fails | Hard: 40 loops, easy to walk in circles. |
| `l38_the_coil` | 30 x 30 | 258 | 776 | 12692 | 67 | fails | Hard: round outline, exit near the middle. |
| `l39_monastery` | 24 x 20 | 176 | 511 | 5828 | 54 | fails | Medium: exit inside. |
| `l40_old_ship` | 16 x 16 x 2 floors | 208 | 519 | 8352 | 38 | fails | Medium: 2 floors, 7 staircases. |
| `l41_red_tower` | 29 x 29 | 278 | 970 | 11645 | 58 | fails | Hard: round outline, 26 loops, exit near the middle. |
| `l42_treasury` | 20 x 20 | 210 | - | 5165 | 31 | fails | Hard: 3 locked doors on the way out, each needs its key. |
| `l43_ice_caves` | 20 x 20 x 3 floors | 489 | 1678 | 40056 | 120 | fails | Hard: 3 floors, 18 staircases. |
| `l44_night_garden` | 23 x 23 | 222 | 878 | 180562 | 43 | fails | Hard: 2 one-way gates must be taken, 5 throw you back. |
| `l45_sunken_temple` | 31 x 31 x 2 floors | 794 | 2620 | 119215 | 238 | fails | Very hard: 2 big floors, 15 staircases. |
| `l46_deep_mine` | 31 x 31 | 446 | - | 27841 | 85 | fails | Very hard: big, 3 locked doors on the way out, each needs its key. |
| `l47_storm` | 27 x 27 | 269 | 1138 | 388393 | 65 | fails | Very hard: 4 one-way gates must be taken, 12 throw you far back. |
| `l48_pits` | 23 x 23 x 2 floors | 423 | 2055 | over 2000000 | 94 | fails | Very hard: 2 closed areas on 2 floors, joined only by holes in the floor; most of them throw you back. |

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
