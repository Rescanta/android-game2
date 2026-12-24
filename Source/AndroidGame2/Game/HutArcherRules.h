#pragma once

#include "CoreMinimal.h"
#include "World/ChickenHutRules.h"

/**
 * Lake days 2-11: 18 archers hold the hut on chicken legs (plain C++, unit tested; driven by ALakeGameMode::TickHutArchers,
 * the archers are moved by AEnemyCreature::StationInHut). Two stand outside its door and shoot, two wait inside; when one
 * outside falls, one from inside takes his place and a new one appears inside, until all 18 have come. They count for the
 * day, but the waves go on around them.
 */
namespace HutArcherRules
{
	/** Every day but the first (no hut) and the last (day 12, the bosses' day). */
	constexpr int32 FirstDay = 2;
	constexpr int32 LastDay = 11;
	constexpr int32 Total = 18;
	constexpr int32 NumOutside = 2;
	constexpr int32 NumInside = 2;
	constexpr int32 NumSpots = NumOutside + NumInside;
	inline int32 CountOnDay(int32 InDay) { return InDay >= FirstDay && InDay <= LastDay ? Total : 0; }

	/** They shoot this far (the hut's porch looks over the lake; ordinary archers 42 m). */
	constexpr float ShootRangeCm = 9000.f;
	/** Walking from the room out to the porch (metres per second). */
	constexpr float WalkSpeed = 2.6f;
	/** The first four are there one after another at once, the later ones appear inside this long after a place is free. */
	constexpr float FirstDelay = 0.15f;
	constexpr float NextDelay = 2.f;

	/** Where each stands, hut frame (metres): 0-1 on the porch on both sides of the door, 2-3 in the room. */
	inline FVector2D Spot(int32 I)
	{
		static const FVector2D Spots[NumSpots] = { { -0.9f, 3.75f }, { 3.0f, 3.75f }, { 0.2f, -0.3f }, { -1.6f, 1.0f } };
		return Spots[FMath::Clamp(I, 0, NumSpots - 1)];
	}
	inline bool IsOutside(int32 SpotIndex) { return SpotIndex < NumOutside; }
	/** The way from the room to a place on the porch: through the middle of the doorway. */
	inline TArray<FVector2D> WayOut(int32 SpotIndex)
	{
		const float DoorX = (ChickenHutRules::DoorX0 + ChickenHutRules::DoorX1) * 0.5f;
		return { FVector2D(DoorX, 1.7f), FVector2D(DoorX, 3.5f), Spot(SpotIndex) };
	}

	/** Who is where. Archers are numbered 0, 1, 2... in the order they come. */
	struct FSquad
	{
		struct FOrder
		{
			int32 Archer = INDEX_NONE;
			int32 Spot = 0;
			/** A new one appears on Spot; false: this one goes from the room out to Spot. */
			bool bNew = false;
		};

		int32 Size = 0;
		int32 Came = 0;
		int32 At[NumSpots] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
		float Delay = 0.f;

		void Start(int32 InSize)
		{
			*this = FSquad();
			Size = FMath::Max(0, InSize);
		}
		int32 Alive() const
		{
			int32 N = 0;
			for (const int32 A : At)
			{
				N += A != INDEX_NONE ? 1 : 0;
			}
			return N;
		}
		/** Still to be killed, come or not. */
		int32 Left() const { return Size - Came + Alive(); }
		bool IsBeaten() const { return Left() <= 0; }
		/** This one is dead (or got lost). */
		void OnGone(int32 Archer)
		{
			for (int32& A : At)
			{
				if (A == Archer && Archer != INDEX_NONE)
				{
					A = INDEX_NONE;
					Delay = Came >= NumSpots ? NextDelay : Delay;
				}
			}
		}
		/** What happens now, at most one thing a frame (call until the archers are beaten). */
		bool Tick(float DeltaSeconds, FOrder& Out)
		{
			Delay = FMath::Max(0.f, Delay - DeltaSeconds);
			// At the start everybody appears right on his own place.
			const bool bFirst = Came < FMath::Min(NumSpots, Size);
			if (!bFirst)
			{
				for (int32 To = 0; To < NumOutside; ++To)
				{
					for (int32 From = NumOutside; At[To] == INDEX_NONE && From < NumSpots; ++From)
					{
						if (At[From] != INDEX_NONE)
						{
							At[To] = At[From];
							At[From] = INDEX_NONE;
							Out = { At[To], To, false };
							return true;
						}
					}
				}
			}
			if (Came >= Size || Delay > 0.f)
			{
				return false;
			}
			for (int32 S = bFirst ? 0 : NumOutside; S < NumSpots; ++S)
			{
				if (At[S] == INDEX_NONE)
				{
					At[S] = Came++;
					Delay = bFirst ? FirstDelay : NextDelay;
					Out = { At[S], S, true };
					return true;
				}
			}
			return false;
		}
	};
}
