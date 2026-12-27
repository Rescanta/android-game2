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
		GrandCastle, // 1/4 (~4,096 m²) of a colossal castle's torchlit first floor ("?GrandCastle", no enemies yet)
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
		};
		return Maps[FMath::Clamp(int32(Map), 0, Num - 1)];
	}

	/** A card's tap index -> its map (anything out of range falls back to FOG). */
	inline EMap FromIndex(int32 Index)
	{
		return Index >= 0 && Index < Num ? EMap(Index) : EMap::Fog;
	}

	/** The line under a card's name. */
	inline FString RecordLine(int32 BestKills)
	{
		return BestKills > 0 ? FString::Printf(TEXT("RECORD: %d kills"), BestKills) : FString(TEXT("RECORD: -"));
	}
}
