// The two-storey classic red-brick lakehouse behind the yard (days 1-2), and its giant-destroyed ruins (day 3+).
// Built procedurally into its own ISM/PMC/light set (HouseComponents / HouseBatches) so ALakeWorld::SetHouseRuined
// can swap intact <-> ruins between days (and on save loads) without rebuilding the rest of the map.

#include "World/LakeWorld.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"

namespace
{
#ifndef ANDROIDGAME2_LAKE_METRES
#define ANDROIDGAME2_LAKE_METRES // both World/*.cpp define it; unity builds may put them in one file
	constexpr float M = 100.f;
#endif

	/** An opening in a wall, in house-local metres (along-wall range A0..A1, height Z0..Z1). */
	struct FOpening
	{
		float A0, A1, Z0, Z1;
		bool bWindow = true;
		bool bShutters = false;
		bool bFlowerBox = false;
		bool bOutsidePositive = false; // true if exterior is on the +Fixed side (+Y back / +X east)
	};

	/** Accumulates flat-shaded triangles into a single UProceduralMeshComponent (one per material). */
	struct FHouseMeshBuilder
	{
		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> T;

		void AddTri(const FVector& A, const FVector& B, const FVector& C, const FVector& OutN)
		{
			const FVector UnitN = OutN.GetSafeNormal();
			const int32 Base = V.Num();
			// Unreal front-face winding has Cross(B-A, C-A) pointing opposite to the outward normal.
			if (FVector::DotProduct(FVector::CrossProduct(B - A, C - A), UnitN) > 0.f)
			{
				V.Append({ A, C, B });
			}
			else
			{
				V.Append({ A, B, C });
			}
			N.Append({ UnitN, UnitN, UnitN });
			UV.Append({ FVector2D(0.f, 0.f), FVector2D(1.f, 0.f), FVector2D(0.5f, 1.f) });
			T.Append({ Base, Base + 1, Base + 2 });
		}

		void AddQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& OutN)
		{
			AddTri(A, B, C, OutN);
			AddTri(A, C, D, OutN);
		}

		/** Closed triangular prism extruded from triangle (A, B, C) along Extrude. */
		void AddTriPrism(const FVector& A, const FVector& B, const FVector& C, const FVector& Extrude)
		{
			const FVector A2 = A + Extrude;
			const FVector B2 = B + Extrude;
			const FVector C2 = C + Extrude;
			FVector CapN = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
			if (FVector::DotProduct(CapN, Extrude) > 0.f)
			{
				CapN = -CapN;
			}
			AddTri(A, B, C, CapN);
			AddTri(A2, B2, C2, -CapN);

			const FVector Centroid = (A + B + C) / 3.f;
			auto Side = [&](const FVector& P0, const FVector& P1, const FVector& Q0, const FVector& Q1)
			{
				FVector SN = FVector::CrossProduct(P1 - P0, Extrude).GetSafeNormal();
				if (FVector::DotProduct(SN, (P0 + P1) * 0.5f - Centroid) < 0.f)
				{
					SN = -SN;
				}
				AddQuad(P0, P1, Q1, Q0, SN);
			};
			Side(A, B, A2, B2);
			Side(B, C, B2, C2);
			Side(C, A, C2, A2);
		}

		UProceduralMeshComponent* Build(AActor* Owner, USceneComponent* Root, UMaterialInterface* Mat, bool bCollide) const
		{
			if (V.Num() == 0)
			{
				return nullptr;
			}
			UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
			PMC->SetupAttachment(Root);
			PMC->bUseAsyncCooking = false;
			PMC->SetMobility(EComponentMobility::Static);
			if (bCollide)
			{
				PMC->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			}
			else
			{
				PMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			PMC->CreateMeshSection(0, V, T, N, UV, TArray<FColor>(), TArray<FProcMeshTangent>(), bCollide);
			if (Mat)
			{
				PMC->SetMaterial(0, Mat);
			}
			PMC->RegisterComponent();
			return PMC;
		}
	};
}

void ALakeWorld::ClearHouse()
{
	for (UActorComponent* Comp : HouseComponents)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	HouseComponents.Reset();
	HouseBatches.Reset();
	bHouseBuilt = false;
}

UInstancedStaticMeshComponent* ALakeWorld::GetHouseBatch(UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollide)
{
	const FString Key = FString::Printf(TEXT("%s|%s|%d"), *GetNameSafe(Mesh), *GetNameSafe(Material), bCollide ? 1 : 0);
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = HouseBatches.Find(Key))
	{
		return *Found;
	}
	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Comp->SetupAttachment(Root);
	Comp->SetStaticMesh(Mesh);
	if (Material)
	{
		Comp->SetMaterial(0, Material);
	}
	Comp->SetMobility(EComponentMobility::Static);
	if (bCollide)
	{
		Comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
	else
	{
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Comp->RegisterComponent();
	HouseComponents.Add(Comp);
	HouseBatches.Add(Key, Comp);
	return Comp;
}

void ALakeWorld::AddHouseBox(UMaterialInterface* Material, const FVector& Center, const FVector& Size, const FQuat& Rotation)
{
	if (!CubeMesh)
	{
		return;
	}
	GetHouseBatch(CubeMesh, Material)->AddInstance(FTransform(Rotation, Center, Size / 100.f), true);
}

void ALakeWorld::AddHouseCylinder(UMaterialInterface* Material, const FVector& A, const FVector& B, float Radius)
{
	if (!CylinderMesh)
	{
		return;
	}
	const FVector Axis = B - A;
	const float Length = Axis.Size();
	const FQuat Rot = FQuat::FindBetweenNormals(FVector::UpVector, Axis / FMath::Max(Length, 1.f));
	GetHouseBatch(CylinderMesh, Material)->AddInstance(FTransform(Rot, (A + B) * 0.5f, FVector(Radius * 2.f / 100.f, Radius * 2.f / 100.f, Length / 100.f)), true);
}

void ALakeWorld::SetHouseRuined(bool bRuined)
{
	if (Terrain.bArena || Terrain.bPlainArena || Terrain.bCastle || Terrain.bRuins || Terrain.bGrandCastle || Terrain.bBigCastle || Terrain.bLabyrinth)
	{
		return;
	}
	if (bHouseBuilt && bHouseRuined == bRuined)
	{
		return;
	}
	bHouseRuined = bRuined;
	if (!bBuilt)
	{
		return;
	}
	BuildHouse();
	// Refresh drawn ground shadows so the ruined house casts a low broken shadow instead of the intact roof's.
	ShadowTextures.Reset();
	if (CurrentStage != INDEX_NONE)
	{
		const int32 Stage = CurrentStage;
		CurrentStage = INDEX_NONE;
		SetSunStage(Stage);
	}
}

void ALakeWorld::BuildHouse()
{
	ClearHouse();
	if (bHouseRuined)
	{
		BuildHouseRuins();
	}
	else
	{
		BuildHouseIntact();
	}
	bHouseBuilt = true;
}

void ALakeWorld::BuildHouseIntact()
{
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();
	const FVector2D HouseL = FLakeTerrain::HouseLocal();
	const float W = FLakeTerrain::HouseWidth;   // 10.0 m
	const float D = FLakeTerrain::HouseDepth;   // 8.0 m
	const float HalfW = W * 0.5f;               // 5.0 m
	const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(Yard.YawDegrees()));

	// Fallbacks so headless tests without full castle/lake content still build cleanly.
	UMaterialInterface* StoneDark = MatCastleStoneDark ? MatCastleStoneDark.Get() : MatConcrete.Get();
	UMaterialInterface* StoneTrim = MatCastleStoneTrim ? MatCastleStoneTrim.Get() : MatConcrete.Get();
	UMaterialInterface* SlateRoof = MatCastleSlateRoof ? MatCastleSlateRoof.Get() : MatRoof.Get();
	UMaterialInterface* DarkWood = MatCastleWood ? MatCastleWood.Get() : MatWood.Get();
	UMaterialInterface* WindowGlass = MatCastleGlass ? MatCastleGlass.Get() : MatGlass.Get();
	UMaterialInterface* Iron = MatCastleIron ? MatCastleIron.Get() : MatMetal.Get();
	UMaterialInterface* Brass = MatCastleGold ? MatCastleGold.Get() : MatMetal.Get();
	UMaterialInterface* FabricRed = MatCastleBannerRed ? MatCastleBannerRed.Get() : MatBrick.Get();
	UMaterialInterface* Foliage = MatLeaves ? MatLeaves.Get() : MatGrass.Get();
	UMaterialInterface* Blossom = MatHydrangea ? MatHydrangea.Get() : MatWhitePaint.Get();

	// Sit the house on the highest ground under its footprint (including the front porch); the stone plinth hides the rest.
	float BaseZ = -1000.f;
	for (float X : { -HalfW, 0.f, HalfW })
	{
		for (float Y : { -2.2f, 0.f, D * 0.5f, D })
		{
			const FVector2D P = Yard.ToWorld(HouseL.X + X, HouseL.Y + Y);
			BaseZ = FMath::Max(BaseZ, Terrain.Height(P.X, P.Y));
		}
	}

	auto ToWorld = [&](float LX, float LY, float LZ) -> FVector
	{
		const FVector2D C = Yard.ToWorld(HouseL.X + LX, HouseL.Y + LY);
		return GetActorLocation() + FVector(C.X * M, C.Y * M, (BaseZ + LZ) * M);
	};

	auto Box = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1)
	{
		if (X1 - X0 < 0.008f || Y1 - Y0 < 0.008f || Z1 - Z0 < 0.008f)
		{
			return;
		}
		const FVector Center = ToWorld((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f);
		AddHouseBox(Mat, Center, FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * M, Yaw);
	};
	auto RotBox = [&](UMaterialInterface* Mat, const FVector& LocalCenter, const FVector& SizeM, const FQuat& LocalRot)
	{
		const FVector Center = ToWorld(LocalCenter.X, LocalCenter.Y, LocalCenter.Z);
		AddHouseBox(Mat, Center, SizeM * M, Yaw * LocalRot);
	};
	auto Cyl = [&](UMaterialInterface* Mat, const FVector& A, const FVector& B, float RadiusM)
	{
		AddHouseCylinder(Mat, ToWorld(A.X, A.Y, A.Z), ToWorld(B.X, B.Y, B.Z), RadiusM * M);
	};

	FHouseMeshBuilder BrickGables;
	FHouseMeshBuilder WhiteGables;

	// Wall running along X (front/back) or along Y (sides), with detailed openings, casings, lintels, shutters, flower boxes.
	auto Wall = [&](bool bAlongX, float Fixed0, float Fixed1, float A0, float A1, float Z0, float Z1, TArray<FOpening> Openings)
	{
		auto Piece = [&](UMaterialInterface* Mat, float PA0, float PA1, float PF0, float PF1, float PZ0, float PZ1)
		{
			if (bAlongX)
			{
				Box(Mat, PA0, PA1, PF0, PF1, PZ0, PZ1);
			}
			else
			{
				Box(Mat, PF0, PF1, PA0, PA1, PZ0, PZ1);
			}
		};
		Openings.Sort([](const FOpening& L, const FOpening& R) { return L.A0 < R.A0; });
		float Cursor = A0;
		const float Mid = (Fixed0 + Fixed1) * 0.5f;
		for (const FOpening& O : Openings)
		{
			Piece(MatBrick, Cursor, O.A0, Fixed0, Fixed1, Z0, Z1);
			Piece(MatBrick, O.A0, O.A1, Fixed0, Fixed1, Z0, O.Z0);
			Piece(MatBrick, O.A0, O.A1, Fixed0, Fixed1, O.Z1, Z1);
			const float OutSign = O.bOutsidePositive ? 1.f : -1.f;
			const float ExtFace = O.bOutsidePositive ? Fixed1 : Fixed0;
			const float IntFace = O.bOutsidePositive ? Fixed0 : Fixed1;

			if (O.bWindow)
			{
				const float WLen = O.A1 - O.A0;
				const float WHgt = O.Z1 - O.Z0;
				const float CA = (O.A0 + O.A1) * 0.5f;
				const float FrameT = 0.055f;

				// Recessed reflective glazing.
				Piece(WindowGlass, O.A0 + 0.03f, O.A1 - 0.03f, Mid - 0.018f, Mid + 0.018f, O.Z0 + 0.03f, O.Z1 - 0.03f);

				// Crisp white perimeter casing + 6-pane sash muntins.
				const float F0W = Mid - 0.055f, F1W = Mid + 0.055f;
				Piece(MatWhitePaint, O.A0, O.A0 + FrameT, F0W, F1W, O.Z0, O.Z1);
				Piece(MatWhitePaint, O.A1 - FrameT, O.A1, F0W, F1W, O.Z0, O.Z1);
				Piece(MatWhitePaint, O.A0, O.A1, F0W, F1W, O.Z0, O.Z0 + FrameT);
				Piece(MatWhitePaint, O.A0, O.A1, F0W, F1W, O.Z1 - FrameT, O.Z1);
				// Center vertical mullion & two horizontal muntin bars (classic 6-pane Georgian sash).
				Piece(MatWhitePaint, CA - 0.022f, CA + 0.022f, Mid - 0.04f, Mid + 0.04f, O.Z0 + FrameT, O.Z1 - FrameT);
				const float Bar1 = O.Z0 + WHgt * 0.36f;
				const float Bar2 = O.Z0 + WHgt * 0.68f;
				Piece(MatWhitePaint, O.A0 + FrameT, O.A1 - FrameT, Mid - 0.04f, Mid + 0.04f, Bar1 - 0.02f, Bar1 + 0.02f);
				Piece(MatWhitePaint, O.A0 + FrameT, O.A1 - FrameT, Mid - 0.04f, Mid + 0.04f, Bar2 - 0.02f, Bar2 + 0.02f);

				// Carved limestone sill projecting outside, plus two small corbel brackets underneath.
				const float SillOut0 = FMath::Min(ExtFace, ExtFace + OutSign * 0.11f);
				const float SillOut1 = FMath::Max(ExtFace, ExtFace + OutSign * 0.11f);
				const float SillIn0 = FMath::Min(IntFace, IntFace - OutSign * 0.03f);
				const float SillIn1 = FMath::Max(IntFace, IntFace - OutSign * 0.03f);
				Piece(StoneTrim, O.A0 - 0.09f, O.A1 + 0.09f, FMath::Min(SillOut0, SillIn0), FMath::Max(SillOut1, SillIn1), O.Z0 - 0.09f, O.Z0);
				for (float CorbA : { O.A0 + 0.06f, O.A1 - 0.16f })
				{
					Piece(StoneTrim, CorbA, CorbA + 0.10f, SillOut0, SillOut1, O.Z0 - 0.18f, O.Z0 - 0.09f);
				}

				// Limestone lintel header + raised central keystone above the window.
				const float LintOut0 = FMath::Min(ExtFace - OutSign * 0.02f, ExtFace + OutSign * 0.07f);
				const float LintOut1 = FMath::Max(ExtFace - OutSign * 0.02f, ExtFace + OutSign * 0.07f);
				Piece(StoneTrim, O.A0 - 0.09f, O.A1 + 0.09f, LintOut0, LintOut1, O.Z1, O.Z1 + 0.16f);
				const float KeyOut0 = FMath::Min(ExtFace, ExtFace + OutSign * 0.10f);
				const float KeyOut1 = FMath::Max(ExtFace, ExtFace + OutSign * 0.10f);
				Piece(StoneTrim, CA - 0.11f, CA + 0.11f, KeyOut0, KeyOut1, O.Z1 - 0.02f, O.Z1 + 0.22f);

				// Dark timber louvered shutters flanking the exterior of the window.
				if (O.bShutters)
				{
					const float ShutW = FMath::Clamp(WLen * 0.30f, 0.30f, 0.42f);
					const float ShF0 = FMath::Min(ExtFace + OutSign * 0.01f, ExtFace + OutSign * 0.055f);
					const float ShF1 = FMath::Max(ExtFace + OutSign * 0.01f, ExtFace + OutSign * 0.055f);
					Piece(DarkWood, O.A0 - ShutW - 0.03f, O.A0 - 0.03f, ShF0, ShF1, O.Z0 + 0.02f, O.Z1 - 0.02f);
					Piece(DarkWood, O.A1 + 0.03f, O.A1 + ShutW + 0.03f, ShF0, ShF1, O.Z0 + 0.02f, O.Z1 - 0.02f);
					// Iron shutter hinges.
					for (float HZ : { O.Z0 + 0.22f, O.Z1 - 0.28f })
					{
						Piece(Iron, O.A0 - 0.14f, O.A0 - 0.02f, ShF0, ShF1, HZ, HZ + 0.05f);
						Piece(Iron, O.A1 + 0.02f, O.A1 + 0.14f, ShF0, ShF1, HZ, HZ + 0.05f);
					}
				}

				// Timber planter box with foliage & white hydrangeas below the sill.
				if (O.bFlowerBox)
				{
					const float BoxF0 = FMath::Min(ExtFace + OutSign * 0.02f, ExtFace + OutSign * 0.26f);
					const float BoxF1 = FMath::Max(ExtFace + OutSign * 0.02f, ExtFace + OutSign * 0.26f);
					Piece(DarkWood, O.A0 + 0.04f, O.A1 - 0.04f, BoxF0, BoxF1, O.Z0 - 0.28f, O.Z0 - 0.09f);
					const float FolF0 = FMath::Min(ExtFace + OutSign * 0.04f, ExtFace + OutSign * 0.25f);
					const float FolF1 = FMath::Max(ExtFace + OutSign * 0.04f, ExtFace + OutSign * 0.25f);
					Piece(Foliage, O.A0 + 0.08f, O.A1 - 0.08f, FolF0, FolF1, O.Z0 - 0.10f, O.Z0 + 0.04f);
					for (int32 b = 0; b < 4; ++b)
					{
						const float BA = FMath::Lerp(O.A0 + 0.18f, O.A1 - 0.18f, b / 3.f);
						Piece(Blossom, BA - 0.09f, BA + 0.09f, FolF0, FolF1, O.Z0 - 0.01f, O.Z0 + 0.11f);
					}
				}
			}
			Cursor = O.A1;
		}
		Piece(MatBrick, Cursor, A1, Fixed0, Fixed1, Z0, Z1);
	};

	const float T = 0.32f;     // exterior brick wall thickness
	const float F0 = 0.46f;    // ground floor level
	const float F1 = 3.56f;    // upper floor level
	const float Top = 6.66f;   // top of 2nd-floor walls (eaves)
	const float Sill0 = F0 + 0.88f, Head0 = F0 + 2.28f;
	const float Sill1 = F1 + 0.88f, Head1 = F1 + 2.24f;

	// =========================================================================
	// 1. FOUNDATION PLINTH & LIMESTONE WATER-TABLE COPING
	// =========================================================================
	Box(StoneDark, -HalfW - 0.10f, HalfW + 0.10f, -0.10f, D + 0.10f, -1.60f, F0 - 0.06f);
	// Molded limestone water-table ledge capping the stone base all around the house.
	Box(StoneTrim, -HalfW - 0.15f, -2.25f, -0.15f, 0.02f, F0 - 0.10f, F0);
	Box(StoneTrim, 2.25f, HalfW + 0.15f, -0.15f, 0.02f, F0 - 0.10f, F0);
	Box(StoneTrim, -HalfW - 0.15f, HalfW + 0.15f, D - 0.02f, D + 0.15f, F0 - 0.10f, F0);
	Box(StoneTrim, -HalfW - 0.15f, -HalfW + 0.02f, -0.15f, D + 0.15f, F0 - 0.10f, F0);
	Box(StoneTrim, HalfW - 0.02f, HalfW + 0.15f, -0.15f, D + 0.15f, F0 - 0.10f, F0);

	// Ground floor timber planks.
	Box(MatWood, -HalfW + T, HalfW - T, T, D - T, F0 - 0.06f, F0);

	// =========================================================================
	// 2. EXTERIOR BRICK WALLS (TWO FULL STOREYS)
	// =========================================================================
	// Front wall (Y = 0..T, faces the lake, exterior is -Y -> bOutsidePositive = false).
	Wall(true, 0.f, T, -HalfW, HalfW, F0, F1, {
		{ -4.12f, -2.82f, Sill0, Head0, true, true, true, false },
		{ -0.68f,  0.68f, F0, F0 + 2.38f, false, false, false, false },
		{  2.82f,  4.12f, Sill0, Head0, true, true, true, false } });
	Wall(true, 0.f, T, -HalfW, HalfW, F1, Top, {
		{ -4.12f, -2.82f, Sill1, Head1, true, true, false, false },
		{ -0.72f,  0.72f, F1, F1 + 2.34f, false, false, false, false },
		{  2.82f,  4.12f, Sill1, Head1, true, true, false, false } });

	// Back wall (Y = D-T..D, exterior is +Y -> bOutsidePositive = true).
	Wall(true, D - T, D, -HalfW, HalfW, F0, F1, {
		{ -4.00f, -2.70f, Sill0, Head0, true, true, false, true },
		{ -0.65f,  0.65f, Sill0, Head0, true, false, false, true } });
	Wall(true, D - T, D, -HalfW, HalfW, F1, Top, {
		{ -4.00f, -2.70f, Sill1, Head1, true, true, false, true },
		{ -0.65f,  0.65f, Sill1, Head1, true, false, false, true },
		{  2.70f,  4.00f, Sill1, Head1, true, true, false, true } });

	// West side wall (X = -HalfW..-HalfW+T, exterior is -X -> bOutsidePositive = false).
	Wall(false, -HalfW, -HalfW + T, T, D - T, F0, F1, {
		{ 1.15f, 2.35f, Sill0, Head0, true, true, false, false },
		{ 5.65f, 6.85f, Sill0, Head0, true, true, false, false } });
	Wall(false, -HalfW, -HalfW + T, T, D - T, F1, Top, {
		{ 1.15f, 2.35f, Sill1, Head1, true, true, false, false },
		{ 5.65f, 6.85f, Sill1, Head1, true, true, false, false } });

	// East side wall (X = HalfW-T..HalfW, exterior is +X -> bOutsidePositive = true; prominently seen from yard!).
	Wall(false, HalfW - T, HalfW, T, D - T, F0, F1, {
		{ 1.05f, 2.25f, Sill0, Head0, true, true, true, true },
		{ 5.45f, 6.65f, Sill0 + 0.35f, Head0 + 0.20f, true, false, false, true } });
	Wall(false, HalfW - T, HalfW, T, D - T, F1, Top, {
		{ 1.15f, 2.35f, Sill1, Head1, true, true, false, true },
		{ 5.45f, 6.65f, Sill1, Head1, true, true, false, true } });

	// =========================================================================
	// 3. ARCHITECTURAL MASONRY TRIM (CORNER QUOINS, STRING COURSE, EAVES CORNICE)
	// =========================================================================
	const int32 QuoinCount = 16;
	const float QuoinH = (Top - F0) / QuoinCount;
	for (int32 q = 0; q < QuoinCount; ++q)
	{
		const float Z0 = F0 + q * QuoinH + 0.015f;
		const float Z1 = F0 + (q + 1) * QuoinH - 0.015f;
		const float Long = (q % 2 == 0) ? 0.42f : 0.26f;
		const float Short = (q % 2 == 0) ? 0.26f : 0.42f;
		const float Out = 0.045f;
		Box(StoneTrim, -HalfW - Out, -HalfW + Long, -Out, Short, Z0, Z1);
		Box(StoneTrim, HalfW - Long, HalfW + Out, -Out, Short, Z0, Z1);
		Box(StoneTrim, -HalfW - Out, -HalfW + Long, D - Short, D + Out, Z0, Z1);
		Box(StoneTrim, HalfW - Long, HalfW + Out, D - Short, D + Out, Z0, Z1);
	}

	// Mid-floor limestone string course / belt course separating 1st and 2nd storeys.
	Box(StoneTrim, -HalfW - 0.07f, -2.25f, -0.07f, 0.02f, F1 - 0.14f, F1);
	Box(StoneTrim, 2.25f, HalfW + 0.07f, -0.07f, 0.02f, F1 - 0.14f, F1);
	Box(StoneTrim, -HalfW - 0.07f, HalfW + 0.07f, D - 0.02f, D + 0.07f, F1 - 0.14f, F1);
	Box(StoneTrim, -HalfW - 0.07f, -HalfW + 0.02f, -0.07f, D + 0.07f, F1 - 0.14f, F1);
	Box(StoneTrim, HalfW - 0.02f, HalfW + 0.07f, -0.07f, D + 0.07f, F1 - 0.14f, F1);

	// Molded white eaves cornice + dentil corbel blocks along front & back walls.
	Box(MatWhitePaint, -HalfW - 0.12f, HalfW + 0.12f, -0.14f, 0.02f, Top - 0.16f, Top + 0.02f);
	Box(MatWhitePaint, -HalfW - 0.12f, HalfW + 0.12f, D - 0.02f, D + 0.14f, Top - 0.16f, Top + 0.02f);
	for (float X = -HalfW + 0.35f; X <= HalfW - 0.35f; X += 0.65f)
	{
		if (FMath::Abs(X) > 2.35f)
		{
			Box(MatWhitePaint, X - 0.07f, X + 0.07f, -0.12f, 0.0f, Top - 0.25f, Top - 0.15f);
		}
		Box(MatWhitePaint, X - 0.07f, X + 0.07f, D, D + 0.12f, Top - 0.25f, Top - 0.15f);
	}

	// =========================================================================
	// 4. GRAND DOUBLE-GALLERY FRONT PORCH & WALKABLE 2ND-FLOOR BALCONY
	// =========================================================================
	const float PorchW = 2.30f;
	const float PorchY = -2.05f;

	Box(StoneDark, -PorchW - 0.06f, PorchW + 0.06f, PorchY - 0.06f, 0.0f, -1.60f, F0 - 0.06f);
	Box(StoneTrim, -PorchW - 0.10f, PorchW + 0.10f, PorchY - 0.10f, PorchY + 0.02f, F0 - 0.10f, F0 - 0.01f);
	Box(StoneTrim, -PorchW - 0.10f, -PorchW + 0.02f, PorchY - 0.10f, 0.0f, F0 - 0.10f, F0 - 0.01f);
	Box(StoneTrim, PorchW - 0.02f, PorchW + 0.10f, PorchY - 0.10f, 0.0f, F0 - 0.10f, F0 - 0.01f);
	Box(MatWood, -PorchW, PorchW, PorchY, 0.04f, F0 - 0.06f, F0);

	// 3 wide front stone steps descending from the porch to the path.
	const float StepW = 1.15f;
	for (int32 s = 0; s < 3; ++s)
	{
		const float SY0 = PorchY - 0.06f - (s + 1) * 0.32f;
		const float SY1 = PorchY - 0.06f - s * 0.32f;
		const float SZ1 = F0 - (s + 1) * 0.15f;
		Box(StoneDark, -StepW, StepW, SY0, SY1, -0.60f, SZ1 - 0.04f);
		Box(StoneTrim, -StepW - 0.03f, StepW + 0.03f, SY0 - 0.02f, SY1 + 0.01f, SZ1 - 0.04f, SZ1);
	}
	// Low brick cheek piers flanking the steps with limestone caps and wrought-iron lanterns.
	for (float Side : { -1.f, 1.f })
	{
		const float PX = Side * (StepW + 0.24f);
		Box(MatBrick, PX - 0.20f, PX + 0.20f, PorchY - 0.96f, PorchY - 0.06f, -0.60f, F0 + 0.42f);
		Box(StoneTrim, PX - 0.24f, PX + 0.24f, PorchY - 1.00f, PorchY - 0.02f, F0 + 0.42f, F0 + 0.50f);
		const float LY = PorchY - 0.72f;
		Box(Iron, PX - 0.09f, PX + 0.09f, LY - 0.09f, LY + 0.09f, F0 + 0.50f, F0 + 0.56f);
		Box(Brass, PX - 0.065f, PX + 0.065f, LY - 0.065f, LY + 0.065f, F0 + 0.56f, F0 + 0.78f);
		Box(Iron, PX - 0.11f, PX + 0.11f, LY - 0.11f, LY + 0.11f, F0 + 0.78f, F0 + 0.84f);
		Box(Iron, PX - 0.04f, PX + 0.04f, LY - 0.04f, LY + 0.04f, F0 + 0.84f, F0 + 0.90f);
	}

	// Ground-floor porch columns (4 classical columns supporting the 2nd-floor balcony).
	const float ColY = PorchY + 0.16f;
	for (float CX : { -PorchW + 0.16f, -StepW - 0.05f, StepW + 0.05f, PorchW - 0.16f })
	{
		Box(StoneTrim, CX - 0.16f, CX + 0.16f, ColY - 0.16f, ColY + 0.16f, F0, F0 + 0.46f);
		Box(MatWhitePaint, CX - 0.14f, CX + 0.14f, ColY - 0.14f, ColY + 0.14f, F0 + 0.46f, F0 + 0.54f);
		Cyl(MatWhitePaint, FVector(CX, ColY, F0 + 0.54f), FVector(CX, ColY, F1 - 0.34f), 0.105f);
		Box(MatWhitePaint, CX - 0.15f, CX + 0.15f, ColY - 0.15f, ColY + 0.15f, F1 - 0.34f, F1 - 0.24f);
	}

	auto BalustradeX = [&](float X0, float X1, float Y, float ZBase, float H)
	{
		Box(MatWhitePaint, X0, X1, Y - 0.04f, Y + 0.04f, ZBase + 0.10f, ZBase + 0.16f);
		Box(DarkWood, X0, X1, Y - 0.06f, Y + 0.06f, ZBase + H - 0.06f, ZBase + H);
		for (float X = X0 + 0.16f; X < X1 - 0.10f; X += 0.20f)
		{
			Box(MatWhitePaint, X - 0.022f, X + 0.022f, Y - 0.022f, Y + 0.022f, ZBase + 0.16f, ZBase + H - 0.06f);
		}
	};
	auto BalustradeY = [&](float X, float Y0, float Y1, float ZBase, float H)
	{
		Box(MatWhitePaint, X - 0.04f, X + 0.04f, Y0, Y1, ZBase + 0.10f, ZBase + 0.16f);
		Box(DarkWood, X - 0.06f, X + 0.06f, Y0, Y1, ZBase + H - 0.06f, ZBase + H);
		for (float Y = Y0 + 0.16f; Y < Y1 - 0.10f; Y += 0.20f)
		{
			Box(MatWhitePaint, X - 0.022f, X + 0.022f, Y - 0.022f, Y + 0.022f, ZBase + 0.16f, ZBase + H - 0.06f);
		}
	};
	BalustradeX(-PorchW + 0.20f, -StepW - 0.10f, ColY, F0, 0.90f);
	BalustradeX(StepW + 0.10f, PorchW - 0.20f, ColY, F0, 0.90f);
	BalustradeY(-PorchW + 0.16f, ColY + 0.14f, 0.f, F0, 0.90f);
	BalustradeY(PorchW - 0.16f, ColY + 0.14f, 0.f, F0, 0.90f);

	// 2nd-floor balcony deck & molded white entablature beam.
	Box(MatWhitePaint, -PorchW - 0.08f, PorchW + 0.08f, PorchY - 0.06f, 0.02f, F1 - 0.24f, F1 - 0.05f);
	Box(StoneTrim, -PorchW - 0.12f, PorchW + 0.12f, PorchY - 0.10f, 0.02f, F1 - 0.08f, F1 - 0.02f);
	Box(MatWood, -PorchW, PorchW, PorchY, 0.04f, F1 - 0.05f, F1);

	// Walkable 2nd-floor balcony balustrade.
	BalustradeX(-PorchW + 0.16f, PorchW - 0.16f, ColY, F1, 0.94f);
	BalustradeY(-PorchW + 0.16f, ColY + 0.12f, 0.f, F1, 0.94f);
	BalustradeY(PorchW - 0.16f, ColY + 0.12f, 0.f, F1, 0.94f);

	// Upper portico columns supporting the front gable portico roof.
	for (float CX : { -PorchW + 0.16f, -StepW - 0.05f, StepW + 0.05f, PorchW - 0.16f })
	{
		Box(MatWhitePaint, CX - 0.12f, CX + 0.12f, ColY - 0.12f, ColY + 0.12f, F1, F1 + 0.96f);
		Cyl(MatWhitePaint, FVector(CX, ColY, F1 + 0.96f), FVector(CX, ColY, Top - 0.28f), 0.09f);
		Box(MatWhitePaint, CX - 0.14f, CX + 0.14f, ColY - 0.14f, ColY + 0.14f, Top - 0.28f, Top - 0.18f);
	}
	Box(MatWhitePaint, -PorchW - 0.08f, PorchW + 0.08f, PorchY - 0.06f, PorchY + 0.30f, Top - 0.18f, Top + 0.06f);
	Box(MatWhitePaint, -PorchW - 0.08f, -PorchW + 0.28f, PorchY, 0.04f, Top - 0.18f, Top + 0.06f);
	Box(MatWhitePaint, PorchW - 0.28f, PorchW + 0.08f, PorchY, 0.04f, Top - 0.18f, Top + 0.06f);
	Box(MatPlaster, -PorchW + 0.10f, PorchW - 0.10f, PorchY + 0.10f, 0.02f, Top - 0.12f, Top);

	// Grand Front Entryway surround, transom window & open timber front door.
	Box(StoneTrim, -0.84f, -0.68f, -0.07f, 0.04f, F0, F0 + 2.48f);
	Box(StoneTrim, 0.68f, 0.84f, -0.07f, 0.04f, F0, F0 + 2.48f);
	Box(StoneTrim, -0.92f, 0.92f, -0.10f, 0.04f, F0 + 2.42f, F0 + 2.60f);
	Box(StoneTrim, -0.15f, 0.15f, -0.13f, 0.04f, F0 + 2.38f, F0 + 2.68f);
	Box(DarkWood, -0.68f, -0.60f, 0.02f, T, F0, F0 + 2.38f);
	Box(DarkWood, 0.60f, 0.68f, 0.02f, T, F0, F0 + 2.38f);
	Box(DarkWood, -0.68f, 0.68f, 0.02f, T, F0 + 2.30f, F0 + 2.38f);
	Box(WindowGlass, -0.58f, 0.58f, -0.04f, 0.02f, F0 + 2.60f, F0 + 2.94f);
	Box(MatWhitePaint, -0.64f, 0.64f, -0.06f, 0.03f, F0 + 2.94f, F0 + 3.00f);
	Box(MatWhitePaint, -0.64f, -0.58f, -0.06f, 0.03f, F0 + 2.60f, F0 + 2.96f);
	Box(MatWhitePaint, 0.58f, 0.64f, -0.06f, 0.03f, F0 + 2.60f, F0 + 2.96f);
	Box(MatWhitePaint, -0.02f, 0.02f, -0.05f, 0.02f, F0 + 2.60f, F0 + 2.94f);
	// Solid, permanently closed dark-timber paneled front door (cannot be opened or walked through).
	Box(DarkWood, -0.62f, 0.62f, 0.06f, 0.24f, F0, F0 + 2.32f);
	// Decorative raised door panels + central stile + brass handle & door knocker on the exterior face.
	Box(MatWood, -0.48f, -0.06f, 0.03f, 0.07f, F0 + 1.24f, F0 + 2.12f);
	Box(MatWood, 0.06f, 0.48f, 0.03f, 0.07f, F0 + 1.24f, F0 + 2.12f);
	Box(MatWood, -0.48f, -0.06f, 0.03f, 0.07f, F0 + 0.24f, F0 + 1.06f);
	Box(MatWood, 0.06f, 0.48f, 0.03f, 0.07f, F0 + 0.24f, F0 + 1.06f);
	Box(Brass, 0.44f, 0.52f, 0.00f, 0.07f, F0 + 0.96f, F0 + 1.14f); // brass handle
	Box(Brass, -0.06f, 0.06f, 0.00f, 0.07f, F0 + 1.56f, F0 + 1.70f); // brass knocker

	// 2nd-floor Balcony French doorway surround + permanently closed glass-paned double French doors.
	Box(StoneTrim, -0.88f, -0.72f, -0.06f, 0.04f, F1, F1 + 2.42f);
	Box(StoneTrim, 0.72f, 0.88f, -0.06f, 0.04f, F1, F1 + 2.42f);
	Box(StoneTrim, -0.94f, 0.94f, -0.09f, 0.04f, F1 + 2.38f, F1 + 2.54f);
	Box(StoneTrim, -0.13f, 0.13f, -0.12f, 0.04f, F1 + 2.35f, F1 + 2.62f);
	Box(MatWhitePaint, -0.72f, -0.65f, 0.02f, T, F1, F1 + 2.34f);
	Box(MatWhitePaint, 0.65f, 0.72f, 0.02f, T, F1, F1 + 2.34f);
	Box(MatWhitePaint, -0.72f, 0.72f, 0.02f, T, F1 + 2.27f, F1 + 2.34f);
	// Closed solid double French doors (white frame, kickplate, muntins, reflective glass, brass handles).
	Box(WindowGlass, -0.66f, 0.66f, 0.11f, 0.19f, F1 + 0.50f, F1 + 2.26f);
	Box(MatWhitePaint, -0.66f, 0.66f, 0.08f, 0.22f, F1, F1 + 0.52f);         // bottom kickplate
	Box(MatWhitePaint, -0.04f, 0.04f, 0.08f, 0.22f, F1, F1 + 2.28f);         // center meeting stile
	Box(MatWhitePaint, -0.66f, 0.66f, 0.09f, 0.21f, F1 + 1.06f, F1 + 1.12f); // horizontal muntins
	Box(MatWhitePaint, -0.66f, 0.66f, 0.09f, 0.21f, F1 + 1.66f, F1 + 1.72f);
	Box(Brass, -0.12f, -0.06f, 0.04f, 0.10f, F1 + 0.96f, F1 + 1.10f);
	Box(Brass, 0.06f, 0.12f, 0.04f, 0.10f, F1 + 0.96f, F1 + 1.10f);

	// =========================================================================
	// 5. PITCHED SLATE GABLE ROOF, CRISP TRIANGULAR GABLES, PORTICO & DORMERS
	// =========================================================================
	const float PitchDeg = 36.f;
	const float Pitch = FMath::DegreesToRadians(PitchDeg);
	const float TanP = FMath::Tan(Pitch);
	const float CosP = FMath::Cos(Pitch);
	const float SinP = FMath::Sin(Pitch);
	const float OverY = 0.62f;
	const float OverX = 0.52f;
	const float HalfRun = D * 0.5f + OverY;
	const float EaveZ = Top - OverY * TanP;
	const float RidgeZ = Top + (D * 0.5f) * TanP;
	const float SlabLen = HalfRun / CosP + 0.14f;
	const float RoofThick = 0.18f;

	// Drawn sun shadow caster covering the house + porch footprint.
	const FShadowCaster HouseShadow = FShadowCaster::MakeBox(Yard.ToWorld(HouseL.X, HouseL.Y + D * 0.5f - 0.5f),
		FVector2D(HalfW + OverX, D * 0.5f + OverY + 0.7f), Yard.YawDegrees(), (Top + RidgeZ) * 0.5f, 0.62f);
	if (ShadowCasters.IsValidIndex(HouseShadowCasterIndex))
	{
		ShadowCasters[HouseShadowCasterIndex] = HouseShadow;
	}
	else
	{
		HouseShadowCasterIndex = ShadowCasters.Add(HouseShadow);
	}

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sign = Side == 0 ? 1.f : -1.f;
		const float EaveY = Side == 0 ? -OverY : D + OverY;
		const FVector Eave(0.f, EaveY, EaveZ);
		const FVector Ridge(0.f, D * 0.5f, RidgeZ);
		const FVector Normal(0.f, -Sign * SinP, CosP);
		const FVector Center = (Eave + Ridge) * 0.5f + Normal * (RoofThick * 0.5f);
		const FQuat Rot(FVector::ForwardVector, Sign * Pitch);
		RotBox(SlateRoof, Center, FVector(W + 2.f * OverX, SlabLen, RoofThick), Rot);

		Box(MatWhitePaint, -HalfW - OverX, HalfW + OverX, EaveY - 0.04f, EaveY + 0.04f, EaveZ - 0.14f, EaveZ + 0.08f);
		const float GutY = EaveY + (Side == 0 ? -0.09f : 0.09f);
		Cyl(Iron, FVector(-HalfW - OverX, GutY, EaveZ - 0.06f), FVector(HalfW + OverX, GutY, EaveZ - 0.06f), 0.055f);

		for (float GX : { -HalfW - OverX + 0.04f, HalfW + OverX - 0.04f })
		{
			RotBox(MatWhitePaint, FVector(GX, Center.Y, Center.Z - 0.06f), FVector(0.08f, SlabLen, 0.22f), Rot);
		}
	}
	Box(StoneDark, -HalfW - OverX - 0.02f, HalfW + OverX + 0.02f, D * 0.5f - 0.14f, D * 0.5f + 0.14f, RidgeZ + 0.04f, RidgeZ + 0.24f);

	for (float DX : { -HalfW - 0.06f, HalfW + 0.06f })
	{
		Cyl(Iron, FVector(DX, -0.06f, F0 - 0.10f), FVector(DX, -0.06f, EaveZ - 0.06f), 0.04f);
		Cyl(Iron, FVector(DX, D + 0.06f, F0 - 0.10f), FVector(DX, D + 0.06f, EaveZ - 0.06f), 0.04f);
	}

	// Clean triangular brick gable ends.
	for (float GX0 : { -HalfW, HalfW - T })
	{
		const FVector A = ToWorld(GX0, 0.f, Top);
		const FVector B = ToWorld(GX0, D, Top);
		const FVector C = ToWorld(GX0, D * 0.5f, RidgeZ);
		const FVector Extrude = ToWorld(GX0 + T, 0.f, Top) - A;
		BrickGables.AddTriPrism(A, B, C, Extrude);
	}
	// White-trimmed attic gable window on the East (+X) gable end.
	{
		const float GZ = Top + 1.15f;
		Box(MatWhitePaint, HalfW - 0.04f, HalfW + 0.07f, D * 0.5f - 0.52f, D * 0.5f + 0.52f, GZ - 0.52f, GZ + 0.52f);
		Box(WindowGlass, HalfW - 0.02f, HalfW + 0.08f, D * 0.5f - 0.42f, D * 0.5f + 0.42f, GZ - 0.42f, GZ + 0.42f);
		Box(MatWhitePaint, HalfW, HalfW + 0.09f, D * 0.5f - 0.03f, D * 0.5f + 0.03f, GZ - 0.44f, GZ + 0.44f);
		Box(MatWhitePaint, HalfW, HalfW + 0.09f, D * 0.5f - 0.44f, D * 0.5f + 0.44f, GZ - 0.03f, GZ + 0.03f);
	}

	// Front Balcony Portico Gable Roof.
	{
		const float POverX = 0.30f;
		const float PHalfSpan = PorchW + POverX;
		const float PPitch = FMath::DegreesToRadians(30.f);
		const float PRidgeZ = Top + PorchW * FMath::Tan(PPitch);
		const float PEaveZ = Top - POverX * FMath::Tan(PPitch);
		const float PSlabW = PHalfSpan / FMath::Cos(PPitch) + 0.12f;
		const float PY0 = PorchY - 0.32f;
		const float PY1 = (PRidgeZ - Top) / TanP + 0.20f;
		const float PLen = PY1 - PY0;
		const float PMidY = (PY0 + PY1) * 0.5f;

		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Sign = Side == 0 ? 1.f : -1.f;
			const FVector Eave(-Sign * PHalfSpan, PMidY, PEaveZ);
			const FVector Ridge(0.f, PMidY, PRidgeZ);
			const FVector Normal(-Sign * FMath::Sin(PPitch), 0.f, FMath::Cos(PPitch));
			const FVector Center = (Eave + Ridge) * 0.5f + Normal * 0.08f;
			const FQuat Rot(FVector::RightVector, -Sign * PPitch);
			RotBox(SlateRoof, Center, FVector(PSlabW, PLen, 0.16f), Rot);
			RotBox(MatWhitePaint, FVector(Center.X, PY0 + 0.04f, Center.Z - 0.05f), FVector(PSlabW, 0.08f, 0.18f), Rot);
		}
		Box(StoneDark, -0.10f, 0.10f, PY0 - 0.02f, PY1, PRidgeZ + 0.02f, PRidgeZ + 0.16f);

		const FVector A = ToWorld(-PorchW, PorchY - 0.04f, Top);
		const FVector B = ToWorld(PorchW, PorchY - 0.04f, Top);
		const FVector C = ToWorld(0.f, PorchY - 0.04f, PRidgeZ);
		const FVector Extrude = ToWorld(0.f, PorchY + 0.26f, Top) - ToWorld(0.f, PorchY - 0.04f, Top);
		WhiteGables.AddTriPrism(A, B, C, Extrude);
		Box(StoneTrim, -0.28f, 0.28f, PorchY - 0.09f, PorchY - 0.02f, Top + 0.34f, Top + 0.86f);
		Box(WindowGlass, -0.20f, 0.20f, PorchY - 0.10f, PorchY - 0.03f, Top + 0.42f, Top + 0.78f);
	}

	// Twin Front Roof Dormers (aligned over the left & right front windows).
	for (float DX : { -3.47f, 3.47f })
	{
		const float DW = 0.66f;
		const float DY0 = 0.55f;
		const float DY1 = 2.35f;
		const float DZ0 = Top + 0.40f;
		const float DZ1 = Top + 1.65f;
		const float DRidgeZ = DZ1 + 0.55f;
		Box(MatWhitePaint, DX - DW, DX - DW + 0.10f, DY0, DY1, DZ0, DZ1);
		Box(MatWhitePaint, DX + DW - 0.10f, DX + DW, DY0, DY1, DZ0, DZ1);
		Box(MatWhitePaint, DX - DW, DX + DW, DY0, DY0 + 0.10f, DZ0, DZ0 + 0.16f);
		Box(MatWhitePaint, DX - DW, DX + DW, DY0, DY0 + 0.10f, DZ1 - 0.14f, DZ1);
		Box(WindowGlass, DX - DW + 0.10f, DX + DW - 0.10f, DY0 + 0.02f, DY0 + 0.06f, DZ0 + 0.16f, DZ1 - 0.14f);
		Box(MatWhitePaint, DX - 0.02f, DX + 0.02f, DY0, DY0 + 0.08f, DZ0 + 0.16f, DZ1 - 0.14f);
		Box(MatWhitePaint, DX - DW + 0.10f, DX + DW - 0.10f, DY0, DY0 + 0.08f, (DZ0 + DZ1) * 0.5f - 0.02f, (DZ0 + DZ1) * 0.5f + 0.02f);
		const FVector DA = ToWorld(DX - DW, DY0, DZ1);
		const FVector DB = ToWorld(DX + DW, DY0, DZ1);
		const FVector DC = ToWorld(DX, DY0, DRidgeZ);
		WhiteGables.AddTriPrism(DA, DB, DC, ToWorld(DX, DY0 + 0.16f, DZ1) - DA);
		const float DPitch = FMath::Atan2(DRidgeZ - DZ1, DW);
		const float DSlabW = (DW + 0.18f) / FMath::Cos(DPitch) + 0.06f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Sign = Side == 0 ? 1.f : -1.f;
			const FVector Eave(DX - Sign * (DW + 0.18f), (DY0 - 0.16f + DY1) * 0.5f, DZ1 - 0.18f * FMath::Tan(DPitch));
			const FVector Ridge(DX, (DY0 - 0.16f + DY1) * 0.5f, DRidgeZ);
			const FVector Normal(-Sign * FMath::Sin(DPitch), 0.f, FMath::Cos(DPitch));
			const FQuat Rot(FVector::RightVector, -Sign * DPitch);
			RotBox(SlateRoof, (Eave + Ridge) * 0.5f + Normal * 0.06f, FVector(DSlabW, DY1 - DY0 + 0.22f, 0.12f), Rot);
		}
	}

	// =========================================================================
	// 6. FULL-HEIGHT EXTERIOR STEPPED BRICK CHIMNEY (WEST GABLE, X = -HalfW)
	// =========================================================================
	{
		const float CY = 4.0f;
		Box(MatBrick, -HalfW - 0.56f, -HalfW + 0.02f, CY - 0.85f, CY + 0.85f, -0.60f, F1 + 0.10f);
		Box(StoneTrim, -HalfW - 0.62f, -HalfW + 0.02f, CY - 0.90f, CY + 0.90f, F1 + 0.04f, F1 + 0.16f);
		Box(MatBrick, -HalfW - 0.44f, -HalfW + 0.24f, CY - 0.62f, CY + 0.62f, F1 + 0.16f, RidgeZ + 1.15f);
		Box(MatBrick, -HalfW - 0.50f, -HalfW + 0.30f, CY - 0.68f, CY + 0.68f, RidgeZ + 1.00f, RidgeZ + 1.15f);
		Box(StoneTrim, -HalfW - 0.56f, -HalfW + 0.36f, CY - 0.74f, CY + 0.74f, RidgeZ + 1.15f, RidgeZ + 1.29f);
		for (float OffY : { -0.26f, 0.26f })
		{
			Cyl(StoneDark, FVector(-HalfW - 0.10f, CY + OffY, RidgeZ + 1.29f), FVector(-HalfW - 0.10f, CY + OffY, RidgeZ + 1.72f), 0.13f);
			Cyl(StoneTrim, FVector(-HalfW - 0.10f, CY + OffY, RidgeZ + 1.66f), FVector(-HalfW - 0.10f, CY + OffY, RidgeZ + 1.74f), 0.15f);
		}
	}

	// =========================================================================
	// 7. WALKABLE INTERIOR: FLOORS, GRAND STAIRCASE, TRIM, CEILINGS & FURNITURE
	// =========================================================================
	Box(DarkWood, -HalfW + T, HalfW - T, D - T - 0.03f, D - T, F0, F0 + 0.14f);
	Box(DarkWood, -HalfW + T, -HalfW + T + 0.03f, T, D - T, F0, F0 + 0.14f);
	Box(DarkWood, HalfW - T - 0.03f, HalfW - T, T, D - T, F0, F0 + 0.14f);
	Box(DarkWood, -HalfW + T, -0.70f, T, T + 0.03f, F0, F0 + 0.14f);
	Box(DarkWood, 0.70f, HalfW - T, T, T + 0.03f, F0, F0 + 0.14f);

	const float HoleX0 = 2.75f;
	const float HoleY0 = 2.10f;
	Box(MatPlaster, -HalfW + T, HoleX0, T, D - T, F1 - 0.24f, F1 - 0.16f);
	Box(MatPlaster, HoleX0, HalfW - T, T, HoleY0, F1 - 0.24f, F1 - 0.16f);
	Box(MatWood, -HalfW + T, HoleX0, T, D - T, F1 - 0.16f, F1);
	Box(MatWood, HoleX0, HalfW - T, T, HoleY0, F1 - 0.16f, F1);

	for (float BX : { -3.4f, -1.6f, 0.2f, 2.0f })
	{
		Box(DarkWood, BX - 0.09f, BX + 0.09f, T, D - T, F1 - 0.36f, F1 - 0.22f);
	}

	// Grand Staircase: 16 steps climbing from Y = 6.50 forward to Y = 2.10 with dark-wood treads, white risers,
	// and a clean open-carriage diagonal stringer (no giant solid white block underneath).
	const int32 Steps = 16;
	const float StairYStart = 6.50f;
	const float Run = (StairYStart - HoleY0) / Steps;
	const float Rise = (F1 - F0) / Steps;
	for (int32 i = 0; i < Steps; ++i)
	{
		const float SY1 = StairYStart - i * Run;
		const float SY0 = SY1 - Run;
		const float TopZ = F0 + (i + 1) * Rise;
		const float StepBotZ = FMath::Max(F0, TopZ - Rise - 0.14f);
		Box(MatWhitePaint, HoleX0 + 0.06f, HalfW - T - 0.02f, SY0, SY1, StepBotZ, TopZ - 0.045f);
		Box(DarkWood, HoleX0 + 0.04f, HalfW - T - 0.02f, SY0 - 0.02f, SY1 + 0.02f, TopZ - 0.045f, TopZ);
	}
	// Sloped dark-timber stair stringers framing the open underside.
	{
		const float StairAngle = FMath::Atan2(F1 - F0, StairYStart - HoleY0);
		const float StringerLen = FMath::Sqrt(FMath::Square(F1 - F0) + FMath::Square(StairYStart - HoleY0));
		const FQuat StrRot(FVector::ForwardVector, -StairAngle);
		RotBox(DarkWood, FVector(HoleX0 + 0.04f, (StairYStart + HoleY0) * 0.5f, (F0 + F1) * 0.5f - 0.12f),
			FVector(0.08f, StringerLen, 0.24f), StrRot);
		RotBox(DarkWood, FVector(HalfW - T - 0.05f, (StairYStart + HoleY0) * 0.5f, (F0 + F1) * 0.5f - 0.12f),
			FVector(0.08f, StringerLen, 0.24f), StrRot);
	}
	Box(DarkWood, HoleX0 - 0.08f, HoleX0 + 0.08f, StairYStart - 0.08f, StairYStart + 0.08f, F0, F0 + 1.15f);
	Box(Brass, HoleX0 - 0.06f, HoleX0 + 0.06f, StairYStart - 0.06f, StairYStart + 0.06f, F0 + 1.15f, F0 + 1.24f);
	const FVector RailA(HoleX0, StairYStart, F0 + 1.02f);
	const FVector RailB(HoleX0, HoleY0, F1 + 0.94f);
	Cyl(DarkWood, RailA, RailB, 0.045f);
	for (int32 i = 1; i < Steps; i += 2)
	{
		const float TFrac = float(i) / Steps;
		const float BY = FMath::Lerp(StairYStart, HoleY0, TFrac);
		const float BZ0 = FMath::Lerp(F0, F1, TFrac);
		const float BZ1 = FMath::Lerp(RailA.Z, RailB.Z, TFrac);
		Box(MatWhitePaint, HoleX0 - 0.022f, HoleX0 + 0.022f, BY - 0.022f, BY + 0.022f, BZ0, BZ1);
	}

	Box(DarkWood, HoleX0 - 0.07f, HoleX0 + 0.07f, HoleY0 - 0.07f, HoleY0 + 0.07f, F1, F1 + 1.02f);
	Box(Brass, HoleX0 - 0.05f, HoleX0 + 0.05f, HoleY0 - 0.05f, HoleY0 + 0.05f, F1 + 1.02f, F1 + 1.10f);
	BalustradeY(HoleX0, HoleY0 + 0.07f, D - T, F1, 0.94f);

	{
		const float PX0 = -1.25f, PX1 = -1.10f;
		Box(MatPlaster, PX0, PX1, T, 3.25f, F1, Top - 0.10f);
		Box(MatPlaster, PX0, PX1, 4.45f, D - T, F1, Top - 0.10f);
		Box(MatPlaster, PX0, PX1, 3.25f, 4.45f, F1 + 2.24f, Top - 0.10f);
		Box(DarkWood, PX0 - 0.02f, PX1 + 0.02f, 3.22f, 3.28f, F1, F1 + 2.26f);
		Box(DarkWood, PX0 - 0.02f, PX1 + 0.02f, 4.42f, 4.48f, F1, F1 + 2.26f);
		Box(DarkWood, PX0 - 0.02f, PX1 + 0.02f, 3.22f, 4.48f, F1 + 2.22f, F1 + 2.28f);
	}
	Box(MatPlaster, -HalfW + T, HalfW - T, T, D - T, Top - 0.14f, Top);

	// Ground-Floor Furnishings: fireplace, crimson rug, dining table + 4 chairs, bookshelf, chandelier.
	Box(StoneTrim, -HalfW + T, -HalfW + T + 0.72f, 3.15f, 4.85f, F0, F0 + 0.10f);
	Box(MatBrick, -HalfW + T, -HalfW + T + 0.48f, 3.30f, 3.65f, F0 + 0.10f, F0 + 1.22f);
	Box(MatBrick, -HalfW + T, -HalfW + T + 0.48f, 4.35f, 4.70f, F0 + 0.10f, F0 + 1.22f);
	Box(MatBrick, -HalfW + T, -HalfW + T + 0.44f, 3.30f, 4.70f, F0 + 1.05f, F1 - 0.24f);
	Box(DarkWood, -HalfW + T, -HalfW + T + 0.56f, 3.18f, 4.82f, F0 + 1.22f, F0 + 1.34f);
	Box(StoneDark, -HalfW + T, -HalfW + T + 0.34f, 3.65f, 4.35f, F0 + 0.10f, F0 + 0.24f);
	Box(Brass, -HalfW + T + 0.10f, -HalfW + T + 0.28f, 3.80f, 4.20f, F0 + 0.24f, F0 + 0.36f);

	Box(MatPlaster, -3.55f, -0.75f, 2.55f, 5.45f, F0, F0 + 0.015f);
	Box(FabricRed, -3.40f, -0.90f, 2.70f, 5.30f, F0 + 0.015f, F0 + 0.026f);

	const float TX0 = -2.85f, TX1 = -1.35f, TY0 = 3.45f, TY1 = 4.65f;
	Box(DarkWood, TX0, TX1, TY0, TY1, F0 + 0.74f, F0 + 0.80f);
	for (float LX : { TX0 + 0.08f, TX1 - 0.14f })
	{
		for (float LY : { TY0 + 0.08f, TY1 - 0.14f })
		{
			Box(DarkWood, LX, LX + 0.06f, LY, LY + 0.06f, F0, F0 + 0.74f);
		}
	}
	for (float CX : { -2.45f, -1.75f })
	{
		for (float Side : { -1.f, 1.f })
		{
			const float CY = (Side < 0.f) ? (TY0 - 0.26f) : (TY1 + 0.26f);
			Box(DarkWood, CX - 0.20f, CX + 0.20f, CY - 0.18f, CY + 0.18f, F0 + 0.44f, F0 + 0.48f);
			Box(DarkWood, CX - 0.18f, CX + 0.18f, CY + Side * 0.13f, CY + Side * 0.18f, F0 + 0.48f, F0 + 0.92f);
			for (float Ox : { -0.17f, 0.13f })
			{
				for (float Oy : { -0.15f, 0.11f })
				{
					Box(DarkWood, CX + Ox, CX + Ox + 0.04f, CY + Oy, CY + Oy + 0.04f, F0, F0 + 0.44f);
				}
			}
		}
	}

	// Open-front wooden bookshelf against the back wall with visible shelves & colorful books.
	Box(DarkWood, 0.20f, 1.85f, D - T - 0.07f, D - T - 0.02f, F0, F0 + 1.92f);          // back panel
	Box(DarkWood, 0.20f, 0.26f, D - T - 0.42f, D - T - 0.02f, F0, F0 + 1.92f);          // left side
	Box(DarkWood, 1.79f, 1.85f, D - T - 0.42f, D - T - 0.02f, F0, F0 + 1.92f);          // right side
	Box(DarkWood, 0.18f, 1.87f, D - T - 0.45f, D - T - 0.02f, F0 + 1.88f, F0 + 1.95f);  // crown top
	Box(DarkWood, 0.20f, 1.85f, D - T - 0.42f, D - T - 0.02f, F0, F0 + 0.08f);          // base plinth
	for (float SZ : { F0 + 0.45f, F0 + 0.95f, F0 + 1.42f })
	{
		Box(MatWood, 0.26f, 1.79f, D - T - 0.41f, D - T - 0.07f, SZ, SZ + 0.04f);
		Box(FabricRed, 0.34f, 0.76f, D - T - 0.36f, D - T - 0.10f, SZ + 0.04f, SZ + 0.30f);
		Box(StoneTrim, 0.84f, 1.22f, D - T - 0.35f, D - T - 0.10f, SZ + 0.04f, SZ + 0.26f);
		Box(MatWhitePaint, 1.30f, 1.70f, D - T - 0.36f, D - T - 0.10f, SZ + 0.04f, SZ + 0.28f);
	}

	{
		const float ChX = -0.30f, ChY = 3.80f, ChZ = F1 - 0.88f;
		Cyl(Iron, FVector(ChX, ChY, ChZ), FVector(ChX, ChY, F1 - 0.22f), 0.022f);
		Box(Iron, ChX - 0.38f, ChX + 0.38f, ChY - 0.03f, ChY + 0.03f, ChZ - 0.02f, ChZ + 0.04f);
		Box(Iron, ChX - 0.03f, ChX + 0.03f, ChY - 0.38f, ChY + 0.38f, ChZ - 0.02f, ChZ + 0.04f);
		for (const FVector2D& P : { FVector2D(-0.34f, 0.f), FVector2D(0.34f, 0.f), FVector2D(0.f, -0.34f), FVector2D(0.f, 0.34f) })
		{
			Cyl(Brass, FVector(ChX + P.X, ChY + P.Y, ChZ + 0.04f), FVector(ChX + P.X, ChY + P.Y, ChZ + 0.16f), 0.035f);
		}
	}

	// Second-Floor Furnishings (Master Bedroom).
	Box(DarkWood, -4.58f, -2.92f, 5.25f, 7.55f, F1, F1 + 0.34f);
	Box(DarkWood, -4.58f, -2.92f, 7.45f, 7.58f, F1 + 0.34f, F1 + 1.18f);
	Box(MatWhitePaint, -4.50f, -3.00f, 5.32f, 7.42f, F1 + 0.34f, F1 + 0.56f);
	Box(FabricRed, -4.52f, -2.98f, 5.30f, 6.65f, F1 + 0.38f, F1 + 0.60f);
	Box(MatPlaster, -4.40f, -3.82f, 6.96f, 7.36f, F1 + 0.56f, F1 + 0.70f);
	Box(MatPlaster, -3.68f, -3.10f, 6.96f, 7.36f, F1 + 0.56f, F1 + 0.70f);
	Box(DarkWood, -2.75f, -2.20f, 6.98f, 7.50f, F1, F1 + 0.56f);
	Cyl(Brass, FVector(-2.48f, 7.24f, F1 + 0.56f), FVector(-2.48f, 7.24f, F1 + 0.84f), 0.05f);

	if (UProceduralMeshComponent* PMC = BrickGables.Build(this, Root, MatBrick, true))
	{
		HouseComponents.Add(PMC);
	}
	if (UProceduralMeshComponent* PMC = WhiteGables.Build(this, Root, MatWhitePaint, false))
	{
		HouseComponents.Add(PMC);
	}

	// Warm interior & porch lighting.
	auto AddWarmLight = [&](float LX, float LY, float LZ, float Intensity, float RadiusCm, const FLinearColor& Color)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		Light->SetupAttachment(Root);
		Light->SetWorldLocation(ToWorld(LX, LY, LZ));
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Intensity);
		Light->SetAttenuationRadius(RadiusCm);
		Light->SetLightColor(Color);
		Light->SetCastShadows(false);
		Light->RegisterComponent();
		HouseComponents.Add(Light);
	};
	AddWarmLight(-0.4f, 3.8f, F0 + 2.05f, 26.f, 900.f, FLinearColor(1.f, 0.88f, 0.70f));
	AddWarmLight(-1.2f, 4.0f, F1 + 2.15f, 20.f, 820.f, FLinearColor(1.f, 0.88f, 0.70f));
	AddWarmLight(0.0f, PorchY + 0.7f, F0 + 2.35f, 12.f, 540.f, FLinearColor(1.f, 0.82f, 0.55f));
}

void ALakeWorld::BuildHouseRuins()
{
	// The same 2-storey brick lakehouse after a colossal giant smashed through it between day 2 and day 3:
	// blown-out upper storey, jagged stepped brick wall remnants, snapped porch columns, collapsed 2nd-floor
	// timber deck & shattered slate roof slabs crashed into the shell, and red-brick / limestone rubble blasted
	// across the porch and surrounding lawn.
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();
	const FVector2D HouseL = FLakeTerrain::HouseLocal();
	const float W = FLakeTerrain::HouseWidth;   // 10.0 m
	const float D = FLakeTerrain::HouseDepth;   // 8.0 m
	const float HalfW = W * 0.5f;               // 5.0 m
	const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(Yard.YawDegrees()));

	UMaterialInterface* StoneDark = MatCastleStoneDark ? MatCastleStoneDark.Get() : MatConcrete.Get();
	UMaterialInterface* StoneTrim = MatCastleStoneTrim ? MatCastleStoneTrim.Get() : MatConcrete.Get();
	UMaterialInterface* SlateRoof = MatCastleSlateRoof ? MatCastleSlateRoof.Get() : MatRoof.Get();
	UMaterialInterface* DarkWood = MatCastleWood ? MatCastleWood.Get() : MatWood.Get();
	UMaterialInterface* WindowGlass = MatCastleGlass ? MatCastleGlass.Get() : MatGlass.Get();
	UMaterialInterface* Iron = MatCastleIron ? MatCastleIron.Get() : MatMetal.Get();
	UMaterialInterface* Brass = MatCastleGold ? MatCastleGold.Get() : MatMetal.Get();
	UMaterialInterface* FabricRed = MatCastleBannerRed ? MatCastleBannerRed.Get() : MatBrick.Get();
	UMaterialInterface* RockMat = MatRock ? MatRock.Get() : StoneDark;

	float BaseZ = -1000.f;
	for (float X : { -HalfW, 0.f, HalfW })
	{
		for (float Y : { -2.2f, 0.f, D * 0.5f, D })
		{
			const FVector2D P = Yard.ToWorld(HouseL.X + X, HouseL.Y + Y);
			BaseZ = FMath::Max(BaseZ, Terrain.Height(P.X, P.Y));
		}
	}

	auto ToWorld = [&](float LX, float LY, float LZ) -> FVector
	{
		const FVector2D C = Yard.ToWorld(HouseL.X + LX, HouseL.Y + LY);
		return GetActorLocation() + FVector(C.X * M, C.Y * M, (BaseZ + LZ) * M);
	};
	auto Box = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1)
	{
		if (X1 - X0 < 0.008f || Y1 - Y0 < 0.008f || Z1 - Z0 < 0.008f)
		{
			return;
		}
		AddHouseBox(Mat, ToWorld((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f),
			FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * M, Yaw);
	};
	auto RotBox = [&](UMaterialInterface* Mat, const FVector& LocalCenter, const FVector& SizeM, const FRotator& LocalRotDeg)
	{
		AddHouseBox(Mat, ToWorld(LocalCenter.X, LocalCenter.Y, LocalCenter.Z), SizeM * M, Yaw * LocalRotDeg.Quaternion());
	};
	auto Cyl = [&](UMaterialInterface* Mat, const FVector& A, const FVector& B, float RadiusM)
	{
		AddHouseCylinder(Mat, ToWorld(A.X, A.Y, A.Z), ToWorld(B.X, B.Y, B.Z), RadiusM * M);
	};

	const float T = 0.32f;
	const float F0 = 0.46f;
	const float F1 = 3.56f;
	const float PorchW = 2.30f;
	const float PorchY = -2.05f;
	const float StepW = 1.15f;

	// Low broken shadow caster for the ruined walls.
	const FShadowCaster RuinShadow = FShadowCaster::MakeBox(Yard.ToWorld(HouseL.X - 0.8f, HouseL.Y + D * 0.5f),
		FVector2D(HalfW, D * 0.5f), Yard.YawDegrees(), 3.2f, 0.48f);
	if (ShadowCasters.IsValidIndex(HouseShadowCasterIndex))
	{
		ShadowCasters[HouseShadowCasterIndex] = RuinShadow;
	}
	else
	{
		HouseShadowCasterIndex = ShadowCasters.Add(RuinShadow);
	}

	// =========================================================================
	// 1. REMAINING STONE PLINTH, PORCH DECK & CRACKED FRONT STEPS
	// =========================================================================
	Box(StoneDark, -HalfW - 0.10f, HalfW + 0.10f, -0.10f, D + 0.10f, -1.60f, F0 - 0.06f);
	// Surviving fragments of limestone water-table coping.
	Box(StoneTrim, -HalfW - 0.15f, -2.55f, -0.15f, 0.02f, F0 - 0.10f, F0);
	Box(StoneTrim, 3.10f, HalfW + 0.15f, -0.15f, 0.02f, F0 - 0.10f, F0);
	Box(StoneTrim, -HalfW - 0.15f, 2.20f, D - 0.02f, D + 0.15f, F0 - 0.10f, F0);
	Box(StoneTrim, -HalfW - 0.15f, -HalfW + 0.02f, -0.15f, D + 0.15f, F0 - 0.10f, F0);
	Box(StoneTrim, HalfW - 0.02f, HalfW + 0.15f, 1.40f, D + 0.15f, F0 - 0.10f, F0);
	// Splintered ground-floor timber deck.
	Box(MatWood, -HalfW + T, HalfW - T, T, D - T, F0 - 0.06f, F0);

	// Porch base & front steps (left cheek pier intact, right pier smashed & lantern toppled!).
	Box(StoneDark, -PorchW - 0.06f, PorchW + 0.06f, PorchY - 0.06f, 0.0f, -1.60f, F0 - 0.06f);
	Box(MatWood, -PorchW, PorchW, PorchY, 0.04f, F0 - 0.06f, F0);
	for (int32 s = 0; s < 3; ++s)
	{
		const float SY0 = PorchY - 0.06f - (s + 1) * 0.32f;
		const float SY1 = PorchY - 0.06f - s * 0.32f;
		const float SZ1 = F0 - (s + 1) * 0.15f;
		Box(StoneDark, -StepW, StepW, SY0, SY1, -0.60f, SZ1 - 0.04f);
		Box(StoneTrim, -StepW - 0.03f, StepW + 0.03f, SY0 - 0.02f, SY1 + 0.01f, SZ1 - 0.04f, SZ1);
	}
	// West cheek pier survives (tilted lantern), East pier is knocked down.
	Box(MatBrick, -StepW - 0.44f, -StepW - 0.04f, PorchY - 0.96f, PorchY - 0.06f, -0.60f, F0 + 0.42f);
	Box(StoneTrim, -StepW - 0.48f, -StepW, PorchY - 1.00f, PorchY - 0.02f, F0 + 0.42f, F0 + 0.50f);
	RotBox(Iron, FVector(-StepW - 0.24f, PorchY - 0.68f, F0 + 0.66f), FVector(0.16f, 0.16f, 0.32f), FRotator(22.f, 15.f, -18.f));
	Box(MatBrick, StepW + 0.04f, StepW + 0.44f, PorchY - 0.65f, PorchY - 0.06f, -0.60f, F0 + 0.14f);
	RotBox(StoneTrim, FVector(StepW + 0.55f, PorchY - 1.10f, 0.08f), FVector(0.46f, 0.52f, 0.12f), FRotator(8.f, 34.f, 12.f));

	// Snapped porch column stumps + one broken white column lying diagonally across the porch!
	const float ColY = PorchY + 0.16f;
	for (float CX : { -PorchW + 0.16f, -StepW - 0.05f, StepW + 0.05f, PorchW - 0.16f })
	{
		Box(StoneTrim, CX - 0.16f, CX + 0.16f, ColY - 0.16f, ColY + 0.16f, F0, F0 + 0.46f);
	}
	// Left-most column snapped at 1.9 m, inner-left snapped at 0.95 m, right two sheared right off!
	Cyl(MatWhitePaint, FVector(-PorchW + 0.16f, ColY, F0 + 0.46f), FVector(-PorchW + 0.16f, ColY, F0 + 1.85f), 0.105f);
	Cyl(MatWhitePaint, FVector(-StepW - 0.05f, ColY, F0 + 0.46f), FVector(-StepW - 0.05f, ColY, F0 + 0.92f), 0.105f);
	// Fallen broken column across the front-east porch deck & steps.
	Cyl(MatWhitePaint, FVector(1.55f, PorchY - 0.55f, F0 + 0.12f), FVector(0.35f, -0.55f, F0 + 0.14f), 0.105f);
	// Broken white balustrade fragment on the west side of the porch.
	RotBox(DarkWood, FVector(-PorchW + 0.16f, -1.05f, F0 + 0.72f), FVector(0.10f, 1.55f, 0.07f), FRotator(14.f, 0.f, 8.f));

	// =========================================================================
	// 2. JAGGED TORN-DOWN BRICK WALLS (GIANT SMASHED THROUGH FRONT-RIGHT & ROOF)
	// =========================================================================
	// Helper: jagged brick wall segment stepped in height so it looks broken by a giant blow, not cut flat.
	auto JaggedWallX = [&](float Y0, float Y1, float XStart, float StepWSeg, const TArray<float>& Heights)
	{
		for (int32 i = 0; i < Heights.Num(); ++i)
		{
			if (Heights[i] > 0.08f)
			{
				Box(MatBrick, XStart + i * StepWSeg, XStart + (i + 1) * StepWSeg + 0.01f, Y0, Y1, F0, F0 + Heights[i]);
			}
		}
	};
	auto JaggedWallY = [&](float X0, float X1, float YStart, float StepWSeg, const TArray<float>& Heights)
	{
		for (int32 i = 0; i < Heights.Num(); ++i)
		{
			if (Heights[i] > 0.08f)
			{
				Box(MatBrick, X0, X1, YStart + i * StepWSeg, YStart + (i + 1) * StepWSeg + 0.01f, F0, F0 + Heights[i]);
			}
		}
	};

	// Front wall (Y = 0..T): left wing jagged up to ~3.8 m (with blown-out window), massive giant breach across
	// center/right (doorway blown open!), low broken corner stump on far right (~1.6 m).
	JaggedWallX(0.f, T, -HalfW, 0.55f, { 4.2f, 3.8f, 0.9f, 0.85f, 2.7f, 2.1f, 1.2f, 0.0f });
	// Broken lintel & crooked window frame hanging in the front-left blown-out window.
	Box(StoneTrim, -4.20f, -2.74f, -0.10f, T + 0.03f, F0 + 0.79f, F0 + 0.88f);
	RotBox(MatWhitePaint, FVector(-3.45f, 0.14f, F0 + 1.55f), FVector(1.15f, 0.08f, 0.06f), FRotator(0.f, 0.f, -24.f));
	RotBox(DarkWood, FVector(-4.35f, -0.04f, F0 + 1.50f), FVector(0.36f, 0.05f, 1.32f), FRotator(0.f, 0.f, 12.f));
	// Right front wall remnant (smashed down low by the giant's swing).
	JaggedWallX(0.f, T, 1.65f, 0.56f, { 0.45f, 0.85f, 0.90f, 1.25f, 1.95f, 2.35f });

	// West wall (X = -HalfW..-HalfW+T): highest surviving wall + dramatic sheared brick chimney breast!
	JaggedWallY(-HalfW, -HalfW + T, T, 0.61f, { 4.3f, 3.6f, 1.1f, 3.2f, 4.9f, 5.4f, 5.1f, 4.4f, 2.8f, 1.4f, 3.1f, 3.5f });
	// Exterior stepped brick chimney breast (sheared off raggedly at ~6.4 m, upper stack collapsed onto west lawn!).
	Box(MatBrick, -HalfW - 0.56f, -HalfW + 0.02f, 3.15f, 4.85f, -0.60f, F1 + 0.10f);
	Box(StoneTrim, -HalfW - 0.62f, -HalfW + 0.02f, 3.10f, 4.90f, F1 + 0.04f, F1 + 0.16f);
	Box(MatBrick, -HalfW - 0.44f, -HalfW + 0.24f, 3.38f, 4.62f, F1 + 0.16f, F1 + 2.45f);
	Box(MatBrick, -HalfW - 0.44f, -HalfW + 0.24f, 3.38f, 4.05f, F1 + 2.45f, F1 + 3.05f);
	// Surviving interior brick hearth & stone slab.
	Box(StoneTrim, -HalfW + T, -HalfW + T + 0.72f, 3.15f, 4.85f, F0, F0 + 0.10f);
	Box(MatBrick, -HalfW + T, -HalfW + T + 0.48f, 3.30f, 3.65f, F0 + 0.10f, F0 + 1.22f);
	Box(MatBrick, -HalfW + T, -HalfW + T + 0.48f, 4.35f, 4.70f, F0 + 0.10f, F0 + 1.22f);
	RotBox(DarkWood, FVector(-HalfW + T + 0.30f, 4.00f, F0 + 1.24f), FVector(0.52f, 1.60f, 0.11f), FRotator(7.f, 0.f, -5.f));

	// Back wall (Y = D-T..D): jagged ruin rising toward the west corner, breached in the middle-east.
	JaggedWallX(D - T, D, -HalfW, 0.625f, { 3.7f, 3.3f, 2.4f, 1.1f, 2.8f, 2.2f, 1.5f, 0.9f, 0.7f, 1.4f, 2.3f, 2.9f, 2.1f, 1.3f, 1.8f, 2.6f });

	// East wall (X = HalfW-T..HalfW): smashed low in the middle where the giant struck, jagged corners surviving.
	JaggedWallY(HalfW - T, HalfW, T, 0.61f, { 2.4f, 1.7f, 0.85f, 0.90f, 1.4f, 0.65f, 0.55f, 1.2f, 2.1f, 2.9f, 3.4f, 2.8f });

	// Surviving lower corner quoins on all 4 corners (matching the intact house's stone detailing).
	const float QuoinH = 6.20f / 16.f;
	auto CornerQuoins = [&](float CX, float CY, float DirX, float DirY, int32 MaxCount)
	{
		for (int32 q = 0; q < MaxCount; ++q)
		{
			const float Z0 = F0 + q * QuoinH + 0.015f;
			const float Z1 = F0 + (q + 1) * QuoinH - 0.015f;
			const float Long = (q % 2 == 0) ? 0.42f : 0.26f;
			const float Short = (q % 2 == 0) ? 0.26f : 0.42f;
			const float X0 = DirX > 0.f ? CX - 0.045f : CX - Long;
			const float X1 = DirX > 0.f ? CX + Long : CX + 0.045f;
			const float Y0 = DirY > 0.f ? CY - 0.045f : CY - Short;
			const float Y1 = DirY > 0.f ? CY + Short : CY + 0.045f;
			Box(StoneTrim, X0, X1, Y0, Y1, Z0, Z1);
		}
	};
	CornerQuoins(-HalfW, 0.f, 1.f, 1.f, 10);
	CornerQuoins(HalfW, 0.f, -1.f, 1.f, 6);
	CornerQuoins(-HalfW, D, 1.f, -1.f, 9);
	CornerQuoins(HalfW, D, -1.f, -1.f, 7);

	// =========================================================================
	// 3. COLLAPSED 2ND FLOOR, SHATTERED SLATE ROOF SLABS & SPLINTERED BEAMS
	// =========================================================================
	// Half-collapsed 2nd-floor timber deck pitched diagonally down into the ground floor!
	RotBox(MatWood, FVector(-2.55f, 4.95f, F0 + 1.95f), FVector(4.4f, 4.6f, 0.20f), FRotator(16.f, 4.f, 24.f));
	// Exposed broken dark-wood floor joists jutting out of the west wall.
	RotBox(DarkWood, FVector(-3.30f, 1.80f, F1 - 0.28f), FVector(2.8f, 0.16f, 0.18f), FRotator(0.f, 6.f, 14.f));
	RotBox(DarkWood, FVector(-3.55f, 2.85f, F1 - 0.30f), FVector(2.3f, 0.16f, 0.18f), FRotator(0.f, -5.f, 18.f));
	RotBox(DarkWood, FVector(2.90f, 6.40f, F0 + 1.55f), FVector(3.4f, 0.18f, 0.18f), FRotator(-24.f, 18.f, -22.f));

	// Surviving bottom 7 steps of the broken staircase (upper half crushed by fallen roof!).
	const float HoleX0 = 2.75f;
	const float StairYStart = 6.50f;
	const float Run = (StairYStart - 2.10f) / 16.f;
	const float Rise = (F1 - F0) / 16.f;
	for (int32 i = 0; i < 7; ++i)
	{
		const float SY1 = StairYStart - i * Run;
		const float SY0 = SY1 - Run;
		const float TopZ = F0 + (i + 1) * Rise;
		Box(MatWhitePaint, HoleX0 + 0.06f, HalfW - T - 0.02f, SY0, SY1, F0, TopZ - 0.045f);
		Box(DarkWood, HoleX0 + 0.04f, HalfW - T - 0.02f, SY0 - 0.02f, SY1 + 0.02f, TopZ - 0.045f, TopZ);
	}

	// Giant-crushed dark roof slabs crashed into the house & tumbled onto the yard (matte MatRoof avoids sun glare).
	UMaterialInterface* RuinRoof = MatRoof ? MatRoof.Get() : SlateRoof;
	RotBox(RuinRoof, FVector(1.25f, 3.65f, F0 + 1.35f), FVector(4.6f, 3.4f, 0.18f), FRotator(-28.f, 14.f, -19.f));
	RotBox(RuinRoof, FVector(-0.60f, 1.30f, F0 + 0.85f), FVector(3.2f, 2.3f, 0.16f), FRotator(22.f, -26.f, 12.f));
	RotBox(RuinRoof, FVector(3.60f, -1.65f, 0.42f), FVector(2.8f, 2.1f, 0.16f), FRotator(-18.f, 31.f, -11.f));
	RotBox(RuinRoof, FVector(-3.80f, 7.60f, F0 + 0.90f), FVector(3.1f, 2.2f, 0.16f), FRotator(-19.f, -18.f, 16.f));
	// Snapped white fascia / ridge beams jutting from the wreckage.
	RotBox(MatWhitePaint, FVector(1.60f, 2.00f, F0 + 1.85f), FVector(4.8f, 0.14f, 0.22f), FRotator(-25.f, 16.f, -20.f));
	RotBox(MatWhitePaint, FVector(-1.40f, -0.90f, F0 + 0.55f), FVector(3.5f, 0.14f, 0.20f), FRotator(11.f, -38.f, 8.f));
	RotBox(DarkWood, FVector(0.20f, 4.90f, F0 + 1.05f), FVector(0.20f, 4.6f, 0.22f), FRotator(26.f, 22.f, -12.f));

	// Torn crimson rug & overturned table amidst the wreckage.
	Box(FabricRed, -3.30f, -1.00f, 2.75f, 5.20f, F0, F0 + 0.02f);
	RotBox(DarkWood, FVector(-2.10f, 3.85f, F0 + 0.42f), FVector(1.45f, 1.15f, 0.08f), FRotator(14.f, 23.f, 32.f));

	// =========================================================================
	// 4. SCATTERED RED-BRICK, LIMESTONE & CHIMNEY RUBBLE (GIANT IMPACT DEBRIS)
	// =========================================================================
	FRandomStream Rng(42791);
	auto RubbleCluster = [&](float CX, float CY, float SpreadX, float SpreadY, float BaseH, int32 Count, bool bIncludeStones)
	{
		for (int32 i = 0; i < Count; ++i)
		{
			const float RX = CX + Rng.FRandRange(-SpreadX, SpreadX);
			const float RY = CY + Rng.FRandRange(-SpreadY, SpreadY);
			const float SX = Rng.FRandRange(0.24f, 0.82f);
			const float SY = Rng.FRandRange(0.22f, 0.72f);
			const float SZ = Rng.FRandRange(0.16f, 0.52f);
			const float DistFrac = FMath::Clamp(FVector2D(RX - CX, RY - CY).Size() / FMath::Max(SpreadX, SpreadY), 0.f, 1.f);
			const float RZ = BaseH + (1.f - DistFrac) * Rng.FRandRange(0.05f, 0.55f) + SZ * 0.45f;
			const FRotator Rot(Rng.FRandRange(-32.f, 32.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-32.f, 32.f));
			const int32 Pick = Rng.RandHelper(10);
			UMaterialInterface* Mat = (Pick < 5) ? MatBrick.Get()
				: (Pick < 7) ? StoneTrim
				: (Pick == 7) ? SlateRoof
				: (Pick == 8 && bIncludeStones) ? RockMat
				: DarkWood;
			RotBox(Mat, FVector(RX, RY, RZ), FVector(SX, SY, SZ), Rot);
		}
	};

	// Heavy rubble mound inside the front-right giant breach.
	RubbleCluster(1.2f, 1.2f, 2.6f, 1.8f, F0, 26, true);
	// Blasted brick & limestone debris spilled onto the front lawn & porch.
	RubbleCluster(2.6f, -1.9f, 2.2f, 1.6f, 0.0f, 18, true);
	RubbleCluster(-2.2f, -2.1f, 1.6f, 1.2f, 0.0f, 10, false);
	// Collapsed upper chimney brick & chimney pot pile outside the west wall.
	RubbleCluster(-HalfW - 1.3f, 4.1f, 1.3f, 1.8f, 0.0f, 18, false);
	Cyl(StoneDark, FVector(-HalfW - 1.85f, 3.40f, 0.18f), FVector(-HalfW - 1.40f, 3.75f, 0.24f), 0.13f);
	// East-side smashed wall rubble spilled outward.
	RubbleCluster(HalfW + 1.1f, 3.2f, 1.4f, 2.4f, 0.0f, 16, true);
	// Interior back-center collapsed masonry pile.
	RubbleCluster(-0.4f, 5.6f, 2.4f, 1.6f, F0, 18, false);

	// Faint dying ember glow in the ruined fireplace hearth.
	UPointLightComponent* Ember = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	Ember->SetupAttachment(Root);
	Ember->SetWorldLocation(ToWorld(-HalfW + T + 0.45f, 4.0f, F0 + 0.55f));
	Ember->SetMobility(EComponentMobility::Movable);
	Ember->SetIntensityUnits(ELightUnits::Candelas);
	Ember->SetIntensity(4.5f);
	Ember->SetAttenuationRadius(320.f);
	Ember->SetLightColor(FLinearColor(1.f, 0.42f, 0.14f));
	Ember->SetCastShadows(false);
	Ember->RegisterComponent();
	HouseComponents.Add(Ember);
}
