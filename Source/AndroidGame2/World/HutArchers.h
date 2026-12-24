#pragma once

#include "CoreMinimal.h"
#include "World/ChickenHutRules.h"

/**
 * Lake day 12: archers live in the hut on chicken legs until the main enemy (the brute with the axe) is dead. Two stand
 * on the porch and shoot, two wait inside; when one on the porch dies a waiting one walks out and takes his place, and a
 * new one appears inside a little later. Plain C++, unit tested. Metres in the hut's frame (ChickenHutRules).
 */
namespace HutArcherRules
{
	/** Slots 0..Posts-1 = the porch, then the waiting places inside. */
	constexpr int32 Posts = 2;
	constexpr int32 Waiting = 2;
	constexpr int32 Total = Posts + Waiting;
	/** A new archer in the hut this long after there was room for one (one at a time). */
	constexpr float NewOneAfterSeconds = 4.f;
	constexpr float WalkSpeed = 3.4f; // m/s
	/** They can't come closer, so they shoot much further than the archers on the grass: across the lake. */
	constexpr float ShootRangeCm = 30000.f;
	constexpr float ArrowSpeedCmS = 6000.f;

	constexpr float DoorX = (ChickenHutRules::DoorX0 + ChickenHutRules::DoorX1) * 0.5f;
	constexpr float DoorInY = 1.9f;
	constexpr float DoorOutY = 3.4f;

	inline bool IsPost(int32 Slot) { return Slot >= 0 && Slot < Posts; }
	inline FVector2D Spot(int32 Slot)
	{
		switch (Slot)
		{
		case 0: return FVector2D(-1.4f, 4.2f);
		case 1: return FVector2D(2.6f, 4.2f);
		case 2: return FVector2D(-1.2f, 0.9f);
		default: return FVector2D(0.6f, 0.4f);
		}
	}
	/** Where each goes to hide once the day is won: everybody inside. */
	inline FVector2D HideSpot(int32 Slot)
	{
		return Slot == 0 ? FVector2D(-2.6f, 1.6f) : Slot == 1 ? FVector2D(2.2f, 0.5f) : Spot(Slot);
	}
	/** Where a new one appears: the back of the room. */
	inline FVector2D NewOneAt() { return FVector2D(-0.15f, -2.f); }

	/** The next point to walk to on the way From -> Goal: straight, or through the middle of the doorway. */
	inline FVector2D NextPoint(const FVector2D& From, const FVector2D& Goal)
	{
		const bool bInLine = FMath::Abs(From.X - DoorX) < 0.1f;
		if (Goal.Y > ChickenHutRules::FrontWallY)
		{
			return From.Y >= DoorOutY - 0.05f ? Goal : FVector2D(DoorX, bInLine ? DoorOutY : DoorInY);
		}
		return From.Y <= DoorInY + 0.05f ? Goal : FVector2D(DoorX, bInLine ? DoorInY : DoorOutY);
	}
	/** One step of that walk (metres). */
	inline FVector2D Step(const FVector2D& From, const FVector2D& Goal, float Metres)
	{
		const FVector2D To = NextPoint(From, Goal) - From;
		const float Dist = To.Size();
		return Dist <= Metres ? From + To : From + To * (Metres / Dist);
	}
}

/** Who is in which slot. */
struct FHutGarrison
{
	bool bTaken[HutArcherRules::Total] = {};
	float NewOne = 0.f;

	/** All four are there from the start. */
	void Start() { *this = FHutGarrison(); }
	int32 Num() const
	{
		int32 N = 0;
		for (const bool b : bTaken)
		{
			N += b ? 1 : 0;
		}
		return N;
	}
	/** An empty place on the porch and somebody waiting: he (OutFrom) takes it (returned). INDEX_NONE = nobody moves. */
	int32 Relieve(int32& OutFrom)
	{
		using namespace HutArcherRules;
		for (int32 Post = 0; Post < Posts; ++Post)
		{
			for (int32 Slot = Posts; !bTaken[Post] && Slot < Total; ++Slot)
			{
				if (bTaken[Slot])
				{
					bTaken[Slot] = false;
					bTaken[Post] = true;
					OutFrom = Slot;
					return Post;
				}
			}
		}
		return INDEX_NONE;
	}
	/** A slot for a new archer who should appear now (the caller sets bTaken once he is there); INDEX_NONE = not yet. */
	int32 Tick(float DeltaSeconds)
	{
		using namespace HutArcherRules;
		if (Num() >= Total)
		{
			NewOne = NewOneAfterSeconds;
			return INDEX_NONE;
		}
		NewOne -= DeltaSeconds;
		if (NewOne > 0.f)
		{
			return INDEX_NONE;
		}
		for (int32 Slot = Posts; Slot < Total; ++Slot)
		{
			if (!bTaken[Slot])
			{
				return Slot;
			}
		}
		return INDEX_NONE; // (both waiting places full: Relieve empties one)
	}
	void Arrived(int32 Slot, bool bFirstOnes)
	{
		bTaken[Slot] = true;
		NewOne = bFirstOnes ? 0.f : HutArcherRules::NewOneAfterSeconds;
	}
};
