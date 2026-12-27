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
			T.SetNum(13);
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
