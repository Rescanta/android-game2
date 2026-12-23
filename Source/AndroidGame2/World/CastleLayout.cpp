#include "World/CastleLayout.h"

bool CastleLayout::IsGardenBed(float X, float Y, float Margin)
{
	auto OnOne = [&](const TArray<FGardenBed>& Beds) { return Beds.ContainsByPredicate([&](const FGardenBed& Bed) { return Bed.Contains(X, Y, Margin); }); };
	return OnOne(GardenBeds()) || OnOne(YardBeds());
}

float CastleLayout::FloorBelow(float X, float Y, float Z)
{
	if (DistanceInsideCastle(X, Y) <= 0.f)
	{
		return TerrainHeight(X, Y);
	}
	if (InYard(X, Y))
	{
		return LowZ;
	}
	constexpr float Under = 0.6f; // feet a little below a floor (corpses, steps) still count as on it
	return Z >= GroundZ - Under ? GroundZ : Z >= MidZ - Under ? MidZ : LowZ;
}

TArray<CastleLayout::FStairFlight> CastleLayout::Stairs()
{
	TArray<FStairFlight> Out;
	// 1-2. Grand West and East courtyard staircases rising smoothly from GroundZ (0.5 m) to RampartZ (5.9 m).
	// Run = 13.5 m, Rise = 5.4 m -> 22 steps, 24.5 cm riser, 61 cm tread, ~21.8 deg slope (super fluid!).
	Out.Add({ FVector2D(-9.5f, WallWestY + CloisterDepth + 2.2f), FVector2D(4.0f, WallWestY + CloisterDepth + 2.2f), GroundZ, RampartZ, 3.6f, 22 });
	Out.Add({ FVector2D(-9.5f, WallEastY - CloisterDepth - 2.2f), FVector2D(4.0f, WallEastY - CloisterDepth - 2.2f), GroundZ, RampartZ, 3.6f, 22 });

	// 3. Grand central North Sky-Terrace ceremonial staircase (12 m wide!) rising +1.5 m onto the open valley terrace.
	// Run = 4.2 m, Rise = 1.5 m -> 7 steps, 21.4 cm riser.
	Out.Add({ FVector2D(TerraceInnerX - 4.2f, 0.f), FVector2D(TerraceInnerX, 0.f), GroundZ, TerraceZ, 12.0f, 7 });

	// 4-5. Side connectors from the North Sky-Terrace up to the NW and NE high ramparts (+3.9 m rise).
	// Run = 9.5 m, Rise = 3.9 m -> 16 steps, 24.4 cm riser, positioned flush along the inner edge of the terrace ends.
	Out.Add({ FVector2D(TerraceInnerX + 2.4f, -15.5f), FVector2D(TerraceInnerX + 2.4f, -25.0f), TerraceZ, RampartZ, 3.4f, 16 });
	Out.Add({ FVector2D(TerraceInnerX + 2.4f,  15.5f), FVector2D(TerraceInnerX + 2.4f,  25.0f), TerraceZ, RampartZ, 3.4f, 16 });

	// 6-7. High sniper lookout stairs from the West & East ramparts up onto the NW & NE Bastion upper decks (+4.2 m rise).
	// Placed cleanly along the inner rampart side running North towards the bastion towers.
	Out.Add({ FVector2D(14.5f, WallWestY + 2.5f), FVector2D(25.0f, WallWestY + 2.5f), RampartZ, GroundZ + LookoutHeight, 2.6f, 18 });
	Out.Add({ FVector2D(14.5f, WallEastY - 2.5f), FVector2D(25.0f, WallEastY - 2.5f), RampartZ, GroundZ + LookoutHeight, 2.6f, 18 });

	// The lower storeys (6.5 m each: 26 steps of 25 cm, 26.6 deg), the same on the West and the East side.
	for (const float S : { -1.f, 1.f })
	{
		// Down from the cloister (entrance: its northernmost bay but one) to the mid storey's gallery under it.
		Out.Add({ FVector2D(5.5f, S * 27.25f), FVector2D(18.5f, S * 27.25f), MidZ, GroundZ, 2.7f, 26, true });
		// From the south rampart wing beside the keep down to the ward's roof terrace.
		Out.Add({ FVector2D(-45.4f, S * 20.5f), FVector2D(-32.2f, S * 20.5f), GroundZ, RampartZ, 3.4f, 22, true });
		// Along the ward's outer walls: yard storey -> mid storey -> roof terrace.
		Out.Add({ FVector2D(-81.f, S * 27.1f), FVector2D(-68.f, S * 27.1f), LowZ, MidZ, 3.f, 26, true });
		Out.Add({ FVector2D(-65.5f, S * 27.1f), FVector2D(-52.5f, S * 27.1f), MidZ, GroundZ, 3.f, 26, true });
	}
	return Out;
}

float CastleLayout::DistanceInsideCastle(float X, float Y)
{
	// Main fortress rectangle: the ward's South wall (-94) to North parapet (+33.0), West (-30.5) to East (+30.5).
	const float DX = FMath::Min(WallNorthX - X, X - (WardSouthX + 1.f));
	const float DY = FMath::Min(WallEastY + 0.5f - Y, Y - (WallWestY - 0.5f));
	float D = FMath::Min(DX, DY);
	// Corner bastion towers extend slightly outside the corner rectangle.
	for (const TArray<FTower>& Towers : { CornerTowers(), WardTowers() })
	{
		for (const FTower& T : Towers)
		{
			D = FMath::Max(D, T.Radius - 0.8f - FVector2D::Distance(FVector2D(X, Y), T.Center));
		}
	}
	return D;
}

bool CastleLayout::IsInsideCastle(float X, float Y)
{
	return DistanceInsideCastle(X, Y) > 0.f;
}

float CastleLayout::TerrainHeight(float X, float Y)
{
	// Signed distance outside the castle's outer walls.
	const float OutX = FMath::Max(0.f, FMath::Max(X - (WallNorthX + 0.6f), (WardSouthX - 1.2f) - X));
	const float OutY = FMath::Max(0.f, FMath::Max(Y - (WallEastY + 1.2f), (WallWestY - 1.2f) - Y));
	const float OutDist = FMath::Sqrt(OutX * OutX + OutY * OutY);

	if (OutDist <= 0.01f)
	{
		return InYard(X, Y) ? LowZ : GroundZ;
	}

	// The crag: from the foot of the 3-storey walls it plunges to the valley floor, ~46 m below the courtyard.
	const float CliffStart = 2.4f * FMath::SmoothStep(0.f, 3.5f, OutDist);
	const float CragDrop = 30.f * FMath::SmoothStep(1.5f, 34.f, OutDist);
	float H = CragTopZ - CliffStart - CragDrop;

	// Scenic rolling hills & valley floor outside the crag.
	const float ValleyBlend = FMath::SmoothStep(24.f, 54.f, OutDist);
	const float Hills = 6.0f * FMath::PerlinNoise2D(FVector2D(X / 72.f + 4.3f, Y / 72.f - 2.7f))
		+ 2.2f * FMath::PerlinNoise2D(FVector2D(X / 28.f - 7.1f, Y / 28.f + 11.4f));
	H += Hills * ValleyBlend;

	// Sweeping North valley basin with a gleaming mountain lake directly below the open Sky-Terrace!
	const float LakeDX = (X - 115.f) / 52.f;
	const float LakeDY = (Y - 2.f) / 72.f;
	const float LakeR = FMath::Sqrt(LakeDX * LakeDX + LakeDY * LakeDY);
	if (LakeR < 1.35f)
	{
		const float Basin = 1.f - FMath::SmoothStep(0.60f, 1.35f, LakeR);
		H = FMath::Lerp(H, ValleyWaterZ - 2.8f, Basin);
	}

	// Far outer perimeter rises gently into forested mountain foothills (behind which 3D peaks rise).
	const float EdgeDist = FVector2D(X, Y).Size();
	if (EdgeDist > 168.f)
	{
		const float Foot = FMath::SmoothStep(168.f, 248.f, EdgeDist);
		const float Ridge = 0.65f + 0.35f * FMath::PerlinNoise2D(FVector2D(X / 48.f, Y / 48.f));
		H += Foot * 34.f * Ridge;
	}

	// The road up to the main gate in the South: a ridge sloping down from the gate's threshold.
	if (X < WardSouthX - 1.2f && FMath::Abs(Y) < 30.f)
	{
		const float Along = (WardSouthX - 1.2f) - X;
		const float RoadZ = LowZ - 0.25f - 17.f * FMath::SmoothStep(4.f, 110.f, Along);
		const float Across = 1.f - FMath::SmoothStep(6.f, 28.f, float(FMath::Abs(Y)));
		H = FMath::Max(H, FMath::Lerp(H, RoadZ, Across));
	}

	return H;
}

bool CastleLayout::IsOverValleyLake(float X, float Y)
{
	return X > WallNorthX + 20.f && TerrainHeight(X, Y) < ValleyWaterZ;
}

FLinearColor CastleLayout::TerrainSurfaceWeights(float X, float Y)
{
	const float OutX = FMath::Max(0.f, FMath::Max(X - (WallNorthX + 3.5f), (WardSouthX - 2.5f) - X));
	const float OutY = FMath::Max(0.f, FMath::Max(Y - (WallEastY + 3.5f), (WallWestY - 3.5f) - Y));
	const float OutDist = FMath::Sqrt(OutX * OutX + OutY * OutY);

	float R = 0.f; // gravel/rock on steep crag cliffs and lake shoreline
	float B = 0.f; // dirt on winding approach road and under deep lake
	if (OutDist > 0.f && OutDist < 36.f)
	{
		// Exposed rocky cliff skirt around the castle plateau.
		R = (1.f - FMath::SmoothStep(24.f, 36.f, OutDist)) * 0.92f;
	}
	if (X < WardSouthX && X > WardSouthX - 110.f)
	{
		B = 1.f - FMath::SmoothStep(2.5f, 5.f, float(FMath::Abs(Y))); // the road to the main gate
		R *= 1.f - B;
	}
	const float H = TerrainHeight(X, Y);
	if (X > WallNorthX + 20.f)
	{
		const float AboveLake = H - ValleyWaterZ;
		if (AboveLake < 2.2f)
		{
			R = FMath::Max(R, 1.f - FMath::SmoothStep(0.2f, 2.2f, AboveLake));
		}
		if (AboveLake < -0.5f)
		{
			B = FMath::Max(B, FMath::SmoothStep(-0.5f, -2.f, AboveLake));
		}
	}
	return FLinearColor(FMath::Clamp(R, 0.f, 1.f), 0.f, FMath::Clamp(B, 0.f, 1.f), 1.f);
}
