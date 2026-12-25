// The big old 3+ storey mossy-stone castle across the lake on the Lake map (World/LakeCastleRules.h).
// Walls wear the user's mossy stone block wall photo (T_LakeCastleStone -> M_LakeCastleStone) with exact
// castle-local metre UVs so rotated facades, pointed Gothic arches, buttresses, battlements and 12-sided
// corner bastion towers never stretch or distort the stonework.

#include "World/LakeWorld.h"
#include "World/LakeCastleRules.h"
#include "World/ShadowPainter.h"

#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace LakeCastleBuildLocal
{
	constexpr float CM = 100.f;

	/**
	 * Builds flat-shaded static procedural meshes in castle-local metres, transforming to world cm with
	 * exact upright metre-scale UVs (TileW x TileH) for seamless mossy stone walls, arches and towers.
	 */
	struct FCastleMeshBuilder
	{
		FLakeTerrain::FFrame Frame;
		FVector OriginCm = FVector::ZeroVector;
		float BaseZ = 0.f;
		float TileW = LakeCastleRules::WallTileW;
		float TileH = LakeCastleRules::WallTileH;

		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> T;

		FVector ToWorld(float LX, float LY, float LZ) const
		{
			const FVector2D W = Frame.ToWorld(LX, LY);
			return OriginCm + FVector(W.X * CM, W.Y * CM, (BaseZ + LZ) * CM);
		}

		FVector ToWorldNormal(const FVector& LocalN) const
		{
			return FVector(
				Frame.AxisX.X * LocalN.X + Frame.AxisY.X * LocalN.Y,
				Frame.AxisX.Y * LocalN.X + Frame.AxisY.Y * LocalN.Y,
				LocalN.Z).GetSafeNormal();
		}

		void AddTri(const FVector& A, const FVector& B, const FVector& C,
			const FVector2D& UVA, const FVector2D& UVB, const FVector2D& UVC, const FVector& WorldOutN)
		{
			const FVector UnitN = WorldOutN.GetSafeNormal();
			if (UnitN.IsNearlyZero())
			{
				return;
			}
			const int32 Base = V.Num();
			// Unreal front-face winding has Cross(B-A, C-A) opposite to the outward normal.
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
			const FVector2D& UVA, const FVector2D& UVB, const FVector2D& UVC, const FVector2D& UVD, const FVector& WorldOutN)
		{
			AddTri(A, B, C, UVA, UVB, UVC, WorldOutN);
			AddTri(A, C, D, UVA, UVC, UVD, WorldOutN);
		}

		/** Axis-aligned box in castle-local metres with upright metre-scale UVs on all 6 faces. */
		void AddBox(float X0, float X1, float Y0, float Y1, float Z0, float Z1, bool bSkipTop = false, bool bSkipBottom = false)
		{
			if (X1 - X0 < 0.005f || Y1 - Y0 < 0.005f || Z1 - Z0 < 0.005f)
			{
				return;
			}
			const FVector P000 = ToWorld(X0, Y0, Z0), P100 = ToWorld(X1, Y0, Z0);
			const FVector P010 = ToWorld(X0, Y1, Z0), P110 = ToWorld(X1, Y1, Z0);
			const FVector P001 = ToWorld(X0, Y0, Z1), P101 = ToWorld(X1, Y0, Z1);
			const FVector P011 = ToWorld(X0, Y1, Z1), P111 = ToWorld(X1, Y1, Z1);

			const float UX0 = X0 / TileW, UX1 = X1 / TileW;
			const float UY0 = Y0 / TileW, UY1 = Y1 / TileW;
			const float VZ0 = -Z0 / TileH, VZ1 = -Z1 / TileH;

			// +Y front face (faces the lake)
			AddQuad(P010, P110, P111, P011, { UX0, VZ0 }, { UX1, VZ0 }, { UX1, VZ1 }, { UX0, VZ1 }, ToWorldNormal(FVector(0, 1, 0)));
			// -Y back face
			AddQuad(P100, P000, P001, P101, { -UX1, VZ0 }, { -UX0, VZ0 }, { -UX0, VZ1 }, { -UX1, VZ1 }, ToWorldNormal(FVector(0, -1, 0)));
			// +X east side face
			AddQuad(P110, P100, P101, P111, { -UY1, VZ0 }, { -UY0, VZ0 }, { -UY0, VZ1 }, { -UY1, VZ1 }, ToWorldNormal(FVector(1, 0, 0)));
			// -X west side face
			AddQuad(P000, P010, P011, P001, { UY0, VZ0 }, { UY1, VZ0 }, { UY1, VZ1 }, { UY0, VZ1 }, ToWorldNormal(FVector(-1, 0, 0)));
			// +Z top face
			if (!bSkipTop)
			{
				AddQuad(P001, P101, P111, P011, { UX0, Y0 / TileH }, { UX1, Y0 / TileH }, { UX1, Y1 / TileH }, { UX0, Y1 / TileH }, FVector::UpVector);
			}
			// -Z bottom face
			if (!bSkipBottom)
			{
				AddQuad(P010, P110, P100, P000, { UX0, Y1 / TileH }, { UX1, Y1 / TileH }, { UX1, Y0 / TileH }, { UX0, Y0 / TileH }, FVector::DownVector);
			}
		}

		/**
		 * Pointed Gothic arch spandrel spanning Along [A0..A1], Fixed [F0..F1], Z [SpringZ..TopZ] with arch apex
		 * at ApexZ (SpringZ < ApexZ <= TopZ). Continuous stone UVs match the surrounding wall seamlessly.
		 */
		void AddPointedArchSpandrel(bool bAlongX, float F0, float F1, float A0, float A1, float SpringZ, float ApexZ, float TopZ, int32 Segs = 10)
		{
			const float MidA = (A0 + A1) * 0.5f;
			const float HalfSpan = (A1 - A0) * 0.5f;
			const float ArchH = FMath::Max(ApexZ - SpringZ, 0.05f);
			if (HalfSpan < 0.05f || TopZ <= SpringZ + 0.02f)
			{
				return;
			}
			auto Pt = [&](float A, float F, float Z) { return bAlongX ? ToWorld(A, F, Z) : ToWorld(F, A, Z); };
			auto CurveZ = [&](float A) -> float
			{
				const float S = FMath::Clamp(FMath::Abs(A - MidA) / HalfSpan, 0.f, 1.f);
				// Classic Gothic pointed arch curve: two circular arcs meeting cleanly at the apex.
				const float U = (S + 0.5f) / 1.5f;
				const float Arc = FMath::Sqrt(FMath::Max(0.f, 1.f - U * U));
				const float Arc0 = FMath::Sqrt(1.f - (0.5f / 1.5f) * (0.5f / 1.5f));
				return SpringZ + ArchH * (Arc / Arc0);
			};

			const FVector NPos = ToWorldNormal(bAlongX ? FVector(0, 1, 0) : FVector(1, 0, 0));
			const FVector NNeg = -NPos;
			for (int32 i = 0; i < Segs; ++i)
			{
				const float X0 = FMath::Lerp(A0, A1, float(i) / Segs);
				const float X1 = FMath::Lerp(A0, A1, float(i + 1) / Segs);
				const float Z0 = CurveZ(X0);
				const float Z1 = CurveZ(X1);
				const float U0 = X0 / TileW, U1 = X1 / TileW;
				const float VTop = -TopZ / TileH, V0 = -Z0 / TileH, V1 = -Z1 / TileH;

				// +Fixed face
				AddQuad(Pt(X0, F1, Z0), Pt(X1, F1, Z1), Pt(X1, F1, TopZ), Pt(X0, F1, TopZ),
					{ U0, V0 }, { U1, V1 }, { U1, VTop }, { U0, VTop }, NPos);
				// -Fixed face
				AddQuad(Pt(X1, F0, Z1), Pt(X0, F0, Z0), Pt(X0, F0, TopZ), Pt(X1, F0, TopZ),
					{ -U1, V1 }, { -U0, V0 }, { -U0, VTop }, { -U1, VTop }, NNeg);
				// Underside arch soffit (faces downward/inward into the opening)
				const FVector SegDir = (Pt(X1, F0, Z1) - Pt(X0, F0, Z0)).GetSafeNormal();
				const FVector ThickDir = (Pt(X0, F1, Z0) - Pt(X0, F0, Z0)).GetSafeNormal();
				FVector SoffitN = FVector::CrossProduct(SegDir, ThickDir).GetSafeNormal();
				if (SoffitN.Z > 0.f)
				{
					SoffitN = -SoffitN;
				}
				const float VF0 = F0 / TileW, VF1 = F1 / TileW;
				AddQuad(Pt(X0, F0, Z0), Pt(X1, F0, Z1), Pt(X1, F1, Z1), Pt(X0, F1, Z0),
					{ U0, VF0 }, { U1, VF0 }, { U1, VF1 }, { U0, VF1 }, SoffitN);
				// Top strip
				AddQuad(Pt(X0, F0, TopZ), Pt(X1, F0, TopZ), Pt(X1, F1, TopZ), Pt(X0, F1, TopZ),
					{ U0, VF0 }, { U1, VF0 }, { U1, VF1 }, { U0, VF1 }, FVector::UpVector);
			}
		}

		/** Regular N-gon tower drum with exact integer cylindrical UV wrap (zero seam around circumference). */
		void AddPrism(float CX, float CY, float Radius, float Z0, float Z1, int32 Sides, float AngleOffsetRad = 0.f,
			bool bTopCap = true, bool bBottomCap = false)
		{
			const float Circumference = UE_TWO_PI * Radius;
			const float TilesAround = float(FMath::Max(2, FMath::RoundToInt(Circumference / TileW)));
			const float V0 = -Z0 / TileH;
			const float V1 = -Z1 / TileH;
			for (int32 i = 0; i < Sides; ++i)
			{
				const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
				const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
				const FVector P0 = ToWorld(CX + FMath::Cos(A0) * Radius, CY + FMath::Sin(A0) * Radius, Z0);
				const FVector P1 = ToWorld(CX + FMath::Cos(A1) * Radius, CY + FMath::Sin(A1) * Radius, Z0);
				const FVector P2 = ToWorld(CX + FMath::Cos(A0) * Radius, CY + FMath::Sin(A0) * Radius, Z1);
				const FVector P3 = ToWorld(CX + FMath::Cos(A1) * Radius, CY + FMath::Sin(A1) * Radius, Z1);
				const float AMid = (A0 + A1) * 0.5f;
				const FVector OutN = ToWorldNormal(FVector(FMath::Cos(AMid), FMath::Sin(AMid), 0.f));
				const float U0 = TilesAround * float(i) / Sides;
				const float U1 = TilesAround * float(i + 1) / Sides;
				AddQuad(P0, P1, P3, P2, { U0, V0 }, { U1, V0 }, { U1, V1 }, { U0, V1 }, OutN);
			}
			if (bTopCap)
			{
				const FVector Center = ToWorld(CX, CY, Z1);
				const FVector2D UVC(CX / TileW, CY / TileH);
				for (int32 i = 0; i < Sides; ++i)
				{
					const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
					const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
					const float X0 = CX + FMath::Cos(A0) * Radius, Y0 = CY + FMath::Sin(A0) * Radius;
					const float X1 = CX + FMath::Cos(A1) * Radius, Y1 = CY + FMath::Sin(A1) * Radius;
					AddTri(Center, ToWorld(X0, Y0, Z1), ToWorld(X1, Y1, Z1), UVC, { X0 / TileW, Y0 / TileH }, { X1 / TileW, Y1 / TileH }, FVector::UpVector);
				}
			}
			if (bBottomCap)
			{
				const FVector Center = ToWorld(CX, CY, Z0);
				const FVector2D UVC(CX / TileW, CY / TileH);
				for (int32 i = 0; i < Sides; ++i)
				{
					const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
					const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
					const float X0 = CX + FMath::Cos(A0) * Radius, Y0 = CY + FMath::Sin(A0) * Radius;
					const float X1 = CX + FMath::Cos(A1) * Radius, Y1 = CY + FMath::Sin(A1) * Radius;
					AddTri(Center, ToWorld(X1, Y1, Z0), ToWorld(X0, Y0, Z0), UVC, { X1 / TileW, Y1 / TileH }, { X0 / TileW, Y0 / TileH }, FVector::DownVector);
				}
			}
		}

		/** A curved parapet ring segment on an N-gon tower (used for front watchtower battlements with stair gap). */
		void AddRingArcWall(float CX, float CY, float InnerR, float OuterR, float Z0, float Z1, float A0, float A1)
		{
			const float ArcLen = FMath::Abs(A1 - A0) * OuterR;
			const float ULen = ArcLen / TileW;
			const float V0 = -Z0 / TileH, V1 = -Z1 / TileH;
			const FVector O0B = ToWorld(CX + FMath::Cos(A0) * OuterR, CY + FMath::Sin(A0) * OuterR, Z0);
			const FVector O1B = ToWorld(CX + FMath::Cos(A1) * OuterR, CY + FMath::Sin(A1) * OuterR, Z0);
			const FVector O0T = ToWorld(CX + FMath::Cos(A0) * OuterR, CY + FMath::Sin(A0) * OuterR, Z1);
			const FVector O1T = ToWorld(CX + FMath::Cos(A1) * OuterR, CY + FMath::Sin(A1) * OuterR, Z1);
			const FVector I0B = ToWorld(CX + FMath::Cos(A0) * InnerR, CY + FMath::Sin(A0) * InnerR, Z0);
			const FVector I1B = ToWorld(CX + FMath::Cos(A1) * InnerR, CY + FMath::Sin(A1) * InnerR, Z0);
			const FVector I0T = ToWorld(CX + FMath::Cos(A0) * InnerR, CY + FMath::Sin(A0) * InnerR, Z1);
			const FVector I1T = ToWorld(CX + FMath::Cos(A1) * InnerR, CY + FMath::Sin(A1) * InnerR, Z1);
			const float AMid = (A0 + A1) * 0.5f;
			const FVector OutN = ToWorldNormal(FVector(FMath::Cos(AMid), FMath::Sin(AMid), 0.f));
			const FVector End0N = ToWorldNormal(FVector(FMath::Sin(A0), -FMath::Cos(A0), 0.f));
			const FVector End1N = ToWorldNormal(FVector(-FMath::Sin(A1), FMath::Cos(A1), 0.f));
			const float UT = (OuterR - InnerR) / TileW;
			AddQuad(O0B, O1B, O1T, O0T, { 0, V0 }, { ULen, V0 }, { ULen, V1 }, { 0, V1 }, OutN);
			AddQuad(I1B, I0B, I0T, I1T, { 0, V0 }, { ULen, V0 }, { ULen, V1 }, { 0, V1 }, -OutN);
			AddQuad(I0T, O0T, O1T, I1T, { 0, 0 }, { UT, 0 }, { UT, ULen }, { 0, ULen }, FVector::UpVector);
			AddQuad(I0B, O0B, O0T, I0T, { 0, V0 }, { UT, V0 }, { UT, V1 }, { 0, V1 }, End0N);
			AddQuad(O1B, I1B, I1T, O1T, { 0, V0 }, { UT, V0 }, { UT, V1 }, { 0, V1 }, End1N);
		}

		/**
		 * Sloped rectangular beam extruded from local P0 to P1 with horizontal perpendicular SideDir,
		 * half-width HalfW, and vertical cross-section [ZOffBot, ZOffTop] (vertical ends meet posts flush).
		 */
		void AddSlopedBeam(const FVector& P0, const FVector& P1, const FVector2D& SideDir, float HalfW, float ZOffBot, float ZOffTop)
		{
			const FVector Delta = P1 - P0;
			const float Len = Delta.Size();
			if (Len < 0.005f || HalfW < 0.002f || ZOffTop - ZOffBot < 0.002f)
			{
				return;
			}
			const FVector R(SideDir.X * HalfW, SideDir.Y * HalfW, 0.f);
			const FVector A0 = ToWorld(P0.X - R.X, P0.Y - R.Y, P0.Z + ZOffBot);
			const FVector A1 = ToWorld(P0.X + R.X, P0.Y + R.Y, P0.Z + ZOffBot);
			const FVector A2 = ToWorld(P0.X + R.X, P0.Y + R.Y, P0.Z + ZOffTop);
			const FVector A3 = ToWorld(P0.X - R.X, P0.Y - R.Y, P0.Z + ZOffTop);
			const FVector B0 = ToWorld(P1.X - R.X, P1.Y - R.Y, P1.Z + ZOffBot);
			const FVector B1 = ToWorld(P1.X + R.X, P1.Y + R.Y, P1.Z + ZOffBot);
			const FVector B2 = ToWorld(P1.X + R.X, P1.Y + R.Y, P1.Z + ZOffTop);
			const FVector B3 = ToWorld(P1.X - R.X, P1.Y - R.Y, P1.Z + ZOffTop);

			const FVector WRight = ToWorldNormal(FVector(SideDir.X, SideDir.Y, 0.f));
			const FVector2D HDir = FVector2D(Delta.X, Delta.Y).GetSafeNormal();
			const FVector WEnd = ToWorldNormal(FVector(HDir.X, HDir.Y, 0.f));
			FVector LocalTopN = FVector::CrossProduct(FVector(SideDir.X, SideDir.Y, 0.f), Delta).GetSafeNormal();
			if (LocalTopN.Z < 0.f)
			{
				LocalTopN = -LocalTopN;
			}
			const FVector WTop = ToWorldNormal(LocalTopN);
			const float ULen = Len / TileW;
			const float VH = (ZOffTop - ZOffBot) / TileH;
			const float UW = (2.f * HalfW) / TileW;

			// +Side face, -Side face, Top face, Bottom face, Start & End caps
			AddQuad(A1, B1, B2, A2, { 0, 0 }, { ULen, 0 }, { ULen, VH }, { 0, VH }, WRight);
			AddQuad(B0, A0, A3, B3, { 0, 0 }, { ULen, 0 }, { ULen, VH }, { 0, VH }, -WRight);
			AddQuad(A3, A2, B2, B3, { 0, 0 }, { UW, 0 }, { UW, ULen }, { 0, ULen }, WTop);
			AddQuad(A0, B0, B1, A1, { 0, 0 }, { ULen, 0 }, { ULen, UW }, { 0, UW }, -WTop);
			AddQuad(A0, A1, A2, A3, { 0, 0 }, { UW, 0 }, { UW, VH }, { 0, VH }, -WEnd);
			AddQuad(B1, B0, B3, B2, { 0, 0 }, { UW, 0 }, { UW, VH }, { 0, VH }, WEnd);
		}

		UProceduralMeshComponent* Build(AActor* Owner, USceneComponent* Root, UMaterialInterface* Mat, bool bCollide, bool bIndoors = false) const
		{
			if (V.Num() == 0)
			{
				return nullptr;
			}
			UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
			PMC->SetupAttachment(Root);
			PMC->bUseAsyncCooking = false;
			PMC->SetMobility(EComponentMobility::Static);
			if (bIndoors)
			{
				PMC->SetLightingChannels(false, true, false);
			}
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

	struct FArchOpening
	{
		float A0, A1;
		float Z0;       // sill (or floor for doorways)
		float SpringZ;  // height where pointed arch starts curving inward
		float ApexZ;    // top apex of pointed arch
		bool bWindow = true;
	};

	/** Subtract rectangular stairwell cutouts from a floor slab rectangle (same clean decomposition as LakeWorldCastleLower). */
	TArray<FBox2D> SubtractHoles(const FBox2D& BaseRect, const TArray<FBox2D>& Holes)
	{
		TArray<FBox2D> Out = { BaseRect };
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
}

void ALakeWorld::BuildLakeCastle()
{
	using namespace LakeCastleRules;
	using namespace LakeCastleBuildLocal;

	if (!Terrain.HasLakeCastle())
	{
		return;
	}

	const FLakeTerrain::FFrame Frame = Terrain.LakeCastleFrame();
	const float BaseZ = Terrain.LakeCastleBaseZ();
	const FVector Origin = GetActorLocation();
	const FQuat FrameRot(FVector::UpVector, FMath::DegreesToRadians(Frame.YawDegrees()));

	// Materials: the user's mossy stone wall photo (M_LakeCastleStone) for ALL castle walls, towers, gatehouse & battlements!
	// Floors, steps, spires and trim use weathered dark/grey ancient stone & charcoal slate so they harmonize naturally
	// with the pale rough limestone blocks and woodland green moss/ivy of the user's photo.
	UMaterialInterface* const StoneOut = MatLakeCastleStone ? MatLakeCastleStone.Get() : (MatCastleStone ? MatCastleStone.Get() : MatRock.Get());
	UMaterialInterface* const StoneIn = Shade(StoneOut);
	UMaterialInterface* const DarkStone = MatCastleStoneDark ? MatCastleStoneDark.Get() : MatRock.Get();
	UMaterialInterface* const DarkStoneIn = Shade(DarkStone);
	UMaterialInterface* const FloorOut = MatRock ? MatRock.Get() : (MatConcrete ? MatConcrete.Get() : DarkStone);
	UMaterialInterface* const FloorIn = Shade(FloorOut);
	UMaterialInterface* const StepMat = MatConcrete ? MatConcrete.Get() : FloorOut;
	UMaterialInterface* const StepMatIn = Shade(StepMat);
	UMaterialInterface* const OakWood = MatCastleWood ? MatCastleWood.Get() : MatWood.Get();
	UMaterialInterface* const OakWoodIn = Shade(OakWood);
	UMaterialInterface* const Iron = MatCastleIron ? MatCastleIron.Get() : MatMetal.Get();
	UMaterialInterface* const IronIn = Shade(Iron);
	UMaterialInterface* const DarkSpire = MatRoof ? MatRoof.Get() : DarkStone;
	// Dark non-reflective slit interior (charcoal matte stone so arrow-slits read as deep shadow, never shiny blue glass).
	UMaterialInterface* const SlitDark = DarkStoneIn ? DarkStoneIn : DarkStone;

	auto MakeBuilder = [&](float TW = WallTileW, float TH = WallTileH) -> FCastleMeshBuilder
	{
		FCastleMeshBuilder B;
		B.Frame = Frame;
		B.OriginCm = Origin;
		B.BaseZ = BaseZ;
		B.TileW = TW;
		B.TileH = TH;
		return B;
	};
	auto Commit = [&](const FCastleMeshBuilder& B, UMaterialInterface* Mat, bool bCollide, bool bIndoors = false)
	{
		if (UProceduralMeshComponent* PMC = B.Build(this, Root, Mat, bCollide, bIndoors))
		{
			Generated.Add(PMC);
		}
	};
	auto WorldAt = [&](float LX, float LY, float LZ) -> FVector
	{
		const FVector2D W = Frame.ToWorld(LX, LY);
		return Origin + FVector(W.X * CM, W.Y * CM, (BaseZ + LZ) * CM);
	};

	// Helper: build a wall segment along X (Fixed = Y) or along Y (Fixed = X), with pointed Gothic arched openings.
	auto AddArchedWall = [&](FCastleMeshBuilder& B, FCastleMeshBuilder& TrimB, bool bAlongX,
		float F0, float F1, float A0, float A1, float Z0, float Z1, TArray<FArchOpening> Openings, bool bAddSills, float OutSign)
	{
		auto Box = [&](FCastleMeshBuilder& Target, float PA0, float PA1, float PF0, float PF1, float PZ0, float PZ1)
		{
			if (bAlongX)
			{
				Target.AddBox(PA0, PA1, PF0, PF1, PZ0, PZ1);
			}
			else
			{
				Target.AddBox(PF0, PF1, PA0, PA1, PZ0, PZ1);
			}
		};
		Openings.Sort([](const FArchOpening& L, const FArchOpening& R) { return L.A0 < R.A0; });
		float Cursor = A0;
		const float ExtFace = OutSign > 0.f ? F1 : F0;
		for (const FArchOpening& O : Openings)
		{
			Box(B, Cursor, O.A0, F0, F1, Z0, Z1);
			if (O.Z0 > Z0 + 0.02f)
			{
				Box(B, O.A0, O.A1, F0, F1, Z0, O.Z0);
			}
			if (O.ApexZ < Z1 - 0.02f)
			{
				Box(B, O.A0, O.A1, F0, F1, O.ApexZ, Z1);
			}
			B.AddPointedArchSpandrel(bAlongX, F0, F1, O.A0, O.A1, O.SpringZ, O.ApexZ, O.ApexZ, 10);
			if (bAddSills && O.bWindow)
			{
				const float SF0 = FMath::Min(F0, ExtFace + OutSign * 0.16f);
				const float SF1 = FMath::Max(F1, ExtFace + OutSign * 0.16f);
				Box(TrimB, O.A0 - 0.14f, O.A1 + 0.14f, SF0, SF1, O.Z0 - 0.16f, O.Z0 + 0.02f);
			}
			Cursor = O.A1;
		}
		Box(B, Cursor, A1, F0, F1, Z0, Z1);
	};

	// =========================================================================
	// 1. GROUNDED PLINTH, ENTRANCE STEPS & WEATHERED DARK STONE TRIM
	// =========================================================================
	{
		FCastleMeshBuilder Plinth = MakeBuilder(4.0f, 3.0f);
		// Solid foundation plinth anchoring the entire keep and gatehouse deep below the meadow.
		Plinth.AddBox(-HalfW - 0.35f, HalfW + 0.35f, -HalfD - 0.35f, HalfD + 0.35f, -1.50f, GroundFloorZ - 0.05f);
		Plinth.AddBox(-GateHalfW - 0.35f, GateHalfW + 0.35f, HalfD, GateFrontY + 0.35f, -1.50f, GroundFloorZ - 0.05f);
		// 3 broad weathered stone steps up to the Front Gatehouse archway (Y = +15.2..+16.7).
		for (int32 s = 0; s < 3; ++s)
		{
			const float SY0 = GateFrontY + s * 0.50f;
			const float SY1 = SY0 + 0.52f;
			const float SZ1 = GroundFloorZ - (s + 1) * 0.15f + 0.15f;
			Plinth.AddBox(-GateOpenHalfW - 0.6f, GateOpenHalfW + 0.6f, SY0, SY1, -0.45f, SZ1);
		}
		// 3 broad steps down from the Back Sally-Port archway (Y = -13.5..-12.0).
		for (int32 s = 0; s < 3; ++s)
		{
			const float SY1 = -HalfD - s * 0.50f;
			const float SY0 = SY1 - 0.52f;
			const float SZ1 = GroundFloorZ - (s + 1) * 0.15f + 0.15f;
			Plinth.AddBox(-BackOpenHalfW - 0.5f, BackOpenHalfW + 0.5f, SY0, SY1, -0.45f, SZ1);
		}
		// Flanking low cheek walls beside the front entrance steps (torch pedestals sit on them).
		for (const float Side : { -1.f, 1.f })
		{
			Plinth.AddBox(Side * (GateOpenHalfW + 0.55f) - 0.45f, Side * (GateOpenHalfW + 0.55f) + 0.45f,
				GateFrontY, GateFrontY + 1.65f, -0.45f, GroundFloorZ + 0.65f);
		}
		Commit(Plinth, DarkStone, true, false);
	}

	// =========================================================================
	// 2. THREE FULL WALKABLE INTERIOR STOREYS (EXTERIOR SUNLIT + INTERIOR SHADED)
	// =========================================================================
	FCastleMeshBuilder ExtTrim = MakeBuilder(4.0f, 3.0f);
	FCastleMeshBuilder IntTrim = MakeBuilder(4.0f, 3.0f);
	FCastleMeshBuilder Buttresses = MakeBuilder();

	constexpr float SplitOut = 0.65f; // outer sunlit mossy wall thickness; inner 0.55 m is shaded indoor mossy wall

	for (int32 Storey = 0; Storey < NumInteriorStoreys; ++Storey)
	{
		const float Z0 = FloorZ(Storey);
		const float Z1 = FloorZ(Storey + 1);
		const float Sill = Z0 + (Storey == 0 ? 1.45f : 1.05f);
		const float Spring = Z0 + (Storey == 0 ? 2.95f : 2.75f);
		const float Apex = Z0 + (Storey == 0 ? 3.65f : 3.55f);

		FCastleMeshBuilder WallOut = MakeBuilder();
		FCastleMeshBuilder WallIn = MakeBuilder();

		// ----- Front Wall (Y = +InnerHalfD..+HalfD) flanking the projecting Gatehouse (|X| > GateHalfW) -----
		// Inside the gatehouse (|X| < GateHalfW - WallThick), a wide open Gothic bay connects the main hall to the gatehouse!
		TArray<FArchOpening> FrontOpenings;
		if (Storey == 0)
		{
			FrontOpenings.Add({ -10.5f, -8.9f, Sill, Spring, Apex, true });
			FrontOpenings.Add({ -GateOpenHalfW, GateOpenHalfW, Z0, Z0 + 2.85f, Z0 + GateOpenHeight, false });
			FrontOpenings.Add({  8.9f,  10.5f, Sill, Spring, Apex, true });
		}
		else
		{
			FrontOpenings.Add({ -11.3f, -9.6f, Sill, Spring, Apex, true });
			FrontOpenings.Add({  -7.8f, -6.1f, Sill, Spring, Apex, true });
			FrontOpenings.Add({ -GateOpenHalfW, GateOpenHalfW, Z0, Z0 + 2.85f, Z0 + 3.75f, false });
			FrontOpenings.Add({   6.1f,  7.8f, Sill, Spring, Apex, true });
			FrontOpenings.Add({   9.6f, 11.3f, Sill, Spring, Apex, true });
		}
		AddArchedWall(WallOut, ExtTrim, true, HalfD - SplitOut, HalfD, -HalfW, HalfW, Z0, Z1, FrontOpenings, true, 1.f);
		AddArchedWall(WallIn, IntTrim, true, InnerHalfD, HalfD - SplitOut, -InnerHalfW, InnerHalfW, Z0, Z1, FrontOpenings, false, -1.f);

		// ----- Projecting Front Gatehouse Walls (X in [-GateHalfW..+GateHalfW], Y in [+HalfD..+GateFrontY]) -----
		{
			const float GHInX = GateHalfW - WallThick;
			const float GHInY = GateFrontY - WallThick;
			TArray<FArchOpening> GateFrontOpen;
			if (Storey == 0)
			{
				GateFrontOpen.Add({ -GateOpenHalfW, GateOpenHalfW, Z0, Z0 + 2.85f, Z0 + GateOpenHeight, false });
			}
			else
			{
				GateFrontOpen.Add({ -1.25f, 1.25f, Sill, Spring + 0.15f, Apex + 0.20f, true });
			}
			AddArchedWall(WallOut, ExtTrim, true, GateFrontY - SplitOut, GateFrontY, -GateHalfW, GateHalfW, Z0, Z1, GateFrontOpen, true, 1.f);
			AddArchedWall(WallIn, IntTrim, true, GHInY, GateFrontY - SplitOut, -GHInX, GHInX, Z0, Z1, GateFrontOpen, false, -1.f);

			// Side cheeks of the projecting Gatehouse (West & East)
			TArray<FArchOpening> SideSlit = { { HalfD + 0.9f, HalfD + 1.8f, Sill + 0.15f, Spring - 0.1f, Apex - 0.15f, true } };
			AddArchedWall(WallOut, ExtTrim, false, -GateHalfW, -GateHalfW + SplitOut, HalfD, GateFrontY - SplitOut, Z0, Z1, SideSlit, true, -1.f);
			AddArchedWall(WallIn, IntTrim, false, -GateHalfW + SplitOut, -GHInX, HalfD - 0.05f, GHInY, Z0, Z1, SideSlit, false, 1.f);
			AddArchedWall(WallOut, ExtTrim, false, GateHalfW - SplitOut, GateHalfW, HalfD, GateFrontY - SplitOut, Z0, Z1, SideSlit, true, 1.f);
			AddArchedWall(WallIn, IntTrim, false, GHInX, GateHalfW - SplitOut, HalfD - 0.05f, GHInY, Z0, Z1, SideSlit, false, -1.f);
		}

		// ----- Back Wall (Y = -HalfD..-InnerHalfD) -----
		TArray<FArchOpening> BackOpenings;
		if (Storey == 0)
		{
			BackOpenings.Add({ -9.4f, -7.7f, Sill, Spring, Apex, true });
			BackOpenings.Add({ -BackOpenHalfW, BackOpenHalfW, Z0, Z0 + 2.65f, Z0 + BackOpenHeight, false });
			BackOpenings.Add({  7.7f,  9.4f, Sill, Spring, Apex, true });
		}
		else
		{
			BackOpenings.Add({ -9.4f, -7.7f, Sill, Spring, Apex, true });
			BackOpenings.Add({ -1.0f,  1.0f, Sill, Spring, Apex, true });
			BackOpenings.Add({  7.7f,  9.4f, Sill, Spring, Apex, true });
		}
		AddArchedWall(WallOut, ExtTrim, true, -HalfD, -HalfD + SplitOut, -HalfW, HalfW, Z0, Z1, BackOpenings, true, -1.f);
		AddArchedWall(WallIn, IntTrim, true, -HalfD + SplitOut, -InnerHalfD, -InnerHalfW, InnerHalfW, Z0, Z1, BackOpenings, false, 1.f);

		// ----- West & East Side Walls (windows placed at Y = +-6.6 m: clear of stairs at -5..+5 and corner towers at +-12) -----
		TArray<FArchOpening> SideOpenings = {
			{ -7.4f, -5.8f, Sill, Spring, Apex, true },
			{  5.8f,  7.4f, Sill, Spring, Apex, true },
		};
		AddArchedWall(WallOut, ExtTrim, false, -HalfW, -HalfW + SplitOut, -HalfD + SplitOut, HalfD - SplitOut, Z0, Z1, SideOpenings, true, -1.f);
		AddArchedWall(WallIn, IntTrim, false, -HalfW + SplitOut, -InnerHalfW, -InnerHalfD, InnerHalfD, Z0, Z1, SideOpenings, false, 1.f);
		AddArchedWall(WallOut, ExtTrim, false, HalfW - SplitOut, HalfW, -HalfD + SplitOut, HalfD - SplitOut, Z0, Z1, SideOpenings, true, 1.f);
		AddArchedWall(WallIn, IntTrim, false, InnerHalfW, HalfW - SplitOut, -InnerHalfD, InnerHalfD, Z0, Z1, SideOpenings, false, -1.f);

		Commit(WallOut, StoneOut, true, false);
		Commit(WallIn, StoneIn, true, true);

		// Weathered dark-stone string-course belt molding marking each storey line around the exterior!
		const float BandZ0 = Z1 - 0.24f, BandZ1 = Z1 + 0.04f;
		ExtTrim.AddBox(-HalfW - 0.16f, -GateHalfW, HalfD - 0.02f, HalfD + 0.18f, BandZ0, BandZ1);
		ExtTrim.AddBox( GateHalfW,  HalfW + 0.16f, HalfD - 0.02f, HalfD + 0.18f, BandZ0, BandZ1);
		ExtTrim.AddBox(-GateHalfW - 0.18f, GateHalfW + 0.18f, GateFrontY - 0.02f, GateFrontY + 0.18f, BandZ0, BandZ1);
		ExtTrim.AddBox(-GateHalfW - 0.18f, -GateHalfW + 0.02f, HalfD, GateFrontY + 0.18f, BandZ0, BandZ1);
		ExtTrim.AddBox( GateHalfW - 0.02f,  GateHalfW + 0.18f, HalfD, GateFrontY + 0.18f, BandZ0, BandZ1);
		ExtTrim.AddBox(-HalfW - 0.16f, HalfW + 0.16f, -HalfD - 0.18f, -HalfD + 0.02f, BandZ0, BandZ1);
		ExtTrim.AddBox(-HalfW - 0.18f, -HalfW + 0.02f, -HalfD, HalfD, BandZ0, BandZ1);
		ExtTrim.AddBox( HalfW - 0.02f,  HalfW + 0.18f, -HalfD, HalfD, BandZ0, BandZ1);
	}

	// Heavy stepped exterior mossy-stone buttresses gripping the castle walls (flush inside gatehouse corners,
	// crowned with dark weathered stone capstones at each step-back so they read cleanly in direct sunlight!).
	for (const float Side : { -1.f, 1.f })
	{
		// Front buttresses: gatehouse corners (flush inside +-GateHalfW) + between front windows
		for (const float BX : { Side * (GateHalfW - 0.56f), Side * 8.7f })
		{
			const float BY0 = (FMath::Abs(BX) < 5.5f) ? GateFrontY : HalfD;
			Buttresses.AddBox(BX - 0.55f, BX + 0.55f, BY0 - 0.05f, BY0 + 1.00f, -0.6f, FloorZ(1));
			ExtTrim.AddBox(BX - 0.62f, BX + 0.62f, BY0 - 0.02f, BY0 + 1.08f, FloorZ(1) - 0.04f, FloorZ(1) + 0.14f);
			Buttresses.AddBox(BX - 0.48f, BX + 0.48f, BY0 - 0.05f, BY0 + 0.72f, FloorZ(1) + 0.14f, FloorZ(2));
			ExtTrim.AddBox(BX - 0.55f, BX + 0.55f, BY0 - 0.02f, BY0 + 0.80f, FloorZ(2) - 0.04f, FloorZ(2) + 0.14f);
			Buttresses.AddBox(BX - 0.42f, BX + 0.42f, BY0 - 0.05f, BY0 + 0.46f, FloorZ(2) + 0.14f, RoofZ - 0.24f);
			ExtTrim.AddBox(BX - 0.49f, BX + 0.49f, BY0 - 0.02f, BY0 + 0.54f, RoofZ - 0.26f, RoofZ - 0.08f);
		}
		// Back buttresses
		for (const float BX : { Side * 4.5f, Side * 11.2f })
		{
			Buttresses.AddBox(BX - 0.55f, BX + 0.55f, -HalfD - 1.00f, -HalfD + 0.05f, -0.6f, FloorZ(1));
			ExtTrim.AddBox(BX - 0.62f, BX + 0.62f, -HalfD - 1.08f, -HalfD + 0.02f, FloorZ(1) - 0.04f, FloorZ(1) + 0.14f);
			Buttresses.AddBox(BX - 0.48f, BX + 0.48f, -HalfD - 0.72f, -HalfD + 0.05f, FloorZ(1) + 0.14f, FloorZ(2));
			ExtTrim.AddBox(BX - 0.55f, BX + 0.55f, -HalfD - 0.80f, -HalfD + 0.02f, FloorZ(2) - 0.04f, FloorZ(2) + 0.14f);
			Buttresses.AddBox(BX - 0.42f, BX + 0.42f, -HalfD - 0.46f, -HalfD + 0.05f, FloorZ(2) + 0.14f, RoofZ - 0.24f);
			ExtTrim.AddBox(BX - 0.49f, BX + 0.49f, -HalfD - 0.54f, -HalfD + 0.02f, RoofZ - 0.26f, RoofZ - 0.08f);
		}
		// West & East side buttresses
		for (const float BY : { -3.5f, 0.f, 3.5f })
		{
			const float X0 = Side > 0.f ? (HalfW - 0.05f) : (-HalfW - 1.00f);
			const float X1 = Side > 0.f ? (HalfW + 1.00f) : (-HalfW + 0.05f);
			Buttresses.AddBox(X0, X1, BY - 0.55f, BY + 0.55f, -0.6f, FloorZ(1));
			const float C0 = Side > 0.f ? (HalfW - 0.02f) : (-HalfW - 1.08f);
			const float C1 = Side > 0.f ? (HalfW + 1.08f) : (-HalfW + 0.02f);
			ExtTrim.AddBox(C0, C1, BY - 0.62f, BY + 0.62f, FloorZ(1) - 0.04f, FloorZ(1) + 0.14f);
			const float M0 = Side > 0.f ? (HalfW - 0.05f) : (-HalfW - 0.68f);
			const float M1 = Side > 0.f ? (HalfW + 0.68f) : (-HalfW + 0.05f);
			Buttresses.AddBox(M0, M1, BY - 0.46f, BY + 0.46f, FloorZ(1) + 0.14f, RoofZ - 0.24f);
			const float T0 = Side > 0.f ? (HalfW - 0.02f) : (-HalfW - 0.76f);
			const float T1 = Side > 0.f ? (HalfW + 0.76f) : (-HalfW + 0.02f);
			ExtTrim.AddBox(T0, T1, BY - 0.53f, BY + 0.53f, RoofZ - 0.26f, RoofZ - 0.08f);
		}
	}
	Commit(Buttresses, StoneOut, true, false);

	// =========================================================================
	// 3. WALKABLE FLOOR SLABS (STOREYS 0, 1, 2 + ROOF + GATEHOUSE + TOWER DECKS)
	// =========================================================================
	const TArray<FStairHole> Holes = StairHoles();
	for (int32 Storey = 0; Storey <= NumInteriorStoreys; ++Storey)
	{
		const float FZ = FloorZ(Storey);
		const bool bRoof = (Storey == NumInteriorStoreys);
		const FBox2D MainRect(FVector2D(-InnerHalfW - 0.1f, -InnerHalfD - 0.1f), FVector2D(InnerHalfW + 0.1f, InnerHalfD + 0.1f));
		TArray<FBox2D> LevelHoles;
		for (const FStairHole& H : Holes)
		{
			if (H.Storey == Storey)
			{
				LevelHoles.Add(FBox2D(FVector2D(H.X0, H.Y0), FVector2D(H.X1, H.Y1)));
			}
		}
		FCastleMeshBuilder Slab = MakeBuilder(3.0f, 3.0f);
		for (const FBox2D& R : SubtractHoles(MainRect, LevelHoles))
		{
			Slab.AddBox(float(R.Min.X), float(R.Max.X), float(R.Min.Y), float(R.Max.Y), FZ - FloorSlab, FZ);
		}
		// Walkable gatehouse interior floor on Storeys 0, 1, 2 (and elevated gatehouse roof deck at GatehouseDeckZ!).
		if (!bRoof)
		{
			const float GHInX = GateHalfW - WallThick + 0.1f;
			const float GHInY = GateFrontY - WallThick + 0.1f;
			Slab.AddBox(-GHInX, GHInX, InnerHalfD - 0.1f, GHInY, FZ - FloorSlab, FZ);
			// Fill the doorway sill passages cleanly on Storey 0.
			if (Storey == 0)
			{
				Slab.AddBox(-GateOpenHalfW - 0.2f, GateOpenHalfW + 0.2f, GHInY - 0.1f, GateFrontY + 0.05f, FZ - FloorSlab, FZ);
				Slab.AddBox(-BackOpenHalfW - 0.2f, BackOpenHalfW + 0.2f, -HalfD - 0.05f, -InnerHalfD + 0.1f, FZ - FloorSlab, FZ);
			}
		}
		else
		{
			// Roof slab extends cleanly over the outer walls to meet the parapets with zero gaps!
			Slab.AddBox(-HalfW, HalfW, -HalfD, -InnerHalfD, FZ - FloorSlab, FZ);
			Slab.AddBox(-HalfW, HalfW,  InnerHalfD, HalfD, FZ - FloorSlab, FZ);
			Slab.AddBox(-HalfW, -InnerHalfW, -InnerHalfD, InnerHalfD, FZ - FloorSlab, FZ);
			Slab.AddBox( InnerHalfW, HalfW, -InnerHalfD, InnerHalfD, FZ - FloorSlab, FZ);
			// Elevated Front Gatehouse Overlook Deck (15.45 m)
			Slab.AddBox(-GateHalfW, GateHalfW, HalfD - 0.9f, GateFrontY, GatehouseDeckZ - 0.40f, GatehouseDeckZ);
		}
		Commit(Slab, bRoof ? FloorOut : FloorIn, true, !bRoof);
	}

	// Safety stone balustrades around the stairwell cutouts on Storeys 1, 2 and Level 4 Roof (open on +Y top landing!),
	// topped with carved dark-stone coping, end newel posts and matching dark-oak handrails.
	{
		FCastleMeshBuilder RailsIn = MakeBuilder();
		FCastleMeshBuilder RailsOut = MakeBuilder();
		FCastleMeshBuilder WellCapIn = MakeBuilder(3.f, 3.f);
		FCastleMeshBuilder WellCapOut = MakeBuilder(3.f, 3.f);
		FCastleMeshBuilder WellWoodIn = MakeBuilder(2.f, 2.f);
		FCastleMeshBuilder WellWoodOut = MakeBuilder(2.f, 2.f);
		for (const FStairHole& H : Holes)
		{
			const float FZ = FloorZ(H.Storey);
			const bool bRoof = (H.Storey == NumInteriorStoreys);
			FCastleMeshBuilder& Target = bRoof ? RailsOut : RailsIn;
			FCastleMeshBuilder& Cap = bRoof ? WellCapOut : WellCapIn;
			FCastleMeshBuilder& Wood = bRoof ? WellWoodOut : WellWoodIn;
			const bool bWest = (H.X0 < 0.f);
			// Side parapet facing the hall interior
			const float SideX0 = bWest ? H.X1 : (H.X0 - 0.38f);
			const float SideX1 = bWest ? (H.X1 + 0.38f) : H.X0;
			const float SideMidX = (SideX0 + SideX1) * 0.5f;
			Target.AddBox(SideX0, SideX1, H.Y0 - 0.38f, H.Y1, FZ, FZ + 0.96f);
			Cap.AddBox(SideX0 - 0.04f, SideX1 + 0.04f, H.Y0 - 0.42f, H.Y1 + 0.04f, FZ + 0.96f, FZ + 1.04f);
			Wood.AddBox(SideMidX - 0.08f, SideMidX + 0.08f, H.Y0 - 0.24f, H.Y1 + 0.02f, FZ + 1.04f, FZ + 1.13f);
			// Back parapet at the bottom end of the stairwell (Y = H.Y0)
			Target.AddBox(H.X0, H.X1, H.Y0 - 0.38f, H.Y0, FZ, FZ + 0.96f);
			Cap.AddBox(H.X0 - 0.02f, H.X1 + 0.02f, H.Y0 - 0.42f, H.Y0 + 0.04f, FZ + 0.96f, FZ + 1.04f);
			const float BackWoodX0 = bWest ? H.X0 : (SideMidX - 0.08f);
			const float BackWoodX1 = bWest ? (SideMidX + 0.08f) : H.X1;
			Wood.AddBox(BackWoodX0, BackWoodX1, H.Y0 - 0.27f, H.Y0 - 0.11f, FZ + 1.04f, FZ + 1.13f);
			// Carved stone corner newel post (back corner) & shared stair-top landing pier (joins stair handrail cleanly!)
			const float CornerX = SideMidX, CornerY = H.Y0 - 0.19f;
			Cap.AddBox(CornerX - 0.22f, CornerX + 0.22f, CornerY - 0.22f, CornerY + 0.22f, FZ, FZ + 1.16f);
			Cap.AddBox(CornerX - 0.26f, CornerX + 0.26f, CornerY - 0.26f, CornerY + 0.26f, FZ + 1.16f, FZ + 1.24f);
			const float PierX0 = bWest ? (H.X1 - 0.28f) : (SideX0 - 0.04f);
			const float PierX1 = bWest ? (SideX1 + 0.04f) : (H.X0 + 0.28f);
			Cap.AddBox(PierX0, PierX1, H.Y1 - 0.24f, H.Y1 + 0.18f, FZ - 0.04f, FZ + 1.16f);
			Cap.AddBox(PierX0 - 0.04f, PierX1 + 0.04f, H.Y1 - 0.28f, H.Y1 + 0.22f, FZ + 1.16f, FZ + 1.24f);
		}
		Commit(RailsIn, StoneIn, true, true);
		Commit(RailsOut, StoneOut, true, false);
		Commit(WellCapIn, DarkStoneIn, true, true);
		Commit(WellCapOut, DarkStone, true, false);
		Commit(WellWoodIn, OakWoodIn, true, true);
		Commit(WellWoodOut, OakWood, true, false);
	}

	// =========================================================================
	// 4. LEVEL 4 ROOF CRENELLATED BATTLEMENTS, GATEHOUSE CROWN & UPPER DONJON
	// =========================================================================
	{
		FCastleMeshBuilder Upper = MakeBuilder();
		constexpr float PT = 0.85f; // parapet thickness
		const float PZ0 = RoofZ;
		const float PZ1 = RoofZ + ParapetH;
		const float MZ1 = PZ1 + MerlonH;

		auto AddCrenelRunX = [&](float X0, float X1, float Y0, float Y1, float BaseH, float TopH, float MerlonTop)
		{
			Upper.AddBox(X0, X1, Y0, Y1, BaseH, TopH);
			const float Span = X1 - X0;
			const int32 Count = FMath::Max(1, FMath::FloorToInt(Span / 2.75f));
			for (int32 i = 0; i < Count; ++i)
			{
				const float CX = FMath::Lerp(X0 + 1.1f, X1 - 1.1f, Count > 1 ? float(i) / (Count - 1) : 0.5f);
				Upper.AddBox(CX - 0.65f, CX + 0.65f, Y0, Y1, TopH, MerlonTop);
				ExtTrim.AddBox(CX - 0.72f, CX + 0.72f, Y0 - 0.06f, Y1 + 0.06f, MerlonTop, MerlonTop + 0.14f);
			}
		};
		auto AddCrenelRunY = [&](float X0, float X1, float Y0, float Y1, float BaseH, float TopH, float MerlonTop)
		{
			Upper.AddBox(X0, X1, Y0, Y1, BaseH, TopH);
			const float Span = Y1 - Y0;
			const int32 Count = FMath::Max(1, FMath::FloorToInt(Span / 2.75f));
			for (int32 i = 0; i < Count; ++i)
			{
				const float CY = FMath::Lerp(Y0 + 1.1f, Y1 - 1.1f, Count > 1 ? float(i) / (Count - 1) : 0.5f);
				Upper.AddBox(X0, X1, CY - 0.65f, CY + 0.65f, TopH, MerlonTop);
				ExtTrim.AddBox(X0 - 0.06f, X1 + 0.06f, CY - 0.72f, CY + 0.72f, MerlonTop, MerlonTop + 0.14f);
			}
		};

		// Main Level 4 Roof perimeter battlements (open at Gatehouse center X in [-GateHalfW, +GateHalfW] on +Y,
		// and cleanly joining the 4 corner towers at +-TowerOffsetX, +-TowerOffsetY).
		AddCrenelRunX(-HalfW + 1.6f, -GateHalfW, HalfD - PT, HalfD, PZ0, PZ1, MZ1);
		AddCrenelRunX( GateHalfW,  HalfW - 1.6f, HalfD - PT, HalfD, PZ0, PZ1, MZ1);
		AddCrenelRunX(-HalfW + 1.6f, -DonjonHalfW, -HalfD, -HalfD + PT, PZ0, PZ1, MZ1);
		AddCrenelRunX( DonjonHalfW,  HalfW - 1.6f, -HalfD, -HalfD + PT, PZ0, PZ1, MZ1);
		AddCrenelRunY(-HalfW, -HalfW + PT, -HalfD + 1.6f, HalfD - 1.6f, PZ0, PZ1, MZ1);
		AddCrenelRunY( HalfW - PT, HalfW, -HalfD + 1.6f, HalfD - 1.6f, PZ0, PZ1, MZ1);

		// Elevated Front Gatehouse Walls (from RoofZ up to GatehouseDeckZ) + crenellated parapet overlooking the lake!
		Upper.AddBox(-GateHalfW, GateHalfW, GateFrontY - 1.0f, GateFrontY, RoofZ, GatehouseDeckZ);
		Upper.AddBox(-GateHalfW, -GateHalfW + 1.0f, HalfD - 0.8f, GateFrontY - 1.0f, RoofZ, GatehouseDeckZ);
		Upper.AddBox( GateHalfW - 1.0f, GateHalfW, HalfD - 0.8f, GateFrontY - 1.0f, RoofZ, GatehouseDeckZ);
		// Rear support cheeks of the gatehouse deck flanking the central 3 m stair opening (|X| > 1.6 m)
		Upper.AddBox(-GateHalfW, -1.6f, HalfD - 0.9f, HalfD - 0.1f, RoofZ, GatehouseDeckZ);
		Upper.AddBox( 1.6f, GateHalfW, HalfD - 0.9f, HalfD - 0.1f, RoofZ, GatehouseDeckZ);
		// Gatehouse corbelled machicolation cornice & battlements (15.45 -> 16.55 -> 17.50 m!)
		ExtTrim.AddBox(-GateHalfW - 0.25f, GateHalfW + 0.25f, GateFrontY - 0.1f, GateFrontY + 0.28f, GatehouseDeckZ - 0.35f, GatehouseDeckZ);
		AddCrenelRunX(-GateHalfW, GateHalfW, GateFrontY - PT, GateFrontY, GatehouseDeckZ, GatehouseDeckZ + ParapetH, GatehouseDeckZ + ParapetH + MerlonH);
		AddCrenelRunY(-GateHalfW, -GateHalfW + PT, HalfD - 0.9f, GateFrontY - PT, GatehouseDeckZ, GatehouseDeckZ + ParapetH, GatehouseDeckZ + ParapetH + MerlonH);
		AddCrenelRunY( GateHalfW - PT, GateHalfW, HalfD - 0.9f, GateFrontY - PT, GatehouseDeckZ, GatehouseDeckZ + ParapetH, GatehouseDeckZ + ParapetH + MerlonH);

		// Central Upper Keep / Donjon rising a 4th enclosed storey on the rear center of the roof (13.95 -> 18.45 m + crenellations to 20.4 m!)
		Upper.AddBox(-DonjonHalfW, DonjonHalfW, DonjonY0, DonjonY1, RoofZ, DonjonTopZ);
		ExtTrim.AddBox(-DonjonHalfW - 0.22f, DonjonHalfW + 0.22f, DonjonY0 - 0.22f, DonjonY1 + 0.22f, DonjonTopZ - 0.32f, DonjonTopZ + 0.05f);
		AddCrenelRunX(-DonjonHalfW, DonjonHalfW, DonjonY1 - PT, DonjonY1, DonjonTopZ, DonjonTopZ + ParapetH, DonjonTopZ + ParapetH + MerlonH);
		AddCrenelRunX(-DonjonHalfW, DonjonHalfW, DonjonY0, DonjonY0 + PT, DonjonTopZ, DonjonTopZ + ParapetH, DonjonTopZ + ParapetH + MerlonH);
		AddCrenelRunY(-DonjonHalfW, -DonjonHalfW + PT, DonjonY0 + PT, DonjonY1 - PT, DonjonTopZ, DonjonTopZ + ParapetH, DonjonTopZ + ParapetH + MerlonH);
		AddCrenelRunY( DonjonHalfW - PT, DonjonHalfW, DonjonY0 + PT, DonjonY1 - PT, DonjonTopZ, DonjonTopZ + ParapetH, DonjonTopZ + ParapetH + MerlonH);
		// Corner buttress pilasters on the Upper Donjon
		for (const float SX : { -1.f, 1.f })
		{
			Upper.AddBox(SX * DonjonHalfW - 0.55f, SX * DonjonHalfW + 0.55f, DonjonY1 - 0.55f, DonjonY1 + 0.55f, RoofZ, DonjonTopZ + ParapetH);
			Upper.AddBox(SX * DonjonHalfW - 0.55f, SX * DonjonHalfW + 0.55f, DonjonY0 - 0.55f, DonjonY0 + 0.55f, RoofZ, DonjonTopZ + ParapetH);
		}
		Commit(Upper, StoneOut, true, false);

		// Dark matte recessed lancet windows on the lake-facing front of the Upper Donjon (reads crisply from across the lake!).
		FCastleMeshBuilder DonjonSlits = MakeBuilder(2.f, 2.f);
		for (const float WX : { -3.6f, 0.f, 3.6f })
		{
			DonjonSlits.AddBox(WX - 0.58f, WX + 0.58f, DonjonY1 - 0.02f, DonjonY1 + 0.04f, RoofZ + 1.15f, RoofZ + 3.40f);
			ExtTrim.AddBox(WX - 0.78f, WX + 0.78f, DonjonY1 - 0.02f, DonjonY1 + 0.16f, RoofZ + 0.98f, RoofZ + 1.16f);
			ExtTrim.AddBox(WX - 0.78f, WX + 0.78f, DonjonY1 - 0.02f, DonjonY1 + 0.16f, RoofZ + 3.38f, RoofZ + 3.58f);
			ExtTrim.AddBox(WX - 0.74f, WX - 0.58f, DonjonY1 - 0.02f, DonjonY1 + 0.12f, RoofZ + 1.15f, RoofZ + 3.40f);
			ExtTrim.AddBox(WX + 0.58f, WX + 0.74f, DonjonY1 - 0.02f, DonjonY1 + 0.12f, RoofZ + 1.15f, RoofZ + 3.40f);
		}
		Commit(DonjonSlits, SlitDark, false, true);
	}

	// =========================================================================
	// 5. FOUR MONUMENTAL CORNER BASTION TOWERS (12-SIDED MOSSY STONE DRUMS)
	// =========================================================================
	const float Rot12 = UE_PI / float(TowerSides);
	for (const FTowerSpec& T : Towers())
	{
		const float CX = float(T.Center.X), CY = float(T.Center.Y), R = T.Radius;
		// Battered dark stone foundation ring gripping the meadow
		{
			FCastleMeshBuilder BaseDrum = MakeBuilder(4.0f, 3.0f);
			BaseDrum.AddPrism(CX, CY, R + 0.45f, -1.50f, GroundFloorZ + 0.35f, TowerSides, Rot12, true, false);
			Commit(BaseDrum, DarkStone, true, false);
		}

		if (T.bFront)
		{
			// FRONT WATCHTOWERS (NW & NE overlooking the lake): walkable open crenellated sniper deck at 18.45 m!
			FCastleMeshBuilder Drum = MakeBuilder();
			Drum.AddPrism(CX, CY, R, GroundFloorZ + 0.30f, FrontTowerDeckZ - 0.22f, TowerSides, Rot12, true, false);
			// Corbelled wider stone ring supporting the watchtower platform
			Drum.AddPrism(CX, CY, R + 0.35f, FrontTowerDeckZ - 0.60f, FrontTowerDeckZ - 0.14f, TowerSides, Rot12, true, true);
			Commit(Drum, StoneOut, true, false);

			// Walkable stone watchtower deck + bridge landing connecting Watchtower Stair (X = +-12.3) cleanly into the tower deck!
			FCastleMeshBuilder Deck = MakeBuilder(3.0f, 3.0f);
			Deck.AddPrism(CX, CY, R + 0.22f, FrontTowerDeckZ - 0.16f, FrontTowerDeckZ, TowerSides, Rot12, true, false);
			const float SideSign = CX < 0.f ? -1.f : 1.f;
			const float BX0 = SideSign < 0.f ? -16.52f : 12.25f;
			const float BX1 = SideSign < 0.f ? -12.25f : 16.52f;
			Deck.AddBox(BX0, BX1, 8.70f, 10.95f, FrontTowerDeckZ - 0.45f, FrontTowerDeckZ);
			Commit(Deck, FloorOut, true, false);

			// Crenellated mossy stone battlements all round the circular watchtower deck, open ONLY at the exact
			// bridge doorway sector (1.56 m wide, flanked by merlons on both sides, joined flush by bridge handrails!).
			FCastleMeshBuilder Crown = MakeBuilder();
			const float InnerR = R - 0.48f;
			const float OuterR = R + 0.28f;
			for (int32 s = 0; s < TowerSides; ++s)
			{
				const float A0 = UE_TWO_PI * s / TowerSides + Rot12;
				const float A1 = UE_TWO_PI * (s + 1) / TowerSides + Rot12;
				const float AMid = (A0 + A1) * 0.5f;
				const FVector2D Dir(FMath::Cos(AMid), FMath::Sin(AMid));
				if (Dir.X * SideSign < -0.30f && Dir.Y < -0.70f)
				{
					continue;
				}
				Crown.AddRingArcWall(CX, CY, InnerR, OuterR, FrontTowerDeckZ, FrontTowerDeckZ + ParapetH, A0, A1);
				if (s % 2 == 0)
				{
					const float Pad = (A1 - A0) * 0.15f;
					Crown.AddRingArcWall(CX, CY, InnerR, OuterR, FrontTowerDeckZ + ParapetH, FrontTowerDeckZ + ParapetH + MerlonH, A0 + Pad, A1 - Pad);
					ExtTrim.AddRingArcWall(CX, CY, InnerR - 0.05f, OuterR + 0.06f,
						FrontTowerDeckZ + ParapetH + MerlonH, FrontTowerDeckZ + ParapetH + MerlonH + 0.14f, A0 + Pad * 0.8f, A1 - Pad * 0.8f);
				}
			}
			Commit(Crown, StoneOut, true, false);

			// Exterior belt molding rings dividing the front tower drum visually into storeys
			for (const float BandZ : { FloorZ(1), FloorZ(2), RoofZ })
			{
				ExtTrim.AddPrism(CX, CY, R + 0.18f, BandZ - 0.24f, BandZ + 0.04f, TowerSides, Rot12, true, true);
			}
		}
		else
		{
			// REAR CITADEL TOWERS (SW & SE): soaring mossy stone drums (20.6 m) + steep weathered charcoal conical roofs (~26.5 m)!
			FCastleMeshBuilder Drum = MakeBuilder();
			Drum.AddPrism(CX, CY, R, GroundFloorZ + 0.30f, RearTowerWallZ, TowerSides, Rot12, true, false);
			Drum.AddPrism(CX, CY, R + 0.42f, RearTowerWallZ - 0.55f, RearTowerWallZ + 0.18f, TowerSides, Rot12, true, true);
			Commit(Drum, StoneOut, true, false);

			for (const float BandZ : { FloorZ(1), FloorZ(2), RoofZ, FrontTowerDeckZ })
			{
				ExtTrim.AddPrism(CX, CY, R + 0.18f, BandZ - 0.24f, BandZ + 0.04f, TowerSides, Rot12, true, true);
			}
			if (CastleRoofConeMesh)
			{
				AddMeshInstance(CastleRoofConeMesh, DarkSpire,
					FTransform(FrameRot, WorldAt(CX, CY, RearTowerWallZ + 0.12f), FVector(R + 0.85f, R + 0.85f, RearTowerSpireH)), false);
			}
			if (CastleFinialMesh)
			{
				AddMeshInstance(CastleFinialMesh, Iron,
					FTransform(FrameRot, WorldAt(CX, CY, RearTowerWallZ + RearTowerSpireH + 0.05f), FVector(0.95f, 0.95f, 2.0f)), false);
			}
		}

		// Flush tangent dark arrow-slit windows wrapped cleanly onto the outer faces of every corner tower shaft!
		FCastleMeshBuilder Slits = MakeBuilder(2.f, 2.f);
		const float FaceDist = R * FMath::Cos(Rot12); // apothem of the 12-gon face
		for (int32 lvl = 0; lvl <= 3; ++lvl)
		{
			const float SZ0 = FloorZ(lvl) + 1.45f;
			const float SZ1 = SZ0 + 1.65f;
			if (SZ1 > (T.bFront ? FrontTowerDeckZ - 1.0f : RearTowerWallZ - 1.0f))
			{
				continue;
			}
			for (int32 s = 0; s < TowerSides; s += 3)
			{
				const float Ang = UE_TWO_PI * (s + 0.5f) / TowerSides + Rot12;
				const FVector2D Out(FMath::Cos(Ang), FMath::Sin(Ang));
				if (FVector2D::DotProduct(Out, (-T.Center).GetSafeNormal()) > 0.35f)
				{
					continue; // skip faces buried inside the castle walls
				}
				const FVector2D Tan(-Out.Y, Out.X);
				const FVector2D Mid(CX + Out.X * (FaceDist + 0.035f), CY + Out.Y * (FaceDist + 0.035f));
				const FVector WOut = Slits.ToWorldNormal(FVector(Out.X, Out.Y, 0.f));
				const float HW = 0.16f;
				const FVector2D L = Mid - Tan * HW, RPt = Mid + Tan * HW;
				Slits.AddQuad(Slits.ToWorld(L.X, L.Y, SZ0), Slits.ToWorld(RPt.X, RPt.Y, SZ0),
					Slits.ToWorld(RPt.X, RPt.Y, SZ1), Slits.ToWorld(L.X, L.Y, SZ1),
					{ 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, WOut);
				// Thin dark carved stone frame around the arrow slit (sits 2 cm proud of the tower face)
				const FVector2D FMid(CX + Out.X * (FaceDist + 0.02f), CY + Out.Y * (FaceDist + 0.02f));
				const FVector2D FL = FMid - Tan * (HW + 0.12f), FR = FMid + Tan * (HW + 0.12f);
				ExtTrim.AddQuad(ExtTrim.ToWorld(FL.X, FL.Y, SZ0 - 0.12f), ExtTrim.ToWorld(FR.X, FR.Y, SZ0 - 0.12f),
					ExtTrim.ToWorld(FR.X, FR.Y, SZ1 + 0.12f), ExtTrim.ToWorld(FL.X, FL.Y, SZ1 + 0.12f),
					{ 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, WOut);
			}
		}
		Commit(Slits, SlitDark, false, true);
	}

	Commit(ExtTrim, DarkStone, false, false);
	Commit(IntTrim, DarkStoneIn, false, true);

	// =========================================================================
	// 6. ALL SIX WALKABLE STONE STAIRCASES (SOLID CLEAN PMCS, SMOOTH 23-27 DEG)
	// =========================================================================
	for (const FStairFlight& S : Stairs())
	{
		FCastleMeshBuilder Body = MakeBuilder(4.f, 3.f);
		FCastleMeshBuilder Treads = MakeBuilder(3.f, 3.f);
		const FVector2D Dir = (S.EndXY - S.StartXY).GetSafeNormal();
		const FVector2D Side(-Dir.Y, Dir.X);
		const float Run = S.TreadDepth();
		const float Rise = S.RiserHeight();
		const float HalfStairW = S.Width * 0.5f;
		const float BaseH = S.StartZ - 0.08f;

		auto At = [&](float Along, float Across, float Z) -> FVector
		{
			const FVector2D P = S.StartXY + Dir * Along + Side * Across;
			return WorldAt(float(P.X), float(P.Y), Z);
		};
		const FVector WDir = Body.ToWorldNormal(FVector(Dir.X, Dir.Y, 0.f));
		const FVector WSide = Body.ToWorldNormal(FVector(Side.X, Side.Y, 0.f));
		for (int32 i = 0; i < S.Steps; ++i)
		{
			const float A0 = i * Run, A1 = A0 + Run;
			const float Z0 = S.StartZ + i * Rise, Z1 = Z0 + Rise;
			// Solid stone stair mass down to BaseH (clean medieval masonry, zero floating underside ledges!).
			Body.AddQuad(At(A0, -HalfStairW, i ? Z0 : BaseH), At(A0, HalfStairW, i ? Z0 : BaseH),
				At(A0, HalfStairW, Z1), At(A0, -HalfStairW, Z1),
				{ 0, -Z0 / 3.f }, { S.Width / 4.f, -Z0 / 3.f }, { S.Width / 4.f, -Z1 / 3.f }, { 0, -Z1 / 3.f }, -WDir);
			// Walkable tread top
			Treads.AddQuad(At(A0, -HalfStairW, Z1), At(A0, HalfStairW, Z1), At(A1, HalfStairW, Z1), At(A1, -HalfStairW, Z1),
				{ A0 / 3.f, 0 }, { A0 / 3.f, S.Width / 3.f }, { A1 / 3.f, S.Width / 3.f }, { A1 / 3.f, 0 }, FVector::UpVector);
			// Left & Right solid cheek sides down to floor BaseH
			for (const float LR : { -1.f, 1.f })
			{
				Body.AddQuad(At(A0, LR * HalfStairW, BaseH), At(A1, LR * HalfStairW, BaseH),
					At(A1, LR * HalfStairW, Z1), At(A0, LR * HalfStairW, Z1),
					{ A0 / 4.f, -BaseH / 3.f }, { A1 / 4.f, -BaseH / 3.f }, { A1 / 4.f, -Z1 / 3.f }, { A0 / 4.f, -Z1 / 3.f }, WSide * LR);
			}
		}
		// Back end vertical face of the top step
		const float TotalRun = S.Steps * Run;
		Body.AddQuad(At(TotalRun, -HalfStairW, BaseH), At(TotalRun, HalfStairW, BaseH),
			At(TotalRun, HalfStairW, S.EndZ), At(TotalRun, -HalfStairW, S.EndZ),
			{ 0, -BaseH / 3.f }, { S.Width / 4.f, -BaseH / 3.f }, { S.Width / 4.f, -S.EndZ / 3.f }, { 0, -S.EndZ / 3.f }, WDir);

		Commit(Body, S.bIndoors ? DarkStoneIn : DarkStone, true, S.bIndoors);
		Commit(Treads, S.bIndoors ? StepMatIn : StepMat, true, S.bIndoors);
	}

	// =========================================================================
	// 6B. MEDIEVAL STONE, WROUGHT-IRON & DARK-OAK HANDRAILS (STAIRS & LANDINGS)
	// =========================================================================
	{
		FCastleMeshBuilder RailPostOut = MakeBuilder(3.f, 3.f), RailPostIn = MakeBuilder(3.f, 3.f);
		FCastleMeshBuilder RailIronOut = MakeBuilder(2.f, 2.f), RailIronIn = MakeBuilder(2.f, 2.f);
		FCastleMeshBuilder RailWoodOut = MakeBuilder(2.f, 2.f), RailWoodIn = MakeBuilder(2.f, 2.f);

		// Full balustrade handrail: carved stone curb + square stone newel posts + closely-spaced wrought-iron
		// balusters (0.45 m spacing stops a 68 cm player capsule) + lower iron bar + sloped dark-oak top handrail.
		auto AddHandrailRun = [&](const FVector& StartM, const FVector& EndM, bool bIndoors,
			bool bStartPost = true, bool bEndPost = true, bool bMidPost = false)
		{
			FCastleMeshBuilder& PostB = bIndoors ? RailPostIn : RailPostOut;
			FCastleMeshBuilder& IronB = bIndoors ? RailIronIn : RailIronOut;
			FCastleMeshBuilder& WoodB = bIndoors ? RailWoodIn : RailWoodOut;
			const FVector2D Delta2(EndM.X - StartM.X, EndM.Y - StartM.Y);
			const float RunLen = Delta2.Size();
			if (RunLen < 0.25f)
			{
				return;
			}
			const FVector2D HDir = Delta2 / RunLen;
			const FVector2D SideDir(-HDir.Y, HDir.X);
			constexpr float RailH = 1.02f;

			// Sloped stone stringer curb along the base of the railing
			PostB.AddSlopedBeam(StartM, EndM, SideDir, 0.095f, -0.04f, 0.16f);
			// Continuous lower wrought-iron tie bar & middle rail bar
			IronB.AddSlopedBeam(StartM, EndM, SideDir, 0.032f, 0.26f, 0.32f);
			IronB.AddSlopedBeam(StartM, EndM, SideDir, 0.032f, 0.62f, 0.68f);
			// Heavy continuous dark-oak top handrail
			WoodB.AddSlopedBeam(StartM, EndM, SideDir, 0.085f, RailH - 0.06f, RailH + 0.04f);

			auto AddNewel = [&](const FVector& P)
			{
				PostB.AddBox(P.X - 0.14f, P.X + 0.14f, P.Y - 0.14f, P.Y + 0.14f, P.Z - 0.05f, P.Z + RailH + 0.10f);
				PostB.AddBox(P.X - 0.18f, P.X + 0.18f, P.Y - 0.18f, P.Y + 0.18f, P.Z + RailH + 0.10f, P.Z + RailH + 0.17f);
			};
			if (bStartPost)
			{
				AddNewel(StartM);
			}
			if (bEndPost)
			{
				AddNewel(EndM);
			}
			if (bMidPost && RunLen > 5.0f)
			{
				AddNewel((StartM + EndM) * 0.5f);
			}
			// Vertical wrought-iron balusters spaced <= 0.45 m apart so no player can ever slip sideways through!
			const int32 NumSpans = FMath::Max(2, FMath::CeilToInt(RunLen / 0.45f));
			for (int32 i = 1; i < NumSpans; ++i)
			{
				const float Frac = float(i) / float(NumSpans);
				if (bMidPost && RunLen > 5.0f && FMath::Abs(Frac - 0.5f) * RunLen < 0.22f)
				{
					continue;
				}
				const FVector P = FMath::Lerp(StartM, EndM, Frac);
				IronB.AddBox(P.X - 0.028f, P.X + 0.028f, P.Y - 0.028f, P.Y + 0.028f, P.Z + 0.14f, P.Z + RailH - 0.05f);
			}
		};

		// Sleek wall-mounted grip rail on the wall-hugging side of the 3 interior staircases
		auto AddWallRail = [&](const FVector& StartM, const FVector& EndM, const FVector2D& TowardWall)
		{
			const FVector2D Delta2(EndM.X - StartM.X, EndM.Y - StartM.Y);
			const float RunLen = Delta2.Size();
			if (RunLen < 0.25f)
			{
				return;
			}
			const FVector2D HDir = Delta2 / RunLen;
			const FVector2D SideDir(-HDir.Y, HDir.X);
			constexpr float RailH = 0.98f;
			RailWoodIn.AddSlopedBeam(StartM, EndM, SideDir, 0.05f, RailH - 0.04f, RailH + 0.04f);
			const int32 Brackets = FMath::Max(2, FMath::RoundToInt(RunLen / 2.0f));
			for (int32 i = 0; i <= Brackets; ++i)
			{
				const FVector P = FMath::Lerp(StartM, EndM, float(i) / float(Brackets));
				const float X0 = FMath::Min(P.X, P.X + TowardWall.X * 0.36f) - 0.03f;
				const float X1 = FMath::Max(P.X, P.X + TowardWall.X * 0.36f) + 0.03f;
				const float Y0 = FMath::Min(P.Y, P.Y + TowardWall.Y * 0.36f) - 0.03f;
				const float Y1 = FMath::Max(P.Y, P.Y + TowardWall.Y * 0.36f) + 0.03f;
				RailIronIn.AddBox(X0, X1, Y0, Y1, P.Z + RailH - 0.14f, P.Z + RailH - 0.03f);
			}
		};

		// 1. Handrails on ALL 6 castle staircases
		const TArray<FStairFlight> AllStairs = Stairs();
		for (int32 f = 0; f < AllStairs.Num(); ++f)
		{
			const FStairFlight& S = AllStairs[f];
			const FVector2D Dir = (S.EndXY - S.StartXY).GetSafeNormal();
			const FVector2D Side(-Dir.Y, Dir.X);
			const float Edge = S.Width * 0.5f - 0.04f; // sits cleanly atop the outer edge of the stone stair cheek
			const float ZStart = S.StartZ + S.RiserHeight() * 0.5f;
			const float ZEnd = S.EndZ;
			if (S.bIndoors)
			{
				// Interior flights hug either the West wall (StartXY.X < 0) or East wall (StartXY.X > 0):
				// open hall-facing side gets a full balustrade handrail terminating into the upper stairwell landing
				// pier; wall side gets a mounted dark-oak grip rail on wrought-iron brackets!
				const bool bWestWall = (S.StartXY.X < 0.f);
				const float OpenSign = bWestWall ? -1.f : 1.f; // Side = (-1, 0) for Dir = (0, 1), so -Side = +X (East/open)
				const FVector2D OpenOff = Side * (OpenSign * Edge);
				const FVector2D WallOff = Side * (-OpenSign * (Edge - 0.06f));
				AddHandrailRun(
					FVector(S.StartXY.X + OpenOff.X, S.StartXY.Y + OpenOff.Y, ZStart),
					FVector(S.EndXY.X + OpenOff.X, S.EndXY.Y + OpenOff.Y, ZEnd),
					true, true, false, true);
				AddWallRail(
					FVector(S.StartXY.X + WallOff.X, S.StartXY.Y + WallOff.Y, ZStart),
					FVector(S.EndXY.X + WallOff.X, S.EndXY.Y + WallOff.Y, ZEnd),
					FVector2D(bWestWall ? -1.f : 1.f, 0.f));
			}
			else
			{
				// Outdoor roof staircases (Gatehouse & both high Front Watchtowers): full handrails on BOTH sides!
				const float EndAdjust = (f == 3) ? 0.06f : 0.f; // align Gatehouse stair top post with rear deck railing
				for (const float LR : { -1.f, 1.f })
				{
					const FVector2D Off = Side * (LR * Edge);
					AddHandrailRun(
						FVector(S.StartXY.X + Off.X, S.StartXY.Y + Off.Y, ZStart),
						FVector(S.EndXY.X + Dir.X * EndAdjust + Off.X, S.EndXY.Y + Dir.Y * EndAdjust + Off.Y, ZEnd),
						false, true, true, true);
				}
			}
		}

		// 2. Front Gatehouse Overlook Deck rear drop railings (Z = 15.45 m, joining Flight 3's top newel posts cleanly!)
		const float GateRearY = HalfD - 0.84f; // 11.16 m == Flight 3 EndXY.Y + 0.06 m
		AddHandrailRun(FVector(-GateHalfW + 0.85f, GateRearY, GatehouseDeckZ), FVector(-1.46f, GateRearY, GatehouseDeckZ), false, true, false, false);
		AddHandrailRun(FVector( 1.46f, GateRearY, GatehouseDeckZ), FVector( GateHalfW - 0.85f, GateRearY, GatehouseDeckZ), false, false, true, false);

		// 3. Front Watchtower Bridge Landing handrails (Z = 18.45 m, sealing both sides continuously into the circular tower crowns!)
		for (const float SideSign : { -1.f, 1.f })
		{
			// North side: from Watchtower stair top newel (X = +-12.30, Y = 10.76) straight into the 225/315 deg tower parapet!
			AddHandrailRun(FVector(SideSign * 12.30f, 10.76f, FrontTowerDeckZ), FVector(SideSign * 14.85f, 10.76f, FrontTowerDeckZ), false, false, true, false);
			// South side: along bridge edge (X = +-12.30 -> +-16.38, Y = 8.84), then L-return North into the 255/285 deg tower parapet!
			AddHandrailRun(FVector(SideSign * 12.30f, 8.84f, FrontTowerDeckZ), FVector(SideSign * 16.38f, 8.84f, FrontTowerDeckZ), false, false, true, false);
			AddHandrailRun(FVector(SideSign * 16.38f, 8.84f, FrontTowerDeckZ), FVector(SideSign * 16.38f, 9.95f, FrontTowerDeckZ), false, false, true, false);
		}

		// 4. Back Sally-Port exterior stone steps handrails (Y = -12.0 .. -13.5, both sides)
		for (const float SideSign : { -1.f, 1.f })
		{
			const float RX = SideSign * (BackOpenHalfW + 0.36f);
			AddHandrailRun(FVector(RX, -HalfD - 1.50f, 0.05f), FVector(RX, -HalfD - 0.05f, GroundFloorZ), false, true, true, false);
		}

		Commit(RailPostOut, DarkStone, true, false);
		Commit(RailPostIn, DarkStoneIn, true, true);
		Commit(RailIronOut, Iron, true, false);
		Commit(RailIronIn, IronIn, true, true);
		Commit(RailWoodOut, OakWood, true, false);
		Commit(RailWoodIn, OakWoodIn, true, true);
	}

	// =========================================================================
	// 7. GATEHOUSE IRON PORTCULLIS, OPEN OAK GATES, INTERIOR COLUMNS, BEAMS & TORCHES
	// =========================================================================
	{
		// Raised wrought-iron portcullis spikes hanging menacingly near the top of the open front archway!
		FCastleMeshBuilder Portcullis = MakeBuilder(2.f, 2.f);
		const float PY0 = GateFrontY - 0.85f, PY1 = GateFrontY - 0.72f;
		const float PBot = GroundFloorZ + 3.05f;
		const float PTop = GroundFloorZ + GateOpenHeight + 0.25f;
		Portcullis.AddBox(-GateOpenHalfW, GateOpenHalfW, PY0, PY1, PBot + 0.25f, PBot + 0.37f);
		for (float X = -GateOpenHalfW + 0.30f; X <= GateOpenHalfW - 0.25f; X += 0.55f)
		{
			Portcullis.AddBox(X - 0.055f, X + 0.055f, PY0, PY1, PBot, PTop);
		}
		Commit(Portcullis, Iron, false, false);

		// Heavy ancient oak gate leaves pinned WIDE OPEN against the inner gatehouse jambs (leaving 4.0 m clear!).
		FCastleMeshBuilder OpenGates = MakeBuilder(2.f, 2.f);
		for (const float Side : { -1.f, 1.f })
		{
			const float GX0 = Side < 0.f ? (-GateOpenHalfW + 0.02f) : (GateOpenHalfW - 0.24f);
			const float GX1 = Side < 0.f ? (-GateOpenHalfW + 0.24f) : (GateOpenHalfW - 0.02f);
			OpenGates.AddBox(GX0, GX1, HalfD + 0.15f, GateFrontY - 1.1f, GroundFloorZ, GroundFloorZ + 3.25f);
		}
		Commit(OpenGates, OakWood, false, false);
	}

	// Interior stone columns, dark oak ceiling beams, wall torches & warm ambient lights across ALL 3 storeys!
	{
		FCastleMeshBuilder BeamsIn = MakeBuilder(3.f, 3.f);
		FCastleMeshBuilder TorchBrackets = MakeBuilder(2.f, 2.f);
		UStaticMesh* const Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		UMaterialInterface* const Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInstanceDynamic* FlameMat = nullptr;
		if (Emissive)
		{
			FlameMat = UMaterialInstanceDynamic::Create(Emissive, this);
			FlameMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(9.5f, 4.2f, 0.6f, 1.f));
		}

		auto AddTorch = [&](float LX, float LY, float LZ, bool bIndoors)
		{
			if (bIndoors)
			{
				TorchBrackets.AddBox(LX - 0.09f, LX + 0.09f, LY - 0.09f, LY + 0.09f, LZ - 0.45f, LZ);
			}
			if (Cone && FlameMat)
			{
				AddMeshInstance(Cone, FlameMat, FTransform(FrameRot, WorldAt(LX, LY, LZ + 0.24f), FVector(0.22f, 0.22f, 0.52f)), false);
			}
		};

		for (int32 Storey = 0; Storey < NumInteriorStoreys; ++Storey)
		{
			const float FZ = FloorZ(Storey);
			const float CeilZ = FloorZ(Storey + 1) - FloorSlab;
			// Four sturdy octagonal columns supporting each hall ceiling (wide open central nave X in [-5.5..+5.5]!).
			for (const float CX : { -5.5f, 5.5f })
			{
				for (const float CY : { -4.2f, 4.2f })
				{
					if (CastleColumnMesh)
					{
						AddMeshInstance(CastleColumnMesh, DarkStoneIn,
							FTransform(FrameRot, WorldAt(CX, CY, FZ), FVector(1.05f, 1.05f, CeilZ - FZ - 0.25f)), true);
					}
					AddTorch(CX, CY + (CY > 0.f ? -0.58f : 0.58f), FZ + 2.45f, true);
				}
			}
			// Heavy dark oak ceiling joists spanning East-West across the hall (clipped clear of the stairwell cutout above)
			for (const float BY : { -7.5f, -4.2f, 0.f, 4.2f, 7.5f })
			{
				float BX0 = -InnerHalfW + 0.05f;
				float BX1 =  InnerHalfW - 0.05f;
				if (FMath::Abs(BY) < 5.4f)
				{
					if (Storey == 0 || Storey == 2)
					{
						BX0 = -11.65f; // West stairwell hole in Storey 1 / Roof
					}
					else
					{
						BX1 = 11.65f;  // East stairwell hole in Storey 2
					}
				}
				BeamsIn.AddBox(BX0, BX1, BY - 0.18f, BY + 0.18f, CeilZ - 0.34f, CeilZ + 0.02f);
			}
			// Two warm torchlight point lights per storey (lighting channel 1 only, zero shadow cost on mobile!).
			for (const float LX : { -5.5f, 5.5f })
			{
				UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
				Light->SetupAttachment(Root);
				Light->SetWorldLocation(WorldAt(LX, 0.f, FZ + 3.2f));
				Light->SetMobility(EComponentMobility::Movable);
				Light->SetIntensityUnits(ELightUnits::Candelas);
				Light->SetIntensity(48.f);
				Light->SetAttenuationRadius(1800.f);
				Light->SetLightColor(FLinearColor(1.f, 0.78f, 0.46f));
				Light->SetCastShadows(false);
				Light->SetLightingChannels(false, true, false);
				Light->RegisterComponent();
				Generated.Add(Light);
			}
		}
		Commit(BeamsIn, OakWoodIn, false, true);
		Commit(TorchBrackets, IronIn, false, true);

		// Twin fire braziers welcoming visitors at the Front Gatehouse entrance steps & atop the 2 Front Watchtowers!
		const FVector BrazierSpots[] = {
			FVector(-(GateOpenHalfW + 0.55f), GateFrontY + 1.15f, GroundFloorZ + 0.65f),
			FVector( (GateOpenHalfW + 0.55f), GateFrontY + 1.15f, GroundFloorZ + 0.65f),
			FVector(-TowerOffsetX, TowerOffsetY + 1.3f, FrontTowerDeckZ),
			FVector( TowerOffsetX, TowerOffsetY + 1.3f, FrontTowerDeckZ),
		};
		for (const FVector& BS : BrazierSpots)
		{
			if (CastleBrazierMesh)
			{
				AddMeshInstance(CastleBrazierMesh, Iron, FTransform(FrameRot, WorldAt(BS.X, BS.Y, BS.Z), FVector(0.95f, 0.95f, 1.05f)), true);
			}
			if (Cone && FlameMat)
			{
				AddMeshInstance(Cone, FlameMat, FTransform(FrameRot, WorldAt(BS.X, BS.Y, BS.Z + 1.32f), FVector(0.32f, 0.32f, 0.62f)), false);
			}
		}
	}

	// =========================================================================
	// 8. DRAWN GROUND SHADOW CASTERS (SUN & NIGHT FIRE SHADOW MAP)
	// =========================================================================
	const float YawDeg = Frame.YawDegrees();
	ShadowCasters.Add(FShadowCaster::MakeBox(Frame.Origin, FVector2D(HalfW, HalfD), YawDeg, RoofZ + ParapetH, 0.62f));
	ShadowCasters.Add(FShadowCaster::MakeBox(Frame.ToWorld(0.f, (HalfD + GateFrontY) * 0.5f),
		FVector2D(GateHalfW, (GateFrontY - HalfD) * 0.5f), YawDeg, GatehouseDeckZ + ParapetH, 0.62f));
	ShadowCasters.Add(FShadowCaster::MakeBox(Frame.ToWorld(0.f, (DonjonY0 + DonjonY1) * 0.5f),
		FVector2D(DonjonHalfW, (DonjonY1 - DonjonY0) * 0.5f), YawDeg, DonjonTopZ + ParapetH, 0.62f));
	for (const FTowerSpec& T : Towers())
	{
		ShadowCasters.Add(FShadowCaster::MakeTrunk(Frame.ToWorld(float(T.Center.X), float(T.Center.Y)),
			T.Radius, T.bFront ? (FrontTowerDeckZ + ParapetH) : (RearTowerWallZ + RearTowerSpireH * 0.6f), 0.62f));
	}
}
