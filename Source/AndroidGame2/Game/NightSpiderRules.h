#pragma once

#include "CoreMinimal.h"
#include "Game/DayCycle.h"

/**
 * Lake days played at NIGHT (DayRules::StageForLevel): 20 hairy spiders (ASpiderEnemy) come on top of the waves, 5 alive
 * at a time; when one dies the next one comes. They count for the day. Plain C++, unit tested.
 */
namespace NightSpiderRules
{
	constexpr int32 Total = 20;
	constexpr int32 MaxAlive = 5;
	constexpr float SpawnDelay = 0.6f;
	inline int32 CountOnDay(int32 Day) { return DayRules::Stage(DayRules::StageForLevel(Day)).bNight ? Total : 0; }

	struct FRun
	{
		int32 Size = 0;
		int32 Came = 0;
		float Delay = 0.f;

		void Start(int32 InSize) { *this = FRun(); Size = FMath::Max(0, InSize); }
		int32 Left(int32 Alive) const { return Size - Came + Alive; }
		bool IsBeaten(int32 Alive) const { return Left(Alive) <= 0; }
		/** A new one should be placed now; tell OnCame once it is (a failed try waits for the next delay). */
		bool Tick(float DeltaSeconds, int32 Alive)
		{
			Delay = FMath::Max(0.f, Delay - DeltaSeconds);
			if (Came >= Size || Alive >= MaxAlive || Delay > 0.f)
			{
				return false;
			}
			Delay = SpawnDelay;
			return true;
		}
		void OnCame() { ++Came; }
	};
}
