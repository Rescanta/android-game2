// Castle Defence, the two storeys UNDER the old castle and the closed yard with its three-storey wings (south, the side
// away from the flyers); all of it from CastleLayout. The top storey (courtyard, keep, ramparts) is LakeWorldCastle.cpp.
//
// Rooms: the scenery casts no real sun shadows here, so indoors everything wears "_Shade" materials: those batches sit
// in lighting channel 1, where there is no sun, only the sky's light and the rooms' own lamps (GetBatch).

#include "World/LakeWorld.h"
#include "World/CastleLayout.h"
#include "World/ShadowPainter.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace CastleBuildLocal
{
	UProceduralMeshComponent* AddPrism(AActor* Owner, USceneComponent* Root, const FVector& CenterCm, float RadiusCm,
		float Z0Cm, float Z1Cm, int32 Sides, UMaterialInterface* Mat, bool bCollide, float AngleOffsetRad);
	UProceduralMeshComponent* AddGrassSlab(AActor* Owner, USceneComponent* Root, const FVector& OriginCm,
		float X0M, float X1M, float Y0M, float Y1M, float ZTopM, UMaterialInterface* Mat);
}

namespace CastleLowerLocal
{
	using namespace CastleLayout;

	constexpr float SlabM = 0.5f;            // the mid storey's floor
	constexpr float BuriedZ = LowZ - 0.4f;   // underside of the yard storey's floor
	constexpr float PlinthZ = LowZ + 1.2f;   // top of the dark battered base of the outer walls
	constexpr float UnderTopZ = GroundZ - 0.35f; // underside of the courtyard / roof floor
	constexpr float WallMidY = 29.4f;        // the outer wall: sunlit outside of this, shaded inside

	struct FWindowRow
	{
		float Sill, Head, HalfWidth;
	};
	/** The windows of the mid / the yard storey. */
	constexpr FWindowRow MidRow = { MidZ + 1.45f, MidZ + 3.95f, 0.75f };
	constexpr FWindowRow LowRow = { LowZ + 1.9f, LowZ + 3.8f, 0.5f };

	/** Middle of the k-th window between two buttresses along the long walls (X). */
	constexpr float WindowX(int32 k) { return 25.75f - 6.5f * k; } // 25.75 .. -84.75 (k = 17)
	constexpr int32 NumWindowsX = 18;
	/** Is there a room behind it (a real opening), or rock / a flight of stairs (a blind window)? */
	bool IsRealWindow(float X, bool bMid)
	{
		for (const FStairFlight& S : Stairs())
		{
			if (S.bLower && FMath::Abs(S.StartXY.Y) > 25.f && X > S.StartXY.X - 0.8f && X < S.EndXY.X + 0.8f)
			{
				const float StepZ = FMath::Lerp(S.StartZ, S.EndZ, FMath::Clamp((X + 0.8f - S.StartXY.X) / (S.EndXY.X - S.StartXY.X), 0.f, 1.f));
				const FWindowRow& Row = bMid ? MidRow : LowRow;
				if (S.StartZ < Row.Sill && S.EndZ > Row.Sill && StepZ > Row.Sill - 0.3f)
				{
					return false;
				}
			}
		}
		return X < (bMid ? MidNorthX - 1.f : LowCoreX - 1.f);
	}

	TArray<FBox2D> Subtract(const TArray<FBox2D>& Rects, const TArray<FBox2D>& Holes)
	{
		TArray<FBox2D> Out = Rects;
		for (const FBox2D& H : Holes)
		{
			TArray<FBox2D> Next;
			for (const FBox2D& R : Out)
			{
				if (H.Min.X >= R.Max.X || H.Max.X <= R.Min.X || H.Min.Y >= R.Max.Y || H.Max.Y <= R.Min.Y)
				{
					Next.Add(R);
					continue;
				}
				const double X0 = FMath::Max(R.Min.X, H.Min.X), X1 = FMath::Min(R.Max.X, H.Max.X);
				auto Piece = [&](double AX0, double AX1, double AY0, double AY1)
				{
					if (AX1 - AX0 > 0.01 && AY1 - AY0 > 0.01)
					{
						Next.Add(FBox2D(FVector2D(AX0, AY0), FVector2D(AX1, AY1)));
					}
				};
				Piece(R.Min.X, X0, R.Min.Y, R.Max.Y);
				Piece(X1, R.Max.X, R.Min.Y, R.Max.Y);
				Piece(X0, X1, R.Min.Y, H.Min.Y);
				Piece(X0, X1, H.Max.Y, R.Max.Y);
			}
			Out = MoveTemp(Next);
		}
		return Out;
	}
	FBox2D FloorRect(float X0, float X1, float Y0, float Y1) { return FBox2D(FVector2D(X0, Y0), FVector2D(X1, Y1)); }
}

UMaterialInterface* ALakeWorld::Shade(UMaterialInterface* Mat)
{
	if (!Mat)
	{
		return nullptr;
	}
	const FString Name = Mat->GetName() + ShadeSuffix;
	if (const TObjectPtr<UMaterialInterface>* Found = ShadeMaterials.Find(Name))
	{
		return *Found;
	}
	// An instance made while the game runs can't be the parent of another one: a second one like it instead.
	UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(Mat);
	UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Dynamic ? Dynamic->Parent.Get() : Mat, this, *Name);
	if (Dynamic)
	{
		Made->CopyParameterOverrides(Dynamic);
	}
	for (const TCHAR* Param : { TEXT("TintA"), TEXT("TintB"), TEXT("Tint") })
	{
		// Nothing keeps the sky's light out of the rooms either: darker and warmer by hand.
		FLinearColor Tint;
		if (Mat->GetVectorParameterValue(FHashedMaterialParameterInfo(Param), Tint))
		{
			Made->SetVectorParameterValue(Param, Tint * FLinearColor(0.62f, 0.54f, 0.45f, 1.f));
		}
	}
	ShadeMaterials.Add(Name, Made);
	return Made;
}

void ALakeWorld::CastleBox(UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1)
{
	if (X1 - X0 > 0.01f && Y1 - Y0 > 0.01f && Z1 - Z0 > 0.01f)
	{
		AddBox(Mat, GetActorLocation() + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * 100.f, FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * 100.f);
	}
}

void ALakeWorld::CastleBoxPair(UMaterialInterface* Mat, float X0, float X1, float A0, float A1, float Z0, float Z1)
{
	CastleBox(Mat, X0, X1, -A1, -A0, Z0, Z1);
	CastleBox(Mat, X0, X1, A0, A1, Z0, Z1);
}

void ALakeWorld::CastleMesh(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& AtM, const FVector& Scale, float YawDegrees, bool bCollide)
{
	AddMeshInstance(Mesh, Mat, FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(YawDegrees)), GetActorLocation() + AtM * 100.f, Scale), bCollide);
}

// ------------------------------------------------------------------ rock, outer walls, floors

void ALakeWorld::BuildCastleLowerWalls()
{
	using namespace CastleLowerLocal;
	UMaterialInterface* const StoneIn = Shade(MatCastleStone);
	UMaterialInterface* const TrimIn = Shade(MatCastleStoneTrim);
	UMaterialInterface* const CobbleIn = Shade(MatCastleCobble);

	// The crag's rock right under the castle, and the dark battered base of the outer walls.
	CastleBox(MatCastleStoneDark, WardSouthX - 1.f, 34.6f, -OuterOutY - 0.8f, OuterOutY + 0.8f, FoundationZ, BuriedZ);
	CastleBoxPair(MatCastleStoneDark, WardSouthX - 1.f, 34.6f, OuterOutY - 0.1f, OuterOutY + 0.8f, BuriedZ, PlinthZ);
	CastleBox(MatCastleStoneDark, 33.4f, 34.6f, -OuterOutY, OuterOutY, BuriedZ, PlinthZ);
	CastleBoxPair(MatCastleStoneDark, WardSouthX - 1.f, WardSouthX + 0.1f, 3.6f, OuterOutY, BuriedZ, PlinthZ);

	// Solid: the block under the North Sky-Terrace, and the rock under the middle of the courtyard.
	CastleBox(MatCastleStone, MidNorthX + 0.3f, 33.6f, -WallMidY, WallMidY, BuriedZ, GroundZ - 0.15f);
	CastleBox(StoneIn, LowCoreX, MidNorthX + 0.4f, -OuterInY - 0.2f, OuterInY + 0.2f, BuriedZ, MidZ - SlabM);
	CastleBox(StoneIn, MidCoreX, MidNorthX + 0.4f, -MidCoreHalfY, MidCoreHalfY, MidZ - SlabM, UnderTopZ);
	CastleBoxPair(StoneIn, MidNorthX, MidNorthX + 0.4f, MidCoreHalfY, OuterInY + 0.2f, MidZ, UnderTopZ);

	// The long outer walls: strips of wall under / between / over the two rows of windows.
	const float X1 = 33.4f;
	auto Skin = [&](UMaterialInterface* Mat, float A0, float A1, bool bInside)
	{
		const float SX1 = bInside ? MidNorthX + 0.3f : X1, X0 = WardSouthX + (bInside ? 0.3f : 0.f); // the shaded half never shows outside
		CastleBoxPair(Mat, X0, SX1, A0, A1, BuriedZ, LowRow.Sill);
		CastleBoxPair(Mat, X0, SX1, A0, A1, LowRow.Head, MidRow.Sill);
		CastleBoxPair(Mat, X0, SX1, A0, A1, MidRow.Head, UnderTopZ);
		for (const bool bMid : { false, true })
		{
			const FWindowRow& Row = bMid ? MidRow : LowRow;
			float To = SX1; // from the North end southwards, a pier up to every real window
			for (int32 k = 0; k < NumWindowsX; ++k)
			{
				if (IsRealWindow(WindowX(k), bMid))
				{
					CastleBoxPair(Mat, WindowX(k) + Row.HalfWidth, To, A0, A1, Row.Sill, Row.Head);
					To = WindowX(k) - Row.HalfWidth;
				}
			}
			CastleBoxPair(Mat, X0, To, A0, A1, Row.Sill, Row.Head);
		}
	};
	Skin(MatCastleStone, WallMidY, OuterOutY, false);
	Skin(StoneIn, OuterInY, WallMidY + 0.02f, true);
	for (const bool bMid : { false, true })
	{
		const FWindowRow& Row = bMid ? MidRow : LowRow;
		const float H = Row.HalfWidth;
		for (int32 k = 0; k < NumWindowsX; ++k)
		{
			const float X = WindowX(k);
			if (FMath::Abs(X) < 4.f)
			{
				continue; // the turret in the middle of the wall
			}
			CastleBoxPair(MatCastleStoneTrim, X - H - 0.3f, X + H + 0.3f, OuterOutY - 0.1f, OuterOutY + 0.28f, Row.Sill - 0.28f, Row.Sill + 0.02f);
			if (IsRealWindow(X, bMid))
			{
				// Iron bars: daylight and the view come in, nobody climbs out.
				CastleBoxPair(MatCastleIron, X - 0.05f, X + 0.05f, WallMidY + 0.4f, WallMidY + 0.5f, Row.Sill, Row.Head);
				CastleBoxPair(MatCastleIron, X - H, X + H, WallMidY + 0.4f, WallMidY + 0.5f, (Row.Sill + Row.Head) * 0.5f - 0.05f, (Row.Sill + Row.Head) * 0.5f + 0.05f);
			}
			else
			{
				CastleBoxPair(MatCastleGlass, X - H, X + H, OuterOutY - 0.1f, OuterOutY + 0.07f, Row.Sill, Row.Head);
			}
			for (const float S : { -1.f, 1.f })
			{
				if (bMid)
				{
					CastleMesh(CastleArchMesh, MatCastleStoneTrim, FVector(X, S * (OuterOutY + 0.05f), Row.Head - 0.55f), FVector(0.4f, H * 2.f + 0.5f, 0.95f), 90.f, false);
				}
				else
				{
					CastleBox(MatCastleStoneTrim, X - H - 0.25f, X + H + 0.25f, S > 0.f ? OuterOutY - 0.1f : -OuterOutY - 0.2f, S > 0.f ? OuterOutY + 0.2f : -OuterOutY + 0.1f, Row.Head - 0.02f, Row.Head + 0.35f);
				}
			}
		}
	}
	// Pale string-courses along the floors, and the ward's buttresses (the old ones of the top storey reach down too).
	for (const float Z : { MidZ - 0.2f, GroundZ - 0.35f })
	{
		CastleBoxPair(MatCastleStoneTrim, WardSouthX, 29.f, OuterOutY - 0.1f, OuterOutY + 0.35f, Z, Z + 0.4f);
		CastleBox(MatCastleStoneTrim, WardSouthX - 0.35f, WardSouthX + 0.1f, -OuterOutY, OuterOutY, Z, Z + 0.4f);
	}
	for (int32 k = 0; k < 8; ++k)
	{
		const float X = -42.5f - 6.5f * k;
		CastleBoxPair(MatCastleStoneDark, X - 0.75f, X + 0.75f, OuterOutY, OuterOutY + 1.9f, FoundationZ, PlinthZ + 0.6f);
		CastleBoxPair(MatCastleStone, X - 0.62f, X + 0.62f, OuterOutY, OuterOutY + 1.25f, PlinthZ, GroundZ - 1.6f);
		CastleBoxPair(MatCastleStoneTrim, X - 0.72f, X + 0.72f, OuterOutY, OuterOutY + 0.9f, GroundZ - 1.6f, GroundZ - 1.1f);
	}
	// Blind windows in the North front, between its buttresses.
	for (int32 k = 0; k < 8; ++k)
	{
		const float Y = -19.75f + 5.5f * k;
		for (const FWindowRow& Row : { MidRow, LowRow })
		{
			CastleBox(MatCastleGlass, 33.5f, 33.68f, Y - Row.HalfWidth, Y + Row.HalfWidth, Row.Sill, Row.Head);
			CastleBox(MatCastleStoneTrim, 33.5f, 33.9f, Y - Row.HalfWidth - 0.3f, Y + Row.HalfWidth + 0.3f, Row.Sill - 0.28f, Row.Sill);
			CastleMesh(CastleArchMesh, MatCastleStoneTrim, FVector(33.65f, Y, Row.Head - 0.5f), FVector(0.4f, Row.HalfWidth * 2.f + 0.5f, 0.9f), 0.f, false);
		}
	}

	// The ward's South wall with the shut main gate.
	const float SouthWindowsY[] = { 20.f, 13.2f };
	auto SouthSkin = [&](UMaterialInterface* Mat, float SX0, float SX1)
	{
		const float A = WallMidY;
		CastleBox(Mat, SX0, SX1, -A, A, BuriedZ, LowRow.Sill);
		CastleBox(Mat, SX0, SX1, -A, A, LowRow.Head, MidRow.Sill);
		CastleBox(Mat, SX0, SX1, -A, A, MidRow.Head, UnderTopZ);
		for (const FWindowRow& Row : { LowRow, MidRow })
		{
			float To = A;
			for (const float Y : SouthWindowsY)
			{
				CastleBoxPair(Mat, SX0, SX1, Y + Row.HalfWidth, To, Row.Sill, Row.Head);
				To = Y - Row.HalfWidth;
			}
			CastleBox(Mat, SX0, SX1, -To, To, Row.Sill, Row.Head);
		}
	};
	const float SouthMidX = WardSouthX + 1.6f;
	SouthSkin(MatCastleStone, WardSouthX, SouthMidX);
	SouthSkin(StoneIn, SouthMidX - 0.02f, WardInX);
	for (const float Y : SouthWindowsY)
	{
		for (const FWindowRow& Row : { LowRow, MidRow })
		{
			const float H = Row.HalfWidth;
			CastleBoxPair(MatCastleStoneTrim, WardSouthX - 0.28f, WardSouthX + 0.1f, Y - H - 0.3f, Y + H + 0.3f, Row.Sill - 0.28f, Row.Sill + 0.02f);
			CastleBoxPair(MatCastleIron, SouthMidX - 0.5f, SouthMidX - 0.4f, Y - 0.05f, Y + 0.05f, Row.Sill, Row.Head);
			CastleBoxPair(MatCastleIron, SouthMidX - 0.5f, SouthMidX - 0.4f, Y - H, Y + H, (Row.Sill + Row.Head) * 0.5f - 0.05f, (Row.Sill + Row.Head) * 0.5f + 0.05f);
			for (const float S : { -1.f, 1.f })
			{
				CastleMesh(CastleArchMesh, MatCastleStoneTrim, FVector(WardSouthX - 0.05f, S * Y, Row.Head - 0.5f), FVector(0.4f, H * 2.f + 0.5f, 0.9f), 0.f, false);
			}
		}
	}
	for (const bool bOutside : { true, false })
	{
		UMaterialInterface* const Wood = bOutside ? MatCastleWood.Get() : Shade(MatCastleWood);
		UMaterialInterface* const Iron = bOutside ? MatCastleIron.Get() : Shade(MatCastleIron);
		const float Face = bOutside ? WardSouthX : WardInX, D = bOutside ? -1.f : 1.f;
		auto Leaf = [&](UMaterialInterface* Mat, float D0, float D1, float Y0, float Y1, float Z0, float Z1)
		{
			CastleBox(Mat, FMath::Min(Face + D * D0, Face + D * D1), FMath::Max(Face + D * D0, Face + D * D1), Y0, Y1, Z0, Z1);
		};
		Leaf(Wood, -0.05f, 0.2f, -3.3f, 3.3f, LowZ - 0.3f, LowZ + 5.f);
		for (float Y = -2.8f; Y <= 2.85f; Y += 0.7f)
		{
			Leaf(Iron, 0.2f, 0.32f, Y - 0.06f, Y + 0.06f, LowZ - 0.3f, LowZ + 4.9f);
		}
		for (float Z = LowZ + 0.6f; Z < LowZ + 4.8f; Z += 0.8f)
		{
			Leaf(Iron, 0.18f, 0.34f, -3.2f, 3.2f, Z - 0.05f, Z + 0.05f);
		}
		UMaterialInterface* const Trim = bOutside ? MatCastleStoneTrim.Get() : TrimIn;
		for (const float S : { -1.f, 1.f })
		{
			Leaf(Trim, -0.05f, 0.5f, S * 3.75f - 0.45f, S * 3.75f + 0.45f, LowZ - 0.3f, LowZ + 3.4f);
		}
		CastleMesh(CastleArchMesh, Trim, FVector(Face + D * 0.2f, 0.f, LowZ + 3.2f), FVector(0.7f, 8.4f, 2.5f), 0.f, false);
	}

	// Floors. Top: the ward's roof terrace and the pockets beside the keep; mid; yard storey. Under each a stone ceiling.
	TArray<FBox2D> TopHoles, MidHoles;
	for (const FStairHole& H : StairHoles())
	{
		(H.bTop ? TopHoles : MidHoles).Add(FloorRect(H.X0, H.X1, H.Y0, H.Y1));
	}
	const FBox2D Yard = FloorRect(YardX0, YardX1, -YardHalfY, YardHalfY);
	// Beside the courtyard's stairwells the curtain wall stands right on the hole's edge: no floor under it there, whose
	// side would lie in the same plane as the wall's face (green and yellow flickered through each other).
	for (FBox2D& H : TopHoles)
	{
		if (H.Min.X > KeepFrontX)
		{
			(H.Min.Y < 0.0 ? H.Min.Y : H.Max.Y) = H.Min.Y < 0.0 ? WallWestY : WallEastY;
		}
	}
	TopHoles.Add(Yard);
	MidHoles.Add(Yard);
	auto Slab = [&](UMaterialInterface* Mat, const TArray<FBox2D>& Rects, const TArray<FBox2D>& Holes, float Z0, float Z1)
	{
		for (const FBox2D& R : Subtract(Rects, Holes))
		{
			CastleBox(Mat, R.Min.X, R.Max.X, R.Min.Y, R.Max.Y, Z0, Z1);
		}
	};
	const float Edge = OuterOutY - 0.2f, In = OuterInY + 0.1f;
	Slab(MatCastleFloor, { FloorRect(WardSouthX + 0.2f, KeepBackX + 1.f, -Edge, Edge), FloorRect(KeepBackX + 1.f, KeepFrontX - 1.f, -Edge, -KeepHalfY), FloorRect(KeepBackX + 1.f, KeepFrontX - 1.f, KeepHalfY, Edge),
		// The courtyard itself (extends to WallNorthX so the ground-level alcoves beside the North Terrace are floored too).
		FloorRect(KeepFrontX - 1.f, WallNorthX, WallWestY + 0.5f, WallEastY - 0.5f) }, TopHoles, UnderTopZ, GroundZ);
	const TArray<FBox2D> MidRects = { FloorRect(WardInX - 0.1f, MidCoreX, -In, In), FloorRect(MidCoreX, MidNorthX + 0.1f, -In, -MidCoreHalfY), FloorRect(MidCoreX, MidNorthX + 0.1f, MidCoreHalfY, In) };
	Slab(StoneIn, MidRects, TopHoles, UnderTopZ - 0.2f, UnderTopZ);
	Slab(CobbleIn, MidRects, MidHoles, MidZ - SlabM, MidZ);
	const TArray<FBox2D> LowRects = { FloorRect(WardInX - 0.1f, LowCoreX, -In, In) };
	Slab(StoneIn, LowRects, MidHoles, MidZ - SlabM - 0.15f, MidZ - SlabM);
	Slab(CobbleIn, LowRects, { Yard }, BuriedZ, LowZ);
	CastleBox(MatCastleFloor, YardX0, YardX1, -YardHalfY, YardHalfY, BuriedZ, LowZ);

	// Corners filled behind the round towers' drums.
	CastleBoxPair(StoneIn, WardInX - 0.1f, WardInX + 4.f, 25.7f, In, BuriedZ, UnderTopZ);
	CastleBoxPair(StoneIn, WallSouthX - 6.2f, WallSouthX + 6.2f, 23.8f, In, BuriedZ, UnderTopZ);

	// The wall between the rooms under the keep and the ward's north wing, with its five archways a storey.
	for (const float Floor : { MidZ, LowZ })
	{
		const float Ceiling = Floor == MidZ ? UnderTopZ - 0.1f : MidZ - SlabM - 0.1f;
		const float Head = Floor + 4.5f;
		CastleBox(StoneIn, PartX0, PartX1, -In, In, Head, Ceiling);
		float From = -In;
		for (const FOpening& Gap : PartOpenings())
		{
			CastleBox(StoneIn, PartX0, PartX1, From, Gap.Y - Gap.Width * 0.5f, Floor, Head);
			CastleMesh(CastleArchMesh, TrimIn, FVector((PartX0 + PartX1) * 0.5f, Gap.Y, Floor + 2.6f), FVector(PartX1 - PartX0 + 0.3f, Gap.Width + 0.5f, 2.2f), 0.f, false);
			From = Gap.Y + Gap.Width * 0.5f;
		}
		CastleBox(StoneIn, PartX0, PartX1, From, In, Floor, Head);
	}

	// Round towers at the ward's south corners, and the pair beside the main gate.
	auto Tower = [&](const FVector2D& At, float R, float TopZ, float ConeH, int32 Sides)
	{
		const FVector C = GetActorLocation() + FVector(At, 0.f) * 100.f;
		const float Turn = UE_PI / Sides;
		auto Drum = [&](UMaterialInterface* Mat, float Radius, float Z0, float Z1, bool bCollide)
		{
			Generated.Add(CastleBuildLocal::AddPrism(this, Root, C, Radius * 100.f, Z0 * 100.f, Z1 * 100.f, Sides, Mat, bCollide, Turn));
		};
		Drum(MatCastleStoneDark, R + FMath::Min(0.6f, R * 0.14f), FoundationZ, PlinthZ + 0.5f, true);
		Drum(MatCastleTower, R, PlinthZ + 0.4f, TopZ, true);
		Drum(MatCastleStoneTrim, R + 0.25f, GroundZ - 0.4f, GroundZ + 0.1f, false);
		Drum(MatCastleStoneTrim, R + 0.45f, TopZ - 0.5f, TopZ + 0.35f, false);
		CastleMesh(CastleRoofConeMesh, MatCastleSlateCone, FVector(At, TopZ + 0.3f), FVector(R + 0.9f, R + 0.9f, ConeH), 0.f, false);
		CastleMesh(CastleFinialMesh, MatCastleGold, FVector(At, TopZ + ConeH + 0.5f), FVector(0.9f, 0.9f, 2.f), 0.f, false);
		ShadowCasters.Add(FShadowCaster::MakeTrunk(At, R + 0.4f, TopZ - GroundZ + ConeH * 0.55f, 0.6f));
	};
	for (const FTower& T : WardTowers())
	{
		Tower(T.Center, T.Radius, GroundZ + T.Height, 8.8f, 12);
	}
	for (const float S : { -1.f, 1.f })
	{
		Tower(FVector2D(WardSouthX - 0.2f, S * 6.4f), 2.2f, GroundZ + 3.4f, 5.f, 8);
	}
}

// ------------------------------------------------------------------ the closed yard, its arcades, the roof terrace

void ALakeWorld::BuildCastleYard()
{
	using namespace CastleLowerLocal;
	const float GZ = GroundZ;
	const float RimX = (YardX1 - YardX0) * 0.5f, MidX = (YardX0 + YardX1) * 0.5f;
	TArray<FVector> Flames;

	// One ring of four straight pieces along the yard's edge: Out metres into the wings, Into metres into the yard.
	auto Ring = [&](UMaterialInterface* Mat, float Into, float Out, float Z0, float Z1)
	{
		CastleBoxPair(Mat, YardX0 - Out, YardX1 + Out, YardHalfY - Into, YardHalfY + Out, Z0, Z1);
		CastleBox(Mat, YardX0 - Out, YardX0 + Into, -YardHalfY + Into, YardHalfY - Into, Z0, Z1);
		CastleBox(Mat, YardX1 - Into, YardX1 + Out, -YardHalfY + Into, YardHalfY - Into, Z0, Z1);
	};
	for (const float Floor : { LowZ, MidZ })
	{
		const float Up = Floor + StoreyHeight; // the next floor
		// Columns, pointed arches between them, the wall above up to a pale cornice.
		for (const float S : { -1.f, 1.f })
		{
			for (int32 i = 0; i < YardBaysX; ++i)
			{
				if (i > 0)
				{
					CastleMesh(CastleColumnMesh, MatCastleStoneTrim, FVector(FMath::Lerp(YardX0, YardX1, float(i) / YardBaysX), S * YardHalfY, Floor), FVector(0.95f, 0.95f, 3.35f), 0.f, true);
				}
				CastleMesh(CastleArchMesh, MatCastleStoneTrim, FVector(YardBayX(i), S * YardHalfY, Floor + 3.25f), FVector(0.76f, 2.f * RimX / YardBaysX, 2.2f), 90.f, false);
			}
			for (int32 i = 0; i < YardBaysY; ++i)
			{
				if (i > 0)
				{
					CastleMesh(CastleColumnMesh, MatCastleStoneTrim, FVector(MidX + S * RimX, FMath::Lerp(-YardHalfY, YardHalfY, float(i) / YardBaysY), Floor), FVector(0.95f, 0.95f, 3.35f), 0.f, true);
				}
				CastleMesh(CastleArchMesh, MatCastleStoneTrim, FVector(MidX + S * RimX, YardBayY(i), Floor + 3.25f), FVector(0.76f, 2.f * YardHalfY / YardBaysY, 2.2f), 0.f, false);
			}
		}
		Ring(MatCastleStone, 0.36f, 0.36f, Floor + 5.3f, Up);
		Ring(MatCastleStoneTrim, 0.6f, 0.4f, Up - 0.32f, Up + 0.02f);
		// The balustrade of the storey above (mid: the gallery; top: the roof terrace).
		Ring(MatCastleStone, 0.2f, 0.16f, Up, Up + 0.84f);
		Ring(MatCastleStoneTrim, 0.3f, 0.26f, Up + 0.84f, Up + 0.98f);
	}
	for (const float X : { YardX0, YardX1 })
	{
		CastleBoxPair(MatCastleStoneTrim, X - 0.65f, X + 0.65f, YardHalfY - 0.65f, YardHalfY + 0.65f, LowZ, GZ + 1.25f);
		for (const float S : { -1.f, 1.f })
		{
			CastleMesh(CastleFinialMesh, MatCastleGold, FVector(X, S * YardHalfY, GZ + 1.25f), FVector(0.6f, 0.6f, 0.9f), 0.f, false);
		}
	}
	// Banners down the yard's walls.
	if (CastleBannerMesh && MatCastleBannerRed && MatCastleBannerBlue)
	{
		for (const float S : { -1.f, 1.f })
		{
			for (const int32 i : { 1, 3, 5 })
			{
				const float X = FMath::Lerp(YardX0, YardX1, float(i) / YardBaysX);
				CastleMesh(CastleBannerMesh, i == 3 ? MatCastleBannerRed : MatCastleBannerBlue, FVector(X, S * (YardHalfY - 0.65f), GZ - 0.2f), FVector(1.f, 1.5f, 5.2f), S > 0.f ? -90.f : 90.f, false);
			}
			CastleMesh(CastleBannerMesh, MatCastleBannerRed, FVector(YardX1 - 0.65f, S * YardHalfY * 0.5f, GZ - 0.2f), FVector(1.f, 1.7f, 5.6f), 180.f, false);
			CastleMesh(CastleBannerMesh, MatCastleBannerBlue, FVector(YardX0 + 0.65f, S * YardHalfY * 0.5f, GZ - 0.2f), FVector(1.f, 1.7f, 5.6f), 0.f, false);
		}
	}

	// ----- the yard's floor: two framed lawns (their trees: BuildCastleOutsideScenery), the well, a paved cross -----
	for (const FGardenBed& Bed : YardBeds())
	{
		const float T = 0.42f, Z1 = LowZ + 0.42f;
		CastleBox(MatCastleStoneTrim, Bed.X0, Bed.X1, Bed.Y0, Bed.Y0 + T, LowZ, Z1);
		CastleBox(MatCastleStoneTrim, Bed.X0, Bed.X1, Bed.Y1 - T, Bed.Y1, LowZ, Z1);
		CastleBox(MatCastleStoneTrim, Bed.X0, Bed.X0 + T, Bed.Y0, Bed.Y1, LowZ, Z1);
		CastleBox(MatCastleStoneTrim, Bed.X1 - T, Bed.X1, Bed.Y0, Bed.Y1, LowZ, Z1);
		Generated.Add(CastleBuildLocal::AddGrassSlab(this, Root, GetActorLocation(), Bed.X0 + T, Bed.X1 - T, Bed.Y0 + T, Bed.Y1 - T, LowZ + 0.04f, MatTerrain));
	}
	const FVector2D Well = YardWell();
	{
		const FVector C = GetActorLocation() + FVector(Well, 0.f) * 100.f;
		Generated.Add(CastleBuildLocal::AddPrism(this, Root, C, 280.f, (LowZ - 0.1f) * 100.f, (LowZ + 0.2f) * 100.f, 8, MatCastleStoneTrim, true, UE_PI / 8.f));
		for (int32 i = 0; i < 8; ++i)
		{
			const float A = UE_TWO_PI * i / 8.f;
			const FVector At = GetActorLocation() + FVector(Well.X + FMath::Cos(A) * 1.25f, Well.Y + FMath::Sin(A) * 1.25f, LowZ + 0.65f) * 100.f;
			AddBox(MatCastleStone, At, FVector(36.f, 108.f, 100.f), FQuat(FVector::UpVector, A));
			AddBox(MatCastleStoneTrim, At + FVector(0, 0, 55.f), FVector(46.f, 116.f, 14.f), FQuat(FVector::UpVector, A));
		}
		Generated.Add(CastleBuildLocal::AddPrism(this, Root, C, 112.f, LowZ * 100.f, (LowZ + 0.55f) * 100.f, 8, MatCastleGlass, true, UE_PI / 8.f)); // dark water
		CastleBox(MatCastleWood, Well.X - 0.12f, Well.X + 0.12f, Well.Y - 1.35f, Well.Y - 1.12f, LowZ + 0.2f, LowZ + 3.2f);
		CastleBox(MatCastleWood, Well.X - 0.12f, Well.X + 0.12f, Well.Y + 1.12f, Well.Y + 1.35f, LowZ + 0.2f, LowZ + 3.2f);
		CastleBox(MatCastleWood, Well.X - 0.09f, Well.X + 0.09f, Well.Y - 1.6f, Well.Y + 1.6f, LowZ + 2.3f, LowZ + 2.5f);
		CastleMesh(CastleRoofConeMesh, MatCastleSlateCone, FVector(Well, LowZ + 3.1f), FVector(2.3f, 2.3f, 1.9f), 0.f, false);
		CastleBox(MatCastleIron, Well.X - 0.02f, Well.X + 0.02f, Well.Y - 0.02f, Well.Y + 0.02f, LowZ + 1.5f, LowZ + 2.4f);
		CastleBox(MatCastleWood, Well.X - 0.2f, Well.X + 0.2f, Well.Y - 0.2f, Well.Y + 0.2f, LowZ + 1.2f, LowZ + 1.55f);
	}

	// ----- the roof terrace: battlements to the outside, rails round the stairwells -----
	const float ParIn = OuterOutY - 0.65f, ParOut = OuterOutY + 0.3f;
	CastleBoxPair(MatCastleStone, WardSouthX + 3.f, WallSouthX - 4.f, ParIn, ParOut, GZ, GZ + 0.98f);
	CastleBoxPair(MatCastleStoneTrim, WardSouthX + 2.96f, WallSouthX - 3.96f, ParIn - 0.06f, ParOut + 0.06f, GZ + 0.94f, GZ + 1.05f);
	CastleBox(MatCastleStone, WardSouthX - 0.3f, WardSouthX + 0.65f, -28.f, 28.f, GZ, GZ + 0.98f);
	CastleBox(MatCastleStoneTrim, WardSouthX - 0.36f, WardSouthX + 0.71f, -28.04f, 28.04f, GZ + 0.94f, GZ + 1.05f);
	for (float X = -87.5f; X < -37.f; X += 2.75f)
	{
		for (const float S : { -1.f, 1.f })
		{
			CastleMesh(CastleCrenelMesh, MatCastleStoneTrim, FVector(X, S * (ParIn + ParOut) * 0.5f, GZ + 1.04f), FVector(1.f, 1.15f, 0.92f), 90.f, true);
		}
	}
	for (float Y = 2.75f * 0.5f; Y < 27.f; Y += 2.75f)
	{
		for (const float S : { -1.f, 1.f })
		{
			if (FMath::Abs(Y - 6.4f) > 2.4f) // the gate's towers stand there
			{
				CastleMesh(CastleCrenelMesh, MatCastleStoneTrim, FVector(WardSouthX + 0.17f, S * Y, GZ + 1.04f), FVector(1.f, 1.15f, 0.92f), 0.f, true);
			}
		}
	}
	// Fire bowls at its corners, benches along the parapets.
	for (const float X : { WardSouthX + 7.f, YardX1 + 4.f })
	{
		for (const float S : { -1.f, 1.f })
		{
			const FVector At(X, S * 24.4f, GZ);
			CastleBox(MatCastleStoneTrim, X - 0.65f, X + 0.65f, S * 24.4f - 0.65f, S * 24.4f + 0.65f, GZ, GZ + 0.35f);
			CastleMesh(CastleBrazierMesh, MatCastleIron, At + FVector(0, 0, 0.35f), FVector(1.1f, 1.1f, 1.15f), 0.f, true);
			Flames.Add(At + FVector(0, 0, 1.55f));
		}
	}
	for (const float S : { -1.f, 1.f })
	{
		for (const FVector2D& At : { FVector2D(YardX0 + 3.f, 17.8f), FVector2D(YardX1 - 3.f, 17.8f) })
		{
			CastleBox(MatCastleStoneTrim, At.X - 0.65f, At.X + 0.65f, S * At.Y - 0.65f, S * At.Y + 0.65f, LowZ, LowZ + 0.35f);
			CastleMesh(CastleBrazierMesh, MatCastleIron, FVector(At.X, S * At.Y, LowZ + 0.35f), FVector(1.1f, 1.1f, 1.15f), 0.f, true);
			Flames.Add(FVector(At.X, S * At.Y, LowZ + 1.55f));
		}
		for (const float X : { -89.f, -77.f, -69.f, -48.f })
		{
			const float A = OuterOutY - 1.15f;
			CastleBox(MatCastleStoneTrim, X - 1.2f, X + 1.2f, FMath::Min(S * A, S * (A - 0.6f)), FMath::Max(S * A, S * (A - 0.6f)), GZ + 0.38f, GZ + 0.48f);
			CastleBox(MatCastleStone, X - 0.95f, X + 0.95f, FMath::Min(S * (A - 0.1f), S * (A - 0.5f)), FMath::Max(S * (A - 0.1f), S * (A - 0.5f)), GZ, GZ + 0.38f);
		}
	}
	if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UStaticMesh* const Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		UStaticMesh* const Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInstanceDynamic* const Fire = UMaterialInstanceDynamic::Create(Emissive, this);
		Fire->SetVectorParameterValue(TEXT("Color"), FLinearColor(9.5f, 4.f, 0.55f, 1.f));
		for (const FVector& At : Flames)
		{
			CastleMesh(Ball, Fire, At - FVector(0, 0, 0.07f), FVector(0.62f, 0.62f, 0.22f), 0.f, false);
			CastleMesh(Cone, Fire, At + FVector(0, 0, 0.23f), FVector(0.34f, 0.34f, 0.68f), 0.f, false);
		}
	}
	for (const FStairHole& H : StairHoles())
	{
		// Every flight climbs along +X and comes out at X1: the hole's inner side and its low end get a rail, which goes on
		// down over the edge of the floor (its green stones showed there, and flickered through the stairs' cheek), 3 cm proud.
		const float Z = H.bTop ? GZ : MidZ;
		UMaterialInterface* const Trim = H.bTop ? MatCastleStoneTrim.Get() : Shade(MatCastleStoneTrim);
		const float InnerA = FMath::Min(FMath::Abs(H.Y0), FMath::Abs(H.Y1));
		const float S = H.Y0 < 0.f ? -1.f : 1.f;
		const float Proud = 0.03f, Under = (H.bTop ? UnderTopZ - 0.2f : MidZ - SlabM - 0.15f) - 0.02f;
		auto Along = [&](float A0, float A1, float Z1) { CastleBox(Trim, H.X0 - 0.3f, H.X1 + 0.02f, FMath::Min(S * A0, S * A1), FMath::Max(S * A0, S * A1), Under, Z1); };
		Along(InnerA - 0.28f, InnerA + Proud, Z + 0.95f);
		CastleBox(Trim, H.X0 - 0.3f, H.X0 + Proud, H.Y0, H.Y1, Under, Z + 0.95f);
		if (H.X1 < KeepFrontX) // (beside the courtyard the curtain wall and its skirting stand there)
		{
			Along(OuterInY - Proud, OuterInY + 0.05f, Z + 0.02f);
		}
	}

	// What throws shadows in the yard (drawn on its own ground, 13 m under the roofs; PaintShadows): the wings round it.
	const float Tall = GZ - LowZ + 0.9f;
	YardShadowCasters.Add(FShadowCaster::MakeBox(FVector2D(MidX, YardHalfY + 5.3f), FVector2D(RimX + 11.f, 5.3f), 0.f, Tall, 0.62f));
	YardShadowCasters.Add(FShadowCaster::MakeBox(FVector2D(MidX, -YardHalfY - 5.3f), FVector2D(RimX + 11.f, 5.3f), 0.f, Tall, 0.62f));
	YardShadowCasters.Add(FShadowCaster::MakeBox(FVector2D(YardX1 + 5.8f, 0.f), FVector2D(5.8f, YardHalfY + 10.f), 0.f, Tall, 0.62f));
	YardShadowCasters.Add(FShadowCaster::MakeBox(FVector2D(YardX0 - 5.5f, 0.f), FVector2D(5.5f, YardHalfY + 10.f), 0.f, Tall, 0.62f));
	YardShadowCasters.Add(FShadowCaster::MakeTrunk(Well, 1.6f, 3.6f, 0.5f));
}

// ------------------------------------------------------------------ inside: knights' hall, galleries, cellar

void ALakeWorld::BuildCastleLowerRooms()
{
	using namespace CastleLowerLocal;
	UMaterialInterface* const Stone = Shade(MatCastleStone);
	UMaterialInterface* const Trim = Shade(MatCastleStoneTrim);
	UMaterialInterface* const Dark = Shade(MatCastleStoneDark);
	UMaterialInterface* const Wood = Shade(MatCastleWood);
	UMaterialInterface* const Iron = Shade(MatCastleIron);
	UMaterialInterface* const Red = Shade(MatCastleBannerRed);
	UMaterialInterface* const Blue = Shade(MatCastleBannerBlue);
	UMaterialInterface* const Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* const Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UMaterialInstanceDynamic* Flame = nullptr;
	if (Emissive)
	{
		Flame = UMaterialInstanceDynamic::Create(Emissive, this);
		Flame->SetVectorParameterValue(TEXT("Color"), FLinearColor(8.5f, 3.4f, 0.5f, 1.f));
	}
	auto Lamp = [&](const FVector& AtM, float Candelas, float RadiusM)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		Light->SetupAttachment(Root);
		Light->SetWorldLocation(GetActorLocation() + AtM * 100.f);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Candelas);
		Light->SetAttenuationRadius(RadiusM * 100.f);
		Light->SetLightColor(FLinearColor(1.f, 0.74f, 0.42f));
		Light->SetCastShadows(false);
		Light->SetLightingChannels(false, true, false); // the rooms only, not the castle above
		Light->RegisterComponent();
		Generated.Add(Light);
	};
	// A torch on a wall; Dir = away from the wall.
	auto Torch = [&](float X, float Y, float Z, const FVector2D& Dir)
	{
		const FVector2D At(X + Dir.X * 0.3f, Y + Dir.Y * 0.3f);
		CastleBox(Iron, At.X - 0.09f, At.X + 0.09f, At.Y - 0.09f, At.Y + 0.09f, Z - 0.45f, Z);
		if (Flame)
		{
			CastleMesh(Cone, Flame, FVector(At, Z + 0.24f), FVector(0.2f, 0.2f, 0.5f), 0.f, false);
		}
	};
	auto Column = [&](float X, float Y, float Floor, float Height, float Thick)
	{
		CastleMesh(CastleColumnMesh, Trim, FVector(X, Y, Floor), FVector(Thick, Thick, Height), 0.f, true);
	};
	const float MidTop = UnderTopZ - 0.2f, LowTop = MidZ - SlabM - 0.15f; // the ceilings

	// ----- knights' hall: two rows of columns, oak beams, the great hearth at its North end, tables, banners -----
	for (const float X : { -35.f, -26.f, -17.f })
	{
		CastleBox(Wood, X - 0.22f, X + 0.22f, -OuterInY, OuterInY, MidTop - 0.45f, MidTop);
		for (const float Y : { -18.f, -9.2f, 9.2f, 18.f })
		{
			Column(X, Y, MidZ, MidTop - MidZ - 0.4f, 1.15f);
		}
	}
	const float HX = MidCoreX;
	CastleBoxPair(Trim, HX - 1.5f, HX, 1.7f, 2.6f, MidZ, MidZ + 2.6f);
	CastleBox(Trim, HX - 1.7f, HX, -2.8f, 2.8f, MidZ + 2.6f, MidZ + 3.2f);
	CastleBox(Stone, HX - 1.2f, HX, -2.2f, 2.2f, MidZ + 3.2f, MidTop);
	CastleBox(Dark, HX - 0.15f, HX + 0.1f, -1.7f, 1.7f, MidZ, MidZ + 2.6f);
	CastleBox(Dark, HX - 1.9f, HX, -2.4f, 2.4f, MidZ, MidZ + 0.14f);
	for (const float Y : { -0.5f, 0.05f, 0.55f })
	{
		CastleBox(Wood, HX - 1.f, HX - 0.4f, Y - 0.14f, Y + 0.14f, MidZ + 0.14f, MidZ + 0.38f);
		if (Flame)
		{
			CastleMesh(Cone, Flame, FVector(HX - 0.7f, Y, MidZ + 0.75f), FVector(0.4f, 0.4f, Y == 0.05f ? 1.25f : 0.8f), 0.f, false);
		}
	}
	auto Table = [&](float X0, float X1, float Y0, float Y1)
	{
		CastleBox(Wood, X0, X1, Y0, Y1, MidZ + 0.8f, MidZ + 0.92f);
		const bool bAlongX = X1 - X0 > Y1 - Y0;
		for (const float T : { 0.08f, 0.5f, 0.92f })
		{
			const float LX = bAlongX ? FMath::Lerp(X0, X1, T) : (X0 + X1) * 0.5f, LY = bAlongX ? (Y0 + Y1) * 0.5f : FMath::Lerp(Y0, Y1, T);
			CastleBox(Wood, LX - (bAlongX ? 0.12f : 0.4f), LX + (bAlongX ? 0.12f : 0.4f), LY - (bAlongX ? 0.4f : 0.12f), LY + (bAlongX ? 0.4f : 0.12f), MidZ, MidZ + 0.8f);
		}
	};
	Table(-13.6f, -12.5f, -4.4f, 4.4f);
	CastleBox(Wood, -11.6f, -10.7f, -0.5f, 0.5f, MidZ, MidZ + 0.55f);
	CastleBox(Red, -10.8f, -10.6f, -0.6f, 0.6f, MidZ, MidZ + 2.f); // the high seat's back
	for (const float S : { -1.f, 1.f })
	{
		Table(-27.5f, -16.5f, FMath::Min(S * 5.7f, S * 6.8f), FMath::Max(S * 5.7f, S * 6.8f));
		for (const float B : { 5.f, 7.5f })
		{
			CastleBox(Wood, -27.f, -17.f, S * B - 0.18f, S * B + 0.18f, MidZ + 0.36f, MidZ + 0.46f);
			CastleBox(Wood, -26.5f, -26.2f, S * B - 0.15f, S * B + 0.15f, MidZ, MidZ + 0.36f);
			CastleBox(Wood, -17.8f, -17.5f, S * B - 0.15f, S * B + 0.15f, MidZ, MidZ + 0.36f);
		}
		CastleMesh(CastleBannerMesh, S > 0.f ? Blue : Red, FVector(HX - 0.12f, S * 5.5f, MidTop - 0.5f), FVector(1.f, 1.9f, 4.2f), 180.f, false);
		CastleMesh(CastleBannerMesh, S > 0.f ? Red : Blue, FVector(HX - 0.12f, S * 13.f, MidTop - 0.5f), FVector(1.f, 1.9f, 4.2f), 180.f, false);
		CastleMesh(CastleBannerMesh, Red, FVector(PartX1 + 0.1f, S * 5.2f, MidTop - 0.4f), FVector(1.f, 1.5f, 4.f), 0.f, false);
		CastleMesh(CastleBannerMesh, Blue, FVector(PartX1 + 0.1f, S * 15.6f, MidTop - 0.4f), FVector(1.f, 1.7f, 4.f), 0.f, false);
		Torch(HX, S * 9.2f, MidZ + 2.3f, FVector2D(-1.f, 0.f));
		Torch(HX, S * 16.f, MidZ + 2.3f, FVector2D(-1.f, 0.f));

		// ----- the galleries beside the rock: half-columns, beams, torches -----
		for (const float X : { -2.f, 4.5f, 11.f, 17.5f })
		{
			CastleBox(Trim, X - 0.4f, X + 0.4f, FMath::Min(S * MidCoreHalfY, S * (MidCoreHalfY + 0.35f)), FMath::Max(S * MidCoreHalfY, S * (MidCoreHalfY + 0.35f)), MidZ, MidTop);
			CastleBox(Wood, X - 0.2f, X + 0.2f, S > 0.f ? MidCoreHalfY : -25.8f, S > 0.f ? 25.8f : -MidCoreHalfY, MidTop - 0.4f, MidTop);
			Torch(X, S * (MidCoreHalfY + 0.35f), MidZ + 2.3f, FVector2D(0.f, S));
		}
		CastleMesh(CastleBannerMesh, S > 0.f ? Red : Blue, FVector(MidNorthX - 0.1f, S * 21.f, MidTop - 0.4f), FVector(1.f, 2.2f, 4.4f), 180.f, false);

		// ----- the ward's wings: beams from the arcade to the outer wall, torches between the windows -----
		for (const float Floor : { MidZ, LowZ })
		{
			const float Top = Floor == MidZ ? MidTop : LowTop;
			for (int32 i = 1; i < YardBaysX; ++i)
			{
				const float X = FMath::Lerp(YardX0, YardX1, float(i) / YardBaysX);
				CastleBox(Wood, X - 0.17f, X + 0.17f, S > 0.f ? YardHalfY : -25.5f, S > 0.f ? 25.5f : -YardHalfY, Top - 0.35f, Top);
			}
			Torch(PartX0, S * 5.4f, Floor + 2.4f, FVector2D(-1.f, 0.f));
			Torch(PartX1, S * 7.8f, Floor + 2.4f, FVector2D(1.f, 0.f));
			Torch(PartX1, S * 16.f, Floor + 2.4f, FVector2D(1.f, 0.f));
			Torch(WardInX, S * 5.f, Floor + 2.4f, FVector2D(1.f, 0.f));
			Torch(WardInX, S * 16.8f, Floor + 2.4f, FVector2D(1.f, 0.f));
		}
	}
	for (const float Floor : { MidZ, LowZ })
	{
		const float Top = Floor == MidZ ? MidTop : LowTop;
		for (int32 i = 1; i < YardBaysY; ++i)
		{
			const float Y = FMath::Lerp(-YardHalfY, YardHalfY, float(i) / YardBaysY);
			CastleBox(Wood, YardX1, PartX0, Y - 0.17f, Y + 0.17f, Top - 0.35f, Top);
			CastleBox(Wood, WardInX, YardX0, Y - 0.17f, Y + 0.17f, Top - 0.35f, Top);
		}
	}

	// ----- the cellar: stout columns with arches between them, barrels, crates -----
	for (const float Y : { -16.5f, -5.6f, 5.6f, 16.5f })
	{
		for (const float X : { -35.2f, -27.f })
		{
			Column(X, Y, LowZ, 3.6f, 1.6f);
			CastleBox(Trim, X - 0.65f, X + 0.65f, Y - 0.65f, Y + 0.65f, LowZ + 3.5f, LowZ + 3.8f);
		}
		CastleMesh(CastleArchMesh, Stone, FVector(-31.1f, Y, LowZ + 3.7f), FVector(0.9f, 8.2f, LowTop - LowZ - 3.7f), 90.f, false);
		CastleMesh(CastleArchMesh, Stone, FVector(-23.4f, Y, LowZ + 3.7f), FVector(0.9f, 7.2f, LowTop - LowZ - 3.7f), 90.f, false);
		CastleMesh(CastleArchMesh, Stone, FVector(-38.4f, Y, LowZ + 3.7f), FVector(0.9f, 6.4f, LowTop - LowZ - 3.7f), 90.f, false);
	}
	auto Barrel = [&](float X, float Y, float Z, bool bLying)
	{
		const FVector C = GetActorLocation() + FVector(X, Y, Z) * 100.f;
		const FVector Half = bLying ? FVector(0.f, 65.f, 0.f) : FVector(0.f, 0.f, 62.f);
		AddCylinder(Wood, C - Half, C + Half, 46.f);
		for (const float T : { -0.6f, 0.6f })
		{
			AddCylinder(Iron, C + Half * T - Half * 0.07f, C + Half * T + Half * 0.07f, 48.f);
		}
	};
	for (const float S : { -1.f, 1.f })
	{
		for (int32 i = 0; i < 4; ++i)
		{
			Barrel(LowCoreX - 0.8f, S * (8.2f + i * 1.5f), LowZ + 0.5f, true);
		}
		for (int32 i = 0; i < 3; ++i)
		{
			Barrel(LowCoreX - 0.8f, S * (8.95f + i * 1.5f), LowZ + 1.32f, true);
		}
		Barrel(LowCoreX - 1.f, S * 18.6f, LowZ + 0.62f, false);
		Barrel(LowCoreX - 2.2f, S * 19.3f, LowZ + 0.62f, false);
		CastleBox(Wood, -40.9f, -39.8f, S * 25.8f - 0.6f, S * 25.8f + 0.6f, LowZ, LowZ + 1.f);
		CastleBox(Wood, -39.6f, -38.4f, S * 26.6f - 0.6f, S * 26.6f + 0.6f, LowZ, LowZ + 1.2f);
		CastleBox(Wood, -40.7f, -39.9f, S * 25.8f - 0.45f, S * 25.8f + 0.45f, LowZ + 1.f, LowZ + 1.8f);
		Torch(LowCoreX, S * 4.f, LowZ + 2.4f, FVector2D(-1.f, 0.f));
		Torch(LowCoreX, S * 21.f, LowZ + 2.4f, FVector2D(-1.f, 0.f));
	}
	CastleMesh(CastleBannerMesh, Red, FVector(LowCoreX - 0.1f, 0.f, LowTop - 0.4f), FVector(1.f, 2.2f, 4.f), 180.f, false);

	Lamp(FVector(HX - 3.f, 0.f, MidZ + 2.4f), 60.f, 17.f);
	Lamp(FVector(-31.f, 0.f, MidZ + 4.f), 44.f, 17.f);
	Lamp(FVector(-30.f, 0.f, LowZ + 4.f), 52.f, 19.f);
	Lamp(FVector(WardInX + 4.f, 0.f, LowZ + 4.f), 40.f, 15.f);
}
