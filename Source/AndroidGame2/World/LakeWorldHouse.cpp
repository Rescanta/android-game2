// The two-storey dark red brick house behind the yard. Built from boxes (batched per material), walkable inside:
// open doorway facing the lake, glazed windows, stairs to the upper floor, an upper-floor partition, gable roof.

#include "World/LakeWorld.h"

#include "Components/PointLightComponent.h"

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
		bool bWindow;
	};
}

void ALakeWorld::BuildHouse()
{
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();
	const FVector2D HouseL = FLakeTerrain::HouseLocal();
	const float W = FLakeTerrain::HouseWidth;
	const float D = FLakeTerrain::HouseDepth;
	const float HalfW = W * 0.5f;
	const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(Yard.YawDegrees()));

	// Sit the house on the highest ground under its footprint; the concrete plinth hides the rest.
	float BaseZ = -1000.f;
	for (float X : { -HalfW, 0.f, HalfW })
	{
		for (float Y : { 0.f, D * 0.5f, D })
		{
			const FVector2D P = Yard.ToWorld(HouseL.X + X, HouseL.Y + Y);
			BaseZ = FMath::Max(BaseZ, Terrain.Height(P.X, P.Y));
		}
	}

	// House-local box: X across the front (-HalfW..HalfW), Y from the front wall (0) to the back (D), Z up from BaseZ.
	auto Box = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1)
	{
		if (X1 - X0 < 0.01f || Y1 - Y0 < 0.01f || Z1 - Z0 < 0.01f)
		{
			return;
		}
		const FVector2D C = Yard.ToWorld(HouseL.X + (X0 + X1) * 0.5f, HouseL.Y + (Y0 + Y1) * 0.5f);
		const FVector Center = GetActorLocation() + FVector(C.X * M, C.Y * M, (BaseZ + (Z0 + Z1) * 0.5f) * M);
		AddBox(Mat, Center, FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * M, Yaw);
	};
	auto RotBox = [&](UMaterialInterface* Mat, const FVector& LocalCenter, const FVector& SizeM, const FQuat& LocalRot)
	{
		const FVector2D C = Yard.ToWorld(HouseL.X + LocalCenter.X, HouseL.Y + LocalCenter.Y);
		const FVector Center = GetActorLocation() + FVector(C.X * M, C.Y * M, (BaseZ + LocalCenter.Z) * M);
		AddBox(Mat, Center, SizeM * M, Yaw * LocalRot);
	};

	// Wall running along X (front/back) or along Y (sides), with openings; Fixed0..Fixed1 is its thickness range.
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
			if (O.bWindow)
			{
				Piece(MatGlass, O.A0, O.A1, Mid - 0.02f, Mid + 0.02f, O.Z0, O.Z1);
				// White frame cross and a concrete sill.
				const float CA = (O.A0 + O.A1) * 0.5f;
				const float CZ = O.Z0 + (O.Z1 - O.Z0) * 0.62f;
				Piece(MatWhitePaint, CA - 0.03f, CA + 0.03f, Mid - 0.05f, Mid + 0.05f, O.Z0, O.Z1);
				Piece(MatWhitePaint, O.A0, O.A1, Mid - 0.05f, Mid + 0.05f, CZ - 0.03f, CZ + 0.03f);
				Piece(MatConcrete, O.A0 - 0.06f, O.A1 + 0.06f, Fixed0 - 0.08f, Fixed1 + 0.08f, O.Z0 - 0.07f, O.Z0);
			}
			Cursor = O.A1;
		}
		Piece(MatBrick, Cursor, A1, Fixed0, Fixed1, Z0, Z1);
	};

	const float T = 0.3f;     // wall thickness
	const float F0 = 0.3f;    // ground floor level
	const float F1 = 3.3f;    // upper floor level
	const float Top = 6.3f;   // top of the walls
	const float Sill0 = F0 + 0.95f, Head0 = F0 + 2.2f;
	const float Sill1 = F1 + 0.95f, Head1 = F1 + 2.2f;

	// Plinth, front step and floors.
	Box(MatConcrete, -HalfW - 0.1f, HalfW + 0.1f, -0.1f, D + 0.1f, -1.6f, F0 - 0.05f);
	Box(MatConcrete, -1.1f, 1.1f, -0.75f, -0.1f, -0.6f, F0 * 0.5f);
	Box(MatWood, -HalfW + T, HalfW - T, T, D - T, F0 - 0.05f, F0);

	// Front wall (faces the lake): doorway in the middle.
	Wall(true, 0.f, T, -HalfW, HalfW, F0, F1, {
		{ -0.6f, 0.6f, F0, F0 + 2.3f, false },
		{ -3.7f, -2.2f, Sill0, Head0, true },
		{ 2.2f, 3.7f, Sill0, Head0, true } });
	Wall(true, 0.f, T, -HalfW, HalfW, F1, Top, {
		{ -3.7f, -2.2f, Sill1, Head1, true },
		{ -0.65f, 0.65f, Sill1, Head1, true },
		{ 2.2f, 3.7f, Sill1, Head1, true } });
	// Back wall.
	Wall(true, D - T, D, -HalfW, HalfW, F0, F1, {
		{ -3.7f, -2.2f, Sill0, Head0, true },
		{ -0.65f, 0.65f, Sill0, Head0, true } });
	Wall(true, D - T, D, -HalfW, HalfW, F1, Top, {
		{ -3.7f, -2.2f, Sill1, Head1, true },
		{ 2.2f, 3.7f, Sill1, Head1, true } });
	// Side walls (between the front and back walls).
	Wall(false, -HalfW, -HalfW + T, T, D - T, F0, F1, { { 3.3f, 4.7f, Sill0, Head0, true } });
	Wall(false, -HalfW, -HalfW + T, T, D - T, F1, Top, { { 3.3f, 4.7f, Sill1, Head1, true } });
	Wall(false, HalfW - T, HalfW, T, D - T, F0, F1, { { 0.9f, 2.1f, Sill0, Head0, true } });
	Wall(false, HalfW - T, HalfW, T, D - T, F1, Top, { { 3.3f, 4.7f, Sill1, Head1, true } });

	// Upper floor with a stairwell along the east wall (X 2.7..4.7, Y 2.4..7.7).
	const float HoleX0 = 2.7f, HoleY0 = 2.4f;
	Box(MatWood, -HalfW + T, HoleX0, T, D - T, F1 - 0.25f, F1);
	Box(MatWood, HoleX0, HalfW - T, T, HoleY0, F1 - 0.25f, F1);
	// Stairs: 16 steps climbing towards the front.
	const int32 Steps = 16;
	const float Run = (D - T - HoleY0) / Steps;
	const float Rise = (F1 - F0) / Steps;
	for (int32 i = 0; i < Steps; ++i)
	{
		const float Y1 = D - T - i * Run;
		Box(MatWood, HoleX0 + 0.05f, HalfW - T - 0.02f, Y1 - Run, Y1, F0, F0 + (i + 1) * Rise);
	}
	// Railing on the open side of the stairwell, upstairs.
	Box(MatWood, HoleX0 - 0.06f, HoleX0 + 0.04f, HoleY0 + 0.9f, D - T, F1, F1 + 1.0f);
	for (float Y = HoleY0 + 0.9f; Y < D - T; Y += 1.1f)
	{
		Box(MatWood, HoleX0 - 0.06f, HoleX0 + 0.04f, Y, Y + 0.08f, F1, F1 + 1.0f);
	}
	// Upper-floor partition with a doorway, and the ceiling.
	Wall(false, -1.1f, -0.95f, T, D - T, F1, Top - 0.1f, { { 3.4f, 4.4f, F1, F1 + 2.2f, false } });
	Box(MatPlaster, -HalfW + T, HalfW - T, T, D - T, Top - 0.12f, Top);

	// A little furniture so the rooms do not feel empty.
	Box(MatWood, -3.4f, -1.8f, 3.6f, 4.6f, F0 + 0.72f, F0 + 0.78f);         // table top
	for (float X : { -3.3f, -1.95f })
	{
		for (float Y : { 3.7f, 4.45f })
		{
			Box(MatWood, X, X + 0.06f, Y, Y + 0.06f, F0, F0 + 0.72f);
		}
	}
	Box(MatWood, -4.6f, -3.0f, 5.4f, 7.6f, F1, F1 + 0.35f);                // bed frame
	Box(MatPlaster, -4.55f, -3.05f, 5.45f, 7.55f, F1 + 0.35f, F1 + 0.55f);  // mattress
	Box(MatBrick, -HalfW + T, -HalfW + T + 0.5f, 5.6f, 7.0f, F0, F0 + 1.1f); // fireplace

	// Gable roof (ridge along X), 35 degrees, 0.5 m overhang all round.
	const float Pitch = FMath::DegreesToRadians(35.f);
	const float Over = 0.5f;
	const float HalfRun = D * 0.5f + Over;
	const float EaveZ = Top - Over * FMath::Tan(Pitch);
	const float RidgeZ = Top + D * 0.5f * FMath::Tan(Pitch);
	const float SlabLen = HalfRun / FMath::Cos(Pitch) + 0.12f;
	// Its drawn shadow (World/ShadowPainter): a box as tall as halfway up the roof.
	ShadowCasters.Add(FShadowCaster::MakeBox(Yard.ToWorld(HouseL.X, HouseL.Y + D * 0.5f), FVector2D(HalfW + Over, D * 0.5f + Over),
		Yard.YawDegrees(), (Top + RidgeZ) * 0.5f, 0.6f));
	const float Thick = 0.2f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Sign = Side == 0 ? 1.f : -1.f; // front slab rises towards +Y, back slab falls
		const float EaveY = Side == 0 ? -Over : D + Over;
		const FVector Eave(0.f, EaveY, EaveZ);
		const FVector Ridge(0.f, D * 0.5f, RidgeZ);
		const FVector Normal(0.f, -Sign * FMath::Sin(Pitch), FMath::Cos(Pitch));
		const FVector Center = (Eave + Ridge) * 0.5f + Normal * (Thick * 0.5f);
		const FQuat Rot(FVector::ForwardVector, Sign * Pitch);
		RotBox(MatRoof, Center, FVector(W + 2.f * Over, SlabLen, Thick), Rot);
	}
	// Gable ends: stepped brick triangles under the roof.
	const int32 GableSteps = 10;
	const float GH = (RidgeZ - Top) / GableSteps;
	for (int32 k = 0; k < GableSteps; ++k)
	{
		const float Z0 = Top + k * GH;
		const float Half = FMath::Max(D * 0.5f - (k + 1.f) * GH / FMath::Tan(Pitch), 0.05f);
		Box(MatBrick, -HalfW, -HalfW + T, D * 0.5f - Half, D * 0.5f + Half, Z0, Z0 + GH);
		Box(MatBrick, HalfW - T, HalfW, D * 0.5f - Half, D * 0.5f + Half, Z0, Z0 + GH);
	}
	// Soft warm light inside each floor (mobile has no bounce light, so rooms would be black otherwise).
	for (float Z : { F0 + 2.4f, F1 + 2.4f })
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		Light->SetupAttachment(Root);
		const FVector2D C = Yard.ToWorld(HouseL.X - 1.f, HouseL.Y + D * 0.5f);
		Light->SetWorldLocation(GetActorLocation() + FVector(C.X * M, C.Y * M, (BaseZ + Z) * M));
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(14.f);
		Light->SetAttenuationRadius(650.f);
		Light->SetLightColor(FLinearColor(1.f, 0.85f, 0.65f));
		Light->SetCastShadows(false);
		Light->RegisterComponent();
		Generated.Add(Light);
	}

	// Chimney above the fireplace side.
	Box(MatBrick, -3.9f, -3.1f, 6.0f, 6.8f, Top - 0.1f, RidgeZ + 1.0f);
	Box(MatConcrete, -4.0f, -3.0f, 5.9f, 6.9f, RidgeZ + 1.0f, RidgeZ + 1.12f);
}
