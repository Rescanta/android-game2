# Android game 2 (Unreal Engine 5.9, C++)

Personal mobile game, sideloaded to my phone over USB or Wi-Fi (wireless debugging, already paired).
Not published yet; a Google Play version is being prepared (see STORE VERSION). Same phone and workflow as `~/Code/android-game` (Red Ball, Godot).

## Game
Single-player first-person shooter, landscape, touch first. Size budget: ideally < 400 MB (more is OK).
- **Map `Lake`** (only map so far): built from the user's reference video (sunny yard on a lake shore: IBC tank
  in a cage, mossy boulders (`/Game/Boulder`; were white hydrangeas), wooden tripod, planks, stone-lined bank) + the whole lake around it (natural egg shape, ~111 x 85 m radii with bays; map 564 x 600 m). Grass ring
  walkable all the way round (no bushes: the user took the low-poly ones for rocks one can walk through; solid rocks stand there instead, `AddBushRock`; shot `02c_meadow_edge`) (forest kept >= 30 m from the water, unlike the video's far shore), invisible boundary
  at the edge, past it a FOG bank (`FLakeTerrain::FogLayer*`: 4 see-through unlit sheets one behind the other, the
  first two thin ones ~2 m and 0.6 m INSIDE the walkable area so it thickens gradually, sheets fade out within ~4 m of
  the camera (`M_FogSheet`), the last solid 7 m past the boundary): bare, dead 3D trees in it (FOG TREES below), no hills. Bumpy ground (`FLakeTerrain::BumpMetres`, yard flat; no extra triangles). Big ~1 m stones by the house, across the
  lake and in 3 spots of 3 (`FLakeTerrain::BigStones`; each its own mesh + invisible BOX collider, `ALakeWorld::MakeStoneCollider` /
  `FBigStone`: the player walked through the rocks' convex hulls on the phone; meadow rocks >= 0.55 scale and yard boulders (mossy ones too) get
  boxes too, `Lake.StonesBlock` test). Sky dome `M_Sky` (IsSky: mobile draws the SkyAtmosphere only on one). Trees are the full 3D models only within the TREES distance or
  where the sniper rifle points (`World/TreeImpostors`), simple 3D models (`SM_TreeFar_<n>`) elsewhere (each tree has
  its own instance in both layers, the unused one shrunk to nothing; only switching trees change, layers are never rebuilt, so nothing blinks). Grass: very dense coded tufts only in a patch centred 5 m ahead of the camera (`FGrassRingRules::AheadM`: they sink away 18-23 m in front, 8-13 m behind)
  (`World/GrassRing`: dense near / sparse far, sinks into the ground at the edge, unlit, wind sway in the vertex
  shader); tufts > 9 m from the patch's centre have a third of the blades, each wider (`SM_GrassTuftFar_*`, `tools/build-grass-tufts.sh`); WHILE AIMING, with any gun, flat 2D grass on every grass spot of the map (`World/GrassField`, laid out
  once, drawn only then; user's wish: no bare green ground beyond the grass; shots `87o`-`87q`) (faster than the 3D patch it replaced: 43 against 37 fps; drawn ALL the time it is far too slow: 42 -> 28 fps in the yard); through the sniper's scope a black ring (`ScopeMask`) keeps everything outside its circle from being drawn (+5 fps); flat 2D
  grass cards (`SM_GrassCard`, `M_GrassFar`) in a ring out to 45 m, rising where the tufts sink away. Made-up extras: 2-storey house of red field stones (the user's photo `SourceArt/Reference/house_stone.jpg` -> `tools/art/house_stone.py` -> `T_Brick` / `MI_Brick`, longest stones 6 cm (user's wish, `HOUSE_STONE_TILE`); the code still says brick)
  (enterable, stairs), pier, footpath round the lake.
  HUT ON CHICKEN LEGS (user's picture `SourceArt/Reference/chicken_hut.jpg`; `World/ChickenHut`, rules + layout in
  `World/ChickenHutRules.h`, `Tests/ChickenHutTests.cpp`): log cabin on the meadow across the lake
  (`FLakeTerrain::HutFrame`, ground flattened + kept free of trees/stones, `HutFlatten` / `IsNearHut`), legs ~2.2x
  the picture's (floor 12.55 m up), walkable inside (stove, table, bench, cauldron) (no way up on foot).
  Modelled in BLENDER FROM CODE (`tools/art/chicken_hut.py`, procedural numpy textures) -> `tools/build-hut.sh
  [--preview]` -> `/Game/Hut` (always cooked). Legs = thigh/shin/foot meshes on hip/knee/ankle joint components
  (ready to animate a walk later). The meshes don't collide; invisible boxes (`ChickenHutRules::CollisionBoxes`:
  walls, roof, ramp under the steps) and leg capsules do (per-triangle collision isn't built in the -nullrhi tests).
  Casts real sun shadows (cinematic flag) so the room is shaded; warm point light inside.
  There ONLY on Lake days with archers in it (user's wish: days 5-9 and 14, only missions with "d" in the user's list; `HutArcherRules::IsHutOnDay`, `ALakeWorld::IsChickenHutOnDay`, `AChickenHut::SetPresent`; hut shots bring it back).
  ARCHERS hold it (`World/HutArchers.h`, `FHutGarrison::ToCome`, how many: `HutArcherRules::CountOnDay` = 14 on day 5, 18 on day 6, 12 on day 7, 18 on days 8 and 9; day 14 without end): 2 on the porch shoot, 2 wait
  inside; a fallen one outside is replaced from inside and a new one appears inside until all have come. On top of the waves (which go on around them,
  `FLevelPlan::HutArchers`), but the day can't end before all are dead; objective in the briefing, "N left" on the HUD. Shots `03i_hut_archers`, `35*` (briefings of days 1 and 4-13, day 6 played).
  It WALKS (`World/ChickenHutWalk.h/.cpp` plain C++ + tests; `AChickenHut::Tick`): from where it was built it walks
  1.6 m/s along the meadow (`FHutRoute`, `WalkAngle` 0.4 rad round the lake at the hut's shore distance), turns round
  on the spot, walks back, turns round and goes again, forever, NEVER standing still (user's wish), on every day but the last.
  DAY 14 it HUNTS the player (user's wish; `World/ChickenHutHunt.h/.cpp` `FHutHunt`, plain C++; `AChickenHut::SetHunting`, test `LastDay.HutHunt`): it stands still while both archers' posts on the porch
  see the player from a comfortable distance (goes for 200 m, moves again past 250 m, though arrows reach further, so one step away never helps); hidden for 1 s or too far, it turns or walks (2.5x pace, fells trees
  in its way) to the nearest place where both do; if there is none (inside the house) it prowls close by. The STAIR WAS
  REMOVED (user's wish; the porch can't be reached on foot; `Stair*` numbers in the rules are leftovers).
  Feet: `FHutGait` (planted feet never slide, one foot swings at a time in an arc, toes curl), legs posed by 2-bone IK
  (`SolveLeg`, knee bends backwards); the player on the floor / porch rides along. Trees / stones kept off the walk band
  (`IsNearHut` covers it). Shots `03g_hut_walking` (`FShot::HutSeconds`, `AChickenHut::ShowAt`); video of its walk: `tools/hut-video.sh` (offscreen, -hutvideo, 1/30 s of walk per frame -> `Saved/Videos/hut_walk.mp4`).
  Player can swim, but a CROCODILE (`World/Crocodile`, primitives) strikes the instant the feet are 35 cm+
  deep in the lake (`CrocodileRules::AttackDepthCm`, `FWatch`): no warning, never seen before, the player is frozen
  as it bursts out of the water in front of the camera and its jaws shut 0.35 s later = dead ("Eaten by a crocodile"
  on the death screen; invincibility survives it). The jellyfish it replaced are gone.
  LANDMINES (`World/LandmineRules.h`): on the house roof, dead at once (none on the pier any more, user's wish: enemies walk out along it, `EnemyNav::PierWaypoint`; test `Enemy.PlayerOnThePier`). The eyes are INSIDE that blast (a sphere isn't drawn from inside), so
  `AShotEffects::SpawnLandmineBlast` bursts clumps of fire in rings round the player (yellow -> red -> black smoke) + fire flash (`GetBlastFlash`) + view shake. Shots `85*`.
  PIER: its deck is ONE box with the boards drawn on it (`T_PierDeck`, `tools/art/pier_deck.py` -> `tools/build-pier.sh`): real gaps between boards got thinner than a pixel far away and made a moire
  of bent dashes (the phone has no anti-aliasing; the same goes for any row of thin gaps or bars). Shot `07b_pier_deck`.
  LAKE: real water + lake bed only in a 5 m band from the shore (`FLakeTerrain::ShoreBandMetres`), 3 m deep by then
  (`LakeFloorDepth`, steep, so the crocodile comes soon); further out one flat water sheet with nothing under it but an
  invisible floor ("LakeFloor" box, giants wade on it); shots still splash on it (`ShotFx::WaterCrossing`).
  Trees just inside the fog are half as many as before (forest strip `R < 0.09`).
  TREE PICTURES MUST LOOK LIKE THE 3D TREES (the user saw a tree turn into "another kind of tree" at 50 m): `tools/art/tree_views.py` renders each tree's bare colours + directions from 8 sides
  (`T_TreeViews`, `T_TreeViewsN`), `M_TreeView` turns the picture to the camera, picks the side and lets the game's own sun light it; the simpler 3D versions keep every leaf (`tree_lods.py`), and the leaves' mips keep their
  coverage. All by `tools/build-tree-views.sh`; test `Lake.TreePictures`; compare shots `80c`, `80d` with `-treenear=5` (all pictures) and `-treenear=300` (all models).
  NO TREE OUTSIDE THE FOG IS EVER A FLAT PICTURE (user's wish, 31 Dec 2026): past the TREES setting's distance (user's wish: HIGHEST the whole map, HIGHER 125 m; MEDIUM 30, LOW 15 m; Castle Defence 50 / 50 / 30 / 15; the trees in the fog are the same on all) each of them is a simple 3D model of at most 100 triangles made from its own full model
  (`SM_TreeFar_<n>`, `FTreeImpostorRules::FarMesh`, `tools/art/tree_far.py` -> `tools/build-tree-far.sh`: pines = jagged skirts, the others = bunches of two crossed pictures of their own leaves, `M_FoliageFar`), swapped like the pictures were
  (nothing is rebuilt). Castle Defence still uses the pictures. Compare: shots `80c`, `80d` with `-treenear=300` (full models) and `-treenear=5` (simple ones; + `-flattrees` = the old pictures); tests `Lake.TreePictures`, `Lake.GroundCollision`.
  FOG TREES (user's wish, 31 Dec 2026: simple, scary, no leaves): 5 bare, dead trees modelled from code (`tools/art/dead_trees.py` -> `tools/build-dead-trees.sh` -> `/Game/DeadTree`; 100 triangles near, 21 from ~37 m with thicker branches: user's numbers).
  ONE row of ~420 real 3D ones (`GetFogTreeLayers`), behind it, deep in the fog, a row of ~430 flat pictures of the same trees (`GetFogPictureLayers`, `dead_tree_pictures.py`, `M_DeadTreeView`; user's wish: not 850 real ones). Those pictures TURN TO THE CAMERA:
  the older fixed ones of whole clumps looked squashed from the side ("2d in a bad way").
  Shots `87i`-`87m`, `06b`.
  SIX LEAF COLOURS (user's wish, Lake map only; `World/TreeColours.h`, test `Lake.TreeColours`): green, pink-white, deep green, golden yellow, autumn orange, maple red, the same chance for every leafy and twisted tree. Only colours real trees have (user's wish: the bright red, violets and blue of before looked weird). `Leaf()` is darker than on screen, the sun lightens it.
  10 GREEN SPRUCES (the user's "eglės"; `ALakeWorld::NumSpruces`, `FBag::DrawFor`), spread round the lake. HARDLY ANY TREE CLOSE TO THE FOG (user's wish): all but 3 of those within 14 m of the edge are moved to 20 m or more from it (`CloseToFogMetres`, `FarFromFogMetres`, at the end of `BuildVegetation`).
  The old tree is always green.
  Drawn from shuffled packs of six (`FBag`, own random streams); each tree carries its colour as 3 floats of custom instance data, read by `M_Foliage` / `M_TreeView` (0 = as the texture; a falling tree gets it as parameter `Recolour`), so no extra draw calls.
  All by `tools/build-tree-colours.sh`. Shots `80c`, `80d`, `06b`.
  BARK (user's photo `SourceArt/Reference/old_tree_bark.jpg`): EVERY tree on every map (lake, castle, fog pictures, the walking tree) wears it:
  `T_QT_Bark` (plain parts quilted into a seamless tile) + tint `photo_bark.TINT`; no extra triangles. The OLD TREE (`SM_OldTree`, `/Game/OldTree`, 12.6 m, modelled
  round the whole photo incl. the bare wood, ~14.5k triangles) stands once in the yard behind the spawn (`ALakeWorld::OldTreeLocal`): solid, fellable,
  picture 15 (`SM_TreeCard_15`) far away. `tools/art/old_tree.py`, `photo_bark.py` -> `tools/build-old-tree.sh` (also redoes the tree pictures). Shots `80*`-`82`.
  GROUND UNDER THE GRASS = the user's photo (`SourceArt/Reference/lake_grass.jpg` -> `T_Grass`, `tools/art/lake_grass.py`, 1.7 m per picture; user's wish: wherever tufts grow, nothing else shows
  under them): `M_Terrain` lets gravel / dirt in only past `FLakeTerrain::GrassMaxGravel / GrassMaxDirt` (the same limits as `IsGrassSpot`) and draws the footpaths per pixel (`PathEdgeMetres`, `PathStrips`,
  `PathAlpha` = the ground's vertex alpha; test `Lake.PathEdge`). `GrassTint` near, `GrassTintFar` (the tufts' green) from 20 to 45 m. Castle Defence sets its own grass picture + tints. Shot `02a_grass_ground`.
  PATHS + SKY from the user's photos (Lake map only): footpaths = `T_Path` (`SourceArt/Reference/path_ground.jpg` laid flat + quilted, `tools/art/path_texture.py`;
  shown up to where the tufts begin; user wants it dark: tint in `material_terrain`). Sky = `M_LakeSky` / `T_LakeSky`
  (`lake_sky.jpg`: its blue by height + its cloud set round the sky, `tools/art/sky_texture.py`); at sunset / night / sunrise the engine's sky with the clouds tinted
  (`DayRules::PhotoSky`). Other maps keep `M_Sky`. `tools/build-lake-photos.sh` redoes both (and the house walls). Shots `83*`.
  BIG OLD CASTLE ACROSS THE LAKE (Lake map only; user's mossy stone block wall photo `SourceArt/Reference/lake_castle_wall.jpg` -> `T_LakeCastleStone` / `M_LakeCastleStone`,
  `tools/art/lake_castle_wall.py` -> `tools/build-lake-castle.sh`; layout `World/LakeCastleRules.h`, geometry `World/LakeWorldLakeCastle.cpp`, tests `Tests/LakeCastleTests.cpp`):
  stands across the lake (`FLakeTerrain::LakeCastleFrame`, flattened clearing `CastleFlatten`, widened shore behind it, clear front vista to the water, avoided by `ChooseAcrossEntry`; walkers go round its walls, `EnemyNavLocal::RoundLakeCastle`: a quarter of them used to be stuck behind it for good, test `Level.EveryoneArrives`
  and `FHutHunt`); 3 full walkable enclosed interior storeys (4.5 m each, open arched front gatehouse with raised portcullis & back sally-port, arched lookout windows, pillars, oak beams,
  wall torches) + walkable 4th-level crenellated roof battlements (`13.95 m`) + gatehouse overlook (`15.45 m`) + 2 accessible front corner watchtowers (`18.45 m`, 6 climbable stone stairs
  with solid medieval stone/wrought-iron/dark-oak handrails across all flights, stairwell balustrades, gatehouse deck rear drop, watchtower bridge landings & back sally-port steps)
  + upper keep donjon (`20.4 m`) + 2 taller rear spired corner towers (`~26.5 m`), with upright castle-local metre UVs and drawn ground shadows. Shots `84*`.
  SPIDERS (user's wish; `World/LakeCastleNav`, `FNest`, `ALakeGameMode::TickCastleSpiders`, tests `LakeCastle.Spider*`): while the player is on its ground floor 2 come at once and 2 more every 30 s on the
  second floor (at most 8 alive), and walk down the stairs to the player (`AEnemyBase::RouteThroughLakeCastle`); every mission, not counted for it, none once it is won.
- **Sun stages + drawn shadows**: the sun NEVER moves during a level; each level has one of 8 fixed stages in turn
  (`DayRules::Stage`, `StageForLevel` = (level-1) % 8): noon overhead, +3 h, +3 h, +3 h, sunset (8 deg), NIGHT
  (moonlight, darker exposure held by `ALakeWorld::PostProcess`, unlit grass/fog/pictures dimmed via MPC `Unlit`),
  sunrise, morning. The sun casts real shadows ONLY from enemies and allies (`bCastShadowsFromCinematicObjectsOnly`
  + `World/CinematicShadows.h` marks their parts); trees, bushes, rocks and the house get DRAWN shadows: painted on the
  CPU per stage (`World/ShadowPainter`, casters collected in `BuildVegetation` / the house) into a 2048² texture over the
  map, kept per stage, shown by terrain / water / grass materials (`ShadowTex` + MPC `ShadowRect`, `build_content.py`
  `drawn_shadow`). At night: 2 FIREPLACES (`World/Fireplace`, `FLakeTerrain::FirePlaces`: yard near the spawn + across
  the lake; flickering light, drawn tree shadows away from the fires, unlit grass glows near them via MPC FireA/B) and
  the player's TORCH (`TorchRules`, spotlight on the camera, casts real shadows; `r.Mobile.EnableMovableSpotlightsShadow`).
  Offscreen check: `tools/shots.sh -sunstage=N [-shots=01,30] [-dumpshadows]` (`Saved/shadows_N.pgm`).
- **SURVIVAL map choice** (main menu EXTRAS -> SURVIVAL -> `EMenuScreen::SurvivalMaps`, `AFPSHUD::DrawSurvivalMaps`,
  `Game/SurvivalMaps.h` + tests): cards in two rows, each a picture of the map + its name + TWO records (user's wish: every map one can play by two shows
  "1 PLAYER: .." and "2 PLAYERS: .." everywhere, also outside multiplayer: these cards, HOST GAME's, EXTRAS' buttons, each box of the labyrinth grid; `ALakeGameMode::GetRecordLine`, test `Game.MapRecords`):
  FOG (= SURVIVAL below), RUINS (= SURVIVAL 2 below), GRAND CASTLE (= Floors 1–5 + Open-Air Rooftop below), BIG CASTLE and NOTHINGNESS (FOG's waves and saves
  on multiplayer's plain square, NO shop and no money (user's wish): multiplayer's weapons + 5 grenades, full again every wave, `AFPSCharacter::UseWaveWeapons`; pistol AND shotgun never run out there, by two as well, `IsEndless`: `?Survival?Nothingness`, `ALakeGameMode::IsNothingness`, record `BestNothingnessKills`, save `bNothingness`; always open, the others wait for 3 castle days; test `Game.NothingnessAlone`).
  BIG CASTLE SURVIVAL (user's wish, 2 Jan 2027; `Game/BigCastleRules.h`, `Game/LakeGameModeBigCastle.cpp`, tests `BigCastle.Rules / FoesFindTheWay / WholePlay`): start with PISTOL + KNIFE and 0 €; wave 1 = 6 spears, wave 2 = 4 spears + 2 bows (the user's numbers),
  then those two by turns, +10% health and +1% damage a wave. 2 s after the last dies the SHOP opens (NEXT WAVE in it), WITHOUT the damage upgrade for any weapon (`FArsenal::bNoDamageUpgrades`, `Shop::HasUpgrade(Arsenal, ...)`; lengths of wall / wire are still sold); no soldier, no saves; the next wave starts where the player stands.
  RECORD = wave, then kills (`BigCastleRules::FRecord`, `BestBigCastleWave / BestBigCastleKills`). MAP: all enemies as red dots that blink ONCE IN 3 SECONDS (0.6 s on; those on the other floor as rings). They appear out of sight 24-48 m of walking away and find the way by `World/BigCastleNav` (1 m cells, both floors, stairs; multiplayer uses it too);
  one stuck and unseen for 12 s turns up elsewhere. The cistern's pools are closed off for walkers (`BigCastlePoolGuard`). Shots `98p*`-`98t`.
  BIG CASTLE (`World/BigCastleLayout`, `World/LakeWorldBigCastle.cpp`, `World/BigCastleTorches`) MUST NOT FLICKER (the user saw it): no two surfaces that look different in one plane; test `World.BigCastleNoFlicker` lists every such place one can see, and torches stuck in stone.
  So floors end INSIDE the walls (`SlabIn`), door sills wear the floor's stone, door frames stand 3 cm into the opening. Only the 16 nearest torches give light, each faded out before another takes its place (test `World.BigCastleTorchPop`; at full strength walls went light and dark at once). Shots `90`-`99n`.
  Pictures = offscreen renders cropped to 768x432 in `SourceArt/MapPreviews/T_Map*.jpg` -> `tools/build-previews.sh`
  -> `/Game/UI/T_MapFog`, `T_MapRuins`, `T_MapGrandCastle`, `T_MapNothingness` (`/Game/UI` in `DirectoriesToAlwaysCook`).
- **SURVIVAL mode** (FOG card; `Game/SurvivalRules.h` + tests): the map reloads with "?Survival" and the same
  `ALakeWorld` builds a flat square field instead (`FLakeTerrain::MakeArena`, 120 x 120 m, `bArena`; no lake, trees,
  house, NO grass at all: the floor is plain lit grey, `ALakeWorld::ArenaFloorMaterial` = the engine's
  BasicShapeMaterial) in grey height fog: thin where the player starts (80 m seen within 6 m of the middle), thickening fast
  away from it to 3 m (can't see a thing) from 16 m out (`SurvivalRules::VisibleMetres`), `ALakeWorld::UpdateArenaFog`.
  Start shop with the KNIFE and 20000 € (no briefing); player in the middle. Called WAVES on screen (the code counts
  them as levels): each wave = 6 spear creatures that never throw (melee only, `AEnemyCreature::MakeSurvivor`),
  coming from IN FRONT of the player, spread out in a wide arc ~7 m apart, one further ahead (`GroupSpawn`); each
  wave +10% health and +1% damage (at least +1). 3 s after the last dies ("WAVE N CLEARED - SHOP!"): +5% max health
  (`HealAfterWave`) and the SHOP opens (end-of-wave menu under it: NEXT WAVE / SHOP / SAVE ...).
  Square minimap where the lake one is: the player always, the creatures blink (on 0.6 s every 2 s). "KILLS: N" on screen; highscore = most
  kills (`BestSurvivalKills`, on its card). Saves keep their mode (`FLakeSaveEntry::bSurvival`, newest 2
  survival saves kept, `ULakeSaveGame::Trim`); loading one from the other mode reloads the right map. Offscreen:
  `SHOTS_MAP="/Game/Maps/Lake?Survival" tools/shots.sh`.
- **SURVIVAL MULTIPLAYER** (MULTIPLAYER on the SURVIVAL screen -> HOST GAME / JOIN GAME; `Game/MultiRules.h` +
  `Tests/MultiTests.cpp`, `Game/LakeGameState`): two phones on the same Wi-Fi or over the internet, UE replication (listen server). HOST reloads
  the map with `?listen?NewGame?Survival?Multi`; JOIN finds it (WHO CAN JOIN below) and opens `<ip>?Survival?Multi`
  (the options make the joining phone's `ALakeWorld` build the same square). The same survival waves (`SurvivalRules`),
  first group 3 s after player 2 is in, around the middle of the living players but never within 20 m of either
  (`MultiRules::KeepAwayFromPlayers`, `MinEnemySpawnMetres`); no shop, no saves, no world pause (the
  menu opens over the running game). Plain grey square (`FLakeTerrain::MakeMultiArena`: the plain test floor, no grass)
  walkable to 60 m, fog ONLY as a band of see-through sheets at the edges (`ALakeWorld::BuildEdgeFog`, the first ones
  inside the wall, the last solid) past an invisible wall. Both have PISTOL (unlimited: reserve kept full,
  `MultiRules::KeepUnlimitedFull`; the HUD shows only the magazine count), KNIFE, SHOTGUN, WALL GUN (1 shot; each player's own wall stands on its own, `AWallBlock::Raise` `Builder`) and 5 GRENADES (`MultiRules::Grenades`, no weapon slot: GRENADE button where DETONATE
  is otherwise, left of JUMP / G / left shoulder, `AFPSCharacter::ThrowGrenade`); all refilled every wave (`RefillAll`).
  +5% health after each wave like survival; a fallen player comes back at the next wave (`AFPSCharacter::Revive`); both down = game over (host: PLAY AGAIN =
  `ServerTravel`, player 2 follows). Players never hurt each other (shots pass through). Networking: the host runs all
  creature AI; enemies replicate movement, Health (`OnRep_Health`: flinch / yell / fall) and the spear brain state
  (`RepSpearState`); a joining phone's hit goes `ServerHitEnemy` (headshot flag) and its shots `ServerShot` ->
  `MulticastShot` (the other phone draws the tracers + spatial shot); walls and grenades are made by the host (`ServerRaiseWall`, `ServerThrowGrenade`) and shown on the joining phone by `MulticastRaiseWall`, `MulticastGrenade` (a harmless copy) and `MulticastBlast`; player Health replicates (`OnRep_Health`,
  `ClientHurtFrom` for the red arrows). The joining phone has no game mode: its HUD reads `ALakeGameState` (level,
  kills, waiting, game over); the other player is their created 3D character (`BuildThirdPersonBody` -> `UCharacterFigureComponent`, owner-no-see, real `FWeaponModelKit` held weapon in their chosen weapon colour, smooth leg walk swing; the
  view-model gun is owner-only; partner's orange dot on the minimap stays). Record `BestMultiKills` (on the SURVIVAL screen's MULTIPLAYER button). Headless check: two `UnrealEditor-Cmd
  -game -nullrhi` processes, host `"/Game/Maps/Lake?listen?NewGame?Survival?Multi"`, client `"127.0.0.1?Survival?Multi"
  -mpbot` (that player turns to the nearest creature and fires, `AFPSPlayerController::TickBot`; works on the host too; rendered offscreen under Xvfb it saves `Saved/Screenshots/mp_<client|host>_N.png`; `-charlook=o,t,p,s,f,m,h,hc,wc` sets each phone's look for tests).
  WHO CAN JOIN (user's wish, 1 Jan 2027; `Net/OpenGames.h`, `Net/WifiPlay`, test `Game.OpenGames`), over the internet and on the Wi-Fi alike: HOST GAME has ANYONE CAN JOIN / PRIVATE over the map cards (`?Public` / `?Private`). JOIN GAME = a list of the games open to anyone with
  map + what is going on there ("waiting for a player", "fighting alone, wave 5"; full ones aren't shown), one tap joins (`EMenuScreen::OpenGames`, `AFPSHUD::DrawOpenGames`); TYPE A CODE for private ones. No IP addresses to type any more: on the Wi-Fi the joining phone asks every address of its home network (UDP 7787), the host answers; a private
  game answers only to its code, which is asked for again at the door (`PreLogin`, `?Code=`). Internet: the room's attributes OPEN + GAME; open games go over Epic's relay, so strangers don't see each other's IP address (about 50 ms each way measured from the PC), unless BOTH switched RELAY off in SETTINGS > MULTIPLAYER (user's wish, `FGameSettings::bRelay`, shot `19zn`). Nobody's name is sent (`UGunsLocalPlayer`). PC check: `-netbrowse=internet` / `-netbrowse=wifi` joins the first open game;
  Wi-Fi host `-wificode=123456`, other one `-wifijoin=123456`. Shots `19zl`, `19zm`.
  OVER THE INTERNET (user's wish, 1 Jan 2027; `Net/InternetPlay`, rules `Net/InternetRules.h`, test `Game.InternetPlay`): no server of ours, the host's phone stays the server. Unreal's networking is unchanged and talks to a socket on its own phone (`Net/LocalUdp`, 127.0.0.1);
  `FInternetPlay` carries those packets through Epic Online Services P2P (straight, or over Epic's relay). Host = `?Internet` in the options -> no account, a random device id -> a room at Epic named after a 6-digit CODE; the friend types it (`EMenuScreen::JoinCode`). Nothing is sent to Epic before HOST / JOIN under INTERNET.
  Epic's five values: `~/.android-keys/guns-and-monsters/epic.txt` (PRODUCT_ID, SANDBOX_ID, DEPLOYMENT_ID, CLIENT_ID, CLIENT_SECRET; never in git) -> `tools/stamp-build.sh` -> git-ignored `Net/InternetKeys.h`; without them the menu offers only Wi-Fi. PC check, two games: host `"...?listen?NewGame?Survival?Multi?Internet" -internetcode=123456 -internetnewid`, other one `-internetjoin=123456 -internetnewid -mpbot` (`-internetrelay` on both = over the relay). A friend whose game was killed can come back at once (`KnockAgain`, a second hello = a new port); the room survives the host being in another app.
  ON EVERY SURVIVAL MAP (user's wish: the same weapons, no shop): HOST GAME -> `EMenuScreen::MultiMaps` (`AFPSHUD::DrawMultiMaps`): FOG / RUINS / GRAND CASTLE (locked like the
  SURVIVAL cards) and NOTHINGNESS (the plain grey square above, always open). `MultiRules::EMap`, host option `?MultiMap=<name>`; the joining phone learns the map from the
  engine's welcome (`ALakeGameMode::GameWelcomePlayer` -> `RedirectURL`, read by `ALakeWorld::MultiMapOf`), so both phones need the same version. In multiplayer the game mode is always `bSurvival`
  (never `bSurvival2` / `bGrandCastle`): what depends on the map asks `ALakeWorld::GetMultiMap()`. Same melee waves everywhere (spears aren't replicated), each map its own music, minimap (partner orange) and
  fog (FOG: every phone's own, round the middle). GRAND CASTLE: these melee waves instead of its own survival; they come on the storey the players are on (on the roof up the stairs) and find the way through halls and stairs with `World/GrandCastleNav` (1 m grid, distances from each player,
  wall-gun walls are obstacles; players walled in completely: they beat the wall down, `bWalledOff`, `MulticastWallDown`). Its own record per map (`MultiMapKills`, by `FMapInfo::Option`; `BestMultiKills` = the best on any map, all that older saves know). Tests `Game.MultiMaps`, `World.GrandCastleNav`;
  shots `19z7_multi`, `19z8_multi_maps`; headless check as above + `?MultiMap=Ruins` on the host (the host bot also presses PLAY AGAIN).
- **Create a Character** (multiplayer only; CHARACTER button on `AFPSHUD::DrawMultiScreen` -> `EMenuScreen::CharacterCreator`, `UI/FPSHUDCharacter.cpp`; rules, palettes, 64-bit packing, clamping, save/load & safe-zone layout in `Game/CharacterLook.h/.cpp`; shared 3D figure in `Player/CharacterFigure.h/.cpp`, studio turntable room in `World/CharacterPreviewRoom.h/.cpp` at `(0, 50000, 200000)` in lighting channel 1, pre-warmed on `Multi` and covered until `IsDrawable`; tests `Tests/CharacterTests.cpp` `AndroidGame2.Character.*`): drag left side to turn 360°, right panel picks 5 distinct outfits (`T-SHIRT`, `HOODIE`, `ARMY VEST`, `TRACKSUIT`, `OVERALLS`) + top & trousers colours, skin colour, 7 faces, 8 masks (`NONE` + `BALACLAVA`, `GAS MASK`, plain white `HOCKEY`, `BANDANA`, `SKI GOGGLES`, `CYBER VISOR`, `WELDING MASK`; no skull anywhere), 5 always-worn helmets (`COMBAT`, `TACTICAL`, `MOTORCYCLE`, `HARD HAT`, `KNIGHT`) + helmet colour, and weapon colour (`ORIGINAL` button or a colour, tints both own first-person gun in multiplayer and remote figure's held weapon), plus `CLOSE UP`/`FULL BODY`, `RANDOM`, `BACK`. COLOURS HAVE NO NAMES (user's wish, 2 Jan 2027): all are picked from ONE palette of 20 x 20 (`FCharacterLook::PaletteColor`: greys, skin tones, hues pale to dark, muted hues; tap or drag over it, `AFPSHUD::DrawPalette / PickCharacterColor`; on OUTFIT the TOP / TROUSERS buttons say what it colours). Looks saved before that get the nearest colours (`FromFirstVersion`, which the shots use too). Auto-saved in `GameUserSettings.ini` (`[/Script/AndroidGame2.CharacterLook]`), replicated as `RepCharacterLook` (uint64, host-clamped) + `RepHeldWeapon` (uint8) on `AFPSCharacter` (survives late arrival & revive; capsule unchanged). Modular parts procedurally generated in Blender (`tools/art/character.py`, `tools/art/import_character.py`) -> `tools/build-character.sh` -> `/Game/Character` (always cooked in `DefaultGame.ini`, <= 6000 tris worst case, textures <= 512 px, `M_CharPart`/`M_CharFace` parameter tinting). Shots: `tools/shots.sh -shots=char` (`char_page_*`, `char_grip_*`, `char_ingame_*`). EVERY ordinary weapon has its own hold (`PoseFor` in `CharacterFigure.cpp`; Castle Defence for two has them all): a new weapon needs one there, shots `char_hold_<its number>`. In the Labyrinth's roofed rooms the figure is lit by the room, not the sun (`SetIndoors`).
- **CASTLE DEFENCE + LABYRINTH FOR TWO** (user's wish, 1 Jan 2027; `Game/LakeGameModeMulti.cpp`, `MultiRules::HasOwnRules`, tests `Game.MultiMaps`, `Game.MultiCreatureLook`, `Labyrinth.GatesAndKeys`): HOST GAME -> CASTLE DEFENCE / LABYRINTH (then the level grid, `bLabyrinthForTwo`:
  the levels this phone has open; option `MultiMap=Labyrinth<maze>`). Also a MULTIPLAYER button in EXTRAS. The world never stops for two: no briefings, no shop, no saves, no difficulty, no codes. What the HUD says is written by the host (`ALakeGameState::Board`, `FMultiBoard`, `DrawMultiBoard`).
  Joined like every other multiplayer game (WHO CAN JOIN: open or private, internet or Wi-Fi; the list says the day / the labyrinth).
  CASTLE: the same 9 days, one after the other; pistol (endless) + knife, EACH PHONE HAS ITS OWN weapons lying on the floor, full again every wave; one ally each (fighter: host, gunner: player 2; `Ally/AllyPlayers.h`); a fallen player is back at the next wave, +40% health every new day; castle map for free. Record: the best day (`BestMultiCastleDay`).
  LABYRINTH: both must stand at the exit to win; keys count for both, gates stay open while either is in them; a fallen player is back beside the other after 30 s; same enemies by the clock; an escape counts on both phones (next level; the time is a record of two, `LabyrinthTimesForTwo` by MAZE, apart from `LabyrinthBestTimes`).
  NETWORK: creatures of every kind are built on the joined phone from `FCreatureLook` and shown by `FCreatureShow` (`Enemy/EnemyCreatureNet.cpp`); the host believes the joined phone's position (`TrustTheirPhone`; not while a flyer carries it), bombs / rockets / blaster are told both ways. A player moved by code on their own phone: only with
  `AFPSCharacter::PlaceAt` (the engine joins two saved moves and would put them back otherwise). Check: `tools/multi-test.sh CastleDefence 300`, `tools/multi-test.sh Labyrinth2 110`.
- **CASTLE DEFENCE mode** (was "Defend Castle", before that "Castle Survival", which the code still says; main menu EXTRAS -> "CASTLE DEFENCE"; `World/CastleLayout.h/cpp` + `World/LakeWorldCastle.cpp` + `Game/CastleSurvivalRules.h/cpp` + `Tests/CastleTests.cpp`): reloads the map with `?Castle` and `ALakeWorld` builds a hilltop 3D medieval citadel (warm honeyed ashlar limestone, pale alabaster Gothic arches/columns/quoins, charcoal crag foundations, royal slate-blue flared spires + golden finials, billowing crimson & cobalt banners, shadowed cobblestone courtyard, central octagonal turquoise fountain, 4 pink-blossom/leafy garden parterres with 3D grass and 4 solid mossy boulders each (`/Game/Boulder`, `tools/build-boulder.sh`: they replaced low-poly hydrangeas the user took for stones; shots `77*`), 6 glowing fire braziers, enterable vaulted Great Hall with iron portcullis, sweeping stone staircases, 360° walkable ramparts, twin NW/NE high sniper lookout watchtowers, and a wide-open North Sky-Terrace overlooking an alpine valley lake, forest, and distant 3D snow-capped mountain range; invisible cliff barrier `CastleBoundary` blocks pawns while ignoring `ECC_Visibility` and flyers so shots and flying enemies pass cleanly over the battlements).
  THREE STOREYS (user's wish; `World/LakeWorldCastleLower.cpp`, numbers in `CastleLayout`): all of the above is the TOP storey (`GroundZ`), where the fight is; under it MID (`MidZ` -6 m: knights' hall under the keep, a gallery along each long wall) and LOW (`LowZ` -12.5 m: cellar). South of the keep (away from the flyers) a CLOSED YARD (x -84..-53, open sky, well, trees, arcades on two storeys) with a wing of rooms round it on each storey; the wings' roofs = a walkable terrace on the top storey's level behind the gate. Stairs: cloister -> gallery, south ramparts -> roof terrace, yard storey -> mid -> roof (`Stairs()`: one mesh per flight; the big side facing AWAY from the castle's middle and the handrails (one sloping wall each, `AddHandrail`, no gap beside the steps) wear the user's stone photo, `castle_handrail.jpg` -> `T_CastleRailStone` / `MI_CastleRailStone`, `tools/build-castle-extras.sh`, shots `71j`-`71m`; the side towards the middle keeps the lion mosaic; `StairHoles`: their rail goes on down over the floor's edge). No two materials may share a visible plane (they flicker on the phone): test `Castle.NoFlickeringSurfaces` lists every such pair (boxes, prisms, stairs, all models; < 1 cm apart counts). The main gate in the south stays shut. The valley is ~46 m below the courtyard, so somebody thrown off falls ~60 m (~4 s). Rooms are lit only by their own torches (BAKED TORCH LIGHT): materials named `*_Shade` (`ALakeWorld::Shade`) are in lighting channel 1, which the sun isn't. The yard's drawn shadows are painted in their own pass (`YardShadowCasters`).
  GETTING ABOUT (`World/CastleNav`, plain C++ zones + links; `Tests/CastleStoreysTests.cpp` walks / flies real characters through all of it): allies and giants use rooms, doors and stairs (`ALakeWorld::CastleWalkPoint`; a walker on a link always goes on to one of its ends), the gunner covers the player from inside the same room, flyers dive into the yard and come in through its arcades (`NextFlyPoint`), and into the Great Hall by its portals (they used to hover over its roof for ever: nobody in there was ever hurt, no wave ended), nobody is grabbed under a roof. Use `ALakeWorld::GetFloorZ(feet)`, not `GetGroundZ`, for the floor in the castle.
  Gameplay: ONLY flying creatures coming over the North 3D mountains, spread randomly left-to-right. DAYS (`CastleSurvivalRules::DayOfWave` etc., `Tests/CastleDefenceTests.cpp`): 9 days x 6 waves = 54; every day starts with the same 45 s calm (`DayPrepSeconds`), HUD "DAY d - WAVE w / 6"; a day ends when its 6th wave and everything else is dead (`DayCleared`, 3 s later `ALakeGameMode::EndCastleDay`); every day (day 1 too) starts with a BRIEFING (`CastleSurvivalRules::DayBriefing`, `AFPSHUD::DrawBriefing`: each wave's flyer count, small / big-winged HP + damage, the swift wave, the gate giant's HP (day 4 on), from which wave big-winged flyers can grab; world paused, CONTINUE starts the calm); every cleared day stops on the DAY N SURVIVED menu (NEXT DAY / SAVE / LOAD / CODES / MAIN MENU, + SHOP after days 3 and 5 where the shop also opens on top, `ShopAfterDay`). CASTLE SAVES (`FLakeSaveEntry::bCastle`, newest `CastleSurvivalRules::MaxSaves` = 6 kept, `ALakeGameMode::CanSave`: between days only): day to start, health, euros, kills, weapons, both allies' health (0 = fallen, stays gone), castle map; LOAD (day-end, pause, death screen, main menu) always reloads the map with `?Castle?Load=N` and starts that day's briefing; day 9 cleared = VICTORY screen with the time played + kills (PLAY AGAIN = a fresh game / MAIN MENU; no saving there, no replay with the gear kept: only the Lake has that). RECORD (`CastleSurvivalRules::RecordLine`, on the EXTRAS button + death screen): the day reached, or just "beaten" once it was (NO best-time record: the user doesn't want one). Shot `65_castle_victory`. Allies and position carry over between days. SWIFT WAVE: one random wave of the first 4 of each day (`RollSwiftWaveInDay`): big wings to look at only (user's wish; they never grab), half a small-winged one's health + damage, fly 1.5x faster (`MakeCastleFlyer(Spec)`, `FlySpeedFactor`; shot `62s_castle_swift`). DAY-4 GATE GIANT: at day 4's wave 4 a 4.2 m giant (`SpawnCastleGiant`, `GiantGateSpotXY`, on the roof terrace) beats on the hall's outer oak gate and roars (`AEnemyCreature::HoldAtGate` / `TickGiantAtGate`); in wave 6, once that wave's flyers left = its size - 1 (`GiantBreaksIn`), the gate bursts (`ALakeWorld::BreakCastleGate`: movable gate parts hidden, dust, blast) with a louder roar and he attacks (`ReleaseFromGate`; killed at the gate he crashes through it). The gate STAYS BROKEN from then on (`GateBrokenAtDayStart`, `ALakeWorld::SetCastleGateBroken` at every day start, so loaded saves / skipDay too; splintered wreck `CastleGateWreck`; whole again only on day 1-4), and on EVERY later day giants come in through it at that day's wave 4: 1 on day 5, 2 on days 6-8, 3 on day 9 (user's wish; `GiantCountOnDay`, 2.5 s apart, not scaled by ENEMY COUNT), each with 3x the health of other giants of his size (`GiantHealthFactor`, 6525, the day-4 one too; `AEnemyCreature::MakeCastleGiant`) (`GiantBrokenGateSpotXY`; `GiantWaypoint` leads him through the gateway, the hall and a side portal; with the player out on the roof terrace he comes up from the cellar instead, `GiantCellarSpotXY`; anywhere but round the keep he walks by `CastleNav`). Somebody who comes out to the gate giant on the roof terrace is attacked (`FightsOutsideGate`), then he goes back to the gate. His blows / roars / the burst have their own loud synthesised sounds (`SoundSynth::GateSlam / GateRoar / GateBurst`, saturated, plenty of midrange for the phone speaker) and shake the player's view a little (`Player/ViewShake.h`, `AFPSCharacter::ShakeViews` -> `CalcCamera`: only the picture, never the aim). Shots `63_castle_gate_giant`, `63b_castle_gate_broken`. Fountain has RUNNING WATER (`World/FountainJets`: 36 glowing droplets in one ISM pour along the 4 arcs + leap from the top, updated only while on screen). Wave sizes 3, 5, 6, 7, 8, and always 8 counted over the whole game; subsequent waves start immediately on clear, or after 40 s if <= 3 enemies remain; once waves are 8 (scaling from wave 6 onward) each wave gains +10% HP and +1% damage (min +1). Random mix of small-winged flyers (1x wings, 200 HP = 2.5x normal, 15 dmg) and big-winged flyers (2x wings, 375 HP = 2.5x normal, 18 dmg = +20% damage, improved multi-bone wingbeat animation `FBigWingFlightPose`). GRAB AND THROW (`CastleSurvivalRules::Grab` + `Castle.FlyerGrab` test, `AEnemyCreature::TryGrab / TickGrab / LetGoOfVictim`): a big-winged flyer (the Grimwing winged goblin, not the spear creature) with 400+ max health (wave 6 on) and 85%+ of it left grabs the player or an ally instead of clawing when its claws would land, lifts them straight up over the walls (out over the nearest N / E / W edge, never the keep or the South edge) and throws them off the castle 10 m past it = dead when they hit the valley ~60 m below (`Grab::FellOff`; "Thrown off the castle"; invincible: back to the spawn); shot below 65% while carrying, it lets go at once (they drop where they are) and fights on. Carried pawns get the `AEnemyCreature::GrabbedTag()` tag (movement off; the gunner doesn't catch up). All 15 normal weapons lie on the courtyard floor (each pickup gives full level-0 ammo; replenished between waves); shop only after days 3 and 5 (plus CASTLE MAP 20000 €). Two permanent allies (`AAllyFighter` shotgun + `AAllyGunner` machine gun, both 240 HP = same as player) fight beside the player for as long as they survive. Two separate records (`BestCastleKills` — player killing blows only, ally kills excluded — and `BestCastleWave`), shown on HUD, death screen, and main menu. Castle minimap (`AFPSHUD::DrawCastleMap`: the storey the player is on, "FLOOR n / 3") only once bought in the shop (CASTLE MAP, `Shop::CastleMapPrice` 20000 €, `ALakeGameMode::BuyCastleMap`). Offscreen: `SHOTS_MAP="/Game/Maps/Lake?Castle" tools/shots.sh` (storeys: shots 67-74).
  FIRE BREATHERS (`CastleSurvivalRules::FireFlyer`, `Enemy/FireBreath.h/.cpp`, `AEnemyCreature::MakeFireFlyer`, `ALakeGameMode::SpawnFireFlyers`, `Tests/FireFlyerTests.cpp`): a regular
  small-winged flyer in BLACK whose head always burns (user's wish): model `Firewing` = the Grimwing recoloured, with a `Jaw` bone (`tools/art/firewing.py`; `MODELS="Firewing" tools/build-models.sh`). ONE on day 7, THREE on day 8, on no other day (user's wish): once that day's
  last wave has started and one of its flyers is down (as `GiantBreaksIn`), out of the closed yard INSIDE the castle, with a roar. 1.5x a big-winged flyer's health, never grabs. Within 11.5 m it stops in the
  air, breathes in (0.6 s, the mouth opens first: `FFireBreath::MouthOpen`), then blows fire for 1.6 s (`FFireBreath`: 18 per 0.4 s to the player and allies in the jet, not through walls; running sideways gets out of it), 3.5 s of claws in
  between. Flames all over the head from the jaw up (user's wish) and from the mouth = the same real fire: `UFlameJetComponent`, flipbook quads in `M_Flame` / `T_Flame` (`tools/art/flame_texture.py`, CC0 frames in `SourceArt/ThirdParty/unity_vfx`). Shots `75*`, `76`.
- **LABYRINTH mode** (main menu EXTRAS -> `LABYRINTH` -> level grid (5 x 3 a page, 4 pages, buttons beside BACK; opens on the page of the first open level not beaten yet, `LabyrinthRules::PageToShow`) `EMenuScreen::LabyrinthLevels`, `AFPSHUD::DrawLabyrinthLevels`; on screen a level is called "LABYRINTH 17", never "level 17" (user's wish); `Game/LabyrinthRules.h/cpp` + `World/LabyrinthLayout.h/cpp` + `World/LakeWorldLabyrinth.cpp` + `Tests/LabyrinthTests.cpp`): reloads the map with `?NewGame?Labyrinth?LabyrinthLevel=N`. Any level ever reached before (`ULakeSaveGame::LabyrinthHighestReached`, `LabyrinthHighestBeaten`, `LabyrinthBestTimes`) is replayable from the grid; all 48 are implemented (**NO minimap** on screen). LEVEL 1 (designed to be brutally hard even with a minimap; its generated maze must stay as it is): walls wear the user's natural fieldstone photo (`SourceArt/Reference/labyrinth_wall.jpg` -> `tools/art/labyrinth_wall.py` -> `T_LabyrinthWall` / `MI_LabyrinthWall`, `tools/build-labyrinth.sh`); floors reuse `MI_CastleRailStone` (`castle_handrail.jpg`). 3 stacked overlapping storeys (`19 x 19 x 3` = 1,083 cells, 5 m cells, 4.8 m storey height, 5.6 m open-sky Floor 2 walls) split into 4 interleaved helical wall-sealed zones connected by 12 bidirectional 16-step enclosed stone staircases (smooth 31-deg ramp colliders), 3 mandatory one-way drop shafts (including a 2-storey plunge from Floor 2 straight down to Floor 0), 5 identical-looking regression trap drop shafts (zero softlocks: every reachable cell can still escape), and 72 path-preserving braided loops (159-cell shortest path across 8 floor changes; both Left-Hand and Right-Hand wall-following rules defeated). Floors 0 & 1 have full stone ceilings on channel 1 (non-directional downward fill + wall torches, no compass); stepping through Floor 2's Golden Exit Portal Archway triggers escape victory, plays victory fanfare, saves the fastest finish-time record per level (`LabyrinthBestTimes`, shown as `RECORD` on the level grid, live HUD, and victory screen) & advances `LabyrinthHighestReached`. Offscreen: `SHOTS_MAP="/Game/Maps/Lake?Labyrinth" tools/shots.sh` (shots `88*`, menu grid `19z6`; `?Labyrinth?LabyrinthLevel=N` for another level).
  LEVELS SORTED BY DIFFICULTY (user's wish, 28 Dec 2026): the menu's levels go from the easiest maze to the hardest, `LabyrinthRules::MazeOrder` (`MazeOf(level)`, `LevelOf(maze)`), measured with `python3 tools/art/mazes.py --rank` (~9 min: average steps of simulated players who
  can see, one with a perfect map, one who forgets). A MAZE KEEPS ITS NUMBER: everywhere in this file, in the code of `World/`, the bakes, the shots and `?LabyrinthLevel=N`, "level N" of the Labyrinth means MAZE N; only menus, records, unlocking and what the player reads go by the sorted level
  (level 1 = maze 2 Garden, level 43 = maze 1, level 48 = maze 13 Lost). The measured scores (`LevelScores`) stand in every box of the grid, over it TOTAL SCORE = those of the levels beaten / of all (user's wish). Older saves are converted once (`ULakeSaveGame::SortLabyrinth`: records go with their maze, what was open stays open). A new maze gets the next free number and a place in `MazeOrder` by its score; that shifts later levels, and saves are converted by themselves (`LabyrinthLevelsThen`, `MazeThen`: works as long as the older mazes keep their order among themselves).
  ONE LOCKED LEVEL A DAY (user's wish; `LabyrinthRules::CanPlayLocked`, `ALakeGameMode::StartLockedLabyrinthLevel`, test `Labyrinth.LockedLevelOnceADay`): any locked level can be tapped once per calendar day of the phone; starting it takes the day's go.
  Beaten in that play, it and the next level are unlocked for good (`LabyrinthOpened` in "LakeSaves"), those jumped over stay locked. A second locked level that day: "You can only play locked levels once a day." (the user's words).
  ENEMIES (user's wish; `Game/LabyrinthFoes.h/.cpp` rules, `World/LabyrinthNav` the way, `Game/LakeGameModeLabyrinth.cpp`, tests `Labyrinth.Foes / Nav / FoesFindTheWay / WholePlay`): the longer a maze takes, the stronger those who come, the
  same in every level: 9 SPEAR creatures from 0:25, 8 FLYERS from 3:00, 4 GIANTS (4 m, running only within 15 m) from 5:30, 5 FIRE BREATHERS from 8:30, the RED BRUTE WITH THE AXE (9000 health there (all x1.5, ENEMY HEALTH), health bar, boss music) at 11:30; in small groups, a group waits while
  more than 4 are after the player. All dead = nobody comes any more; getting out before the strong ones come is just as good. They appear out of sight anywhere 5-30 cells away and PACE TO AND FRO there, at most 2 cells from their place (`AEnemyCreature::TickPatrol`, `FLabyrinthNav::PatrolCell`; so it is the player who runs into them), until they SEE the player (user's wish;
  `AEnemyBase::WaitToSee`: 70 m, a free line of sight, or being hurt; noise and shots near by don't wake them), then go after them through corridors, stairs and shafts (flyers over the walls of an open storey too); one-way gates and locked doors are
  walls for them; one that has lost the player (no way, > 18 cells, stuck) gives up and paces about there until it sees them again. Nobody is ever moved closer. The brute's health bar and music only once he has seen the player. A kind beaten = guns full + 40% health; no money. The player starts with PISTOL, SHOTGUN, RIFLE, KNIFE and 4-8 GRENADES
  (random, once; the GRENADE button of the multiplayer). HUD: enemies left + the next kind and when; dying = PLAY AGAIN / LEVELS / MAIN MENU (a locked level again only the next day). Code `skipTime5` / `skipTime8` = the enemies' clock jumps on that many MINUTES.
  Under a roof they are lit like the rooms (`AEnemyCreature::UpdateRoomLight`). Shots `88p*`, `88q`, `88r` (only when named).
  SECRET CODE (user's wish; the store version has it too): once that day's go is taken, 7 taps in a row on locked levels open `EMenuScreen::LabyrinthCode`; `unlockAllLabyrinthLevels` opens every level for good, without records
  (`LabyrinthRules::UnlockAllCode`, `ALakeGameMode::ApplyLabyrinthCode`). Shots `19z9`, `19za` (together).
  LEVELS 2-48 = the maze sketches in `SourceArt/Mazes` (`tools/art/mazes.py`; `--game` rewrites `World/LabyrinthSketches.inl`, which `LabyrinthLayout::FMaze::FromText` reads; never edit that file by hand), numbered: 2 Garden, 3 Warm-up,
  4 The long way, 5 Next door, 6 Round tower, 7 Roundabouts, 8 Three keys, 9 Two storeys, 10 The giant (41 x 41), 11 Three storeys, 12 No way back, 13 Lost. The solution pictures there are true maps of them. From level 4 on a hand on the wall never leads out; nobody can get
  stuck (test `Labyrinth.Sketches` for all; `Labyrinth.WorldCollisionAndWalkthrough` walks every level's whole way out with the player's capsule). Each has its own look, only from materials / textures / meshes the game has
  (`World/LabyrinthThemes`: walls, floor, roof, light, landmarks in ~2/3 of the dead ends): hedges, red house stone, mossy blocks, timber mine, lion walls, storm concrete, dungeon, pale blocks, sunset canyon, bark, night.
  LEVEL 13 "Lost" (user's wish: as hard as can be, too hard without pen and paper; `design_lost` in `mazes.py`): 25 x 25 x 3, 6 closed areas winding through each other on all storeys, joined ONLY by holes in the floor (`O` / `o` in the text format):
  5 lead on, 40 that look the same throw one back, 36 of them into the very first area. Way out 688 steps with 18 changes of storey; somebody who draws a perfect map while walking needs ~15000 (the giant: 2500). The right holes and the exit stand on walls of
  their own (no hand on the wall comes by them); a roof everywhere, every storey and every cell look exactly the same (pictures repeat per 5 m cell), no landmarks, torches on any wall (`FTheme::bNoClues`). Nobody can get stuck, a wrong hole always costs steps (test `Labyrinth.Sketches`). More levels: `ReachedAfterUpdate` keeps the next one open for older saves (`LabyrinthLevelsThen` in the save = how many there were).
  LEVELS 14-38 (user's wish, `l14_`..`l38_` in `mazes.py`; `LabyrinthThemes`, picture limits checked by test `Labyrinth.Sketches`): 14-18 VERY HARD (49 x 49; 3 storeys; one-way gates; holes on 2 storeys; 7 areas on 3 storeys), made from
  only 1-2 of the game's pictures (`FTheme::Pictures`: no props, `bNoClues`); 19-23 VERY EASY but big (`design_road`: a 2 cells broad road, short dead ends with a landmark in each, a hand on the wall leads out); 24-28 EASY, 1-2 pictures; 29-33 MEDIUM and
  34-38 HARD, walls and floor from ONE picture, another one in each level.
  LEVELS 39-48 (user's wish, 2 Jan 2027: ten more with scores from about 400 to about 4000, real torches or none, only things the game has; `l39_`..`l48_`, each the best of 12 measured ones): 39 The monastery 408, 40 The old ship 495 (2 storeys), 41 The red tower 671,
  42 The treasury 894 (3 keys), 43 The ice caves 1215 (3 storeys), 44 The night garden 1530 (gates), 45 The sunken temple 1927 (2 storeys), 46 The deep mine 2503 (31 x 31, 3 keys), 47 The storm 3015 (gates), 48 The pits 3996 (holes, 2 areas). 39-43 have landmarks in dead ends, 44-48 none.
  They (from 14 on) have REAL LAMPS at their torches, no baked light (`LabyrinthThemes::HasLamps`): `ALakeWorld::UpdateLabyrinthLamps` switches on only those whose light could reach a cell in sight from the player's cell or the next one
  (`FMaze::CellsInSight`), so nothing pops; test `Labyrinth.Lamps` looks round every dark maze with real traces.
  KEYS + DOORS (level 8) and ONE-WAY GATES (level 12: 18, the user wants them all; a green arrow on the side they open from, a red bar on the other; open for whoever stands before them, shut behind): rules in `LabyrinthLayout::FRun` (plain C++, test `Labyrinth.GatesAndKeys`),
  shown and blocked by `ALakeWorld::BuildLabyrinthGates / TickLabyrinth`, messages by `ALakeGameMode::TickLabyrinth`. They sink through the floor, so only in mazes of one storey.
  The pause menu has CODES here too (not in the store version): `skipLevel<N>` goes N levels ahead and opens them on the grid.
  Torches = BAKED TORCH LIGHT in the storeys daylight doesn't reach (levels 1, 5, 8, 9, 11, 12, 13); changing a maze there needs a new bake.
- **BAKED TORCH LIGHT** (user's wish; `World/BakedLight.h/.cpp`, `World/LakeWorldTorchlight.cpp`, `Tests/BakedLightTests.cpp`): the torches of the Grand Castle, the Labyrinth, Castle Defence's two lower storeys and the
  Lake castle only BURN (`AddTorchFire`: flat flame pictures that turn to the camera, `World/CastleTorches`); their light on the walls, bounces included, is worked out beforehand on the PC into `Content/BakedLight/<Name>.bakedlight`
  (3D grid, ~25 MB in all, LFS, staged by `DirectoriesToAlwaysStageAsUFS`) and read by the rooms' materials with one texture read per pixel (static switch `BakedLight`, `MI_*_Baked`; `build_content.py` `add_baked_light` / `BAKED`; worn through
  `ALakeWorld::Torchlit / Shade`), with a slight flicker. MOVED A WALL OR A TORCH THERE -> `tools/bake-light.sh <Name>` (1-4 min; test `World.BakedLight` says so); brightness only = `Gain` in `UseBakedLight`, no baking. A new
  material worn by such rooms goes into `BAKED` (`tools/bake-light.sh --materials`). Moving things aren't lit by it, except in the Grand Castle, where the sun light stands in for the light round the camera (`UpdateMoversLight`).
  Judge its brightness only with the phone's settings (`-mobileperf`, see `tools/shots.sh`). PC at 4K, Grand Castle's long view: ~100 -> ~220 fps, GPU ~10 -> ~3.5 ms against the 97 lamps it had (Dec 2026).
  WHICH LIGHT WHERE (user's rule, 27 Dec 2026): BAKED on every map that has it now, in Labyrinth levels up to and including 13 (the very hard 3-floor one) and in all other game modes, new ones too. Labyrinth levels AFTER 13 (14, 15...):
  NORMAL torches = real lamps (`AddLabyrinthTorchLamp`), nothing baked: (`LabyrinthThemes::HasLamps`; a baked level costs 2-4 MB). Their fire is the same flat 2D flames (`AddTorchFire`, power 0), and torches the player
  won't reach soon are only that (user's wish): their lamps are off while far away and out of sight, and come on before their light could be seen, so nothing visibly pops. If the user names a kind of light for a map, that wins.
- **SURVIVAL 2 mode** (RUINS card of the SURVIVAL map choice; `World/RuinsLayout.h/cpp` + `World/LakeWorldRuins.cpp` + `Game/Survival2Rules.h/cpp` + `Tests/RuinsTests.cpp`): built from the user's reference video (`?Survival2` on `/Game/Maps/Lake`): a shattered circular concrete colosseum / ruined stadium combat pit (35 m walkable cracked concrete floor, 8 tilted broken concrete cover slabs, rising jagged rubble banks, 26 broken vertical stadium pillars + fractured curved horizontal ring-beams + 18 outer monolith silhouettes, brooding overcast storm-cloud sky dome `M_StormSky` with silver cloud break, and low drifting battle-dust wisps `M_DustWisp`). Gameplay: 6 spear enemies (`AEnemyCreature::MakeSurvival2`, wave-scaled +10% HP & +1% min +1 dmg per wave) spawn each wave; starting money = **0 €** with **Handgun (Pistol) + Knife** (`Survival2Rules::StartingArsenal`); soft ear-pleasing arena footsteps (`Footsteps::ESurface::Ruins`); shop opens **before Wave 1** and **after every wave** (with direct `NEXT WAVE` button in shop); **no allies**; record = enemies killed (`BestSurvival2Kills`), circular ruined-arena minimap (`DrawSurvival2Map`). Offscreen: `SHOTS_MAP="/Game/Maps/Lake?Survival2" tools/shots.sh`.
- **GRAND CASTLE mode** (GRAND CASTLE card of the SURVIVAL map choice; `World/GrandCastleLayout.h/.cpp` + `World/LakeWorldGrandCastle.cpp` + `World/CastleTorches.h/.cpp` + `Tests/GrandCastleTests.cpp`):
  multi-storey medieval mega-castle (`?GrandCastle` on `/Game/Maps/Lake`, built 100% from existing in-game castle textures/materials/meshes, `World.OnlyOwnScenery` verified, zero downloaded images):
  **Floors 1–5 (COMPLETE 4/4 on every storey; Floor 5 is the final enclosed interior floor)** = 5 × 128 × 128 m = **81,920 m²** enclosed across **180 named torchlit halls** (36 per storey in a 6 × 6 grid across SW/NW/SE/NE quarters, `Z = 0.50, 7.10, 13.70, 20.30, 26.90 m`) +
  **OPEN-AIR GRAND CASTLE ROOFTOP (`Z = 33.50 m`, 128 × 128 m = 16,384 m²; total walkable castle 98,304 m²)** directly atop Floor 5, featuring 512 m of crenellated mossy-stone battlements with an invisible `ECC_Pawn` safety parapet barrier (`GrandCastleRoofBoundary`, visibility/camera pass through), 4 elevated corner watch-bastion turrets (`Z = 34.50 m` with 4-step stone stairs, corner spires & banners), 4 Gothic-arched stairwell exit pavilions with safety balustrades, a Central Sovereign Sky Sanctuary octagonal 8-column colonnade at `(0, 0)`, 24 standing rooftop watch-braziers, distant valley ground skirt, and real golden-hour `M_Sky` `SkyAtmosphere` (channel 0 sunlit rooftop smoothly blending from indoor baked torchlight via `UpdateMoversLight`).
  Connected by **20 open double-height switchback grand stone staircases** alternating cleanly by floor parity (zero gated dead-end stairs: 4 outer-deck F1->F2, 4 inner-deck F2->F3, 4 outer-deck F3->F4, 4 inner-deck F4->F5, and 4 outer-deck F5->Rooftop opening straight out onto the roof deck!). Features 360 pointed-Gothic arched doorways (72 per storey), barred Gothic lancet windows, 1,100+ wall torches + 225+ interior standing braziers + 24 rooftop watch-braziers + 26 blazing stone hearths (rendered via animated `UCastleFlameComponent` `M_Flame` flipbook in view-culled 32 m groups, past 45 m every 3rd frame) + BAKED TORCH LIGHT (`Content/BakedLight/GrandCastle.bakedlight`, 1,834 emitters, 5-floor 256×256×61 grid, channel 1 indoors), no lamp at all. Drops straight into its own SURVIVAL (next entry), `EMusicMode::GrandCastle` (`S_Music_GrandCastle`: energetic Sega/Tekken arcade fighting theme), and a floor-aware square floor-plan minimap (`DrawGrandCastleMap`) that switches automatically between `FLOOR 1 (FULL)` .. `FLOOR 5 (FULL)` and `ROOFTOP (OPEN SKY)` by player height. Offscreen: `SHOTS_MAP="/Game/Maps/Lake?GrandCastle" tools/shots.sh` (shots `90..99z9b_grand_castle*`).
- **GRAND CASTLE SURVIVAL** (user's wish of 30 Dec 2026, "invent the whole playing experience", no shop, no invented weapons; rules `Game/GrandSurvivalRules.h/.cpp`, put into the castle by `Game/LakeGameModeGrandCastle.cpp`,
  tests `GrandSurvival.*`): enemies come without end, only the SCORE counts, dying ends it. No money, no waves, no saves. Everything harder hangs on one number, DANGER (`Danger(Seconds, Floor)`): +1 a minute on floor 1; each storey up starts higher and grows
  faster (0 / 3 / 6.5 / 10 / 12.5 / 15.5 at once, 1 .. 2.25 a minute; half as fast after 10 minutes, `SlowsAfterSeconds`): how much comes per second (`Inflow`, in "health"; saved up in `Budget`, whose limit must stay above the dearest group: once it wasn't, and nobody ever came again), which kinds, how many at once (<= 20), their health and blows.
  They come in surges (32 s of many, 14 s of few). KINDS, by the danger they start at: spears 0, spiders 1, archers 2.5, BOMBERS 4 (new: a spear creature with a powder keg; runs up, hisses 0.65 s, blows up; shot far away it takes those round it along), flyers 5, runners 6, brutes 7.5, giants 10.5, fire breathers 12.5,
  the red brute with the axe 16 (90 s after that at the earliest, `AxeFirstSeconds`, then every 150 s, health bar, boss music); a GOLDEN THIEF (new: harmless, runs away, gone after 28 s, 1000 points) every 95 s. Each floor has its home kinds and each kind its lairs (kinds of halls). They appear out of sight, 20-55 m away on foot, one hall per group (`FindGrandSpot`);
  one left behind or stuck turns up again near the player. ON THE ROOF, where nobody could appear unseen, walkers come up the four stairs from floor 5 and flyers + fire breathers from under the edge over the battlements (`AEnemyCreature::TickOverBattlements`). Blows of the big ones are smaller here (giant 95, axe 160: one isn't the end).
  SCORE: points per kind x the floor (floor 1 x1 .. floor 5 x5, THE ROOF x6; the lower of the player's and the victim's floor), headshot x1.5, CHAIN (+10% per kill within 6 s of the last, up to x2), every full minute 100 x that minute x the floor, first time on a floor 250 .. 2500 (all of it less than 5 minutes of fighting, so running straight up is no short cut to a record), gold 400 x the floor. A headshot kill also heals 10 (`HeadshotHealth`): skill lasts longer.
  Record (`BestGrandCastleScore / Seconds / Floor` in "LakeSaves") on the card, HUD and death screen; games with codes aren't kept.
  WHAT LIES THERE (`Supplies()`, `World/CastleSupply`), in the same halls on every storey, back some time after it was taken, taken by walking over it, coloured dots on the minimap (legend in the pause menu): AMMO boxes (blue; bullets for EVERY gun carried, `BoxBullets`; 6 a storey), FOOD (green, +80 health, 4), GRENADES (orange, +2, at most 8), GOLD (yellow),
  FURY (red, in the middle: x2 damage for 20 s) and GUNS (white, only ones the game has, better ones higher up: `Guns()`). Start: endless PISTOL + KNIFE + 3 grenades. With both free hands full TAKE swaps the emptier gun, never the pistol (`GrandSlotToSwap`). Big enemies always leave something, small ones now and then, food sooner to the badly hurt.
  Meant to be (user's wish): about 5 minutes on floor 1 easy, 10 normal, 15 hard, 25 very hard; further up shorter but worth more. MEASURED by a computer player with a human's reaction time and aim (`Tests/GrandSurvivalBot.h`: beginner, average, good, expert): `tools/grand-balance.sh [SKILLS] [FLOORS] [SEEDS]`; run it after changing any number.
  Measured 31 Dec 2026, always on the same floor, from the start with the pistol (minutes, shortest .. longest of 3-4 games): FLOOR 1 beginner 4:25 .. 6:41, average 10:24 .. 11:35, good 14:03 .. 23:12, expert 15:25 .. 24:09 (9k .. 130k points);
  average / expert on floor 2 2 .. 12 / 8 .. 15, floor 3 4 .. 8 / 9, floor 4 6 / 7 .. 13 (up to 460k), floor 5 1:16 .. 2:40 / 2:31 .. 3:25, the roof 2:01 .. 3:16 / 2:02 .. 2:28. Points a minute over the first 2 minutes, floor by floor: 2.2k, 5.4k, 9.7k, 16k, 19k, 20k (more on every floor, user's wish).
  A game that reaches the 45 minutes' end with hardly a kill = a place where no enemy finds the player: the way-finding's grid had such nooks (`FGrandCastleNav::DropPockets`, tests `GrandSurvival.NoSafeCorner`, `World.GrandCastleNav`).
  Shots `gs*` (`SHOTS_MAP="/Game/Maps/Lake?GrandCastle" tools/shots.sh -shots=gs`). The way through the castle, roof included: `World/GrandCastleNav` (`GrandCastleLayout::NumStoreys` = floors + roof).
- **Enemy: spear creature** (user's concept picture: olive scaly skin, huge eyes, big ears, toothy grin; brown-tinted
  body (`MI_Skin` tint) for contrast with the grass, made 2x thicker than the original slim build, oval feet with toes). NATURAL SPEEDS (user's wish: what the clips really cover at each one's size, no sliding feet, no slow motion): walks 300, runs 650 cm/s (`FCreatureBrain::WalkSpeed / ChaseSpeed`), a BRUTE runs 770 = the player's walk,
  a RUNNER 1386 (`VariantRules::SpeedFactor`), giants see GAIT. Throws one spear, draws a second from its back and fights in melee with the game's ORIGINAL SLOW ATTACKS (user's wish: throw 0.75 s, stab 0.4 s wind-up, one every 1.4 s; the stab is a BIG movement, user's wish: turned right back, then a long step with the arm straight out, `StabPose`) and STANDS STILL meanwhile;
  a brute has the same slow attacks but WALKS on (`FCreatureBrain::AttackMoveSpeed`), only the runner attacks 3x as often at a run (`MakeQuick`). Pulls a
  surprised wide-eyed face when hit. ALWAYS THE 3D MODEL, however far away (user's wish: the flat picture it turned into past 60 m flickered; no other enemy ever had one): past 60 / 45 / 35 m (ENEMIES setting, `FGameSettings::EnemyFarMetres`) it only poses ~20x a second and
  Unreal skips more of its animation (`AEnemyCreature::PosesNow`); 30 of them far away cost the PC no more than the pictures did (`tools/fps-test.sh` view "crowd"; shot `10b2`). ONLY WHAT HITS THE BODY ONE SEES IS A HIT (the user saw blood on misses: the physics blobs reach up to 60 cm past the body): the blobs are only the first
  test, then `AEnemyBase::TraceShot` / `IsBodyCrossed` checks the shot against balls fitted to the model's skin (`Enemy/CreatureShape.h`, test `Enemy.HitShape`; a shot past the body flies on; auto fire waits for the body too). Headshots x2.5 (`Rewards::HeadshotMultiplier`; the models' physics assets have NO head body, only a few big blobs, so for all `AEnemyCreature` models the shot's line is tested against a measured head ellipsoid, `FCreatureHead`, test `Enemy.Headshots`; a kill by headshot shows a red "HEADSHOT!" over the "+100 €").
  EVERY enemy's head can be headshot from wherever one sees it (test `Enemy.EveryHead` shoots at all of them from 12 sides; a new enemy gets a line there). Those of simple shapes / simple hitboxes: `AEnemyBase::HeadHitboxes`, crossed exactly by `IsBodyCrossed` / `IsHeadHit`
  (the engine's flattened sphere collides only as the biggest ball inside it, so `RoughHitboxes` balls find the enemy first); a leg or neck up to `HeadDepthCm` in front of the head doesn't save it; hitboxes must move with the model (slime's hop, anaconda's raised head).
  The spear creature WALKS up (the model's WALK clip) until alerted, then RUNS for the rest of its life (user's wish; `FCreatureBrain::bAlerted`): it sees the player within 70 m, is hurt, another enemy is hurt within 12 m, a player's / ally's bullet passes or lands within 5 m, or a blast goes off near (`AEnemyBase::AlertAlongShot / AlertAround`, test `Enemy.ShotAlert`) (`CreatureAnimRules`: the run played at half speed looked like slow motion). No dark outlines any more (user removed them; `AEnemyBase::bDrawOutlines`, the `M_Outline` code stays); its skin/clothes glow (`CREATURE_GLOW`) and the face picture is shown punchier and self-lit, so colours stay bright whatever the lighting. The face IS the user's picture
  (`SourceArt/Reference/creature_face.jpg`, cut out by `gen_art.py` -> `T_Face`, warped copy `T_FaceSurprised`) on a
  curved mask; the body is primitives. A real 3D head from the picture (image-to-3D) is planned as a later step. Walks around the lake (swims only after somebody in it).
- **UNLOCK CHAIN** (`Game/UnlockRules.h` + `Tests/UnlockTests.cpp`): SURVIVAL's maps (FOG / RUINS) open once 3 Castle Defence days have
  been beaten; until then the cards are greyed out with "beat castle day 3 (n/3)". Progress =
  `BestCastleDayBeaten` in "LakeSaves" (-1 in older saves: filled once from the best castle wave minus one). No other mode needs a mission beaten
  (user's wish): EXTRAS is always in the main menu; the store version has its own lock on it (below).
- **STORE VERSION** (Google Play; a separate build target, the phone build has NO lock and keeps its codes):
  `AndroidGame2Store.Target.cs` defines `GUNS_STORE_BUILD=1` -> `DayLock::IsStoreBuild()` (`Game/DayLock.h` + `Tests/DayLockTests.cpp`;
  development builds: `-storebuild`). ONLY EXTRAS (every mode but the Lake) is locked, and it isn't even in the main menu until Lake MISSION 4 is first beaten (`IsShown`; then LOAD stops filling the whole row); from then on it opens for free after 21 days, or at once by PAYING (user's wish; all 14 Lake missions
  are free; `DayLock::FState::BeginWait / Update`, phone clock, `DayWaitStart` in "LakeSaves"; who had beaten it before starts waiting at the next launch; countdown on the lock screen and under EXTRAS). The payment: 1 € (`UNLOCK EXTRAS`, `DayLock::BuyLabel`: the price only as Google Play tells it, by country, never a made-up one; `EMenuScreen::ExtrasLocked`; shots `19v`, `19zb`). TEST open. State in "LakeSaves" (`bFullGame`; `LastOpenDay` = `DayLock::WaitedOut`: the wait is over, also the
  older versions' 41 days). No cheat codes, code list, size or build / feature lines in it; PRIVACY screen in its main menu (Google wants the policy in the app).
  REVIEW CODE (button on PRIVACY; for Google's reviewers, who must see the paid parts without paying): the right code opens everything and makes the cheat codes work
  (`DayLock::IsReviewCode`, `bReviewer`); git has only its hash, the code is in `~/.android-keys/guns-and-monsters/review-code.txt`. Check: `tools/shots.sh -shots=19n -storebuild -reviewcode=<code>`. Payments: `Store/StoreBilling` (JNI) <-> `Store/Android/BillingHelper.java`
  (Play Billing Library, `Store_UPL.xml`, only added for that target); product id `full_game` (one-time, must be created in Play Console). Real
  purchases can only be tested from a Play test track. `tools/build-aab.sh` -> signed `build/guns-and-monsters-<version>.aab`; upload key + password in
  `~/.android-keys/guns-and-monsters` (never in git, must be backed up). Shots: `tools/shots.sh -shots=19m,19v -storebuild` (19m: mission 11 comes free after mission 10).
- **Main menu**: NEW GAME | CONTINUE (`ALakeGameMode::ContinueLake`: the newest LAKE save, the Lake is the main game; greyed out without one),
  EXTRAS | LOAD, TEST | INFO, SETTINGS | QUIT (the store version has PRIVACY under them); no records on it. EXTRAS (`EMenuScreen::Extras`, `DrawExtras`): LABYRINTH
  (opens the level grid), CASTLE DEFENCE, SURVIVAL, MULTIPLAYER; in the store version locked until paid or waited for (`ALakeGameMode::AreExtrasUnlocked`).
  SURVIVAL screen: FOG / RUINS cards with the record on top of the picture (greyed out while locked) + MULTIPLAYER with its record.
- **TUTORIAL** (user's wish, 1 Jan 2027; rules, order and texts `Game/TutorialRules.h/.cpp`, put into the map by `Game/LakeGameModeTutorial.cpp`, pictures `UI/FPSHUDTutorial.cpp`, tests `Tutorial.Rules`, `Tutorial.WholePlay` = plays all of it): NEW GAME asks for it
  (`EMenuScreen::TutorialAsk`, `ALakeGameMode::ShouldOfferTutorial`) only while there is no save, no record and it was never finished (`bTutorialDone` in "LakeSaves"); always under INFO in the main menu too. Map URL `?NewGame?Test?Tutorial` (TEST's square as a meadow, `ALakeGameMode::IsTutorial`).
  SOMETHING ELSE IN EVERY DIRECTION (user's wish, 2 Jan 2027: after the 180° turn and when aiming all looked the same; `FLakeTerrain::MakeTutorial` `bScenery`, `World/LakeWorldTutorial.cpp`): ahead an autumn wood, behind a ruined gate among spruces, right the old tree + green ones, left blossoms; grass, photo sky, brighter shade.
  Targets and weapons go to the nearest direction where all of them are in plain sight (`TutorialDirection`, tested from 60 spots). TEST itself stays plain. Shots `tut_00_view0`-`3`.
  22 steps, each goes on only once the player has DONE it: every button on the screen (also DETONATE, DASH, GRENADE), taking a shotgun + sniper, pause, and in the shop SELL, BUY (C4) and UPGRADE (only the button in the yellow frame works there, `AFPSHUD::TutorialAllows`). A new button on the screen needs a step there.
  Nothing hurts, no money, no records; AUTO FIRE only from the moving targets on (`AllowsAutoFire`). TARGETS (`Enemy/TargetEnemy`): flat wooden pictures of the spear creature, first standing, then sliding to and fro on rails (`IsWooden`: wood knock + chips, no blood);
  model `tools/art/tutorial_target.py` -> `tools/build-tutorial-target.sh` -> `/Game/Tutorial`. Shots `19zi`; `SHOTS_MAP="/Game/Maps/Lake?Test?Tutorial" tools/shots.sh -touchui` = `tut_01`..`tut_25`.
  The closed test's testers had asked for a tutorial too: what to tell Google about it is in `store/README.md` section 6.
- **RATE THE GAME** (user's wish, also the testers'; `Store/RateApp`, `Store/RateApp_UPL.xml`, `UI/FPSHUDRateApp.cpp`, `EMenuScreen::RateApp`, test `Game.RateApp`): after Lake missions 8 and 12 and castle days 6 and 9, EVERY time they are beaten: RATE ON GOOGLE PLAY / REMIND ME LATER / I ALREADY RATED IT / DON'T REMIND ME AGAIN; the last two (and RATE) end it for good
  (`RateAnswer` in "LakeSaves"). Always in SETTINGS > GENERAL too. Opens the game's page in the Google Play app (every Android build); not Google's in-app review window: its rules forbid a button for it. Shots `19zl`, `19zm`.
- **DIFFICULTY screen** (`EMenuScreen::Difficulty`, `AFPSHUD::DrawDifficulty / AskDifficulty / AsksDifficulty`): the first thing after NEW GAME, PLAY AGAIN, mission 1 with the gear kept and CASTLE DEFENCE;
  ONLY the Lake and Castle Defence have a difficulty (user's wish): SURVIVAL maps, MULTIPLAYER, LABYRINTH and TEST never ask and always play at the default (`ALakeGameMode::HasDifficulty` -> `FGameSettings::bDifficultyApplies`, which holds both scales at 1x). Not in SETTINGS or the main menu. Kept in every save (`FLakeSaveEntry::StoreDifficulty`; a load brings it back).
  MONEY GAINED -2.0..+1.0 (user's wish; `FGameSettings::MoneyGain / MoneyScale`): a kill pays a third .. twice as much; the SCORE doesn't change with it. All three start at 0 = as ever.
  Sliders with plain numbers, never a % (user's wish): ENEMY HEALTH AND DAMAGE -2.0..+2.0 (`FGameSettings::Difficulty`, + DEFAULT button) and
  ENEMY COUNT 0.0..2.0 with a warning (maybe impossible to play, can lag) (`FGameSettings::EnemyCount`, steps of 0.1, `EnemyCountScale` 1x .. 3x). Shots `19z4*`, `19z5*`. A slider only follows a finger put down on it (`IsSliderAt`). The count
  scales every wave of those two modes (`LevelPlans::Scaled` same mix and number of waves, castle `WaveCount`), also in the
  briefings / INFO. Not scaled: bosses, the castle's gate giants / fire breathers, hut archers, night spiders, snakes, mosquitoes.
- **Menu**: NEW GAME -> DIFFICULTY -> (on the Lake first the special item choice, user's wish) the START SHOP (world paused, 5000 € (`Shop::StartingEuros`), only the KNIFE; its back button
  says START) -> the level BRIEFING -> on the Lake HOW TO PLAY (`EMenuScreen::HowToPlay`, `AFPSHUD::DrawHowToPlay`: left thumb = walk, right thumb = look, bullet on FIRE = shoot, AUTO FIRE switch; every new game, not after a load; shot `19x`) -> the map. Death -> menu.
- **Levels = waves** (shown on screen as "MISSION N" everywhere on the Lake: HUD, briefing, end screen, saves (`FLakeSaveEntry::DayLabel`); Castle Defence keeps "DAY N", its briefing "DAY N OF THE SIEGE"; the code and this file say level and day for both: `Game/LevelPlan.h` plain C++ + tests, `FLevelPlan`,
  `FWaveRun`, `ALakeGameMode`): before each level a BRIEFING lists what must be killed ("40 enemies with spears",
  "12 flying enemies, 5 giants..."; `FLevelPlan::ObjectiveLines`), world paused, CONTINUE starts it. A level is a list of
  waves: the next wave comes once no more than `FWave::NextAt` enemies are left (0 = all dead; `FWaveRun::Advance`), at most `FWave::MaxAlive` live at once (`FWaveRun::CanPlace`; the rest wait in the queue); all waves dead -> level won ("ALL ENEMIES
  KILLED!", 3 s, then the level-end screen). No timer: the HUD shows "Killed X / Y" + "Wave a / b". `LevelPlans::Make`: ALL 14 DAYS ARE THE USER'S OWN LIST (28-29 Dec 2026), kept in the user's shorthand in `LevelPlan.cpp` (`Missions`, `LevelPlans::Parse`; test `Level.One` = the same list as numbers). SHORTHAND (the user writes missions like this): waves apart by commas;
  a number alone = spear enemies, x archers, y flyers, z giants, t1 walking trees, t2 twisted trees, a golden anaconda, b giant with bow, c the big brute with the axe (b, c: day 14 only, not in `Parse`), d archers in the hut (on top of the waves; no d = no hut that day), e brutes, f runners (the user's "speedster"), s spiders; "6aaa(max14)" = the next
  wave comes when 6 are left, at most 14 of the waves alive at once. Day 1: `4, 6, 10, 8 2x` 4aaa(max10); 2: `6 3x, 8 2x, 5 5x, 3 7x` 6aaa(max14); 3: `8 3y, 4 6y, 5 6y, 3 9y, 9y` 6aaa(max14); 4: `1z 8, 9y, 9y, 2z 9y` 3aaa; 5: 5 times `1z 9y`, 14d 6aaa(max12);
  6 (night): `8 3y, 5 6y, 8 6x, 1z, 20t1, 20t2 1a`, 18d 6aaa(max11), from wave 4 on 0aaa(max21), from wave 5 on out of the fog all round the lake (`ESpawnFrom::AllRound`); 7: `3e 8x, 6e 4x, 10e, 10x 1z`, 12d 6aaa(max12); 8: `18, 12, 10 2z, 10, 3z 10`, 18d 10aaa(max18);
  9: 3 times `7e 3x`, `4e 7x`, 18d 5aaa(max12); 10: 5 times `30` 29aaa(max30); 11: 5 times `4z` 3aaa(max4); 12: `1f, 10e 6x, 10e 1a 6x, 10e 6x, 10e 6x 1a, 10e 6x`; 13: `2f, 10e 6y, 1z 10e 6y, 10e 6y, 10e 6y 1z, 10e 6y` (12 and 13: the next once all are dead);
  14 (was 12): LAKE DAY 14 BOSSES below; it keeps the afternoon sun it had as the 12th (`DayRules::LastLevelStage`).
  CALM STARTS (`FWave::Delay`, `FWaveRun::Calm / IsQuiet`; test `Level.CalmStart`, `Level.CalmStartPlayed`): day 9: 15 s, 1 runner out of the nearest fog, 10 s after its death 3 more, 10 s after theirs wave 1 (`FLevelPlan::Intro`: those two aren't counted as waves on screen); days 12 and 13: 10 s before and after wave 1.
  Until the calm is over nothing else comes either: no snakes, no archers in the hut.
  DAYS 9, 12, 13 COME FROM NEAR THE PLAYER (user's wish; `ESpawnFrom::Player`, `SpawnRules::FCloseShare`, `ChooseCloseEntry`): 4 of every 5 units of the waves out of the fog 60-80 m from the player (~90 m in the wide yard: the nearest fog), with a clear run to them, the
  fifth across the lake from the PLAYER; none near (inside the house / lake castle): across too. Day 13's giants: wave 3's across, wave 5's near. Day 9's runners: the nearest fog of all that is at least 40 m away. All kinds start 16 m past the boundary (`AcrossStart`). Test `World.AcrossFromFog`.
  MISSION 10 COMES FIVE AT A TIME (user's wish, 2 Jan 2027; `ESpawnFrom::AcrossFive`, `SpawnRules::FiveAcross`): out of the fog at 5 places across the lake from the start, one at each, the next five 1.5 s later and only once there is room for five under the 30
  (one by one they used to come in a line). Tests `Level.CalmStartPlayed`, `World.AcrossFromFog`.
  On days 1 and 4 the whole first wave must die first. ENEMY COUNT scales both limits too. Flyers' passengers (`LevelPlans::AddPassengers`): by turns one of the wave's own spear creatures and a snake, an extra enemy (user's wish to keep them).
  Day 1's first 4 = an OPENING WAVE (`FWave::bOpening`, `ALakeGameMode::SpawnOpeningWave`, `SpawnRules::OpeningSpawns`; test `Level.OpeningWave`) already on the map when the player can move, 1 arriving after ~30 s, 3 after ~60 s;
  until the player's own first kill a red arrow at the top turns towards the closest enemy, "closest enemy: N m" under it: `Game/EnemyPointer.h`, `AFPSHUD::DrawEnemyPointer`, test `Level.EnemyPointer`, shots `36a`, `36b`).
  ALLIES (user's wish; `FLakeAllies`, test `Level.Allies`): the FIGHTER and the MACHINE GUNNER each help on ONE random mission of 5-8, never the same one, and on no other; drawn at every new game, kept in the save (`FighterMission`, `GunnerMission`; older saves draw when loaded).
  Flyers always come in 3s; the lowest of each trio CARRIES a spear creature or a snake (counted
  enemies, shootable while carried, `AEnemyBase::PickUp/Release`, `AEnemyCreature::CarryPassenger`) and drops it
  ~3.5 m short of the player once within 13 m. Snakes from the forest (`SpawnRules::FClock`) and the lake come as always and don't count. EVERY enemy spawns across the lake from the STARTING POINT, wherever the player is (user's wish, 27 Dec 2026; but days 9, 12, 13, above), ALWAYS far behind the solid fog (nobody can be seen appearing, not even by somebody standing right at it;
  `SpawnRules::ChooseAcrossEntry`, `AcrossStart` 16 m past the boundary, flyers low, `FlyStartMaxHeight`) and out of it onto the grass (`AEnemyBase::EnterFromWoods`, every kind, flyers fly out; test `World.AcrossFromFog`); day 14's bosses too.
  The edge's invisible wall lets each in until its whole body is inside (`AEnemyBase::BoundaryRoom`, `FLakeTerrain::ClearOfBoundary / MovedInside`: at a slanting edge some were shut out and slid round the map).
  Exceptions: day 6's waves 5 and 6 come out of the fog all round the map (`ESpawnFrom::AllRound`, `ChooseAroundEntry`, >= 40 m from the player); day 1's opening 4, passengers, the snake that climbs out of the lake, the hut's archers, the lake castle's spiders and the crocodile have their own places.
  SCORE = euros earned by killing (spending doesn't lower it); HIGHSCORE (`FHighscore`: best score + the level it
  reached) is recorded on level end, death and exit (kept in "LakeSaves" as BestScore / BestScoreLevel), shown big
  in the main menu, "NEW HIGHSCORE!" on the level-end / death screens. Level won: +40% of max health. A level has one fixed sun stage (see Sun
  stages). End of level (world paused): NEXT LEVEL / SHOP / SAVE / LOAD / CODES / EXIT; a new level (and a load) puts
  the player back at the spawn point, guns refilled (not rockets / explosives / pistol / shotgun / sniper: their
  magazines are bought). Giants (day 14's bosses too) never roar before they are out of the fog (user's wish; `AEnemyCreature::bInFog`); they roar across the map on first seeing the player (a very low, muffled, far-away roar
  with echoes off the forest and lake).
- **ENEMY HEALTH x1.5 IN EVERY MODE, x2.25 ON THE LAKE DAYS** (user's wish; `LevelPlans::EnemyHealthFactor / LakeHealthFactor`, `ALakeGameMode::EnemyHealthFactor`, applied with the difficulty in `AEnemyBase::ApplyDifficultyHealth`):
  every enemy, bosses / snakes / spiders / hut archers included, has that many times the health written in this file (so kills pay as much more too, `Rewards::Payout`). Briefings and INFO show the real health. Which castle flyers can grab goes by the health without it.
- **LAKE DAY 14 BOSSES** (`FLakeFinale` + `BowGiantRules` / `FBowGiantBrain` in `Enemy/BowGiant.h`, `ALakeGameMode::TickLakeFinale`,
  `Tests/BowGiantTests.cpp`): as the day starts the **GIANT WITH BOW** (6 m, 5x that height's health = 18750) walks OUT OF THE
  WOODS (`SpawnRules::ChooseAcrossEntry`: starts in the fog across the lake, `EnterFromWoods` lets him through it).
  Model `SourceArt/Meshy/BowGiant` = the Titan body dressed by `tools/art/bow_giant.py` (blue trousers, brown boots) with the
  user's clips `ShootNear` (under 40 m) / `ShootFar` / `Death`; bow, quiver and drumsticks are primitives. Arrows
  (`ASpearProjectile::LaunchGiantArrow`, 90 m/s, 3x size) reach across the whole map, kill the player with one hit, are aimed at where
  the player IS (up to 2.6 m off at long range, so moving helps), stay in the ground 30 s, shake the view when they land within
  15 m, and bring a wall-gun wall down with one hit. 5 chicken drumsticks on his belt: below 60% health he eats one (3 s, then at
  least 10 s wait) = +20% of max health. Health bar "Giant with bow" + the drumsticks left in the top middle
  (`AFPSHUD::DrawBowGiantBar`). 5 s after his death 2 FIRE BREATHERS come; 5 s after the last of THEM is dead (user's wish, 31 Dec 2026) the castle's BOSS BRUTE WITH THE AXE comes out of the woods; once HE is
  dead the hut stops and the enemies flee into the woods (gone once in the fog) or hide in it; 5 s later the CROCODILE comes out of the lake, and ITS death wins the day (fanfare, banner, victory). Bosses and fire breathers are extra
  (`bCountsForLevel` false: the waves go on around them) and always shown as orange dots on the minimap. Shots `33*`, `34`, `10m*`, `10n*`.
  FIRE BREATHERS (`CastleSurvivalRules::FireFlyer::Lake*`, day 7's health x2.25, `ALakeGameMode::SpawnLakeFireFlyers / GetLakeFireFlyers`; the brute waits for their death, so they must stay reachable): up behind the solid fog, then ACROSS OVER THE TOPS of the
  trees in the fog (user's wish; `FLakeTerrain::FogTreeTopMetres`, `AEnemyCreature::EnterOverTrees / TickOverTrees`) and down a long glide to the player. Test `LastDay.FireBreathers`, shots `33d2`, `33d3`, `33d4`.
  The day's waves are ENDLESS (`FLevelPlan::bEndless`: 10 spears, 2 giants + 8 spears, 10 spears...; the next as on every Lake day) until the brute
  with the axe is dead; no snakes / flyers / mosquitoes that day. ARCHERS IN THE HUT ON LEGS (`World/HutArchers.h` rules + `FHutGarrison`,
  `ALakeGameMode::TickHutArchers`, `AEnemyCreature::StationInHut`): 2 shoot from the porch (across the whole lake), 2 wait inside and replace the dead ones, a
  new one appears inside 4 s later; attached to the hut (they ride along, no physics), never counted for the waves; once the day is won they go in.
  CROCODILE (`ACrocodileEnemy`, `FLakeFinale::TickCrocodile`, `CrocodileRules::ChooseAmbush`; user's wish: only after the brute's death): comes out behind the player if there is near shore there, else
  beside them; a real enemy, 5000 health (x2.25), health bar, orange dot, one bite kills, a little slower than the player walks, goes only for the player. From then on nothing strikes at once in the water (`HasCrocodileLeftLake`,
  user's wish), but it SWIMS after the player (user's wish): straight across the lake, 4.5 m/s (the player swims 3), out of sight under water where it is deep enough, up at them within 4.5 m (`ACrocodileEnemy::UpdateSwimming`). Tests `Tests/LastDayTests.cpp`, shots `33e*` (need the `33` shots before them), `33g`, `33h`.
  With the special items: confused bosses hurt only other enemies (never the player / allies), a clear-headed boss ignores confused
  enemies while the player lives, and the swap gun does nothing to a boss still in the woods (`AEnemyBase::CanBeSwapped`).
- **BOSS BRUTE WITH THE AXE** (`CastleSurvivalRules::BossBrute`, `AEnemyCreature::MakeCastleBossBrute`; castle day 9 wave 6, once that wave's flyers left = its size - 1 (`BossBruteComes`), and Lake
  day 14): 2x a brute's size, 150000 HP, one blow kills (player and allies);
  being hit never slows, stops or pushes him (no flinch, `CanBePushed` false: the gunner's kick too). Two attacks with the user's clips (`A_Swampling_AxeChop / _AxeLeap`,
  carried over by `tools/art/retarget_clip.py`): an overhead CHOP (he stops for it, 0.45 s) and his long pounce (3 m high, 5 m
  far) ending in the same blow as he LANDS. The pounce is aimed
  right in front of the victim (`LeapDistance`, up to 5 m; it used to fly over anyone near). Whoever stands closer than the axe comes down is shoved out
  under it in the last 0.2 s of the wind-up (`ShoveUnderAxe`, root motion; `StrikeWithAxe`, test `Enemy.BossBruteAxe`). In the castle he comes in through the broken back gate, bent low under its arch and through the
  hall, and so he walks through the cloisters and the storeys below after whoever hides there (`StoopsAt`, smaller capsule). Shots `66*`.
- **Lake VICTORY screen** (day 14 beaten): exact time played to 1/100 s in the biggest letters + each day's own time (`FRunStats`, `DaySeconds`, only while playing, stops the moment the
  level is won), kills, the player's own kills by headshot, euros; kept in the saves (older saves: only the days since are counted, said under the time; shot `19r`). PLAY DAY 1 / a save made
  there starts all three from 0. Shot `19p_lake_victory`.
- **Minimap** (`AFPSHUD::DrawMinimap`, top, left of centre): the whole map north up, the lake, the player as a BIG
  BLUE dot drawn out into a beak the way they face (one drop shape, user's wish) + a small light blue see-through cone (the same on every map, `DrawPlayerOnMap`), allies green; the wave's enemies as red dots only once 3 or fewer
  of ANY wave are left (user's wish), and all through day 1's opening wave (`FWaveRun::RevealsEnemies`; shot `36_day01_last_three`); on the Lake the whole map is hidden while it has no enemy (or day 14 boss) to show (user's wish). In SURVIVAL a square map of the field instead (`DrawSurvivalMap`).
- **3D models (user-made in Meshy, rigged + running clip)**: `SourceArt/Meshy/Swampling` ("Worried Swampling", Dec
  2026 = the SPEAR CREATURE, its BRUTE + RUNNER variants too (same tint / size as before, `VariantRules`); clips Run,
  RunFast (the RUNNER's run, `CreatureAnimRules::RunFastClipSpeed`), Walk, Death (backwards) + DeathForward, one of the
  two deaths picked at random per creature; its travelling "walking_2" is dropped, `meshy_prep.py` `PER_MODEL`), `SourceArt/Meshy/Grimwing` (winged goblin in denim shorts:
  flyer as is; the archer uses it with wings hidden, arms shortened and nails 0.4x via bone edits) and
  `SourceArt/Meshy/Gunner` (the machine-gun ally, Mixamo clips: `meshy_prep.py` `PER_MODEL` keeps Run / Walk /
  ShootWalk / ShootBack / Knife (the sword slash) / Kick / Kick2 / Kick3) and
  `SourceArt/Meshy/Titan` (the user's better "Forest Sentinel" of Dec 2026 = the giant, scaled to its height, 2048 px
  textures (`TEX_MAX_BY_MODEL`), club in its right fist, club head 1.5x; clips Run / Walk / Attack; the jump it lacked,
  `Titan_anims_jump.fbx` -> `A_Titan_Jump`, was carried over from the older giant by `tools/art/retarget_clip.py`; made IN
  PLACE by `meshy_prep.py` (`IN_PLACE`: the hips' forward travel is cancelled, their rise kept); the giant plays it when a
  big stone lies on his path, `FGiantJump`). GAIT (`GiantGait`): natural to his size, the bigger the faster (user's wish; `GiantGait::WalkSpeed / RunSpeed`: 4 m 3.4 / 9.7 m/s, 6 m 5 / 14.6,
  8 m 6.7 / 19.5; the player walks 7.7, runs 15.4). He WALKS up and RUNS for good once he sees his target within 50 m (in the Labyrinth 15 m), is hurt, or a shot / a hurt fellow is near (`AEnemyCreature::UpdateGiantPace`, `OnAlerted`; day 14's giant with the bow too); 4.5 m/s in the castle's rooms;
  and `SourceArt/Meshy/Shadow` ("Hunger's Shadow" = the FIGHTER ally; its slash / thrust clips are dropped at import,
  `meshy_prep.py` `SKIP`, the user never wants them used). `MODELS="Shadow" tools/build-models.sh` re-imports only
  the named models.
  Facing comes from the bind pose heel -> toe. Extra Meshy clips: `SourceArt/Meshy/<Name>/<Name>_anims*.fbx` (the
  same model re-exported from Meshy with more animations): only their MOTION is used (`meshy_prep.py` puts the clips
  on the original skeleton, drops their mesh; same bone names required) -> `A_<Name>_Attack / _Shoot / _Death / _Walk`.
  Played over the coded pose by `FActionClip` (`UCreatureAnimInstance::SetOverlay`): giant club swing (A_Titan_Attack,
  timed so the club lands on the hit; the club goes STRAIGHT over his head and onto the ground right in front of him, as in the clip (user's wish): `FActionClip::GiantClubPitch / GiantClubYaw / GiantRebend`, the clip's wrists alone swung it off to his left; test `Enemy.BigOnesFight`, shots `grip_giant_3*`-`5`), archer shot (A_Grimwing_Shoot,
  side-on: the body turns 90 deg while drawing), death falls (spear creature A_Swampling_Death / _DeathForward, archer
  A_Grimwing_Death).
  `tools/build-models.sh`
  re-exports each FBX through Blender (`meshy_prep.py`: Interchange rejects Meshy's clip timing) then imports headless
  (`import_models.py` -> `/Game/Models/<Name>/SK_/MI_/A_<Name>_Run`; loaded by name, so `/Game/Models` must stay in
  `DirectoriesToAlwaysCook`, DefaultGame.ini). Posed in C++ by `UCreatureAnimInstance` (clip +
  per-bone edits, no AnimBP); outline = follower mesh with `M_SkinOutline`; hitboxes = physics asset, minus the wing bones (`Bone_026` / `Bone_029` and below: their rough
  shapes filled the air round the wings, and the spear creature's hidden ones, so near misses counted as hits). Without the
  assets the creatures fall back to the primitive bodies below.
- **HANDS ON WEAPONS** (user's wish; `Enemy/HandGrip.h/.cpp` plain geometry, handles in `WeaponGripRules` (`Enemy/EnemyCreature.h`) and `Ally/AllyGrip.h`, tests `Weapons.HandGripGeometry`, `Weapons.HandsOnWeapons`): every Meshy figure's weapon is
  fixed in its closed fist (`FWeaponGrip::WeaponInHand`); to point it somewhere the arm and wrist are bent, never the weapon turned in the hand (`UCreatureAnimInstance::SetHold`, worked out last, after clip and edits). Two-handed ones (shotgun, machine
  gun, axe, raised club, the soldier's rifle) have the second hand on them too; the collar bone shrugs when an arm is too short. The hand meshes can't close by finger, so a handle must be about as thick as the hole in the fist: the
  ally's machine gun is 1.35x (`MachineGunScale`; was 2.15x = 1.65 m long, no hand fitted round it). Gear on the body (spare spear across the back, quivers) hangs on the bones (`BonePivot`), so it falls with the dead (test `Weapons.GearFallsWithTheDead`). A new weapon or clip = a new handle / hold + a line in that test (`-gripnumbers` prints each pose's distances, wrist angles and the spare spear's clearance).
  Look: `tools/shots.sh -shots=grip` (only when named; `-shots=grip_giant`: `grip_<who>_<n pose>_a_front .. e_lefthand`, 39 poses x 5 views, both hands close up).
- **Fighter ally** (the Meshy one; `Ally/FighterRules.h` plain C++ + tests, `AAllyFighter`; a second ally next to
  the primitive soldier below): on one random level of 5-8 (`FLakeAllies`), gone after it, on the grass across the
  lake (`FighterRules::SpawnXY`), comes over to the player (lake route like the
  creatures), 1020 health; shotgun (9 pellets, 1 shot/s, only 58 shells in all, then axe only; tracers, spatial shot sound) at the nearest enemy he can
  see, an AXE (on his back otherwise; Meshy "Attack" clip + chop) within 2.4 m. Tagged `Friendly::Tag` (green
  crosshair); the player's shots / blasts never hurt him (`IsFromEnemy`: only enemies, their spears and arrows do).
  Enemies go for whoever is nearer, player, fighter or gunner (`AEnemyBase::GetTarget`; they ignore the soldier). Green health bar "ALLY N" over his head.
  Standing about he is never frozen (`FFighterIdle`): breathing, weight shift, head glances, every few s a turn on
  the spot to look elsewhere (slow steps).
  Both Meshy allies (fighter, gunner) hardly take the sun's light (`Ally/AllyLook.h`: skin Tint 0.15, self-lit Glow
  dimmed by stage like the unlit grass, Roughness 1 = no shine) but still cast real sun shadows.
- **Machine gunner ally** (`Ally/AllyGunner`, rules `Ally/GunnerRules.h` + tests; Meshy model `Gunner`, primitive
  machine gun + knife): all level on one random level of 5-8 (`FLakeAllies`; comes behind the player, leaves when the level is won). Covers the player's
  BACK: shoots the nearest visible enemy behind the player, the front only if none is behind (`PickTarget`); bursts
  (14 per bullet), a knife stab or a kick (alternating) up close. 900 health, friendly tag, only enemies hurt him.
- **New Meshy enemies, only TEST mode options (`TestRules`) but for the twisted trees and the anaconda of Lake day 6 and the night's mosquito**: static Meshy models rigged from code
  (`tools/art/meshy_rig.py`, called by `meshy_prep.py` when the FBX has no armature; every rig has Root + a weightless
  Front bone for facing, `Enemy/MeshyModel` spawns them; `Tests/MeshyEnemyTests.cpp`): SLIME (`ASlimeEnemy`, hops,
  squash/stretch; on death splits into 3 small slimes that don't split again and don't count for the level,
  `SlimeRules`), GOLDEN ANACONDA (`ASnakeEnemy::MakeAnaconda`: always 16 m long, `AnacondaMetres`, bite 130 `AnacondaBiteDamage`, the snake brain, model smoothly straightened into a 36-bone
  chain with denser head/neck bones and glossy gold scales, posed twist-free by `Enemy/SnakeMotion.h` with traveling S-waves, ground-hugging, raised prowling head, S-neck coil strike, and flicking forked tongue), GIANT MOSQUITO (`AMosquitoEnemy`, flyer brain, beating wings; the one exception to "no level": on the Lake map at NIGHT one comes every 1.5-3 min (random each time, `SpawnRules::FNightMosquitoClock`, not counted for the level) from the forest across the lake; it BUZZES (`SoundSynth::MosquitoBuzz` seamless 1 s loop on its own spatial audio component, heard ~35 m, pitch rises with speed, `MosquitoRules::Buzz*`); on sting deals 10 HP `InitialStingDamage` and latches glued onto the player draining 25 HP/s `DrainPerSecond` while pulsing its abdomen until killed, then detaches and falls), TWISTED TREE (`ATreeEnemy::MakeSentinel`; 20 come on Lake day 6; a separate enemy: the old primitive WALKING TREE stays as it was, user wants both). `EEnemyKind::Slime..Sentinel`, `AppearsOn` false.
- THE BIG ONES AGAINST OTHER ENEMIES (one of the two confused; `BigFight` in `Enemy/EnemyBrains.h`, `AEnemyCreature::MakeRoomToStrike / TurnToStrike`, test `Enemy.BigOnesFight`): the axe lands ~25 deg to the LEFT of where the brute faces,
  so against an enemy he turns that much to the right (a giant's club lands straight ahead); as the weapon goes up they push one who stands too near out to where it lands (the brute can't be pushed: the giant steps back). Where the brute stops walking he must also chop, however much higher he stands (on a stone he once stood for good; test `Enemy.BruteOnStone`). A club takes 200 from another enemy, 55 from an ally, a thrown rock 70, all x height / 4 m (`BigFight::Might`, user's wish: 10% taller = 10% more), the axe 450; a confused one's blows 4x that. Whoever another enemy hurts bleeds (`AEnemyBase::Bleed`). Pictures of real fights: `tools/shots.sh -shots=fight`.
- INTO THE LAKE ONLY WHEN THERE IS NO OTHER WAY (user's wish): whoever an enemy goes for is itself in the water (a confused one ...): round the lake on land as always, then in from the nearest shore (`EnemyNav::NextWaypoint` `bMayWade`; allies don't).
  Too deep to stand: it floats chest-deep and swims at 60% speed (`AEnemyBase::TickWading / IsWading`), hops out over the bank's stones; the crocodile never touches enemies. Tests `Enemy.Navigation`, `Enemy.FightInTheLake`, shot `fight_lake`.
- NOBODY GETS STUCK (found by whole games played by the computer): the big castle across the lake is gone round by everybody by the size of their body, the giants who wade straight across and the flyers too (`LakeCastleNav::WalkPoint / FlyPoint`, `EnemyNav::RoundLakeCastle`; a flyer that got in comes down the stairs and out by a gate);
  whoever is held up in one place for 4 s backs out and goes further round, by turns left and right (`AEnemyBase::WalkToWaypoint`, `HeldFor`). Tests `LakeCastle.NobodyStaysThere`, `Enemy.NobodyHeldUp` (`-heldup=10` = more walkers).
- NOBODY IS HURT THROUGH ANYTHING SOLID (`Game/Cover.h`, `Tests/CoverTests.cpp`; use it for every new attack): melee (`Cover::CanReach`, also the allies' axe / knife /
  kick; at the victim's height, so giants don't club down over a wall), where shots and missiles start (`Cover::ClearStart`: a muzzle or hand poking through a wall),
  blasts (`Cover::BlastReaches`), a giant's flying rock. Only the world is cover, never other creatures. The soldier who has turned waits until he sees the player.
- **Other enemies** (`AEnemyBase`: health, headshots, hitboxes, outlines, lake route; brains in `Enemy/EnemyBrains`):
  archer (spear creature with bow + quiver at its side, stands and shoots arrows), flyer (spear creature with bat wings
  as long as itself + hand-sized curved claws, flies at its own random 4-22 m height straight over the lake, swoops down to claw; killed in the air it drops under
  gravity to the ground (`FallsWhenKilled` -> `AEnemyBase` corpse fall) and lies there; they come in groups of 3 spawned together: the highest and lowest of a group climb back up
  after each swoop, the middle one stays down and keeps attacking), giant with a
  spiked club (ONE club hit kills the player whatever their health, `AEnemyCreature::ClubHitDamage`; allies take 55 at 4 m .. 110 at 8 m; random
  4-8 m tall, health 20x-55x the spear creature's by height; walks, then runs, by his size: GAIT above;
  below 50% health, seeing his target out of club reach, he THROWS a rock at it (`FGiantStoneThrow`: 1-3 throws in all,
  rolled per giant): a big stone within 5 m (walks to it; lands as a new pickable big stone), else one he rips out of the
  ground where he stands, in every mode (crumbles where it lands). Rock in both hands, club hidden meanwhile
  (`StoneHighPoint`; `Enemy/GiantStone` = the flying stone, 70 damage at 4 m .. 140 at 8 m; shot `10d6_giant_rock`)) - all
  `AEnemyCreature::SetKind`;
  giants place their feet on the ground / stones under them (`FFootPlacement`, `AEnemyCreature::UpdateFootPlacement`:
  body lowered to the lower foot when the capsule rides up on a stone, the other knee bent up onto it);
  giant snake (`ASnakeEnemy`, random 4-9 m long, health by its length (user's wish, `SpawnRules::SnakeHealth`): 6 m = a spear creature's, 4 m 1/3 less, 9 m 1/2 more, body segments follow the head's path, rears and lunges to bite).
  MONEY per kill, every mode (`Rewards::Payout`): 100 € x the enemy's max health / 200 (the first castle wave's small-winged
  flyer); an ASSIST (the player hurt it, the kill was someone else's) pays that - 50 €; never touched = 0 (euros everywhere;
  a yellow "+N €" rises over each paid kill, `Rewards::FKillPopup`). Menu lists the last 3 features; the newest in red, twice as big; left of the buttons the APK size on the phone (`FBuildInfo::InstallSizeBytes`, red, twice the newest feature; hidden on desktop), right of them the codes list (white, red outline; each code with its explanation under it, both 0.9 scale).
- **Weapons** (`Player/Weapons.h`, plain C++ + tests): carry 4. A new game starts with only the KNIFE
  (`FArsenal::Starting`); a SHOTGUN and a SNIPER rifle (user's wish, 1 Jan 2027; before that the plain RIFLE, which must be bought now) lie near the Lake's spawn with
  40 bullets each (`PickupRules::StartGuns / StartGunBullets`), every mission until taken, then never again in that play (`ALakeGameMode::LayStartGuns`, `StartGunsTaken`, kept in the save and for PLAY DAY 1; one taken and
  left on the ground is gone the next mission; test `Level.StartGuns`); picked up later (left on the ground) guns sold by the magazine come with ONE magazine (`PickupRules::GivesOneMagazine`; shotgun / sniper max 120 rounds), more magazines in the shop (pistol 25 €,
  shotgun / sniper 100 €, machine gun 150 €, rifle 50 €, `Shop::MagazinePrice`). Shop prices: PISTOL 4000 €, LASER 40000 €, every other weapon 12000 €
  (`Shop::WeaponPrice`): MACHINE GUN (`EWeapon::MachineGun`, 60-round belt, automatic while FIRE is held, 72 damage, strong recoil: the aim climbs), SHOCK
  electricity gun = wide cone zapping every creature in it, a continuous stream while FIRE is held (10 zaps/s, 7 each,
  60 per charge, 600 in all; its crackle restarts every 0.3 s, splashes on every 3rd zap), shotgun, sniper, knife, red BLASTER (explosive, 3x the old damage (450 + 270 blast), 20 shots in all, knocks
  the shooter ~5 m back / up when aiming down; OVERHEATS: `FBlasterHeat`, ~16 shots without stopping (reloads don't count as
  stopping) -> smoke puffs from the muzzle and it can't fire for 6 s; HEAT bar under the weapon slots), wall gun, C4, both grenades, rocket launcher, dynamite, LASER gun
  (`EWeapon::Laser`, 240 damage, red beam `AShotEffects::FireLaser`, the old cartoon "pew").
  RIFLE (`EWeapon::Rifle`): the game's very first gun brought back, same model but OPEN IRON SIGHTS (the solid tube on top of it looked like a scope right in front of the eye when aiming; user's wish; shot `87o`); 10-round magazine, 96 damage (sniper 160), 200 in all, zoom without a scope.
  Shop BUY: 3 columns of 5. Saves mark empty slots 255 (`FLakeSaveEntry::IsSlotFilled`: older saves
  used the weapon count of their day, so adding a weapon at the end of `EWeapon` stays safe). On the ground: walk up -> big TAKE button -> into a free slot, else it replaces the weapon in hand, the
  old one is left there (`AWeaponPickup`; each always shines a column of light topped by a round sign with a
  picture of the item in strong colours (user's wish; its model in `FWeaponModelKit::InSignColours`), facing the player and growing with distance, `PickupRules::SignScale`).
  COLOURS TELL THE KIND (user's wish; `PaintOf`, `FWeaponModelKit::PaintedFor` in `Player/WeaponModels`, test `Weapons.Paint`): rifles (RIFLE, SNIPER + endless ones) dark green all over, everything that explodes (blaster, rocket launcher + its rocket, C4, grenades,
  dynamite, landmines, barrels) red; also on the signs, in the shop and in allies' hands. A new rifle / explosive gets a line in `PaintOf`.
  GIANTS SHAKE THE GROUND (user's wish; `GiantShake`, `AEnemyCreature::ShakeGround`, tests `Enemy.GiantShake*`): the view shakes a little with every step of a RUNNING giant within 28 m, much more when his club lands within 35 m.
  GIANTS CLEAR THEIR WAY (`AEnemyCreature::FindObstacle / StrikeObstacle`; the boss brute with his axe too): a wall-gun wall
  comes down after 3 blows (`WallRules::GiantStrikes`, `AWallBlock::Strike`), a tree after 1 (`ALakeWorld::FellTree`:
  every tree with a trunk collider is in `FellableTrees`; the tree, its trunk and its drawn shadow go (repainted in the
  background), an `AFallenTree` copy topples, lies 30 s and sinks; `RestoreTrees` on every new day; shots `32*`).
  The WALL GUN (`EWeapon::WallGun`, `WallRules`): each shot flies a white brick to where it lands and a white
  brick wall (5.5 x 3 m, `AWallBlock`, brick texture drawn at run time) rises there; only ONE wall gun, 1 shot, max 1
  wall (the old one crumbles); can't be bought twice; the next shot is BOUGHT (UPGRADE tab, 2000 €, never more than 1; no free
  refill on a new day any more); its only upgrade is WALL LENGTH (`WallRules::WidthWith`).
  RELOADING: the gun goes down right out of the picture and comes up again at the end (`FRifleState::Lowered`), with its own synthesised sound per kind of gun, as long as
  the reload is (`SoundSynth::Reload`, `AGameAudio::PlayReload`; cut off when the gun is put away). Meanwhile no shooting; RELOADING under the crosshair in not big, 60% see-through red letters (user's wish) with a green bar filling up (`FRifleState::ReloadShare`; not for thrown explosives). FIRE with no bullets left at all: big red NO AMMO in the middle for as long as it
  is held (`AFPSCharacter::IsOutOfAmmo`). An empty gun in hand that gets bullets reloads by itself (it used to stay empty with AUTO FIRE). Shots `86*`.
  Shots: glowing tracers fly muzzle -> impact, then a splash by surface (dirt / water / blood / sparks / dust in the
  wall's colour; `AShotEffects`, pooled primitives, no particle assets); muzzle fire = cone flames. AIM toggles zoom; the gun stays in sight, its sights at the eye (user's wish); reloading a gun with a scope ends it at once (user's wish: no looking through the scope meanwhile; test `Weapons.ScopeReload`). Crosshair white, GREEN on a friendly (non-enemy) creature (actor tag `Friendly::Tag`, `Game/Friendly.h`; none in the game yet). Player walks 770 cm/s (a little faster than the spear creature runs), 240 health (more with the shop's MAX HEALTH).
  ENERGY bar (`Player/Stamina.h`): RUN toggles running at 2x speed; a full bar = 10 s of running or 10 high jumps
  (jumps 2x the old height, at 2x the real-world pace: `JumpPace`, 4x gravity in every jump and fall (stepping off an edge too), except when thrown (blaster kick, a flyer's throw: `bThrown`); with no energy a jump is the old low one, free;
  a press up to 0.2 s before landing or just after leaving the ground still jumps, `AFPSCharacter::TryWantedJump`, `Player.Jump` test); refills after 1 s rest (12 s from empty).
- **SPECIAL ITEMS (Lake days only)** (`Player/SpecialItems.h/.cpp` rules + `Tests/SpecialItemTests.cpp`; `SpecialRules::Items` / `IsSpecialItem`; new weapons go at
  the END of `EWeapon`, saves keep them by number, so the normal RIFLE comes after `Thighs`; `LooksLike(W)` = the normal gun whose model / shot / sound they share). NEW GAME (and PLAY DAY 1 after a
  victory) asks BEFORE the start shop (user's wish; `bShopAfterChoice`; PLAY DAY 1 has no start shop: the briefing follows) (`EMenuScreen::SpecialChoice`, `ALakeGameMode::ShowSpecialChoice / ChooseSpecial`, can't be skipped; user's wish: "CHOOSE ONE" over 17 pictograms (9 a row) + the NONE sign, each with a one-word name (`SpecialRules::ShortName`);
  what an item does and the days are told once it is tapped; `AFPSHUD::DrawSpecialSign`, silhouettes made from the weapon models by `Player/WeaponPictogram`): NONE = nothing for
  13 days, all but INSTINCT and LANDMINES lie near the spawn on day 14 (`GroundSpot`, by hand: dry, clear of the yard's stones), or ONE = had on days 1-7 or 8-14 (`FChoice`,
  kept in the save; `PrepareSpecials` hands it over / takes it away each day; on the ground if no slot is free). Saves from before the choice count as NONE. Not in any shop, worth 0 €.
  1 ENDLESS BLASTER (no heat, no reload, 1/4 damage, flies back 2x as far), 2 ENDLESS WALL GUN (12 walls stand at once), 3 ENDLESS SNIPER (endless reserve, still reloads; likewise the ENDLESS RIFLE),
  4 CONFUSION GUN (1 shot a day; only upgrade = TOTAL BULLETS, +1 shot a day for 30000 € each time, `Shop::ConfusionUpgradeCost`: `AEnemyBase::Confuse`: until it dies the enemy fights the others, 4x damage, and they fight it; still counts, so the player must
  finish it; pink stars, green crosshair, no auto fire at it), 5 WIRE GUN (30 m, pulls straight there at 24 m/s, FIRE lets go; upgrade = WIRE LENGTH; trees are solid only as a 3 m
  trunk, so it finds branches and leaves in baked shapes, `World/TreeShapes` made by `tools/art/tree_shapes.py`, `ALakeWorld::TraceTrees`), 6 DEATH KNIFE (kills
  anything), 7 SWAP GUN (10 big white balls a day; player and enemy change places AND the way they face, user's wish: who faced each other still do; `SwapRules::NewView`), 8 DARK LASER (endless; only 10 m can be seen while it is in hand, `UpdateDarkness`: spheres of dark round
  the camera), 9 HEADHUNTER (half a pistol, no upgrades, +1 damage for good per headshot kill, `FArsenal::HeadhunterBonus`), 10 JUMP BOOTS (3x height + double jump, no slot),
  11 CHICKEN THIGHS (5 a day, hold FIRE 4 s each = +50 health; can't be sold or left for another weapon, `FArsenal::IsBoundItem`),
  DASH (`DashRules`, no slot (`FArsenal::IsPerk`, like the boots): DASH button left of AIM / C key / right shoulder; 9 m level ahead in 0.22 s, ground or air, every 3 s;
  a root motion source, `AFPSCharacter::TryDash`),
  RAGE (`RageRules::FRage`, perk without a slot; on days 1-7 or 8-14 like the rest): +5% of normal damage per second while a living, unconfused enemy is within 10 m, -20% per second while none is,
  no upper limit; applied to everything the player does in `AEnemyBase::TakeDamage`; "+N%" big in the top middle, white with a red edge,
  INSTINCT (`InstinctRules`, perk; ALL 14 days, `SpecialRules::LastOwnDay` / `EPlan::OwnDays`, never on the ground): +6 health/s, only +1 while health is low (`MusicRules::IsLowHealth`, `InstinctRules::PerSecond`), the minimap always there with every enemy;
  the price, written big on its screen: NO weapon upgrades all game (`FArsenal::CanUpgrade`; those kept for PLAY DAY 1 are paid back, `Shop::RefundUpgrades`; magazines are still sold).
  TWO WAYS for LANDMINES and BARRELS (user's wish, 1 Jan 2027; `FChoice::Way`, `SpecialRules::HasWays`, chosen on the item's own screen, kept in the save as `SpecialWay`).
  LANDMINES (`MineRules`, perk; never on the ground): before each of missions 1-10 (`FChoice::PlantsOn`), after the briefing (and HOW TO PLAY), the player WALKS the empty map with nothing but landmines in hand and MARKS places with FIRE
  (again on a mark = taken back), then DONE (the DETONATE button / F) -> back at the start, the mission begins: `ELakeMatchState::Planting`, `ALakeGameMode::BeginPlanting / MarkMine / FinishPlanting` (`StartDay` once more), `AFPSCharacter::BeginPlanting`
  (own weapons kept aside, nothing hurts), texts `UI/FPSHUDMines.cpp`. THE MINES LIE THERE IN THE NEXT MISSION, so in 2-11. `MineMarks` = marked for the next, `MineSpots` = lie in this one (`MinesOn`, kept in the save as `MinePlaces`, metres + the floor's height).
  Way 0: 5 VISIBLE ones (red light, yellow dots on the minimap, which is shown as long as they lie), never more than 5 at once, last places proposed again. Way 1: 4 more each mission, INVISIBLE to everybody, not on the map either; those that didn't go off stay;
  stepped on: a click (`SoundSynth::MineClick`), and it goes off with that one's next step (60 cm, at least 0.25 s later; `ALandmine::TickHidden`).
  `Player/Landmine`: goes off when ANYBODY steps on it (enemy, ally, player), when it or its blinking light is shot (every shot, arrow, spear and giant's stone calls `ALandmine::ShotAlong`: a new one must too; mines have no collision) or a blast is close by, and kills everybody within 8 m (player and allies too, solid things are cover); what it kills is paid as the player's.
  Tests `Special.Landmine*`, shots `66k`, `66l`, `66q`, `66r` (not first in the list), `19zc`, `19zd`.
  BARRELS (user's wish, 1 Jan 2027; `BarrelRules`, `Player/Barrel` = `ABarrel`, tests `Special.Barrel*`): a slot with red barrels (user's numbers, 2 Jan 2027): 2 new ones every mission, those left standing are taken away (way 0), or 1 new one and all standing STAY for all missions, also after the item's own 7, until a new play from mission 1 (way 1; `BarrelRules::PerDayOf`, `BarrelsStay`, kept in the save, none within 2 m of the start); unused ones don't add up (`PrepareSpecials`). FIRE puts ONE down per press, up to 3.5 m ahead
  (`FindSpot`; NO ROOM HERE = none is used up); upgrade = damage only. ANYTHING THAT HITS ONE SETS IT OFF: anybody's bullets (allies' stray ones too), knife, shock, arrows, rocks, clubs, a stab through it, fire, blasts, an enemy held up by it (so barrels never shut anybody out). A very big explosion (user's wish):
  10000 right beside it (1.5 m), 5800 at 5 m, 2100 at 10 m, 800 at 15 m (`DamageAt`); the player is hurt like by any own bomb, within 9 m (AUTO FIRE holds back when one that close stands where the shots go, `IsBarrelInFrontOfGun`); others within 5 m go off too, 0.12 s apart, with less fire each (`SpawnBarrelBlast`). It explodes in its own tick, never inside the caller's loop; it is no cover.
  Model = the user's photo `SourceArt/Reference/red_barrel.jpg` -> `tools/art/barrel.py` -> `tools/build-barrel.sh` -> `/Game/Barrel` (868 triangles), shown 1.5x = 90 x 135 cm (user's wish, `BarrelRules::Size`). Shots `66m`-`66p`, `66f2`, `19zg`, `19zh`.
  Shots `66*`, `10z`, `19s-19u`, `19z*`; `tools/shots.sh -shots=19s` alone also runs the whole choice flow and logs "Special choice check" (all 1 except day 8 and 14).
- **Sound**: all synthesised in code, no sound assets (`Audio/SoundSynth`, `Player/Footsteps`, played by `AGameAudio`
  through procedural sound waves): cartoon gun shots (the pistol a serious, realistic report), footsteps (grass / floor / dirt), bullet impacts (flesh / dirt /
  wall / water / glass), dying yells (giants much deeper), hurt grunts (giants only below 40% health or >10% in one hit),
  snake hiss. A snake also climbs out of the lake every 2 min while the player is on the ground (`FLakeSnakeClock`);
  giants 7 m+ wade across the lake; flyers climb over trees they bump into.
- **Music**: 11 instrumental seamless looping tracks generated by `tools/art/gen_music.py` (+ `tools/art/music_grand_castle.py`) -> `tools/build-music.sh` -> `/Game/Audio`
  (in `DirectoriesToAlwaysCook`): `S_Music_Menu` (Main Menu upbeat theme), `S_Music_Lake` (fast action Lake map),
  `S_Music_Castle` (serious gothic Castle Defence: organ, dark strings, war timpani, bells), and their intense variants
  `S_Music_Lake_Intense` / `S_Music_Castle_Intense` when the player is below 30% HP with remaining enemies in the level
  (`Audio/MusicRules.h/.cpp` + `Tests/MusicTests.cpp`, smooth crossfade in `AGameAudio`). Every other map has its own
  track without an intense variant: `S_Music_Fog` (FOG: creeping suspense, heartbeat), `S_Music_Ruins` (RUINS: heavy pit fight),
  `S_Music_GrandCastle` (GRAND CASTLE survival, single-player & multiplayer: energetic 144 BPM E-minor Sega/Tekken arcade fighter — stereo breakbeats, distorted guitars, acid synth, bold brass & castle strings),
  `S_Music_Nothingness` (NOTHINGNESS = the user's name for the plain grey square of MULTIPLAYER + TEST: sparse, empty),
  `S_Music_Labyrinth` (LABYRINTH: slow 88 BPM G-minor catchy 16-bit FM groove — fretless/slap bass, crystal chime hook, warm synth-brass lead, lush 7th/9th keys).
  `S_Music_Lake_Briefing` = the screens before each Lake day (from NEW GAME on: item choice, start shop, briefing) until the player can move (very calm, no drums: the Lake theme at half speed). An actor that must tick while the world is paused must have NO `TickInterval` (the engine never wakes it up again; test `Audio.TickWhilePaused`).
  `TRACKS="S_Music_Fog" tools/build-music.sh` re-imports only the named tracks. Custom user music:
  SETTINGS -> `ADD MUSIC` (`Audio/CustomMusicPicker`, Android `ACTION_OPEN_DOCUMENT` + `MediaExtractor`/`MediaCodec`
  via `Audio/CustomMusic_UPL.xml` + `Audio/Android/CustomMusicHelper.java`, desktop Linux `zenity` + `ffmpeg`) decodes
  any audio file into persistent 16-bit PCM WAV streamed on repeat instead of all built-in tracks; click `X` in
  Settings to remove it and restore built-in music immediately.
- **Low health regeneration** (`Player/HealthRegen.h`): on the Lake, in Castle Defence and in the Labyrinth, below the intense music's limit
  (30%, `MusicRules::IsLowHealth`; also on late / boss days with their own track and between waves) +1 health a second up to that limit.
- **Shop room** (user's wish; `World/ShopRoom`, `World/ShopRoomRules.h`, `Tests/ShopRoomTests.cpp`, `AFPSHUD::DrawShop`): while the shop screen is open the camera (`AFPSCameraManager`) stands in a real 3D shop 2 km above the map:
  2 shelves, every weapon for sale turning UPRIGHT on its stand (user's wish; those on the ground lie on their side); too expensive now = the weapon black / white / grey and its price outlined RED, else in colour and GREEN (`PriceButton`: all prices, upgrades too; tapping a red one
  says why it isn't sold). HUD cells and 3D stands share one layout. Lit by its own directional light in lighting channel 1 (point lights did nothing there in the mobile renderer); the map's fog + sky light are off meanwhile.
  Built already while the main menu shows (`Prepare`) and covered by a plain dark background until the renderer has it (`IsDrawable`): on the phone NEW GAME showed the map behind the shop. Price numbers: fine outline (user's choice).
  NEW GAME after a death reloads the map, paused at time 0: the engine ignores a camera updated at time 0, hence `AFPSCameraManager::UpdateCamera` (test `Shop.CameraAtTimeZero`).
  Shots `19e`, `19f`, `19w_new_game_shop`, `19y_new_game_after_death` (alone: `-shots=19y`; it quits after the reload), `44_survival_shop` (`-shopeuros=N` = the money).
- **Shop** (`Game/Shop.h`): UPGRADE (per weapon kind: damage, reload speed, firing speed, total bullets; each level +10%
  of the current value, costs 400, 440, 484... (`Shop::FirstUpgradeCost`; the machine gun from 800); reload / firing speed max level 5, damage / bullets unlimited, but in FOG damage ends at level 5 too, `Shop::HasMaxLevel`), SELL
  (half the value + half the upgrade spend; never the last weapon; the slot empties), BUY (the weapons above,
  into a free slot; buying one carried refills it: only the missing ammo is paid for (`Shop::RefillPrice`: at the magazines' price, else the missing share of half the weapon's price); full = its bullets "240 / 240" stand there instead of a price; an empty hand takes it; under them HEAL +40% of max health 200 €, once each time the shop comes up (`bShopHealUsed`; every mode, `Shop::BuyHeal`), MAX HEALTH (user's wish; every mode, no limit: +10% of the max health now, 4000 €, each further one +10% of the last price; `Shop::MaxHealthCost / MaxHealthWith`, `AFPSCharacter::SetMaxHealthLevel`, kept in the save and for PLAY DAY 1; also with INSTINCT) and HIRE the SOLDIER 30000 € / in Castle Defence the
  CASTLE MAP 20000 €; their price buttons stand right of their names, user's wish), magazines
  in the UPGRADE tab. Sounds: coins
  (sell), bag of gold pouring (buy), clank + sparkle (upgrade). Every weapon carries ~240 bullets in all (mag / reserve).
- **Save / load / codes** (`Game/LakeSave.h`; castle games in their own file "CastleSaves", all the rest + records + unlocks in "LakeSaves"; `ESaveKind`: in a game LOAD
  offers ONLY the saves of the map being played, the main menu's LOAD has a tab per map): SAVE asks for a name (on-screen
  keyboard, real keyboard too) and keeps day, health, euros, kills, weapons + ammo + upgrades; LOAD puts the player
  BEFORE that day begins (user's wish; test `Game.LoadBeforeDay`): the SHOP opens by itself (user's wish; `BeginBriefing`), its CONTINUE leads to the briefing, which has a SHOP button too (`HasShopBeforeDay`: Lake always, castle days 4 and 6; SURVIVAL: the shop itself), guns refilled, a soldier paid for and a used HEAL as saved (`bAllyHired`, `bShopHealUsed`). CODES (`Codes::Parse`, case/spaces ignored): invincibility10 (toggle, 10 min), skipTime5 / skipTime8 (nothing any more, except in the Labyrinth: its enemies' clock),
  addHealth10<N> (+N health and max health for 10 min), moneyadd10000 (+10000 €), skipLevel<N> / skipDay<N> (whole N > 0; in Castle Defence it jumps days:
  level + N starts at once like NEXT DAY, `ALakeGameMode::GoToDay`; in the Labyrinth N levels ahead).
  MY KEYBOARD (on the code / review code and save name screens; Android only): the phone's own keyboard in the engine's text box (`UI/PhoneKeyboard`); its OK submits at once.
- **Soldier ally** (`Player/AllySoldier`, rules `Player/AllyRules.h` + tests): BOUGHT in the shop (30000 €,
  `AllyRules::HirePrice`) for the next level only (in the start shop: level 1); never comes on his own. Primitives:
  blue uniform, green helmet, sniper-rifle model; follows 2.5 m behind-right, shoots the nearest visible enemy within
  45 m (34 per shot, every 0.45 s). The player can hurt / kill him (600 health; no friendly-fire guard). If he SEES the
  player hit an enemy with a stronger weapon (one trigger pull > 34, `FArsenal::ShotDamage`), he turns
  (`FBetrayal`): no longer friendly (crosshair not green), and after 20 s without the player looking at him he shoots
  the player dead ("Shot by your own soldier").
- **Explosives** (`Player/Explosives.h`, `AExplosive`): ROCKET launcher (6 rockets, 1 per reload, 8000 blast), C4 (10,
  sticks where it lands, even on a creature; DETONATE button / F sets off all), GRENADE and LONG GRENADE (10 each,
  bounce, roll, slide off anything steep and off creatures; whatever they lie on or stick to may vanish: then they fall, `AExplosive::IsHeld`, test `Player.GrenadesFall`; fuse), DYNAMITE (8). All bought in the shop. Your OWN rockets / bombs hurt you
  when too close (`ExplosiveRules::SelfDamageAt`: 200 at the body down to 30 at 60% of the blast radius, so rocket 2.5 m, grenade 3 m, dynamite 4.5 m, C4 8.4 m; solid things in
  between are cover; `AFPSCharacter::HurtByOwnBlast`, "Blown up by your own explosive"; not the blaster, whose kick is a jump). A ROCKET brings a wall-gun wall down in one shot
  (`AWallBlock::BlastNear`; bombs don't). Blast damage (`AExplosive::Blast`) goes by the distance to the nearest part of each creature's body; solid things are cover (`Cover::BlastReaches`)
  (the engine's radial damage did nothing from a C4 lying on the bumpy ground); C4 reaches 14 m. Every blast flings burning
  shrapnel out to its radius, each piece leaving a "- - - -" line (`AShotEffects::SpawnShrapnel`). Red crescents round the crosshair (thick in the middle, an arrow-head pointing out, turning with the view) show where hits come from. All weapon models are shown 2x
  (`WeaponModels::DisplayScale`); bullets leave a "- - - -" line that lingers ~0.7 s.
- **Pause + settings**: || button top-left (Esc/P) -> CONTINUE / SAVE / LOAD / CODES / SETTINGS / EXIT (main menu).
  SETTINGS (main or pause menu): sounds on/off + volume, music on/off + volume, custom music (`ADD MUSIC` / `X` to
  remove), look sensitivity 0.2-3.0, AUTO FIRE on/off (`FGameSettings::bAutoFire`, default OFF (user's wish, 2 Jan 2027; phones with saved settings keep theirs); ON = guns fire by themselves
  while the crosshair is on or right next to a living enemy, a 30 cm sweep that looks past enemies it only brushes, `AFPSCharacter::IsAimingAtEnemy`, test `Weapons.AutoFireInACrowd`; only
  hitscan guns + knife, never explosives / blaster / wall gun, `FWeaponSpec::CanAutoFire`; OFF = fire only with the
  FIRE button), grass quality (`High` / `Medium` / `Low` / `Lowest` = no 3D tufts, the flat grass pictures right up to the player instead, `UGrassRingComponent::SetReachesIn`), ENEMIES graphics LOW / MEDIUM / HIGHEST, TREES LOW / MEDIUM / HIGHER / HIGHEST
  (`EGraphicsQuality`; enemies: animated less often from 35 / 45 / 60 m, no real shadows on LOW, animation throttled below
  HIGHEST; trees: full models within 15 / 30 / 125 m / on the whole map (Castle Defence 50 on the last two), `ALakeWorld::ApplyTreeQuality`) (`FGameSettings`, saved in GameUserSettings.ini),
  RESOLUTION 504p (default: the user's Redmi Note 11 made only 14 fps at 1536x720) / 720p / 1080p / the phone's own, written as its numbers like 2400x1080 (`ScreenPixels`) (`EResolution`, `ApplyResolution` from `PlayerTick`: `r.MobileContentScaleFactor` set "by console", the only way the engine resizes the window live).
  360p (`EResolution::P360`, last because it is saved by number) = the 504p window with `r.ScreenPercentage` 71.4, so the HUD stays sharp. ADAPTIVE (default ON, `Game/AdaptiveResolution.h`, test `Game.AdaptiveResolution`):
  when the GPU needs more than 25 ms a frame only the 3D picture gets fewer pixels (never under 250 lines), and gets them back when there is room.
  CAMERA CUTOUT: the engine moves the HUD canvas out of the cutout but not the touches, so `DrawHUD` undoes that (`FFullScreenCanvas`): everything is in whole-screen pixels; things at the left / right edge
  add `SafeLeft` / `SafeRight` (HUD and `FTouchControls::SetViewport`). Check: `tools/shots.sh -shots=... -ExecCmds="SafeZone.EnableOverrides 1,SafeZone.Ratio.Left 0.9,r.DebugSafeZone.TitleRatio 0.99,r.DebugActionZone.ActionRatio 0.99"` (both of the last two are needed).
- Controls: floating left stick, drag to look (a finger slot reused by another finger within one frame restarts the
  touch, `AFPSPlayerController::InputTouch`; a look step > 35% of the screen height in one frame is ignored), FIRE (drag also aims) / JUMP buttons, above FIRE a close group (user's wish): RUN | R, under them AIM | SWAP
  (AIM exactly over the middle of FIRE, RUN above AIM, R above SWAP; DASH left of AIM; the nearest one gets the finger, `FTouchControls::GroupButtonAt`), 180° (turn round, left edge; T key / right stick click), TAKE when near a weapon; SWAP skips empty slots (`FArsenal::NextCarriedSlot`); WASD+mouse (Shift run, Q/wheel/1-4 switch, RMB aim, E take) and gamepad work too. No art assets were provided: art is procedural (see Content pipeline), except the meadow / forest-edge trees:
  Quaternius "Stylized Nature MegaKit" (CC0, `SourceArt/ThirdParty/quaternius/*.glb` in LFS -> `tools/art/thirdparty_trees.py`:
  one mesh per tree, 512 px textures, LODs on import; leafy + twisted on the meadow, twisted in front of the forest; colours: SIX LEAF COLOURS).

## Workflow (user's preferences)
Branches: `main` = always the runnable game (what is on the phone; the main checkout
`~/Code/android-game2` stays on it); `dev` = finished work landed but maybe not yet on the phone; every thread
works on its own branch in its own git worktree (T3 Code: project default "worktree", branch `t3code/...`
under `~/.t3/worktrees/`; set up by `tools/worktree-setup.sh`). Never commit directly to `main` or `dev`.
Thread branches are never pushed (a global hook refuses `t3code/*`); only `dev` and `main` go to GitHub.
1. Make the change; `tools/test.sh` must pass (add/adjust automation tests for new behavior). A new worktree
   compiles the game module from scratch on its first build.
2. Commit on the thread branch (pre-commit hook runs tests when Source/Config/uproject changed). The commit
   SUBJECT is shown in the game as the build's feature name (menu: last 3, HUD: latest), so write it as a
   short feature name. `tools/stamp-build.sh` skips merge commits and commits that don't touch the game.
   ALWAYS commit before you end a turn, without asking, even if the work isn't shipped yet: never leave
   uncommitted files. Safety net: `tools/autocommit.sh` (systemd user timer every 10 min, installed by
   `tools/install-autocommit-timer.sh`, which copies it to `~/.local/share/android-game2/`: rerun after editing it)
   commits work left untouched for 30 min on any branch but `main`/`dev` as `WIP: <branch name>`, without tests. If your
   last commit is a WIP one, give it a real subject (`git commit --amend`) before shipping; `ship.sh` tests it.
3. At the END of a task, ONCE: `tools/ship.sh`. It merges the latest `dev` in (other threads' work; on a
   conflict: resolve, `git commit --no-edit`, rerun), re-runs the tests if that brought code, moves `dev`
   to it and pushes, builds + installs on the real phone (`tools/run-on-phone.sh`, one phone install at a time),
   then moves `main` and pushes. `--no-phone` stops after `dev`. Don't screenshot/tap the phone otherwise.
4. Clean-up is automatic: `tools/cleanup-worktrees.sh` (systemd user timer every 3 h, installed by
   `tools/install-cleanup-timer.sh`, and after each ship) removes worktrees merged into `dev` once idle 6 h,
   and unmerged clean ones idle 14 days (branch kept); never dirty or in-use ones. Merged leftover branches
   are deleted.
- If a thread runs in the main checkout instead (local mode), it is on `main`: create a branch first
  (`git switch -c work/<name>`), then the same steps.

## Testing without disturbing the user
- NEVER open a visible window yourself: no plain `UnrealEditor`, no `tools/editor.sh` (that one is for the
  user), no windowed `-game` run, no windowed emulator. The user sees it pop up on their desktop.
- Headless: `UnrealEditor-Cmd ... -nullrhi -unattended` (what `tools/test.sh` does), or `xvfb-run` + `-RenderOffscreen`
  when rendering is needed (`tools/build-content.sh`, `tools/shots.sh`). Cooking and packaging
  (`tools/build-apk.sh`) are headless too.
- Visual checks: render offscreen (`-RenderOffscreen`, or under Xvfb), never on the real display.
- Real phone: no taps/screenshots unless the user asks; never without `game_in_focus`.
- The Android emulator (AVD `RedBall`, x86_64) segfaulted on start in Dec 2026, and this project builds arm64
  only (`bBuildForX8664=False`); enabling the emulator would mean adding x86_64 and checking it starts headless.

## APK size
190 -> ~139 MB (Dec 2026), nothing visible changed: `Source/AndroidGame2.Target.cs` turns all of Unreal's default plugins off for the phone game (they were 1/3 of the APK) and lists the few it needs: a
feature that needs another plugin (Niagara, media ...) must ADD IT THERE, or it works in the editor and is missing on the phone.
SAVES need `bUseExternalFilesDir=True` (`Config/DefaultEngine.ini`): a dropped plugin used to set it, and for a few builds the phone kept no saves (`build-apk.sh` / `check-aab.sh` now check it). Cook / pack settings + never-cooked editor folders: `Config/DefaultGame.ini`;
files left out of the pak: `Config/DefaultPakFileRules.ini`. Everything under the `DirectoriesToAlwaysCook` is packed whether used or not: delete assets that nothing uses any more.
What is inside: `UnrealPak Saved/StagedBuilds/Android_ASTC/AndroidGame2/Content/Paks/AndroidGame2-Android_ASTC.utoc -List -csv=out.csv`. After changing the plugin list, run a Linux package (`BuildCookRun -platform=Linux
-clientconfig=Development`), also as multiplayer host + client (IpNetDriver is a plugin). Unreal's own guide: `Engine/Extras/AgentTools/Skills/unreal-trim`.

## Layout
- `AndroidGame2.uproject` – project file; `EngineAssociation: "UE_5.9"` (registered in
  `~/.config/Epic/UnrealEngine/Install.ini` -> `~/UnrealEngine/UE_5.9`)
- `Source/AndroidGame2/` – game module (`AndroidGame2.Build.cs`); `Source/AndroidGame2/Tests/` – automation
  tests (`IMPLEMENT_SIMPLE_AUTOMATION_TEST`, names start with `AndroidGame2.`)
- `Source/*.Target.cs` – Game, Store (Google Play) and Editor targets
- `Config/DefaultEngine.ini` – mobile/scalable hardware target, Android settings (package
  `com.simpleGames99.gunsandmonsters`, min SDK 26, target 36, arm64, Vulkan + GLES, data inside the APK, landscape by
  default) and SDK/NDK/JDK paths
- `Content/` – assets (.uasset/.umap are Git LFS, see `.gitattributes`)
- `tools/env.sh` – sourced helper: toolchain env, project vars, `MAIN_DIR` (main checkout, shared `Saved/` state), `pick_phone` (real phone only: USB
  preferred, else Wi-Fi: `adb connect` to the IP saved in `Saved/phone-wifi-ip`, the usual test phone, which wins when several are connected over Wi-Fi (on USB it runs
  `adb tcpip 5555` so the cable can go; lasts until the phone reboots), else mDNS; sets `ANDROID_SERIAL`), `emulator_serial`, `game_in_focus`
- `tools/build-editor.sh` – compile the editor module (Linux)
- `tools/test.sh [filter]` – build + run automation tests headless (default filter `AndroidGame2.`)
- `tools/build-apk.sh [Development|Shipping]` – BuildCookRun -> `build/game.apk`
- `tools/build-aab.sh` – the Google Play version (see STORE VERSION); never installs anything
- `tools/check-aab.sh` – checks that bundle (signature, permissions, not debuggable, 16 KB pages, no password inside)
- `store/` – all for the Google Play page: `README.md` (step-by-step guide + form answers), texts, icon, banner, screenshots
  (`tools/art/store_graphics.py`, from frames of `KEEP=1 tools/trailer.sh`), privacy policy (keep it the same as `AFPSHUD::DrawPrivacy`)
- `tools/trailer.sh all` – store video: the game plays short scenes by itself offscreen, with real touches on the stick and buttons (`Game/TrailerDirector`, `-lakeshots -trailer=<scene>`; ~15 min; single scenes: `TOUCH=1 FPS=60 FRAMES=420 tools/trailer.sh spears ...`)
  -> `Saved/Videos/trailer/*.mp4`; `tools/art/trailer.py MUSIC.wav` (the Lake music from `gen_music.py`) cuts them together to the user's storyboard (2 Jan 2027; captions, every cut on the music's bars, no game sounds; end card "On Google Play soon (maybe)")
- `tools/grand-balance.sh [SKILLS] [FLOORS] [SEEDS]` – how long four skills of computer player survive in the Grand Castle and what they score (headless, `JOBS=n` at once; logs in `Saved/grand-balance`)
- `tools/full-games.sh [GAMES] [SEED]` – a computer player plays whole Lake games, all 14 missions with shop, special items, mines, barrels, saves and PLAY DAY 1 (`Tests/FullGameTests.cpp`, `Setups`; headless, ~2 h for games 1-5, `JOBS=n` at once), and lists everything
  that looks wrong as `FULLGAME BUG` (money, score, ammo, health, saves that don't come back the same, enemies that stand still for good, missions that don't end); logs in `Saved/full-games`. One mission alone: `EXTRA="-fullday=8" tools/full-games.sh 1`
- `tools/multi-test.sh MAP [SECONDS]` – two copies of the game play multiplayer with each other (headless; `PICTURES=1` = offscreen pictures of both)
- `tools/gentle.sh <command>` – runs something heavy without taking the whole computer (USER'S WISH: always check the load and leave some of the CPU free): measures what is free, leaves 30% of all cores (`LEAVE=n`), lowest priority. Use it for tests, builds, shots, `ship.sh`
- `tools/fps-test.sh [--pc]` – fps on the real phone (`Game/FpsTestDirector`, needs a Development APK in `build/game.apk`, and the phone UNLOCKED by the user; ~3 min) -> `Saved/fps-test-*.txt`.
  Measured 28 Dec 2026 on the Redmi Note 11: the GPU is the limit; at highest settings the 3D grass costs most (forest 34 fps, 60 without grass), then pixels; fog, water, sky and shadows hardly anything. Simple far tufts +2-3 fps, simple fog trees ~+1.
  Trees ALWAYS in 3D are SLOWER than switching to pictures (lowest 47 against 55 fps, highest 33.5 against 36.7): keep switching
- `tools/phone-install.sh` – installs `build/game.apk` and answers the phone's own install question, only if it names this game
- `tools/run-on-phone.sh` – build APK, install, launch on the real phone
- `tools/ship.sh [--no-phone]`, `tools/worktree-setup.sh`, `tools/cleanup-worktrees.sh [--dry-run]`,
  `tools/install-cleanup-timer.sh` – parallel-thread workflow (see Workflow)
- `tools/phone-wifi-watch.sh` (systemd user timer every 30 s, installed by `tools/install-phone-wifi-timer.sh`; user's wish, 30 Dec 2026: plugging in turns Wi-Fi debugging ON):
  (runs a copy in `~/.local/share/android-game2/`, so it works whatever branch is checked out) whenever the phone is plugged in over USB, switches ADB over Wi-Fi on (`adb tcpip 5555`, IP saved in
  `Saved/phone-wifi-ip`) so everything works without the cable until the phone reboots; skips while an install holds
  `Saved/.phone.lock`
- `tools/phone-logs.sh` – follow `UE` logcat output; `tools/phone-screenshot.sh OUT.png` (only when asked)
- `tools/editor.sh` – opens the editor for the user (window!)
- `tools/play-pc.sh [-touchui]` – plays the game in a desktop window for the user (window! never run it yourself)
- `tools/stamp-build.sh` – writes git-ignored `Game/BuildStamp.h` (hash, commit time, last 3 commit subjects,
  `+` = uncommitted changes); run by `build-editor.sh` and `build-apk.sh`, read via `FBuildInfo`
- `tools/build-models.sh` – Blender clean-up + headless import of the Meshy models (`SourceArt/Meshy/*`)
- `tools/build-content.sh` – regenerate procedural art + rebuild `/Game/Lake` and `/Game/Maps/Lake` (headless)
- `tools/build-hut.sh [--preview]` – Blender (headless) models the chicken-leg hut, then imports it into `/Game/Hut`
- `tools/build-tree-views.sh` – how the trees look further away: pictures from 8 sides, simpler 3D versions, leaf material, without the rest of the content
- `tools/build-tree-far.sh` – the simple 3D models the Lake's trees outside the fog are further away, without the rest of the content
- `tools/build-dead-trees.sh` – the bare trees in the Lake's fog, without the rest of the content
- `tools/build-tree-colours.sh` – the Lake trees' six leaf colours (leaf / picture materials), without the rest of the content
- `tools/build-hit-shapes.sh` – the creatures' exact hit shapes (`Enemy/CreatureShapes.inl`) from their models; run it after changing a model
- `tools/build-old-tree.sh` – the old tree + the photo bark on all trees (texture, far-away pictures), without the rest of the content
- `tools/build-lake-photos.sh` – the Lake's photo ground under the grass, photo footpaths, photo sky and the house's stone walls (textures + their materials), without the rest of the content
- `tools/build-boulder.sh [--preview]` – the castle gardens' boulders: stone + moss from the user's wall photo, modelled and baked (colour + normal map) in Blender, into `/Game/Boulder`
- `tools/build-barrel.sh [--preview]` – the red barrels (special item BARRELS): modelled + baked in Blender from the user's photo, into `/Game/Barrel`
- `tools/build-tutorial-target.sh` – the tutorial's flat wooden targets, into `/Game/Tutorial`
- `tools/build-castle-extras.sh` – Castle Defence's stair-side and handrail stones and the fire breathers' flame (textures + materials), without the rest of the content
- `tools/build-lake-castle.sh` – the Lake castle's mossy stone wall texture and material (`T_LakeCastleStone`, `M_LakeCastleStone`), without the rest of the content
- `tools/build-labyrinth.sh` – the Labyrinth mode's fieldstone wall texture and material (`T_LabyrinthWall`, `MI_LabyrinthWall`), without the rest of the content
- `tools/bake-light.sh [GrandCastle|Labyrinth|Labyrinth5|CastleLower|LakeCastle ...]` – works the torch light of those maps out again (offscreen; all without a name); `--materials` = only the rooms' `_Baked` materials
- `tools/shots.sh [-touchui] [-mobileperf]` – offscreen screenshot set (mobile renderer; `-mobileperf` = phone render settings) into `Saved/Screenshots/LinuxEditor/`.
  It sets `r.LightGridInjection.UseSpecializationConstants=0`: without that the PC draws NO point lights in the mobile renderer while the phone does. To see what the phone shows: `SHOTS_W=1120 SHOTS_H=504 tools/shots.sh -mobileperf`
- LAMPS on the phone: Unreal's Android default lets only 8 light a 64 px tile and drops the rest = black patches that jump about as the view moves; `ALakeWorld::MaxLightsPerTile` (32, every map) lifts that. Test `World.OnlyOwnScenery` counts every map's lamps against it. Shots `96b*`
- `tools/build-pier.sh` – the Lake pier's deck picture + material, without the rest of the content
- STONE PHOTOS FOR LATER (from the user, used nowhere yet, not in the game): `SourceArt/Reference/stones_*.jpg` (colourful_mossy, colourful_vivid, colourful_fieldstone, sandstone_slabs, river_pebbles)
- Source: `World/` (FLakeTerrain = pure map math; ALakeWorld builds terrain/forest/yard/house/boundary at load,
  nothing generated is saved in the map; the fog sheets and tree pictures are procedural meshes (8 sectors for
  culling; terrain chunks hidden in the fog aren't built), only meadow trees/bushes/rocks are instances: 26k instances lagged badly on the
  phone, `Lake.GroundCollision` asserts < 5000), `Player/` (character, Weapons rules, WeaponModels (primitives,
  shared by view model + pickups), WeaponPickup, touch controls, controller),
  EVERY MAP IS THE SAME ACTOR: `ALakeWorld::LoadAssets` loads only the scenery of the map being built (a block per map, `LoadNatureAssets` = shared by Lake + castle); a new map gets its own block + a line in test `World.OnlyOwnScenery`,
  `Enemy/` (FCreatureBrain state machine, EnemyNav around the lake, creature body/animation, spear),
  `Game/` (game mode + menu flow, SpawnRules, LakeShotDirector for `-lakeshots`), `UI/` (Canvas HUD + menu, FPS counter + build/feature line).

## Content pipeline (procedural, no hand-made assets)
1. `tools/art/gen_art.py` (system Python, numpy+Pillow) writes tileable PNG textures and low-poly glTF meshes
   to `SourceArt/Generated/` (git-ignored, seeded = reproducible).
2. `tools/art/build_content.py` runs in the FULL editor (`-ExecutePythonScript`, under `xvfb-run` +
   `-RenderOffscreen`; `-run=pythonscript` lacks editor subsystems and `-nullrhi` can't compile materials):
   imports them, builds materials (`M_WorldTex` box-mapped world-space + MIs, `M_MeshTex` for moving things,
   `M_Terrain` vertex-colour blend, `M_Water` opaque (depth in the water mesh's vertex colour: shallows -> deep, shore foam), `M_Emissive`), creates the map with one `LakeWorld`.
3. Gotchas found: Interchange imports glTF into `<name>/StaticMeshes/` (script moves them); one big
   ProceduralMesh trimesh silently lost collision in Chaos, so the terrain is one PMC per 32x32 chunk
   (`AndroidGame2.Lake.GroundCollision` test guards this); PMC winding `A,C,B / B,C,D` faces up.
- Unity builds merge .cpp files (grouping changes when files are added): file-local names in anonymous namespaces
  can collide (`M` in World/*.cpp is guarded by `ANDROIDGAME2_LAKE_METRES`).
- `.githooks/` (`core.hooksPath`) – pre-commit tests; commit-msg/pre-push chain to `~/.git-hooks`;
  pre-push + post-* run Git LFS

## Toolchain (user-local, not system)
- Unreal Engine 5.9.0 prebuilt at `~/UnrealEngine/UE_5.9` (bundles its own clang and .NET).
  Desktop entry `~/.local/share/applications/unreal-engine-5.9.desktop`.
- JDK 17 at `~/.local/jdk/17` (system Java is 25, too new; do not use it). UE's Gradle is 8.13 / AGP 8.13.
- Android SDK at `~/Android/Sdk`: platform android-36, build-tools 36.0.0 + 36.1.0, cmake 3.22.1,
  NDK r27c (`27.2.12479018`), the versions in `$UE_ROOT/Engine/Config/Android/Android_SDK.json`.
  `NDKROOT`/`NDK_ROOT`/`UE_ROOT` are exported in `~/.bashrc`; `tools/env.sh` sets everything itself.
- Gradle for UE runs with `GRADLE_USER_HOME=~/.gradle-unreal` (set in `tools/env.sh`, pinned to JDK 17):
  the global `~/.gradle/gradle.properties` pins Java 11 for the user's RuneLite projects; don't touch it.
- UBT: Unreal Build Accelerator is disabled in `~/.config/Unreal Engine/UnrealBuildTool/BuildConfiguration.xml`
  (it hung the first build and listens on 0.0.0.0:1345).
- git-lfs in `~/.local/bin`.
- GPU: RTX 4050 (NVIDIA driver, Vulkan) + Intel iGPU; `tools/editor.sh` forces the NVIDIA GPU (PRIME offload).

## Conventions
- C++ with Unreal style (`F`/`U`/`A` prefixes, PascalCase); tabs. Keep gameplay logic testable in plain C++
  or UObjects so automation tests can cover it without a rendering device.
- Touch first: design for touch input, keep tap targets >= 96px at 1080 wide.
- Never commit `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, `build/`, APKs or keystores.
