#pragma once

#include "CoreMinimal.h"

/**
 * The Lake map's leaf colours (user's wish): green, pink-white, red, violet, violet-blue and blue, each with the same chance on every leafy
 * and twisted tree. The conifers ("Pine"; the user's "eglės") are ALL green (10 on the Lake), and so is the old tree from the user's photo. Plain C++, unit tested. A tree carries its colour as 3 floats of custom data on its
 * instances (3D model and picture alike), read by M_Foliage / M_TreeView: leaf colour = brightness of the texture x these; 0 = as the texture is.
 */
struct ANDROIDGAME2_API FTreeColours
{
	enum class EColour : uint8 { Green, PinkWhite, Red, Violet, VioletBlue, Blue, Num };
	enum class EKind : uint8 { Leafy, Twisted, Pine };
	static constexpr int32 NumColours = int32(EColour::Num);
	static constexpr int32 NumFloats = 3;

	/** The leaves' own colour (linear); the sun makes them lighter on screen (the user's numbers themselves came out lilac: tuned on mission 1's pictures). */
	static FLinearColor Leaf(EColour C)
	{
		switch (C)
		{
		case EColour::PinkWhite: return FLinearColor(0.786f, 0.378f, 0.535f);
		case EColour::Red: return FLinearColor(0.29f, 0.f, 0.f); // in full sun on screen the user's rgb(225, 33, 32)
		case EColour::Violet: return FLinearColor(0.054f, 0.001f, 0.24f); // in full sun on screen the user's rgb(129, 7, 221)
		case EColour::VioletBlue: return FLinearColor(0.0135f, 0.001f, 0.17f); // in full sun on screen the user's rgb(65, 13, 204)
		case EColour::Blue: return FLinearColor(0.003f, 0.055f, 0.33f);
		default: return FLinearColor(0.097f, 0.207f, 0.f);
		}
	}

	/** The custom data for a tree of this kind; black = its texture already has this colour. */
	static FLinearColor InstanceData(EColour C, EKind Kind)
	{
		if (C == (Kind == EKind::Twisted ? EColour::PinkWhite : EColour::Green))
		{
			return FLinearColor(0.f, 0.f, 0.f);
		}
		// Brightness of the kind's leaf texture x its material's Tint (the leaves are one flat colour).
		const float Brightness = Kind == EKind::Leafy ? 0.1516f : (Kind == EKind::Twisted ? 0.5175f : 0.0666f);
		const FLinearColor L = Leaf(C);
		return FLinearColor(L.R / Brightness, L.G / Brightness, L.B / Brightness);
	}

	/** Draws the colours like cards from a shuffled pack of six: the same chance for each, and never a whole shore of one colour. */
	struct FBag
	{
		explicit FBag(int32 Seed) : Rng(Seed) {}
		EColour Draw()
		{
			if (Left.Num() == 0)
			{
				for (int32 i = 0; i < NumColours; ++i) { Left.Add(EColour(i)); }
			}
			const int32 i = Rng.RandRange(0, Left.Num() - 1);
			const EColour C = Left[i];
			Left.RemoveAtSwap(i);
			return C;
		}

		/** The colour of the next tree: a conifer is always green and takes no card, so the others still get all six evenly. */
		EColour DrawFor(EKind Kind) { return Kind == EKind::Pine ? EColour::Green : Draw(); }

	private:
		FRandomStream Rng;
		TArray<EColour> Left;
	};
};
