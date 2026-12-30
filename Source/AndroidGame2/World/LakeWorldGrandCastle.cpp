// GRAND CASTLE (Survival Map):
//   - COMPLETE Floors 1, 2, 3, 4 & 5 (FINAL INTERIOR FLOOR — all 4 parts each = 81,920 m², 180 interconnected torchlit halls)
//   - OPEN-AIR GRAND CASTLE ROOFTOP (128 x 128 m = 16,384 m² crenellated battlement deck at Z = 33.50 m, open golden-hour sky)
//     connected by ALL 20 open double-height switchback staircases (4 F1->F2 + 4 F2->F3 + 4 F3->F4 + 4 F4->F5 + 4 F5->Rooftop)!
//   - Total walkable castle footprint: 98,304 m² (zero gated dead-end stairs!).
//
// Built 100% from existing in-game materials and meshes (zero new downloaded textures):
//   - Outer fortress curtain walls & Part-4 expansion seams: M_LakeCastleStone (mossy stone wall photo)
//   - Interior hall partitions: MI_CastleStone + MI_CastleStoneTrim (columns, arches, cornices, window sills, dais)
//   - Floors: MI_CastleCobbleStone; vaulted ceilings & hearths: MI_CastleStoneDark; beams/tables/bookshelves/gates: MI_CastleWood
//   - Grand staircases: MI_CastleRailStone balustrades + MI_CastleCobbleStone treads + wrought-iron balusters
//   - Torches, braziers & hearths: MI_CastleIronMetal + SM_CastleBrazier + animated M_Flame
//   - No lamps at all: what the torches light was worked out beforehand (World/BakedLight.h, tools/bake-light.sh)

#include "World/LakeWorld.h"
#include "World/GrandCastleLayout.h"
#include "World/CastleTorches.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace GrandCastleBuildLocal
{
	using namespace GrandCastleLayout;

	constexpr float CM = 100.f;
	constexpr float DefaultTileW = 4.2f;
	constexpr float DefaultTileH = 3.2f;

	struct FGrandMeshBuilder
	{
		FVector OriginCm = FVector::ZeroVector;
		float TileW = DefaultTileW;
		float TileH = DefaultTileH;

		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> T;

		FVector Pt(float X, float Y, float Z) const { return OriginCm + FVector(X * CM, Y * CM, Z * CM); }

		void AddTri(const FVector& A, const FVector& B, const FVector& C,
			const FVector2D& UVA, const FVector2D& UVB, const FVector2D& UVC, const FVector& OutN)
		{
			const FVector UnitN = OutN.GetSafeNormal();
			if (UnitN.IsNearlyZero())
			{
				return;
			}
			const int32 Base = V.Num();
			if (FVector::DotProduct(FVector::CrossProduct(B - A, C - A), UnitN) > 0.f)
			{
				V.Append({ A, C, B });
				UV.Append({ UVA, UVC, UVB });
			}
			else
			{
				V.Append({ A, B, C });
				UV.Append({ UVA, UVB, UVC });
			}
			N.Append({ UnitN, UnitN, UnitN });
			T.Append({ Base, Base + 1, Base + 2 });
		}

		void AddQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
			const FVector2D& UVA, const FVector2D& UVB, const FVector2D& UVC, const FVector2D& UVD, const FVector& OutN)
		{
			AddTri(A, B, C, UVA, UVB, UVC, OutN);
			AddTri(A, C, D, UVA, UVC, UVD, OutN);
		}

		void AddBox(float X0, float X1, float Y0, float Y1, float Z0, float Z1,
			bool bSkipPosX = false, bool bSkipNegX = false, bool bSkipPosY = false, bool bSkipNegY = false,
			bool bSkipTop = false, bool bSkipBot = false)
		{
			if (X1 - X0 < 0.004f || Y1 - Y0 < 0.004f || Z1 - Z0 < 0.004f)
			{
				return;
			}
			const FVector P000 = Pt(X0, Y0, Z0), P100 = Pt(X1, Y0, Z0);
			const FVector P010 = Pt(X0, Y1, Z0), P110 = Pt(X1, Y1, Z0);
			const FVector P001 = Pt(X0, Y0, Z1), P101 = Pt(X1, Y0, Z1);
			const FVector P011 = Pt(X0, Y1, Z1), P111 = Pt(X1, Y1, Z1);

			const float UX0 = X0 / TileW, UX1 = X1 / TileW;
			const float UY0 = Y0 / TileW, UY1 = Y1 / TileW;
			const float VZ0 = -Z0 / TileH, VZ1 = -Z1 / TileH;

			if (!bSkipPosY) { AddQuad(P010, P110, P111, P011, { UX0, VZ0 }, { UX1, VZ0 }, { UX1, VZ1 }, { UX0, VZ1 }, FVector(0, 1, 0)); }
			if (!bSkipNegY) { AddQuad(P100, P000, P001, P101, { -UX1, VZ0 }, { -UX0, VZ0 }, { -UX0, VZ1 }, { -UX1, VZ1 }, FVector(0, -1, 0)); }
			if (!bSkipPosX) { AddQuad(P110, P100, P101, P111, { -UY1, VZ0 }, { -UY0, VZ0 }, { -UY0, VZ1 }, { -UY1, VZ1 }, FVector(1, 0, 0)); }
			if (!bSkipNegX) { AddQuad(P000, P010, P011, P001, { UY0, VZ0 }, { UY1, VZ0 }, { UY1, VZ1 }, { UY0, VZ1 }, FVector(-1, 0, 0)); }
			if (!bSkipTop)  { AddQuad(P001, P101, P111, P011, { UX0, Y0 / TileH }, { UX1, Y0 / TileH }, { UX1, Y1 / TileH }, { UX0, Y1 / TileH }, FVector::UpVector); }
			if (!bSkipBot)  { AddQuad(P010, P110, P100, P000, { UX0, Y1 / TileH }, { UX1, Y1 / TileH }, { UX1, Y0 / TileH }, { UX0, Y0 / TileH }, FVector::DownVector); }
		}

		void AddPrism(float CX, float CY, float Radius, float Z0, float Z1, int32 Sides, float AngleOffsetRad = 0.f,
			bool bTopCap = true, bool bBotCap = false)
		{
			const float Circumference = UE_TWO_PI * Radius;
			const float TilesAround = float(FMath::Max(2, FMath::RoundToInt(Circumference / TileW)));
			const float V0 = -Z0 / TileH, V1 = -Z1 / TileH;
			for (int32 i = 0; i < Sides; ++i)
			{
				const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
				const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
				const FVector P0 = Pt(CX + FMath::Cos(A0) * Radius, CY + FMath::Sin(A0) * Radius, Z0);
				const FVector P1 = Pt(CX + FMath::Cos(A1) * Radius, CY + FMath::Sin(A1) * Radius, Z0);
				const FVector P2 = Pt(CX + FMath::Cos(A0) * Radius, CY + FMath::Sin(A0) * Radius, Z1);
				const FVector P3 = Pt(CX + FMath::Cos(A1) * Radius, CY + FMath::Sin(A1) * Radius, Z1);
				const float AMid = (A0 + A1) * 0.5f;
				const FVector OutN(FMath::Cos(AMid), FMath::Sin(AMid), 0.f);
				const float U0 = TilesAround * float(i) / Sides;
				const float U1 = TilesAround * float(i + 1) / Sides;
				AddQuad(P0, P1, P3, P2, { U0, V0 }, { U1, V0 }, { U1, V1 }, { U0, V1 }, OutN);
			}
			if (bTopCap)
			{
				const FVector Center = Pt(CX, CY, Z1);
				const FVector2D UVC(CX / TileW, CY / TileH);
				for (int32 i = 0; i < Sides; ++i)
				{
					const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
					const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
					const float X0 = CX + FMath::Cos(A0) * Radius, Y0 = CY + FMath::Sin(A0) * Radius;
					const float X1 = CX + FMath::Cos(A1) * Radius, Y1 = CY + FMath::Sin(A1) * Radius;
					AddTri(Center, Pt(X0, Y0, Z1), Pt(X1, Y1, Z1), UVC, { X0 / TileW, Y0 / TileH }, { X1 / TileW, Y1 / TileH }, FVector::UpVector);
				}
			}
			if (bBotCap)
			{
				const FVector Center = Pt(CX, CY, Z0);
				const FVector2D UVC(CX / TileW, CY / TileH);
				for (int32 i = 0; i < Sides; ++i)
				{
					const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
					const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
					const float X0 = CX + FMath::Cos(A0) * Radius, Y0 = CY + FMath::Sin(A0) * Radius;
					const float X1 = CX + FMath::Cos(A1) * Radius, Y1 = CY + FMath::Sin(A1) * Radius;
					AddTri(Center, Pt(X1, Y1, Z0), Pt(X0, Y0, Z0), UVC, { X1 / TileW, Y1 / TileH }, { X0 / TileW, Y0 / TileH }, FVector::DownVector);
				}
			}
		}

		void AddPointedArchSpandrel(bool bAlongX, float F0, float F1, float A0, float A1, float SpringZ, float ApexZ, float TopZ, int32 Segs = 10)
		{
			const float MidA = (A0 + A1) * 0.5f;
			const float HalfSpan = (A1 - A0) * 0.5f;
			const float ArchH = FMath::Max(ApexZ - SpringZ, 0.05f);
			if (HalfSpan < 0.05f || TopZ <= SpringZ + 0.02f)
			{
				return;
			}
			auto MakeP = [&](float A, float F, float Z) { return bAlongX ? Pt(A, F, Z) : Pt(F, A, Z); };
			auto CurveZ = [&](float A) -> float
			{
				const float S = FMath::Clamp(FMath::Abs(A - MidA) / HalfSpan, 0.f, 1.f);
				const float U = (S + 0.5f) / 1.5f;
				const float Arc = FMath::Sqrt(FMath::Max(0.f, 1.f - U * U));
				const float Arc0 = FMath::Sqrt(1.f - (0.5f / 1.5f) * (0.5f / 1.5f));
				return SpringZ + ArchH * (Arc / Arc0);
			};

			const FVector NPos = bAlongX ? FVector(0, 1, 0) : FVector(1, 0, 0);
			const FVector NNeg = -NPos;
			for (int32 i = 0; i < Segs; ++i)
			{
				const float X0 = FMath::Lerp(A0, A1, float(i) / Segs);
				const float X1 = FMath::Lerp(A0, A1, float(i + 1) / Segs);
				const float Z0 = CurveZ(X0);
				const float Z1 = CurveZ(X1);
				const float U0 = X0 / TileW, U1 = X1 / TileW;
				const float VTop = -TopZ / TileH, V0 = -Z0 / TileH, V1 = -Z1 / TileH;

				AddQuad(MakeP(X0, F1, Z0), MakeP(X1, F1, Z1), MakeP(X1, F1, TopZ), MakeP(X0, F1, TopZ),
					{ U0, V0 }, { U1, V1 }, { U1, VTop }, { U0, VTop }, NPos);
				AddQuad(MakeP(X1, F0, Z1), MakeP(X0, F0, Z0), MakeP(X0, F0, TopZ), MakeP(X1, F0, TopZ),
					{ -U1, V1 }, { -U0, V0 }, { -U0, VTop }, { -U1, VTop }, NNeg);

				const FVector SegDir = (MakeP(X1, F0, Z1) - MakeP(X0, F0, Z0)).GetSafeNormal();
				const FVector ThickDir = (MakeP(X0, F1, Z0) - MakeP(X0, F0, Z0)).GetSafeNormal();
				FVector SoffitN = FVector::CrossProduct(SegDir, ThickDir).GetSafeNormal();
				if (SoffitN.Z > 0.f) { SoffitN = -SoffitN; }
				const float VF0 = F0 / TileW, VF1 = F1 / TileW;
				AddQuad(MakeP(X0, F0, Z0), MakeP(X1, F0, Z1), MakeP(X1, F1, Z1), MakeP(X0, F1, Z0),
					{ U0, VF0 }, { U1, VF0 }, { U1, VF1 }, { U0, VF1 }, SoffitN);
			}
		}

		void AddSlopedBeam(const FVector& P0, const FVector& P1, const FVector2D& SideDir, float HalfW, float ZBot, float ZTop)
		{
			const FVector Delta = P1 - P0;
			const float Len = Delta.Size();
			if (Len < 0.005f || HalfW < 0.002f || ZTop - ZBot < 0.002f) { return; }
			const FVector R(SideDir.X * HalfW, SideDir.Y * HalfW, 0.f);
			const FVector A0 = Pt(P0.X - R.X, P0.Y - R.Y, P0.Z + ZBot);
			const FVector A1 = Pt(P0.X + R.X, P0.Y + R.Y, P0.Z + ZBot);
			const FVector A2 = Pt(P0.X + R.X, P0.Y + R.Y, P0.Z + ZTop);
			const FVector A3 = Pt(P0.X - R.X, P0.Y - R.Y, P0.Z + ZTop);
			const FVector B0 = Pt(P1.X - R.X, P1.Y - R.Y, P1.Z + ZBot);
			const FVector B1 = Pt(P1.X + R.X, P1.Y + R.Y, P1.Z + ZBot);
			const FVector B2 = Pt(P1.X + R.X, P1.Y + R.Y, P1.Z + ZTop);
			const FVector B3 = Pt(P1.X - R.X, P1.Y - R.Y, P1.Z + ZTop);

			const FVector WRight(SideDir.X, SideDir.Y, 0.f);
			const FVector2D HDir = FVector2D(Delta.X, Delta.Y).GetSafeNormal();
			const FVector WEnd(HDir.X, HDir.Y, 0.f);
			FVector WTop = FVector::CrossProduct(WRight, Delta).GetSafeNormal();
			if (WTop.Z < 0.f) { WTop = -WTop; }
			const float ULen = Len / TileW, VH = (ZTop - ZBot) / TileH, UW = (2.f * HalfW) / TileW;

			AddQuad(A1, B1, B2, A2, { 0, 0 }, { ULen, 0 }, { ULen, VH }, { 0, VH }, WRight);
			AddQuad(B0, A0, A3, B3, { 0, 0 }, { ULen, 0 }, { ULen, VH }, { 0, VH }, -WRight);
			AddQuad(A3, A2, B2, B3, { 0, 0 }, { UW, 0 }, { UW, ULen }, { 0, ULen }, WTop);
			AddQuad(A0, B0, B1, A1, { 0, 0 }, { ULen, 0 }, { ULen, UW }, { 0, UW }, -WTop);
			AddQuad(A0, A1, A2, A3, { 0, 0 }, { UW, 0 }, { UW, VH }, { 0, VH }, -WEnd);
			AddQuad(B1, B0, B3, B2, { 0, 0 }, { UW, 0 }, { UW, VH }, { 0, VH }, WEnd);
		}

		UProceduralMeshComponent* Commit(AActor* Owner, USceneComponent* Root, UMaterialInterface* Mat, bool bCollide, bool bSunlit = false) const
		{
			if (V.Num() == 0) { return nullptr; }
			UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
			PMC->SetupAttachment(Root);
			PMC->bUseAsyncCooking = false;
			PMC->SetMobility(EComponentMobility::Static);
			PMC->SetCastShadow(false);
			PMC->SetLightingChannels(bSunlit, !bSunlit, false); // channel 1 = indoor baked torch light; channel 0 = sunlit open-air rooftop
			if (bCollide)
			{
				PMC->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			}
			else
			{
				PMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			PMC->CreateMeshSection(0, V, T, N, UV, TArray<FColor>(), TArray<FProcMeshTangent>(), bCollide);
			if (Mat) { PMC->SetMaterial(0, Mat); }
			PMC->RegisterComponent();
			return PMC;
		}
	};

	struct FWallOpening
	{
		float A0, A1;
		float Z0, SpringZ, ApexZ;
	};

	struct FRoomBuilders
	{
		FGrandMeshBuilder OuterStone;      // M_LakeCastleStone (outer curtain & Part-4 seam walls)
		FGrandMeshBuilder InnerStone;      // MI_CastleStone (interior hall partitions)
		FGrandMeshBuilder Floor;           // MI_CastleCobbleStone
		FGrandMeshBuilder CeilingDark;     // MI_CastleStoneDark (vaulted ceilings, dark plinths, hearths)
		FGrandMeshBuilder Trim;            // MI_CastleStoneTrim (baseboards, pilasters, arches, dais, altars)
		FGrandMeshBuilder RailStone;       // MI_CastleRailStone (grand staircase cheeks & balustrades)
		FGrandMeshBuilder Wood;            // MI_CastleWood (ceiling beams, tables, pews, bookshelves, gates, barrels)
		FGrandMeshBuilder Iron;            // MI_CastleIronMetal (torch sconces, portcullises, window bars, straps)
		FGrandMeshBuilder Gold;            // MI_CastleGoldMetal (throne/treasury/chapel gilded accents)
		FGrandMeshBuilder Crimson;         // MI_CastleBannerRed (royal throne upholstery)
		FGrandMeshBuilder Embers;          // M_Emissive (glowing coals inside braziers, torches, hearths, forge)
		FGrandMeshBuilder DecorativeNoCol; // non-colliding upper cornices
	};
}

void ALakeWorld::BuildGrandCastle()
{
	using namespace GrandCastleLayout;
	using namespace GrandCastleBuildLocal;

	const FVector Origin = GetActorLocation();
	const TArray<FRoomSpec>& AllRooms = Rooms();
	const int32 NumRooms = AllRooms.Num();
	// Cells of 0.5 m, 12 to a storey, their edges on the walls' faces and the floors.
	UseBakedLight(TEXT("GrandCastle"), FVector(MinX, MinY, FloorZ(0) - 0.55f), FVector(MaxX - MinX, MaxY - MinY, NumFloors * StoreyHeight + 0.55f), FVector(0.5f, 0.5f, StoreyHeight / 12.f), 0.08f); // (dim and warm: the user's wish)
	auto Lit = [&](UMaterialInterface* Mat) -> UMaterialInterface* { return Mat ? Torchlit(Mat, Mat->GetName() + TEXT("_Torchlit")) : nullptr; };

	// 100% existing in-game materials ONLY (zero new downloaded textures!)
	// ... in the versions lit by the baked torch light.
	UMaterialInterface* const MossStone    = Lit(MatLakeCastleStone ? MatLakeCastleStone.Get() : MatCastleStone.Get());
	UMaterialInterface* const AshlarStone  = MatCastleStone ? Lit(MatCastleStone) : MossStone;
	UMaterialInterface* const TrimStone    = MatCastleStoneTrim ? Lit(MatCastleStoneTrim) : AshlarStone;
	UMaterialInterface* const DarkStone    = MatCastleStoneDark ? Lit(MatCastleStoneDark) : AshlarStone;
	UMaterialInterface* const CobbleFloor  = MatCastleCobble ? Lit(MatCastleCobble) : AshlarStone;
	UMaterialInterface* const RailStoneMat = MatCastleRailStone ? Lit(MatCastleRailStone) : DarkStone;
	UMaterialInterface* const OakWood      = MatCastleWood ? Lit(MatCastleWood) : DarkStone;
	UMaterialInterface* const WroughtIron  = MatCastleIron ? Lit(MatCastleIron) : DarkStone;
	UMaterialInterface* const GoldMetal    = MatCastleGold ? Lit(MatCastleGold) : TrimStone;
	UMaterialInterface* const BannerRed    = Lit(MatCastleBannerRed);
	UMaterialInterface* const BannerBlue   = Lit(MatCastleBannerBlue);

	UMaterialInterface* const EmissiveBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInstanceDynamic* EmberMat = nullptr;
	if (EmissiveBase)
	{
		EmberMat = UMaterialInstanceDynamic::Create(EmissiveBase, this);
		// Rich glowing burning-coal orange-red (stays saturated in mobile HDR without blowing out to white).
		EmberMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(2.2f, 0.38f, 0.03f, 1.f));
	}

	// Deep solid royal-crimson velvet for the Throne Chair upholstery (avoids stretched banner border UVs on boxes).
	UMaterialInterface* ThroneVelvet = BannerRed;
	if (UMaterialInstanceDynamic* Velvet = MatCastleWood ? Torchlit(MatCastleWood, TEXT("ThroneVelvet_Torchlit")) : nullptr)
	{
		for (const TCHAR* Param : { TEXT("TintA"), TEXT("TintB") })
		{
			Velvet->SetVectorParameterValue(Param, FLinearColor(6.f, 0.4f, 0.45f, 1.f));
		}
		ThroneVelvet = Velvet;
	}

	TArray<FRoomBuilders> RB;
	RB.SetNum(NumRooms);
	for (int32 r = 0; r < NumRooms; ++r)
	{
		auto InitB = [&](FGrandMeshBuilder& B, float TW, float TH) { B.OriginCm = Origin; B.TileW = TW; B.TileH = TH; };
		InitB(RB[r].OuterStone,      4.2f, 3.2f);
		InitB(RB[r].InnerStone,      4.6f, 3.6f);
		InitB(RB[r].Floor,           3.0f, 3.0f);
		InitB(RB[r].CeilingDark,     3.5f, 3.5f);
		InitB(RB[r].Trim,            3.0f, 2.6f);
		InitB(RB[r].RailStone,       2.6f, 2.2f);
		InitB(RB[r].Wood,            2.4f, 2.0f);
		InitB(RB[r].Iron,            1.5f, 1.5f);
		InitB(RB[r].Gold,            1.5f, 1.5f);
		InitB(RB[r].Crimson,         2.0f, 2.0f);
		InitB(RB[r].Embers,          1.0f, 1.0f);
		InitB(RB[r].DecorativeNoCol, 3.0f, 2.6f);
	}

	// Per-room ISM helper (RoomId < 0 => sunlit open-air Rooftop channel 0; RoomId >= 0 => indoor baked torch light channel 1!)
	TMap<FString, UInstancedStaticMeshComponent*> RoomISMs;
	auto AddRoomMesh = [&](int32 RoomId, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& AtM, const FVector& Scale, float YawDeg, bool bCollide, bool bSunlit = false)
	{
		if (!Mesh) { return; }
		const FString Key = FString::Printf(TEXT("GC_R%d_%s_%s_%d_%d"), RoomId, *Mesh->GetName(), Mat ? *Mat->GetName() : TEXT("None"), bCollide ? 1 : 0, bSunlit ? 1 : 0);
		UInstancedStaticMeshComponent*& ISM = RoomISMs.FindOrAdd(Key);
		if (!ISM)
		{
			ISM = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
			ISM->SetupAttachment(Root);
			ISM->SetStaticMesh(Mesh);
			if (Mat) { ISM->SetMaterial(0, Mat); }
			ISM->SetMobility(EComponentMobility::Static);
			ISM->SetCastShadow(false);
			ISM->SetLightingChannels(bSunlit, !bSunlit, false);
			if (bCollide) { ISM->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName); }
			else { ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
			ISM->RegisterComponent();
			Generated.Add(ISM);
		}
		ISM->AddInstance(FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(YawDeg)), Origin + AtM * CM, Scale), true);
	};

	auto AddArchedWallRun = [](FGrandMeshBuilder& WallB, bool bAlongX, float F0, float F1, float A0, float A1,
		float Z0, float Z1, TArray<FWallOpening> Openings, bool bSkipNegFixed = false, bool bSkipPosFixed = false)
	{
		auto Box = [&](float PA0, float PA1, float PZ0, float PZ1)
		{
			if (PA1 - PA0 < 0.005f || PZ1 - PZ0 < 0.005f) { return; }
			if (bAlongX) { WallB.AddBox(PA0, PA1, F0, F1, PZ0, PZ1, false, false, bSkipPosFixed, bSkipNegFixed, true, true); }
			else         { WallB.AddBox(F0, F1, PA0, PA1, PZ0, PZ1, bSkipPosFixed, bSkipNegFixed, false, false, true, true); }
		};
		Openings.Sort([](const FWallOpening& L, const FWallOpening& R) { return L.A0 < R.A0; });
		float Cursor = A0;
		for (const FWallOpening& O : Openings)
		{
			const float C0 = FMath::Clamp(O.A0, A0, A1);
			const float C1 = FMath::Clamp(O.A1, A0, A1);
			if (C1 - C0 < 0.05f) { continue; }
			Box(Cursor, C0, Z0, Z1);
			if (O.Z0 > Z0 + 0.02f) { Box(C0, C1, Z0, O.Z0); }
			if (O.ApexZ < Z1 - 0.02f) { Box(C0, C1, O.ApexZ, Z1); }
			WallB.AddPointedArchSpandrel(bAlongX, F0, F1, C0, C1, O.SpringZ, O.ApexZ, O.ApexZ, 10);
			Cursor = C1;
		}
		Box(Cursor, A1, Z0, Z1);
	};

	// =========================================================================
	// 1. FLOORS, CEILINGS, OAK BEAMS & CORNICES ACROSS ALL 180 ROOMS (FLOORS 1-5 FULL)
	// =========================================================================
	auto AddSlabWithOptionalHole = [](FGrandMeshBuilder& Target, float X0, float X1, float Y0, float Y1, float Z0, float Z1,
		bool bSkipTop, bool bSkipBot, bool bHasHole, const FBox2D& Hole)
	{
		if (!bHasHole)
		{
			Target.AddBox(X0, X1, Y0, Y1, Z0, Z1, false, false, false, false, bSkipTop, bSkipBot);
			return;
		}
		const float HX0 = FMath::Clamp(float(Hole.Min.X), X0, X1);
		const float HX1 = FMath::Clamp(float(Hole.Max.X), X0, X1);
		const float HY0 = FMath::Clamp(float(Hole.Min.Y), Y0, Y1);
		const float HY1 = FMath::Clamp(float(Hole.Max.Y), Y0, Y1);
		if (HX0 - X0 > 0.05f) { Target.AddBox(X0,  HX0, Y0,  Y1,  Z0, Z1, false, false, false, false, bSkipTop, bSkipBot); }
		if (X1 - HX1 > 0.05f) { Target.AddBox(HX1, X1,  Y0,  Y1,  Z0, Z1, false, false, false, false, bSkipTop, bSkipBot); }
		if (HY0 - Y0 > 0.05f) { Target.AddBox(HX0, HX1, Y0,  HY0, Z0, Z1, false, false, false, false, bSkipTop, bSkipBot); }
		if (Y1 - HY1 > 0.05f) { Target.AddBox(HX0, HX1, HY1, Y1,  Z0, Z1, false, false, false, false, bSkipTop, bSkipBot); }
	};

	for (const FRoomSpec& R : AllRooms)
	{
		FRoomBuilders& B = RB[R.Id];
		const float FZ = R.BaseFloorZ();
		const float CZ = R.TopCeilingZ();
		// Split every 50 cm inter-floor slab cleanly at its midplane so lower ceiling and upper floor
		// (including Floor 5's ceiling meeting the sunlit Rooftop deck at Z = 33.25 m!) have zero coplanar Z-fighting!
		const float FloorBotZ = (R.Floor == 0) ? (FZ - FloorSlab) : (FZ - FloorSlab * 0.5f);
		const float CeilTopZ = CZ + FloorSlab * 0.5f;

		FBox2D FloorHole(ForceInit), CeilHole(ForceInit);
		const bool bHasFloorHole = GetStairHoleForRoom(R.Id, true, FloorHole);
		const bool bHasCeilHole = GetStairHoleForRoom(R.Id, false, CeilHole);

		AddSlabWithOptionalHole(B.Floor, R.X0 - 0.02f, R.X1 + 0.02f, R.Y0 - 0.02f, R.Y1 + 0.02f, FloorBotZ, FZ, false, true, bHasFloorHole, FloorHole);
		AddSlabWithOptionalHole(B.CeilingDark, R.X0 - 0.02f, R.X1 + 0.02f, R.Y0 - 0.02f, R.Y1 + 0.02f, CZ, CeilTopZ, true, false, bHasCeilHole, CeilHole);

		// Heavy dark oak ceiling trusses (clipped around any open stairwell well!)
		const int32 BeamsX = (R.X1 - R.X0 > 19.f) ? 4 : 3;
		for (int32 i = 1; i <= BeamsX; ++i)
		{
			const float BX = FMath::Lerp(R.X0, R.X1, float(i) / float(BeamsX + 1));
			if (bHasCeilHole && BX > float(CeilHole.Min.X) - 0.25f && BX < float(CeilHole.Max.X) + 0.25f)
			{
				if (float(CeilHole.Min.Y) - R.Y0 > 0.35f)
				{
					B.Wood.AddBox(BX - 0.22f, BX + 0.22f, R.Y0 + 0.02f, float(CeilHole.Min.Y) - 0.02f, CZ - 0.42f, CZ - 0.01f, false, false, false, false, true, false);
				}
				if (R.Y1 - float(CeilHole.Max.Y) > 0.35f)
				{
					B.Wood.AddBox(BX - 0.22f, BX + 0.22f, float(CeilHole.Max.Y) + 0.02f, R.Y1 - 0.02f, CZ - 0.42f, CZ - 0.01f, false, false, false, false, true, false);
				}
			}
			else
			{
				B.Wood.AddBox(BX - 0.22f, BX + 0.22f, R.Y0 + 0.02f, R.Y1 - 0.02f, CZ - 0.42f, CZ - 0.01f, false, false, false, false, true, false);
			}
		}
		for (int32 j = 1; j <= 2; ++j)
		{
			const float BY = FMath::Lerp(R.Y0, R.Y1, float(j) / 3.f);
			if (bHasCeilHole && BY > float(CeilHole.Min.Y) - 0.25f && BY < float(CeilHole.Max.Y) + 0.25f)
			{
				if (float(CeilHole.Min.X) - R.X0 > 0.35f)
				{
					B.Wood.AddBox(R.X0 + 0.02f, float(CeilHole.Min.X) - 0.02f, BY - 0.18f, BY + 0.18f, CZ - 0.30f, CZ - 0.01f, false, false, false, false, true, false);
				}
				if (R.X1 - float(CeilHole.Max.X) > 0.35f)
				{
					B.Wood.AddBox(float(CeilHole.Max.X) + 0.02f, R.X1 - 0.02f, BY - 0.18f, BY + 0.18f, CZ - 0.30f, CZ - 0.01f, false, false, false, false, true, false);
				}
			}
			else
			{
				B.Wood.AddBox(R.X0 + 0.02f, R.X1 - 0.02f, BY - 0.18f, BY + 0.18f, CZ - 0.30f, CZ - 0.01f, false, false, false, false, true, false);
			}
		}
		// Upper perimeter cornice molding (16 cm proud, clipped cleanly around any stairwell well on ALL 4 walls!)
		const float CZ0 = CZ - 0.26f, CZ1 = CZ - 0.01f;
		if (bHasCeilHole && float(CeilHole.Min.X) <= R.X0 + 0.25f)
		{
			if (float(CeilHole.Min.Y) - R.Y0 > 0.35f) { B.DecorativeNoCol.AddBox(R.X0 + 0.01f, R.X0 + 0.17f, R.Y0 + 0.17f, float(CeilHole.Min.Y) - 0.02f, CZ0, CZ1); }
			if (R.Y1 - float(CeilHole.Max.Y) > 0.35f) { B.DecorativeNoCol.AddBox(R.X0 + 0.01f, R.X0 + 0.17f, float(CeilHole.Max.Y) + 0.02f, R.Y1 - 0.17f, CZ0, CZ1); }
		}
		else
		{
			B.DecorativeNoCol.AddBox(R.X0 + 0.01f, R.X0 + 0.17f, R.Y0 + 0.17f, R.Y1 - 0.17f, CZ0, CZ1);
		}
		if (bHasCeilHole && float(CeilHole.Max.X) >= R.X1 - 0.25f)
		{
			if (float(CeilHole.Min.Y) - R.Y0 > 0.35f) { B.DecorativeNoCol.AddBox(R.X1 - 0.17f, R.X1 - 0.01f, R.Y0 + 0.17f, float(CeilHole.Min.Y) - 0.02f, CZ0, CZ1); }
			if (R.Y1 - float(CeilHole.Max.Y) > 0.35f) { B.DecorativeNoCol.AddBox(R.X1 - 0.17f, R.X1 - 0.01f, float(CeilHole.Max.Y) + 0.02f, R.Y1 - 0.17f, CZ0, CZ1); }
		}
		else
		{
			B.DecorativeNoCol.AddBox(R.X1 - 0.17f, R.X1 - 0.01f, R.Y0 + 0.17f, R.Y1 - 0.17f, CZ0, CZ1);
		}
		if (bHasCeilHole && float(CeilHole.Min.Y) <= R.Y0 + 0.25f)
		{
			if (float(CeilHole.Min.X) - R.X0 > 0.35f) { B.DecorativeNoCol.AddBox(R.X0 + 0.01f, float(CeilHole.Min.X) - 0.02f, R.Y0 + 0.01f, R.Y0 + 0.17f, CZ0, CZ1); }
			if (R.X1 - float(CeilHole.Max.X) > 0.35f) { B.DecorativeNoCol.AddBox(float(CeilHole.Max.X) + 0.02f, R.X1 - 0.01f, R.Y0 + 0.01f, R.Y0 + 0.17f, CZ0, CZ1); }
		}
		else
		{
			B.DecorativeNoCol.AddBox(R.X0 + 0.01f, R.X1 - 0.01f, R.Y0 + 0.01f, R.Y0 + 0.17f, CZ0, CZ1);
		}
		if (bHasCeilHole && float(CeilHole.Max.Y) >= R.Y1 - 0.25f)
		{
			if (float(CeilHole.Min.X) - R.X0 > 0.35f) { B.DecorativeNoCol.AddBox(R.X0 + 0.01f, float(CeilHole.Min.X) - 0.02f, R.Y1 - 0.17f, R.Y1 - 0.01f, CZ0, CZ1); }
			if (R.X1 - float(CeilHole.Max.X) > 0.35f) { B.DecorativeNoCol.AddBox(float(CeilHole.Max.X) + 0.02f, R.X1 - 0.01f, R.Y1 - 0.17f, R.Y1 - 0.01f, CZ0, CZ1); }
		}
		else
		{
			B.DecorativeNoCol.AddBox(R.X0 + 0.01f, R.X1 - 0.01f, R.Y1 - 0.17f, R.Y1 - 0.01f, CZ0, CZ1);
		}
	}

	// Seamless doorway cobble floor thresholds across all interior partition passages on every built floor
	for (const FDoorway& D : Doorways())
	{
		FRoomBuilders& B = RB[D.RoomA];
		const float FZ = FloorZ(D.Floor);
		const float BotZ = (D.Floor == 0) ? (FZ - FloorSlab) : (FZ - FloorSlab * 0.5f);
		if (D.bAlongX)
		{
			B.Floor.AddBox(D.SpanMin - 0.02f, D.SpanMax + 0.02f, D.WallMin - 0.02f, D.WallMax + 0.02f, BotZ, FZ);
		}
		else
		{
			B.Floor.AddBox(D.WallMin - 0.02f, D.WallMax + 0.02f, D.SpanMin - 0.02f, D.SpanMax + 0.02f, BotZ, FZ);
		}
	}

	// =========================================================================
	// 2. DATA-DRIVEN PERIMETER WALLS (OUTER CURTAINS + FLOOR-2 EXPANSION SEAMS)
	// =========================================================================
	auto BuildPerimeterEdge = [&](int32 RoomId, EWallSide Side, bool bAlongX, float WallF0, float WallF1, float A0, float A1, float InwardSign)
	{
		const FRoomSpec& R = Room(RoomId);
		FRoomBuilders& B = RB[RoomId];
		const float FZ = R.BaseFloorZ();
		const float CZ = R.TopCeilingZ();
		const float BackBotZ = (R.Floor == 0) ? (FZ - FloorSlab) : (FZ - FloorSlab * 0.5f);
		const float BackTopZ = CZ + FloorSlab * 0.5f; // meets upper storey / rooftop parapet cleanly at midplane!

		const float WallThick = FMath::Abs(WallF1 - WallF0);
		const float RecessDepth = FMath::Min(0.70f, WallThick * 0.58f);
		const float InnerFace = (InwardSign > 0.f) ? WallF1 : WallF0;
		const float MidFace = InnerFace - InwardSign * RecessDepth;
		const float BackF0 = (InwardSign > 0.f) ? WallF0 : MidFace;
		const float BackF1 = (InwardSign > 0.f) ? MidFace : WallF1;
		const float FrontF0 = (InwardSign > 0.f) ? MidFace : WallF0;
		const float FrontF1 = (InwardSign > 0.f) ? WallF1 : MidFace;

		// Solid backing shell seals the castle completely airtight
		if (bAlongX) { B.CeilingDark.AddBox(A0, A1, BackF0, BackF1, BackBotZ, BackTopZ); }
		else         { B.CeilingDark.AddBox(BackF0, BackF1, A0, A1, BackBotZ, BackTopZ); }

		TArray<FWallOpening> Openings;

		// Deep recessed barred lancet windows on this wall segment
		for (const FOuterWindow& W : OuterWindows())
		{
			if (W.RoomId != RoomId || W.Side != Side) { continue; }
			const float WA0 = W.CenterAlong - W.HalfWidth;
			const float WA1 = W.CenterAlong + W.HalfWidth;
			const float SpringZ = W.ApexZ - W.HalfWidth * 0.85f;
			Openings.Add({ WA0, WA1, W.SillZ, SpringZ, W.ApexZ });

			const float BarF0 = MidFace + InwardSign * 0.16f;
			const float BarF1 = MidFace + InwardSign * 0.24f;
			const float BF0 = FMath::Min(BarF0, BarF1), BF1 = FMath::Max(BarF0, BarF1);
			const float SillF0 = FMath::Min(FrontF0, InnerFace + InwardSign * 0.10f);
			const float SillF1 = FMath::Max(FrontF1, InnerFace + InwardSign * 0.10f);
			auto Box = [&](FGrandMeshBuilder& Target, float PA0, float PA1, float PF0, float PF1, float PZ0, float PZ1)
			{
				if (bAlongX) { Target.AddBox(PA0, PA1, PF0, PF1, PZ0, PZ1); }
				else         { Target.AddBox(PF0, PF1, PA0, PA1, PZ0, PZ1); }
			};
			Box(B.Trim, WA0 - 0.14f, WA1 + 0.14f, SillF0, SillF1, W.SillZ - 0.16f, W.SillZ + 0.01f);
			for (const float Off : { -0.45f, 0.f, 0.45f })
			{
				Box(B.Iron, W.CenterAlong + Off - 0.035f, W.CenterAlong + Off + 0.035f, BF0, BF1, W.SillZ, W.ApexZ - 0.15f);
			}
			for (const float ZBar : { W.SillZ + 0.75f, W.SillZ + 1.65f, W.SillZ + 2.45f })
			{
				if (ZBar < SpringZ + 0.15f)
				{
					Box(B.Iron, WA0 + 0.02f, WA1 - 0.02f, BF0, BF1, ZBar - 0.035f, ZBar + 0.035f);
				}
			}
		}

		// Monumental sealed gates (Floor-1 outer gatehouses & Floor-2 expansion seam portals)
		for (const FSealedGate& G : SealedGates())
		{
			if (G.RoomId != RoomId || G.Side != Side) { continue; }
			const float HalfW = G.Width * 0.5f;
			const float GA0 = G.CenterAlong - HalfW, GA1 = G.CenterAlong + HalfW;
			const float ApexZ = FZ + G.Height;
			const float SpringZ = ApexZ - FMath::Min(HalfW * 0.65f, 1.55f);
			Openings.Add({ GA0, GA1, FZ, SpringZ, ApexZ });

			const float DF0 = FMath::Min(MidFace + InwardSign * 0.04f, MidFace + InwardSign * 0.22f);
			const float DF1 = FMath::Max(MidFace + InwardSign * 0.04f, MidFace + InwardSign * 0.22f);
			const float SF0 = FMath::Min(MidFace + InwardSign * 0.22f, MidFace + InwardSign * 0.28f);
			const float SF1 = FMath::Max(MidFace + InwardSign * 0.22f, MidFace + InwardSign * 0.28f);
			const float PF0 = FMath::Min(MidFace + InwardSign * 0.40f, MidFace + InwardSign * 0.50f);
			const float PF1 = FMath::Max(MidFace + InwardSign * 0.40f, MidFace + InwardSign * 0.50f);

			auto GateBox = [&](FGrandMeshBuilder& Target, float PA0, float PA1, float PFix0, float PFix1, float PZ0, float PZ1)
			{
				if (bAlongX) { Target.AddBox(PA0, PA1, PFix0, PFix1, PZ0, PZ1); }
				else         { Target.AddBox(PFix0, PFix1, PA0, PA1, PZ0, PZ1); }
			};

			GateBox(B.Wood, GA0 + 0.03f, G.CenterAlong - 0.03f, DF0, DF1, FZ, ApexZ - 0.05f);
			GateBox(B.Wood, G.CenterAlong + 0.03f, GA1 - 0.03f, DF0, DF1, FZ, ApexZ - 0.05f);
			GateBox(B.Iron, G.CenterAlong - 0.04f, G.CenterAlong + 0.04f, SF0, SF1, FZ, ApexZ - 0.25f);
			for (const float HZ : { FZ + 0.85f, FZ + 1.95f, FZ + 3.05f })
			{
				GateBox(B.Iron, GA0 + 0.08f, GA1 - 0.08f, SF0, SF1, HZ - 0.07f, HZ + 0.07f);
			}
			if (G.bPortcullis)
			{
				for (float A = GA0 + 0.36f; A <= GA1 - 0.30f; A += 0.58f)
				{
					GateBox(B.Iron, A - 0.045f, A + 0.045f, PF0, PF1, FZ + 0.02f, ApexZ - 0.12f);
				}
				for (float Z = FZ + 0.65f; Z < SpringZ + 0.25f; Z += 0.72f)
				{
					GateBox(B.Iron, GA0 + 0.04f, GA1 - 0.04f, PF0, PF1, Z - 0.045f, Z + 0.045f);
				}
			}
			if (CastleArchMesh)
			{
				const float ArchF = InnerFace + InwardSign * 0.05f;
				const FVector ArchAt = bAlongX ? FVector(G.CenterAlong, ArchF, SpringZ - 0.25f) : FVector(ArchF, G.CenterAlong, SpringZ - 0.25f);
				AddRoomMesh(RoomId, CastleArchMesh, TrimStone, ArchAt, FVector(0.32f, G.Width + 0.55f, (ApexZ - SpringZ) + 0.75f), bAlongX ? 90.f : 0.f, false);
			}
			for (const float SideLR : { -1.f, 1.f })
			{
				const float JA = G.CenterAlong + SideLR * (HalfW + 0.28f);
				const float JF0 = FMath::Min(InnerFace, InnerFace + InwardSign * 0.22f);
				const float JF1 = FMath::Max(InnerFace, InnerFace + InwardSign * 0.22f);
				GateBox(B.Trim, JA - 0.28f, JA + 0.28f, JF0, JF1, FZ, SpringZ + 0.10f);
			}
		}

		AddArchedWallRun(B.OuterStone, bAlongX, FrontF0, FrontF1, A0, A1, FZ, CZ, Openings, InwardSign > 0.f, InwardSign < 0.f);
	};

	// Emit outer fortress curtain walls AND partial-floor expansion seams across all storeys!
	for (const FRoomSpec& R : AllRooms)
	{
		if (R.GX == 0)
		{
			BuildPerimeterEdge(R.Id, EWallSide::SouthOuter, false, MinX, BandMin[0], R.Y0, R.Y1, 1.f);
		}
		if (R.GX == GridN - 1)
		{
			BuildPerimeterEdge(R.Id, EWallSide::NorthOuter, false, BandMax[GridN - 1], MaxX, R.Y0, R.Y1, -1.f);
		}
		else if (!HasCell(R.GX + 1, R.GY, R.Floor))
		{
			BuildPerimeterEdge(R.Id, EWallSide::NorthSeam, false, WallMinBetween(R.GX), WallMaxBetween(R.GX), R.Y0, R.Y1, -1.f);
		}
		if (R.GY == 0)
		{
			BuildPerimeterEdge(R.Id, EWallSide::WestOuter, true, MinY, BandMin[0], R.X0, R.X1, 1.f);
		}
		if (R.GY == GridN - 1)
		{
			BuildPerimeterEdge(R.Id, EWallSide::EastOuter, true, BandMax[GridN - 1], MaxY, R.X0, R.X1, -1.f);
		}
		else if (!HasCell(R.GX, R.GY + 1, R.Floor))
		{
			BuildPerimeterEdge(R.Id, EWallSide::EastSeam, true, WallMinBetween(R.GY), WallMaxBetween(R.GY), R.X0, R.X1, -1.f);
		}
	}

	// Fill outer corners + partition-to-perimeter end-caps on EVERY storey (100% airtight fortress shells!)
	auto FillCorner = [&](int32 RoomId, float X0, float X1, float Y0, float Y1)
	{
		const FRoomSpec& R = Room(RoomId);
		const float BotZ = (R.Floor == 0) ? (R.BaseFloorZ() - FloorSlab) : (R.BaseFloorZ() - FloorSlab * 0.5f);
		const float TopZ = R.TopCeilingZ() + FloorSlab * 0.5f;
		RB[RoomId].OuterStone.AddBox(X0, X1, Y0, Y1, BotZ, TopZ);
	};
	// Full storeys: Floors 1-5 (0..4) — all 5 complete 128 x 128 m shells!
	for (int32 F = 0; F < NumFloors; ++F)
	{
		FillCorner(RoomIdAtCell(0, 0, F), MinX, BandMin[0], MinY, BandMin[0]);
		FillCorner(RoomIdAtCell(5, 0, F), BandMax[5], MaxX, MinY, BandMin[0]);
		FillCorner(RoomIdAtCell(0, 5, F), MinX, BandMin[0], BandMax[5], MaxY);
		FillCorner(RoomIdAtCell(5, 5, F), BandMax[5], MaxX, BandMax[5], MaxY);
		for (int32 k = 0; k < GridN - 1; ++k)
		{
			const float W0 = WallMinBetween(k), W1 = WallMaxBetween(k);
			FillCorner(RoomIdAtCell(0, k, F), MinX, BandMin[0], W0, W1);
			FillCorner(RoomIdAtCell(5, k, F), BandMax[5], MaxX, W0, W1);
			FillCorner(RoomIdAtCell(k, 0, F), W0, W1, MinY, BandMin[0]);
			FillCorner(RoomIdAtCell(k, 5, F), W0, W1, BandMax[5], MaxY);
		}
	}

	// =========================================================================
	// 3. DATA-DRIVEN INTERIOR PARTITION WALLS (MIDPLANE-SPLIT PER ADJACENT ROOM!)
	// =========================================================================
	auto BuildPartitionSegment = [&](bool bAlongX, float W0, float W1, float A0, float A1, int32 RoomNeg, int32 RoomPos)
	{
		const FRoomSpec& RNeg = Room(RoomNeg);
		const float FZ = RNeg.BaseFloorZ();
		const float CZ = RNeg.TopCeilingZ();
		const float WMid = (W0 + W1) * 0.5f;
		TArray<FWallOpening> Opens;
		for (const FDoorway& D : Doorways())
		{
			if (D.bAlongX == bAlongX && D.RoomA == RoomNeg && D.RoomB == RoomPos)
			{
				const float ApexZ = FZ + D.Height;
				const float SpringZ = ApexZ - FMath::Min(D.Width() * 0.34f, 1.45f);
				Opens.Add({ D.SpanMin, D.SpanMax, FZ, SpringZ, ApexZ });

				for (const bool bPos : { false, true })
				{
					const int32 SideRoom = bPos ? RoomPos : RoomNeg;
					const float Face = bPos ? W1 : W0;
					const float Dir = bPos ? 1.f : -1.f;
					FRoomBuilders& SB = RB[SideRoom];
					if (CastleArchMesh)
					{
						const FVector ArchAt = bAlongX
							? FVector(D.MidAlong(), Face + Dir * 0.06f, SpringZ - 0.22f)
							: FVector(Face + Dir * 0.06f, D.MidAlong(), SpringZ - 0.22f);
						AddRoomMesh(SideRoom, CastleArchMesh, TrimStone, ArchAt,
							FVector(0.28f, D.Width() + 0.50f, (ApexZ - SpringZ) + 0.65f), bAlongX ? 90.f : 0.f, false);
					}
					for (const float LR : { -1.f, 1.f })
					{
						const float PA = (LR < 0.f ? D.SpanMin : D.SpanMax) + LR * 0.24f;
						const float PF0 = FMath::Min(Face, Face + Dir * 0.18f);
						const float PF1 = FMath::Max(Face, Face + Dir * 0.18f);
						if (bAlongX) { SB.Trim.AddBox(PA - 0.24f, PA + 0.24f, PF0, PF1, FZ, SpringZ + 0.05f); }
						else         { SB.Trim.AddBox(PF0, PF1, PA - 0.24f, PA + 0.24f, FZ, SpringZ + 0.05f); }
					}
				}
			}
		}
		AddArchedWallRun(RB[RoomNeg].InnerStone, bAlongX, W0, WMid, A0, A1, FZ, CZ, Opens, false, true);
		AddArchedWallRun(RB[RoomPos].InnerStone, bAlongX, WMid, W1, A0, A1, FZ, CZ, Opens, true, false);
	};

	for (int32 F = 0; F < NumFloors; ++F)
	{
		for (int32 GX = 0; GX < GridN; ++GX)
		{
			for (int32 GY = 0; GY < GridN; ++GY)
			{
				const int32 Cur = RoomIdAtCell(GX, GY, F);
				if (Cur == INDEX_NONE) { continue; }
				const FRoomSpec& R = Room(Cur);
				if (const int32 North = RoomIdAtCell(GX + 1, GY, F); North != INDEX_NONE)
				{
					BuildPartitionSegment(false, WallMinBetween(GX), WallMaxBetween(GX), R.Y0, R.Y1, Cur, North);
				}
				if (const int32 East = RoomIdAtCell(GX, GY + 1, F); East != INDEX_NONE)
				{
					BuildPartitionSegment(true, WallMinBetween(GY), WallMaxBetween(GY), R.X0, R.X1, Cur, East);
				}
			}
		}
		// Interior 1x1 m partition wall crossing junctions on every built floor
		for (int32 GX = 0; GX < GridN - 1; ++GX)
		{
			for (int32 GY = 0; GY < GridN - 1; ++GY)
			{
				if (HasCell(GX, GY, F) && HasCell(GX + 1, GY, F) && HasCell(GX, GY + 1, F) && HasCell(GX + 1, GY + 1, F))
				{
					const int32 OwnerRoom = RoomIdAtCell(GX, GY, F);
					RB[OwnerRoom].InnerStone.AddBox(WallMinBetween(GX), WallMaxBetween(GX), WallMinBetween(GY), WallMaxBetween(GY), FloorZ(F), CeilingZOf(F));
				}
			}
		}
	}

	// =========================================================================
	// 4. COLUMNS, BASTION DRUMS & GOTHIC NAVE ARCADES
	// =========================================================================
	const float ColH = StoreyHeight - FloorSlab - 0.36f;
	for (const FPillarSpec& P : Pillars())
	{
		const FRoomSpec& R = Room(P.RoomId);
		const float FZ = R.BaseFloorZ(), CZ = R.TopCeilingZ();
		FRoomBuilders& B = RB[P.RoomId];
		if (P.bOctagonalDrum)
		{
			constexpr int32 Sides = 12;
			const float Off = UE_PI / float(Sides);
			B.CeilingDark.AddPrism(float(P.XY.X), float(P.XY.Y), P.RadiusM + 0.25f, FZ, FZ + 0.55f, Sides, Off, true, false);
			B.OuterStone.AddPrism(float(P.XY.X), float(P.XY.Y), P.RadiusM, FZ + 0.55f, CZ - 0.55f, Sides, Off, true, false);
			B.Trim.AddPrism(float(P.XY.X), float(P.XY.Y), P.RadiusM + 0.22f, CZ - 0.55f, CZ, Sides, Off, true, true);
		}
		else
		{
			const float PlinthW = P.RadiusM * 1.18f;
			B.CeilingDark.AddBox(float(P.XY.X) - PlinthW, float(P.XY.X) + PlinthW, float(P.XY.Y) - PlinthW, float(P.XY.Y) + PlinthW, FZ, FZ + 0.35f);
			if (CastleColumnMesh)
			{
				const float Thick = P.RadiusM * 1.75f;
				AddRoomMesh(P.RoomId, CastleColumnMesh, TrimStone, FVector(P.XY.X, P.XY.Y, FZ + 0.35f), FVector(Thick, Thick, ColH - 0.35f), 0.f, true);
			}
			else
			{
				B.Trim.AddBox(float(P.XY.X) - P.RadiusM, float(P.XY.X) + P.RadiusM, float(P.XY.Y) - P.RadiusM, float(P.XY.Y) + P.RadiusM, FZ + 0.35f, CZ - 0.35f);
			}
		}
	}

	if (CastleArchMesh)
	{
		for (const FRoomSpec& R : AllRooms)
		{
			const float ArchZ = R.TopCeilingZ() - 2.35f;
			const float MX = float(R.Center().X), MY = float(R.Center().Y);
			if (R.Kind == ERoomKind::GreatHall || R.Kind == ERoomKind::Colonnade || R.Kind == ERoomKind::ThroneHall || R.Kind == ERoomKind::ImperialHall)
			{
				for (const float DY : { -5.2f, 5.2f })
				{
					for (const float MidDX : { -3.0f, 3.0f })
					{
						AddRoomMesh(R.Id, CastleArchMesh, TrimStone, FVector(MX + MidDX, MY + DY, ArchZ), FVector(0.75f, 6.0f, 2.15f), 90.f, false);
					}
				}
			}
			else if (R.Kind == ERoomKind::Cloister)
			{
				for (const float MidDX : { -2.75f, 2.75f })
				{
					AddRoomMesh(R.Id, CastleArchMesh, TrimStone, FVector(MX + MidDX, MY, ArchZ), FVector(0.72f, 5.5f, 2.15f), 90.f, false);
				}
			}
			else if (R.Kind == ERoomKind::Rotunda)
			{
				AddRoomMesh(R.Id, CastleArchMesh, TrimStone, FVector(MX, MY - 5.0f, ArchZ - 0.15f), FVector(0.90f, 10.0f, 2.35f), 90.f, false);
				AddRoomMesh(R.Id, CastleArchMesh, TrimStone, FVector(MX, MY + 5.0f, ArchZ - 0.15f), FVector(0.90f, 10.0f, 2.35f), 90.f, false);
				AddRoomMesh(R.Id, CastleArchMesh, TrimStone, FVector(MX - 5.0f, MY, ArchZ - 0.15f), FVector(0.90f, 10.0f, 2.35f),  0.f, false);
				AddRoomMesh(R.Id, CastleArchMesh, TrimStone, FVector(MX + 5.0f, MY, ArchZ - 0.15f), FVector(0.90f, 10.0f, 2.35f),  0.f, false);
			}
		}
	}

	// =========================================================================
	// 5. GRAND WALKABLE STONE STAIRCASES (OPEN SW SWITCHBACK TO FLOOR 2 + GATED STAIRS)
	// =========================================================================
	auto AddRailTo = [](FRoomBuilders& TargetB, const FVector& P0, const FVector& P1)
	{
		const FVector2D D2(P1.X - P0.X, P1.Y - P0.Y);
		const float Len = D2.Size();
		if (Len < 0.2f) { return; }
		const FVector2D HDir = D2 / Len;
		const FVector2D Side(-HDir.Y, HDir.X);
		constexpr float RailH = 1.05f;
		TargetB.RailStone.AddSlopedBeam(P0, P1, Side, 0.14f, -0.05f, 0.24f);
		TargetB.Iron.AddSlopedBeam(P0, P1, Side, 0.035f, 0.38f, 0.44f);
		TargetB.Iron.AddSlopedBeam(P0, P1, Side, 0.035f, 0.70f, 0.76f);
		TargetB.Wood.AddSlopedBeam(P0, P1, Side, 0.11f, RailH - 0.07f, RailH + 0.05f);
		auto Newel = [&](const FVector& NPos)
		{
			TargetB.RailStone.AddBox(NPos.X - 0.20f, NPos.X + 0.20f, NPos.Y - 0.20f, NPos.Y + 0.20f, NPos.Z - 0.06f, NPos.Z + RailH + 0.14f);
			TargetB.Trim.AddBox(NPos.X - 0.24f, NPos.X + 0.24f, NPos.Y - 0.24f, NPos.Y + 0.24f, NPos.Z + RailH + 0.14f, NPos.Z + RailH + 0.22f);
		};
		Newel(P0);
		Newel(P1);
		const int32 Spans = FMath::Max(2, FMath::CeilToInt(Len / 0.45f));
		for (int32 k = 1; k < Spans; ++k)
		{
			const FVector BP = FMath::Lerp(P0, P1, float(k) / float(Spans));
			TargetB.Iron.AddBox(BP.X - 0.03f, BP.X + 0.03f, BP.Y - 0.03f, BP.Y + 0.03f, BP.Z + 0.22f, BP.Z + RailH - 0.06f);
		}
	};

	for (const FGrandStairSpec& S : GrandStairs())
	{
		const FRoomSpec& SR = Room(S.RoomId);
		const float FZ = S.StartZ;
		const float CZ = SR.TopCeilingZ();
		FRoomBuilders& SB = RB[S.RoomId];
		const float DirX = S.bClimbNorth ? 1.f : -1.f;
		const float Run = S.TreadDepth();
		const float Rise = S.RiserHeight();

		// Lower 18-step stone flight (StartZ -> LandingZ)
		for (int32 i = 0; i < S.Steps; ++i)
		{
			const float XA = S.StartX + DirX * float(i) * Run;
			const float XB = S.StartX + DirX * float(i + 1) * Run;
			const float X0 = FMath::Min(XA, XB), X1 = FMath::Max(XA, XB);
			const float ZTop = S.StartZ + float(i + 1) * Rise;
			SB.RailStone.AddBox(X0, X1, S.Y0, S.Y1, FZ, ZTop - 0.05f, S.bClimbNorth, !S.bClimbNorth, false, false, true, true);
			SB.Floor.AddBox(X0, X1, S.Y0 - 0.01f, S.Y1 + 0.01f, ZTop - 0.05f, ZTop);
		}
		// Solid elevated mezzanine landing against outer wall
		SB.RailStone.AddBox(S.LandX0, S.LandX1, S.LandY0, S.LandY1, FZ, S.LandingZ - 0.12f);
		SB.Floor.AddBox(S.LandX0 - 0.02f, S.LandX1 + 0.02f, S.LandY0 - 0.02f, S.LandY1 + 0.02f, S.LandingZ - 0.12f, S.LandingZ);

		// Sloped handrails on both sides of the lower flight
		AddRailTo(SB, FVector(S.StartX + DirX * 0.15f, S.Y0 + 0.10f, S.StartZ + Rise), FVector(S.EndX, S.Y0 + 0.10f, S.LandingZ));
		AddRailTo(SB, FVector(S.StartX + DirX * 0.15f, S.Y1 - 0.10f, S.StartZ + Rise), FVector(S.EndX, S.Y1 - 0.10f, S.LandingZ));

		const float FrontX = S.bClimbNorth ? (S.LandX0 + 0.16f) : (S.LandX1 - 0.16f);
		const float BackX = S.bClimbNorth ? (S.LandX1 - 0.16f) : (S.LandX0 + 0.16f);

		if (S.bOpenToNextFloor)
		{
			// OPEN SWITCHBACK UPPER FLIGHT climbing back alongside lower flight from LandingZ -> UpperEndZ (Floor 2!)
			const float UpDirX = -DirX;
			const float UpRise = S.UpperRiserHeight();
			for (int32 i = 0; i < S.Steps; ++i)
			{
				const float XA = S.EndX + UpDirX * float(i) * Run;
				const float XB = S.EndX + UpDirX * float(i + 1) * Run;
				const float X0 = FMath::Min(XA, XB), X1 = FMath::Max(XA, XB);
				const float ZTop = S.LandingZ + float(i + 1) * UpRise;
				const bool bNotLast = (i < S.Steps - 1);
				SB.RailStone.AddBox(X0, X1, S.UpperY0, S.UpperY1, FZ, ZTop - 0.05f, !S.bClimbNorth && bNotLast, S.bClimbNorth && bNotLast, false, false, true, true);
				SB.Floor.AddBox(X0, X1, S.UpperY0 - 0.01f, S.UpperY1 + 0.01f, ZTop - 0.05f, ZTop);
			}
			// Sloped handrails flanking the upper switchback flight
			AddRailTo(SB, FVector(S.EndX + UpDirX * 0.15f, S.UpperY0 + 0.10f, S.LandingZ + UpRise), FVector(S.StartX, S.UpperY0 + 0.10f, S.UpperEndZ));
			AddRailTo(SB, FVector(S.EndX + UpDirX * 0.15f, S.UpperY1 - 0.10f, S.LandingZ + UpRise), FVector(S.StartX, S.UpperY1 - 0.10f, S.UpperEndZ));

			// Mezzanine landing outer guard railings (handles West-side, East-side, and wall-flush Floor 2->3 stairwells!)
			const bool bUpperHighY = (S.UpperY0 > S.Y1);
			const float SpineA = bUpperHighY ? (S.Y1 - 0.10f) : (S.UpperY1 - 0.10f);
			const float SpineB = bUpperHighY ? (S.UpperY0 + 0.10f) : (S.Y0 + 0.10f);
			const float MinFlightY = FMath::Min(S.Y0, S.UpperY0);
			const float MaxFlightY = FMath::Max(S.Y1, S.UpperY1);
			if (S.LandY0 > SR.Y0 + 0.30f)
			{
				AddRailTo(SB, FVector(FrontX, S.LandY0 + 0.14f, S.LandingZ), FVector(BackX, S.LandY0 + 0.14f, S.LandingZ));
			}
			if (S.LandY1 < SR.Y1 - 0.30f)
			{
				AddRailTo(SB, FVector(FrontX, S.LandY1 - 0.14f, S.LandingZ), FVector(BackX, S.LandY1 - 0.14f, S.LandingZ));
			}
			AddRailTo(SB, FVector(FrontX, SpineA, S.LandingZ), FVector(FrontX, SpineB, S.LandingZ));
			if (S.LandY1 - MaxFlightY > 0.35f)
			{
				AddRailTo(SB, FVector(FrontX, MaxFlightY - 0.10f, S.LandingZ), FVector(FrontX, S.LandY1 - 0.14f, S.LandingZ));
			}
			if (MinFlightY - S.LandY0 > 0.35f)
			{
				AddRailTo(SB, FVector(FrontX, S.LandY0 + 0.14f, S.LandingZ), FVector(FrontX, MinFlightY + 0.10f, S.LandingZ));
			}

			// Upper-floor stairwell well safety balustrades (leave top of upper flight [UpperY0..UpperY1] wide open!)
			if (S.UpperRoomId != INDEX_NONE)
			{
				const FRoomSpec& UR = Room(S.UpperRoomId);
				FRoomBuilders& UB = RB[S.UpperRoomId];
				const float WellTopZ = S.UpperEndZ;
				const float WellEdgeX = S.bClimbNorth ? (S.HoleX0 - 0.14f) : (S.HoleX1 + 0.14f);
				const float WellBackX = S.bClimbNorth ? (S.HoleX1 - 0.18f) : (S.HoleX0 + 0.18f);
				// Open sides overlooking the double-height stairwell atrium (skip if flush against a solid room wall!)
				if (S.HoleY0 > UR.Y0 + 0.30f)
				{
					AddRailTo(UB, FVector(WellBackX, S.HoleY0 - 0.14f, WellTopZ), FVector(WellEdgeX, S.HoleY0 - 0.14f, WellTopZ));
				}
				if (S.HoleY1 < UR.Y1 - 0.30f)
				{
					AddRailTo(UB, FVector(WellBackX, S.HoleY1 + 0.14f, WellTopZ), FVector(WellEdgeX, S.HoleY1 + 0.14f, WellTopZ));
				}
				// Front balustrade guarding the lower-flight opening (leaving upper flight exit completely clear!)
				const float HighGuardEnd = FMath::Min(S.HoleY1 + 0.14f, UR.Y1 - 0.24f);
				if (HighGuardEnd - (S.UpperY1 - 0.10f) > 0.25f)
				{
					AddRailTo(UB, FVector(WellEdgeX, S.UpperY1 - 0.10f, WellTopZ), FVector(WellEdgeX, HighGuardEnd, WellTopZ));
				}
				const float LowGuardStart = FMath::Max(S.HoleY0 - 0.14f, UR.Y0 + 0.24f);
				if ((S.UpperY0 + 0.10f) - LowGuardStart > 0.25f)
				{
					AddRailTo(UB, FVector(WellEdgeX, LowGuardStart, WellTopZ), FVector(WellEdgeX, S.UpperY0 + 0.10f, WellTopZ));
				}
			}
		}
		else
		{
			// Gated mezzanine landing overlooking the stairwell hall
			AddRailTo(SB, FVector(FrontX, S.LandY0 + 0.16f, S.LandingZ), FVector(FrontX, S.Y0 + 0.10f, S.LandingZ));
			AddRailTo(SB, FVector(FrontX, S.Y1 - 0.10f, S.LandingZ), FVector(FrontX, S.LandY1 - 0.16f, S.LandingZ));
			const float OpenRailY = S.bGateAtHighY ? (S.LandY0 + 0.16f) : (S.LandY1 - 0.16f);
			AddRailTo(SB, FVector(FrontX, OpenRailY, S.LandingZ), FVector(BackX, OpenRailY, S.LandingZ));

			// Sealed next-floor ascension iron gate along Y = S.GateY
			const float GX0 = S.LandX0, GX1 = S.LandX1;
			SB.Trim.AddBox(GX0, GX0 + 0.55f, S.GateY - 0.24f, S.GateY + 0.24f, S.LandingZ, CZ);
			SB.Trim.AddBox(GX1 - 0.55f, GX1, S.GateY - 0.24f, S.GateY + 0.24f, S.LandingZ, CZ);
			SB.Trim.AddBox(GX0, GX1, S.GateY - 0.24f, S.GateY + 0.24f, CZ - 0.55f, CZ);
			for (float X = GX0 + 0.72f; X <= GX1 - 0.68f; X += 0.36f)
			{
				SB.Iron.AddBox(X - 0.04f, X + 0.04f, S.GateY - 0.04f, S.GateY + 0.04f, S.LandingZ, CZ - 0.52f);
			}
			for (const float GZ : { S.LandingZ + 0.75f, S.LandingZ + 1.55f, S.LandingZ + 2.15f })
			{
				SB.Iron.AddBox(GX0 + 0.52f, GX1 - 0.52f, S.GateY - 0.05f, S.GateY + 0.05f, GZ - 0.045f, GZ + 0.045f);
			}
			SB.Iron.AddBox(GX0 + 0.50f, GX1 - 0.50f, S.GateY - 0.06f, S.GateY + 0.06f, S.LandingZ, S.LandingZ + 0.16f);
		}
	}

	// =========================================================================
	// 6. UNIQUE ROOM FURNISHINGS, HEARTHS, THRONE, LIBRARY, CHAPEL, FORGE & BANNERS
	// =========================================================================
	UCastleFlameComponent* FlameComp = GetFlames();
	auto AddLight = [&](const FVector& AtM, float Power) { BakedLight.Emitters.Add({ Origin + AtM * CM, Power, 1600.f }); };
	int32 FlameIndex = 0;

	// Helper: carved stone fireplace / forge / cooking hearth flush against a wall (per-room storey Z!)
	auto AddWallHearth = [&](int32 RoomId, bool bAlongX, float WallFace, float InwardSign, float CenterAlong, float HalfW = 2.2f)
	{
		const FRoomSpec& HR = Room(RoomId);
		const float FZ = HR.BaseFloorZ(), CZ = HR.TopCeilingZ();
		FRoomBuilders& B = RB[RoomId];
		auto HBox = [&](FGrandMeshBuilder& Target, float PA0, float PA1, float D0, float D1, float PZ0, float PZ1)
		{
			const float F0 = FMath::Min(WallFace + InwardSign * D0, WallFace + InwardSign * D1);
			const float F1 = FMath::Max(WallFace + InwardSign * D0, WallFace + InwardSign * D1);
			if (bAlongX) { Target.AddBox(PA0, PA1, F0, F1, PZ0, PZ1); }
			else         { Target.AddBox(F0, F1, PA0, PA1, PZ0, PZ1); }
		};
		HBox(B.Trim, CenterAlong - HalfW, CenterAlong - HalfW + 0.85f, 0.02f, 1.55f, FZ, FZ + 2.65f);
		HBox(B.Trim, CenterAlong + HalfW - 0.85f, CenterAlong + HalfW, 0.02f, 1.55f, FZ, FZ + 2.65f);
		HBox(B.Trim, CenterAlong - HalfW - 0.20f, CenterAlong + HalfW + 0.20f, 0.02f, 1.75f, FZ + 2.65f, FZ + 3.25f);
		HBox(B.OuterStone, CenterAlong - HalfW + 0.25f, CenterAlong + HalfW - 0.25f, 0.02f, 1.25f, FZ + 3.25f, CZ);
		HBox(B.CeilingDark, CenterAlong - HalfW + 0.15f, CenterAlong + HalfW - 0.15f, 0.02f, 1.85f, FZ, FZ + 0.16f);
		HBox(B.CeilingDark, CenterAlong - HalfW + 0.85f, CenterAlong + HalfW - 0.85f, 0.02f, 0.22f, FZ + 0.16f, FZ + 2.65f);
		for (const float Off : { -0.58f, 0.f, 0.58f })
		{
			HBox(B.Wood, CenterAlong + Off - 0.15f, CenterAlong + Off + 0.15f, 0.45f, 1.15f, FZ + 0.16f, FZ + 0.42f);
		}
		HBox(B.Embers, CenterAlong - 0.95f, CenterAlong + 0.95f, 0.40f, 1.20f, FZ + 0.17f, FZ + 0.29f);
		const float FireD = WallFace + InwardSign * 0.82f;
		const float LightD = WallFace + InwardSign * 1.7f;
		AddLight(bAlongX ? FVector(CenterAlong, LightD, FZ + 1.1f) : FVector(LightD, CenterAlong, FZ + 1.1f), 22.f);
		const float Phase = float(FlameIndex++) * 1.97f;
		for (const float Off : { -0.52f, 0.f, 0.52f })
		{
			const FVector FPos = bAlongX ? FVector(CenterAlong + Off, FireD, FZ + 0.34f) : FVector(FireD, CenterAlong + Off, FZ + 0.34f);
			const bool bMid = FMath::IsNearlyZero(Off);
			FlameComp->AddFlame({ Origin + FPos * CM, bMid ? 115.f : 82.f, bMid ? 162.f : 124.f, bMid ? 21.f : 26.f, Phase + Off * 2.5f, bMid ? 0.92f : 0.82f, bMid ? 1.15f : 1.0f });
		}
	};

	auto AddSupplyCluster = [&](int32 RoomId, float CX, float CY, float DirX, float DirY)
	{
		const float FZ = Room(RoomId).BaseFloorZ();
		FRoomBuilders& B = RB[RoomId];
		B.Wood.AddBox(CX - 0.56f, CX + 0.56f, CY - 0.56f, CY + 0.56f, FZ, FZ + 1.02f);
		B.Wood.AddBox(CX + DirX * 1.20f - 0.50f, CX + DirX * 1.20f + 0.50f, CY + DirY * 1.20f - 0.50f, CY + DirY * 1.20f + 0.50f, FZ, FZ + 0.90f);
		B.Wood.AddBox(CX - 0.40f, CX + 0.40f, CY - 0.40f, CY + 0.40f, FZ + 1.02f, FZ + 1.72f);
		B.Iron.AddBox(CX - 0.58f, CX + 0.58f, CY - 0.58f, CY + 0.58f, FZ + 0.94f, FZ + 1.01f);
		const float BX = CX - DirY * 1.24f, BY = CY + DirX * 1.24f;
		B.Wood.AddPrism(BX, BY, 0.46f, FZ, FZ + 1.12f, 10, 0.f, true, false);
		B.Iron.AddPrism(BX, BY, 0.48f, FZ + 0.22f, FZ + 0.30f, 10, 0.f, false, false);
		B.Iron.AddPrism(BX, BY, 0.48f, FZ + 0.82f, FZ + 0.90f, 10, 0.f, false, false);
	};

	auto AddBanner = [&](int32 RoomId, bool bRed, float X, float Y, float TopZ, float Width, float Len, float YawDeg)
	{
		if (!CastleBannerMesh || !BannerRed || !BannerBlue) { return; }
		AddRoomMesh(RoomId, CastleBannerMesh, bRed ? BannerRed : BannerBlue, FVector(X, Y, TopZ), FVector(1.f, Width, Len), YawDeg, false);
		if (CastleFinialMesh)
		{
			AddRoomMesh(RoomId, CastleFinialMesh, GoldMetal, FVector(X, Y, TopZ + 0.05f), FVector(0.32f, 0.32f, 0.42f), YawDeg, false);
		}
	};

	for (const FRoomSpec& R : AllRooms)
	{
		FRoomBuilders& B = RB[R.Id];
		const float MX = float(R.Center().X), MY = float(R.Center().Y);
		const float FZ = R.BaseFloorZ();
		const float BannerZ = R.TopCeilingZ() - 0.65f;

		switch (R.Kind)
		{
		case ERoomKind::Bastion:
		{
			const float SX = (R.GX == 0) ? (R.X0 + 2.2f) : (R.X1 - 2.2f);
			const float SY = (R.GY == 0) ? (R.Y1 - 2.2f) : (R.Y0 + 2.2f);
			AddSupplyCluster(R.Id, SX, SY, R.GX == 0 ? 1.f : -1.f, 0.f);
			break;
		}
		case ERoomKind::Gatehouse:
		{
			const float GateX = (R.GX == 0) ? (R.X0 + 0.16f) : (R.X1 - 0.16f);
			const float GateYaw = (R.GX == 0) ? 0.f : 180.f;
			AddBanner(R.Id, true,  GateX, MY - 4.8f, BannerZ, 1.7f, 4.1f, GateYaw);
			AddBanner(R.Id, false, GateX, MY + 4.8f, BannerZ, 1.7f, 4.1f, GateYaw);
			const float InnerX = (R.GX == 0) ? (R.X1 - 0.16f) : (R.X0 + 0.16f);
			AddBanner(R.Id, false, InnerX, MY - 6.2f, BannerZ, 1.8f, 4.2f, GateYaw + 180.f);
			AddBanner(R.Id, true,  InnerX, MY + 6.2f, BannerZ, 1.8f, 4.2f, GateYaw + 180.f);
			break;
		}
		case ERoomKind::GrandStairwell:
		{
			const float InnerX = (R.GX == 0) ? (R.X1 - 0.16f) : (R.X0 + 0.16f);
			const float Yaw = (R.GX == 0) ? 180.f : 0.f;
			AddBanner(R.Id, true, InnerX, MY - 5.6f, BannerZ, 1.6f, 3.9f, Yaw);
			AddBanner(R.Id, true, InnerX, MY + 5.6f, BannerZ, 1.6f, 3.9f, Yaw);
			break;
		}
		case ERoomKind::Cloister:
		{
			const bool bWest = (R.GY == 0);
			const float OutY = bWest ? R.Y0 : R.Y1;
			const float InS = bWest ? 1.f : -1.f;
			for (const float OffX : { -7.0f, -2.4f, 2.4f, 7.0f })
			{
				const float BY0 = FMath::Min(OutY + InS * 0.12f, OutY + InS * 0.72f);
				const float BY1 = FMath::Max(OutY + InS * 0.12f, OutY + InS * 0.72f);
				B.Trim.AddBox(MX + OffX - 1.2f, MX + OffX + 1.2f, BY0, BY1, FZ + 0.42f, FZ + 0.54f);
				B.CeilingDark.AddBox(MX + OffX - 1.0f, MX + OffX - 0.76f, BY0 + 0.06f, BY1 - 0.06f, FZ, FZ + 0.42f);
				B.CeilingDark.AddBox(MX + OffX + 0.76f, MX + OffX + 1.0f, BY0 + 0.06f, BY1 - 0.06f, FZ, FZ + 0.42f);
			}
			break;
		}
		case ERoomKind::GreatHall:
			AddBanner(R.Id, true,  R.X0 + 0.16f, MY - 6.4f, BannerZ, 1.9f, 4.4f,   0.f);
			AddBanner(R.Id, false, R.X0 + 0.16f, MY + 6.4f, BannerZ, 1.9f, 4.4f,   0.f);
			AddBanner(R.Id, false, R.X1 - 0.16f, MY - 6.4f, BannerZ, 1.9f, 4.4f, 180.f);
			AddBanner(R.Id, true,  R.X1 - 0.16f, MY + 6.4f, BannerZ, 1.9f, 4.4f, 180.f);
			AddBanner(R.Id, true,  MX, R.Y0 + 0.16f, BannerZ, 1.8f, 4.2f,  90.f);
			AddBanner(R.Id, false, MX, R.Y1 - 0.16f, BannerZ, 1.8f, 4.2f, -90.f);
			break;
		case ERoomKind::Colonnade:
			if (R.GX == GridN - 1)
			{
				// North outer wall has 3 lancet windows at MY +/- 5.2 and MY: hang banners cleanly between them!
				AddBanner(R.Id, true,  R.X1 - 0.16f, MY - 2.6f, BannerZ, 1.5f, 3.8f, 180.f);
				AddBanner(R.Id, false, R.X1 - 0.16f, MY + 2.6f, BannerZ, 1.5f, 3.8f, 180.f);
			}
			else
			{
				AddBanner(R.Id, true,  R.X1 - 0.16f, MY - 6.2f, BannerZ, 1.8f, 4.3f, 180.f);
				AddBanner(R.Id, false, R.X1 - 0.16f, MY + 6.2f, BannerZ, 1.8f, 4.3f, 180.f);
			}
			if (R.GX == 0)
			{
				// South outer wall has 3 lancet windows at MY +/- 5.2 and MY: hang banners cleanly between them!
				AddBanner(R.Id, false, R.X0 + 0.16f, MY - 2.6f, BannerZ, 1.5f, 3.8f, 0.f);
				AddBanner(R.Id, true,  R.X0 + 0.16f, MY + 2.6f, BannerZ, 1.5f, 3.8f, 0.f);
			}
			else
			{
				AddBanner(R.Id, false, R.X0 + 0.16f, MY - 6.2f, BannerZ, 1.8f, 4.3f, 0.f);
				AddBanner(R.Id, true,  R.X0 + 0.16f, MY + 6.2f, BannerZ, 1.8f, 4.3f, 0.f);
			}
			break;
		case ERoomKind::Rotunda:
			B.Trim.AddPrism(MX, MY, 3.2f, FZ, FZ + 0.12f, 8, UE_PI / 8.f, true, false);
			B.CeilingDark.AddPrism(MX, MY, 2.45f, FZ + 0.12f, FZ + 0.16f, 8, UE_PI / 8.f, true, false);
			break;
		case ERoomKind::BanquetHall:
		{
			for (const float DX : { -5.0f, 4.0f })
			{
				for (const float DY : { -4.4f, 4.4f })
				{
					const float X0 = MX + DX - 2.1f, X1 = MX + DX + 2.1f;
					const float Y0 = MY + DY - 0.7f, Y1 = MY + DY + 0.7f;
					B.Wood.AddBox(X0, X1, Y0, Y1, FZ + 0.80f, FZ + 0.94f);
					B.Wood.AddBox(X0 + 0.35f, X0 + 0.60f, Y0 + 0.18f, Y1 - 0.18f, FZ, FZ + 0.80f);
					B.Wood.AddBox(X1 - 0.60f, X1 - 0.35f, Y0 + 0.18f, Y1 - 0.18f, FZ, FZ + 0.80f);
					for (const float BOff : { -0.55f, 0.55f })
					{
						const float BY = (BOff < 0.f ? Y0 : Y1) + BOff;
						B.Wood.AddBox(X0 + 0.25f, X1 - 0.25f, BY - 0.20f, BY + 0.20f, FZ + 0.38f, FZ + 0.48f);
					}
				}
			}
			AddWallHearth(R.Id, false, R.X1, -1.f, R.Y1 - 3.8f, 2.2f);
			break;
		}
		case ERoomKind::GrandKitchen:
		{
			AddWallHearth(R.Id, false, R.X1, -1.f, R.Y1 - 3.8f, 2.1f);
			AddWallHearth(R.Id, false, R.X0,  1.f, R.Y1 - 3.8f, 2.1f);
			for (const float DY : { -4.6f, 4.6f })
			{
				B.Wood.AddBox(MX - 2.4f, MX + 2.4f, MY + DY - 0.85f, MY + DY + 0.85f, FZ + 0.84f, FZ + 0.98f);
				B.Wood.AddBox(MX - 2.1f, MX - 1.85f, MY + DY - 0.7f, MY + DY + 0.7f, FZ, FZ + 0.84f);
				B.Wood.AddBox(MX + 1.85f, MX + 2.1f, MY + DY - 0.7f, MY + DY + 0.7f, FZ, FZ + 0.84f);
			}
			AddSupplyCluster(R.Id, R.X0 + 2.2f, R.Y0 + 2.2f, 1.f, 0.f);
			AddSupplyCluster(R.Id, R.X1 - 2.2f, R.Y0 + 2.2f, -1.f, 0.f);
			break;
		}
		case ERoomKind::Armory:
			AddSupplyCluster(R.Id, R.X0 + 2.2f, R.Y1 - 2.2f, 1.f, 0.f);
			AddSupplyCluster(R.Id, R.X1 - 2.2f, R.Y0 + 2.4f, -1.f, 0.f);
			for (const float DX : { -2.8f, 2.8f })
			{
				B.Wood.AddBox(MX + DX - 1.5f, MX + DX + 1.5f, MY - 0.85f, MY + 0.85f, FZ + 0.82f, FZ + 0.95f);
				B.Wood.AddBox(MX + DX - 1.25f, MX + DX - 1.0f, MY - 0.7f, MY + 0.7f, FZ, FZ + 0.82f);
				B.Wood.AddBox(MX + DX + 1.0f, MX + DX + 1.25f, MY - 0.7f, MY + 0.7f, FZ, FZ + 0.82f);
			}
			break;
		case ERoomKind::ForgeVault:
		{
			const bool bWest = (R.GY == 0);
			AddWallHearth(R.Id, true, bWest ? R.Y1 : R.Y0, bWest ? -1.f : 1.f, MX, 1.9f);
			const float AnvilY = bWest ? (MY + 3.2f) : (MY - 3.2f);
			B.CeilingDark.AddBox(MX - 0.6f, MX + 0.6f, AnvilY - 0.6f, AnvilY + 0.6f, FZ, FZ + 0.55f);
			B.Iron.AddBox(MX - 0.4f, MX + 0.4f, AnvilY - 0.35f, AnvilY + 0.35f, FZ + 0.55f, FZ + 0.95f);
			AddSupplyCluster(R.Id, R.X0 + 2.4f, R.Y0 + 2.4f, 1.f, 0.f);
			AddSupplyCluster(R.Id, R.X0 + 2.4f, R.Y1 - 2.4f, 1.f, 0.f);
			break;
		}
		case ERoomKind::RoyalLibrary:
		{
			auto Bookcase = [&](float X0, float X1, float Y0, float Y1)
			{
				B.Wood.AddBox(X0, X1, Y0, Y1, FZ, FZ + 3.85f);
				B.Trim.AddBox(X0 - 0.06f, X1 + 0.06f, Y0 - 0.06f, Y1 + 0.06f, FZ + 3.85f, FZ + 4.02f);
			};
			Bookcase(R.X0 + 0.05f, R.X0 + 0.75f, R.Y0 + 1.8f, MY - 3.6f);
			Bookcase(R.X0 + 0.05f, R.X0 + 0.75f, MY + 3.6f, R.Y1 - 1.8f);
			Bookcase(R.X1 - 0.75f, R.X1 - 0.05f, R.Y0 + 1.8f, MY - 3.6f);
			Bookcase(R.X1 - 0.75f, R.X1 - 0.05f, MY + 3.6f, R.Y1 - 1.8f);
			// Inner side wall: center bookcase if neighbor uses twin portals (solid middle pier), else twin flanking bookcases!
			const int32 InnerNb = RoomIdAtCell(R.GX, (R.GY == 0) ? (R.GY + 1) : (R.GY - 1), R.Floor);
			const bool bNeighborTwin = InnerNb != INDEX_NONE && (Room(InnerNb).Kind == ERoomKind::GreatHall
				|| Room(InnerNb).Kind == ERoomKind::ThroneHall || Room(InnerNb).Kind == ERoomKind::ImperialHall);
			const float BY0 = (R.GY == 0) ? (R.Y1 - 0.75f) : (R.Y0 + 0.05f);
			const float BY1 = (R.GY == 0) ? (R.Y1 - 0.05f) : (R.Y0 + 0.75f);
			if (bNeighborTwin)
			{
				Bookcase(MX - 2.0f, MX + 2.0f, BY0, BY1);
			}
			else
			{
				Bookcase(R.X0 + 1.8f, MX - 3.4f, BY0, BY1);
				Bookcase(MX + 3.4f, R.X1 - 1.8f, BY0, BY1);
			}
			for (const float DX : { -3.2f, 3.2f })
			{
				B.Wood.AddBox(MX + DX - 1.5f, MX + DX + 1.5f, MY - 1.0f, MY + 1.0f, FZ + 0.78f, FZ + 0.92f);
				B.Wood.AddBox(MX + DX - 1.2f, MX + DX - 0.95f, MY - 0.8f, MY + 0.8f, FZ, FZ + 0.78f);
				B.Wood.AddBox(MX + DX + 0.95f, MX + DX + 1.2f, MY - 0.8f, MY + 0.8f, FZ, FZ + 0.78f);
			}
			break;
		}
		case ERoomKind::ImperialHall:
		{
			B.Trim.AddPrism(MX, MY, 4.2f, FZ, FZ + 0.16f, 8, UE_PI / 8.f, true, false);
			B.Trim.AddPrism(MX, MY, 3.6f, FZ + 0.16f, FZ + 0.32f, 8, UE_PI / 8.f, true, false);
			B.CeilingDark.AddPrism(MX, MY, 3.0f, FZ + 0.32f, FZ + 0.48f, 8, UE_PI / 8.f, true, false);
			B.Gold.AddPrism(MX, MY, 1.35f, FZ + 0.48f, FZ + 0.56f, 8, UE_PI / 8.f, true, false);
			if (CastleFinialMesh)
			{
				for (int32 i = 0; i < 4; ++i)
				{
					const float Ang = UE_PI * 0.25f + UE_HALF_PI * float(i);
					AddRoomMesh(R.Id, CastleFinialMesh, GoldMetal, FVector(MX + FMath::Cos(Ang) * 2.5f, MY + FMath::Sin(Ang) * 2.5f, FZ + 0.48f), FVector(0.55f, 0.55f, 1.15f), 0.f, false);
				}
			}
			AddBanner(R.Id, false, R.X0 + 0.16f, MY - 6.4f, BannerZ, 1.9f, 4.4f,   0.f);
			AddBanner(R.Id, true,  R.X0 + 0.16f, MY + 6.4f, BannerZ, 1.9f, 4.4f,   0.f);
			AddBanner(R.Id, true,  R.X1 - 0.16f, MY - 6.4f, BannerZ, 1.9f, 4.4f, 180.f);
			AddBanner(R.Id, false, R.X1 - 0.16f, MY + 6.4f, BannerZ, 1.9f, 4.4f, 180.f);
			AddBanner(R.Id, true,  MX, R.Y0 + 0.16f, BannerZ, 1.8f, 4.2f,  90.f);
			AddBanner(R.Id, false, MX, R.Y1 - 0.16f, BannerZ, 1.8f, 4.2f, -90.f);
			break;
		}
		case ERoomKind::ThroneHall:
		{
			B.Trim.AddBox(MX - 3.6f, MX + 3.6f, MY - 3.6f, MY + 3.6f, FZ, FZ + 0.16f);
			B.Trim.AddBox(MX - 3.2f, MX + 3.2f, MY - 3.2f, MY + 3.2f, FZ + 0.16f, FZ + 0.32f);
			B.CeilingDark.AddBox(MX - 2.8f, MX + 2.8f, MY - 2.8f, MY + 2.8f, FZ + 0.32f, FZ + 0.48f);
			const float TZ = FZ + 0.48f;
			B.Wood.AddBox(MX + 0.2f, MX + 1.35f, MY - 0.95f, MY + 0.95f, TZ, TZ + 0.65f);
			B.Wood.AddBox(MX + 0.95f, MX + 1.45f, MY - 1.05f, MY + 1.05f, TZ + 0.65f, TZ + 2.85f);
			B.Wood.AddBox(MX + 0.15f, MX + 1.25f, MY - 1.08f, MY - 0.82f, TZ + 0.65f, TZ + 1.05f);
			B.Wood.AddBox(MX + 0.15f, MX + 1.25f, MY + 0.82f, MY + 1.08f, TZ + 0.65f, TZ + 1.05f);
			B.Crimson.AddBox(MX + 0.25f, MX + 0.95f, MY - 0.80f, MY + 0.80f, TZ + 0.65f, TZ + 0.76f);
			B.Crimson.AddBox(MX + 0.88f, MX + 0.96f, MY - 0.78f, MY + 0.78f, TZ + 0.76f, TZ + 2.65f);
			B.Gold.AddBox(MX + 0.86f, MX + 0.98f, MY - 0.84f, MY - 0.74f, TZ + 0.74f, TZ + 2.72f);
			B.Gold.AddBox(MX + 0.86f, MX + 0.98f, MY + 0.74f, MY + 0.84f, TZ + 0.74f, TZ + 2.72f);
			B.Gold.AddBox(MX + 0.86f, MX + 0.98f, MY - 0.84f, MY + 0.84f, TZ + 2.62f, TZ + 2.74f);
			B.Gold.AddBox(MX + 0.92f, MX + 1.48f, MY - 1.12f, MY + 1.12f, TZ + 2.85f, TZ + 3.05f);
			if (CastleFinialMesh)
			{
				AddRoomMesh(R.Id, CastleFinialMesh, GoldMetal, FVector(MX + 1.20f, MY, TZ + 3.05f), FVector(0.65f, 0.65f, 1.05f), 0.f, false);
			}
			AddBanner(R.Id, true,  R.X0 + 0.16f, MY - 6.4f, BannerZ, 1.9f, 4.4f,   0.f);
			AddBanner(R.Id, true,  R.X0 + 0.16f, MY + 6.4f, BannerZ, 1.9f, 4.4f,   0.f);
			AddBanner(R.Id, true,  R.X1 - 0.16f, MY - 6.4f, BannerZ, 1.9f, 4.4f, 180.f);
			AddBanner(R.Id, true,  R.X1 - 0.16f, MY + 6.4f, BannerZ, 1.9f, 4.4f, 180.f);
			AddBanner(R.Id, false, MX, R.Y0 + 0.16f, BannerZ, 1.8f, 4.2f,  90.f);
			AddBanner(R.Id, false, MX, R.Y1 - 0.16f, BannerZ, 1.8f, 4.2f, -90.f);
			break;
		}
		case ERoomKind::Chapel:
		{
			B.Trim.AddBox(MX + 3.8f, MX + 6.4f, MY - 2.4f, MY + 2.4f, FZ, FZ + 0.24f);
			B.Trim.AddBox(MX + 4.4f, MX + 5.7f, MY - 1.55f, MY + 1.55f, FZ + 0.24f, FZ + 1.26f);
			B.Gold.AddBox(MX + 4.55f, MX + 5.55f, MY - 1.35f, MY + 1.35f, FZ + 1.26f, FZ + 1.34f);
			if (CastleFinialMesh)
			{
				AddRoomMesh(R.Id, CastleFinialMesh, GoldMetal, FVector(MX + 5.05f, MY, FZ + 1.34f), FVector(0.65f, 0.65f, 1.35f), 0.f, false);
			}
			for (const float PX : { MX - 6.4f, MX - 4.4f, MX - 2.4f, MX - 0.4f })
			{
				for (const float SideY : { -3.5f, 3.5f })
				{
					B.Wood.AddBox(PX - 0.28f, PX + 0.28f, MY + SideY - 1.65f, MY + SideY + 1.65f, FZ + 0.40f, FZ + 0.50f);
					B.Wood.AddBox(PX - 0.30f, PX - 0.18f, MY + SideY - 1.65f, MY + SideY + 1.65f, FZ + 0.50f, FZ + 1.02f);
				}
			}
			AddBanner(R.Id, false, R.X1 - 0.16f, MY - 5.2f, BannerZ, 1.7f, 4.1f, 180.f);
			AddBanner(R.Id, false, R.X1 - 0.16f, MY + 5.2f, BannerZ, 1.7f, 4.1f, 180.f);
			break;
		}
		case ERoomKind::TreasuryVault:
		{
			for (const float DX : { -3.2f, 3.2f })
			{
				for (const float DY : { -3.2f, 3.2f })
				{
					const float CX = MX + DX, CY = MY + DY;
					B.Trim.AddBox(CX - 1.05f, CX + 1.05f, CY - 0.80f, CY + 0.80f, FZ, FZ + 0.28f);
					B.Wood.AddBox(CX - 0.82f, CX + 0.82f, CY - 0.54f, CY + 0.54f, FZ + 0.28f, FZ + 1.06f);
					B.Gold.AddBox(CX - 0.84f, CX + 0.84f, CY - 0.56f, CY + 0.56f, FZ + 0.96f, FZ + 1.08f);
					B.Iron.AddBox(CX - 0.14f, CX + 0.14f, CY - 0.58f, CY + 0.58f, FZ + 0.60f, FZ + 0.96f);
				}
			}
			AddBanner(R.Id, true, R.X1 - 0.16f, MY - 4.8f, BannerZ, 1.6f, 4.0f, 180.f);
			AddBanner(R.Id, true, R.X1 - 0.16f, MY + 4.8f, BannerZ, 1.6f, 4.0f, 180.f);
			break;
		}
		}
	}

	// =========================================================================
	// 7. WALL TORCHES, STANDING BRAZIERS, ANIMATED M_FLAME & WHERE THEIR LIGHT STARTS (FOR THE BAKE)
	// =========================================================================
	for (const FTorchSpec& T : Torches())
	{
		FRoomBuilders& B = RB[T.RoomId];
		const float WX = float(T.PosM.X), WY = float(T.PosM.Y), WZ = float(T.PosM.Z);
		const float NX = float(T.Normal.X), NY = float(T.Normal.Y);

		const float PlateX = WX + NX * 0.03f, PlateY = WY + NY * 0.03f;
		const float PlateHX = FMath::Abs(NX) > 0.5f ? 0.03f : 0.11f;
		const float PlateHY = FMath::Abs(NY) > 0.5f ? 0.03f : 0.11f;
		B.Iron.AddBox(PlateX - PlateHX, PlateX + PlateHX, PlateY - PlateHY, PlateY + PlateHY, WZ - 0.62f, WZ - 0.18f);

		const float ArmX0 = FMath::Min(WX, WX + NX * 0.34f) - (FMath::Abs(NY) > 0.5f ? 0.04f : 0.f);
		const float ArmX1 = FMath::Max(WX, WX + NX * 0.34f) + (FMath::Abs(NY) > 0.5f ? 0.04f : 0.f);
		const float ArmY0 = FMath::Min(WY, WY + NY * 0.34f) - (FMath::Abs(NX) > 0.5f ? 0.04f : 0.f);
		const float ArmY1 = FMath::Max(WY, WY + NY * 0.34f) + (FMath::Abs(NX) > 0.5f ? 0.04f : 0.f);
		B.Iron.AddBox(ArmX0, ArmX1, ArmY0, ArmY1, WZ - 0.44f, WZ - 0.36f);

		const float TX = WX + NX * 0.34f, TY = WY + NY * 0.34f;
		B.Wood.AddBox(TX - 0.055f, TX + 0.055f, TY - 0.055f, TY + 0.055f, WZ - 0.68f, WZ - 0.06f);
		B.Iron.AddBox(TX - 0.115f, TX + 0.115f, TY - 0.115f, TY + 0.115f, WZ - 0.16f, WZ + 0.02f);
		B.Embers.AddBox(TX - 0.085f, TX + 0.085f, TY - 0.085f, TY + 0.085f, WZ + 0.01f, WZ + 0.10f);

		AddLight(FVector(TX + NX * 0.8f, TY + NY * 0.8f, WZ + 0.4f), 7.f);
		const float Phase = float(FlameIndex++) * 1.73f;
		FlameComp->AddFlame({ Origin + FVector(TX, TY, WZ + 0.04f) * CM, 42.f, 76.f, 24.f, Phase, 0.92f, 1.5f });
	}

	for (const FBrazierSpec& Br : Braziers())
	{
		FRoomBuilders& B = RB[Br.RoomId];
		const float BX = float(Br.PosM.X), BY = float(Br.PosM.Y), BZ = float(Br.PosM.Z);
		B.Trim.AddPrism(BX, BY, 0.72f, BZ, BZ + 0.32f, 8, UE_PI / 8.f, true, false);
		if (CastleBrazierMesh)
		{
			AddRoomMesh(Br.RoomId, CastleBrazierMesh, WroughtIron, FVector(BX, BY, BZ + 0.32f), FVector(1.05f, 1.05f, 1.15f), 0.f, true);
		}
		else
		{
			B.Iron.AddPrism(BX, BY, 0.45f, BZ + 0.32f, BZ + 1.45f, 8, 0.f, true, false);
		}
		// Embers nestled cleanly inside the iron brazier bowl rim
		B.Embers.AddPrism(BX, BY, 0.39f, BZ + 1.31f, BZ + 1.40f, 8, 0.f, true, false);

		AddLight(FVector(BX, BY, BZ + 2.1f), 12.f);
		const float Phase = float(FlameIndex++) * 2.11f;
		FlameComp->AddFlame({ Origin + FVector(BX, BY, BZ + 1.44f) * CM, 82.f, 134.f, 23.f, Phase, 0.92f, 1.14f });
		FlameComp->AddFlame({ Origin + FVector(BX + 0.12f, BY - 0.10f, BZ + 1.44f) * CM, 54.f, 94.f, 28.f, Phase + 3.2f, 0.85f, 0.96f });
	}

	// =========================================================================
	// 8. OPEN-AIR GRAND CASTLE ROOFTOP & CRENELLATED BATTLEMENTS (Z = 33.50 m, SUNLIT CHANNEL 0!)
	// =========================================================================
	{
		UMaterialInterface* const RoofMoss   = MatLakeCastleStone ? MatLakeCastleStone.Get() : MatCastleStone.Get();
		UMaterialInterface* const RoofAshlar = MatCastleStone ? MatCastleStone.Get() : RoofMoss;
		UMaterialInterface* const RoofTrim   = MatCastleStoneTrim ? MatCastleStoneTrim.Get() : RoofAshlar;
		UMaterialInterface* const RoofDark   = MatCastleStoneDark ? MatCastleStoneDark.Get() : RoofAshlar;
		UMaterialInterface* const RoofCobble = MatCastleCobble ? MatCastleCobble.Get() : RoofAshlar;
		UMaterialInterface* const RoofRail   = MatCastleRailStone ? MatCastleRailStone.Get() : RoofDark;
		UMaterialInterface* const RoofWood   = MatCastleWood ? MatCastleWood.Get() : RoofDark;
		UMaterialInterface* const RoofIron   = MatCastleIron ? MatCastleIron.Get() : RoofDark;
		UMaterialInterface* const RoofGold   = MatCastleGold ? MatCastleGold.Get() : RoofTrim;
		UMaterialInterface* const RoofRed    = MatCastleBannerRed.Get();
		UMaterialInterface* const RoofBlue   = MatCastleBannerBlue.Get();

		FRoomBuilders RoofB;
		auto InitRB = [&](FGrandMeshBuilder& B, float TW, float TH) { B.OriginCm = Origin; B.TileW = TW; B.TileH = TH; };
		InitRB(RoofB.OuterStone,      4.2f, 3.2f);
		InitRB(RoofB.InnerStone,      4.6f, 3.6f);
		InitRB(RoofB.Floor,           3.4f, 3.4f);
		InitRB(RoofB.CeilingDark,     4.0f, 4.0f);
		InitRB(RoofB.Trim,            3.0f, 2.6f);
		InitRB(RoofB.RailStone,       2.6f, 2.2f);
		InitRB(RoofB.Wood,            2.4f, 2.0f);
		InitRB(RoofB.Iron,            1.5f, 1.5f);
		InitRB(RoofB.Gold,            1.5f, 1.5f);
		InitRB(RoofB.Embers,          1.0f, 1.0f);
		InitRB(RoofB.DecorativeNoCol, 6.0f, 6.0f);

		auto AddRoofMesh = [&](UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& AtM, const FVector& Scale, float YawDeg, bool bCollide)
		{
			AddRoomMesh(-1, Mesh, Mat, AtM, Scale, YawDeg, bCollide, true);
		};
		auto AddRoofBanner = [&](bool bRed, float X, float Y, float TopZ, float Width, float Len, float YawDeg)
		{
			if (!CastleBannerMesh || !RoofRed || !RoofBlue) { return; }
			AddRoofMesh(CastleBannerMesh, bRed ? RoofRed : RoofBlue, FVector(X, Y, TopZ), FVector(1.f, Width, Len), YawDeg, false);
			if (CastleFinialMesh)
			{
				AddRoofMesh(CastleFinialMesh, RoofGold, FVector(X, Y, TopZ + 0.05f), FVector(0.32f, 0.32f, 0.42f), YawDeg, false);
			}
		};

		const float InnerMin = BandMin[0];          // -62.6 m
		const float InnerMax = BandMax[GridN - 1];  // +62.6 m
		const float DeckBot  = RoofZ - FloorSlab * 0.5f; // 33.25 m (meets Floor 5's ceiling slab cleanly at midplane!)

		// 8.1 Watertight 7-slab flagstone roof deck with 4 laser-cut Floor 5 -> Rooftop stairwell openings!
		RoofB.Floor.AddBox(-51.6f, 51.6f, InnerMin, InnerMax, DeckBot, RoofZ, false, false, false, false, false, true);
		for (const float SgnX : { -1.f, 1.f })
		{
			const float SX0 = (SgnX < 0.f) ? InnerMin : 51.6f;
			const float SX1 = (SgnX < 0.f) ? -51.6f : InnerMax;
			RoofB.Floor.AddBox(SX0, SX1, InnerMin, -18.0f, DeckBot, RoofZ, false, false, false, false, false, true);
			RoofB.Floor.AddBox(SX0, SX1,  -8.6f,     8.6f, DeckBot, RoofZ, false, false, false, false, false, true);
			RoofB.Floor.AddBox(SX0, SX1,  18.0f, InnerMax, DeckBot, RoofZ, false, false, false, false, false, true);
		}

		// 8.2 512 m crenellated mossy-stone perimeter battlements (breastwork + coping + merlons) around [-64, +64]
		const float ParapetZ = RoofZ + 1.15f; // 34.65 m
		const float CopingZ  = ParapetZ + 0.12f; // 34.77 m
		const float MerlonZ  = CopingZ + 1.00f;  // 35.77 m
		// Solid lower breastwork on all 4 curtain walls (South & North own the 4 corners; zero overlap!)
		RoofB.OuterStone.AddBox(MinX, InnerMin, MinY, MaxY, DeckBot, ParapetZ);
		RoofB.OuterStone.AddBox(InnerMax, MaxX, MinY, MaxY, DeckBot, ParapetZ);
		RoofB.OuterStone.AddBox(InnerMin, InnerMax, MinY, InnerMin, DeckBot, ParapetZ);
		RoofB.OuterStone.AddBox(InnerMin, InnerMax, InnerMax, MaxY, DeckBot, ParapetZ);
		// Pale limestone embrasure coping ledges along all 4 sides
		RoofB.Trim.AddBox(MinX - 0.05f, InnerMin + 0.06f, MinY - 0.05f, MaxY + 0.05f, ParapetZ, CopingZ);
		RoofB.Trim.AddBox(InnerMax - 0.06f, MaxX + 0.05f, MinY - 0.05f, MaxY + 0.05f, ParapetZ, CopingZ);
		RoofB.Trim.AddBox(InnerMin + 0.06f, InnerMax - 0.06f, MinY - 0.05f, InnerMin + 0.06f, ParapetZ, CopingZ);
		RoofB.Trim.AddBox(InnerMin + 0.06f, InnerMax - 0.06f, InnerMax - 0.06f, MaxY + 0.05f, ParapetZ, CopingZ);
		// Alternating stone merlons (1.8 m wide every 3.6 m) between the 4 Corner Watch-Bastions ([-52.0, +52.0])
		for (float A = -50.4f; A <= 48.8f; A += 3.6f)
		{
			const float M0 = A, M1 = A + 1.8f;
			// South & North battlements
			RoofB.OuterStone.AddBox(MinX, InnerMin, M0, M1, CopingZ, MerlonZ);
			RoofB.Trim.AddBox(MinX - 0.05f, InnerMin + 0.05f, M0 - 0.05f, M1 + 0.05f, MerlonZ, MerlonZ + 0.12f);
			RoofB.OuterStone.AddBox(InnerMax, MaxX, M0, M1, CopingZ, MerlonZ);
			RoofB.Trim.AddBox(InnerMax - 0.05f, MaxX + 0.05f, M0 - 0.05f, M1 + 0.05f, MerlonZ, MerlonZ + 0.12f);
			// West & East battlements
			RoofB.OuterStone.AddBox(M0, M1, MinY, InnerMin, CopingZ, MerlonZ);
			RoofB.Trim.AddBox(M0 - 0.05f, M1 + 0.05f, MinY - 0.05f, InnerMin + 0.05f, MerlonZ, MerlonZ + 0.12f);
			RoofB.OuterStone.AddBox(M0, M1, InnerMax, MaxY, CopingZ, MerlonZ);
			RoofB.Trim.AddBox(M0 - 0.05f, M1 + 0.05f, InnerMax - 0.05f, MaxY + 0.05f, MerlonZ, MerlonZ + 0.12f);
		}

		// Invisible pawn-only safety parapet barrier so the player can peer/shoot over battlements without ever falling 33.5 m!
		if (CubeMesh)
		{
			UInstancedStaticMeshComponent* ParapetGuard = NewObject<UInstancedStaticMeshComponent>(this, TEXT("GrandCastleRoofBoundary"), RF_Transient);
			ParapetGuard->SetupAttachment(Root);
			ParapetGuard->SetStaticMesh(CubeMesh);
			ParapetGuard->SetMobility(EComponentMobility::Static);
			ParapetGuard->SetCollisionObjectType(ECC_WorldStatic);
			ParapetGuard->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			ParapetGuard->SetCollisionResponseToAllChannels(ECR_Block);
			ParapetGuard->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
			ParapetGuard->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			ParapetGuard->SetVisibility(false);
			ParapetGuard->SetHiddenInGame(true);
			ParapetGuard->SetCastShadow(false);
			ParapetGuard->RegisterComponent();
			Generated.Add(ParapetGuard);
			auto GuardBox = [&](float X0, float X1, float Y0, float Y1, float Z0, float Z1)
			{
				const FVector C = Origin + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * CM;
				ParapetGuard->AddInstance(FTransform(FQuat::Identity, C, FVector(X1 - X0, Y1 - Y0, Z1 - Z0)), true);
			};
			GuardBox(MinX, InnerMin, MinY, MaxY, ParapetZ, RoofZ + 5.5f);
			GuardBox(InnerMax, MaxX, MinY, MaxY, ParapetZ, RoofZ + 5.5f);
			GuardBox(InnerMin, InnerMax, MinY, InnerMin, ParapetZ, RoofZ + 5.5f);
			GuardBox(InnerMin, InnerMax, InnerMax, MaxY, ParapetZ, RoofZ + 5.5f);
		}

		// 8.3 Four Elevated Corner Watch-Bastion Turrets (SW, NW, SE, NE at |X|, |Y| in [52.6, 62.6], Z = 34.50 m!)
		const float BastionZ = RoofZ + 1.0f; // 34.50 m
		for (const float SgnX : { -1.f, 1.f })
		{
			for (const float SgnY : { -1.f, 1.f })
			{
				const float BX0 = (SgnX < 0.f) ? InnerMin : 52.6f;
				const float BX1 = (SgnX < 0.f) ? -52.6f : InnerMax;
				const float BY0 = (SgnY < 0.f) ? InnerMin : 52.6f;
				const float BY1 = (SgnY < 0.f) ? -52.6f : InnerMax;
				// Solid raised stone watch platform
				RoofB.InnerStone.AddBox(BX0, BX1, BY0, BY1, RoofZ, BastionZ - 0.08f, false, false, false, false, true, true);
				RoofB.Floor.AddBox(BX0, BX1, BY0, BY1, BastionZ - 0.08f, BastionZ, false, false, false, false, false, true);
				// 4 wide stone steps along the inner X face (|X| in [50.6, 52.6], |Y| in [54.6, 60.6])
				const float StepY0 = (SgnY < 0.f) ? -60.6f : 54.6f;
				const float StepY1 = (SgnY < 0.f) ? -54.6f : 60.6f;
				for (int32 s = 0; s < 4; ++s)
				{
					const float A = 50.6f + float(s) * 0.50f;
					const float B = A + 0.50f;
					const float SX0 = (SgnX < 0.f) ? -B : A;
					const float SX1 = (SgnX < 0.f) ? -A : B;
					const float ZTop = RoofZ + float(s + 1) * 0.25f;
					RoofB.RailStone.AddBox(SX0, SX1, StepY0, StepY1, RoofZ, ZTop - 0.05f, false, false, false, false, true, true);
					RoofB.Floor.AddBox(SX0, SX1, StepY0, StepY1, ZTop - 0.05f, ZTop);
				}
				// Corner turret battlements (taller corner stone turret capping the outer corner up to Z = 36.85 m!)
				const float TurretZ = RoofZ + 3.35f; // 36.85 m
				const float OX0 = (SgnX < 0.f) ? MinX : InnerMax, OX1 = (SgnX < 0.f) ? InnerMin : MaxX;
				const float OY0 = (SgnY < 0.f) ? MinY : InnerMax, OY1 = (SgnY < 0.f) ? InnerMin : MaxY;
				const float SpanX0 = (SgnX < 0.f) ? MinX : 52.0f, SpanX1 = (SgnX < 0.f) ? -52.0f : MaxX;
				const float SpanY0 = (SgnY < 0.f) ? MinY : 52.0f, SpanY1 = (SgnY < 0.f) ? -52.0f : MaxY;
				RoofB.OuterStone.AddBox(OX0, OX1, SpanY0, SpanY1, CopingZ, TurretZ);
				RoofB.OuterStone.AddBox(SpanX0, SpanX1, OY0, OY1, CopingZ, TurretZ);
				RoofB.Trim.AddBox(OX0 - 0.06f, OX1 + 0.06f, SpanY0 - 0.06f, SpanY1 + 0.06f, TurretZ, TurretZ + 0.16f);
				RoofB.Trim.AddBox(SpanX0 - 0.06f, SpanX1 + 0.06f, OY0 - 0.06f, OY1 + 0.06f, TurretZ, TurretZ + 0.16f);
				// Golden corner spire finial & heraldic watch banners!
				if (CastleFinialMesh)
				{
					AddRoofMesh(CastleFinialMesh, RoofGold, FVector(SgnX * 63.3f, SgnY * 63.3f, TurretZ + 0.16f), FVector(0.95f, 0.95f, 1.85f), 0.f, false);
				}
				const bool bRed = ((SgnX > 0.f) == (SgnY > 0.f));
				AddRoofBanner(bRed,  SgnX * 62.42f, SgnY * 57.6f, TurretZ - 0.15f, 1.7f, 3.0f, SgnX < 0.f ? 0.f : 180.f);
				AddRoofBanner(!bRed, SgnX * 57.6f, SgnY * 62.42f, TurretZ - 0.15f, 1.7f, 3.0f, SgnY < 0.f ? 90.f : -90.f);
				// Safety railings guarding the raised platform's non-stair inner edges
				const float InX = SgnX * 52.74f;
				const float InY = SgnY * 52.74f;
				AddRailTo(RoofB, FVector(SgnX * 62.4f, InY, BastionZ), FVector(InX, InY, BastionZ));
				AddRailTo(RoofB, FVector(InX, InY, BastionZ), FVector(InX, SgnY * 54.45f, BastionZ));
				AddRailTo(RoofB, FVector(InX, SgnY * 60.75f, BastionZ), FVector(InX, SgnY * 62.4f, BastionZ));
			}
		}

		// 8.4 Four Open-Air Stairwell Exit Pavilions (safety balustrades + Gothic exit arches framing Floor 5 -> Rooftop stairs!)
		for (const FGrandStairSpec& S : GrandStairs())
		{
			if (!S.bOpensToRoof) { continue; }
			const float WellEdgeX = S.bClimbNorth ? (S.HoleX0 - 0.14f) : (S.HoleX1 + 0.14f);
			const float WellBackX = S.bClimbNorth ? (S.HoleX1 - 0.18f) : (S.HoleX0 + 0.18f);
			// Safety balustrades on both long sides + front lower-flight drop (leaving UpperY0..UpperY1 exit wide open!)
			AddRailTo(RoofB, FVector(WellBackX, S.HoleY0 - 0.14f, RoofZ), FVector(WellEdgeX, S.HoleY0 - 0.14f, RoofZ));
			AddRailTo(RoofB, FVector(WellBackX, S.HoleY1 + 0.14f, RoofZ), FVector(WellEdgeX, S.HoleY1 + 0.14f, RoofZ));
			if (S.HoleY1 + 0.14f - (S.UpperY1 - 0.10f) > 0.25f)
			{
				AddRailTo(RoofB, FVector(WellEdgeX, S.UpperY1 - 0.10f, RoofZ), FVector(WellEdgeX, S.HoleY1 + 0.14f, RoofZ));
			}
			if ((S.UpperY0 + 0.10f) - (S.HoleY0 - 0.14f) > 0.25f)
			{
				AddRailTo(RoofB, FVector(WellEdgeX, S.HoleY0 - 0.14f, RoofZ), FVector(WellEdgeX, S.UpperY0 + 0.10f, RoofZ));
			}
			// Monumental pointed Gothic portal archway framing the stairwell exit onto the Rooftop!
			const float SgnX = S.bClimbNorth ? 1.f : -1.f;
			const float MidY = (S.UpperY0 + S.UpperY1) * 0.5f; // +/- 15.70 m
			const float PortalX = SgnX * 50.9f;
			const float ColY0 = MidY - 2.65f, ColY1 = MidY + 2.65f; // 4.2 m clear width for the 3.8 m flight!
			for (const float CY : { ColY0, ColY1 })
			{
				RoofB.CeilingDark.AddBox(PortalX - 0.65f, PortalX + 0.65f, CY - 0.65f, CY + 0.65f, RoofZ, RoofZ + 0.35f);
				if (CastleColumnMesh)
				{
					AddRoofMesh(CastleColumnMesh, RoofTrim, FVector(PortalX, CY, RoofZ + 0.35f), FVector(1.05f, 1.05f, 4.55f), 0.f, true);
				}
				else
				{
					RoofB.Trim.AddBox(PortalX - 0.50f, PortalX + 0.50f, CY - 0.50f, CY + 0.50f, RoofZ + 0.35f, RoofZ + 4.90f);
				}
			}
			if (CastleArchMesh)
			{
				AddRoofMesh(CastleArchMesh, RoofTrim, FVector(PortalX, MidY, RoofZ + 3.55f), FVector(0.85f, 5.30f, 2.15f), 0.f, false);
			}
			if (CastleFinialMesh)
			{
				AddRoofMesh(CastleFinialMesh, RoofGold, FVector(PortalX, MidY, RoofZ + 5.75f), FVector(0.75f, 0.75f, 1.45f), 0.f, false);
			}
		}

		// 8.5 Central Sovereign Sky Sanctuary at (0, 0): 3-step octagonal platform + 8-column Gothic crown colonnade!
		RoofB.Trim.AddPrism(0.f, 0.f, 10.0f, RoofZ,         RoofZ + 0.16f, 8, UE_PI / 8.f, true, false);
		RoofB.Trim.AddPrism(0.f, 0.f,  9.1f, RoofZ + 0.16f, RoofZ + 0.32f, 8, UE_PI / 8.f, true, false);
		RoofB.CeilingDark.AddPrism(0.f, 0.f, 8.2f, RoofZ + 0.32f, RoofZ + 0.48f, 8, UE_PI / 8.f, true, false);
		const float SanctZ = RoofZ + 0.48f; // 33.98 m
		// Central gilded royal beacon monument
		RoofB.Trim.AddPrism(0.f, 0.f, 2.15f, SanctZ, SanctZ + 0.45f, 8, UE_PI / 8.f, true, false);
		RoofB.CeilingDark.AddPrism(0.f, 0.f, 1.55f, SanctZ + 0.45f, SanctZ + 1.55f, 8, UE_PI / 8.f, true, false);
		RoofB.Gold.AddPrism(0.f, 0.f, 1.70f, SanctZ + 1.55f, SanctZ + 1.75f, 8, UE_PI / 8.f, true, false);
		if (CastleFinialMesh)
		{
			AddRoofMesh(CastleFinialMesh, RoofGold, FVector(0.f, 0.f, SanctZ + 1.75f), FVector(1.35f, 1.35f, 2.35f), 0.f, false);
		}
		// 8 grand columns + 8 pointed Gothic arches encircling the Sky Sanctuary (open to the sky overhead!)
		constexpr float ColR = 6.8f;
		const float ArchR = ColR * FMath::Cos(UE_PI / 8.f); // 6.282 m
		for (int32 i = 0; i < 8; ++i)
		{
			const float ColAng = UE_PI / 8.f + float(i) * (UE_TWO_PI / 8.f);
			const float CX = FMath::Cos(ColAng) * ColR, CY = FMath::Sin(ColAng) * ColR;
			RoofB.CeilingDark.AddBox(CX - 0.72f, CX + 0.72f, CY - 0.72f, CY + 0.72f, SanctZ, SanctZ + 0.35f);
			if (CastleColumnMesh)
			{
				AddRoofMesh(CastleColumnMesh, RoofTrim, FVector(CX, CY, SanctZ + 0.35f), FVector(1.18f, 1.18f, 4.95f), 0.f, true);
			}
			else
			{
				RoofB.Trim.AddBox(CX - 0.55f, CX + 0.55f, CY - 0.55f, CY + 0.55f, SanctZ + 0.35f, SanctZ + 5.30f);
			}
			const float MidAng = float(i) * (UE_TWO_PI / 8.f);
			if (CastleArchMesh)
			{
				AddRoofMesh(CastleArchMesh, RoofTrim,
					FVector(FMath::Cos(MidAng) * ArchR, FMath::Sin(MidAng) * ArchR, SanctZ + 3.45f),
					FVector(0.75f, 5.25f, 2.05f), FMath::RadiansToDegrees(MidAng), false);
			}
			if (CastleFinialMesh)
			{
				AddRoofMesh(CastleFinialMesh, RoofGold, FVector(CX, CY, SanctZ + 5.30f), FVector(0.60f, 0.60f, 1.15f), 0.f, false);
			}
			AddRoofBanner((i & 1) == 0, FMath::Cos(ColAng) * (ColR + 0.55f), FMath::Sin(ColAng) * (ColR + 0.55f),
				SanctZ + 4.75f, 1.35f, 3.3f, FMath::RadiansToDegrees(ColAng));
		}

		// 8.6 24 Blazing Rooftop Iron Watch-Braziers (animated M_Flame + embers; sunlit Channel 0, zero BakedLight emitters!)
		for (const FVector2D& Pos : RoofBraziers())
		{
			const float BX = float(Pos.X), BY = float(Pos.Y);
			const float BZ = FloorHeightAt(BX, BY, RoofZ + 0.5f);
			RoofB.Trim.AddPrism(BX, BY, 0.72f, BZ, BZ + 0.32f, 8, UE_PI / 8.f, true, false);
			if (CastleBrazierMesh)
			{
				AddRoofMesh(CastleBrazierMesh, RoofIron, FVector(BX, BY, BZ + 0.32f), FVector(1.05f, 1.05f, 1.15f), 0.f, true);
			}
			else
			{
				RoofB.Iron.AddPrism(BX, BY, 0.45f, BZ + 0.32f, BZ + 1.45f, 8, 0.f, true, false);
			}
			RoofB.Embers.AddPrism(BX, BY, 0.39f, BZ + 1.31f, BZ + 1.40f, 8, 0.f, true, false);
			const float Phase = float(FlameIndex++) * 2.11f;
			FlameComp->AddFlame({ Origin + FVector(BX, BY, BZ + 1.44f) * CM, 88.f, 146.f, 23.f, Phase, 0.94f, 1.20f });
			FlameComp->AddFlame({ Origin + FVector(BX + 0.12f, BY - 0.10f, BZ + 1.44f) * CM, 58.f, 102.f, 28.f, Phase + 3.2f, 0.86f, 1.00f });
		}

		// 8.7 Distant dark-slate valley floor surrounding the castle base at Z = 0 m (visual horizon below the 33.5 m battlements!)
		constexpr float Horizon = 700.f;
		RoofB.DecorativeNoCol.AddBox(-Horizon, MinX, -Horizon, Horizon, -1.0f, 0.0f, true, true, true, true, false, true);
		RoofB.DecorativeNoCol.AddBox(MaxX, Horizon, -Horizon, Horizon, -1.0f, 0.0f, true, true, true, true, false, true);
		RoofB.DecorativeNoCol.AddBox(MinX, MaxX, -Horizon, MinY, -1.0f, 0.0f, true, true, true, true, false, true);
		RoofB.DecorativeNoCol.AddBox(MinX, MaxX, MaxY, Horizon, -1.0f, 0.0f, true, true, true, true, false, true);

		auto CommitRoof = [&](const FGrandMeshBuilder& B, UMaterialInterface* Mat, bool bCollide)
		{
			if (UProceduralMeshComponent* PMC = B.Commit(this, Root, Mat, bCollide, true))
			{
				Generated.Add(PMC);
			}
		};
		CommitRoof(RoofB.OuterStone,      RoofMoss,   true);
		CommitRoof(RoofB.InnerStone,      RoofAshlar, true);
		CommitRoof(RoofB.Floor,           RoofCobble, true);
		CommitRoof(RoofB.CeilingDark,     RoofDark,   true);
		CommitRoof(RoofB.Trim,            RoofTrim,   true);
		CommitRoof(RoofB.RailStone,       RoofRail,   true);
		CommitRoof(RoofB.Wood,            RoofWood,   true);
		CommitRoof(RoofB.Iron,            RoofIron,   true);
		CommitRoof(RoofB.Gold,            RoofGold,   true);
		CommitRoof(RoofB.Embers,          EmberMat,   false);
		CommitRoof(RoofB.DecorativeNoCol, RoofDark,   false);
	}

	FlameComp->BuildMesh();

	// =========================================================================
	// 9. COMMIT ALL PER-ROOM PROCEDURAL MESHES (INDOOR CHANNEL 1 BAKED TORCHLIGHT)
	// =========================================================================
	for (int32 r = 0; r < NumRooms; ++r)
	{
		auto CommitOne = [&](const FGrandMeshBuilder& B, UMaterialInterface* Mat, bool bCollide)
		{
			if (UProceduralMeshComponent* PMC = B.Commit(this, Root, Mat, bCollide, false))
			{
				Generated.Add(PMC);
			}
		};
		CommitOne(RB[r].OuterStone,      MossStone,    true);
		CommitOne(RB[r].InnerStone,      AshlarStone,  true);
		CommitOne(RB[r].Floor,           CobbleFloor,  true);
		CommitOne(RB[r].CeilingDark,     DarkStone,    true);
		CommitOne(RB[r].Trim,            TrimStone,    true);
		CommitOne(RB[r].RailStone,       RailStoneMat, true);
		CommitOne(RB[r].Wood,            OakWood,      true);
		CommitOne(RB[r].Iron,            WroughtIron,  true);
		CommitOne(RB[r].Gold,            GoldMetal,    true);
		CommitOne(RB[r].Crimson,         ThroneVelvet, true);
		CommitOne(RB[r].Embers,          EmberMat,     false);
		CommitOne(RB[r].DecorativeNoCol, TrimStone,    false);
	}

	// =========================================================================
	// 10. OPEN GOLDEN-HOUR SKY ATMOSPHERE (ROOFTOP) + SUBTLE DEPTH HAZE
	// =========================================================================
	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>())
	{
		Fog->SetVisibility(true);
		Fog->SetRelativeLocation(FVector(0.f, 0.f, BaseZ * CM));
		Fog->SetFogDensity(0.0012f);
		Fog->SetFogHeightFalloff(0.05f);
		Fog->SetFogMaxOpacity(0.55f);
		Fog->SetStartDistance(2600.f);
		Fog->SetFogInscatteringColor(FLinearColor(0.24f, 0.21f, 0.18f));
		Fog->SetDirectionalInscatteringColor(FLinearColor(0.55f, 0.42f, 0.26f));
		Fog->SkyAtmosphereAmbientContributionColorScale = FLinearColor(0.20f, 0.20f, 0.20f);
		Fog->MarkRenderStateDirty();
	}
	if (USkyAtmosphereComponent* Atmosphere = FindComponentByClass<USkyAtmosphereComponent>())
	{
		Atmosphere->SetVisibility(true);
	}
}
