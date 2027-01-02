#include "World/LabyrinthThemes.h"

#define PROP(Name) TEXT("/Game/Lake/Meshes/" Name "." Name)
#define BOULDER(Name) TEXT("/Game/Boulder/" Name "." Name)

namespace LabyrinthThemes
{
	namespace
	{
		TArray<FTheme> MakeThemes()
		{
			TArray<FTheme> T;
			T.SetNum(48);
			const FProp Brazier{ PROP("SM_CastleBrazier"), TEXT("MI_CastleIronMetal"), 1.15f, true };

			// 1 Three-tier stone labyrinth: field stones, chunky stone floor.
			T[0].Wall = { TEXT("MI_LabyrinthWall") };
			T[0].Floor = { TEXT("MI_CastleRailStone") };

			// 2 Garden: hedges (the lake's photo grass, darker) along gravel paths, boulders and trees in the dead ends.
			T[1].Wall = { TEXT("MI_LabyrinthWall"), TEXT("T_Grass"), 230.f, FLinearColor(0.42f, 0.62f, 0.3f) };
			T[1].Floor = { TEXT("MI_CastleCobbleStone"), TEXT("T_Path"), 300.f, FLinearColor(0.62f, 0.56f, 0.47f) };
			T[1].Props = { { BOULDER("SM_Boulder_0"), nullptr, 1.1f }, { PROP("SM_QT_TwistedTree_1"), TEXT("MI_QT_BarkTwisted"), 7.5f, false, TEXT("MI_QT_Blossom") }, { BOULDER("SM_Boulder_1"), nullptr, 1.3f }, { PROP("SM_QT_Tree_2"), TEXT("MI_QT_Bark"), 8.f, false, TEXT("MI_QT_Leaves") } };

			// 3 Warm-up: the lake house's red field stones, footpath ground.
			T[2].Wall = { TEXT("MI_Brick") };
			T[2].Floor = { TEXT("MI_CastleCobbleStone"), TEXT("T_Path"), 300.f };
			T[2].Props = { { PROP("SM_QT_Pine_1"), TEXT("MI_QT_Bark"), 8.f, false, TEXT("MI_QT_Pine") }, { PROP("SM_Rock0"), TEXT("MI_Rock"), 1.2f }, { PROP("SM_QT_Tree_1"), TEXT("MI_QT_Bark"), 8.f, false, TEXT("MI_QT_Leaves") }, { PROP("SM_Rock2"), TEXT("MI_Rock"), 1.4f } };

			// 4 The long way: the mossy blocks of the castle across the lake.
			T[3].Wall = { TEXT("MI_LabyrinthWall"), TEXT("T_LakeCastleStone"), 420.f };
			T[3].Floor = { TEXT("MI_CastleCobbleStone") };
			T[3].Props = { Brazier, { BOULDER("SM_Boulder_0"), nullptr, 1.2f }, { PROP("SM_CastleFinial"), TEXT("MI_CastleGoldMetal"), 2.2f } };

			// 5 Next door: a timbered mine, earth floor, torches.
			T[4].Wall = { TEXT("MI_CastleWood") };
			T[4].Floor = { TEXT("MI_CastleCobbleStone"), TEXT("T_Dirt"), 260.f };
			T[4].bRoof = true;
			T[4].Props = { { PROP("SM_Rock1"), TEXT("MI_Rock"), 1.4f }, Brazier, { PROP("SM_Rock2"), TEXT("MI_CastleGoldMetal"), 0.9f } };

			// 6 Round tower: Castle Defence's honey-coloured blocks.
			T[5].Wall = { TEXT("MI_CastleStone") };
			T[5].Floor = { TEXT("MI_CastleCobbleStone") };
			T[5].Props = { { PROP("SM_CastleColumn"), TEXT("MI_CastleStoneTrim"), 2.6f }, Brazier, { PROP("SM_CastleFinial"), TEXT("MI_CastleGoldMetal"), 2.2f } };

			// 7 Roundabouts: the ruined arena's concrete under its storm sky.
			T[6].Wall = { TEXT("MI_RuinsConcrete") };
			T[6].Floor = { TEXT("MI_RuinsConcreteDark"), TEXT("T_RuinsFloor"), 500.f, FLinearColor(0.8f, 0.8f, 0.8f) };
			T[6].Props = { { PROP("SM_RuinsPillar_0"), TEXT("MI_RuinsConcrete"), 4.5f }, { PROP("SM_RuinsRubble_0"), TEXT("MI_RuinsRubble"), 1.2f }, { PROP("SM_RuinsPillar_1"), TEXT("MI_RuinsConcreteDark"), 3.4f }, { PROP("SM_RuinsRubble_1"), TEXT("MI_RuinsRubble"), 1.3f } };
			T[6].Sun = FRotator(-34.f, 128.f, 0.f);
			T[6].SunIntensity = 4.2f;
			T[6].SunColor = FLinearColor(0.84f, 0.89f, 0.96f);
			T[6].SkyIntensity = 1.f;
			T[6].Sky = TEXT("M_StormSky");
			T[6].Ambient = FLinearColor(0.4f, 0.39f, 0.37f);

			// 8 Three keys: a dungeon of dark castle stone.
			T[7].Wall = { TEXT("MI_CastleStoneDark") };
			T[7].Floor = { TEXT("MI_CastleRailStone") };
			T[7].bRoof = true;
			T[7].Props = { Brazier, { PROP("SM_CastleColumn"), TEXT("MI_CastleStoneTrim"), 2.4f } };

			// 9 Two storeys: pale castle trim over cobbles.
			T[8].Wall = { TEXT("MI_CastleStoneTrim"), nullptr, 300.f };
			T[8].Floor = { TEXT("MI_CastleCobbleStone") };
			T[8].Props = { Brazier, { BOULDER("SM_Boulder_1"), nullptr, 1.2f }, { PROP("SM_CastleColumn"), TEXT("MI_CastleStone"), 2.4f } };

			// 10 The giant: a canyon of rock at sunset.
			T[9].Wall = { TEXT("MI_Rock"), nullptr, 520.f, FLinearColor(1.35f, 0.92f, 0.66f) };
			T[9].Floor = { TEXT("MI_CastleCobbleStone"), TEXT("T_Gravel"), 300.f, FLinearColor(1.15f, 0.9f, 0.68f) };
			T[9].Props = { { PROP("SM_Rock0"), TEXT("MI_Rock"), 1.8f }, { PROP("SM_QT_Pine_2"), TEXT("MI_QT_Bark"), 5.f, false, TEXT("MI_QT_Pine") }, { PROP("SM_Rock1"), TEXT("MI_Rock"), 1.4f }, Brazier };
			T[9].Sun = FRotator(-14.f, 62.f, 0.f);
			T[9].SunIntensity = 4.5f;
			T[9].SunColor = FLinearColor(1.f, 0.66f, 0.38f);
			T[9].SkyIntensity = 1.6f;

			// 11 Three storeys: inside an old tree, bark walls and plank floors.
			T[10].Wall = { TEXT("MI_LabyrinthWall"), TEXT("T_QT_Bark"), 300.f };
			T[10].Floor = { TEXT("MI_Wood"), nullptr, 240.f };
			T[10].Props = { { PROP("SM_Bush"), TEXT("MI_Leaves"), 1.5f }, Brazier, { PROP("SM_QT_TwistedTree_3"), TEXT("MI_QT_BarkTwisted"), 3.9f, false, TEXT("MI_QT_Blossom") } };

			// 12 No way back: level 1's field stones at night, by moon and torches.
			T[11].Wall = { TEXT("MI_LabyrinthWall") };
			T[11].Floor = { TEXT("MI_CastleStoneDark") };
			T[11].bNight = true;
			T[11].SunIntensity = 0.8f;
			T[11].SunColor = FLinearColor(0.55f, 0.65f, 1.f);
			T[11].SkyIntensity = 1.f;
			T[11].Ambient = FLinearColor(0.16f, 0.2f, 0.3f);
			T[11].ExposureBias = 0.5f;
			T[11].Props = { Brazier, { PROP("SM_RuinsPillar_0"), TEXT("MI_CastleStoneDark"), 4.f }, { PROP("SM_Rock1"), TEXT("MI_Rock"), 1.5f } };

			// 13 Lost: all three storeys look the same, and so does every cell: the pictures repeat exactly once (twice) per cell of 5 m.
			T[12].Wall = { TEXT("MI_LabyrinthWall"), TEXT("T_LakeCastleStone"), 500.f, FLinearColor(0.78f, 0.8f, 0.86f) };
			T[12].Floor = { TEXT("MI_CastleRailStone"), nullptr, 250.f };
			T[12].bRoof = true;
			T[12].bNoClues = true;

			// ---- 14-18, very hard: 1 or 2 pictures each, every cell alike (the pictures repeat with the cells of 5 m), nothing to find the way by.
			auto Alike = [&T](int32 Level, int32 Pictures, const FSurface& Wall, const FSurface& Floor) -> FTheme&
			{
				FTheme& New = T[Level - 1];
				New.Pictures = Pictures;
				New.Wall = Wall;
				New.Floor = Floor;
				New.bNoClues = true;
				return New;
			};
			auto Night = [](FTheme& New)
			{
				New.bNight = true;
				New.SunIntensity = 0.8f;
				New.SunColor = FLinearColor(0.55f, 0.65f, 1.f);
				New.SkyIntensity = 1.f;
				New.Ambient = FLinearColor(0.16f, 0.2f, 0.3f);
				New.ExposureBias = 0.5f;
			};
			const TCHAR* const Any = TEXT("MI_LabyrinthWall"); // (rough stone: wears any picture)
			Alike(14, 2, { TEXT("MI_CastleStoneTrim"), nullptr, 250.f }, { TEXT("MI_CastleCobbleStone"), nullptr, 250.f }).bRoof = true;
			Alike(15, 2, { TEXT("MI_CastleWood"), nullptr, 250.f, FLinearColor(1.7f, 1.6f, 1.5f) }, { TEXT("MI_Wood"), nullptr, 250.f }).bRoof = true;
			Night(Alike(16, 1, { TEXT("MI_CastleStoneDark"), nullptr, 250.f, FLinearColor(2.6f, 2.6f, 2.6f) }, { TEXT("MI_CastleStoneDark"), nullptr, 500.f, FLinearColor(1.5f, 1.55f, 1.7f) }));
			Alike(17, 1, { TEXT("MI_Brick"), nullptr, 250.f }, { TEXT("MI_Brick"), nullptr, 500.f, FLinearColor(0.62f, 0.62f, 0.62f) }).bRoof = true;
			Alike(18, 2, { TEXT("MI_Rock"), nullptr, 500.f }, { Any, TEXT("T_Gravel"), 250.f, FLinearColor(0.7f, 0.7f, 0.74f) }).bRoof = true;

			// ---- 19-23, very easy and big: sunny, and something stands in every dead end, so one sees from the road that it is one.
			for (int32 i = 18; i < 23; ++i)
			{
				T[i].EmptyDeadEnds = 0.f;
			}
			// 19 The park.
			T[18].Wall = { Any, TEXT("T_Grass"), 230.f, FLinearColor(0.5f, 0.74f, 0.34f) };
			T[18].Floor = { TEXT("MI_CastleCobbleStone"), TEXT("T_Path"), 300.f, FLinearColor(0.95f, 0.86f, 0.7f) };
			T[18].Props = { { PROP("SM_QT_TwistedTree_1"), TEXT("MI_QT_BarkTwisted"), 7.5f, false, TEXT("MI_QT_Blossom") }, { BOULDER("SM_Boulder_0"), nullptr, 1.4f }, { PROP("SM_QT_Tree_1"), TEXT("MI_QT_Bark"), 8.f, false, TEXT("MI_QT_Leaves") }, { PROP("SM_CastleColumn"), TEXT("MI_CastleStoneTrim"), 2.6f }, { PROP("SM_QT_Pine_1"), TEXT("MI_QT_Bark"), 8.f, false, TEXT("MI_QT_Pine") } };
			// 20 The orchard: wooden fences on a lawn, trees.
			T[19].Wall = { TEXT("MI_Wood"), nullptr, 200.f };
			T[19].Floor = { TEXT("MI_CastleCobbleStone"), TEXT("T_CastleGrass"), 260.f };
			T[19].Props = { { PROP("SM_QT_Tree_2"), TEXT("MI_QT_Bark"), 7.f, false, TEXT("MI_QT_Leaves") }, { PROP("SM_QT_TwistedTree_3"), TEXT("MI_QT_BarkTwisted"), 7.f, false, TEXT("MI_QT_Blossom") }, { PROP("SM_Bush"), TEXT("MI_Leaves"), 1.7f } };
			// 21 Castle walk.
			T[20].Wall = { TEXT("MI_CastleStone") };
			T[20].Floor = { TEXT("MI_CastleRailStone") };
			T[20].Props = { Brazier, { PROP("SM_CastleColumn"), TEXT("MI_CastleStoneTrim"), 3.f }, { PROP("SM_CastleFinial"), TEXT("MI_CastleGoldMetal"), 2.4f }, { BOULDER("SM_Boulder_1"), nullptr, 1.3f } };
			// 22 The old arena, in the sun this time.
			T[21].Wall = { TEXT("MI_RuinsConcrete") };
			T[21].Floor = { TEXT("MI_RuinsConcreteDark"), TEXT("T_RuinsFloor"), 500.f, FLinearColor(0.95f, 0.92f, 0.86f) };
			T[21].Props = { { PROP("SM_RuinsPillar_0"), TEXT("MI_RuinsConcrete"), 4.8f }, { PROP("SM_RuinsRubble_0"), TEXT("MI_RuinsRubble"), 1.4f }, Brazier, { PROP("SM_RuinsPillar_1"), TEXT("MI_RuinsConcreteDark"), 3.6f }, { PROP("SM_QT_Pine_2"), TEXT("MI_QT_Bark"), 7.f, false, TEXT("MI_QT_Pine") } };
			// 23 The canyon: red rock in the evening sun.
			T[22].Wall = { TEXT("MI_Rock"), nullptr, 480.f, FLinearColor(1.5f, 0.78f, 0.5f) };
			T[22].Floor = { TEXT("MI_CastleCobbleStone"), TEXT("T_Dirt"), 300.f, FLinearColor(1.3f, 1.f, 0.72f) };
			T[22].Props = { { PROP("SM_Rock0"), TEXT("MI_Rock"), 2.f }, { PROP("SM_QT_Pine_2"), TEXT("MI_QT_Bark"), 5.5f, false, TEXT("MI_QT_Pine") }, { PROP("SM_Rock2"), TEXT("MI_Rock"), 1.7f }, Brazier };
			T[22].Sun = FRotator(-22.f, 62.f, 0.f);
			T[22].SunIntensity = 4.8f;
			T[22].SunColor = FLinearColor(1.f, 0.74f, 0.48f);
			T[22].SkyIntensity = 1.5f;

			// ---- 24-28, easy: 1 or 2 pictures each.
			Alike(24, 2, { Any, TEXT("T_Grass"), 230.f, FLinearColor(0.42f, 0.62f, 0.3f) }, { Any, TEXT("T_Path"), 300.f, FLinearColor(0.8f, 0.72f, 0.6f) });
			Alike(25, 2, { TEXT("MI_Brick"), nullptr, 250.f, FLinearColor(0.85f, 0.85f, 0.85f) }, { Any, TEXT("T_Dirt"), 280.f });
			Alike(26, 2, { TEXT("MI_CastleWood"), nullptr, 250.f, FLinearColor(1.9f, 1.75f, 1.6f) }, { TEXT("MI_Wood"), nullptr, 240.f }).bRoof = true;
			Alike(27, 1, { TEXT("MI_CastleStone"), nullptr, 480.f, FLinearColor(1.15f, 0.98f, 0.72f) }, { TEXT("MI_CastleStone"), nullptr, 700.f, FLinearColor(0.95f, 0.76f, 0.5f) });
			Alike(28, 2, { TEXT("MI_Rock"), nullptr, 420.f, FLinearColor(1.f, 0.97f, 0.92f) }, { Any, TEXT("T_Gravel"), 300.f });

			// ---- 29-33, medium: one picture for walls and floor; the floor darker or lighter, so that one sees where it ends.
			Alike(29, 1, { Any, TEXT("T_LakeCastleStone"), 420.f }, { Any, TEXT("T_LakeCastleStone"), 600.f, FLinearColor(0.6f, 0.64f, 0.56f) });
			Alike(30, 1, { TEXT("MI_RuinsConcrete"), nullptr, 400.f }, { TEXT("MI_RuinsConcrete"), nullptr, 500.f, FLinearColor(0.55f, 0.57f, 0.6f) }).bRoof = true;
			Alike(31, 1, { Any, TEXT("T_QT_Bark"), 300.f }, { Any, TEXT("T_QT_Bark"), 500.f, FLinearColor(0.62f, 0.55f, 0.48f) });
			Alike(32, 1, { TEXT("MI_CastleCobbleStone"), nullptr, 260.f }, { TEXT("MI_CastleCobbleStone"), nullptr, 340.f, FLinearColor(0.62f, 0.62f, 0.64f) });
			{
				FTheme& Wall = Alike(33, 1, { Any }, { Any, nullptr, 420.f, FLinearColor(0.6f, 0.56f, 0.5f) });
				Wall.Sun = FRotator(-20.f, 210.f, 0.f);
				Wall.SunColor = FLinearColor(1.f, 0.78f, 0.55f);
				Wall.SkyIntensity = 1.4f;
			}

			// ---- 34-38, hard: one picture for walls and floor.
			Night(Alike(34, 1, { TEXT("MI_CastleStoneTrim"), nullptr, 250.f, FLinearColor(0.8f, 0.9f, 1.1f) }, { TEXT("MI_CastleStoneTrim"), nullptr, 500.f, FLinearColor(0.48f, 0.54f, 0.66f) }));
			Alike(35, 1, { TEXT("MI_Wood"), nullptr, 250.f }, { TEXT("MI_Wood"), nullptr, 250.f, FLinearColor(0.6f, 0.56f, 0.52f) });
			Alike(36, 1, { TEXT("MI_CastleRailStone"), nullptr, 250.f }, { TEXT("MI_CastleRailStone"), nullptr, 500.f, FLinearColor(0.6f, 0.6f, 0.62f) });
			Alike(37, 1, { TEXT("MI_RuinsRubble"), nullptr, 250.f }, { TEXT("MI_RuinsRubble"), nullptr, 500.f, FLinearColor(0.58f, 0.56f, 0.54f) }).bRoof = true;
			Alike(38, 1, { Any, TEXT("T_CastleSlate"), 250.f }, { Any, TEXT("T_CastleSlate"), 500.f, FLinearColor(0.55f, 0.58f, 0.66f) });
			// ---- 39-48 (user's wish: ten more, scores about 400 to 4000): daylight or real torches. The easier half has landmarks, the harder half none.
			// 39 The monastery: whitewashed walls, slate floor, gardens in the dead ends.
			T[38].Wall = { Any, TEXT("T_Plaster"), 400.f, FLinearColor(0.95f, 0.9f, 0.8f) };
			T[38].Floor = { Any, TEXT("T_CastleSlate"), 420.f, FLinearColor(2.1f, 1.25f, 0.62f) };
			T[38].Props = { { PROP("SM_CastleColumn"), TEXT("MI_CastleStoneTrim"), 2.8f }, { PROP("SM_QT_TwistedTree_1"), TEXT("MI_QT_BarkTwisted"), 7.f, false, TEXT("MI_QT_Blossom") }, { BOULDER("SM_Boulder_0"), nullptr, 1.3f }, { PROP("SM_CastleFinial"), TEXT("MI_CastleGoldMetal"), 2.3f }, { PROP("SM_QT_Tree_2"), TEXT("MI_QT_Bark"), 7.5f, false, TEXT("MI_QT_Leaves") } };
			// 40 The old ship: below deck by torchlight, and the deck in the evening sun.
			T[39].Wall = { TEXT("MI_Wood"), nullptr, 260.f, FLinearColor(0.85f, 0.62f, 0.42f) };
			T[39].Floor = { Any, TEXT("T_PierDeck"), 500.f };
			T[39].Props = { Brazier, { PROP("SM_Rock2"), TEXT("MI_CastleGoldMetal"), 0.9f }, { PROP("SM_CastleFinial"), TEXT("MI_CastleGoldMetal"), 2.1f } };
			T[39].Sun = FRotator(-24.f, 155.f, 0.f);
			T[39].SunColor = FLinearColor(1.f, 0.8f, 0.58f);
			T[39].SkyIntensity = 1.3f;
			// 41 The red tower: roof tiles, pale floor.
			T[40].Wall = { Any, TEXT("T_Roof"), 300.f, FLinearColor(3.6f, 1.05f, 0.7f) };
			T[40].Floor = { TEXT("MI_CastleStoneTrim"), nullptr, 400.f, FLinearColor(0.34f, 0.31f, 0.27f) };
			T[40].Props = { Brazier, { BOULDER("SM_Boulder_1"), nullptr, 1.3f }, { PROP("SM_CastleColumn"), TEXT("MI_CastleStone"), 2.8f }, { PROP("SM_QT_Pine_1"), TEXT("MI_QT_Bark"), 7.f, false, TEXT("MI_QT_Pine") } };
			// 42 The treasury: golden walls, dark floor, torches.
			T[41].Wall = { Any, TEXT("T_CastleGold"), 320.f, FLinearColor(1.15f, 0.98f, 0.9f) };
			T[41].Floor = { TEXT("MI_CastleStoneDark"), nullptr, 400.f, FLinearColor(1.4f, 1.3f, 1.2f) };
			T[41].bRoof = true;
			T[41].Props = { Brazier, { PROP("SM_Rock2"), TEXT("MI_CastleGoldMetal"), 1.1f }, { PROP("SM_CastleFinial"), TEXT("MI_CastleGoldMetal"), 2.3f }, { PROP("SM_CastleColumn"), TEXT("MI_CastleStoneTrim"), 2.5f } };
			// 43 The ice caves: blue rock on three storeys, torches.
			T[42].Wall = { TEXT("MI_Rock"), nullptr, 460.f, FLinearColor(0.72f, 1.15f, 1.7f) };
			T[42].Floor = { Any, TEXT("T_Plaster"), 500.f, FLinearColor(0.55f, 0.72f, 0.9f) };
			T[42].bRoof = true;
			T[42].Props = { { PROP("SM_Rock0"), TEXT("MI_Rock"), 1.7f }, Brazier, { PROP("SM_Rock1"), TEXT("MI_Rock"), 1.3f } };
			// 44 The night garden: hedges by moon and torches, one-way gates.
			Night(Alike(44, 2, { Any, TEXT("T_Grass"), 250.f, FLinearColor(1.5f, 2.f, 1.3f) }, { TEXT("MI_CastleCobbleStone"), nullptr, 250.f }));
			// 45 The sunken temple: lion mosaics on both storeys, the upper one in the sun.
			Alike(45, 2, { Any, TEXT("T_CastleSteps"), 500.f }, { Any, TEXT("T_CastleGrass"), 250.f });
			// 46 The deep mine: brown rock on earth, torches, three keys.
			Alike(46, 2, { TEXT("MI_Rock"), nullptr, 500.f, FLinearColor(1.3f, 0.95f, 0.68f) }, { Any, TEXT("T_Dirt"), 250.f }).bRoof = true;
			// 47 The storm: bare concrete under the ruined arena's sky, one-way gates.
			{
				FTheme& Storm = Alike(47, 2, { Any, TEXT("T_Concrete"), 250.f }, { TEXT("MI_RuinsConcreteDark"), TEXT("T_RuinsFloor"), 500.f, FLinearColor(0.8f, 0.8f, 0.8f) });
				Storm.Sun = FRotator(-34.f, 128.f, 0.f);
				Storm.SunIntensity = 4.2f;
				Storm.SunColor = FLinearColor(0.84f, 0.89f, 0.96f);
				Storm.Sky = TEXT("M_StormSky");
				Storm.Ambient = FLinearColor(0.4f, 0.39f, 0.37f);
			}
			// 48 The pits: two closed areas, holes in the floor, torches; one picture.
			Alike(48, 1, { Any, TEXT("T_LakeCastleStone"), 500.f, FLinearColor(1.05f, 0.92f, 0.78f) }, { Any, TEXT("T_LakeCastleStone"), 250.f, FLinearColor(0.7f, 0.6f, 0.5f) }).bRoof = true;
			// Out in the sun the shaded sides aren't black (they are big and all one looks at in there).
			for (int32 i = 18; i < T.Num(); ++i)
			{
				if (!T[i].bRoof && !T[i].bNight)
				{
					T[i].SkyIntensity *= 2.2f;
				}
			}
			return T;
		}
	}

	const FTheme& Get(int32 Level)
	{
		static const TArray<FTheme> Themes = MakeThemes();
		return Themes[FMath::Clamp(Level, 1, Themes.Num()) - 1];
	}

	FLinearColor KeyColor(int32 Key)
	{
		return Key == 0 ? FLinearColor(1.f, 0.09f, 0.06f) : Key == 1 ? FLinearColor(0.08f, 0.35f, 1.f) : FLinearColor(1.f, 0.62f, 0.04f);
	}

	const TCHAR* KeyName(int32 Key)
	{
		return Key == 0 ? TEXT("RED") : Key == 1 ? TEXT("BLUE") : TEXT("YELLOW");
	}
}

#undef PROP
#undef BOULDER
