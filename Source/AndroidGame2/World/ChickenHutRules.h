#pragma once

#include "CoreMinimal.h"

/**
 * The hut on chicken legs (user's picture SourceArt/Reference/chicken_hut.jpg), on the Lake map's meadow across the
 * lake. Modelled in Blender from code (tools/art/chicken_hut.py -> tools/build-hut.sh -> /Game/Hut). Plain numbers,
 * unit tested. Metres in the hut's own frame (FLakeTerrain::HutFrame): origin on the ground under the middle of the
 * cabin, +Y = the front (porch, door) facing the lake, +X = the way the stair runs down, Z up.
 * The Blender model's front is its -Y: Blender (x, y, z) = hut (x, -y, z).
 */
namespace ChickenHutRules
{
	/** Underside of the floor platform = the hip joints (the legs are ~2.2x as long as in the picture). */
	constexpr float HipHeight = 12.f;
	/** Floor inside and porch deck. */
	constexpr float FloorHeight = 12.55f;
	/** Hips at (+-HipX, HipY, HipHeight). */
	constexpr float HipX = 1.6f;
	constexpr float HipY = -0.2f;
	/** Joint offsets (keep in step with chicken_hut.py THIGH / SHIN / ANKLE_H, Y flipped). */
	inline FVector HipToKnee() { return FVector(0.f, -1.1f, -5.4f); }
	inline FVector KneeToAnkle() { return FVector(0.f, 1.8f, -6.f); }
	constexpr float AnkleHeight = 0.62f;
	/** The stair: 57 steps from the ground at x = StairFootX up to the porch's right end (x = 3.9). */
	constexpr int32 StairSteps = 57;
	constexpr float StairFootX = 18.72f;
	constexpr float StairTopX = 3.9f;
	constexpr float StairY0 = 3.35f;
	constexpr float StairY1 = 4.55f;
	/** Walkable floor inside the log walls, and the doorway in the front wall. */
	constexpr float InsideX = 3.2f;
	constexpr float InsideY0 = -2.6f;
	constexpr float InsideY1 = 2.4f;
	constexpr float DoorX0 = 0.6f;
	constexpr float DoorX1 = 1.7f;
	constexpr float FrontWallY = 2.6f;
	/** Ground kept flat (terrain) and free of trees / stones: this rectangle in the hut frame + a soft margin. */
	constexpr float ClearX0 = -7.f;
	constexpr float ClearX1 = 21.5f;
	constexpr float ClearY0 = -7.f;
	constexpr float ClearY1 = 7.5f;
	constexpr float FlattenMargin = 6.f;
	/** Where it stands: this far round the lake from the yard (radians), this far up from the water (metres). */
	constexpr float AngleFromYard = -2.3f;
	constexpr float HutShoreMetres = 24.f;

	/** Cabin: top of the log walls, half span of the walls (outer faces), roof pitch, eaves, roof front/back. */
	constexpr float WallTopZ = 15.51f;
	constexpr float WallHalfSpan = 3.55f;
	constexpr float RoofPitchDeg = 40.f;
	constexpr float EaveX = 4.15f;
	constexpr float RoofY0 = -3.5f;
	constexpr float RoofY1 = 3.45f;
	/** Leg collision capsules (radius, metres). */
	constexpr float ThighRadius = 0.5f;
	constexpr float ShinRadius = 0.3f;

	/** A collision box in the hut frame (metres): centre, half size, turned by PitchDeg about the Y axis. */
	struct FHutBox
	{
		FVector Centre;
		FVector Half;
		float PitchDeg = 0.f;
		/** Part of the stair: it stays on the ground when the hut walks off. */
		bool bStair = false;
	};
	/** Roof underside height at x (metres from the ridge line). */
	inline float RoofUnder(float X) { return WallTopZ + (WallHalfSpan - FMath::Abs(X)) * FMath::Tan(FMath::DegreesToRadians(RoofPitchDeg)); }
	/**
	 * Invisible collision of the cabin and stair (the meshes themselves don't collide: simple boxes are cheap on the
	 * phone and work the same in the editor): deck, log walls (the doorway open), roof, stove, table, bench, porch
	 * railings (a gap where the stair arrives) and a ramp under the stair steps with a rail on each side.
	 */
	inline TArray<FHutBox> CollisionBoxes()
	{
		TArray<FHutBox> B;
		auto Add = [&B](float X0, float X1, float Y0, float Y1, float Z0, float Z1)
		{
			B.Add({ FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f), FVector((X1 - X0) * 0.5f, (Y1 - Y0) * 0.5f, (Z1 - Z0) * 0.5f), 0.f });
		};
		const float F = FloorHeight;
		const float WallTop = WallTopZ + 0.15f;
		Add(-3.9f, 3.9f, -3.15f, 4.8f, HipHeight, F);                       // deck: floor inside + porch
		Add(-WallHalfSpan, WallHalfSpan, -2.95f, -2.65f, F, WallTop);       // back wall
		Add(-WallHalfSpan, DoorX0, 2.45f, 2.75f, F, WallTop);               // front wall, left of the door
		Add(DoorX1, WallHalfSpan, 2.45f, 2.75f, F, WallTop);                // right of the door
		Add(DoorX0, DoorX1, 2.45f, 2.75f, F + 2.25f, WallTop);              // over the door
		for (const float S : { -1.f, 1.f })
		{
			Add(S * 3.4f - 0.15f, S * 3.4f + 0.15f, -2.95f, 2.75f, F, WallTop); // side walls
			// Roof slab (0.2 m thick) from the ridge down to the eave on this side.
			const float Pitch = FMath::DegreesToRadians(RoofPitchDeg);
			const FVector Top(0.f, 0.f, RoofUnder(0.f));
			const FVector Eave(S * EaveX, 0.f, RoofUnder(EaveX));
			const FVector Normal(S * FMath::Sin(Pitch), 0.f, FMath::Cos(Pitch));
			FVector C = (Top + Eave) * 0.5f + Normal * 0.1f;
			C.Y = (RoofY0 + RoofY1) * 0.5f;
			B.Add({ C, FVector((Eave - Top).Size() * 0.5f + 0.1f, (RoofY1 - RoofY0) * 0.5f, 0.1f), -S * RoofPitchDeg });
		}
		Add(-3.25f, -1.75f, -2.65f, -0.95f, F, F + 1.8f);                  // brick stove
		Add(0.7f, 2.2f, -1.75f, -0.9f, F, F + 0.78f);                      // table
		Add(2.83f, 3.23f, 0.f, 1.8f, F, F + 0.47f);                        // bench
		Add(-1.7f, -1.0f, -2.5f, -1.8f, F, F + 0.62f);                     // cauldron
		const float Rail = F + 1.1f;
		Add(-3.9f, 3.9f, 4.66f, 4.8f, F, Rail);                            // porch railings
		Add(-3.9f, -3.76f, 2.75f, 4.8f, F, Rail);
		Add(3.76f, 3.9f, 2.75f, StairY0 - 0.05f, F, Rail);
		Add(3.76f, 3.9f, StairY1 + 0.07f, 4.8f, F, Rail);
		// Stair: a ramp whose top runs through the middle of every step, from the ground up to the porch, and a
		// rail along each side.
		const float Tread = (StairFootX - StairTopX) / StairSteps;
		const float Rise = FloorHeight / StairSteps;
		const FVector Low(StairFootX + Tread * 0.5f, 0.f, 0.f);
		const FVector High(StairTopX + Tread * 0.5f, 0.f, FloorHeight);
		const FVector Along = (High - Low).GetSafeNormal();
		const FVector Up = FVector(-Along.Z, 0.f, Along.X) * (Along.X < 0.f ? -1.f : 1.f);
		const float Slope = -FMath::RadiansToDegrees(FMath::Atan2(Rise, Tread));
		const float HalfLen = (High - Low).Size() * 0.5f;
		FVector Mid = (Low + High) * 0.5f - Up * 0.15f;
		Mid.Y = (StairY0 + StairY1) * 0.5f;
		B.Add({ Mid, FVector(HalfLen, (StairY1 - StairY0) * 0.5f, 0.15f), Slope, true });
		for (const float Y : { StairY0 - 0.1f, StairY1 + 0.1f })
		{
			FVector R = (Low + High) * 0.5f + Up * 0.5f;
			R.Y = Y;
			B.Add({ R, FVector(HalfLen, 0.06f, 0.55f), Slope, true });
		}
		return B;
	}

	/** Toe bottoms: the ankle's height minus AnkleHeight must land on the ground (0). */
	inline float FootGroundZ() { return HipHeight + HipToKnee().Z + KneeToAnkle().Z - AnkleHeight; }
	/** Height of the step top k (0 = lowest; the last one is level with the porch). */
	inline float StepTopZ(int32 K) { return FloorHeight * float(K + 1) / float(StairSteps); }
	/** Distance outside the clear rectangle (0 inside). */
	inline float OutsideClear(const FVector2D& Local)
	{
		const float DX = FMath::Max3(ClearX0 - float(Local.X), float(Local.X) - ClearX1, 0.f);
		const float DY = FMath::Max3(ClearY0 - float(Local.Y), float(Local.Y) - ClearY1, 0.f);
		return FMath::Sqrt(DX * DX + DY * DY);
	}
}
