#include "Game/Survival2Rules.h"
#include "World/RuinsLayout.h"

namespace Survival2Rules
{
	TArray<FVector2D> WaveSpawns(const FVector2D& PlayerXY, FRandomStream& Rng)
	{
		TArray<FVector2D> Out;
		Out.Reserve(GroupSize);
		// Base direction away from the player (or random when player stands at the exact centre).
		const float AwayAng = PlayerXY.SizeSquared() > 4.f
			? FMath::Atan2(-PlayerXY.Y, -PlayerXY.X)
			: Rng.FRandRange(0.f, UE_TWO_PI);

		// Spread the 6 spear creatures across a wide ~200-degree arc on the far side of the ruined pit
		// so they charge in from across the dusty concrete arena without clumping or spawning on top of the player.
		for (int32 i = 0; i < GroupSize; ++i)
		{
			const float T = GroupSize > 1 ? (float(i) / float(GroupSize - 1) - 0.5f) : 0.f;
			FVector2D Best(28.f, 0.f);
			bool bFound = false;
			for (int32 Try = 0; Try < 24; ++Try)
			{
				const float Spread = Try < 8 ? T * 3.3f + Rng.FRandRange(-0.22f, 0.22f) : Rng.FRandRange(-UE_PI, UE_PI);
				const float Ang = AwayAng + Spread;
				const float Rad = Rng.FRandRange(23.5f, RuinsLayout::ArenaRadius - 3.2f);
				const FVector2D P(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
				if (FVector2D::Distance(P, PlayerXY) < 16.f)
				{
					continue;
				}
				if (!RuinsLayout::IsClearOfCover(P, 2.2f))
				{
					continue;
				}
				bool bTooClose = false;
				for (const FVector2D& Other : Out)
				{
					if (FVector2D::DistSquared(P, Other) < 9.f) // >= 3 m apart
					{
						bTooClose = true;
						break;
					}
				}
				if (bTooClose)
				{
					continue;
				}
				Best = P;
				bFound = true;
				break;
			}
			if (!bFound)
			{
				// Guaranteed safe fallback inside the circular arena opposite the player.
				const float Ang = AwayAng + T * 2.2f;
				Best = FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * 28.f;
			}
			Out.Add(Best);
		}
		return Out;
	}
}
