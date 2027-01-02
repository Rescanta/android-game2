#pragma once

#include "CoreMinimal.h"
#include "Game/SurvivalRules.h"

/**
 * SURVIVAL -> BIG CASTLE (user's wish, 2 Jan 2027; plain C++, unit tested): waves in the big castle's halls. The player starts with PISTOL,
 * KNIFE and no money; the shop opens after every wave, but never sells more DAMAGE for a weapon. Two records: the wave and the kills.
 */
namespace BigCastleRules
{
	struct FWave
	{
		int32 Spears = 0;
		int32 Archers = 0;
		int32 Total() const { return Spears + Archers; }
	};
	/** Wave 1 = 6 with spears, wave 2 = 4 with spears and 2 with bows (the user's); the later ones take turns at these two, stronger each time. */
	inline FWave Wave(int32 Number) { return Number % 2 == 1 ? FWave{ 6, 0 } : FWave{ 4, 2 }; }

	/** +10% health and +1% damage (at least +1) a wave, like the other survival maps. */
	inline float HealthScale(int32 Number) { return SurvivalRules::HealthScale(Number); }
	inline float Damage(float Base, int32 Number) { return SurvivalRules::Damage(Base, Number); }

	constexpr int32 StartingEuros = 0;
	/** From the last one's death to the shop (s). */
	constexpr float WaveClearDelay = 2.f;

	/** They appear out of sight, this far from the player on foot (metres), and never nearer than this in a straight line. */
	constexpr float SpawnMinWalk = 24.f;
	constexpr float SpawnMaxWalk = 48.f;
	constexpr float SpawnMinStraight = 15.f;
	/** One that neither moves nor sees the player for so long (s) turns up somewhere else near the player, or the wave would never end. */
	constexpr float StuckSeconds = 12.f;

	/** The red dots on the map: one blink every 3 s (user's wish). */
	constexpr float BlinkSeconds = 3.f;
	constexpr float BlinkOnSeconds = 0.6f;
	inline bool BlinkOn(float Time) { return FMath::Fmod(FMath::Max(Time, 0.f), BlinkSeconds) < BlinkOnSeconds; }

	struct FRecord
	{
		int32 Wave = 0;
		int32 Kills = 0;
		/** Each of the two counts on its own. True = one of them is a new best. */
		bool Offer(int32 InWave, int32 InKills)
		{
			if (InKills <= 0 || (InWave <= Wave && InKills <= Kills))
			{
				return false; // (a game without a single kill isn't worth a record)
			}
			Wave = FMath::Max(Wave, InWave);
			Kills = FMath::Max(Kills, InKills);
			return true;
		}
	};
	inline FString RecordLine(const FRecord& Best)
	{
		return Best.Kills > 0 ? FString::Printf(TEXT("RECORD: wave %d, %d kills"), Best.Wave, Best.Kills) : FString(TEXT("RECORD: -"));
	}
}
