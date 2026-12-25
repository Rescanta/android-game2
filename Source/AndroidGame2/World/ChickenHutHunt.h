#pragma once

#include "CoreMinimal.h"
#include "World/ChickenHutWalk.h"

struct FLakeTerrain;

/**
 * Lake day 12: the hut on chicken legs no longer walks to and fro, it serves its archers (plain C++, unit tested; driven by
 * AChickenHut::Step). Metres, lake coordinates.
 *  - Both archers on the porch can shoot the player, not too far: it stands still.
 *  - They can't for a moment (behind the house, a tree, a wall, the hut's own back, too far or right under it): it turns
 *    round if that is enough, else walks to the nearest place both can shoot from, well inside their range, so that the
 *    player isn't out of reach again a step later. It stops on the way as soon as both can.
 *  - Nowhere can they (inside the house): it prowls round near the player until they can.
 * It goes anywhere on the meadow, round the house, the big stones, the fires and the yard's things; trees in its way are
 * avoided if that isn't far, else it pushes them over (AChickenHut).
 */
namespace ChickenHutWalk
{
	class ANDROIDGAME2_API FHutHunt
	{
	public:
		/** How many archers' places on the porch there are, all of which should see the player. */
		static constexpr int32 Posts = 2;
		/** It walks and turns this much faster than on the other days (the whole gait does, feet and all). */
		static constexpr float Pace = 2.5f;
		/** Goes to where the player is this near (their arrows reach 300 m)... */
		static constexpr float ComfortMetres = 200.f;
		/** ...and stays there until the player is further away than this... */
		static constexpr float LeaveMetres = 250.f;
		/** ...or nearer than this (under the porch they can't be shot at). */
		static constexpr float NearMetres = 18.f;
		static constexpr float NearComfortMetres = 28.f;
		/** The player must be out of sight this long before it sets off. */
		static constexpr float PatienceSeconds = 1.f;
		/** Trees whose trunk is this near its middle are in the way. */
		static constexpr float TreeReach = 4.5f;

		/** How many of the archers' places could see the player from Pos / Yaw; bNow: as the hut stands right now. */
		using FSight = TFunctionRef<int32(const FVector2D& Pos, float YawDeg, bool bNow)>;

		void Start(const FLakeTerrain& Terrain, const TArray<FVector2D>& Trees, const FVector2D& InPos, float InYaw);
		void Advance(float Dt, const FVector2D& Player, bool bPlayerAlive, FSight Sight);

		FVector2D GetPos() const { return Pos; }
		float GetYaw() const { return Yaw; }
		bool IsWalking() const { return Path.Num() > 0; }
		bool IsStanding() const { return Path.Num() == 0 && !bTurning; }
		int32 NumPlaces() const { return Nodes.Num(); }
		/** The hut's middle may not be here: the house, the stones, the fires, the yard's things, the water, the forest. */
		static bool IsBlocked(const FLakeTerrain& Terrain, const TArray<FVector2D>& Stones, const TArray<FVector2D>& Fires, const FVector2D& P);

	private:
		struct FLink { int32 To; float Cost; };
		struct FNode { FVector2D P; TArray<FLink, TInlineAllocator<8>> Links; };
		void BeginSearch(int32 PostsNow);
		void Search(const FVector2D& Player, FSight Sight);
		void GoTo(int32 Node, int32 See);
		void Stop() { Path.Reset(); bTurning = true; bSearching = false; Bad = 0.f; }

		TArray<FNode> Nodes;
		TArray<int32> Path;        // places still to walk through, the next one first
		TArray<int32> Order;       // places by how far it is to walk there
		TArray<int32> Previous;
		TArray<float> Cost;
		int32 Tested = 0;
		int32 HalfGood = INDEX_NONE; // the nearest place one of the two could shoot from
		int32 PostsAtStart = 0;
		int32 GoalPosts = 0;       // how many can shoot from where it is going
		bool bSearching = false;
		bool bTurning = false;     // towards the player, on the spot
		float Think = 0.f;
		float Bad = 0.f;
		float SinceSearch = 0.f;
		FVector2D Pos = FVector2D::ZeroVector;
		float Yaw = 0.f;
	};
}
