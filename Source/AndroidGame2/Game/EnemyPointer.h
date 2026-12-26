#pragma once

#include "CoreMinimal.h"

/** The red arrow to the closest enemy at the start of a new Lake game (plain C++, unit tested; drawn by AFPSHUD::DrawEnemyPointer). */
namespace EnemyPointer
{
	/** Only on the Lake's first mission, until the player's own first kill. */
	inline bool IsShown(bool bLakeCampaign, int32 Day, bool bPlayerHasKilled) { return bLakeCampaign && Day == 1 && !bPlayerHasKilled; }

	/** Index of the place closest to From; INDEX_NONE when there is none. */
	inline int32 Closest(const FVector& From, TConstArrayView<FVector> Places)
	{
		int32 Best = INDEX_NONE;
		for (int32 i = 0; i < Places.Num(); ++i)
		{
			if (Best == INDEX_NONE || FVector::DistSquared(From, Places[i]) < FVector::DistSquared(From, Places[Best]))
			{
				Best = i;
			}
		}
		return Best;
	}

	/** Which way the arrow points on screen (a unit vector, Y down): up = straight ahead, right = to the right, down = behind. */
	inline FVector2D ScreenDirection(const FVector& From, const FVector& To, float ViewYaw)
	{
		const double Angle = FMath::DegreesToRadians((To - From).Rotation().Yaw - ViewYaw);
		return FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle));
	}

	inline FString Label(const FVector& From, const FVector& To)
	{
		return FString::Printf(TEXT("closest enemy: %d m"), FMath::RoundToInt32(FVector::Dist(From, To) / 100.0));
	}
}
