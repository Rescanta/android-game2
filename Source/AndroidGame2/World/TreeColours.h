#pragma once

#include "CoreMinimal.h"

/**
 * The Lake map's leaf colours (user's wish): green, pink-white, deep green, golden yellow, orange and maple red (natural ones only; bright red, violets and blue looked weird), each with the same chance on every leafy
 * and twisted tree. The conifers ("Pine"; the user's "eglės") are ALL green (10 on the Lake), and so is the old tree from the user's photo. Plain C++, unit tested. A tree carries its colour as 3 floats of custom data on its
 * instances (3D model and picture alike), read by M_Foliage / M_TreeView: leaf colour = brightness of the texture x these; 0 = as the texture is.
 */
struct ANDROIDGAME2_API FTreeColours
{
	enum class EColour : uint8 { Green, PinkWhite, DeepGreen, Gold, Orange, MapleRed, Num };
	enum class EKind : uint8 { Leafy, Twisted, Pine };
	static constexpr int32 NumColours = int32(EColour::Num);
	static constexpr int32 NumFloats = 3;

	/** The leaves' own colour (linear); the sun makes them lighter on screen. */
	static FLinearColor Leaf(EColour C)
	{
		switch (C)
		{
		case EColour::PinkWhite: return FLinearColor(0.786f, 0.378f, 0.535f);
		case EColour::DeepGreen: return FLinearColor(0.035f, 0.105f, 0.012f);
		case EColour::Gold: return FLinearColor(0.42f, 0.215f, 0.008f);
		case EColour::Orange: return FLinearColor(0.35f, 0.092f, 0.006f);
		case EColour::MapleRed: return FLinearColor(0.17f, 0.018f, 0.009f);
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
