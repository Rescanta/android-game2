// The tutorial's surroundings: a meadow with something else to see in every direction, so that turning round (180) and aiming show where one looks.
// In front (where the player looks at the start) an autumn wood, behind a ruined stone gate among spruces, on the right the old tree among
// green trees and mossy boulders, on the left blossoming trees. The middle is left open for walking and for the targets.

#include "World/LakeWorld.h"

#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "World/TreeColours.h"

namespace TutorialSceneryLocal
{
	constexpr float CM = 100.f;
	using EColour = FTreeColours::EColour;
	using EKind = FTreeColours::EKind;

	struct FTreeSpot
	{
		FVector2D XY;
		EKind Kind;
		EColour Colour;
	};
	/** Metres from the middle: X = ahead at the start, Y = to the right. */
	const FTreeSpot Spots[] = {
		// ahead: autumn
		{ { 31.f, -15.f }, EKind::Leafy, EColour::Gold }, { { 37.f, 9.f }, EKind::Leafy, EColour::Orange }, { { 28.f, 20.f }, EKind::Twisted, EColour::MapleRed },
		{ { 46.f, -5.f }, EKind::Twisted, EColour::Gold }, { { 50.f, 17.f }, EKind::Leafy, EColour::MapleRed }, { { 48.f, -24.f }, EKind::Leafy, EColour::Orange },
		// behind: spruces round the gate
		{ { -27.f, 19.f }, EKind::Pine, EColour::Green }, { { -36.f, 21.f }, EKind::Pine, EColour::Green }, { { -29.f, -20.f }, EKind::Pine, EColour::Green },
		{ { -42.f, -17.f }, EKind::Pine, EColour::Green }, { { -47.f, 8.f }, EKind::Pine, EColour::Green }, { { -49.f, -4.f }, EKind::Pine, EColour::Green },
		// right: green (the old tree stands among them)
		{ { 17.f, 38.f }, EKind::Leafy, EColour::Green }, { { -15.f, 40.f }, EKind::Leafy, EColour::DeepGreen }, { { 2.f, 48.f }, EKind::Leafy, EColour::Green },
		// left: blossoms
		{ { -12.f, -27.f }, EKind::Twisted, EColour::PinkWhite }, { { 6.f, -31.f }, EKind::Twisted, EColour::PinkWhite }, { { 19.f, -40.f }, EKind::Twisted, EColour::PinkWhite },
		{ { -4.f, -45.f }, EKind::Twisted, EColour::PinkWhite }, { { -22.f, -43.f }, EKind::Leafy, EColour::PinkWhite },
	};
	const FVector2D OldTreeAt(3.f, 27.f);
	/** Mossy boulders (X, Y, size). */
	const FVector Boulders[] = { { 9.f, 25.f, 1.7f }, { 10.5f, 27.f, 1.2f }, { -4.f, 23.5f, 1.4f }, { 24.f, -9.f, 1.3f }, { -23.f, 12.f, 1.6f }, { -24.5f, -13.f, 1.5f }, { -5.f, -23.f, 1.4f }, { 12.f, -25.f, 1.8f } };

	/** The ruined gate: blocks of wall from the ground up (X0, X1, Y0, Y1, Z0, Z1), broken off at different heights. */
	struct FBlock { float X0, X1, Y0, Y1, Z0, Z1; };
	const FBlock Ruin[] = {
		{ -36.f, -31.5f, 2.2f, 6.7f, -0.3f, 8.5f }, { -36.f, -31.5f, -6.7f, -2.2f, -0.3f, 6.f }, // two towers
		{ -35.f, -32.5f, -2.2f, 2.2f, 4.f, 5.6f },                                                // over the gateway
		{ -36.f, -34.9f, 2.2f, 3.3f, 8.5f, 9.4f }, { -32.6f, -31.5f, 2.2f, 3.3f, 8.5f, 9.4f }, { -32.6f, -31.5f, 5.6f, 6.7f, 8.5f, 9.4f }, // battlements
		{ -36.f, -33.6f, -6.7f, -4.4f, 6.f, 7.2f },                                               // what is left of the lower tower's top
		{ -34.5f, -33.f, 6.7f, 10.f, -0.3f, 3.6f }, { -34.5f, -33.f, 10.f, 13.f, -0.3f, 2.1f },   // walls falling away on both sides
		{ -34.5f, -33.f, -9.6f, -6.7f, -0.3f, 2.7f }, { -34.5f, -33.f, -14.f, -11.6f, -0.3f, 1.3f },
	};
}

bool ALakeWorld::IsInTutorialRuin(const FVector2D& P)
{
	for (const TutorialSceneryLocal::FBlock& B : TutorialSceneryLocal::Ruin)
	{
		if (B.Z0 < 0.f && P.X > B.X0 - 0.3f && P.X < B.X1 + 0.3f && P.Y > B.Y0 - 0.3f && P.Y < B.Y1 + 0.3f)
		{
			return true;
		}
	}
	return false;
}

void ALakeWorld::BuildTutorialScenery()
{
	using namespace TutorialSceneryLocal;
	TreeSwap = nullptr;
	FRandomStream Rng(Seed + 97);

	// ---- trees
	if (TrunkMesh && NiceLeafy.Num() > 0 && NicePine.Num() > 0 && NiceTwisted.Num() > 0 && MatNiceBark && MatNiceLeaves)
	{
		TMap<UStaticMesh*, TArray<FTransform>> Trees;
		TMap<const UStaticMesh*, TArray<FLinearColor>> Colours;
		TArray<FTransform> Trunks;
		TArray<FVector2D> Taken;
		auto AddTree = [&](const FTreeSpot& Spot)
		{
			const TArray<TObjectPtr<UStaticMesh>>& Pool = Spot.Kind == EKind::Leafy ? NiceLeafy : (Spot.Kind == EKind::Twisted ? NiceTwisted : NicePine);
			UStaticMesh* Mesh = Pool[Rng.RandRange(0, Pool.Num() - 1)];
			// (sizes and trunks as on the Lake: BuildVegetation)
			const float Scale = Spot.Kind == EKind::Leafy ? Rng.FRandRange(1.f, 1.45f) : (Spot.Kind == EKind::Twisted ? Rng.FRandRange(0.5f, 0.65f) : Rng.FRandRange(1.3f, 1.8f));
			const float Trunk = (Spot.Kind == EKind::Leafy ? 0.4f : (Spot.Kind == EKind::Twisted ? 0.95f : 0.3f)) * Scale;
			const FTransform T(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), GroundPoint(Spot.XY, -0.1f), FVector(Scale));
			Trees.FindOrAdd(Mesh).Add(T);
			Colours.FindOrAdd(Mesh).Add(FTreeColours::InstanceData(Spot.Colour, Spot.Kind));
			Trunks.Add(FTransform(T.GetRotation(), T.GetLocation(), FVector(Trunk, Trunk, 3.f)));
			AddTreeShadow(*Mesh, T, Spot.Kind == EKind::Pine, false);
			Taken.Add(Spot.XY);
		};
		for (const FTreeSpot& Spot : Spots)
		{
			AddTree(Spot);
		}
		// A wood all round past the invisible wall, each side like the trees in front of it.
		for (int32 Try = 0; Try < 2000 && Taken.Num() < UE_ARRAY_COUNT(Spots) + 110; ++Try)
		{
			const FVector2D P(Rng.FRandRange(-98.f, 98.f), Rng.FRandRange(-98.f, 98.f));
			if (Terrain.DistanceInsideBoundary(P.X, P.Y) > -3.f || Taken.ContainsByPredicate([&P](const FVector2D& Q) { return FVector2D::DistSquared(P, Q) < FMath::Square(7.f); }))
			{
				continue;
			}
			const float Roll = Rng.FRand();
			const bool bAhead = FMath::Abs(P.X) >= FMath::Abs(P.Y);
			if (bAhead && P.X > 0.f)
			{
				AddTree({ P, Roll < 0.3f ? EKind::Twisted : EKind::Leafy, Roll < 0.1f || Roll > 0.75f ? EColour::MapleRed : Roll < 0.5f ? EColour::Gold : EColour::Orange });
			}
			else if (bAhead)
			{
				AddTree({ P, EKind::Pine, EColour::Green });
			}
			else if (P.Y > 0.f)
			{
				AddTree({ P, EKind::Leafy, Roll < 0.5f ? EColour::Green : EColour::DeepGreen });
			}
			else
			{
				AddTree({ P, Roll < 0.6f ? EKind::Twisted : EKind::Leafy, Roll < 0.8f ? EColour::PinkWhite : EColour::Green });
			}
		}
		UStaticMesh* OldTree = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/OldTree/SM_OldTree.SM_OldTree"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (OldTree)
		{
			const FTransform T(FRotator(0.f, 200.f, 0.f), GroundPoint(OldTreeAt));
			Trees.FindOrAdd(OldTree).Add(T);
			Trunks.Add(FTransform(T.GetRotation(), T.GetLocation(), FVector(0.8f, 0.8f, 3.f)));
			AddTreeShadow(*OldTree, T, false, true);
		}
		PlaceTrees(Trees, Colours, Trunks, OldTree);
	}

	// ---- mossy boulders, solid by a box like all stones
	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boulder/SM_Boulder_%d.SM_Boulder_%d"), Kind, Kind), nullptr, LOAD_NoWarn | LOAD_Quiet);
		TArray<FTransform> Stones;
		for (int32 i = Kind; Mesh && i < UE_ARRAY_COUNT(Boulders); i += 2)
		{
			const FVector& B = Boulders[i];
			const FTransform T(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), GroundPoint(FVector2D(B), -0.05f), FVector(B.Z));
			Stones.Add(T);
			Generated.Add(MakeStoneCollider(this, Root, Mesh, T, false));
			ShadowCasters.Add(FShadowCaster::MakeBlob(FVector2D(B), 0.5f * B.Z, 0.f, 0.75f * B.Z, 0.55f));
		}
		if (Mesh)
		{
			MakeFoliage(Mesh, Mesh->GetMaterial(0), false, false, 0.f)->AddInstances(Stones, false, true, false);
		}
	}

	// ---- the ruined gate
	if (CubeMesh && MatCastleStone)
	{
		UInstancedStaticMeshComponent* Walls = MakeFoliage(CubeMesh, MatCastleStone, true, false, 0.f);
		Walls->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		const FVector O = GetActorLocation() + FVector(0.f, 0.f, FLakeTerrain::ArenaGround * CM);
		for (const FBlock& B : Ruin)
		{
			const FVector Min(B.X0, B.Y0, B.Z0), Max(B.X1, B.Y1, B.Z1);
			Walls->AddInstance(FTransform(FQuat::Identity, O + (Min + Max) * 0.5f * CM, Max - Min), true);
			if (B.Z0 < 0.f)
			{
				ShadowCasters.Add(FShadowCaster::MakeBox(FVector2D(Min + Max) * 0.5f, FVector2D(Max - Min) * 0.5f, 0.f, B.Z1, 0.6f));
			}
		}
	}
}
