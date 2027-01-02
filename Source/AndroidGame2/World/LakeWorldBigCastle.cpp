// SURVIVAL -> BIG CASTLE (Floor 1, Quarters 1 & 2 = 7,200 m^2, Return to Castle Wolfenstein atmosphere).
// Strictly reuses already-cooked game textures & materials (0 extra MB of image assets) and chunks geometry
// on a 15 x 15 m spatial grid in lighting channel 1 so UE 5.9 Mobile Forward Shading illuminates every room
// with our dynamic pool of 12 flickering warm torch lights while keeping Adreno 610 frame rates smooth.

#include "World/LakeWorld.h"
#include "World/BigCastleLayout.h"
#include "World/BigCastleTorches.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace BigCastleBuildLocal
{
	using namespace BigCastleLayout;
	constexpr float CM = 100.f;
	constexpr float ChunkSizeM = 15.f;

	enum class EMatSlot : uint8
	{
		MossyStone = 0,
		AshlarStone,
		DarkStone,
		TrimStone,
		CobbleFloor,
		StepsStone,
		RailStone,
		BrickHearth,
		DarkTimber,
		Iron,
		Gold,
		BannerRed,
		BannerBlue,
		Water,
		EmberGlow,
		Count
	};

	struct FChunkKey
	{
		int32 CX = 0;
		int32 CY = 0;
		int32 CZ = 0;
		EMatSlot Slot = EMatSlot::MossyStone;
		bool bCollide = true;

		bool operator==(const FChunkKey& O) const
		{
			return CX == O.CX && CY == O.CY && CZ == O.CZ && Slot == O.Slot && bCollide == O.bCollide;
		}
	};

	FORCEINLINE uint32 GetTypeHash(const FChunkKey& K)
	{
		uint32 H = HashCombine(::GetTypeHash(K.CX), ::GetTypeHash(K.CY));
		H = HashCombine(H, ::GetTypeHash(K.CZ));
		H = HashCombine(H, ::GetTypeHash(uint8(K.Slot)));
		return HashCombine(H, ::GetTypeHash(K.bCollide));
	}

	struct FMeshBucket
	{
		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> T;
	};

	/**
	 * Spatial 15 x 15 m chunked procedural mesh builder with upright metre-scale UVs (zero stretching on
	 * M_LakeCastleStone mossy walls and seamless world-tex UVs on all other castle materials).
	 */
	struct FChunkedCastleBuilder
	{
		FVector OriginCm = FVector::ZeroVector;
		TMap<FChunkKey, FMeshBucket> Buckets;

		FVector ToWorld(float X, float Y, float Z) const
		{
			return OriginCm + FVector(X * CM, Y * CM, Z * CM);
		}

		static void TileScale(EMatSlot Slot, float& OutW, float& OutH)
		{
			switch (Slot)
			{
			case EMatSlot::MossyStone:  OutW = 3.2f; OutH = 2.4f; return;
			case EMatSlot::BrickHearth: OutW = 1.6f; OutH = 1.6f; return;
			case EMatSlot::DarkTimber:  OutW = 1.5f; OutH = 1.5f; return;
			case EMatSlot::BannerRed:
			case EMatSlot::BannerBlue:  OutW = 1.4f; OutH = 2.8f; return;
			default:                    OutW = 2.8f; OutH = 2.8f; return;
			}
		}

		FMeshBucket& BucketFor(float CXM, float CYM, float CZM, EMatSlot Slot, bool bCollide)
		{
			const int32 Storey = (CZM >= 5.75f) ? 1 : 0;
			const FChunkKey Key{ FMath::FloorToInt(CXM / ChunkSizeM), FMath::FloorToInt(CYM / ChunkSizeM), Storey, Slot, bCollide };
			return Buckets.FindOrAdd(Key);
		}

		static void AddTri(FMeshBucket& B, const FVector& A, const FVector& C1, const FVector& C2,
			const FVector2D& UVA, const FVector2D& UVB, const FVector2D& UVC, const FVector& OutN)
		{
			const FVector UN = OutN.GetSafeNormal();
			if (UN.IsNearlyZero())
			{
				return;
			}
			const int32 Base = B.V.Num();
			if (FVector::DotProduct(FVector::CrossProduct(C1 - A, C2 - A), UN) > 0.f)
			{
				B.V.Append({ A, C2, C1 });
				B.UV.Append({ UVA, UVC, UVB });
			}
			else
			{
				B.V.Append({ A, C1, C2 });
				B.UV.Append({ UVA, UVB, UVC });
			}
			B.N.Append({ UN, UN, UN });
			B.T.Append({ Base, Base + 1, Base + 2 });
		}

		static void AddQuad(FMeshBucket& B, const FVector& A, const FVector& C1, const FVector& C2, const FVector& D,
			const FVector2D& UVA, const FVector2D& UVB, const FVector2D& UVC, const FVector2D& UVD, const FVector& OutN)
		{
			AddTri(B, A, C1, C2, UVA, UVB, UVC, OutN);
			AddTri(B, A, C2, D, UVA, UVC, UVD, OutN);
		}

		/** Adds one box directly into the chunk matching its center. */
		void AddBoxRaw(EMatSlot Slot, float X0, float X1, float Y0, float Y1, float Z0, float Z1,
			bool bCollide = true, bool bSkipTop = false, bool bSkipBottom = false)
		{
			if (X1 - X0 < 0.005f || Y1 - Y0 < 0.005f || Z1 - Z0 < 0.005f)
			{
				return;
			}
			float TileW, TileH;
			TileScale(Slot, TileW, TileH);
			FMeshBucket& B = BucketFor((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f, Slot, bCollide);

			const FVector P000 = ToWorld(X0, Y0, Z0), P100 = ToWorld(X1, Y0, Z0);
			const FVector P010 = ToWorld(X0, Y1, Z0), P110 = ToWorld(X1, Y1, Z0);
			const FVector P001 = ToWorld(X0, Y0, Z1), P101 = ToWorld(X1, Y0, Z1);
			const FVector P011 = ToWorld(X0, Y1, Z1), P111 = ToWorld(X1, Y1, Z1);

			const float UX0 = X0 / TileW, UX1 = X1 / TileW;
			const float UY0 = Y0 / TileW, UY1 = Y1 / TileW;
			const float VZ0 = -Z0 / TileH, VZ1 = -Z1 / TileH;

			AddQuad(B, P010, P110, P111, P011, { UX0, VZ0 }, { UX1, VZ0 }, { UX1, VZ1 }, { UX0, VZ1 }, FVector(0, 1, 0));
			AddQuad(B, P100, P000, P001, P101, { -UX1, VZ0 }, { -UX0, VZ0 }, { -UX0, VZ1 }, { -UX1, VZ1 }, FVector(0, -1, 0));
			AddQuad(B, P110, P100, P101, P111, { -UY1, VZ0 }, { -UY0, VZ0 }, { -UY0, VZ1 }, { -UY1, VZ1 }, FVector(1, 0, 0));
			AddQuad(B, P000, P010, P011, P001, { UY0, VZ0 }, { UY1, VZ0 }, { UY1, VZ1 }, { UY0, VZ1 }, FVector(-1, 0, 0));
			if (!bSkipTop)
			{
				AddQuad(B, P001, P101, P111, P011, { UX0, Y0 / TileH }, { UX1, Y0 / TileH }, { UX1, Y1 / TileH }, { UX0, Y1 / TileH }, FVector::UpVector);
			}
			if (!bSkipBottom)
			{
				AddQuad(B, P010, P110, P100, P000, { UX0, Y1 / TileH }, { UX1, Y1 / TileH }, { UX1, Y0 / TileH }, { UX0, Y0 / TileH }, FVector::DownVector);
			}
		}

		/** Automatically slices large walls, floors and ceilings on 15 m grid lines so every mobile chunk gets up to 4 local torch lights! */
		void AddBox(EMatSlot Slot, float X0, float X1, float Y0, float Y1, float Z0, float Z1,
			bool bCollide = true, bool bSkipTop = false, bool bSkipBottom = false)
		{
			if (X1 - X0 < 0.005f || Y1 - Y0 < 0.005f || Z1 - Z0 < 0.005f)
			{
				return;
			}
			const int32 IX0 = FMath::FloorToInt(X0 / ChunkSizeM);
			const int32 IX1 = FMath::FloorToInt((X1 - 0.001f) / ChunkSizeM);
			const int32 IY0 = FMath::FloorToInt(Y0 / ChunkSizeM);
			const int32 IY1 = FMath::FloorToInt((Y1 - 0.001f) / ChunkSizeM);
			for (int32 IX = IX0; IX <= IX1; ++IX)
			{
				const float SX0 = FMath::Max(X0, IX * ChunkSizeM);
				const float SX1 = FMath::Min(X1, (IX + 1) * ChunkSizeM);
				for (int32 IY = IY0; IY <= IY1; ++IY)
				{
					const float SY0 = FMath::Max(Y0, IY * ChunkSizeM);
					const float SY1 = FMath::Min(Y1, (IY + 1) * ChunkSizeM);
					AddBoxRaw(Slot, SX0, SX1, SY0, SY1, Z0, Z1, bCollide, bSkipTop, bSkipBottom);
				}
			}
		}

		/** Flat horizontal top-only or bottom-only quad sliced across 15 m chunks (e.g. water surface, inlaid floor accents). */
		void AddFlatSheet(EMatSlot Slot, float X0, float X1, float Y0, float Y1, float Z, bool bFaceUp = true, bool bCollide = false)
		{
			float TileW, TileH;
			TileScale(Slot, TileW, TileH);
			const int32 IX0 = FMath::FloorToInt(X0 / ChunkSizeM);
			const int32 IX1 = FMath::FloorToInt((X1 - 0.001f) / ChunkSizeM);
			const int32 IY0 = FMath::FloorToInt(Y0 / ChunkSizeM);
			const int32 IY1 = FMath::FloorToInt((Y1 - 0.001f) / ChunkSizeM);
			for (int32 IX = IX0; IX <= IX1; ++IX)
			{
				const float SX0 = FMath::Max(X0, IX * ChunkSizeM);
				const float SX1 = FMath::Min(X1, (IX + 1) * ChunkSizeM);
				for (int32 IY = IY0; IY <= IY1; ++IY)
				{
					const float SY0 = FMath::Max(Y0, IY * ChunkSizeM);
					const float SY1 = FMath::Min(Y1, (IY + 1) * ChunkSizeM);
					FMeshBucket& B = BucketFor((SX0 + SX1) * 0.5f, (SY0 + SY1) * 0.5f, Z, Slot, bCollide);
					const FVector P00 = ToWorld(SX0, SY0, Z), P10 = ToWorld(SX1, SY0, Z);
					const FVector P11 = ToWorld(SX1, SY1, Z), P01 = ToWorld(SX0, SY1, Z);
					const FVector2D U00(SX0 / TileW, SY0 / TileH), U10(SX1 / TileW, SY0 / TileH);
					const FVector2D U11(SX1 / TileW, SY1 / TileH), U01(SX0 / TileW, SY1 / TileH);
					if (bFaceUp)
					{
						AddQuad(B, P00, P10, P11, P01, U00, U10, U11, U01, FVector::UpVector);
					}
					else
					{
						AddQuad(B, P01, P11, P10, P00, U01, U11, U10, U00, FVector::DownVector);
					}
				}
			}
		}

		/** Pointed Gothic arch spandrel spanning Along [A0..A1], Fixed [F0..F1], Z [SpringZ..TopZ] with apex at ApexZ. */
		void AddPointedArchSpandrel(EMatSlot Slot, bool bAlongX, float F0, float F1, float A0, float A1,
			float SpringZ, float ApexZ, float TopZ, bool bCollide = true, int32 Segs = 10)
		{
			const float MidA = (A0 + A1) * 0.5f;
			const float HalfSpan = (A1 - A0) * 0.5f;
			const float ArchH = FMath::Max(ApexZ - SpringZ, 0.05f);
			if (HalfSpan < 0.05f || TopZ <= SpringZ + 0.02f)
			{
				return;
			}
			float TileW, TileH;
			TileScale(Slot, TileW, TileH);
			const float MidF = (F0 + F1) * 0.5f;
			FMeshBucket& B = BucketFor(bAlongX ? MidA : MidF, bAlongX ? MidF : MidA, (SpringZ + TopZ) * 0.5f, Slot, bCollide);

			auto Pt = [&](float A, float F, float Z) { return bAlongX ? ToWorld(A, F, Z) : ToWorld(F, A, Z); };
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

				AddQuad(B, Pt(X0, F1, Z0), Pt(X1, F1, Z1), Pt(X1, F1, TopZ), Pt(X0, F1, TopZ), { U0, V0 }, { U1, V1 }, { U1, VTop }, { U0, VTop }, NPos);
				AddQuad(B, Pt(X1, F0, Z1), Pt(X0, F0, Z0), Pt(X0, F0, TopZ), Pt(X1, F0, TopZ), { -U1, V1 }, { -U0, V0 }, { -U0, VTop }, { -U1, VTop }, NNeg);

				const FVector SegDir = (Pt(X1, F0, Z1) - Pt(X0, F0, Z0)).GetSafeNormal();
				const FVector ThickDir = (Pt(X0, F1, Z0) - Pt(X0, F0, Z0)).GetSafeNormal();
				FVector SoffitN = FVector::CrossProduct(SegDir, ThickDir).GetSafeNormal();
				if (SoffitN.Z > 0.f)
				{
					SoffitN = -SoffitN;
				}
				const float VF0 = F0 / TileW, VF1 = F1 / TileW;
				AddQuad(B, Pt(X0, F0, Z0), Pt(X1, F0, Z1), Pt(X1, F1, Z1), Pt(X0, F1, Z0), { U0, VF0 }, { U1, VF0 }, { U1, VF1 }, { U0, VF1 }, SoffitN);
			}
		}

		/** N-sided column or octagonal plinth with clean cylindrical UV wrapping. */
		void AddPrism(EMatSlot Slot, float CX, float CY, float Radius, float Z0, float Z1, int32 Sides,
			bool bCollide = true, bool bTopCap = true, bool bBottomCap = false, float AngleOffsetRad = 0.f)
		{
			float TileW, TileH;
			TileScale(Slot, TileW, TileH);
			FMeshBucket& B = BucketFor(CX, CY, (Z0 + Z1) * 0.5f, Slot, bCollide);
			const float Circum = UE_TWO_PI * Radius;
			const float TilesAround = float(FMath::Max(2, FMath::RoundToInt(Circum / TileW)));
			const float V0 = -Z0 / TileH, V1 = -Z1 / TileH;
			for (int32 i = 0; i < Sides; ++i)
			{
				const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
				const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
				const FVector P0 = ToWorld(CX + FMath::Cos(A0) * Radius, CY + FMath::Sin(A0) * Radius, Z0);
				const FVector P1 = ToWorld(CX + FMath::Cos(A1) * Radius, CY + FMath::Sin(A1) * Radius, Z0);
				const FVector P2 = ToWorld(CX + FMath::Cos(A0) * Radius, CY + FMath::Sin(A0) * Radius, Z1);
				const FVector P3 = ToWorld(CX + FMath::Cos(A1) * Radius, CY + FMath::Sin(A1) * Radius, Z1);
				const float AMid = (A0 + A1) * 0.5f;
				const FVector OutN(FMath::Cos(AMid), FMath::Sin(AMid), 0.f);
				AddQuad(B, P0, P1, P3, P2, { TilesAround * i / Sides, V0 }, { TilesAround * (i + 1) / Sides, V0 },
					{ TilesAround * (i + 1) / Sides, V1 }, { TilesAround * i / Sides, V1 }, OutN);
			}
			if (bTopCap)
			{
				const FVector C = ToWorld(CX, CY, Z1);
				for (int32 i = 0; i < Sides; ++i)
				{
					const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
					const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
					const float X0 = CX + FMath::Cos(A0) * Radius, Y0 = CY + FMath::Sin(A0) * Radius;
					const float X1 = CX + FMath::Cos(A1) * Radius, Y1 = CY + FMath::Sin(A1) * Radius;
					AddTri(B, C, ToWorld(X0, Y0, Z1), ToWorld(X1, Y1, Z1), { CX / TileW, CY / TileH }, { X0 / TileW, Y0 / TileH }, { X1 / TileW, Y1 / TileH }, FVector::UpVector);
				}
			}
			if (bBottomCap)
			{
				const FVector C = ToWorld(CX, CY, Z0);
				for (int32 i = 0; i < Sides; ++i)
				{
					const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
					const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
					const float X0 = CX + FMath::Cos(A0) * Radius, Y0 = CY + FMath::Sin(A0) * Radius;
					const float X1 = CX + FMath::Cos(A1) * Radius, Y1 = CY + FMath::Sin(A1) * Radius;
					AddTri(B, C, ToWorld(X1, Y1, Z0), ToWorld(X0, Y0, Z0), { CX / TileW, CY / TileH }, { X1 / TileW, Y1 / TileH }, { X0 / TileW, Y0 / TileH }, FVector::DownVector);
				}
			}
		}

		/** Hollow N-gon ring wall segment (for Bastion Tower drum walls with exact slit/door openings). */
		void AddRingWallSeg(EMatSlot Slot, float CX, float CY, float InnerR, float OuterR, float Z0, float Z1,
			float A0, float A1, bool bCollide = true, bool bSkipCaps = true)
		{
			if (Z1 - Z0 < 0.01f)
			{
				return;
			}
			float TileW, TileH;
			TileScale(Slot, TileW, TileH);
			const float AMid = (A0 + A1) * 0.5f;
			const float MidR = (InnerR + OuterR) * 0.5f;
			FMeshBucket& B = BucketFor(CX + FMath::Cos(AMid) * MidR, CY + FMath::Sin(AMid) * MidR, (Z0 + Z1) * 0.5f, Slot, bCollide);

			const float ULen = FMath::Abs(A1 - A0) * OuterR / TileW;
			const float UT = (OuterR - InnerR) / TileW;
			const float V0 = -Z0 / TileH, V1 = -Z1 / TileH;

			const FVector O0B = ToWorld(CX + FMath::Cos(A0) * OuterR, CY + FMath::Sin(A0) * OuterR, Z0);
			const FVector O1B = ToWorld(CX + FMath::Cos(A1) * OuterR, CY + FMath::Sin(A1) * OuterR, Z0);
			const FVector O0T = ToWorld(CX + FMath::Cos(A0) * OuterR, CY + FMath::Sin(A0) * OuterR, Z1);
			const FVector O1T = ToWorld(CX + FMath::Cos(A1) * OuterR, CY + FMath::Sin(A1) * OuterR, Z1);
			const FVector I0B = ToWorld(CX + FMath::Cos(A0) * InnerR, CY + FMath::Sin(A0) * InnerR, Z0);
			const FVector I1B = ToWorld(CX + FMath::Cos(A1) * InnerR, CY + FMath::Sin(A1) * InnerR, Z0);
			const FVector I0T = ToWorld(CX + FMath::Cos(A0) * InnerR, CY + FMath::Sin(A0) * InnerR, Z1);
			const FVector I1T = ToWorld(CX + FMath::Cos(A1) * InnerR, CY + FMath::Sin(A1) * InnerR, Z1);

			const FVector OutN(FMath::Cos(AMid), FMath::Sin(AMid), 0.f);
			const FVector End0N(FMath::Sin(A0), -FMath::Cos(A0), 0.f);
			const FVector End1N(-FMath::Sin(A1), FMath::Cos(A1), 0.f);

			AddQuad(B, O0B, O1B, O1T, O0T, { 0, V0 }, { ULen, V0 }, { ULen, V1 }, { 0, V1 }, OutN);
			AddQuad(B, I1B, I0B, I0T, I1T, { 0, V0 }, { ULen, V0 }, { ULen, V1 }, { 0, V1 }, -OutN);
			AddQuad(B, I0B, O0B, O0T, I0T, { 0, V0 }, { UT, V0 }, { UT, V1 }, { 0, V1 }, End0N);
			AddQuad(B, O1B, I1B, I1T, O1T, { 0, V0 }, { UT, V0 }, { UT, V1 }, { 0, V1 }, End1N);
			if (!bSkipCaps)
			{
				AddQuad(B, I0T, O0T, O1T, I1T, { 0, 0 }, { UT, 0 }, { UT, ULen }, { 0, ULen }, FVector::UpVector);
				AddQuad(B, O0B, I0B, I1B, O1B, { 0, 0 }, { UT, 0 }, { UT, ULen }, { 0, ULen }, FVector::DownVector);
			}
		}

		/** Hanging medieval tapestry banner with pointed pennant tail (pure procedural, zero Z-fighting). */
		void AddBanner(EMatSlot Slot, float X, float Y, float TopZ, float Width, float Drop, const FVector2D& OutN)
		{
			const FVector2D N = OutN.GetSafeNormal();
			const FVector2D Side(-N.Y, N.X);
			const FVector2D P = FVector2D(X, Y) + N * 0.14f; // cleanly 14 cm proud of stone wall/pier!
			const float HW = Width * 0.5f;
			const float TailZ = TopZ - Drop;
			const float NotchZ = TailZ + Drop * 0.22f;
			// Iron horizontal rod + wall pegs.
			AddBoxRaw(EMatSlot::Iron,
				FMath::Min(P.X - Side.X * (HW + 0.12f), P.X + Side.X * (HW + 0.12f)) - 0.04f,
				FMath::Max(P.X - Side.X * (HW + 0.12f), P.X + Side.X * (HW + 0.12f)) + 0.04f,
				FMath::Min(P.Y - Side.Y * (HW + 0.12f), P.Y + Side.Y * (HW + 0.12f)) - 0.04f,
				FMath::Max(P.Y - Side.Y * (HW + 0.12f), P.Y + Side.Y * (HW + 0.12f)) + 0.04f,
				TopZ - 0.04f, TopZ + 0.05f, false);

			FMeshBucket& B = BucketFor(P.X, P.Y, TopZ - Drop * 0.5f, Slot, false);
			const FVector TL = ToWorld(P.X - Side.X * HW, P.Y - Side.Y * HW, TopZ);
			const FVector TR = ToWorld(P.X + Side.X * HW, P.Y + Side.Y * HW, TopZ);
			const FVector BL = ToWorld(P.X - Side.X * HW, P.Y - Side.Y * HW, NotchZ);
			const FVector BR = ToWorld(P.X + Side.X * HW, P.Y + Side.Y * HW, NotchZ);
			const FVector Tip = ToWorld(P.X, P.Y, TailZ);
			const FVector FN(N.X, N.Y, 0.f);
			// Front face.
			AddQuad(B, TL, TR, BR, BL, { 0.f, 0.f }, { 1.f, 0.f }, { 1.f, 0.78f }, { 0.f, 0.78f }, FN);
			AddTri(B, BL, BR, Tip, { 0.f, 0.78f }, { 1.f, 0.78f }, { 0.5f, 1.f }, FN);
			// Slight offset back face so hanging banners on freestanding piers are visible from both sides.
			const FVector BackOff = -FN * 2.5f;
			AddQuad(B, TR + BackOff, TL + BackOff, BL + BackOff, BR + BackOff, { 0.f, 0.f }, { 1.f, 0.f }, { 1.f, 0.78f }, { 0.f, 0.78f }, -FN);
			AddTri(B, BR + BackOff, BL + BackOff, Tip + BackOff, { 0.f, 0.78f }, { 1.f, 0.78f }, { 0.5f, 1.f }, -FN);
		}

		/** Ornate stone pillar with plinth base, shaft, and Gothic capital (zero overlap!). */
		void AddStoneColumn(float CX, float CY, float Z0, float Z1, float Radius = 0.52f, bool bOctagon = true)
		{
			const int32 Sides = bOctagon ? 8 : 10;
			const float BaseH = 0.45f;
			const float CapH = 0.42f;
			AddBoxRaw(EMatSlot::DarkStone, CX - Radius - 0.14f, CX + Radius + 0.14f, CY - Radius - 0.14f, CY + Radius + 0.14f, Z0, Z0 + BaseH, true, false, true);
			AddPrism(EMatSlot::AshlarStone, CX, CY, Radius, Z0 + BaseH, Z1 - CapH, Sides, true, false, false);
			AddBoxRaw(EMatSlot::TrimStone, CX - Radius - 0.18f, CX + Radius + 0.18f, CY - Radius - 0.18f, CY + Radius + 0.18f, Z1 - CapH, Z1, true, true, false);
		}
	};
}

void ALakeWorld::BuildBigCastle()
{
	using namespace BigCastleBuildLocal;
	const FVector Origin = GetActorLocation();

	// Resolve shaded interior materials (all reused from existing cooked /Game/Lake/Materials/* — 0 extra image MB!).
	UMaterialInterface* Mats[int32(EMatSlot::Count)] = {};
	auto MakeTinted = [&](UMaterialInterface* Base, const TCHAR* Name, const FLinearColor& Mult) -> UMaterialInterface*
	{
		if (!Base)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this, Name);
		for (const TCHAR* Param : { TEXT("TintA"), TEXT("TintB"), TEXT("Tint") })
		{
			FLinearColor Cur;
			if (Base->GetVectorParameterValue(FHashedMaterialParameterInfo(Param), Cur))
			{
				D->SetVectorParameterValue(Param, Cur * Mult);
			}
		}
		ShadeMaterials.Add(FString(Name), D);
		return D;
	};

	Mats[int32(EMatSlot::MossyStone)]  = MakeTinted(MatLakeCastleStone ? MatLakeCastleStone.Get() : MatCastleStone.Get(), TEXT("BC_MossyStone"), FLinearColor(0.86f, 0.84f, 0.82f, 1.f));
	Mats[int32(EMatSlot::AshlarStone)] = MakeTinted(MatCastleStone, TEXT("BC_AshlarStone"), FLinearColor(0.76f, 0.72f, 0.68f, 1.f));
	Mats[int32(EMatSlot::DarkStone)]   = MakeTinted(MatCastleStoneDark, TEXT("BC_DarkStone"), FLinearColor(0.60f, 0.62f, 0.68f, 1.f));
	Mats[int32(EMatSlot::TrimStone)]   = MakeTinted(MatCastleStoneTrim, TEXT("BC_TrimStone"), FLinearColor(0.70f, 0.67f, 0.62f, 1.f));
	Mats[int32(EMatSlot::CobbleFloor)] = MakeTinted(MatCastleCobble ? MatCastleCobble.Get() : MatCastleStoneDark.Get(), TEXT("BC_CobbleFloor"), FLinearColor(0.68f, 0.66f, 0.64f, 1.f));
	Mats[int32(EMatSlot::StepsStone)]  = MakeTinted(MatCastleSteps ? MatCastleSteps.Get() : MatCastleStone.Get(), TEXT("BC_StepsStone"), FLinearColor(0.74f, 0.70f, 0.66f, 1.f));
	Mats[int32(EMatSlot::RailStone)]   = MakeTinted(MatCastleRailStone ? MatCastleRailStone.Get() : MatCastleStoneDark.Get(), TEXT("BC_RailStone"), FLinearColor(0.72f, 0.70f, 0.68f, 1.f));
	Mats[int32(EMatSlot::BrickHearth)] = MakeTinted(MatBrick, TEXT("BC_BrickHearth"), FLinearColor(0.84f, 0.72f, 0.64f, 1.f));
	Mats[int32(EMatSlot::DarkTimber)]  = MakeTinted(MatCastleWood ? MatCastleWood.Get() : MatWood.Get(), TEXT("BC_DarkTimber"), FLinearColor(0.66f, 0.56f, 0.46f, 1.f));
	Mats[int32(EMatSlot::Iron)]        = MakeTinted(MatCastleIron ? MatCastleIron.Get() : MatMetal.Get(), TEXT("BC_Iron"), FLinearColor(0.78f, 0.82f, 0.90f, 1.f));
	Mats[int32(EMatSlot::Gold)]        = MakeTinted(MatCastleGold ? MatCastleGold.Get() : MatMetal.Get(), TEXT("BC_Gold"), FLinearColor(0.90f, 0.76f, 0.44f, 1.f));
	Mats[int32(EMatSlot::BannerRed)]   = MatCastleBannerRed ? MatCastleBannerRed.Get() : Mats[int32(EMatSlot::BrickHearth)];
	Mats[int32(EMatSlot::BannerBlue)]  = MatCastleBannerBlue ? MatCastleBannerBlue.Get() : Mats[int32(EMatSlot::DarkStone)];
	Mats[int32(EMatSlot::Water)]       = MatWater ? MatWater.Get() : Mats[int32(EMatSlot::DarkStone)];
	if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UMaterialInstanceDynamic* Glow = UMaterialInstanceDynamic::Create(Emissive, this, TEXT("BC_EmberGlow"));
		Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(2.6f, 0.75f, 0.10f, 1.f));
		Mats[int32(EMatSlot::EmberGlow)] = Glow;
	}

	FChunkedCastleBuilder B;
	B.OriginCm = Origin;

	// =========================================================================
	// 1. FLOORS (sliced cleanly on 15 m chunks; zero overlap with Crypt or Cistern)
	// =========================================================================
	// NO TWO SURFACES THAT LOOK DIFFERENT IN ONE PLANE, or they flicker through each other on the phone (test World.BigCastleNoFlicker).
	// So floors, decks and roofs end INSIDE the walls round them (SlabIn), never flush with a wall's face, and the walls' own sills in
	// the doorways are of the floor's stone (its picture goes by the place in the world: the same on both).
	constexpr float SlabIn = 0.3f;
	constexpr float SlabMinX = MinX + SlabIn, SlabMaxX = MaxX - SlabIn, SlabMinY = MinY + SlabIn, SlabMaxY = Q3MaxY - SlabIn;
	// Grand Gothic Spine floor (Y in [-15.5, -1.5], full 120 m East-West; beside the sunken Granary it ends inside the wall).
	B.AddBox(EMatSlot::CobbleFloor, SlabMinX, -30.0f, -15.5f + SlabIn, MaxY, -0.6f, FloorZ, true, false, true);
	B.AddBox(EMatSlot::CobbleFloor, -30.0f, SlabMaxX, -15.5f, MaxY, -0.6f, FloorZ, true, false, true);

	// Middle Wing floors (Y in [-36.5, -15.5]):
	// - Q1 Ancient Crypt sunken floor (X in [-60, -30.5], Z = -0.6 m) with solid perimeter drop-curbs.
	B.AddBox(EMatSlot::DarkStone, SlabMinX, -30.0f, -36.0f, -15.5f, -1.2f, SunkenFloorZ, true, false, true);
	// - Q1 Guardhouse + Q2 Great War Hall + Q2 Shadow Chapel (X in [-30.0, +60.0], Z = 0.0 m).
	B.AddBox(EMatSlot::CobbleFloor, -30.0f, SlabMaxX, -36.0f, -15.5f, -0.6f, FloorZ, true, false, true);

	// South Wing floors (Y in [-60.0, -36.0]):
	// - Q1 South rooms (Dungeon Cell Block + Warden's Vault + Vaulted Cellar: X in [-60, 0]).
	B.AddBox(EMatSlot::CobbleFloor, SlabMinX, 0.5f, SlabMinY, -36.0f, -0.6f, FloorZ, true, false, true);
	// - Q2 Sunken Cistern perimeter walkways & cruciform bridges (X in [0.5, 29.5], Y in [-60, -36.0]):
	//   North walkway Y in [-41.0, -36.0], South walkway Y in [-60.0, -54.0]
	B.AddBox(EMatSlot::CobbleFloor, 0.5f, 29.5f, -41.0f, -36.0f, CisternBedZ, FloorZ, true, false, true);
	B.AddBox(EMatSlot::CobbleFloor, 0.5f, 29.5f, SlabMinY, -54.0f, CisternBedZ, FloorZ, true, false, true);
	//   West walkway X in [0.5, 5.0], East walkway X in [25.0, 29.5] (between -54 and -41, zero overlap!)
	B.AddBox(EMatSlot::CobbleFloor, 0.5f, 5.0f, -54.0f, -41.0f, CisternBedZ, FloorZ, true, false, true);
	B.AddBox(EMatSlot::CobbleFloor, 25.0f, 29.5f, -54.0f, -41.0f, CisternBedZ, FloorZ, true, false, true);
	//   Cistern cruciform stone bridges: N-S bridge (X in [12.7, 17.3], Y in [-54, -41]), E-W bridge arms!
	B.AddBox(EMatSlot::CobbleFloor, 12.7f, 17.3f, -54.0f, -41.0f, -0.55f, FloorZ, true, false, false);
	B.AddBox(EMatSlot::CobbleFloor, 5.0f, 12.7f, -49.5f, -45.5f, -0.55f, FloorZ, true, false, false);
	B.AddBox(EMatSlot::CobbleFloor, 17.3f, 25.0f, -49.5f, -45.5f, -0.55f, FloorZ, true, false, false);
	//   Cistern dark basin stone bed + moody midnight water sheet in the 4 quadrants around the bridges!
	B.AddBox(EMatSlot::DarkStone, 5.0f, 25.0f, -54.0f, -41.0f, -2.1f, CisternBedZ, true, false, true);
	B.AddFlatSheet(EMatSlot::Water, 5.02f, 12.68f, -53.98f, -49.52f, CisternWaterZ, true, false);
	B.AddFlatSheet(EMatSlot::Water, 17.32f, 24.98f, -53.98f, -49.52f, CisternWaterZ, true, false);
	B.AddFlatSheet(EMatSlot::Water, 5.02f, 12.68f, -45.48f, -41.02f, CisternWaterZ, true, false);
	B.AddFlatSheet(EMatSlot::Water, 17.32f, 24.98f, -45.48f, -41.02f, CisternWaterZ, true, false);
	//   Cistern parapet curbs bordering the 4 water pools (0.85 m high RailStone: keeps player dry & frames the dark water!).
	auto AddCisternCurb = [&](float PX0, float PX1, float PY0, float PY1)
	{
		constexpr float CW = 0.36f, CH = 0.88f;
		B.AddBox(EMatSlot::RailStone, PX0 - CW, PX0, PY0 - CW, PY1 + CW, FloorZ, FloorZ + CH, true, false, true);
		B.AddBox(EMatSlot::RailStone, PX1, PX1 + CW, PY0 - CW, PY1 + CW, FloorZ, FloorZ + CH, true, false, true);
		B.AddBox(EMatSlot::RailStone, PX0, PX1, PY0 - CW, PY0, FloorZ, FloorZ + CH, true, false, true);
		B.AddBox(EMatSlot::RailStone, PX0, PX1, PY1, PY1 + CW, FloorZ, FloorZ + CH, true, false, true);
	};
	AddCisternCurb(5.0f, 12.7f, -54.0f, -49.5f);
	AddCisternCurb(17.3f, 25.0f, -54.0f, -49.5f);
	AddCisternCurb(5.0f, 12.7f, -45.5f, -41.0f);
	AddCisternCurb(17.3f, 25.0f, -45.5f, -41.0f);

	// - Q2 Library Archive & East Armory (X in [29.5, +60.0], Y in [-60.0, -36.0]).
	B.AddBox(EMatSlot::CobbleFloor, 29.5f, SlabMaxX, SlabMinY, -36.0f, -0.6f, FloorZ, true, false, true);

	// - Quarter 3 (Northwest: X in [-60.0, 0.0], Y in [0.0, +60.0] = 3,600 m^2, flush with Y = 0.0; beside the sunken Undercroft it ends inside the wall).
	B.AddBox(EMatSlot::CobbleFloor, SlabMinX, 0.0f, MaxY, 20.0f, -0.6f, FloorZ, true, false, true);
	B.AddBox(EMatSlot::CobbleFloor, SlabMinX, -SlabIn, 20.0f, 40.0f, -0.6f, FloorZ, true, false, true);
	B.AddBox(EMatSlot::CobbleFloor, SlabMinX, 0.0f, 40.0f, SlabMaxY, -0.6f, FloorZ, true, false, true);

	// - Quarter 4 (Northeast: X in [0.0, +60.0], Y in [0.0, +60.0] = 3,600 m^2 -> completes the full 14,400 m^2 Floor 1!):
	//   South band (Grand Forge & Haunted Wine Cellar: Y in [0.0, 20.0]) at FloorZ
	B.AddBox(EMatSlot::CobbleFloor, 0.0f, SlabMaxX, 0.0f, 20.0f, -0.6f, FloorZ, true, false, true);
	//   Middle band: Sunken Grand Undercroft (X in [0.0, 32.0], Y in [20.0, 40.0]) at SunkenFloorZ (-0.6 m) + Royal Treasury Gallery at FloorZ!
	B.AddBox(EMatSlot::DarkStone, 0.0f, 32.0f, 20.0f, 40.0f, -1.2f, SunkenFloorZ, true, false, true);
	B.AddBox(EMatSlot::CobbleFloor, 32.0f + SlabIn, SlabMaxX, 20.0f, 40.0f, -0.6f, FloorZ, true, false, true);
	//   North band (Royal War Room & NE Keep Guardroom: Y in [40.0, +60.0]) at FloorZ
	B.AddBox(EMatSlot::CobbleFloor, 0.0f, SlabMaxX, 40.0f, SlabMaxY, -0.6f, FloorZ, true, false, true);

	// =========================================================================
	// 2. CEILINGS, COMPLETE 4/4 FLOOR-2 DECK (DARKSTONE UNDERSIDE + COBBLE FLOOR!) & ROOF SLABS
	// =========================================================================
	// Complete Floor-1 ceiling / Floor-2 walkable cobblestone deck (all 4 quarters = 14,400 m^2; zero coplanar overlap, clean storey chunk split!):
	auto AddFloor2Deck = [&](float X0, float X1, float Y0, float Y1)
	{
		B.AddBox(EMatSlot::DarkStone, X0, X1, Y0, Y1, GrandCeilingZ, 5.82f, true, true, false);
		B.AddBox(EMatSlot::CobbleFloor, X0, X1, Y0, Y1, 5.82f, StoreyHeight, true, false, true);
	};
	// South Half (Q1 & Q2), cut cleanly around open Q1 ([-16.0..-9.8]) and Q2 ([6.0..12.2]) stairwells (at the wells the deck ends inside the wall beside them):
	AddFloor2Deck(SlabMinX, SlabMaxX, -33.3f, MaxY);
	AddFloor2Deck(SlabMinX, SlabMaxX, SlabMinY, -35.5f - SlabIn);
	AddFloor2Deck(SlabMinX, -16.0f, -35.5f - SlabIn, -33.3f);
	AddFloor2Deck(-9.8f, 6.0f, -35.5f - SlabIn, -33.3f);
	AddFloor2Deck(12.2f, SlabMaxX, -35.5f - SlabIn, -33.3f);

	// Quarter 3 Floor-2 deck (X in [-60.0, 0.0], Y in [0.0, +60.0]), cut cleanly around:
	//   - 2-Storey Open-Sky Midnight Cloister lightwell: X in [-50.5, -32.5], Y in [25.0, 35.0]
	//   - Open Q3 Throne Hall Stairwell #3 well:         X in [-28.0, -21.8], Y in [40.5, 42.7]
	AddFloor2Deck(SlabMinX, 0.0f, 0.0f, 25.0f);
	AddFloor2Deck(SlabMinX, -50.5f, 25.0f, 35.0f);
	AddFloor2Deck(-32.5f, 0.0f, 25.0f, 35.0f);
	AddFloor2Deck(SlabMinX, 0.0f, 35.0f, 40.5f - SlabIn);
	AddFloor2Deck(SlabMinX, -28.0f, 40.5f - SlabIn, 42.7f);
	AddFloor2Deck(-21.8f, 0.0f, 40.5f - SlabIn, 42.7f);
	AddFloor2Deck(SlabMinX, 0.0f, 42.7f, SlabMaxY);

	// Quarter 4 Floor-2 deck (X in [0.0, +60.0], Y in [0.0, +60.0]), cut cleanly around open Q4 War Room Stairwell #4 well (X in [6.0, 12.2], Y in [40.5, 42.7])!
	AddFloor2Deck(0.0f, SlabMaxX, 0.0f, 40.5f - SlabIn);
	AddFloor2Deck(0.0f, 6.0f, 40.5f - SlabIn, 42.7f);
	AddFloor2Deck(12.2f, SlabMaxX, 40.5f - SlabIn, 42.7f);
	AddFloor2Deck(0.0f, SlabMaxX, 42.7f, SlabMaxY);

	// Complete Floor 2 (all 4 quarters = 14,400 m^2) Roof Slabs (Z = 11.6..12.0 m), cut cleanly around the 2-Storey Cloister Open Sky Well!
	B.AddBox(EMatSlot::DarkStone, SlabMinX, SlabMaxX, SlabMinY, MaxY, Floor2GrandCeilingZ, Floor2TopZ, true, false, false);
	B.AddBox(EMatSlot::DarkStone, SlabMinX, 0.0f, 0.0f, 25.0f, Floor2GrandCeilingZ, Floor2TopZ, true, false, false);
	B.AddBox(EMatSlot::DarkStone, SlabMinX, -50.5f, 25.0f, 35.0f, Floor2GrandCeilingZ, Floor2TopZ, true, false, false);
	B.AddBox(EMatSlot::DarkStone, -32.5f, 0.0f, 25.0f, 35.0f, Floor2GrandCeilingZ, Floor2TopZ, true, false, false);
	B.AddBox(EMatSlot::DarkStone, SlabMinX, 0.0f, 35.0f, SlabMaxY, Floor2GrandCeilingZ, Floor2TopZ, true, false, false);
	B.AddBox(EMatSlot::DarkStone, 0.0f, SlabMaxX, 0.0f, SlabMaxY, Floor2GrandCeilingZ, Floor2TopZ, true, false, false);

	// Lower vaulted stone ceilings over Floor 2's private & vaulted wing chambers (all 4 quarters):
	B.AddBox(EMatSlot::DarkStone, InMinX, -32.5f, InMinY, -36.5f, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false); // F2 Q1 Castellan's Solar
	B.AddBox(EMatSlot::DarkStone, -31.5f, -16.5f, InMinY, -36.5f, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false); // F2 Q1 Royal Cartography
	B.AddBox(EMatSlot::DarkStone, -15.5f, -0.5f, InMinY, -36.5f, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false);  // F2 Q1 Upper Armory
	B.AddBox(EMatSlot::DarkStone, 30.5f, 45.5f, InMinY, -36.5f, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false);   // F2 Q2 Chancellor's Treasury
	B.AddBox(EMatSlot::DarkStone, 46.5f, InMaxX, InMinY, -36.5f, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false);  // F2 Q2 East Captain's Quarters
	B.AddBox(EMatSlot::DarkStone, InMinX, -30.5f, 0.02f, 19.5f, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false);   // F2 Q3 Royal Tapestry Hall
	B.AddBox(EMatSlot::DarkStone, InMinX, -34.5f, 40.5f, Q3InMaxY, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false);// F2 Q3 Royal Guest Chambers
	B.AddBox(EMatSlot::DarkStone, 31.0f, InMaxX, 0.02f, 19.5f, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false);    // F2 Q4 Upper Steward's Pantry
	B.AddBox(EMatSlot::DarkStone, 34.0f, InMaxX, 40.5f, Q3InMaxY, Floor2VaultCeilingZ + 0.45f, Floor2GrandCeilingZ - 0.04f, true, true, false); // F2 Q4 NE Watch Command

	// Oppressive low RTCW stone vault ceilings in the Dungeon Wing, Cellar, Crypt, Archive, East Armory, Q3 Alchemy/Ossuary & Q4 Wine Cellar/NE Keep.
	B.AddBox(EMatSlot::DarkStone, InMinX, -32.5f, InMinY, -36.5f, VaultCeilingZ, GrandCeilingZ - 0.04f, true, true, false); // Dungeon Cell Block
	B.AddBox(EMatSlot::DarkStone, -31.5f, -16.5f, InMinY, -36.5f, VaultCeilingZ, GrandCeilingZ - 0.04f, true, true, false); // Warden's Vault
	B.AddBox(EMatSlot::DarkStone, -15.5f, -0.5f, InMinY, -36.5f, VaultCeilingZ, GrandCeilingZ - 0.04f, true, true, false);  // Vaulted Cellar
	B.AddBox(EMatSlot::DarkStone, InMinX, -30.5f, -35.5f, -15.5f, VaultCeilingZ + 0.55f, GrandCeilingZ - 0.04f, true, true, false); // Crypt
	B.AddBox(EMatSlot::DarkStone, 30.5f, 45.5f, InMinY, -36.5f, VaultCeilingZ + 0.45f, GrandCeilingZ - 0.04f, true, true, false); // Archive
	B.AddBox(EMatSlot::DarkStone, 46.5f, InMaxX, InMinY, -36.5f, VaultCeilingZ, GrandCeilingZ - 0.04f, true, true, false); // East Armory
	B.AddBox(EMatSlot::DarkStone, InMinX, -30.5f, 0.02f, 19.5f, VaultCeilingZ + 0.35f, GrandCeilingZ - 0.04f, true, true, false); // Q3 Alchemy Lab
	B.AddBox(EMatSlot::DarkStone, InMinX, -34.5f, 40.5f, Q3InMaxY, VaultCeilingZ, GrandCeilingZ - 0.04f, true, true, false); // Q3 Ossuary
	B.AddBox(EMatSlot::DarkStone, 31.0f, InMaxX, 0.02f, 19.5f, VaultCeilingZ, GrandCeilingZ - 0.04f, true, true, false);     // Q4 Haunted Wine Cellar
	B.AddBox(EMatSlot::DarkStone, 34.0f, InMaxX, 40.5f, Q3InMaxY, VaultCeilingZ, GrandCeilingZ - 0.04f, true, true, false); // Q4 NE Keep Guardroom

	// =========================================================================
	// 3. OUTER & INTERIOR MASONRY WALLS WITH POINTED GOTHIC ARCHES & PORTCULLISES
	// =========================================================================
	for (const FWallSpec& W : Walls())
	{
		const EMatSlot WallMat = W.bMossy ? EMatSlot::MossyStone : (W.bDarkStone ? EMatSlot::DarkStone : EMatSlot::AshlarStone);
		const float F0 = W.Fixed - W.HalfThick;
		const float F1 = W.Fixed + W.HalfThick;

		TArray<FOpening> Sorted = W.Openings;
		Sorted.Sort([](const FOpening& A, const FOpening& B) { return A.Center < B.Center; });

		auto Masonry = [&](EMatSlot Slot, float S0, float S1, float Z0, float Z1)
		{
			if (S1 - S0 < 0.02f || Z1 - Z0 < 0.02f)
			{
				return;
			}
			// A Floor-1 wall ends level with Floor 2's cobbles, which lie over it: its own top would flicker through them in every doorway up there.
			const bool bUnderDeck = FMath::IsNearlyEqual(Z1, StoreyHeight, 0.01f);
			if (W.bAlongX)
			{
				B.AddBox(Slot, S0, S1, F0, F1, Z0, Z1, true, bUnderDeck && Slot != EMatSlot::CobbleFloor);
			}
			else
			{
				B.AddBox(Slot, F0, F1, S0, S1, Z0, Z1, true, bUnderDeck && Slot != EMatSlot::CobbleFloor);
			}
		};
		auto WallBox = [&](float S0, float S1, float Z0, float Z1) { Masonry(WallMat, S0, S1, Z0, Z1); };

		float Cur = W.A0;
		for (const FOpening& O : Sorted)
		{
			const float O0 = FMath::Max(Cur, O.Center - O.HalfWidth);
			const float O1 = FMath::Min(W.A1, O.Center + O.HalfWidth);
			if (O1 <= O0 + 0.02f)
			{
				continue;
			}
			// Solid full-height pier before this opening.
			WallBox(Cur, O0, W.Z0, W.Z1);
			// Sill masonry below window/slit opening; under a door the floor's own cobbles go on through the wall.
			if (!O.bArrowSlit)
			{
				Masonry(EMatSlot::CobbleFloor, O0, O1, FMath::Min(W.Z0, O.BottomZ - 0.18f), O.BottomZ);
			}
			else if (O.BottomZ > W.Z0 + 0.02f)
			{
				WallBox(O0, O1, W.Z0, O.BottomZ);
			}
			// Pointed Gothic arch spandrel + header masonry up to wall top.
			const float ArchHeight = FMath::Min(O.HalfWidth * 0.72f, (O.TopZ - O.BottomZ) * 0.42f);
			const float SpringZ = O.TopZ - ArchHeight;
			const float SpandrelTop = FMath::Min(W.Z1, O.TopZ + 0.12f);
			if (O.bPointedArch && ArchHeight > 0.12f)
			{
				B.AddPointedArchSpandrel(WallMat, W.bAlongX, F0, F1, O0, O1, SpringZ, O.TopZ, SpandrelTop, true, O.bArrowSlit ? 6 : 10);
				if (W.Z1 > SpandrelTop + 0.02f)
				{
					WallBox(O0, O1, SpandrelTop, W.Z1);
				}
			}
			else
			{
				WallBox(O0, O1, O.TopZ, W.Z1);
			}

			// Decorative stone frame on major doorways: 0.08 m proud of the wall's faces and 0.03 m into the opening, so that
			// it covers the wall's end (flush with it, frame and wall flickered through each other all over the inside of every doorway).
			if (!O.bArrowSlit)
			{
				auto Jamb = [&](float FromA, float ToA)
				{
					if (W.bAlongX)
					{
						B.AddBox(EMatSlot::TrimStone, FromA, ToA, F0 - 0.08f, F1 + 0.08f, FMath::Max(W.Z0, -0.6f), SpringZ + 0.1f, false);
					}
					else
					{
						B.AddBox(EMatSlot::TrimStone, F0 - 0.08f, F1 + 0.08f, FromA, ToA, FMath::Max(W.Z0, -0.6f), SpringZ + 0.1f, false);
					}
				};
				Jamb(O0 - 0.28f, O0 + 0.03f);
				Jamb(O1 - 0.03f, O1 + 0.28f);
			}

			// Wrought-iron vertical & cross bars inside outer fortress arrow slits (peeking into dark midnight sky!).
			if (O.bArrowSlit)
			{
				const float MidF = (F0 + F1) * 0.5f;
				const int32 BarCount = O.HalfWidth > 0.36f ? 2 : 1;
				for (int32 k = 0; k < BarCount; ++k)
				{
					const float A = (BarCount == 1) ? O.Center : FMath::Lerp(O0 + 0.22f, O1 - 0.22f, float(k) / float(BarCount - 1));
					if (W.bAlongX)
					{
						B.AddBoxRaw(EMatSlot::Iron, A - 0.035f, A + 0.035f, MidF - 0.035f, MidF + 0.035f, O.BottomZ, O.TopZ - 0.05f, true);
					}
					else
					{
						B.AddBoxRaw(EMatSlot::Iron, MidF - 0.035f, MidF + 0.035f, A - 0.035f, A + 0.035f, O.BottomZ, O.TopZ - 0.05f, true);
					}
				}
				const float CrossZ = (O.BottomZ + O.TopZ) * 0.5f;
				if (W.bAlongX)
				{
					B.AddBoxRaw(EMatSlot::Iron, O0, O1, MidF - 0.035f, MidF + 0.035f, CrossZ - 0.035f, CrossZ + 0.035f, false);
				}
				else
				{
					B.AddBoxRaw(EMatSlot::Iron, MidF - 0.035f, MidF + 0.035f, O0, O1, CrossZ - 0.035f, CrossZ + 0.035f, false);
				}
			}

			// Sealed Gothic Portcullis Gateways awaiting future quarters (works cleanly on both Floor 1 & Floor 2!).
			if (O.bPortcullis)
			{
				const int32 Verts = 9;
				const float BaseZ = FMath::Max(W.Z0, 0.f);
				const float CeilZ = W.Z1 - SlabThick;
				const float TopZ = W.Z1;
				if (W.bAlongX)
				{
					const float BarY = W.Fixed + 0.12f;
					for (int32 k = 0; k < Verts; ++k)
					{
						const float BX = FMath::Lerp(O0 + 0.22f, O1 - 0.22f, float(k) / float(Verts - 1));
						B.AddBoxRaw(EMatSlot::Iron, BX - 0.05f, BX + 0.05f, BarY - 0.05f, BarY + 0.05f, BaseZ + 0.02f, O.TopZ - 0.1f, true);
					}
					for (float DZ : { 0.35f, 1.25f, 2.20f, 3.15f, 3.95f })
					{
						if (BaseZ + DZ < O.TopZ - 0.15f)
						{
							B.AddBoxRaw(EMatSlot::Iron, O0, O1, BarY - 0.06f, BarY + 0.06f, BaseZ + DZ - 0.05f, BaseZ + DZ + 0.05f, true);
						}
					}
					// Deep dark stone shadow vestibule behind the North portcullis (Y in [0.0, +2.8]) hinting at next quarter!
					B.AddBox(EMatSlot::CobbleFloor, O0 - 0.5f, O1 + 0.5f, 0.0f, 2.8f, BaseZ - 0.18f, BaseZ, true, false, true);
					B.AddBox(EMatSlot::DarkStone, O0 - 0.5f, O1 + 0.5f, 0.0f, 2.8f, CeilZ, TopZ, true);
					B.AddBox(EMatSlot::MossyStone, O0 - 0.8f, O0 - 0.02f, 0.0f, 2.8f, BaseZ, CeilZ, true);
					B.AddBox(EMatSlot::MossyStone, O1 + 0.02f, O1 + 0.8f, 0.0f, 2.8f, BaseZ, CeilZ, true);
					B.AddBox(EMatSlot::DarkStone, O0 - 0.8f, O1 + 0.8f, 2.6f, 3.2f, BaseZ, CeilZ, true);
				}
				else
				{
					const float BarX = W.Fixed + 0.12f;
					for (int32 k = 0; k < Verts; ++k)
					{
						const float BY = FMath::Lerp(O0 + 0.22f, O1 - 0.22f, float(k) / float(Verts - 1));
						B.AddBoxRaw(EMatSlot::Iron, BarX - 0.05f, BarX + 0.05f, BY - 0.05f, BY + 0.05f, BaseZ + 0.02f, O.TopZ - 0.1f, true);
					}
					for (float DZ : { 0.35f, 1.25f, 2.20f, 3.15f, 3.95f })
					{
						if (BaseZ + DZ < O.TopZ - 0.15f)
						{
							B.AddBoxRaw(EMatSlot::Iron, BarX - 0.06f, BarX + 0.06f, O0, O1, BaseZ + DZ - 0.05f, BaseZ + DZ + 0.05f, true);
						}
					}
					// Deep dark stone shadow vestibule behind the East portcullis (X in [0.0, +2.8]) hinting at next quarter!
					B.AddBox(EMatSlot::CobbleFloor, 0.0f, 2.8f, O0 - 0.5f, O1 + 0.5f, BaseZ - 0.18f, BaseZ, true, false, true);
					B.AddBox(EMatSlot::DarkStone, 0.0f, 2.8f, O0 - 0.5f, O1 + 0.5f, CeilZ, TopZ, true);
					B.AddBox(EMatSlot::MossyStone, 0.0f, 2.8f, O0 - 0.8f, O0 - 0.02f, BaseZ, CeilZ, true);
					B.AddBox(EMatSlot::MossyStone, 0.0f, 2.8f, O1 + 0.02f, O1 + 0.8f, BaseZ, CeilZ, true);
					B.AddBox(EMatSlot::DarkStone, 2.6f, 3.2f, O0 - 0.8f, O1 + 0.8f, BaseZ, CeilZ, true);
				}
			}

			Cur = O1;
		}
		WallBox(Cur, W.A1, W.Z0, W.Z1);
	}

	// =========================================================================
	// 4. CORNER 12-SIDED BASTION TOWERS (4 on Floor 1 + Upper SW Watchtower on Floor 2!)
	// =========================================================================
	auto BuildBastionTower = [&](const FVector2D& Center, bool bWestSide, float BaseZ, bool bHasUpperDeck)
	{
		const float CeilZ = BaseZ + GrandCeilingZ;
		const float RoofTopZ = bHasUpperDeck ? (BaseZ + 5.82f) : (BaseZ + StoreyHeight);
		const float FloorBotZ = (BaseZ > 1.f) ? (BaseZ - 0.18f) : -0.6f;
		// Solid cylindrical floor & roof slab strictly outside X = +-60.0 (zero overlap with main floor or upper tower deck!).
		B.AddPrism(EMatSlot::CobbleFloor, Center.X, Center.Y, 5.98f, FloorBotZ, BaseZ, 12, true, true, false);
		B.AddPrism(EMatSlot::DarkStone, Center.X, Center.Y, 5.98f, CeilZ, RoofTopZ, 12, true, !bHasUpperDeck, true);
		// Connecting floor & ceiling threshold bridge spanning the 1.0 m doorway collar between tower drum and main curtain wall.
		const float BX0 = bWestSide ? -60.95f : MaxX;
		const float BX1 = bWestSide ? MinX : 60.95f;
		B.AddBox(EMatSlot::CobbleFloor, BX0, BX1, Center.Y - 2.3f, Center.Y + 2.3f, FloorBotZ, BaseZ, true, false, BaseZ > 1.f);
		B.AddBox(EMatSlot::DarkStone, BX0, BX1, Center.Y - 2.3f, Center.Y + 2.3f, CeilZ + 0.015f, RoofTopZ, true, bHasUpperDeck, false);

		// 12 wall segments around the drum: skip the segment facing the castle doorway, cut narrow barred arrow slits on 5 outer faces!
		constexpr int32 Sides = 12;
		const float EntryAngle = bWestSide ? 0.f : UE_PI;
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A0 = UE_TWO_PI * (float(i) - 0.5f) / Sides;
			const float A1 = UE_TWO_PI * (float(i) + 0.5f) / Sides;
			const float AMid = (A0 + A1) * 0.5f;
			const float Diff = FMath::Abs(FMath::FindDeltaAngleRadians(AMid, EntryAngle));
			if (Diff < 0.40f)
			{
				// Entry threshold header above the 4.15 m doorway arch!
				B.AddRingWallSeg(EMatSlot::MossyStone, Center.X, Center.Y, TowerRadiusIn, TowerRadiusOut, BaseZ + 4.15f, CeilZ, A0, A1, true);
				continue;
			}
			const bool bSlit = (i % 2 == 1) && (Diff > 0.85f);
			if (bSlit)
			{
				const float Gap = 0.08f;
				B.AddRingWallSeg(EMatSlot::MossyStone, Center.X, Center.Y, TowerRadiusIn, TowerRadiusOut, BaseZ, CeilZ, A0, AMid - Gap, true);
				B.AddRingWallSeg(EMatSlot::MossyStone, Center.X, Center.Y, TowerRadiusIn, TowerRadiusOut, BaseZ, CeilZ, AMid + Gap, A1, true);
				B.AddRingWallSeg(EMatSlot::MossyStone, Center.X, Center.Y, TowerRadiusIn, TowerRadiusOut, BaseZ, BaseZ + 1.95f, AMid - Gap, AMid + Gap, true);
				B.AddRingWallSeg(EMatSlot::MossyStone, Center.X, Center.Y, TowerRadiusIn, TowerRadiusOut, BaseZ + 3.95f, CeilZ, AMid - Gap, AMid + Gap, true);
				// Iron vertical bar in slit.
				const float MidR = (TowerRadiusIn + TowerRadiusOut) * 0.5f;
				const float IX = Center.X + FMath::Cos(AMid) * MidR;
				const float IY = Center.Y + FMath::Sin(AMid) * MidR;
				B.AddBoxRaw(EMatSlot::Iron, IX - 0.04f, IX + 0.04f, IY - 0.04f, IY + 0.04f, BaseZ + 1.95f, BaseZ + 3.95f, true);
			}
			else
			{
				B.AddRingWallSeg(EMatSlot::MossyStone, Center.X, Center.Y, TowerRadiusIn, TowerRadiusOut, BaseZ, CeilZ, A0, A1, true);
			}
		}

		// Overhead radial dark oak ceiling rafters!
		for (int32 r = 0; r < 6; ++r)
		{
			const float Ang = UE_PI * float(r) / 6.f;
			const float DX = FMath::Cos(Ang) * (TowerRadiusIn - 0.2f);
			const float DY = FMath::Sin(Ang) * (TowerRadiusIn - 0.2f);
			const int32 Steps = 4;
			for (int32 s = 0; s < Steps; ++s)
			{
				const float T0 = FMath::Lerp(-1.f, 1.f, float(s) / Steps);
				const float T1 = FMath::Lerp(-1.f, 1.f, float(s + 1) / Steps);
				const float P0X = Center.X + DX * T0, P0Y = Center.Y + DY * T0;
				const float P1X = Center.X + DX * T1, P1Y = Center.Y + DY * T1;
				B.AddBoxRaw(EMatSlot::DarkTimber, FMath::Min(P0X, P1X) - 0.16f, FMath::Max(P0X, P1X) + 0.16f,
					FMath::Min(P0Y, P1Y) - 0.16f, FMath::Max(P0Y, P1Y) + 0.16f, CeilZ - 0.34f, CeilZ - 0.02f, false);
			}
		}
		// Central hanging iron fire cage suspended from ceiling chain!
		B.AddBoxRaw(EMatSlot::Iron, Center.X - 0.05f, Center.X + 0.05f, Center.Y - 0.05f, Center.Y + 0.05f, BaseZ + 2.35f, CeilZ - 0.02f, false);
		B.AddPrism(EMatSlot::Iron, Center.X, Center.Y, 0.65f, BaseZ + 1.95f, BaseZ + 2.38f, 8, false, true, true);
		B.AddPrism(EMatSlot::EmberGlow, Center.X, Center.Y, 0.48f, BaseZ + 2.28f, BaseZ + 2.42f, 8, false, true, false);
		// Stone watch bench + heavy oak supply crates inside tower.
		const float BenchX = Center.X + (bWestSide ? -3.4f : 2.2f);
		B.AddBoxRaw(EMatSlot::TrimStone, BenchX, BenchX + 1.2f, Center.Y - 2.2f, Center.Y + 2.2f, BaseZ, BaseZ + 0.55f, true);
		const float CrateX = Center.X + (bWestSide ? -1.8f : 0.8f);
		B.AddBoxRaw(EMatSlot::DarkTimber, CrateX, CrateX + 1.1f, Center.Y + 2.6f, Center.Y + 3.7f, BaseZ, BaseZ + 1.05f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, CrateX + 0.15f, CrateX + 0.95f, Center.Y + 2.75f, Center.Y + 3.55f, BaseZ + 1.05f, BaseZ + 1.85f, true);
	};
	BuildBastionTower(SWBastionCenter(), true, FloorZ, true);
	BuildBastionTower(SWBastionCenter(), true, Floor2Z, false);
	BuildBastionTower(SEBastionCenter(), false, FloorZ, true);
	BuildBastionTower(SEBastionCenter(), false, Floor2Z, false);
	BuildBastionTower(NWBastionCenter(), true, FloorZ, true);
	BuildBastionTower(NWBastionCenter(), true, Floor2Z, false);
	BuildBastionTower(NEBastionCenter(), false, FloorZ, true);
	BuildBastionTower(NEBastionCenter(), false, Floor2Z, false);

	// =========================================================================
	// 5. STONE STAIRCASES & WALKABLE OVERLOOK BALCONIES
	// =========================================================================
	// Guardhouse Overlook Balcony (Q1: X in [-20.5, -15.7], Y in [-35.5, -31.3], Z = 2.8 m)
	// War Hall Overlook Balcony (Q2: X in [+1.5, +6.3], Y in [-35.5, -31.3], Z = 2.8 m)
	auto BuildBalcony = [&](float X0, float X1, float Y0, float Y1, float TopZ, bool bOpenEast)
	{
		B.AddBox(EMatSlot::CobbleFloor, X0, X1, Y0, Y1, TopZ - 0.38f, TopZ, true);
		// Heavy stone support columns underneath balcony corners.
		B.AddStoneColumn(X0 + 0.45f, Y1 - 0.45f, FloorZ, TopZ - 0.38f, 0.36f);
		B.AddStoneColumn(X1 - 0.45f, Y1 - 0.45f, FloorZ, TopZ - 0.38f, 0.36f);
		// North overlook stone parapet wall (1.05 m high) + far-side parapet wall.
		B.AddBox(EMatSlot::RailStone, X0, X1, Y1 - 0.34f, Y1, TopZ, TopZ + 1.05f, true);
		if (bOpenEast)
		{
			B.AddBox(EMatSlot::RailStone, X0, X0 + 0.34f, Y0, Y1 - 0.34f, TopZ, TopZ + 1.05f, true);
		}
		else
		{
			B.AddBox(EMatSlot::RailStone, X1 - 0.34f, X1, Y0, Y1 - 0.34f, TopZ, TopZ + 1.05f, true);
		}
	};
	BuildBalcony(-20.5f, -15.7f, -35.5f, -31.3f, 2.8f, true);
	BuildBalcony(1.5f, 6.3f, -35.5f, -31.3f, 2.8f, true);
	BuildBalcony(-32.5f, -27.7f, 40.5f, 44.7f, 2.8f, true);
	BuildBalcony(1.5f, 6.3f, 40.5f, 44.7f, 2.8f, true);

	// All stone stair flights (solid step blocks with MI_CastleSteps + optional MI_CastleRailStone balustrades).
	for (const FStairFlight& St : Stairs())
	{
		const FVector2D Delta = St.EndXY - St.StartXY;
		const float Len = Delta.Size();
		if (Len < 0.1f || St.Steps <= 0)
		{
			continue;
		}
		const bool bAlongX = FMath::Abs(Delta.X) >= FMath::Abs(Delta.Y);
		for (int32 i = 0; i < St.Steps; ++i)
		{
			const float T0 = float(i) / float(St.Steps);
			const float T1 = float(i + 1) / float(St.Steps);
			const float StepTop = FMath::Lerp(St.StartZ, St.EndZ, T1);
			const float StepBot = FMath::Max(St.StartZ - 0.05f, StepTop - 0.55f);
			const FVector2D P0 = FMath::Lerp(St.StartXY, St.EndXY, T0);
			const FVector2D P1 = FMath::Lerp(St.StartXY, St.EndXY, T1);
			if (bAlongX)
			{
				const float SX0 = FMath::Min(P0.X, P1.X);
				const float SX1 = FMath::Max(P0.X, P1.X);
				B.AddBoxRaw(EMatSlot::StepsStone, SX0, SX1, St.StartXY.Y - St.HalfWidth, St.StartXY.Y + St.HalfWidth, StepBot, StepTop, true);
				if (St.bHandrails)
				{
					// Outer stone handrail parapet rising cleanly beside each step (0.18 m thick so parallel switchback flights never overlap).
					const float RailY0 = St.StartXY.Y + St.HalfWidth;
					B.AddBoxRaw(EMatSlot::RailStone, SX0, SX1, RailY0, RailY0 + 0.18f, StepBot, StepTop + 0.92f, true);
				}
			}
			else
			{
				const float SY0 = FMath::Min(P0.Y, P1.Y);
				const float SY1 = FMath::Max(P0.Y, P1.Y);
				B.AddBoxRaw(EMatSlot::StepsStone, St.StartXY.X - St.HalfWidth, St.StartXY.X + St.HalfWidth, SY0, SY1, StepBot, StepTop, true);
			}
		}
	}

	// =========================================================================
	// 6. GRAND GOTHIC GALLERY (117 m East-West Spine: Arches, Ribs, Banners, Braziers)
	// =========================================================================
	for (int32 X = -50; X <= 50; X += 10)
	{
		const float FX = float(X);
		// Massive paired wall buttress piers along North (Y=-1.5) and South (Y=-14.5) Spine walls.
		// Check clearance from portals (North: -45,-15,+15,+45; South: -44,-18,-5.5,+5.5,+18,+44). All multiples of 10 are 100% clear!
		B.AddBoxRaw(EMatSlot::AshlarStone, FX - 0.55f, FX + 0.55f, -2.55f, -1.52f, FloorZ, GrandCeilingZ, true);
		B.AddBoxRaw(EMatSlot::AshlarStone, FX - 0.55f, FX + 0.55f, -14.48f, -13.45f, FloorZ, GrandCeilingZ, true);
		// Sweeping overhead transverse Gothic vault arch spanning across the 11 m clear Spine width!
		B.AddPointedArchSpandrel(EMatSlot::TrimStone, false, FX - 0.42f, FX + 0.42f, -13.45f, -2.55f, 3.85f, 5.25f, GrandCeilingZ - 0.02f, false, 12);
		// Hanging crimson & royal-blue Wolfenstein banners on alternating buttress piers!
		const EMatSlot BMat = ((X / 10) % 2 == 0) ? EMatSlot::BannerRed : EMatSlot::BannerBlue;
		B.AddBanner(BMat, FX, -2.55f, 4.35f, 1.05f, 2.55f, FVector2D(0.f, -1.f));
		B.AddBanner(BMat, FX, -13.45f, 4.35f, 1.05f, 2.55f, FVector2D(0.f, 1.f));
	}
	// Longitudinal dark oak ceiling beams running along the Grand Spine vault!
	B.AddBox(EMatSlot::DarkTimber, InMinX, InMaxX, -5.6f, -5.2f, GrandCeilingZ - 0.32f, GrandCeilingZ - 0.02f, false);
	B.AddBox(EMatSlot::DarkTimber, InMinX, InMaxX, -10.8f, -10.4f, GrandCeilingZ - 0.32f, GrandCeilingZ - 0.02f, false);

	// =========================================================================
	// 7. QUARTER 1 ROOM DETAILS (RTCW Escape Dungeon, Crypt, Warden, Cellar, Guardhouse)
	// =========================================================================

	// --- 7A. Q1 Dungeon Cell Block (Spawn Area: X in [-58.5, -32.5], Y in [-58.5, -36.5]) ---
	// 4 South Prison Cells along Y in [-58.5, -51.0] (divided by mossy stone cell walls):
	const float CellDivX[5] = { -58.5f, -52.0f, -45.5f, -39.0f, -32.5f };
	for (int32 i = 1; i < 4; ++i)
	{
		B.AddBox(EMatSlot::MossyStone, CellDivX[i] - 0.35f, CellDivX[i] + 0.35f, InMinY, -51.0f, FloorZ, VaultCeilingZ, true);
	}
	for (int32 c = 0; c < 4; ++c)
	{
		const float CX0 = CellDivX[c] + (c == 0 ? 0.0f : 0.35f);
		const float CX1 = CellDivX[c + 1] - (c == 3 ? 0.0f : 0.35f);
		const float MidX = (CX0 + CX1) * 0.5f;
		// Stone flanking piers at cell front Y = -51.0 (leaving 2.6 m iron-barred opening).
		B.AddBox(EMatSlot::DarkStone, CX0, MidX - 1.3f, -51.6f, -51.0f, FloorZ, VaultCeilingZ, true);
		B.AddBox(EMatSlot::DarkStone, MidX + 1.3f, CX1, -51.6f, -51.0f, FloorZ, VaultCeilingZ, true);
		B.AddBox(EMatSlot::DarkStone, MidX - 1.3f, MidX + 1.3f, -51.6f, -51.0f, 3.1f, VaultCeilingZ, true);
		// Cells 1 & 2 (center cells near spawn!) have OPEN iron gates so you can walk inside; 0 & 3 are LOCKED!
		const bool bOpenCell = (c == 1 || c == 2);
		if (bOpenCell)
		{
			// Left half fixed bars, right half open doorway with iron gate swung inward into the cell!
			for (int32 k = 0; k < 4; ++k)
			{
				const float BX = FMath::Lerp(MidX - 1.15f, MidX - 0.25f, float(k) / 3.f);
				B.AddBoxRaw(EMatSlot::Iron, BX - 0.035f, BX + 0.035f, -51.34f, -51.26f, FloorZ, 3.1f, true);
			}
			B.AddBoxRaw(EMatSlot::Iron, MidX - 1.3f, MidX - 0.18f, -51.36f, -51.24f, 1.45f, 1.55f, true);
			// Swung-open iron cell gate tucked neatly along the right pier inside the cell.
			for (int32 k = 0; k < 4; ++k)
			{
				const float BY = -51.6f - float(k) * 0.34f;
				B.AddBoxRaw(EMatSlot::Iron, MidX + 1.12f, MidX + 1.20f, BY - 0.035f, BY + 0.035f, FloorZ, 2.95f, true);
			}
			B.AddBoxRaw(EMatSlot::Iron, MidX + 1.10f, MidX + 1.22f, -52.8f, -51.55f, 1.45f, 1.55f, false);
		}
		else
		{
			for (int32 k = 0; k < 8; ++k)
			{
				const float BX = FMath::Lerp(MidX - 1.15f, MidX + 1.15f, float(k) / 7.f);
				B.AddBoxRaw(EMatSlot::Iron, BX - 0.035f, BX + 0.035f, -51.34f, -51.26f, FloorZ, 3.1f, true);
			}
			B.AddBoxRaw(EMatSlot::Iron, MidX - 1.3f, MidX + 1.3f, -51.36f, -51.24f, 1.10f, 1.20f, true);
			B.AddBoxRaw(EMatSlot::Iron, MidX - 1.3f, MidX + 1.3f, -51.36f, -51.24f, 2.25f, 2.35f, true);
		}
		// Stone prisoner cot/slab inside every cell!
		B.AddBoxRaw(EMatSlot::TrimStone, CX0 + 0.35f, CX0 + 2.35f, -57.8f, -56.6f, FloorZ, 0.56f, true);
	}
	// North Dungeon Alcove Bays along Y in [-43.0, -36.5] (west & east of the X=-45 Crypt doorway!).
	// West Holding Cell (X in [-58.5, -48.5]): stone front piers at Y=-43.0 + open iron archway!
	B.AddBox(EMatSlot::DarkStone, -58.5f, -55.2f, -43.0f, -42.4f, FloorZ, VaultCeilingZ, true);
	B.AddBox(EMatSlot::DarkStone, -51.2f, -48.5f, -43.0f, -42.4f, FloorZ, VaultCeilingZ, true);
	B.AddBox(EMatSlot::DarkStone, -55.2f, -51.2f, -43.0f, -42.4f, 3.2f, VaultCeilingZ, true);
	B.AddBox(EMatSlot::MossyStone, -49.1f, -48.5f, -42.4f, -36.5f, FloorZ, VaultCeilingZ, true);
	B.AddBoxRaw(EMatSlot::TrimStone, -57.8f, -55.5f, -38.6f, -37.2f, FloorZ, 0.56f, true);
	// East Warden's Duty Alcove (X in [-41.5, -32.5]): open guard alcove with heavy oak warden table & bench!
	B.AddBox(EMatSlot::DarkStone, -41.5f, -38.5f, -43.0f, -42.4f, FloorZ, VaultCeilingZ, true);
	B.AddBox(EMatSlot::DarkStone, -34.8f, -32.5f, -43.0f, -42.4f, FloorZ, VaultCeilingZ, true);
	B.AddBox(EMatSlot::DarkStone, -38.5f, -34.8f, -43.0f, -42.4f, 3.2f, VaultCeilingZ, true);
	B.AddBox(EMatSlot::MossyStone, -41.5f, -40.9f, -42.4f, -36.5f, FloorZ, VaultCeilingZ, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -38.2f, -35.0f, -39.2f, -37.8f, 0.78f, 0.92f, true); // warden desk top
	B.AddBoxRaw(EMatSlot::DarkTimber, -38.0f, -37.7f, -39.1f, -37.9f, FloorZ, 0.78f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -35.5f, -35.2f, -39.1f, -37.9f, FloorZ, 0.78f, true);
	// Overhead dungeon vault ribs along the main cell corridor (Y in [-51, -43])!
	for (float RX : { -54.5f, -48.0f, -41.5f, -35.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, RX - 0.32f, RX + 0.32f, -51.0f, -43.0f, VaultCeilingZ - 0.42f, VaultCeilingZ - 0.01f, false);
	}
	// Recessed iron floor drainage grates down the center of the dungeon corridor.
	for (float GX : { -50.0f, -44.5f, -39.0f })
	{
		B.AddBoxRaw(EMatSlot::Iron, GX - 0.65f, GX + 0.65f, -47.55f, -46.45f, FloorZ + 0.005f, FloorZ + 0.04f, false);
	}

	// --- 7B. Q1 Garrison Guardroom (X in [-31.5, -16.5], Y in [-58.5, -36.5]) ---
	// Central octagonal stone fire curb around the brazier at (-24, -47.5).
	B.AddPrism(EMatSlot::DarkStone, -24.0f, -47.5f, 1.85f, FloorZ, 0.32f, 8, true);
	// Two heavy dark oak garrison guard tables on the south side.
	auto AddOakTable = [&](float CX, float CY, float LenX, float WidY)
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, CX - LenX * 0.5f, CX + LenX * 0.5f, CY - WidY * 0.5f, CY + WidY * 0.5f, 0.80f, 0.96f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, CX - LenX * 0.42f, CX - LenX * 0.34f, CY - WidY * 0.42f, CY + WidY * 0.42f, FloorZ, 0.80f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, CX + LenX * 0.34f, CX + LenX * 0.42f, CY - WidY * 0.42f, CY + WidY * 0.42f, FloorZ, 0.80f, true);
	};
	AddOakTable(-28.0f, -53.5f, 3.2f, 1.3f);
	AddOakTable(-20.0f, -53.5f, 3.2f, 1.3f);
	// Heavy timber weapon rack & supply crates in NW corner of the Guardroom!
	B.AddBoxRaw(EMatSlot::DarkTimber, -31.1f, -27.8f, -38.6f, -37.2f, FloorZ, 0.95f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -30.8f, -29.6f, -40.2f, -39.0f, FloorZ, 1.10f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -29.4f, -28.2f, -40.1f, -38.9f, FloorZ, 0.92f, true);
	// Vault ribs across Garrison Guardroom.
	for (float RY : { -53.5f, -47.5f, -41.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, -31.48f, -16.52f, RY - 0.32f, RY + 0.32f, VaultCeilingZ - 0.40f, VaultCeilingZ - 0.01f, false);
	}

	// --- 7C. Q1 Vaulted Cellar & Storage Alcove (X in [-15.5, -0.5], Y in [-58.5, -36.5]) ---
	// Stacked timber crates & wine cellar barrels along the west & north corners (clear of doorways at X=-8, X=-16, X=0).
	auto AddCrateStack = [&](float X, float Y)
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, X, X + 1.25f, Y, Y + 1.25f, FloorZ, 1.15f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, X + 1.35f, X + 2.45f, Y + 0.1f, Y + 1.2f, FloorZ, 0.95f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, X + 0.35f, X + 1.35f, Y + 0.15f, Y + 1.15f, 1.15f, 2.05f, true);
	};
	AddCrateStack(-14.6f, -40.2f);
	AddCrateStack(-14.6f, -56.5f);
	AddCrateStack(-4.2f, -40.0f);
	// Carved stone cellar hearth plinth behind the cellar brazier (-8, -54.5).
	B.AddBoxRaw(EMatSlot::TrimStone, -10.4f, -5.6f, -58.2f, -56.4f, FloorZ, 0.85f, true);
	B.AddStoneColumn(-11.2f, -52.5f, FloorZ, VaultCeilingZ, 0.42f);
	B.AddStoneColumn(-4.8f, -52.5f, FloorZ, VaultCeilingZ, 0.42f);

	// --- 7D. Q1 Lower Granary Vault (X in [-58.5, -30.5], Y in [-35.5, -15.5], floor at -0.6 m) ---
	const float GranaryCeil = VaultCeilingZ + 0.55f;
	// 6 heavy oak castle supply tables & stacked provision crates in two orderly rows!
	for (float SX : { -51.5f, -44.0f, -36.5f })
	{
		for (float SY : { -21.5f, -29.5f })
		{
			// Heavy oak storage table + iron-banded provision crate & oak barrel on top.
			B.AddBoxRaw(EMatSlot::DarkTimber, SX - 1.45f, SX + 1.45f, SY - 0.78f, SY + 0.78f, SunkenFloorZ + 0.78f, SunkenFloorZ + 0.94f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, SX - 1.25f, SX - 1.10f, SY - 0.68f, SY + 0.68f, SunkenFloorZ, SunkenFloorZ + 0.78f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, SX + 1.10f, SX + 1.25f, SY - 0.68f, SY + 0.68f, SunkenFloorZ, SunkenFloorZ + 0.78f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, SX - 1.05f, SX - 0.15f, SY - 0.45f, SY + 0.45f, SunkenFloorZ + 0.94f, SunkenFloorZ + 1.62f, true);
			B.AddPrism(EMatSlot::DarkTimber, SX + 0.65f, SY, 0.42f, SunkenFloorZ + 0.94f, SunkenFloorZ + 1.82f, 10, true);
		}
	}
	// 8 tall grooved columns framing the Lower Granary aisles + transverse ceiling vault ribs!
	for (float CX : { -54.5f, -47.8f, -40.2f, -33.5f })
	{
		B.AddStoneColumn(CX, -25.5f + 5.8f, SunkenFloorZ, GranaryCeil, 0.48f);
		B.AddStoneColumn(CX, -25.5f - 5.8f, SunkenFloorZ, GranaryCeil, 0.48f);
		B.AddBoxRaw(EMatSlot::DarkStone, CX - 0.38f, CX + 0.38f, -35.48f, -15.52f, GranaryCeil - 0.45f, GranaryCeil - 0.01f, false);
	}

	// --- 7E. Q1 Watchman's Guardhouse & Hearth (X in [-29.5, -0.5], Y in [-35.5, -15.5]) ---
	// Blazing Red Field-Stone Fireplace Hearth along West solid wall (X in [-29.5, -27.4], Y in [-21.5, -16.9]):
	{
		B.AddBox(EMatSlot::BrickHearth, -29.48f, -27.55f, -21.5f, -20.5f, FloorZ, 2.45f, true);  // south jamb
		B.AddBox(EMatSlot::BrickHearth, -29.48f, -27.55f, -17.9f, -16.9f, FloorZ, 2.45f, true);  // north jamb
		B.AddBox(EMatSlot::BrickHearth, -29.48f, -27.55f, -21.5f, -16.9f, 2.45f, GrandCeilingZ, true); // tall chimney breast
		B.AddBox(EMatSlot::TrimStone, -29.48f, -27.30f, -21.7f, -16.7f, 2.35f, 2.65f, false);    // carved stone mantel shelf
		B.AddBox(EMatSlot::DarkStone, -29.48f, -27.10f, -21.53f, -16.87f, FloorZ, 0.24f, true);    // hearth curb
		B.AddBoxRaw(EMatSlot::EmberGlow, -29.10f, -27.95f, -20.3f, -18.1f, 0.24f, 0.42f, false); // glowing coals
		B.AddBoxRaw(EMatSlot::DarkTimber, -28.80f, -28.20f, -20.1f, -18.3f, 0.42f, 0.66f, false); // burning logs
	}
	// Long oak garrison mess tables & stone pillars.
	AddOakTable(-18.5f, -24.5f, 5.2f, 1.6f);
	AddOakTable(-8.5f, -24.5f, 5.2f, 1.6f);
	B.AddBoxRaw(EMatSlot::DarkTimber, -20.8f, -16.2f, -26.2f, -25.6f, FloorZ, 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -20.8f, -16.2f, -23.4f, -22.8f, FloorZ, 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -10.8f, -6.2f, -26.2f, -25.6f, FloorZ, 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -10.8f, -6.2f, -23.4f, -22.8f, FloorZ, 0.50f, true);
	// Heavy dark timber ceiling beams across the Guardhouse.
	for (float BX : { -24.0f, -16.0f, -8.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, BX - 0.24f, BX + 0.24f, -35.48f, -15.52f, GrandCeilingZ - 0.42f, GrandCeilingZ - 0.02f, false);
	}
	B.AddBanner(EMatSlot::BannerRed, -0.52f, -17.5f, 4.35f, 1.1f, 2.5f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, -0.52f, -33.5f, 4.35f, 1.1f, 2.5f, FVector2D(-1.f, 0.f));

	// =========================================================================
	// 8. QUARTER 2 ROOM DETAILS (Great War Hall, Sunken Cistern, Shadow Chapel, Archive, Armory)
	// =========================================================================

	// --- 8A. Q2 Great War Hall & Banquet Chamber (X in [+0.5, +29.5], Y in [-35.5, -15.5]) ---
	// Colossal Red Field-Stone Banquet Hearth along the North solid wall (X in [22.2, 27.8], Y in [-17.4, -15.52]):
	{
		B.AddBox(EMatSlot::BrickHearth, 22.2f, 23.3f, -17.4f, -15.52f, FloorZ, 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, 26.7f, 27.8f, -17.4f, -15.52f, FloorZ, 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, 22.2f, 27.8f, -17.4f, -15.52f, 2.75f, GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, 22.0f, 28.0f, -17.65f, -15.52f, 2.65f, 2.98f, false);
		B.AddBox(EMatSlot::DarkStone, 22.17f, 27.83f, -17.8f, -15.52f, FloorZ, 0.25f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, 23.4f, 26.6f, -17.0f, -15.9f, 0.25f, 0.44f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, 23.6f, 26.4f, -16.8f, -16.1f, 0.44f, 0.70f, false);
	}
	// Monumental 14 m Medieval Oak Banquet Table + Flanking Benches!
	AddOakTable(15.0f, -25.5f, 11.5f, 2.1f);
	B.AddBoxRaw(EMatSlot::DarkTimber, 9.6f, 20.4f, -27.4f, -26.8f, FloorZ, 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 9.6f, 20.4f, -24.2f, -23.6f, FloorZ, 0.50f, true);
	// Four grand stone columns framing the War Hall + overhead dark oak roof trusses + banners!
	for (float WX : { 7.5f, 22.5f })
	{
		B.AddStoneColumn(WX, -20.2f, FloorZ, GrandCeilingZ, 0.54f);
		B.AddStoneColumn(WX, -30.0f, FloorZ, GrandCeilingZ, 0.54f);
	}
	for (float BX : { 7.5f, 15.0f, 22.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, BX - 0.28f, BX + 0.28f, -35.48f, -15.52f, GrandCeilingZ - 0.46f, GrandCeilingZ - 0.02f, false);
	}
	B.AddBanner(EMatSlot::BannerRed, 0.52f, -17.5f, 4.45f, 1.1f, 2.6f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, 0.52f, -33.5f, 4.45f, 1.1f, 2.6f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, 29.48f, -21.5f, 4.45f, 1.1f, 2.6f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, 29.48f, -29.5f, 4.45f, 1.1f, 2.6f, FVector2D(-1.f, 0.f));

	// --- 8B. Q2 Sunken Cistern & Flooded Aqueduct Vault (X in [+0.5, +29.5], Y in [-58.5, -36.5]) ---
	// 4 massive mossy aqueduct piers rising out of the dark reflective water, linked overhead by Gothic aqueduct arches!
	for (float PX : { 9.0f, 21.0f })
	{
		for (float PY : { -43.0f, -52.0f })
		{
			B.AddBox(EMatSlot::MossyStone, PX - 0.95f, PX + 0.95f, PY - 0.95f, PY + 0.95f, CisternBedZ, FloorZ, true);
			B.AddBox(EMatSlot::TrimStone, PX - 1.05f, PX + 1.05f, PY - 1.05f, PY + 1.05f, FloorZ, FloorZ + 0.25f, true);
		}
	}
	// Towering corner aqueduct pillars on the perimeter walkways holding soaring overhead arches above the water!
	for (float PX : { 4.2f, 25.8f })
	{
		for (float PY : { -40.2f, -54.8f })
		{
			B.AddStoneColumn(PX, PY, FloorZ, GrandCeilingZ, 0.58f);
		}
	}
	B.AddPointedArchSpandrel(EMatSlot::MossyStone, true, -40.6f, -39.8f, 4.8f, 25.2f, 3.65f, 5.25f, GrandCeilingZ - 0.02f, false, 14);
	B.AddPointedArchSpandrel(EMatSlot::MossyStone, true, -55.2f, -54.4f, 4.8f, 25.2f, 3.65f, 5.25f, GrandCeilingZ - 0.02f, false, 14);
	B.AddPointedArchSpandrel(EMatSlot::MossyStone, false, 12.6f, 13.3f, -54.0f, -41.0f, 3.85f, 5.25f, GrandCeilingZ - 0.02f, false, 10);
	B.AddPointedArchSpandrel(EMatSlot::MossyStone, false, 16.7f, 17.4f, -54.0f, -41.0f, 3.85f, 5.25f, GrandCeilingZ - 0.02f, false, 10);

	// --- 8C. Q2 Royal Council Chamber (X in [+30.5, +58.5], Y in [-35.5, -15.5]) ---
	// Raised Stone Council Dais (X in [53.0, 58.48], Y in [-32.0, -19.0], Z = +0.6 m) + Lord's High Council Table & Chairs!
	B.AddBox(EMatSlot::TrimStone, 53.0f, InMaxX - 0.02f, -32.0f, -19.0f, FloorZ, CouncilDaisZ, true, false, true);
	// Grand carved oak High Table on the raised council dais
	B.AddBoxRaw(EMatSlot::DarkTimber, 55.2f, 56.8f, -29.0f, -22.0f, CouncilDaisZ + 0.80f, CouncilDaisZ + 0.98f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 55.4f, 56.6f, -28.6f, -28.2f, CouncilDaisZ, CouncilDaisZ + 0.80f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 55.4f, 56.6f, -22.8f, -22.4f, CouncilDaisZ, CouncilDaisZ + 0.80f, true);
	// Carved high-back Lord's Chair behind the council table
	B.AddBoxRaw(EMatSlot::DarkTimber, 57.1f, 58.0f, -26.2f, -24.8f, CouncilDaisZ, CouncilDaisZ + 0.55f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 57.7f, 58.0f, -26.2f, -24.8f, CouncilDaisZ + 0.55f, CouncilDaisZ + 1.95f, true);
	B.AddBoxRaw(EMatSlot::Gold, 57.65f, 58.05f, -26.25f, -24.75f, CouncilDaisZ + 1.95f, CouncilDaisZ + 2.12f, false);
	// Two soaring colonnaded aisles (8 tall octagonal stone columns + Gothic longitudinal arcade arches!).
	for (float CX : { 35.5f, 41.5f, 47.5f, 52.5f })
	{
		B.AddStoneColumn(CX, -19.2f, FloorZ, GrandCeilingZ, 0.50f);
		B.AddStoneColumn(CX, -31.8f, FloorZ, GrandCeilingZ, 0.50f);
		B.AddPointedArchSpandrel(EMatSlot::TrimStone, false, CX - 0.35f, CX + 0.35f, -31.2f, -19.8f, 3.85f, 5.25f, GrandCeilingZ - 0.02f, false, 10);
	}
	// Carved medieval stone hearth plinth beneath the central council chamber brazier at (42.0, -25.5).
	B.AddPrism(EMatSlot::DarkStone, 42.0f, -25.5f, 1.95f, FloorZ, 0.24f, 8, true);
	// Long medieval oak council tables & benches along both side aisles.
	AddOakTable(42.0f, -17.2f, 9.0f, 1.35f);
	AddOakTable(42.0f, -33.8f, 9.0f, 1.35f);
	// Crimson & cobalt royal castle banners flanking the Triple Gothic Lancet Window!
	B.AddBanner(EMatSlot::BannerRed, InMaxX - 0.04f, -20.5f, 4.85f, 1.15f, 2.75f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, InMaxX - 0.04f, -30.5f, 4.85f, 1.15f, 2.75f, FVector2D(-1.f, 0.f));

	// --- 8D. Q2 Library Archive (X in [+30.5, +45.5], Y in [-58.5, -36.5]) ---
	// 6 tall dark oak medieval bookcase bays creating ancient castle library aisles!
	auto AddBookcase = [&](float X0, float X1, float Y0, float Y1)
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, X0, X1, Y0, Y1, FloorZ, 3.35f, true);
		// Book-row shelves proudly recessed/colored on east & west or north & south faces (no coplanar overlap!).
		for (float SZ : { 0.65f, 1.45f, 2.25f, 2.95f })
		{
			B.AddBoxRaw(EMatSlot::BrickHearth, X0 - 0.04f, X1 + 0.04f, Y0 + 0.14f, Y1 - 0.14f, SZ, SZ + 0.32f, false);
		}
	};
	AddBookcase(33.2f, 34.2f, -43.5f, -38.8f);
	AddBookcase(41.8f, 42.8f, -43.5f, -38.8f);
	AddBookcase(33.2f, 34.2f, -56.2f, -51.5f);
	AddBookcase(41.8f, 42.8f, -56.2f, -51.5f);
	AddBookcase(30.6f, 31.4f, -56.0f, -50.8f);
	AddBookcase(44.6f, 45.4f, -56.0f, -50.8f);
	// Scholar study tables in the shadowed bays.
	AddOakTable(38.0f, -54.0f, 3.0f, 1.3f);
	AddOakTable(38.0f, -41.0f, 3.0f, 1.3f);

	// --- 8E. Q2 East Armory & Gatehouse Guardpost (X in [+46.5, +58.5], Y in [-58.5, -36.5]) ---
	// Iron-barred armory cage in South-West corner of Armory + dark oak weapon racks & chests!
	for (int32 k = 0; k < 6; ++k)
	{
		const float BX = FMath::Lerp(46.8f, 50.4f, float(k) / 5.f);
		B.AddBoxRaw(EMatSlot::Iron, BX - 0.04f, BX + 0.04f, -54.05f, -53.97f, FloorZ, 3.4f, true);
	}
	for (int32 k = 0; k < 6; ++k)
	{
		const float BY = FMath::Lerp(-58.2f, -54.0f, float(k) / 5.f);
		B.AddBoxRaw(EMatSlot::Iron, 50.36f, 50.44f, BY - 0.04f, BY + 0.04f, FloorZ, 3.4f, true);
	}
	B.AddBoxRaw(EMatSlot::Iron, 46.7f, 50.5f, -58.3f, -53.9f, 3.4f, 3.52f, false);
	AddCrateStack(54.8f, -56.8f);
	AddCrateStack(47.5f, -40.2f);
	AddOakTable(55.0f, -42.5f, 2.8f, 1.2f);

	// =========================================================================
	// 8.5. QUARTER 3 ROOM DETAILS (Alchemy Lab, Knight's Rotunda, Open-Sky Midnight Cloister,
	//      Executioner's Gauntlet, Catacomb Ossuary & Sovereign's Throne Hall = +3,600 m^2!)
	// =========================================================================

	// Raised wrought-iron portcullis bottom teeth hanging overhead under ALL SEVEN lifted inter-quarter portals!
	for (float PX : { -45.0f, -15.0f, 15.0f, 45.0f })
	{
		B.AddBoxRaw(EMatSlot::Iron, PX - 2.35f, PX + 2.35f, -0.62f, -0.48f, 3.65f, 3.82f, false);
		for (int32 k = 0; k < 9; ++k)
		{
			const float BX = FMath::Lerp(PX - 2.1f, PX + 2.1f, float(k) / 8.f);
			B.AddBoxRaw(EMatSlot::Iron, BX - 0.05f, BX + 0.05f, -0.60f, -0.50f, 3.35f, 4.45f, false);
		}
	}
	for (float PY : { 10.0f, 30.0f, 49.5f })
	{
		B.AddBoxRaw(EMatSlot::Iron, -0.62f, -0.48f, PY - 2.35f, PY + 2.35f, 3.65f, 3.82f, false);
		for (int32 k = 0; k < 9; ++k)
		{
			const float BY = FMath::Lerp(PY - 2.1f, PY + 2.1f, float(k) / 8.f);
			B.AddBoxRaw(EMatSlot::Iron, -0.60f, -0.50f, BY - 0.05f, BY + 0.05f, 3.35f, 4.45f, false);
		}
	}

	// --- 8.5A. Q3 Master Carpenter's Workshop (X in [-58.5, -30.5], Y in [0.0, 19.5]) ---
	// Central octagonal stone hearth curb around the workshop brazier at (-44.5, 10.0).
	B.AddPrism(EMatSlot::DarkStone, -44.5f, 10.0f, 2.10f, FloorZ, 0.32f, 8, true);
	// 4 heavy oak carpenter & armorer workbenches topped with stacked timber beams & iron tool chests!
	auto AddWorkshopBench = [&](float CX, float CY)
	{
		AddOakTable(CX, CY, 4.2f, 1.35f);
		B.AddBoxRaw(EMatSlot::DarkTimber, CX - 1.55f, CX + 0.25f, CY - 0.42f, CY + 0.15f, 0.96f, 1.24f, false);
		B.AddBoxRaw(EMatSlot::Iron, CX + 0.55f, CX + 1.45f, CY - 0.35f, CY + 0.35f, 0.96f, 1.48f, false);
	};
	AddWorkshopBench(-51.0f, 4.2f);
	AddWorkshopBench(-37.5f, 4.2f);
	AddWorkshopBench(-51.0f, 15.8f);
	AddWorkshopBench(-37.5f, 15.8f);
	// Overhead heavy stone vault ribs across the Workshop!
	const float WorkCeil = VaultCeilingZ + 0.35f;
	for (float AX : { -53.0f, -44.5f, -36.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, AX - 0.34f, AX + 0.34f, 0.02f, 19.48f, WorkCeil - 0.42f, WorkCeil - 0.01f, false);
	}

	// --- 8.5B. Q3 Knight's Rotunda & Hall of Banners (X in [-29.5, -1.5], Y in [0.0, 19.5]) ---
	// 8 monumental octagonal stone columns in a grand Rotunda ring (radius 6.8 m around (-15.5, 10.0))!
	for (int32 i = 0; i < 8; ++i)
	{
		const float Ang = UE_TWO_PI * (float(i) + 0.5f) / 8.f;
		const float CX = -15.5f + FMath::Cos(Ang) * 6.8f;
		const float CY = 10.0f + FMath::Sin(Ang) * 6.8f;
		B.AddStoneColumn(CX, CY, FloorZ, GrandCeilingZ, 0.56f, true);
		const FVector2D Inward(-FMath::Cos(Ang), -FMath::Sin(Ang));
		const EMatSlot BM = (i % 2 == 0) ? EMatSlot::BannerRed : EMatSlot::BannerBlue;
		B.AddBanner(BM, CX + Inward.X * 0.58f, CY + Inward.Y * 0.58f, 4.45f, 0.95f, 2.55f, Inward);
	}
	// Stepped octagonal ceremonial dais beneath the huge central Rotunda iron brazier!
	B.AddPrism(EMatSlot::DarkStone, -15.5f, 10.0f, 3.2f, FloorZ, 0.24f, 8, true);
	B.AddPrism(EMatSlot::TrimStone, -15.5f, 10.0f, 2.2f, 0.24f, 0.46f, 8, true);
	// Overhead timber beams framing the Rotunda vault.
	for (float RX : { -23.0f, -15.5f, -8.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, RX - 0.26f, RX + 0.26f, 0.02f, 19.48f, GrandCeilingZ - 0.44f, GrandCeilingZ - 0.02f, false);
	}

	// --- 8.5C. Q3 Haunted Midnight Cloister & Open-Sky Courtyard (X in [-58.5, -24.5], Y in [20.5, 39.5]) ---
	// Open-to-the-midnight-sky lightwell: X in [-50.5, -32.5], Y in [25.0, 35.0] (18 x 10 m)!
	// Frame all 4 sides with Gothic stone cloister columns + pointed arches + overhead rooftop battlements!
	const float ClX[5] = { -50.5f, -46.0f, -41.5f, -37.0f, -32.5f };
	for (int32 i = 0; i < 5; ++i)
	{
		B.AddStoneColumn(ClX[i], 25.0f, FloorZ, GrandCeilingZ, 0.48f);
		B.AddStoneColumn(ClX[i], 35.0f, FloorZ, GrandCeilingZ, 0.48f);
		if (i < 4)
		{
			B.AddPointedArchSpandrel(EMatSlot::MossyStone, true, 24.70f, 25.30f, ClX[i] + 0.22f, ClX[i + 1] - 0.22f, 3.35f, 4.95f, GrandCeilingZ - 0.02f, true, 8);
			B.AddPointedArchSpandrel(EMatSlot::MossyStone, true, 34.70f, 35.30f, ClX[i] + 0.22f, ClX[i + 1] - 0.22f, 3.35f, 4.95f, GrandCeilingZ - 0.02f, true, 8);
			// Low stone cloister parapet curbs on outer bays (leaving the two middle bays wide open into the courtyard!).
			if (i == 0 || i == 3)
			{
				B.AddBoxRaw(EMatSlot::RailStone, ClX[i] + 0.34f, ClX[i + 1] - 0.34f, 24.78f, 25.22f, FloorZ, 0.92f, true);
				B.AddBoxRaw(EMatSlot::RailStone, ClX[i] + 0.34f, ClX[i + 1] - 0.34f, 34.78f, 35.22f, FloorZ, 0.92f, true);
			}
		}
	}
	// West & East cloister arcade columns & Gothic arches (at X = -50.5 and X = -32.5, midpoint Y = 30.0).
	B.AddStoneColumn(-50.5f, 30.0f, FloorZ, GrandCeilingZ, 0.48f);
	B.AddStoneColumn(-32.5f, 30.0f, FloorZ, GrandCeilingZ, 0.48f);
	for (float CY0 : { 25.22f, 30.22f })
	{
		B.AddPointedArchSpandrel(EMatSlot::MossyStone, false, -50.80f, -50.20f, CY0, CY0 + 4.56f, 3.35f, 4.95f, GrandCeilingZ - 0.02f, true, 8);
		B.AddPointedArchSpandrel(EMatSlot::MossyStone, false, -32.80f, -32.20f, CY0, CY0 + 4.56f, 3.35f, 4.95f, GrandCeilingZ - 0.02f, true, 8);
	}
	// Central weathered octagonal courtyard well / fire-cauldron monument at (-41.5, 30.0)!
	// (Upper 2-storey Cloister Skywalk & rooftop parapet sit cleanly above at Z = 6.0..13.15 m in Section 8.96C!)
	B.AddPrism(EMatSlot::MossyStone, -41.5f, 30.0f, 2.35f, FloorZ, 0.45f, 8, true);
	B.AddPrism(EMatSlot::TrimStone, -41.5f, 30.0f, 1.55f, 0.45f, 0.92f, 8, true);

	// --- 8.5D. Q3 Inner Garrison Hall & Hearth (X in [-23.5, -1.5], Y in [20.5, 39.5]) ---
	// Blazing Red Field-Stone Fireplace Hearth along West solid wall (X in [-23.48, -21.55], Y in [22.2, 26.8]):
	{
		B.AddBox(EMatSlot::BrickHearth, -23.48f, -21.55f, 22.2f, 23.2f, FloorZ, 2.55f, true);
		B.AddBox(EMatSlot::BrickHearth, -23.48f, -21.55f, 25.8f, 26.8f, FloorZ, 2.55f, true);
		B.AddBox(EMatSlot::BrickHearth, -23.48f, -21.55f, 22.2f, 26.8f, 2.55f, GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, -23.48f, -21.30f, 22.0f, 27.0f, 2.45f, 2.75f, false);
		B.AddBox(EMatSlot::DarkStone, -23.48f, -21.10f, 22.17f, 26.83f, FloorZ, 0.24f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, -23.10f, -21.95f, 23.4f, 25.6f, 0.24f, 0.44f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, -22.80f, -22.20f, 23.6f, 25.4f, 0.44f, 0.68f, false);
	}
	// Four sturdy stone hall piers flanking the central aisle + royal banners!
	for (float GX : { -18.0f, -7.5f })
	{
		B.AddStoneColumn(GX, 25.5f, FloorZ, GrandCeilingZ, 0.52f);
		B.AddStoneColumn(GX, 34.5f, FloorZ, GrandCeilingZ, 0.52f);
	}
	B.AddBanner(EMatSlot::BannerRed, -1.54f, 26.2f, 4.45f, 1.1f, 2.6f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, -1.54f, 33.8f, 4.45f, 1.1f, 2.6f, FVector2D(-1.f, 0.f));
	AddOakTable(-17.5f, 36.2f, 3.6f, 1.3f);

	// --- 8.5E. Q3 North Barracks Quarters (X in [-58.5, -34.5], Y in [40.5, 58.5]) ---
	// 4 medieval oak garrison bunk frames & iron-banded footlockers flanking the passage to the NW Bastion Tower!
	for (float OX : { -51.5f, -41.5f })
	{
		for (float OY : { 43.8f, 55.2f })
		{
			// Heavy oak cot bedframe + headboard + footlocker chest
			B.AddBoxRaw(EMatSlot::DarkTimber, OX - 1.50f, OX + 1.50f, OY - 0.85f, OY + 0.85f, FloorZ + 0.42f, FloorZ + 0.58f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, OX - 1.48f, OX - 1.32f, OY - 0.82f, OY + 0.82f, FloorZ, FloorZ + 1.05f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, OX + 1.32f, OX + 1.48f, OY - 0.82f, OY + 0.82f, FloorZ, FloorZ + 0.72f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, OX + 1.65f, OX + 2.35f, OY - 0.52f, OY + 0.52f, FloorZ, FloorZ + 0.62f, true);
		}
	}
	for (float OX : { -54.0f, -46.5f, -39.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, OX - 0.34f, OX + 0.34f, 40.52f, Q3InMaxY - 0.02f, VaultCeilingZ - 0.42f, VaultCeilingZ - 0.01f, false);
	}

	// --- 8.5F. Q3 Sovereign's Throne Hall (X in [-33.5, -1.5], Y in [40.5, 58.5]) ---
	// Raised Stone Sovereign's Throne Dais (X in [-24.0, -11.0], Y in [53.5, 58.48], Z = +0.6 m)!
	B.AddBox(EMatSlot::TrimStone, -24.0f, -11.0f, 53.5f, Q3InMaxY - 0.02f, FloorZ, ThroneDaisZ, true, false, true);
	// Monumental Wolfenstein High Throne (carved dark stone + antique gold backrest, arms & crown)!
	B.AddBox(EMatSlot::DarkStone, -19.2f, -15.8f, 55.4f, 57.5f, ThroneDaisZ, ThroneDaisZ + 0.85f, true);      // seat block
	B.AddBox(EMatSlot::DarkStone, -19.2f, -15.8f, 56.9f, 57.6f, ThroneDaisZ + 0.85f, ThroneDaisZ + 3.2f, true); // towering backrest
	B.AddBox(EMatSlot::Gold, -19.3f, -15.7f, 56.85f, 57.65f, ThroneDaisZ + 3.2f, ThroneDaisZ + 3.45f, false); // golden crown cornice
	B.AddBox(EMatSlot::DarkStone, -19.3f, -18.7f, 55.3f, 57.1f, ThroneDaisZ + 0.85f, ThroneDaisZ + 1.55f, true); // west armrest
	B.AddBox(EMatSlot::DarkStone, -16.3f, -15.7f, 55.3f, 57.1f, ThroneDaisZ + 0.85f, ThroneDaisZ + 1.55f, true); // east armrest
	B.AddBox(EMatSlot::Gold, -18.5f, -16.5f, 56.78f, 56.90f, ThroneDaisZ + 1.3f, ThroneDaisZ + 2.85f, false); // gilded emblem plaque
	// Twin colonnade aisles framing the axial approach to the High Throne + overhead Gothic arches + banners!
	for (float TY : { 45.5f, 50.5f })
	{
		B.AddStoneColumn(-23.2f, TY, FloorZ, GrandCeilingZ, 0.52f);
		B.AddStoneColumn(-11.8f, TY, FloorZ, GrandCeilingZ, 0.52f);
		B.AddPointedArchSpandrel(EMatSlot::TrimStone, true, TY - 0.36f, TY + 0.36f, -22.6f, -12.4f, 3.85f, 5.25f, GrandCeilingZ - 0.02f, false, 10);
	}
	B.AddBanner(EMatSlot::BannerRed, -24.2f, Q3InMaxY - 0.04f, 4.9f, 1.15f, 2.8f, FVector2D(0.f, -1.f));
	B.AddBanner(EMatSlot::BannerRed, -10.8f, Q3InMaxY - 0.04f, 4.9f, 1.15f, 2.8f, FVector2D(0.f, -1.f));
	B.AddBanner(EMatSlot::BannerBlue, -1.54f, 45.7f, 4.5f, 1.1f, 2.6f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, -1.54f, 53.3f, 4.5f, 1.1f, 2.6f, FVector2D(-1.f, 0.f));

	// =========================================================================
	// 8.8. QUARTER 4 ROOM DETAILS (Grand Forge & Foundry, Haunted Wine Cellar,
	//      Sunken Abyssal Pillar Hall, Inquisitor's Reliquary, Royal War Room & NE Keep = +3,600 m^2!)
	// =========================================================================

	// --- 8.8A. Q4 Grand Forge & Foundry (X in [0.0, 30.0], Y in [0.0, 19.5]) ---
	// Colossal Double-Sided Red Field-Stone Medieval Forge Furnace centered at (15.0, 10.0), rising to the ceiling!
	{
		B.AddBox(EMatSlot::DarkStone, 12.2f, 17.8f, 8.2f, 11.8f, FloorZ, 0.28f, true);           // wide hearth plinth
		B.AddBox(EMatSlot::BrickHearth, 12.4f, 13.6f, 8.4f, 11.6f, 0.28f, 2.65f, true);          // west forge pier
		B.AddBox(EMatSlot::BrickHearth, 16.4f, 17.6f, 8.4f, 11.6f, 0.28f, 2.65f, true);          // east forge pier
		B.AddBox(EMatSlot::BrickHearth, 13.6f, 16.4f, 9.6f, 10.4f, 0.28f, 2.65f, true);          // central firebox core
		B.AddBox(EMatSlot::BrickHearth, 12.5f, 17.5f, 8.5f, 11.5f, 2.65f, GrandCeilingZ, true);  // towering flue chimney
		B.AddBox(EMatSlot::TrimStone, 12.1f, 17.9f, 8.1f, 11.9f, 2.55f, 2.85f, false);           // carved chimney collar
		B.AddBoxRaw(EMatSlot::EmberGlow, 13.7f, 16.3f, 8.45f, 9.55f, 0.28f, 0.50f, false);       // south blazing coals
		B.AddBoxRaw(EMatSlot::EmberGlow, 13.7f, 16.3f, 10.45f, 11.55f, 0.28f, 0.50f, false);     // north blazing coals
	}
	// Heavy forged iron anvils on oak stumps + dark stone quenching trough filled with dark water!
	auto AddAnvil = [&](float AX, float AY)
	{
		B.AddPrism(EMatSlot::DarkTimber, AX, AY, 0.42f, FloorZ, 0.72f, 8, true);
		B.AddBoxRaw(EMatSlot::Iron, AX - 0.55f, AX + 0.55f, AY - 0.24f, AY + 0.24f, 0.72f, 1.10f, true);
	};
	AddAnvil(9.5f, 6.2f);
	AddAnvil(20.5f, 13.8f);
	// Stone quenching trough at (9.5, 13.8).
	B.AddBoxRaw(EMatSlot::DarkStone, 8.0f, 11.0f, 13.0f, 14.6f, FloorZ, 0.75f, true);
	B.AddFlatSheet(EMatSlot::Water, 8.18f, 10.82f, 13.18f, 14.42f, 0.775f, true, false);
	AddOakTable(22.5f, 4.8f, 4.2f, 1.35f);
	AddCrateStack(2.2f, 15.6f);
	for (float FX : { 7.5f, 22.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, FX - 0.26f, FX + 0.26f, 0.02f, 19.48f, GrandCeilingZ - 0.44f, GrandCeilingZ - 0.02f, false);
	}

	// --- 8.8B. Q4 Haunted Wine Cellar & Smuggler's Vault (X in [31.0, 58.5], Y in [0.0, 19.5]) ---
	// Rows of massive medieval oak wine casks resting on stone cradles!
	auto AddWineCaskRow = [&](float StartX, float RowY, int32 Count)
	{
		for (int32 i = 0; i < Count; ++i)
		{
			const float CX = StartX + float(i) * 2.2f;
			B.AddBoxRaw(EMatSlot::DarkStone, CX - 0.72f, CX + 0.72f, RowY - 0.75f, RowY + 0.75f, FloorZ, 0.26f, true);
			B.AddPrism(EMatSlot::DarkTimber, CX, RowY, 0.72f, 0.26f, 1.85f, 8, true);
			B.AddPrism(EMatSlot::Iron, CX, RowY, 0.74f, 0.55f, 0.65f, 8, false);
			B.AddPrism(EMatSlot::Iron, CX, RowY, 0.74f, 1.45f, 1.55f, 8, false);
		}
	};
	AddWineCaskRow(34.5f, 4.2f, 3);
	AddWineCaskRow(49.5f, 4.2f, 3);
	AddWineCaskRow(34.5f, 15.8f, 3);
	AddWineCaskRow(49.5f, 15.8f, 3);
	// Mysterious iron-barred smuggler's treasury alcove in SE Wine Cellar corner with antique-gold chests!
	for (int32 k = 0; k < 6; ++k)
	{
		const float BX = FMath::Lerp(53.2f, 58.2f, float(k) / 5.f);
		B.AddBoxRaw(EMatSlot::Iron, BX - 0.04f, BX + 0.04f, 15.46f, 15.54f, FloorZ, 3.45f, true);
	}
	B.AddBoxRaw(EMatSlot::Gold, 55.0f, 57.2f, 17.0f, 18.2f, FloorZ, 0.92f, true);
	for (float WX : { 36.5f, 45.0f, 53.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, WX - 0.34f, WX + 0.34f, 0.02f, 19.48f, VaultCeilingZ - 0.42f, VaultCeilingZ - 0.01f, false);
	}

	// --- 8.8C. Q4 Sunken Grand Undercroft (X in [0.0, 32.0], Y in [20.5, 39.5], floor at -0.6 m) ---
	// 10 monumental octagonal dark-stone pillars forming two grand Gothic colonnades + overhead stone arches!
	for (float PX : { 5.5f, 11.2f, 16.5f, 21.8f, 27.2f })
	{
		B.AddStoneColumn(PX, 25.0f, SunkenFloorZ, GrandCeilingZ, 0.56f, true);
		B.AddStoneColumn(PX, 35.0f, SunkenFloorZ, GrandCeilingZ, 0.56f, true);
		B.AddPointedArchSpandrel(EMatSlot::DarkStone, false, PX - 0.38f, PX + 0.38f, 25.6f, 34.4f, 3.65f, 5.25f, GrandCeilingZ - 0.02f, false, 10);
	}
	// Grand medieval oak feasting table & timber benches in the heart of the sunken undercroft!
	B.AddBoxRaw(EMatSlot::DarkTimber, 12.0f, 21.0f, 28.8f, 31.2f, SunkenFloorZ + 0.82f, SunkenFloorZ + 1.00f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 12.6f, 13.0f, 29.0f, 31.0f, SunkenFloorZ, SunkenFloorZ + 0.82f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 16.3f, 16.7f, 29.0f, 31.0f, SunkenFloorZ, SunkenFloorZ + 0.82f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 20.0f, 20.4f, 29.0f, 31.0f, SunkenFloorZ, SunkenFloorZ + 0.82f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 12.2f, 20.8f, 27.8f, 28.4f, SunkenFloorZ, SunkenFloorZ + 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 12.2f, 20.8f, 31.6f, 32.2f, SunkenFloorZ, SunkenFloorZ + 0.50f, true);

	// --- 8.8D. Q4 Royal Treasury & Banner Gallery (X in [33.0, 58.5], Y in [20.5, 39.5]) ---
	// 6 iron-bound oak & gold-trimmed royal treasure chests on carved stone plinths flanking the grand gallery!
	for (float RX : { 38.5f, 45.5f, 52.5f })
	{
		for (float RY : { 24.5f, 35.5f })
		{
			B.AddBoxRaw(EMatSlot::DarkStone, RX - 0.95f, RX + 0.95f, RY - 0.65f, RY + 0.65f, FloorZ, 0.30f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, RX - 0.78f, RX + 0.78f, RY - 0.48f, RY + 0.48f, 0.30f, 1.02f, true);
			B.AddBoxRaw(EMatSlot::Gold, RX - 0.82f, RX + 0.82f, RY - 0.52f, RY + 0.52f, 0.94f, 1.08f, false);
		}
	}
	B.AddBanner(EMatSlot::BannerRed, 33.04f, 25.5f, 4.5f, 1.1f, 2.65f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, 33.04f, 34.5f, 4.5f, 1.1f, 2.65f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, InMaxX - 0.04f, 30.0f, 4.5f, 1.15f, 2.75f, FVector2D(-1.f, 0.f));

	// --- 8.8E. Q4 Royal War Room & Command Strategy Hall (X in [0.0, 33.0], Y in [40.5, 58.5]) ---
	// Roaring Officer's Red Field-Stone Fireplace along North solid wall (X in [24.2, 29.8], Y in [56.6, 58.48])!
	{
		B.AddBox(EMatSlot::BrickHearth, 24.2f, 25.3f, 56.6f, Q3InMaxY - 0.02f, FloorZ, 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, 28.7f, 29.8f, 56.6f, Q3InMaxY - 0.02f, FloorZ, 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, 24.2f, 29.8f, 56.6f, Q3InMaxY - 0.02f, 2.75f, GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, 24.0f, 30.0f, 56.35f, Q3InMaxY - 0.02f, 2.65f, 2.98f, false);
		B.AddBox(EMatSlot::DarkStone, 24.17f, 29.83f, 56.2f, Q3InMaxY - 0.02f, FloorZ, 0.25f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, 25.4f, 28.6f, 56.9f, 58.1f, 0.25f, 0.44f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, 25.6f, 28.4f, 57.1f, 57.9f, 0.44f, 0.70f, false);
	}
	// Monumental Tactical War-Map Strategy Table in the heart of the War Room (17.0, 50.0)!
	AddOakTable(17.0f, 50.0f, 7.2f, 3.2f);
	B.AddBoxRaw(EMatSlot::TrimStone, 14.0f, 20.0f, 48.8f, 51.2f, 0.96f, 1.04f, false); // inlaid stone war map slab
	B.AddBoxRaw(EMatSlot::Gold, 15.6f, 18.4f, 49.4f, 50.6f, 1.04f, 1.12f, false);      // gilded castle miniatures
	B.AddBoxRaw(EMatSlot::DarkTimber, 13.8f, 20.2f, 47.4f, 48.0f, FloorZ, 0.52f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 13.8f, 20.2f, 52.0f, 52.6f, FloorZ, 0.52f, true);
	// Overhead heavy dark oak trusses & crimson/cobalt War Room banners!
	for (float BX : { 9.0f, 17.0f, 25.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, BX - 0.26f, BX + 0.26f, 40.52f, Q3InMaxY - 0.02f, GrandCeilingZ - 0.44f, GrandCeilingZ - 0.02f, false);
	}
	B.AddBanner(EMatSlot::BannerRed, 0.04f, 45.7f, 4.5f, 1.1f, 2.6f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, 0.04f, 53.3f, 4.5f, 1.1f, 2.6f, FVector2D(1.f, 0.f));

	// --- 8.8F. Q4 NE Keep Guardroom (X in [34.0, 58.5], Y in [40.5, 58.5]) ---
	// Iron-barred garrison holding cage in NW corner + supply crate stacks + watchman's oak table!
	for (int32 k = 0; k < 6; ++k)
	{
		const float BX = FMath::Lerp(34.4f, 38.2f, float(k) / 5.f);
		B.AddBoxRaw(EMatSlot::Iron, BX - 0.04f, BX + 0.04f, 54.46f, 54.54f, FloorZ, 3.4f, true);
	}
	for (int32 k = 0; k < 6; ++k)
	{
		const float BY = FMath::Lerp(54.5f, 58.2f, float(k) / 5.f);
		B.AddBoxRaw(EMatSlot::Iron, 38.16f, 38.24f, BY - 0.04f, BY + 0.04f, FloorZ, 3.4f, true);
	}
	B.AddBoxRaw(EMatSlot::Iron, 34.3f, 38.3f, 54.4f, 58.3f, 3.4f, 3.52f, false);
	AddCrateStack(54.2f, 41.2f);
	AddCrateStack(35.2f, 41.2f);
	AddOakTable(46.0f, 55.0f, 3.4f, 1.3f);

	// =========================================================================
	// 8.9. FLOOR 2 - QUARTER 1 ROOM DETAILS (1/4 of Floor 2 = 3,600 m^2, Z = 6.0..12.0 m!)
	//      Pure ancient medieval castle halls: Upper Gothic Gallery, Knights' Banquet Hall,
	//      Grand Stair Hall, Castellan's Solar, Royal Cartography Room & Upper Armory Gallery!
	// =========================================================================
	auto AddF2OakTable = [&](float CX, float CY, float LenX, float WidY)
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, CX - LenX * 0.5f, CX + LenX * 0.5f, CY - WidY * 0.5f, CY + WidY * 0.5f, Floor2Z + 0.80f, Floor2Z + 0.96f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, CX - LenX * 0.42f, CX - LenX * 0.34f, CY - WidY * 0.42f, CY + WidY * 0.42f, Floor2Z, Floor2Z + 0.80f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, CX + LenX * 0.34f, CX + LenX * 0.42f, CY - WidY * 0.42f, CY + WidY * 0.42f, Floor2Z, Floor2Z + 0.80f, true);
	};
	auto AddF2Bookcase = [&](float X0, float X1, float Y0, float Y1)
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, X0, X1, Y0, Y1, Floor2Z, Floor2Z + 3.25f, true);
		for (float SZ : { 0.65f, 1.40f, 2.15f, 2.85f })
		{
			B.AddBoxRaw(EMatSlot::BrickHearth, X0 - 0.04f, X1 + 0.04f, Y0 + 0.14f, Y1 - 0.14f, Floor2Z + SZ, Floor2Z + SZ + 0.30f, false);
		}
	};

	// --- 8.9A. F2 Q1 + Q2 Upper Gothic Gallery (Full 117 m East-West Spine: X in [-58.5, +58.5], Y in [-14.5, -1.5]) ---
	for (int32 X = -50; X <= 50; X += 10)
	{
		const float FX = float(X);
		B.AddStoneColumn(FX, -14.0f, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddStoneColumn(FX, -2.0f, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddPointedArchSpandrel(EMatSlot::TrimStone, false, FX - 0.36f, FX + 0.36f, -13.5f, -2.5f,
			Floor2Z + 3.85f, Floor2Z + 5.25f, Floor2GrandCeilingZ - 0.02f, false, 10);
		const EMatSlot BM = ((X / 10) % 2 == 0) ? EMatSlot::BannerRed : EMatSlot::BannerBlue;
		B.AddBanner(BM, FX, -13.38f, Floor2Z + 4.35f, 1.0f, 2.5f, FVector2D(0.f, 1.f));
		B.AddBanner(BM, FX, -2.62f, Floor2Z + 4.35f, 1.0f, 2.5f, FVector2D(0.f, -1.f));
	}

	// --- 8.9B. F2 Q1 Knights' Banquet Hall (X in [-58.5, -30.5], Y in [-35.5, -15.5]) ---
	// Roaring Red Field-Stone Banquet Fireplace centered along the West solid wall between lancets (-30.5, -20.5)!
	{
		B.AddBox(EMatSlot::BrickHearth, InMinX + 0.02f, -56.4f, -28.0f, -26.9f, Floor2Z, Floor2Z + 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, InMinX + 0.02f, -56.4f, -24.1f, -23.0f, Floor2Z, Floor2Z + 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, InMinX + 0.02f, -56.4f, -28.0f, -23.0f, Floor2Z + 2.75f, Floor2GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, InMinX + 0.02f, -56.15f, -28.2f, -22.8f, Floor2Z + 2.65f, Floor2Z + 2.98f, false);
		B.AddBox(EMatSlot::DarkStone, InMinX + 0.02f, -56.0f, -28.03f, -22.97f, Floor2Z, Floor2Z + 0.26f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, -58.1f, -56.9f, -26.7f, -24.3f, Floor2Z + 0.26f, Floor2Z + 0.45f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, -57.9f, -57.1f, -26.5f, -24.5f, Floor2Z + 0.45f, Floor2Z + 0.72f, false);
	}
	// 8 tall carved stone columns + heavy dark oak ceiling rafters!
	for (float CX : { -54.0f, -47.5f, -41.0f, -34.5f })
	{
		B.AddStoneColumn(CX, -19.2f, Floor2Z, Floor2GrandCeilingZ, 0.48f);
		B.AddStoneColumn(CX, -31.8f, Floor2Z, Floor2GrandCeilingZ, 0.48f);
		B.AddBoxRaw(EMatSlot::DarkTimber, CX - 0.26f, CX + 0.26f, -35.48f, -15.52f, Floor2GrandCeilingZ - 0.46f, Floor2GrandCeilingZ - 0.02f, false);
	}
	// 2 grand royal oak feasting tables + timber benches flanking the central aisle (clear of all doorways & fireplace!).
	AddF2OakTable(-44.0f, -22.0f, 11.0f, 1.85f);
	B.AddBoxRaw(EMatSlot::DarkTimber, -49.2f, -38.8f, -23.7f, -23.15f, Floor2Z, Floor2Z + 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -49.2f, -38.8f, -20.85f, -20.3f, Floor2Z, Floor2Z + 0.50f, true);
	AddF2OakTable(-44.0f, -29.0f, 11.0f, 1.85f);
	B.AddBoxRaw(EMatSlot::DarkTimber, -49.2f, -38.8f, -30.7f, -30.15f, Floor2Z, Floor2Z + 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -49.2f, -38.8f, -27.85f, -27.3f, Floor2Z, Floor2Z + 0.50f, true);
	// Royal crimson & cobalt banners along the east Banquet Hall wall!
	B.AddBanner(EMatSlot::BannerRed, -30.54f, -20.0f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, -30.54f, -31.0f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(-1.f, 0.f));

	// --- 8.9C. F2 Q1 Grand Stair Hall & Portrait Gallery (X in [-29.5, -1.0], Y in [-35.5, -15.5]) ---
	// Open carved stone balustrades safeguarding the Q1 Floor-1->Floor-2 stairwell opening (X in [-16.0, -9.8], Y in [-35.5, -33.3])!
	// North balustrade (Y in [-33.3, -32.92], X in [-16.38, -9.8]) + West balustrade (X in [-16.38, -16.0], Y in [-35.5, -32.92])
	// East side (X = -9.8, Y in [-35.5, -33.3]) is WIDE OPEN so players walk seamlessly off the top step onto Floor 2!
	B.AddBox(EMatSlot::RailStone, -16.38f, -9.8f, -33.3f, -32.92f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBox(EMatSlot::RailStone, -16.38f, -16.0f, -35.5f, -33.3f, Floor2Z, Floor2Z + 1.05f, true);
	// Carved trim newel posts framing the stair arrival!
	B.AddBoxRaw(EMatSlot::TrimStone, -10.12f, -9.62f, -33.36f, -32.86f, Floor2Z, Floor2Z + 1.32f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, -16.46f, -15.94f, -33.36f, -32.86f, Floor2Z, Floor2Z + 1.32f, true);
	// Four grand hall columns + overhead oak trusses + royal banners!
	for (float HX : { -23.5f, -7.5f })
	{
		B.AddStoneColumn(HX, -20.0f, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddStoneColumn(HX, -29.5f, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddBoxRaw(EMatSlot::DarkTimber, HX - 0.26f, HX + 0.26f, -35.48f, -15.52f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}
	// Carved medieval stone sitting benches along North flanking bays + central hearth plinth beneath brazier (-15.0, -24.5).
	B.AddPrism(EMatSlot::DarkStone, -15.0f, -24.5f, 1.95f, Floor2Z, Floor2Z + 0.24f, 8, true);
	B.AddBoxRaw(EMatSlot::TrimStone, -28.0f, -21.0f, -16.6f, -15.6f, Floor2Z, Floor2Z + 0.55f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, -9.0f, -2.2f, -16.6f, -15.6f, Floor2Z, Floor2Z + 0.55f, true);
	B.AddBanner(EMatSlot::BannerRed, -0.54f, -17.5f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, -0.54f, -33.5f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(-1.f, 0.f));

	// --- 8.9D. F2 Q1 Castellan's Solar & Bedchamber (X in [-58.5, -32.5], Y in [-58.5, -36.5]) ---
	// Warm Red Field-Stone Chamber Fireplace along East solid wall (X in [-34.4, -32.52], Y in [-45.3, -40.7])!
	{
		B.AddBox(EMatSlot::BrickHearth, -34.4f, -32.52f, -45.3f, -44.3f, Floor2Z, Floor2Z + 2.45f, true);
		B.AddBox(EMatSlot::BrickHearth, -34.4f, -32.52f, -41.7f, -40.7f, Floor2Z, Floor2Z + 2.45f, true);
		B.AddBox(EMatSlot::BrickHearth, -34.4f, -32.52f, -45.3f, -40.7f, Floor2Z + 2.45f, Floor2VaultCeilingZ + 0.45f, true);
		B.AddBox(EMatSlot::TrimStone, -34.6f, -32.52f, -45.5f, -40.5f, Floor2Z + 2.35f, Floor2Z + 2.65f, false);
		B.AddBox(EMatSlot::DarkStone, -34.8f, -32.52f, -45.33f, -40.67f, Floor2Z, Floor2Z + 0.24f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, -34.1f, -32.9f, -44.1f, -41.9f, Floor2Z + 0.24f, Floor2Z + 0.42f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, -33.9f, -33.1f, -43.9f, -42.1f, Floor2Z + 0.42f, Floor2Z + 0.66f, false);
	}
	// Grand medieval four-poster oak bed on carved stone dais in the quiet SW bay (-54..-49, -57.5..-53.5)!
	B.AddBoxRaw(EMatSlot::TrimStone, -55.0f, -48.5f, -58.0f, -53.2f, Floor2Z, Floor2Z + 0.22f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, -54.2f, -49.4f, -57.2f, -54.0f, Floor2Z + 0.22f, Floor2Z + 0.88f, true);
	B.AddBoxRaw(EMatSlot::BannerRed, -54.0f, -49.6f, -57.0f, -54.2f, Floor2Z + 0.88f, Floor2Z + 1.02f, false); // royal quilt
	for (float PX : { -54.1f, -49.5f })
	{
		for (float PY : { -57.1f, -54.1f })
		{
			B.AddBoxRaw(EMatSlot::DarkTimber, PX - 0.14f, PX + 0.14f, PY - 0.14f, PY + 0.14f, Floor2Z + 0.22f, Floor2Z + 3.25f, true);
		}
	}
	B.AddBoxRaw(EMatSlot::DarkTimber, -54.25f, -49.35f, -57.25f, -53.95f, Floor2Z + 3.15f, Floor2Z + 3.35f, false); // canopy frame
	// Castellan's heavy oak writing desk + bookcase along North wall (clear of doorway at X = -45!).
	AddF2OakTable(-53.5f, -40.5f, 3.4f, 1.4f);
	AddF2Bookcase(-39.5f, -38.6f, -57.8f, -53.2f);
	// Overhead heavy stone vault ribs across Castellan's Solar.
	const float F2SouthCeil = Floor2VaultCeilingZ + 0.45f;
	for (float SX : { -53.5f, -45.5f, -37.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, SX - 0.34f, SX + 0.34f, InMinY + 0.02f, -36.52f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// --- 8.9E. F2 Q1 Royal Cartography & Map Room (X in [-31.5, -16.5], Y in [-58.5, -36.5]) ---
	// Central stone hearth plinth around the brazier (-24.0, -47.5).
	B.AddPrism(EMatSlot::DarkStone, -24.0f, -47.5f, 1.85f, Floor2Z, Floor2Z + 0.28f, 8, true);
	// Grand carved oak & gilded-stone Kingdom Map Table south of the brazier!
	AddF2OakTable(-24.0f, -53.2f, 5.4f, 2.4f);
	B.AddBoxRaw(EMatSlot::TrimStone, -26.2f, -21.8f, -54.1f, -52.3f, Floor2Z + 0.96f, Floor2Z + 1.04f, false);
	B.AddBoxRaw(EMatSlot::Gold, -25.0f, -23.0f, -53.6f, -52.8f, Floor2Z + 1.04f, Floor2Z + 1.12f, false);
	// 4 tall dark oak medieval map & chronicle bookcases along the side walls (clear of doorways at Y = -47.5 & X = -24!).
	AddF2Bookcase(-31.3f, -30.4f, -43.5f, -38.5f);
	AddF2Bookcase(-17.6f, -16.7f, -43.5f, -38.5f);
	AddF2Bookcase(-31.3f, -30.4f, -56.5f, -51.5f);
	AddF2Bookcase(-17.6f, -16.7f, -56.5f, -51.5f);
	for (float RY : { -53.5f, -47.5f, -41.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, -31.48f, -16.52f, RY - 0.32f, RY + 0.32f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// --- 8.9F. F2 Q1 Upper Armory & Shield Gallery (X in [-15.5, -1.0], Y in [-58.5, -36.5]) ---
	// Columns, oak inspection table, weapon/shield racks & iron-bound royal supply chests!
	B.AddStoneColumn(-11.2f, -44.0f, Floor2Z, F2SouthCeil, 0.44f);
	B.AddStoneColumn(-11.2f, -53.0f, Floor2Z, F2SouthCeil, 0.44f);
	AddF2OakTable(-10.5f, -41.0f, 3.6f, 1.35f);
	// Oak & gold-banded armor/supply chests along the south wall
	for (float CX : { -12.5f, -8.0f, -3.8f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, CX - 0.90f, CX + 0.90f, -58.1f, -56.8f, Floor2Z, Floor2Z + 0.24f, true);
		B.AddBoxRaw(EMatSlot::DarkTimber, CX - 0.78f, CX + 0.78f, -57.95f, -56.95f, Floor2Z + 0.24f, Floor2Z + 0.92f, true);
		B.AddBoxRaw(EMatSlot::Gold, CX - 0.80f, CX + 0.80f, -57.98f, -56.92f, Floor2Z + 0.84f, Floor2Z + 0.96f, false);
	}
	B.AddBanner(EMatSlot::BannerRed, -0.54f, -41.5f, Floor2Z + 4.15f, 1.0f, 2.35f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, -0.54f, -53.5f, Floor2Z + 4.15f, 1.0f, 2.35f, FVector2D(-1.f, 0.f));
	for (float RY : { -53.5f, -47.5f, -41.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, -15.48f, -0.52f, RY - 0.32f, RY + 0.32f, F2SouthCeil - 0.46f, F2SouthCeil - 0.01f, false);
	}

	// =========================================================================
	// 8.95. FLOOR 2 - QUARTER 2 ROOM DETAILS (+3,600 m^2 -> 7,200 m^2 on Floor 2!)
	//       Royal Ballroom & Music Gallery (with OPEN Q2 stairwell!), High Royal Library,
	//       Archery & Guard Gallery, Chancellor's Treasury & East Captain's Quarters!
	// =========================================================================
	// --- 8.95A. F2 Q2 Royal Ballroom & Music Gallery (X in [+0.5, +29.5], Y in [-35.5, -15.5]) ---
	// Open carved stone balustrades safeguarding the Q2 Floor-1->Floor-2 stairwell opening (X in [6.0, 12.2], Y in [-35.5, -33.3])!
	B.AddBox(EMatSlot::RailStone, 5.62f, 12.2f, -33.3f, -32.92f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBox(EMatSlot::RailStone, 5.62f, 6.0f, -35.5f, -33.3f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, 11.88f, 12.38f, -33.36f, -32.86f, Floor2Z, Floor2Z + 1.32f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, 5.54f, 6.06f, -33.36f, -32.86f, Floor2Z, Floor2Z + 1.32f, true);
	// Four soaring Ballroom columns + overhead dark oak trusses & golden crown caps!
	for (float BX : { 7.5f, 22.5f })
	{
		B.AddStoneColumn(BX, -20.0f, Floor2Z, Floor2GrandCeilingZ, 0.54f);
		B.AddStoneColumn(BX, -29.5f, Floor2Z, Floor2GrandCeilingZ, 0.54f);
		B.AddBoxRaw(EMatSlot::DarkTimber, BX - 0.26f, BX + 0.26f, -35.48f, -15.52f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}
	// Central octagonal stone hearth plinth beneath the grand Ballroom brazier at (15.0, -24.5).
	B.AddPrism(EMatSlot::DarkStone, 15.0f, -24.5f, 2.05f, Floor2Z, Floor2Z + 0.26f, 8, true);
	// Raised Royal Musicians' & Heralds' Oak Stage Dais along the North-East solid wall (X in [20.5, 28.0], Y in [-18.5, -15.6])!
	B.AddBox(EMatSlot::TrimStone, 20.5f, 28.0f, -18.5f, -15.54f, Floor2Z, Floor2Z + 0.35f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 21.8f, 26.7f, -17.6f, -16.4f, Floor2Z + 0.35f, Floor2Z + 0.85f, true);
	B.AddBoxRaw(EMatSlot::Gold, 21.75f, 26.75f, -17.65f, -16.35f, Floor2Z + 0.85f, Floor2Z + 0.94f, false);
	// Carved stone gallery benches on the North-West bay + royal crimson/cobalt banners flanking the Triple Arch & Library portal!
	B.AddBoxRaw(EMatSlot::TrimStone, 2.2f, 9.2f, -16.6f, -15.6f, Floor2Z, Floor2Z + 0.55f, true);
	B.AddBanner(EMatSlot::BannerRed, 0.54f, -17.5f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, 0.54f, -33.5f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, 29.46f, -20.0f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, 29.46f, -31.0f, Floor2Z + 4.65f, 1.15f, 2.7f, FVector2D(-1.f, 0.f));

	// --- 8.95B. F2 Q2 High Royal Library & Scriptorium (X in [+30.5, +58.5], Y in [-35.5, -15.5]) ---
	// Two soaring colonnaded scholar aisles + Gothic longitudinal arcade arches bathed in moonlight from the Triple Lancet!
	for (float CX : { 35.5f, 41.5f, 47.5f, 52.5f })
	{
		B.AddStoneColumn(CX, -19.2f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
		B.AddStoneColumn(CX, -31.8f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
		B.AddPointedArchSpandrel(EMatSlot::TrimStone, false, CX - 0.35f, CX + 0.35f, -31.2f, -19.8f,
			Floor2Z + 3.85f, Floor2Z + 5.25f, Floor2GrandCeilingZ - 0.02f, false, 10);
	}
	// 6 tall dark-oak medieval library bookcases framing the North & South reading alcoves (clear of all doorways!).
	AddF2Bookcase(33.2f, 34.1f, -18.6f, -15.6f);
	AddF2Bookcase(48.4f, 49.3f, -18.6f, -15.6f);
	AddF2Bookcase(55.4f, 56.3f, -18.6f, -15.6f);
	AddF2Bookcase(33.2f, 34.1f, -35.4f, -32.4f);
	AddF2Bookcase(48.4f, 49.3f, -35.4f, -32.4f);
	AddF2Bookcase(55.4f, 56.3f, -35.4f, -32.4f);
	// Two grand oak scriptorium reading tables & benches flanking the wide central vista to the Triple Gothic Lancet!
	AddF2OakTable(44.0f, -22.2f, 9.0f, 1.45f);
	B.AddBoxRaw(EMatSlot::DarkTimber, 39.8f, 48.2f, -21.2f, -20.7f, Floor2Z, Floor2Z + 0.50f, true);
	AddF2OakTable(44.0f, -28.8f, 9.0f, 1.45f);
	B.AddBoxRaw(EMatSlot::DarkTimber, 39.8f, 48.2f, -30.3f, -29.8f, Floor2Z, Floor2Z + 0.50f, true);
	// Royal banners flanking the Triple Gothic Lancet Window!
	B.AddBanner(EMatSlot::BannerBlue, InMaxX - 0.04f, -20.5f, Floor2Z + 4.85f, 1.15f, 2.75f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, InMaxX - 0.04f, -30.5f, Floor2Z + 4.85f, 1.15f, 2.75f, FVector2D(-1.f, 0.f));

	// --- 8.95C. F2 Q2 Archery & Guard Training Gallery (X in [+0.5, +29.5], Y in [-58.5, -36.5]) ---
	// Roaring Red Field-Stone Fireplace along North-West solid wall (X in [4.5, 9.5], Y in [-38.4, -36.52])!
	{
		B.AddBox(EMatSlot::BrickHearth, 4.5f, 5.5f, -38.4f, -36.52f, Floor2Z, Floor2Z + 2.65f, true);
		B.AddBox(EMatSlot::BrickHearth, 8.5f, 9.5f, -38.4f, -36.52f, Floor2Z, Floor2Z + 2.65f, true);
		B.AddBox(EMatSlot::BrickHearth, 4.5f, 9.5f, -38.4f, -36.52f, Floor2Z + 2.65f, Floor2GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, 4.3f, 9.7f, -38.65f, -36.52f, Floor2Z + 2.55f, Floor2Z + 2.88f, false);
		B.AddBox(EMatSlot::DarkStone, 4.47f, 9.53f, -38.8f, -36.52f, Floor2Z, Floor2Z + 0.25f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, 5.7f, 8.3f, -38.1f, -36.9f, Floor2Z + 0.25f, Floor2Z + 0.44f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, 5.9f, 8.1f, -37.9f, -37.1f, Floor2Z + 0.44f, Floor2Z + 0.70f, false);
	}
	// Four sturdy stone hall pillars + overhead dark oak trusses + central hearth curb around brazier (15.0, -47.5).
	for (float GX : { 6.5f, 23.5f })
	{
		B.AddStoneColumn(GX, -42.0f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
		B.AddStoneColumn(GX, -53.0f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
		B.AddBoxRaw(EMatSlot::DarkTimber, GX - 0.26f, GX + 0.26f, InMinY + 0.02f, -36.52f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}
	B.AddPrism(EMatSlot::DarkStone, 15.0f, -47.5f, 1.95f, Floor2Z, Floor2Z + 0.26f, 8, true);
	// Heavy oak archery & equipment tables beneath the South arrow slits + banners!
	AddF2OakTable(9.0f, -56.6f, 5.6f, 1.4f);
	AddF2OakTable(21.0f, -56.6f, 5.6f, 1.4f);
	B.AddBanner(EMatSlot::BannerRed, 0.54f, -41.5f, Floor2Z + 4.45f, 1.05f, 2.5f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, 29.46f, -53.5f, Floor2Z + 4.45f, 1.05f, 2.5f, FVector2D(-1.f, 0.f));

	// --- 8.95D. F2 Q2 Chancellor's Treasury & Counting House (X in [+30.5, +45.5], Y in [-58.5, -36.5]) ---
	// 4 oak & gold-trimmed royal strongboxes on stone plinths + Chancellor's accounting table + vault ribs!
	for (float TX : { 32.0f, 44.0f })
	{
		for (float TY : { -41.5f, -53.5f })
		{
			B.AddBoxRaw(EMatSlot::DarkStone, TX - 0.90f, TX + 0.90f, TY - 0.65f, TY + 0.65f, Floor2Z, Floor2Z + 0.26f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, TX - 0.78f, TX + 0.78f, TY - 0.50f, TY + 0.50f, Floor2Z + 0.26f, Floor2Z + 0.96f, true);
			B.AddBoxRaw(EMatSlot::Gold, TX - 0.80f, TX + 0.80f, TY - 0.52f, TY + 0.52f, Floor2Z + 0.88f, Floor2Z + 1.02f, false);
		}
	}
	AddF2OakTable(38.0f, -54.0f, 4.2f, 1.5f);
	B.AddBoxRaw(EMatSlot::Gold, 36.8f, 39.2f, -54.4f, -53.6f, Floor2Z + 0.96f, Floor2Z + 1.08f, false); // royal ledger & coin trays
	for (float RY : { -53.5f, -47.5f, -41.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, 30.52f, 45.48f, RY - 0.32f, RY + 0.32f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// --- 8.95E. F2 Q2 East Captain's Quarters & Guardhouse (X in [+46.5, +58.5], Y in [-58.5, -36.5]) ---
	// Captain's heavy oak bedframe & crimson blanket in SE corner (clear of SE Bastion arch at Y = -50.5!).
	B.AddBoxRaw(EMatSlot::DarkTimber, 53.6f, 57.8f, -57.9f, -55.3f, Floor2Z, Floor2Z + 0.72f, true);
	B.AddBoxRaw(EMatSlot::BannerRed, 53.8f, 57.6f, -57.7f, -55.5f, Floor2Z + 0.72f, Floor2Z + 0.86f, false);
	B.AddBoxRaw(EMatSlot::DarkTimber, 57.55f, 57.85f, -57.9f, -55.3f, Floor2Z + 0.72f, Floor2Z + 1.65f, true);
	// Watch captain's oak desk + stacked oak supply crates + banners + vault ribs!
	AddF2OakTable(48.5f, -40.5f, 2.8f, 1.3f);
	B.AddBoxRaw(EMatSlot::DarkTimber, 55.6f, 57.8f, -41.4f, -39.2f, Floor2Z, Floor2Z + 1.10f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 56.0f, 57.4f, -41.0f, -39.6f, Floor2Z + 1.10f, Floor2Z + 1.95f, true);
	B.AddBanner(EMatSlot::BannerBlue, 46.54f, -41.5f, Floor2Z + 4.15f, 1.0f, 2.35f, FVector2D(1.f, 0.f));
	for (float RY : { -53.5f, -47.5f, -41.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, 46.52f, InMaxX - 0.02f, RY - 0.32f, RY + 0.32f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// =========================================================================
	// 8.96. FLOOR 2 - QUARTER 3 ROOM DETAILS (+3,600 m^2 -> 10,800 m^2 on Floor 2!)
	//       Royal Tapestry Hall, Upper Knights' Rotunda, 2-Storey Upper Cloister Skywalk,
	//       Heralds' Hall & Hearth, Royal Guest Chambers & Upper Crown Hall (OPEN Q3 stairwell!)
	// =========================================================================

	// --- 8.96A. F2 Q3 Royal Tapestry Hall (X in [-58.5, -30.5], Y in [0.0, 19.5]) ---
	// Central hearth curb around brazier (-44.5, 10.0), 4 medieval oak tapestry looms/tables, wall tapestries & vault ribs!
	B.AddPrism(EMatSlot::DarkStone, -44.5f, 10.0f, 1.95f, Floor2Z, Floor2Z + 0.24f, 8, true);
	for (float TX : { -52.5f, -36.5f })
	{
		for (float TY : { 4.2f, 15.8f })
		{
			AddF2OakTable(TX, TY, 4.4f, 1.45f);
			B.AddBoxRaw(EMatSlot::BannerRed, TX - 1.7f, TX + 1.7f, TY - 0.55f, TY + 0.55f, Floor2Z + 0.96f, Floor2Z + 1.04f, false);
		}
		B.AddBanner(EMatSlot::BannerRed, TX, 0.04f, Floor2Z + 4.15f, 1.15f, 2.55f, FVector2D(0.f, 1.f));
		B.AddBanner(EMatSlot::BannerBlue, TX, 19.46f, Floor2Z + 4.15f, 1.15f, 2.55f, FVector2D(0.f, -1.f));
	}
	for (float VX : { -53.0f, -44.5f, -36.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, VX - 0.34f, VX + 0.34f, 0.02f, 19.48f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// --- 8.96B. F2 Q3 Upper Knights' Rotunda (X in [-29.5, -1.5], Y in [0.0, 19.5]) ---
	// 8 soaring octagonal stone columns in a grand Rotunda ring (R = 6.8 m around (-15.5, 10.0)) + inward crimson/cobalt banners!
	for (int32 i = 0; i < 8; ++i)
	{
		const float Ang = UE_TWO_PI * (float(i) + 0.5f) / 8.f;
		const float CX = -15.5f + FMath::Cos(Ang) * 6.8f;
		const float CY = 10.0f + FMath::Sin(Ang) * 6.8f;
		B.AddStoneColumn(CX, CY, Floor2Z, Floor2GrandCeilingZ, 0.54f, true);
		const FVector2D Inward(-FMath::Cos(Ang), -FMath::Sin(Ang));
		const EMatSlot BM = (i % 2 == 0) ? EMatSlot::BannerBlue : EMatSlot::BannerRed;
		B.AddBanner(BM, CX + Inward.X * 0.56f, CY + Inward.Y * 0.56f, Floor2Z + 4.45f, 0.95f, 2.55f, Inward);
	}
	B.AddPrism(EMatSlot::DarkStone, -15.5f, 10.0f, 2.65f, Floor2Z, Floor2Z + 0.24f, 8, true);
	for (float RX : { -23.0f, -15.5f, -8.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, RX - 0.26f, RX + 0.26f, 0.02f, 19.48f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}

	// --- 8.96C. F2 Q3 Upper Cloister Skywalk (X in [-58.5, -24.5], Y in [20.5, 39.5]) ---
	// Seamless 2-storey open-sky Gothic arcade overlooking the Midnight Cloister Courtyard below!
	for (int32 i = 0; i < 5; ++i)
	{
		B.AddStoneColumn(ClX[i], 25.0f, Floor2Z, Floor2GrandCeilingZ, 0.46f);
		B.AddStoneColumn(ClX[i], 35.0f, Floor2Z, Floor2GrandCeilingZ, 0.46f);
		if (i < 4)
		{
			B.AddPointedArchSpandrel(EMatSlot::MossyStone, true, 24.70f, 25.30f, ClX[i] + 0.22f, ClX[i + 1] - 0.22f,
				Floor2Z + 3.35f, Floor2Z + 4.95f, Floor2GrandCeilingZ - 0.02f, true, 8);
			B.AddPointedArchSpandrel(EMatSlot::MossyStone, true, 34.70f, 35.30f, ClX[i] + 0.22f, ClX[i + 1] - 0.22f,
				Floor2Z + 3.35f, Floor2Z + 4.95f, Floor2GrandCeilingZ - 0.02f, true, 8);
			// Continuous carved stone skywalk overlook balustrade guarding all 8 N/S bays!
			B.AddBoxRaw(EMatSlot::RailStone, ClX[i] + 0.34f, ClX[i + 1] - 0.34f, 24.78f, 25.22f, Floor2Z, Floor2Z + 1.05f, true);
			B.AddBoxRaw(EMatSlot::RailStone, ClX[i] + 0.34f, ClX[i + 1] - 0.34f, 34.78f, 35.22f, Floor2Z, Floor2Z + 1.05f, true);
		}
	}
	B.AddStoneColumn(-50.5f, 30.0f, Floor2Z, Floor2GrandCeilingZ, 0.46f);
	B.AddStoneColumn(-32.5f, 30.0f, Floor2Z, Floor2GrandCeilingZ, 0.46f);
	for (float CY0 : { 25.22f, 30.22f })
	{
		B.AddPointedArchSpandrel(EMatSlot::MossyStone, false, -50.80f, -50.20f, CY0, CY0 + 4.56f,
			Floor2Z + 3.35f, Floor2Z + 4.95f, Floor2GrandCeilingZ - 0.02f, true, 8);
		B.AddPointedArchSpandrel(EMatSlot::MossyStone, false, -32.80f, -32.20f, CY0, CY0 + 4.56f,
			Floor2Z + 3.35f, Floor2Z + 4.95f, Floor2GrandCeilingZ - 0.02f, true, 8);
		B.AddBoxRaw(EMatSlot::RailStone, -50.72f, -50.28f, CY0 + 0.12f, CY0 + 4.44f, Floor2Z, Floor2Z + 1.05f, true);
		B.AddBoxRaw(EMatSlot::RailStone, -32.72f, -32.28f, CY0 + 0.12f, CY0 + 4.44f, Floor2Z, Floor2Z + 1.05f, true);
	}
	// Crowning rooftop stone parapet framing the open midnight sky well at Z = 12.0..13.15 m!
	B.AddBox(EMatSlot::MossyStone, -51.1f, -31.9f, 24.4f, 25.1f, Floor2TopZ, Floor2TopZ + 1.15f, false);
	B.AddBox(EMatSlot::MossyStone, -51.1f, -31.9f, 34.9f, 35.6f, Floor2TopZ, Floor2TopZ + 1.15f, false);
	B.AddBox(EMatSlot::MossyStone, -51.1f, -50.4f, 25.1f, 34.9f, Floor2TopZ, Floor2TopZ + 1.15f, false);
	B.AddBox(EMatSlot::MossyStone, -32.6f, -31.9f, 25.1f, 34.9f, Floor2TopZ, Floor2TopZ + 1.15f, false);
	B.AddBanner(EMatSlot::BannerBlue, InMinX + 0.04f, 23.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, InMinX + 0.04f, 37.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, -24.54f, 34.5f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));

	// --- 8.96D. F2 Q3 Heralds' Hall & Hearth (X in [-23.5, -1.5], Y in [20.5, 39.5]) ---
	// Roaring West Red Field-Stone Fireplace directly above Floor 1's hearth (X in [-23.48, -21.55], Y in [22.2, 26.8])!
	{
		B.AddBox(EMatSlot::BrickHearth, -23.48f, -21.55f, 22.2f, 23.2f, Floor2Z, Floor2Z + 2.55f, true);
		B.AddBox(EMatSlot::BrickHearth, -23.48f, -21.55f, 25.8f, 26.8f, Floor2Z, Floor2Z + 2.55f, true);
		B.AddBox(EMatSlot::BrickHearth, -23.48f, -21.55f, 22.2f, 26.8f, Floor2Z + 2.55f, Floor2GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, -23.48f, -21.30f, 22.0f, 27.0f, Floor2Z + 2.45f, Floor2Z + 2.75f, false);
		B.AddBox(EMatSlot::DarkStone, -23.48f, -21.10f, 22.17f, 26.83f, Floor2Z, Floor2Z + 0.24f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, -23.10f, -21.95f, 23.4f, 25.6f, Floor2Z + 0.24f, Floor2Z + 0.44f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, -22.80f, -22.20f, 23.6f, 25.4f, Floor2Z + 0.44f, Floor2Z + 0.68f, false);
	}
	for (float GX : { -18.0f, -7.5f })
	{
		B.AddStoneColumn(GX, 25.5f, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddStoneColumn(GX, 34.5f, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddBoxRaw(EMatSlot::DarkTimber, GX - 0.26f, GX + 0.26f, 20.52f, 39.48f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}
	AddF2OakTable(-6.5f, 22.6f, 3.6f, 1.3f);
	AddF2OakTable(-6.5f, 37.4f, 3.6f, 1.3f);
	B.AddBanner(EMatSlot::BannerRed, -1.54f, 23.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, -1.54f, 37.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));

	// --- 8.96E. F2 Q3 Royal Guest Chambers (X in [-58.5, -34.5], Y in [40.5, 58.5]) ---
	// 2 royal oak guest beds with crimson & cobalt quilts in the quiet NE & SE corners (clear of all doors & NW Bastion arch)!
	for (int32 b = 0; b < 2; ++b)
	{
		const float BY = (b == 0) ? 42.8f : 56.2f;
		B.AddBoxRaw(EMatSlot::DarkTimber, -42.0f, -38.0f, BY - 1.15f, BY + 1.15f, Floor2Z, Floor2Z + 0.72f, true);
		B.AddBoxRaw(b == 0 ? EMatSlot::BannerRed : EMatSlot::BannerBlue, -41.8f, -38.2f, BY - 0.98f, BY + 0.98f, Floor2Z + 0.72f, Floor2Z + 0.86f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, -38.25f, -37.95f, BY - 1.15f, BY + 1.15f, Floor2Z + 0.72f, Floor2Z + 1.65f, true);
	}
	AddF2OakTable(-54.0f, 42.6f, 3.2f, 1.3f);
	AddF2Bookcase(-57.6f, -56.7f, 55.4f, 58.0f);
	for (float VX : { -53.5f, -46.5f, -39.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, VX - 0.34f, VX + 0.34f, 40.52f, Q3InMaxY - 0.02f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// --- 8.96F. F2 Q3 Upper Crown Hall (X in [-33.5, -1.5], Y in [40.5, 58.5]) ---
	// Open carved stone balustrades safeguarding the Q3 Floor-1->Floor-2 stairwell opening (X in [-28.0, -21.8], Y in [40.5, 42.7])!
	B.AddBox(EMatSlot::RailStone, -28.38f, -21.8f, 42.7f, 43.08f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBox(EMatSlot::RailStone, -28.38f, -28.0f, 40.5f, 42.7f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, -22.12f, -21.62f, 42.64f, 43.14f, Floor2Z, Floor2Z + 1.32f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, -28.46f, -27.94f, 42.64f, 43.14f, Floor2Z, Floor2Z + 1.32f, true);
	// Raised Royal Stone Crown Dais (X in [-24.0, -11.0], Y in [53.5, 58.48], Z = 6.0..6.6 m)!
	B.AddBox(EMatSlot::TrimStone, -24.0f, -11.0f, 53.5f, Q3InMaxY - 0.02f, Floor2Z, Floor2CrownDaisZ, true, false, true);
	// Grand medieval carved stone & gilded oak High Crown Council Seat beneath the North Triple Lancet!
	B.AddBox(EMatSlot::DarkStone, -19.8f, -15.2f, 55.6f, 57.5f, Floor2CrownDaisZ, Floor2CrownDaisZ + 0.85f, true);
	B.AddBox(EMatSlot::DarkTimber, -19.8f, -15.2f, 56.9f, 57.6f, Floor2CrownDaisZ + 0.85f, Floor2CrownDaisZ + 3.05f, true);
	B.AddBox(EMatSlot::Gold, -19.9f, -15.1f, 56.85f, 57.65f, Floor2CrownDaisZ + 3.05f, Floor2CrownDaisZ + 3.30f, false);
	B.AddBox(EMatSlot::Gold, -18.8f, -16.2f, 56.78f, 56.90f, Floor2CrownDaisZ + 1.25f, Floor2CrownDaisZ + 2.75f, false);
	// Twin colonnade aisles framing the axial avenue to the Crown Dais + Gothic transverse arches + banners!
	for (float TY : { 46.5f, 51.0f })
	{
		B.AddStoneColumn(-23.2f, TY, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddStoneColumn(-11.8f, TY, Floor2Z, Floor2GrandCeilingZ, 0.52f);
		B.AddPointedArchSpandrel(EMatSlot::TrimStone, true, TY - 0.36f, TY + 0.36f, -22.6f, -12.4f,
			Floor2Z + 3.85f, Floor2Z + 5.25f, Floor2GrandCeilingZ - 0.02f, false, 10);
	}
	B.AddBanner(EMatSlot::BannerRed, -24.4f, Q3InMaxY - 0.04f, Floor2Z + 4.85f, 1.15f, 2.75f, FVector2D(0.f, -1.f));
	B.AddBanner(EMatSlot::BannerBlue, -10.6f, Q3InMaxY - 0.04f, Floor2Z + 4.85f, 1.15f, 2.75f, FVector2D(0.f, -1.f));
	B.AddBanner(EMatSlot::BannerRed, -1.54f, 43.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, -1.54f, 56.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));

	// =========================================================================
	// 8.97. FLOOR 2 - QUARTER 4 ROOM DETAILS (+3,600 m^2 -> COMPLETE 14,400 m^2 Floor 2!)
	//       Upper Armorsmith's Gallery, Upper Steward's Pantry, Grand Upper Colonnade,
	//       Royal Portrait Gallery, High Command Council Hall (OPEN Q4 stairwell!) & NE Watch Command!
	// =========================================================================

	// --- 8.97A. F2 Q4 Upper Armorsmith's Gallery (X in [0.0, 30.0], Y in [0.0, 19.5]) ---
	// Towering central medieval stone chimney flue rising above Floor 1's Grand Forge, with a blazing south hearth at (15.0, 8.2)!
	{
		B.AddBox(EMatSlot::DarkStone, 12.8f, 17.2f, 7.6f, 11.6f, Floor2Z, Floor2Z + 0.26f, true);
		B.AddBox(EMatSlot::BrickHearth, 13.0f, 14.0f, 7.8f, 11.4f, Floor2Z + 0.26f, Floor2Z + 2.65f, true);
		B.AddBox(EMatSlot::BrickHearth, 16.0f, 17.0f, 7.8f, 11.4f, Floor2Z + 0.26f, Floor2Z + 2.65f, true);
		B.AddBox(EMatSlot::BrickHearth, 14.0f, 16.0f, 9.0f, 11.4f, Floor2Z + 0.26f, Floor2Z + 2.65f, true);
		B.AddBox(EMatSlot::BrickHearth, 13.0f, 17.0f, 8.0f, 11.4f, Floor2Z + 2.65f, Floor2GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, 12.7f, 17.3f, 7.6f, 11.7f, Floor2Z + 2.55f, Floor2Z + 2.86f, false);
		B.AddBoxRaw(EMatSlot::EmberGlow, 14.1f, 15.9f, 7.9f, 8.9f, Floor2Z + 0.26f, Floor2Z + 0.46f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, 14.2f, 15.8f, 8.0f, 8.7f, Floor2Z + 0.46f, Floor2Z + 0.70f, false);
	}
	// 4 hall columns (clear of braziers at (7.5, 14.5) & (22.5, 14.5)!), armor tables, oak supply crates & ceiling trusses!
	B.AddStoneColumn(6.0f, 5.5f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
	B.AddStoneColumn(24.0f, 5.5f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
	B.AddStoneColumn(11.0f, 15.5f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
	B.AddStoneColumn(19.0f, 15.5f, Floor2Z, Floor2GrandCeilingZ, 0.50f);
	AddF2OakTable(6.5f, 2.2f, 4.4f, 1.4f);
	AddF2OakTable(23.5f, 2.2f, 4.4f, 1.4f);
	B.AddBoxRaw(EMatSlot::DarkTimber, 2.0f, 4.2f, 16.5f, 18.5f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 25.8f, 28.0f, 16.5f, 18.5f, Floor2Z, Floor2Z + 1.05f, true);
	for (float FX : { 7.5f, 22.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, FX - 0.26f, FX + 0.26f, 0.02f, 19.48f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}
	B.AddBanner(EMatSlot::BannerRed, 29.96f, 14.5f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));

	// --- 8.97B. F2 Q4 Upper Steward's Pantry (X in [31.0, 58.5], Y in [0.0, 19.5]) ---
	B.AddPrism(EMatSlot::DarkStone, 45.0f, 10.0f, 1.85f, Floor2Z, Floor2Z + 0.24f, 8, true);
	for (float PX : { 37.5f, 52.5f })
	{
		for (float PY : { 4.2f, 15.8f })
		{
			AddF2OakTable(PX, PY, 4.0f, 1.45f);
			B.AddPrism(EMatSlot::DarkTimber, PX - 1.1f, PY, 0.42f, Floor2Z + 0.96f, Floor2Z + 1.78f, 8, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, PX + 0.35f, PX + 1.45f, PY - 0.48f, PY + 0.48f, Floor2Z + 0.96f, Floor2Z + 1.64f, true);
		}
	}
	AddF2Bookcase(57.5f, 58.35f, 2.2f, 7.2f);
	AddF2Bookcase(57.5f, 58.35f, 12.8f, 17.8f);
	for (float VX : { 36.5f, 45.0f, 53.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, VX - 0.34f, VX + 0.34f, 0.02f, 19.48f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// --- 8.97C. F2 Q4 Grand Upper Colonnade (X in [0.0, 32.0], Y in [20.5, 39.5]) ---
	// 10 soaring octagonal stone columns straddling the 4 bay braziers + pointed Gothic arches + grand medieval feasting table!
	for (float PX : { 4.8f, 11.2f, 16.5f, 21.8f, 27.5f })
	{
		B.AddStoneColumn(PX, 25.0f, Floor2Z, Floor2GrandCeilingZ, 0.54f, true);
		B.AddStoneColumn(PX, 35.0f, Floor2Z, Floor2GrandCeilingZ, 0.54f, true);
		B.AddPointedArchSpandrel(EMatSlot::TrimStone, false, PX - 0.36f, PX + 0.36f, 25.6f, 34.4f,
			Floor2Z + 3.65f, Floor2Z + 5.25f, Floor2GrandCeilingZ - 0.02f, false, 10);
	}
	AddF2OakTable(16.5f, 30.0f, 9.0f, 2.2f);
	B.AddBoxRaw(EMatSlot::DarkTimber, 12.2f, 20.8f, 27.8f, 28.4f, Floor2Z, Floor2Z + 0.50f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 12.2f, 20.8f, 31.6f, 32.2f, Floor2Z, Floor2Z + 0.50f, true);
	B.AddBanner(EMatSlot::BannerBlue, 31.96f, 34.5f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));

	// --- 8.97D. F2 Q4 Royal Portrait & Banner Gallery (X in [33.0, 58.5], Y in [20.5, 39.5]) ---
	// 4 oak & gold-trimmed royal treasure chests on stone plinths + stone gallery benches + heraldic banners + beams!
	for (float RX : { 38.5f, 52.5f })
	{
		for (float RY : { 24.5f, 35.5f })
		{
			B.AddBoxRaw(EMatSlot::DarkStone, RX - 0.95f, RX + 0.95f, RY - 0.65f, RY + 0.65f, Floor2Z, Floor2Z + 0.28f, true);
			B.AddBoxRaw(EMatSlot::DarkTimber, RX - 0.78f, RX + 0.78f, RY - 0.48f, RY + 0.48f, Floor2Z + 0.28f, Floor2Z + 0.98f, true);
			B.AddBoxRaw(EMatSlot::Gold, RX - 0.82f, RX + 0.82f, RY - 0.52f, RY + 0.52f, Floor2Z + 0.90f, Floor2Z + 1.04f, false);
		}
	}
	B.AddBoxRaw(EMatSlot::TrimStone, 49.0f, 55.0f, 20.8f, 21.8f, Floor2Z, Floor2Z + 0.55f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, 49.0f, 55.0f, 38.2f, 39.2f, Floor2Z, Floor2Z + 0.55f, true);
	B.AddBanner(EMatSlot::BannerRed, 33.04f, 22.8f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, 33.04f, 37.2f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, InMaxX - 0.04f, 23.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, InMaxX - 0.04f, 37.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));
	for (float BX : { 39.5f, 45.5f, 51.5f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, BX - 0.26f, BX + 0.26f, 20.52f, 39.48f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}

	// --- 8.97E. F2 Q4 High Command Council Hall (X in [0.0, 33.0], Y in [40.5, 58.5]) ---
	// Open carved stone balustrades safeguarding the Q4 Floor-1->Floor-2 stairwell opening (X in [6.0, 12.2], Y in [40.5, 42.7])!
	B.AddBox(EMatSlot::RailStone, 5.62f, 12.2f, 42.7f, 43.08f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBox(EMatSlot::RailStone, 5.62f, 6.0f, 40.5f, 42.7f, Floor2Z, Floor2Z + 1.05f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, 11.88f, 12.38f, 42.64f, 43.14f, Floor2Z, Floor2Z + 1.32f, true);
	B.AddBoxRaw(EMatSlot::TrimStone, 5.54f, 6.06f, 42.64f, 43.14f, Floor2Z, Floor2Z + 1.32f, true);
	// Roaring North Red Field-Stone Fireplace directly above Floor 1's War Room hearth (X in [24.2, 29.8], Y in [56.6, 58.48])!
	{
		B.AddBox(EMatSlot::BrickHearth, 24.2f, 25.3f, 56.6f, Q3InMaxY - 0.02f, Floor2Z, Floor2Z + 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, 28.7f, 29.8f, 56.6f, Q3InMaxY - 0.02f, Floor2Z, Floor2Z + 2.75f, true);
		B.AddBox(EMatSlot::BrickHearth, 24.2f, 29.8f, 56.6f, Q3InMaxY - 0.02f, Floor2Z + 2.75f, Floor2GrandCeilingZ, true);
		B.AddBox(EMatSlot::TrimStone, 24.0f, 30.0f, 56.35f, Q3InMaxY - 0.02f, Floor2Z + 2.65f, Floor2Z + 2.98f, false);
		B.AddBox(EMatSlot::DarkStone, 24.17f, 29.83f, 56.2f, Q3InMaxY - 0.02f, Floor2Z, Floor2Z + 0.25f, true);
		B.AddBoxRaw(EMatSlot::EmberGlow, 25.4f, 28.6f, 56.9f, 58.1f, Floor2Z + 0.25f, Floor2Z + 0.44f, false);
		B.AddBoxRaw(EMatSlot::DarkTimber, 25.6f, 28.4f, 57.1f, 57.9f, Floor2Z + 0.44f, Floor2Z + 0.70f, false);
	}
	// Grand carved oak & gilded-stone High Council Strategy Table at (17.0, 50.0) + benches + oak ceiling trusses + banners!
	AddF2OakTable(17.0f, 50.0f, 6.4f, 3.0f);
	B.AddBoxRaw(EMatSlot::TrimStone, 14.3f, 19.7f, 48.9f, 51.1f, Floor2Z + 0.96f, Floor2Z + 1.04f, false);
	B.AddBoxRaw(EMatSlot::Gold, 15.6f, 18.4f, 49.4f, 50.6f, Floor2Z + 1.04f, Floor2Z + 1.12f, false);
	B.AddBoxRaw(EMatSlot::DarkTimber, 14.0f, 20.0f, 47.4f, 48.0f, Floor2Z, Floor2Z + 0.52f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 14.0f, 20.0f, 52.0f, 52.6f, Floor2Z, Floor2Z + 0.52f, true);
	for (float BX : { 9.0f, 17.0f, 25.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkTimber, BX - 0.26f, BX + 0.26f, 40.52f, Q3InMaxY - 0.02f, Floor2GrandCeilingZ - 0.44f, Floor2GrandCeilingZ - 0.02f, false);
	}
	B.AddBanner(EMatSlot::BannerRed, 0.04f, 43.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerBlue, 0.04f, 56.0f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(1.f, 0.f));
	B.AddBanner(EMatSlot::BannerRed, 32.96f, 53.5f, Floor2Z + 4.45f, 1.05f, 2.55f, FVector2D(-1.f, 0.f));

	// --- 8.97F. F2 Q4 NE Watch Command (X in [34.0, 58.5], Y in [40.5, 58.5]) ---
	// Watch commander's oak bedframe & cobalt blanket in NE corner (clear of NE Bastion arch at Y = 50.5!).
	B.AddBoxRaw(EMatSlot::DarkTimber, 53.2f, 57.6f, 55.2f, 57.8f, Floor2Z, Floor2Z + 0.72f, true);
	B.AddBoxRaw(EMatSlot::BannerBlue, 53.4f, 57.4f, 55.4f, 57.6f, Floor2Z + 0.72f, Floor2Z + 0.86f, false);
	B.AddBoxRaw(EMatSlot::DarkTimber, 57.35f, 57.65f, 55.2f, 57.8f, Floor2Z + 0.72f, Floor2Z + 1.65f, true);
	AddF2OakTable(38.0f, 56.2f, 3.4f, 1.4f);
	B.AddBoxRaw(EMatSlot::DarkTimber, 35.2f, 37.6f, 41.4f, 43.6f, Floor2Z, Floor2Z + 1.10f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 54.8f, 57.4f, 41.4f, 43.6f, Floor2Z, Floor2Z + 1.10f, true);
	B.AddBoxRaw(EMatSlot::DarkTimber, 55.2f, 57.0f, 41.8f, 43.2f, Floor2Z + 1.10f, Floor2Z + 1.95f, true);
	for (float VX : { 39.5f, 46.0f, 53.0f })
	{
		B.AddBoxRaw(EMatSlot::DarkStone, VX - 0.34f, VX + 0.34f, 40.52f, Q3InMaxY - 0.02f, F2SouthCeil - 0.42f, F2SouthCeil - 0.01f, false);
	}

	// =========================================================================
	// 9. WALL TORCH SCONCES, IRON BRAZIER BOWLS & GLOWING EMBER CORES
	// =========================================================================
	for (const FTorchSpec& T : Torches())
	{
		if (T.Kind == ETorchKind::WallSconce)
		{
			// Heavy wrought-iron wall mounting plate, angled arm, iron cup & burning wooden torch handle + ember tip!
			const FVector2D Out = T.WallOut.GetSafeNormal();
			const FVector2D WallPt(T.PosM.X - Out.X * 0.34f, T.PosM.Y - Out.Y * 0.34f);
			// Wall mount backplate (slightly proud of wall).
			B.AddBoxRaw(EMatSlot::Iron,
				WallPt.X + Out.X * 0.02f - 0.07f, WallPt.X + Out.X * 0.02f + 0.07f,
				WallPt.Y + Out.Y * 0.02f - 0.07f, WallPt.Y + Out.Y * 0.02f + 0.07f,
				T.PosM.Z - 0.56f, T.PosM.Z - 0.24f, false);
			// Iron bracket arm extending out to torch shaft (thinner than the shaft: as thick as that, the two flickered).
			constexpr float ArmHalf = 0.028f;
			B.AddBoxRaw(EMatSlot::Iron,
				FMath::Min(WallPt.X, T.PosM.X) - ArmHalf, FMath::Max(WallPt.X, T.PosM.X) + ArmHalf,
				FMath::Min(WallPt.Y, T.PosM.Y) - ArmHalf, FMath::Max(WallPt.Y, T.PosM.Y) + ArmHalf,
				T.PosM.Z - 0.42f, T.PosM.Z - 0.34f, false);
			// Torch handle + iron fire cup + glowing ember crown!
			B.AddPrism(EMatSlot::DarkTimber, T.PosM.X, T.PosM.Y, 0.055f, T.PosM.Z - 0.62f, T.PosM.Z - 0.08f, 6, false, true, true);
			B.AddPrism(EMatSlot::Iron, T.PosM.X, T.PosM.Y, 0.13f, T.PosM.Z - 0.14f, T.PosM.Z + 0.02f, 6, false, true, true);
			B.AddPrism(EMatSlot::EmberGlow, T.PosM.X, T.PosM.Y, 0.09f, T.PosM.Z + 0.02f, T.PosM.Z + 0.10f, 6, false, true, false);
		}
		else if (T.Kind == ETorchKind::Brazier)
		{
			// Heavy medieval wrought-iron tripod/pedestal brazier bowl with glowing orange-red coal bed!
			const float BaseZ = T.PosM.Z - 1.25f;
			const float S = FMath::Clamp(T.FlameScale, 1.0f, 1.8f);
			B.AddPrism(EMatSlot::DarkStone, T.PosM.X, T.PosM.Y, 0.58f * S, BaseZ, BaseZ + 0.22f, 8, true, true, true);
			B.AddPrism(EMatSlot::Iron, T.PosM.X, T.PosM.Y, 0.24f * S, BaseZ + 0.22f, BaseZ + 0.92f, 6, true, false, false);
			B.AddPrism(EMatSlot::Iron, T.PosM.X, T.PosM.Y, 0.54f * S, BaseZ + 0.92f, BaseZ + 1.26f, 8, true, true, true);
			B.AddPrism(EMatSlot::EmberGlow, T.PosM.X, T.PosM.Y, 0.42f * S, BaseZ + 1.26f, BaseZ + 1.36f, 8, false, true, false);
		}
	}

	// =========================================================================
	// 10. COMMIT ALL 15 x 15 m CHUNKS TO CHANNEL-1 PROCEDURAL MESHES
	// =========================================================================
	int32 ChunkIndex = 0;
	for (TPair<FChunkKey, FMeshBucket>& Pair : B.Buckets)
	{
		FMeshBucket& Mesh = Pair.Value;
		if (Mesh.V.Num() == 0 || Mesh.T.Num() == 0)
		{
			continue;
		}
		const FChunkKey& Key = Pair.Key;
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this,
			*FString::Printf(TEXT("BC_Chunk_%d"), ChunkIndex++), RF_Transient);
		PM->SetupAttachment(Root);
		PM->SetMobility(EComponentMobility::Static);
		PM->bUseAsyncCooking = false;
		PM->SetCastShadow(false);
		// Default lighting channel 0: UE 5.9 Mobile ES3.1 forward movable point lights illuminate channel 0 cleanly!
		PM->SetLightingChannels(true, false, false);
		if (Key.bCollide)
		{
			PM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			PM->SetCollisionObjectType(ECC_WorldStatic);
			PM->SetCollisionResponseToAllChannels(ECR_Block);
		}
		else
		{
			PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		PM->CreateMeshSection(0, Mesh.V, Mesh.T, Mesh.N, Mesh.UV, TArray<FColor>(), TArray<FProcMeshTangent>(), Key.bCollide);
		if (UMaterialInterface* Mat = Mats[int32(Key.Slot)])
		{
			PM->SetMaterial(0, Mat);
		}
		PM->RegisterComponent();
		Generated.Add(PM);
	}

	// =========================================================================
	// 11. REAL ANIMATED M_FLAME TORCHES & DYNAMIC 12-LIGHT MOBILE FLICKER POOL
	//     (Atmospheric depth comes from real ExponentialHeightFog + warm torchlight pools rather than bright white dust cards!)
	// =========================================================================
	// Nobody gets over the curbs into the cistern's four pools: down in there one could neither get out again nor be got at.
	if (CubeMesh)
	{
		UInstancedStaticMeshComponent* Pools = NewObject<UInstancedStaticMeshComponent>(this, TEXT("BigCastlePoolGuard"), RF_Transient);
		Pools->SetupAttachment(Root);
		Pools->SetStaticMesh(CubeMesh);
		Pools->SetMobility(EComponentMobility::Static);
		Pools->SetCollisionObjectType(ECC_WorldStatic);
		Pools->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Pools->SetCollisionResponseToAllChannels(ECR_Ignore);
		Pools->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block); // (shots, arrows and grenades fly on)
		Pools->SetVisibility(false);
		Pools->SetHiddenInGame(true);
		Pools->SetCastShadow(false);
		Pools->RegisterComponent();
		Generated.Add(Pools);
		for (const FVector2D& C : { FVector2D(8.85f, -51.75f), FVector2D(21.15f, -51.75f), FVector2D(8.85f, -43.25f), FVector2D(21.15f, -43.25f) })
		{
			Pools->AddInstance(FTransform(FQuat::Identity, Origin + FVector(C.X, C.Y, 2.f) * 100.f, FVector(7.7f, 4.5f, 7.f)), true);
		}
	}

	BigCastleTorches = NewObject<UBigCastleTorchesComponent>(this, TEXT("BigCastleTorches"), RF_Transient);
	BigCastleTorches->SetupAttachment(Root);
	BigCastleTorches->RegisterComponent();
	BigCastleTorches->Setup(Origin, Torches());
	Generated.Add(BigCastleTorches);

	// =========================================================================
	// 12. MIDNIGHT FOG & DARK SKY OUTSIDE ARROW SLITS
	// =========================================================================
	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>())
	{
		Fog->SetVisibility(true);
		Fog->SetRelativeLocation(FVector(0.f, 0.f, 300.f));
		// Mysterious dark blue-slate RTCW depth fog starting at 14 m so vast 120 m corridors fade ominously into shadow!
		Fog->SetFogDensity(0.0085f);
		Fog->SetFogHeightFalloff(0.09f);
		Fog->SetFogMaxOpacity(0.84f);
		Fog->SetStartDistance(1400.f);
		Fog->SetFogInscatteringColor(FLinearColor(0.025f, 0.036f, 0.065f));
		Fog->MarkRenderStateDirty();
	}
}
