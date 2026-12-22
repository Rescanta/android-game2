#include "World/CastleLayout.h"

bool CastleLayout::IsGardenBed(float X, float Y, float Margin)
{
	for (const FGardenBed& Bed : GardenBeds())
	{
		if (Bed.Contains(X, Y, Margin))
		{
			return true;
		}
	}
	return false;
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

	return Out;
}

float CastleLayout::DistanceInsideCastle(float X, float Y)
{
	// Main fortress rectangle: South keep wall (-39.5) to North parapet (+33.0), West (-30.5) to East (+30.5).
	const float DX = FMath::Min(WallNorthX - X, X - (KeepBackX + 2.f));
	const float DY = FMath::Min(WallEastY + 0.5f - Y, Y - (WallWestY - 0.5f));
	float D = FMath::Min(DX, DY);
	// Corner bastion towers extend slightly outside the corner rectangle.
	for (const FTower& T : CornerTowers())
	{
		D = FMath::Max(D, T.Radius - 0.8f - FVector2D::Distance(FVector2D(X, Y), T.Center));
	}
	return D;
}

bool CastleLayout::IsInsideCastle(float X, float Y)
{
	return DistanceInsideCastle(X, Y) > 0.f;
}

float CastleLayout::TerrainHeight(float X, float Y)
{
	// Signed distance outside the castle's monumental stone crag rim (tight to the outer walls so the dark-stone
	// cliff buttresses & banners stand out boldly above the plunging rocky slope!).
	const float OutX = FMath::Max(0.f, FMath::Max(X - (WallNorthX + 0.6f), (KeepBackX - 1.2f) - X));
	const float OutY = FMath::Max(0.f, FMath::Max(Y - (WallEastY + 1.2f), (WallWestY - 1.2f) - Y));
	const float OutDist = FMath::Sqrt(OutX * OutX + OutY * OutY);

	if (OutDist <= 0.01f)
	{
		return GroundZ;
	}
	// A flat stone apron outside the Great Hall's back gate (CASTLE DEFENCE: the day-4 giant stands there).
	if (InGateApron(X, Y))
	{
		return GroundZ;
	}

	// Steep dramatic citadel crag plunging from -2.2 m right outside the foundation skirt down to the alpine valley (-17 m).
	const float CliffStart = 2.6f * FMath::SmoothStep(0.f, 3.5f, OutDist);
	const float CragDrop = 14.8f * FMath::SmoothStep(1.5f, 25.f, OutDist);
	float H = GroundZ - CliffStart - CragDrop;

	// Scenic rolling hills & valley floor outside the crag.
	const float ValleyBlend = FMath::SmoothStep(16.f, 44.f, OutDist);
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
		H += Foot * 22.f * Ridge;
	}

	// Keep South approach ridge slightly higher (dramatic causeway ridge behind the keep).
	if (X < KeepBackX - 2.f && FMath::Abs(Y) < 28.f)
	{
		const float Causeway = (1.f - FMath::SmoothStep(6.f, 26.f, float(FMath::Abs(Y)))) * (1.f - FMath::SmoothStep(0.f, 80.f, (KeepBackX - 2.f) - X));
		H = FMath::Max(H, GroundZ - 9.f * FMath::SmoothStep(0.f, 80.f, (KeepBackX - 2.f) - X) * Causeway - 16.f * (1.f - Causeway));
	}

	return H;
}

bool CastleLayout::IsOverValleyLake(float X, float Y)
{
	return X > WallNorthX + 20.f && TerrainHeight(X, Y) < ValleyWaterZ;
}

FLinearColor CastleLayout::TerrainSurfaceWeights(float X, float Y)
{
	const float OutX = FMath::Max(0.f, FMath::Max(X - (WallNorthX + 3.5f), (KeepBackX - 2.5f) - X));
	const float OutY = FMath::Max(0.f, FMath::Max(Y - (WallEastY + 3.5f), (WallWestY - 3.5f) - Y));
	const float OutDist = FMath::Sqrt(OutX * OutX + OutY * OutY);

	float R = 0.f; // gravel/rock on steep crag cliffs and lake shoreline
	float B = 0.f; // dirt on winding approach road and under deep lake
	if (OutDist > 0.5f && OutDist < 26.f)
	{
		// Exposed rocky cliff skirt around the castle plateau.
		R = (1.f - FMath::SmoothStep(16.f, 26.f, OutDist)) * 0.92f;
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
