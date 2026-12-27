#pragma once

#include "CoreMinimal.h"
#include "Game/DayCycle.h"
#include "Enemy/EnemyBrains.h"

/**
 * Lake days played at NIGHT (DayRules::StageForLevel): 20 spiders (ASpiderEnemy) come on top of the waves, 5 alive
 * at a time; when one dies the next one comes. Once all spiders are dead 20 walking trees come, all together, out of the fog
 * all round the map (SpawnRules::ChooseAroundEntry), and once those are dead 20 twisted trees the same way (user's wish). They count for the day. Plain C++, unit
 * tested.
 */
namespace NightSpiderRules
{
	constexpr int32 Total = 20;         // spiders
	constexpr int32 WalkingTrees = 20;  // then these
	constexpr int32 TwistedTrees = 20;  // and these last
	constexpr int32 MaxAlive = 5;        // spiders
	constexpr float SpawnDelay = 0.6f;
	constexpr float TreeDelay = 0.1f;   // (20 in one frame would stutter)
	inline int32 CountOnDay(int32 Day) { return DayRules::Stage(DayRules::StageForLevel(Day)).bNight ? Total : 0; }
	inline int32 WalkingTreesOnDay(int32 Day) { return CountOnDay(Day) > 0 ? WalkingTrees : 0; }
	inline int32 TwistedTreesOnDay(int32 Day) { return CountOnDay(Day) > 0 ? TwistedTrees : 0; }

	struct FRun
	{
		int32 Size = 0; // all of them
		int32 Spiders = 0, Walking = 0, Twisted = 0;
		int32 Came = 0;
		float Delay = 0.f;

		void Start(int32 InSpiders, int32 InWalking, int32 InTwisted)
		{
			*this = FRun();
			Spiders = FMath::Max(0, InSpiders);
			Walking = FMath::Max(0, InWalking);
			Twisted = FMath::Max(0, InTwisted);
			Size = Spiders + Walking + Twisted;
		}
		/** What the next one to come is. */
		EEnemyKind NextKind() const { return Came < Spiders ? EEnemyKind::Spider : Came < Spiders + Walking ? EEnemyKind::Tree : EEnemyKind::Sentinel; }
		/** How many of a kind are still to come. */
		int32 ToCome(EEnemyKind Kind) const
		{
			const int32 First = Kind == EEnemyKind::Spider ? 0 : Kind == EEnemyKind::Tree ? Spiders : Spiders + Walking;
			const int32 N = Kind == EEnemyKind::Spider ? Spiders : Kind == EEnemyKind::Tree ? Walking : Kind == EEnemyKind::Sentinel ? Twisted : 0;
			return N - FMath::Clamp(Came - First, 0, N);
		}
		int32 Left(int32 Alive) const { return Size - Came + Alive; }
		bool IsBeaten(int32 Alive) const { return Left(Alive) <= 0; }
		/** A new one should be placed now; tell OnCame once it is (a failed try waits for the next delay). */
		bool Tick(float DeltaSeconds, int32 Alive)
		{
			Delay = FMath::Max(0.f, Delay - DeltaSeconds);
			const bool bTrees = Came >= Spiders;
			const bool bFirstTree = (Came == Spiders && Walking > 0) || (Came == Spiders + Walking && Twisted > 0);
			if (Came >= Size || Delay > 0.f || (bTrees ? bFirstTree && Alive > 0 : Alive >= MaxAlive))
			{
				return false;
			}
			Delay = bTrees ? TreeDelay : SpawnDelay;
			return true;
		}
		void OnCame() { ++Came; }
	};
}
