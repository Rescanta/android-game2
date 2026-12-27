#pragma once

#include "CoreMinimal.h"

/**
 * What each Labyrinth level looks like, made only of materials, textures and meshes the game already has (/Game/Lake, /Game/Boulder).
 * Built by World/LakeWorldLabyrinth.cpp; the mazes themselves are in World/LabyrinthLayout.
 */
namespace LabyrinthThemes
{
	/** A box-mapped material (an instance of M_WorldTex), if wanted with another picture, picture size (cm) or tint. */
	struct FSurface
	{
		const TCHAR* Material = nullptr;
		const TCHAR* Texture = nullptr;
		float TileCm = 0.f;
		FLinearColor Tint = FLinearColor(0.f, 0.f, 0.f, 0.f); // (transparent = the material's own)
	};

	/** Something standing in some of the dead ends: landmarks to find the way by. */
	struct FProp
	{
		const TCHAR* Mesh = nullptr;     // whole path
		const TCHAR* Material = nullptr; // in /Game/Lake/Materials; nullptr = the mesh's own
		float HeightM = 1.f;             // scaled to this height
		bool bFire = false;              // flames in it (brazier)
		const TCHAR* Leaves = nullptr;   // a tree: the material of its leaves (Material is its bark)
	};

	struct FTheme
	{
		FSurface Wall, Floor;
		/** Every storey has a ceiling, the top one too: only torchlight. */
		bool bRoof = false;
		bool bNight = false;
		/** Nothing to find the way by: no landmarks, and the torches hang on any wall (elsewhere mostly on the east one: a compass). */
		bool bNoClues = false;
		TArray<FProp> Props;
		/** This share of the dead ends has nothing in it (it looks like a way on until one is in it). */
		float EmptyDeadEnds = 0.35f;
		/** > 0: walls and floors are made from only so many pictures, and nothing else stands about (user's wish from level 14 on). */
		int32 Pictures = 0;
		/** Daylight on the open top storey. */
		FRotator Sun = FRotator(-44.f, 38.f, 0.f);
		float SunIntensity = 5.f;
		FLinearColor SunColor = FLinearColor(1.f, 0.94f, 0.84f);
		float SkyIntensity = 0.75f;
		const TCHAR* Sky = TEXT("M_Sky");
		/** Light from below, for the walls the sun doesn't reach, where the sky alone leaves them black (alpha 0 = none). */
		FLinearColor Ambient = FLinearColor(0.f, 0.f, 0.f, 0.f);
		float ExposureBias = -0.85f;
	};

	ANDROIDGAME2_API const FTheme& Get(int32 Level);

	/** Levels after 13 have normal torches (real lamps, ALakeWorld::UpdateLabyrinthLamps), the others baked light (user's rule). */
	inline bool HasLamps(int32 Level) { return Level > 13; }

	/** The keys' and their doors' colours, and what they are called. */
	ANDROIDGAME2_API FLinearColor KeyColor(int32 Key);
	ANDROIDGAME2_API const TCHAR* KeyName(int32 Key);
}
