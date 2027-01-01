#pragma once

#include "CoreMinimal.h"

/**
 * The Lake castle's spiders (user's wish) and how they get about in it. Plain C++, unit tested. Metres in the castle's
 * own frame (LakeCastleRules), Z = feet.
 *
 * While the player is on the ground storey two spiders come on the storey above every 30 s, the first two at once, and
 * run down the stairs. They are extra: they never count for the mission.
 */
namespace LakeCastleNav
{
	/** Which storey somebody is on (0 ground .. 3 roof); on a flight of stairs half way between two. */
	ANDROIDGAME2_API float LevelAt(const FVector& Feet);
	/** Inside the walls (the gatehouse too). */
	ANDROIDGAME2_API bool IsIndoors(const FVector2D& P);
	/** The player here calls the spiders: on the ground storey, or not yet at the top of its stairs. */
	ANDROIDGAME2_API bool CallsSpiders(const FVector& Feet);
	/** Near enough to the castle that a walker must mind its walls (else the lake's own route does). */
	ANDROIDGAME2_API bool Applies(const FVector& From, const FVector& To);
	/** How far from the walls somebody's middle has to stay (a giant further, Body). */
	constexpr float BodyMetres = 0.7f;
	/** Where somebody at From walks next to get to To: round columns and stairwells, over the stairs, through the gates. */
	ANDROIDGAME2_API FVector2D WalkPoint(const FVector& From, const FVector& To, float Body = BodyMetres);
	/** The same for somebody in the air outside: round all of it (they fly lower than its towers). */
	ANDROIDGAME2_API FVector2D FlyPoint(const FVector2D& From, const FVector2D& To);
	/** Where the spiders come, on the storey above (feet). */
	ANDROIDGAME2_API TArray<FVector> NestSpots();

	struct FNest
	{
		static constexpr float EverySeconds = 30.f;
		static constexpr int32 AtOnce = 2;
		static constexpr int32 MaxAlive = 8; // (the phone; more come as soon as some are dead)
		float Wait = 0.f;
		/** How many come now. The 30 s go on while the player is elsewhere, so going out and in again brings no more. */
		int32 Tick(float DeltaSeconds, bool bCalled, int32 Alive);
	};
}
