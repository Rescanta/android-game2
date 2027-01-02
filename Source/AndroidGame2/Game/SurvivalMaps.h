#pragma once

#include "CoreMinimal.h"

/**
 * The SURVIVAL map choice (main menu SURVIVAL -> this screen): one card per map with its picture (an offscreen
 * render, `tools/build-previews.sh` -> /Game/UI) and its record. Plain C++, unit tested.
 */
namespace SurvivalMaps
{
	enum class EMap : uint8
	{
		Fog,         // the flat square field in grey fog ("?Survival", SurvivalRules)
		Ruins,       // the shattered concrete arena ("?Survival2", Survival2Rules)
		GrandCastle, // the colossal torchlit castle of 5 floors and a roof ("?GrandCastle", GrandSurvivalRules: score instead of kills)
		BigCastle,   // 14,400 m² Return-to-Castle-Wolfenstein fortress (Floor 1, all 4 quarters, no enemies yet) ("?BigCastle")
		Nothingness, // the plain grey square of MULTIPLAYER, by FOG's rules ("?Survival?Nothingness"; same place in MultiRules::EMap)
		Count
	};

	struct FInfo
	{
		const TCHAR* Name;     // shown on the card
		const TCHAR* Texture;  // object path of the picture
	};

	inline constexpr int32 Num = int32(EMap::Count);

	inline const FInfo& Get(EMap Map)
	{
		static const FInfo Maps[Num] = {
			{ TEXT("FOG"), TEXT("/Game/UI/T_MapFog.T_MapFog") },
			{ TEXT("RUINS"), TEXT("/Game/UI/T_MapRuins.T_MapRuins") },
			{ TEXT("GRAND CASTLE"), TEXT("/Game/UI/T_MapGrandCastle.T_MapGrandCastle") },
			// Reuses the already-cooked mossy castle wall texture (0 extra MB of image assets!).
			{ TEXT("BIG CASTLE"), TEXT("/Game/Lake/Textures/T_LakeCastleStone.T_LakeCastleStone") },
			{ TEXT("NOTHINGNESS"), TEXT("/Game/UI/T_MapNothingness.T_MapNothingness") },
		};
		return Maps[FMath::Clamp(int32(Map), 0, Num - 1)];
	}

	/** A card's tap index -> its map (anything out of range falls back to FOG). */
	inline EMap FromIndex(int32 Index)
	{
		return Index >= 0 && Index < Num ? EMap(Index) : EMap::Fog;
	}

	/** BIG CASTLE is only there to look round in for now: its card says so instead of a record (user's wish). */
	inline bool HasEnemies(EMap Map)
	{
		return Map != EMap::BigCastle;
	}
	inline constexpr const TCHAR* NoEnemiesLine = TEXT("NO ENEMIES CREATED YET");

	/** The line under a card's name. */
	inline FString RecordLine(int32 BestKills)
	{
		return BestKills > 0 ? FString::Printf(TEXT("RECORD: %d kills"), BestKills) : FString(TEXT("RECORD: -"));
	}
}
