#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Game/DayCycle.h"
#include "World/GrassField.h"
#include "World/GrassRing.h"
#include "World/FallenTree.h"
#include "EngineUtils.h"
#include "World/TreeColours.h"
#include "World/TreeImpostors.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UnrealType.h"
#include "Components/BoxComponent.h"
#include "Game/GameSettings.h"
#include "World/LakeWorld.h"
#include "Enemy/EnemyCreature.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
	/** A throwaway game world (IsGameWorld() == true) so ALakeWorld builds itself like in the real game. */
	struct FTestGameWorld
	{
		UWorld* World = nullptr;
		FTestGameWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LakeTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FTestGameWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

namespace WorldTestsLocal
{
	bool IsFarTree(const FString& Name) { return Name.StartsWith(TEXT("SM_TreeCard_")) || Name.StartsWith(TEXT("SM_TreeFar_")); }
	bool IsTreeModel(const FString& Name) { return Name.StartsWith(TEXT("SM_QT_")) || Name == TEXT("SM_OldTree"); }
}
using WorldTestsLocal::IsFarTree;
using WorldTestsLocal::IsTreeModel;

/** The footpaths are drawn right up to where the grass tufts begin (FLakeTerrain::PathEdgeMetres): no brown under the grass, no grass photo on the path. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakePathEdgeTest, "AndroidGame2.Lake.PathEdge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakePathEdgeTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	int32 Grass = 0, Path = 0;
	for (float X = -T.HalfX; X < T.HalfX; X += 0.9f)
	{
		for (float Y = -T.HalfY; Y < T.HalfY; Y += 0.9f)
		{
			const FLinearColor W = T.SurfaceWeights(X, Y);
			if (W.R > FLakeTerrain::GrassMaxGravel || W.G == 0.f)
			{
				continue; // the shore, or no path near
			}
			const float Edge = T.PathEdgeMetres(X, Y);
			const bool bTufts = W.B <= FLakeTerrain::GrassMaxDirt;
			bTufts ? ++Grass : ++Path;
			if (bTufts ? Edge > 0.03f : Edge < -0.03f)
			{
				AddError(FString::Printf(TEXT("At %.1f, %.1f: dirt %.2f, but %.2f m inside the path's edge"), X, Y, W.B, Edge));
				return false;
			}
		}
	}
	TestTrue(TEXT("Both sides of the edge looked at"), Grass > 200 && Path > 500);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeGroundCollisionTest, "AndroidGame2.Lake.GroundCollision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakeGroundCollisionTest::RunTest(const FString& Parameters)
{
	FTestGameWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	// Let the physics scene pick up the new bodies, as a few game frames would.
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	const FVector2D Points[] = { T.PlayerSpawnXY(), T.ShorePoint(UE_HALF_PI) + FVector2D(0.f, 15.f), FVector2D(0.f, 0.f) };
	for (const FVector2D& P : Points)
	{
		// The lake centre has no lake bed (only flat water over an invisible floor): checked below.
		const bool bDeepLake = P.IsNearlyZero();
		const FVector Top(P.X * 100.f, P.Y * 100.f, 5000.f);
		const FVector Bottom(P.X * 100.f, P.Y * 100.f, -5000.f);
		const float Expected = Lake->GetGroundZ(FVector2D(Top));

		FHitResult Hit;
		const bool bLine = Test.World->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("Line trace hits the ground at %s"), *P.ToString()), bLine && (bDeepLake || Cast<UProceduralMeshComponent>(Hit.GetComponent()) != nullptr));
		if (bLine)
		{
			TestNearlyEqual(TEXT("Trace hits at the terrain height"), float(Hit.Location.Z), Expected, 60.f);
		}

		// What the character movement does: sweep a capsule down onto the ground.
		FHitResult Sweep;
		const bool bSweep = Test.World->SweepSingleByChannel(Sweep, Top, Bottom, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestTrue(FString::Printf(TEXT("Capsule sweep lands on the ground at %s"), *P.ToString()), bSweep && Sweep.Location.Z > Expected);
	}

	// The pier's deck: one solid box (real gaps between boards made a moire on the phone), walkable from end to end.
	{
		const FVector2D Shore = T.ShorePoint(T.YardAngle + FLakeTerrain::PierAngleOffset);
		const FVector2D In = T.InlandNormal(Shore.X, Shore.Y);
		const FVector2D Along(In.Y, -In.X);
		int32 Missed = 0;
		for (float D = 0.1f; D < FLakeTerrain::PierLengthMetres - 0.1f; D += 0.05f)
		{
			const FVector2D P = Shore + In * (FLakeTerrain::PierInlandMetres - D) + Along * 0.4f;
			for (const bool bComplex : { false, true })
			{
				FHitResult Hit;
				FCollisionQueryParams Q;
				Q.bTraceComplex = bComplex;
				const float DeckTop = (FLakeTerrain::PierDeckZMetres + 0.025f) * 100.f;
				const bool bHit = Test.World->LineTraceSingleByChannel(Hit, FVector(P.X * 100.f, P.Y * 100.f, DeckTop + 100.f), FVector(P.X * 100.f, P.Y * 100.f, DeckTop - 300.f), ECC_Visibility, Q);
				Missed += bHit && Hit.Location.Z > DeckTop - 1.f ? 0 : 1;
			}
		}
		TestEqual(TEXT("The pier's deck has no holes"), Missed, 0);
	}

	// Phone performance budget: the dense forest is one mesh, not thousands of tree instances.
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Lake->GetComponents(ISMs);
	// Close-up detail (grass, tree/forest-edge detail) is only drawn within ALakeWorld::NearDetailMetres, so it's
	// budgeted separately: it must have a cull distance of at most that.
	int32 Instances = 0;
	int32 NearInstances = 0;
	int32 RingInstances = 0;
	int32 NiceTrees = 0;
	int32 PictureInstances = 0;
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		if (ISM->ComponentHasTag(UGrassRingComponent::LayerTag))
		{
			RingInstances += ISM->GetInstanceCount(); // the grass patch round the camera, budgeted below
			continue;
		}
		if (ISM->GetStaticMesh() && IsFarTree(ISM->GetStaticMesh()->GetName()))
		{
			PictureInstances += ISM->GetInstanceCount();
		}
		if (ISM->GetStaticMesh() && IsTreeModel(ISM->GetStaticMesh()->GetName()))
		{
			NiceTrees += ISM->GetInstanceCount(); // downloaded (Quaternius) trees: one mesh each, with LODs
		}
		const bool bNearOnly = ISM->InstanceEndCullDistance > 0 && ISM->InstanceEndCullDistance <= ALakeWorld::NearDetailMetres * 100.f + 1.f;
		(bNearOnly ? NearInstances : Instances) += ISM->GetInstanceCount();
	}
	AddInfo(FString::Printf(TEXT("%d instances always drawn, %d close-up only, %d grass round the camera"), Instances, NearInstances, RingInstances));
	TestTrue(TEXT("Instance count stays within the phone budget"), Instances < 5000);
	// Fog round the map: see-through sheets (procedural meshes), no forest wall.
	int32 FogMeshes = 0;
	TArray<UProceduralMeshComponent*> PMCs;
	Lake->GetComponents(PMCs);
	for (const UProceduralMeshComponent* PMC : PMCs)
	{
		const FString Mat = GetNameSafe(PMC->GetMaterial(0));
		FogMeshes += Mat == TEXT("M_FogSheet");
	}
	TestTrue(TEXT("Fog sheets all round the map (tools/build-content.sh)"), FogMeshes >= 8);
	// Far trees are pictures (the 3D models only near the camera, here the spawn, or where the sniper points).
	if (TestNotNull(TEXT("Tree 3D/2D swapper exists"), Lake->GetTreeSwap()))
	{
		const UTreeImpostorComponent* Swap = Lake->GetTreeSwap();
		// (HIGHEST shows full models on the whole map: checked here with 50 m)
		Lake->GetTreeSwap()->SetNearMetres(50.f);
		Lake->GetTreeSwap()->Update(Lake->GetPlayerSpawnTransform().GetLocation() + FVector(0, 0, 170.f), false, FVector::ForwardVector);
		AddInfo(FString::Printf(TEXT("Trees: %d, %d as 3D models round the spawn"), Swap->NumTrees(), Swap->Num3D()));
		TestTrue(TEXT("Downloaded trees all have pictures"), Swap->NumTrees() > 30);
		TestTrue(TEXT("Only the near trees are 3D"), Swap->Num3D() > 0 && Swap->Num3D() < Swap->NumTrees() / 2);
		TestTrue(TEXT("3D trees + pictures drawn = all trees"), NiceTrees + PictureInstances >= Swap->NumTrees());
		// Walking away: only the trees that switch change; no layer is rebuilt (the other trees never blink).
		UTreeImpostorComponent* Mut = Lake->GetTreeSwap();
		const int32 Near3D = Mut->Num3D();
		auto CountTrees = [&]()
		{
			int32 N = 0;
			TArray<UInstancedStaticMeshComponent*> All;
			Lake->GetComponents(All);
			for (const UInstancedStaticMeshComponent* ISM : All)
			{
				const FString Name = ISM->GetStaticMesh() ? ISM->GetStaticMesh()->GetName() : FString();
				N += (IsTreeModel(Name) || IsFarTree(Name)) ? ISM->GetInstanceCount() : 0;
			}
			return N;
		};
		// User's wish: no tree outside the fog is ever a flat picture.
		int32 Outside = 0, AtFog = 0;
		for (const UTreeImpostorComponent::FTree& Standing : Swap->GetTrees())
		{
			const FVector Spot = Standing.Transform.GetLocation() - Lake->GetActorLocation();
			if (Lake->GetTerrain().IsWalkable(Spot.X / 100.f, Spot.Y / 100.f))
			{
				const UInstancedStaticMeshComponent* FarLayer = Swap->GetPictureLayer(Standing.Picture);
				const UStaticMesh* FarModel = FarLayer ? FarLayer->GetStaticMesh() : nullptr;
				TestTrue(TEXT("A tree outside the fog stays 3D far away"), FarModel && FarModel->GetName().StartsWith(TEXT("SM_TreeFar_")));
				++Outside;
				AtFog += Lake->GetTerrain().DistanceInsideBoundary(Spot.X / 100.f, Spot.Y / 100.f) < ALakeWorld::CloseToFogMetres;
			}
		}
		TestTrue(*FString::Printf(TEXT("%d trees outside the fog"), Outside), Outside > 40);
		TestTrue(*FString::Printf(TEXT("Only a few of them close to the fog (user's wish): %d"), AtFog), AtFog <= ALakeWorld::TreesLeftAtFog);
		const int32 Before = CountTrees();
		Mut->Update(FVector(0, 0, 500000.f), false, FVector::ForwardVector);
		TestEqual(TEXT("Far away: every tree is a picture"), Mut->Num3D(), 0);
		TestEqual(TEXT("Only the trees that were 3D switched"), Mut->LastSwitched(), Near3D);
		TestEqual(TEXT("No instances added or removed"), CountTrees(), Before);
		Mut->Update(FVector(0, 0, 500000.f), false, FVector::ForwardVector);
		TestEqual(TEXT("Nothing switches when nothing changes"), Mut->LastSwitched(), 0);
		// The switched trees' layers must rebuild their culling tree: kept from the tiny hidden copies, it culled the
		// grown trees as specks (they vanished).
		TArray<UHierarchicalInstancedStaticMeshComponent*> Layers;
		Lake->GetComponents(Layers);
		auto AllBuilt = [&]()
		{
			for (const UHierarchicalInstancedStaticMeshComponent* H : Layers)
			{
				const FString Name = H->GetStaticMesh() ? H->GetStaticMesh()->GetName() : FString();
				// Up to date, or rebuilding (async: the engine loop finishes it); never left with the stale tree.
				if ((IsTreeModel(Name) || IsFarTree(Name)) && !H->IsTreeFullyBuilt() && !H->IsAsyncBuilding())
				{
					return false;
				}
			}
			return true;
		};
		Mut->Update(Lake->GetPlayerSpawnTransform().GetLocation() + FVector(0, 0, 170.f), false, FVector::ForwardVector); // back at the spawn: trees switch again
		TestTrue(TEXT("Some trees switched back"), Mut->LastSwitched() > 0);
		TestTrue(TEXT("Tree layers rebuild their culling bounds after a switch"), AllBuilt());
	}
	// Grass: only a patch round the camera (here: the player spawn) exists, within its budget.
	TestNotNull(TEXT("Grass patch exists (tools/build-content.sh)"), Lake->GetGrassRing());
	if (UGrassRingComponent* Near = Lake->GetGrassRing())
	{
		TestTrue(TEXT("Dense grass round the spawn"), Near->GetVisibleCount() > 4000);
		TestTrue(TEXT("Grass patch within budget"), Near->GetVisibleCount() <= FGrassRingRules::ExpectedCount() * 1.1f);
	}
	if (TestNotNull(TEXT("2D grass ring exists (tools/build-content.sh)"), Lake->GetFarGrass()))
	{
		const int32 Far = Lake->GetFarGrass()->GetVisibleCount();
		AddInfo(FString::Printf(TEXT("2D grass round the spawn: %d"), Far));
		TestTrue(TEXT("2D grass round the spawn, within budget"), Far > 1000 && Far <= FGrassFarRules::Spec().ExpectedCount() * 1.1f);
	}
	TestTrue(TEXT("All grass within the phone budget"), RingInstances < 25000);
	// The trees in the fog: bare, dead 3D ones (user's wish), no leaves; 100 triangles, simpler still far away.
	int32 FogTrees = 0;
	for (const UHierarchicalInstancedStaticMeshComponent* Layer : Lake->GetFogTreeLayers())
	{
		const UStaticMesh* Mesh = Layer->GetStaticMesh();
		TestTrue(TEXT("A bare tree"), Mesh->GetName().StartsWith(TEXT("SM_DeadTree_")) && Layer->GetNumMaterials() == 1);
		TestTrue(TEXT("Few triangles"), Mesh->GetNumLODs() == 2 && Mesh->GetNumTriangles(0) <= 100 && Mesh->GetNumTriangles(1) <= 24);
		for (int32 i = 0; i < Layer->GetInstanceCount(); ++i, ++FogTrees)
		{
			FTransform At;
			Layer->GetInstanceTransform(i, At, true);
			TestFalse(TEXT("Behind the edge of the map"), Lake->GetTerrain().IsWalkable(At.GetLocation().X / 100.f, At.GetLocation().Y / 100.f));
		}
	}
	AddInfo(FString::Printf(TEXT("%d bare trees in the fog"), FogTrees));
	TestTrue(TEXT("Trees in the fog all the way round (tools/build-dead-trees.sh)"), FogTrees > 380 && FogTrees < 460);
	int32 FogPictures = 0;
	for (const UHierarchicalInstancedStaticMeshComponent* Layer : Lake->GetFogPictureLayers())
	{
		TestTrue(TEXT("A picture of a bare tree"), Layer->GetStaticMesh()->GetName().StartsWith(TEXT("SM_DeadTreeCard_")) && Layer->GetStaticMesh()->GetNumTriangles(0) == 2);
		FogPictures += Layer->GetInstanceCount();
	}
	TestTrue(TEXT("Behind them a row of pictures"), FogPictures > 380);
	TestEqual(TEXT("Five kinds"), Lake->GetFogTreeLayers().Num(), 5);
	// While aiming: flat 2D grass on every grass spot of the map, laid out bit by bit and hidden until then.
	if (UGrassFieldComponent* Field = Lake->GetGrassField(); TestNotNull(TEXT("2D grass for aiming"), Field))
	{
		int32 FieldBits = 0;
		while (!Field->Build(0.002) && FieldBits < 100000)
		{
			++FieldBits;
		}
		TestTrue(TEXT("Laid out in the end, a little at a time"), Field->IsBuilt() && FieldBits > 1);
		int32 FieldCards = 0;
		bool bFieldOnGround = true;
		for (const UInstancedStaticMeshComponent* Tile : Field->GetTiles())
		{
			FieldCards += Tile->GetInstanceCount();
			FTransform CardAt;
			Tile->GetInstanceTransform(0, CardAt, true);
			const float Off = CardAt.GetLocation().Z - Lake->GetGroundZ(FVector2D(CardAt.GetLocation()));
			bFieldOnGround &= FMath::Abs(Off) < 10.f;
		}
		TestEqual(TEXT("All of it in the tiles"), FieldCards, Field->GetCount());
		TestTrue(TEXT("It stands on the ground"), bFieldOnGround);
		TestTrue(TEXT("Everywhere, but bounded"), FieldCards > 20000 && FieldCards < 60000 && Field->GetTiles().Num() < 90);
		TestFalse(TEXT("Not drawn without aiming"), Field->IsShown());
	}
	Lake->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrassRingRulesTest, "AndroidGame2.Lake.GrassRing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGrassRingRulesTest::RunTest(const FString& Parameters)
{
	using R = FGrassRingRules;
	// 2: dense near, sparse far (but bigger tufts far away).
	TestEqual(TEXT("Full density close"), R::Density(2.f), R::NearDensity);
	TestTrue(TEXT("Thinner further out"), R::Density(15.f) < R::Density(8.f) && R::Density(8.f) < R::Density(3.f));
	TestTrue(TEXT("Still some grass near the edge"), R::Density(R::RadiusM - 0.5f) > 0.f);
	TestTrue(TEXT("Tufts grow with distance"), R::ScaleAt(16.f) > R::ScaleAt(3.f));
	// 3: the edge sinks away over FadeM (the material does it; the ring must leave room for it).
	TestTrue(TEXT("Fade band inside the patch"), R::FadeM > 0.f && R::FadeStartM > R::NearM && R::FadeEndM < R::RadiusM);
	// 4: nothing beyond the radius; a small patch instead of grass over the whole map.
	TestEqual(TEXT("No grass beyond the radius"), R::Density(R::RadiusM + 1.f), 0.f);
	const float Budget = R::ExpectedCount();
	AddInfo(FString::Printf(TEXT("Grass patch: ~%.0f tufts at most"), Budget));
	TestTrue(TEXT("Very dense, but bounded"), Budget > 8000.f && Budget < 20000.f);
	TestTrue(TEXT("Patch re-placed often enough to never reach the fade"), R::RebuildMoveM < R::FadeM);
	TestEqual(TEXT("Cells"), R::CellOf(FVector2D(-0.5f, 13.f)), FIntPoint(-1, 2));
	// 5: flat 2D grass further out: none where the dense tufts are, rising in where they sink away, wide but bounded.
	const FGrassPatchSpec F = FGrassFarRules::Spec();
	TestEqual(TEXT("No 2D grass in the middle"), F.Density(5.f), 0.f);
	TestTrue(TEXT("2D grass fades in where the tufts fade out"), FGrassFarRules::InStartM >= R::FadeStartM && FGrassFarRules::InEndM <= R::FadeEndM + 0.01f);
	TestTrue(TEXT("2D grass reaches much further"), F.RadiusM >= 2.f * R::RadiusM && F.Density(F.RadiusM - 1.f) > 0.f);
	const float FarBudget = F.ExpectedCount();
	AddInfo(FString::Printf(TEXT("2D grass ring: ~%.0f cards at most"), FarBudget));
	TestTrue(TEXT("2D grass bounded"), FarBudget > 3000.f && FarBudget < 10000.f);
	// Further ahead than behind: tufts sink away 18-23 m in front of the player, 8-13 m behind.
	{
		const FVector Eye0(1000.f, 2000.f, 170.f);
		const FVector C = R::PatchCenter(Eye0, FVector(0.6f, 0.8f, -0.4f));
		const float Ahead = R::AheadM, Behind = -R::AheadM;
		TestNearlyEqual(TEXT("Patch centre ahead along the ground"), float(FVector::Dist2D(C, Eye0)), R::AheadM * 100.f, 1.f);
		TestNearlyEqual(TEXT("Fade starts 18 m in front"), R::FadeStartM + Ahead, 18.f, 0.01f);
		TestNearlyEqual(TEXT("Fade ends 23 m in front"), R::FadeEndM + Ahead, 23.f, 0.01f);
		TestNearlyEqual(TEXT("Fade starts 8 m behind"), R::FadeStartM + Behind, 8.f, 0.01f);
		TestNearlyEqual(TEXT("Fade ends 13 m behind"), R::FadeEndM + Behind, 13.f, 0.01f);
		TestTrue(TEXT("Full density round the player even looking away"), R::NearM >= R::AheadM);
	}
	// 6: far trees are pictures, except near the camera and where the sniper points.
	using TR = FTreeImpostorRules;
	const FVector Eye(0, 0, 170.f);
	TestTrue(TEXT("Tree 30 m away: 3D"), TR::Wants3D(FVector(0, 0, 0) + FVector(3000, 0, 0), Eye, false, FVector::ForwardVector));
	TestFalse(TEXT("Tree 80 m away: picture"), TR::Wants3D(FVector(0, 0, 0) + FVector(0, 8000, 0), Eye, false, FVector::ForwardVector));
	TestTrue(TEXT("Tree 80 m away where the sniper points: 3D"), TR::Wants3D(FVector(0, 0, 0) + FVector(0, 8000, 0), Eye, true, FVector(0, 1, 0)));
	TestFalse(TEXT("Tree 80 m away beside where the sniper points: picture"), TR::Wants3D(FVector(0, 0, 0) + FVector(8000, 8000, 0), Eye, true, FVector(0, 1, 0)));
	TestFalse(TEXT("Sniper not in hand: picture"), TR::Wants3D(FVector(0, 0, 0) + FVector(0, 8000, 0), Eye, false, FVector(0, 1, 0)));
	// Hysteresis band (50..54 m): a tree already 3D stays 3D, a picture stays a picture, preventing thrash at the cutoff.
	TestTrue(TEXT("Hysteresis: 52 m stays 3D if already 3D"), TR::Wants3DWithHysteresis(FVector(5200, 0, 0), Eye, false, FVector::ForwardVector, true));
	TestFalse(TEXT("Hysteresis: 52 m stays picture if already picture"), TR::Wants3DWithHysteresis(FVector(5200, 0, 0), Eye, false, FVector::ForwardVector, false));
	TestFalse(TEXT("Hysteresis: 56 m drops back to picture"), TR::Wants3DWithHysteresis(FVector(5600, 0, 0), Eye, false, FVector::ForwardVector, true));
	TestEqual(TEXT("Pine 3 picture"), TR::PictureFor(TEXT("SM_QT_Pine_3")), 2);
	TestEqual(TEXT("Twisted 5 picture"), TR::PictureFor(TEXT("SM_QT_TwistedTree_5")), 14);
	TestEqual(TEXT("Old tree picture"), TR::PictureFor(TEXT("SM_OldTree")), 15);
	TestEqual(TEXT("Unknown mesh: no picture"), TR::PictureFor(TEXT("SM_Rock0")), INDEX_NONE);
	return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS
// The user saw a tree turn into "another kind of tree" on the way to it: its picture and its simpler 3D versions must be of the same tree.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreePicturesTest, "AndroidGame2.Lake.TreePictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTreePicturesTest::RunTest(const FString& Parameters)
{
	TestNotNull(TEXT("Picture material (tools/build-tree-views.sh)"), LoadObject<UObject>(nullptr, TEXT("/Game/Lake/Materials/M_TreeView.M_TreeView")));
	TArray<FString> Paths = { TEXT("/Game/OldTree/SM_OldTree.SM_OldTree") };
	for (const TCHAR* Kind : { TEXT("Pine"), TEXT("Tree"), TEXT("TwistedTree") })
	{
		for (int32 i = 1; i <= 5; ++i)
		{
			Paths.Add(FString::Printf(TEXT("/Game/Lake/Meshes/SM_QT_%s_%d.SM_QT_%s_%d"), Kind, i, Kind, i));
		}
	}
	for (const FString& Path : Paths)
	{
		const UStaticMesh* Tree = LoadObject<UStaticMesh>(nullptr, *Path);
		const int32 Picture = Tree ? FTreeImpostorRules::PictureFor(Tree->GetName()) : INDEX_NONE;
		const UStaticMesh* Card = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Lake/Meshes/SM_TreeCard_%d.SM_TreeCard_%d"), Picture, Picture));
		if (!TestNotNull(*(Path + TEXT(": model")), Tree) || !TestNotNull(*(Path + TEXT(": picture")), Card))
		{
			continue;
		}
		const FBox T = Tree->GetBoundingBox(), C = Card->GetBoundingBox();
		TestTrue(*(Path + TEXT(": picture as tall as the tree")), FMath::Abs(T.Max.Z - C.Max.Z) < 0.03f * T.GetSize().Z && FMath::Abs(T.Min.Z - C.Min.Z) < 5.f);
		TestTrue(*(Path + TEXT(": picture as wide as the tree")), C.Max.X >= FMath::Max(T.Max.X, -T.Min.X) - 1.f && C.Max.X <= 1.45f * FMath::Max3(T.Max.X, -T.Min.X, FMath::Max(T.Max.Y, -T.Min.Y)));
		TestEqual(*(Path + TEXT(": only bark and leaves")), Tree->GetStaticMaterials().Num(), 2);
		// The simple 3D model it is far away on the Lake (tools/build-tree-far.sh).
		const UStaticMesh* Far = LoadObject<UStaticMesh>(nullptr, *FTreeImpostorRules::FarMesh(Picture));
		if (TestNotNull(*(Path + TEXT(": simple model")), Far))
		{
			const FBox F = Far->GetBoundingBox();
			TestTrue(*FString::Printf(TEXT("%s: %d triangles far away"), *Path, Far->GetNumTriangles(0)), Far->GetNumTriangles(0) > 50 && Far->GetNumTriangles(0) <= FTreeImpostorRules::FarTriangles);
			TestTrue(*(Path + TEXT(": the simple model is as big")), FMath::Abs(T.Max.Z - F.Max.Z) < 0.12f * T.GetSize().Z && FMath::Abs(T.Min.Z - F.Min.Z) < 40.f
				&& FMath::Abs(F.GetSize().X - T.GetSize().X) < 0.25f * T.GetSize().X && FMath::Abs(F.GetSize().Y - T.GetSize().Y) < 0.25f * T.GetSize().Y);
			TestEqual(*(Path + TEXT(": the simple model: bark and leaves")), Far->GetStaticMaterials().Num(), 2);
			TestTrue(*(Path + TEXT(": its leaves are the far ones")), Far->GetMaterial(1) && Far->GetMaterial(1)->GetName().StartsWith(TEXT("MI_Far")));
		}
		// The leaves (section 1) are never thinned out.
		for (int32 Lod = 1; Lod < Tree->GetNumLODs(); ++Lod)
		{
			const FStaticMeshSectionArray& Full = Tree->GetRenderData()->LODResources[0].Sections;
			const FStaticMeshSectionArray& Simple = Tree->GetRenderData()->LODResources[Lod].Sections;
			TestTrue(*FString::Printf(TEXT("%s: every leaf in LOD %d"), *Path, Lod), Full.Num() == 2 && Simple.Num() == 2 && Simple[1].MaterialIndex == 1
				&& Simple[1].NumTriangles >= Full[1].NumTriangles * 0.98f);
		}
	}
	return true;
}

// User's wish: green, pink-white, red, violet, violet-blue and blue trees, the same chance for each. (A conifer would be green.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeColoursTest, "AndroidGame2.Lake.TreeColours",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTreeColoursTest::RunTest(const FString& Parameters)
{
	using EC = FTreeColours::EColour;
	using EK = FTreeColours::EKind;
	TestTrue(TEXT("Green pine: as its texture is"), FTreeColours::InstanceData(EC::Green, EK::Pine).GetLuminance() == 0.f);
	TestTrue(TEXT("Pink twisted tree: as its texture is"), FTreeColours::InstanceData(EC::PinkWhite, EK::Twisted).GetLuminance() == 0.f);
	TestTrue(TEXT("Green twisted tree is recoloured"), FTreeColours::InstanceData(EC::Green, EK::Twisted).GetLuminance() > 0.f);
	FTestGameWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world"), Lake) || !TestNotNull(TEXT("Trees"), Lake->GetTreeSwap()))
	{
		return false;
	}
	int32 Count[FTreeColours::NumColours] = {};
	int32 All = 0, Pines = 0, Twisted = 0;
	for (const UTreeImpostorComponent::FTree& T : Lake->GetTreeSwap()->GetTrees())
	{
		const UInstancedStaticMeshComponent* Layer = Lake->GetTreeSwap()->GetModelLayer(T.Model);
		const FString Mesh = Layer->GetStaticMesh()->GetName();
		if (Mesh == TEXT("SM_OldTree"))
		{
			continue;
		}
		const EK Kind = Mesh.Contains(TEXT("Pine")) ? EK::Pine : (Mesh.Contains(TEXT("Twisted")) ? EK::Twisted : EK::Leafy);
		if (Kind == EK::Pine)
		{
			TestTrue(TEXT("Every conifer is green"), T.Leaves.Equals(FTreeColours::InstanceData(EC::Green, EK::Pine)));
		}
		for (int32 C = 0; Kind != EK::Pine && C < FTreeColours::NumColours; ++C)
		{
			Count[C] += T.Leaves.Equals(FTreeColours::InstanceData(EC(C), Kind));
		}
		++(Kind == EK::Pine ? Pines : All);
		Twisted += Kind == EK::Twisted;
		const int32 At = T.ModelInstance * FTreeColours::NumFloats;
		TestTrue(TEXT("The model wears it"), Layer->PerInstanceSMCustomData.IsValidIndex(At + 2) && Layer->PerInstanceSMCustomData[At] == T.Leaves.R
			&& Layer->PerInstanceSMCustomData[At + 1] == T.Leaves.G && Layer->PerInstanceSMCustomData[At + 2] == T.Leaves.B);
	}
	AddInfo(FString::Printf(TEXT("%d green conifers, %d other trees: green %d, pink-white %d, red %d, violet %d, violet-blue %d, blue %d"), Pines, All, Count[0], Count[1], Count[2], Count[3], Count[4], Count[5]));
	AddInfo(FString::Printf(TEXT("%d twisted, %d round leafy"), Twisted, All - Twisted));
	TestTrue(TEXT("Mostly twisted trees, some round leafy ones (user's wish)"), Twisted > 4 * (All - Twisted) && All - Twisted >= 8);
	TestEqual(TEXT("Green spruces (user's wish)"), Pines, ALakeWorld::NumSpruces);
	for (int32 C = 0; C < FTreeColours::NumColours; ++C)
	{
		TestTrue(TEXT("Every colour as often as the others"), FMath::Abs(Count[C] - All / FTreeColours::NumColours) <= 2);
	}
	// Struck down, a coloured tree falls in its own colour.
	const TArray<ALakeWorld::FFellableTree>& Fellable = Lake->GetFellableTrees();
	const int32 Tree = Fellable.IndexOfByPredicate([](const ALakeWorld::FFellableTree& T) { return T.LeafColour.GetLuminance() > 0.f; });
	if (TestTrue(TEXT("A coloured tree to fell"), Tree != INDEX_NONE) && TestTrue(TEXT("Felled"), Lake->FellTree(Tree, FVector::ForwardVector)))
	{
		TActorIterator<AFallenTree> It(Test.World);
		const UStaticMeshComponent* Model = nullptr;
		if (It)
		{
			TArray<UStaticMeshComponent*> Parts;
			It->GetComponents(Parts);
			for (const UStaticMeshComponent* Part : Parts) { Model = Part->GetStaticMesh() == Fellable[Tree].Mesh.Get() ? Part : Model; }
		}
		FLinearColor Worn(0.f, 0.f, 0.f);
		TestTrue(TEXT("The falling tree keeps its colour"), Model && Model->GetMaterial(1)->GetVectorParameterValue(FName(TEXT("Recolour")), Worn)
			&& FMath::IsNearlyEqual(Worn.B, Fellable[Tree].LeafColour.B, 1e-3f) && FMath::IsNearlyEqual(Worn.R, Fellable[Tree].LeafColour.R, 1e-3f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGiantStoneTest, "AndroidGame2.Lake.GiantOverStones",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGiantStoneTest::RunTest(const FString& Parameters)
{
	// A giant walking at a big stone climbs over it (its body rides up onto the stone; the feet are then placed on the
	// ground / stone under them by AEnemyCreature::UpdateFootPlacement), it doesn't pass through.
	FTestGameWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	const FVector2D Stone = T.BigStones()[1]; // one beside the house
	for (const float Metres : { 4.f, 8.f })
	{
		const FVector2D Dir2 = T.InlandNormal(Stone.X, Stone.Y).GetRotated(90.f);
		const FVector2D Start2 = Stone - Dir2 * (Metres * 0.6f + 3.f);
		const FVector Start(Start2.X * 100.f, Start2.Y * 100.f, T.Height(Start2.X, Start2.Y) * 100.f + Metres * 60.f);
		const FTransform At(FVector(Dir2, 0.f).Rotation(), Start);
		AEnemyCreature* G = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		G->SetKind(EEnemyKind::Giant, Metres);
		G->FinishSpawning(At);
		if (!G->HasActorBegunPlay())
		{
			G->DispatchBeginPlay();
		}
		G->SpawnDefaultController();
		float MaxLift = -1e9f, MinDist = 1e9f, Lift0 = 0.f;
		for (int32 i = 0; i < 150; ++i)
		{
			// (Driving the movement directly: the throwaway world doesn't tick pawn movement on its own.)
			G->GetCharacterMovement()->AddInputVector(FVector(Dir2, 0.f), true);
			G->GetCharacterMovement()->TickComponent(1.f / 30.f, LEVELTICK_All, nullptr);
			const FVector L = G->GetActorLocation();
			const float Feet = L.Z - G->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const float Ground = T.Height(L.X / 100.f, L.Y / 100.f) * 100.f;
			const float D = FVector2D::Distance(FVector2D(L.X, L.Y) / 100.f, Stone);
			if (i == 10) { Lift0 = Feet - Ground; }
			if (D < 0.7f) { MaxLift = FMath::Max(MaxLift, Feet - Ground); }
			MinDist = FMath::Min(MinDist, D);
		}
		const FVector End = G->GetActorLocation();
		AddInfo(FString::Printf(TEXT("Giant %.0f m: closest %.2f m to the stone centre, lift over it %.0f cm (on flat ground %.0f cm), went %.1f m, mode %d"),
			Metres, MinDist, MaxLift, Lift0, FVector2D::Distance(FVector2D(End.X, End.Y) / 100.f, Start2), int32(G->GetCharacterMovement()->MovementMode)));
		TestTrue(FString::Printf(TEXT("Giant %.0f m walks across the stone (not round or stuck)"), Metres), MinDist < 0.5f);
		TestTrue(FString::Printf(TEXT("Giant %.0f m is lifted onto the stone, not through it"), Metres), MaxLift > 50.f);
		G->Destroy();
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeTreesBlockTest, "AndroidGame2.Lake.TreesBlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakeTreesBlockTest::RunTest(const FString& Parameters)
{
	// Every downloaded tree the player can reach must stop a walking player (a capsule swept sideways into its
	// trunk), whether it is drawn in 3D or as a picture right now.
	FTestGameWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Lake->GetComponents(ISMs);
	int32 Checked = 0, Passed = 0, TwistedChecked = 0, TwistedTooClose = 0;
	FString FirstMiss;
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		if (!ISM->GetStaticMesh() || !IsTreeModel(ISM->GetStaticMesh()->GetName()))
		{
			continue;
		}
		for (int32 i = 0; i < ISM->GetInstanceCount(); ++i)
		{
			FTransform X;
			ISM->GetInstanceTransform(i, X, true);
			const FVector Base = X.GetLocation();
			if (!T.IsWalkable(Base.X / 100.f, Base.Y / 100.f))
			{
				continue; // fog trees past the boundary: nobody gets there
			}
			++Checked;
			// A standing player (capsule just above the ground), from 3 m away on 4 sides; a side that starts inside a
			// slope / the boundary wall or meets them first doesn't count, one clear side stopped at the trunk does.
			const FVector Mid = Base + FVector(0, 0, 115.f);
			const bool bTwisted = ISM->GetStaticMesh()->GetName().StartsWith(TEXT("SM_QT_TwistedTree_"));
			const float RawScale = X.GetScale3D().Z;
			const float Scale = RawScale < 0.01f ? RawScale / UTreeImpostorComponent::HiddenScale : RawScale;
			bool bBlocked = false;
			for (int32 Dir = 0; Dir < 4 && !bBlocked; ++Dir)
			{
				const FVector Off = FRotator(0.f, Dir * 90.f, 0.f).Vector() * 300.f;
				FHitResult Hit;
				bBlocked = Test.World->SweepSingleByChannel(Hit, Mid + Off, Mid, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f))
					&& !Hit.bStartPenetrating && FVector::Dist2D(Hit.Location, Base) < 150.f;
				if (bBlocked && bTwisted)
				{
					// The twisted (pink blossom) trunks are ~0.6-0.9 m in radius per unit of scale low down: stop at the
					// bark, not inside (the old collider left the player ~0.3 m inside them).
					TwistedTooClose += FVector::Dist2D(Hit.Location, Base) < 34.f + 60.f * Scale;
					++TwistedChecked;
				}
			}
			Passed += bBlocked;
			if (!bBlocked && FirstMiss.IsEmpty())
			{
				FirstMiss = FString::Printf(TEXT("%s at %s"), *ISM->GetStaticMesh()->GetName(), *Base.ToString());
			}
		}
	}
	int32 OldTrees = 0;
	for (const ALakeWorld::FFellableTree& Tree : Lake->GetFellableTrees())
	{
		OldTrees += Tree.Mesh.IsValid() && Tree.Mesh->GetName() == TEXT("SM_OldTree");
	}
	TestEqual(TEXT("The old tree stands in the yard, solid and can be felled (tools/build-old-tree.sh)"), OldTrees, 1);
	AddInfo(FString::Printf(TEXT("Walkable trees: %d, %d block the player"), Checked, Passed));
	TestTrue(TEXT("There are trees to walk into"), Checked > 20);
	TestEqual(FString::Printf(TEXT("Every reachable tree blocks the player (first miss: %s)"), *FirstMiss), Passed, Checked);
	TestTrue(TEXT("Some twisted trees checked"), TwistedChecked > 0);
	TestEqual(TEXT("Twisted trees stop the player at their bark"), TwistedTooClose, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMobilePerfSettingsTest, "AndroidGame2.Perf.MobileRendering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMobilePerfSettingsTest::RunTest(const FString& Parameters)
{
	// 1. ALakeWorld::Find cache: finds the lake in a world, handles a second world, and clears after destroy.
	{
		FTestGameWorld W1;
		TestNull(TEXT("No lake before spawn"), ALakeWorld::Find(W1.World));
		ALakeWorld* L1 = W1.World->SpawnActor<ALakeWorld>();
		TestEqual(TEXT("Find locates lake"), ALakeWorld::Find(W1.World), L1);
		TestEqual(TEXT("Cached Find returns same lake"), ALakeWorld::Find(W1.World), L1);
		{
			FTestGameWorld W2;
			TestNull(TEXT("Other world has no lake"), ALakeWorld::Find(W2.World));
		}
		L1->Destroy();
		TestNull(TEXT("Destroyed lake is not returned"), ALakeWorld::Find(W1.World));
	}

	// 2. ApplyLowEndRenderingSettings sets the mobile GPU-saving CVars (keeping real shadows at quality 1).
	{
		const TCHAR* Names[] = {
			TEXT("r.Mobile.AntiAliasing"), TEXT("r.BloomQuality"),
			TEXT("r.AmbientOcclusionLevels"), TEXT("r.DepthOfFieldQuality"), TEXT("r.LensFlareQuality"),
			TEXT("r.LightShaftQuality"), TEXT("r.RefractionQuality"), TEXT("r.Tonemapper.Quality"),
			TEXT("r.MaxAnisotropy"), TEXT("r.ShadowQuality"), TEXT("r.Shadow.CSM.MaxMobileCascades"),
			TEXT("r.Shadow.MaxCSMResolution"), TEXT("r.Shadow.DistanceScale"), TEXT("r.Mobile.SupportInsetShadows"),
			TEXT("r.SkeletalMeshLODBias"), TEXT("r.Forward.MaxCulledLightsPerCell"), TEXT("r.Forward.LightGridSizeZ"), TEXT("r.Forward.LightLinkedListCulling"),
		};
		TArray<FString> Prev;
		for (const TCHAR* N : Names)
		{
			IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(N);
			Prev.Add(V ? V->GetString() : FString());
		}
		ALakeWorld::ApplyLowEndRenderingSettings();
		auto GetI = [](const TCHAR* N) { IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(N); return V ? V->GetInt() : -1; };
		TestEqual(TEXT("Mobile AA off"), GetI(TEXT("r.Mobile.AntiAliasing")), 0);
		TestEqual(TEXT("Bloom off"), GetI(TEXT("r.BloomQuality")), 0);
		TestEqual(TEXT("SSAO off"), GetI(TEXT("r.AmbientOcclusionLevels")), 0);
		TestEqual(TEXT("Shadows stay on at low quality"), GetI(TEXT("r.ShadowQuality")), 1);
		TestEqual(TEXT("512px CSM for enemies/allies"), GetI(TEXT("r.Shadow.MaxCSMResolution")), 512);
		TestEqual(TEXT("Skeletal mesh LOD bias 1"), GetI(TEXT("r.SkeletalMeshLODBias")), 1);
		TestEqual(TEXT("No lamps dropped (Unreal's 8 per tile left black patches in the Grand Castle)"), GetI(TEXT("r.Forward.MaxCulledLightsPerCell")), ALakeWorld::MaxLightsPerTile);
		for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
		{
			if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Names[i]); V && !Prev[i].IsEmpty())
			{
				V->Set(*Prev[i], ECVF_SetByCode);
			}
		}
	}

	// 3. Enemies pose only when seen.
	{
		FTestGameWorld Test;
		AEnemyCreature* C = Test.World->SpawnActor<AEnemyCreature>(AEnemyCreature::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
		if (TestNotNull(TEXT("Creature spawned"), C) && C->UsesModel())
		{
			USkeletalMeshComponent* M = C->GetModel();
			TestTrue(TEXT("URO enabled on creature model"), M->bEnableUpdateRateOptimizations);
			TestEqual(TEXT("Only tick pose when rendered"), M->VisibilityBasedAnimTickOption, EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered);
		}
	}

	// 4. Grass quality setting (High / Medium / Low / Lowest / Off) scales live grass patches + weakest-phone default.
	{
		TestEqual(TEXT("Grass label High"), FString(FGameSettings::GrassLabel(EGrassQuality::High)), FString(TEXT("HIGH")));
		TestEqual(TEXT("Grass label Lowest"), FString(FGameSettings::GrassLabel(EGrassQuality::Lowest)), FString(TEXT("LOWEST")));
		TestEqual(TEXT("Grass label Off"), FString(FGameSettings::GrassLabel(EGrassQuality::Off)), FString(TEXT("OFF")));
		TestNearlyEqual(TEXT("High density 1.0"), FGameSettings::GrassDensityScale(EGrassQuality::High), 1.f, 0.001f);
		TestNearlyEqual(TEXT("Medium density 0.5"), FGameSettings::GrassDensityScale(EGrassQuality::Medium), 0.5f, 0.001f);
		TestNearlyEqual(TEXT("Low density 0.25"), FGameSettings::GrassDensityScale(EGrassQuality::Low), 0.25f, 0.001f);
		TestNearlyEqual(TEXT("Low far grass off"), FGameSettings::FarGrassDensityScale(EGrassQuality::Low), 0.f, 0.001f);
		TestNearlyEqual(TEXT("Lowest: no 3D tufts"), FGameSettings::GrassDensityScale(EGrassQuality::Lowest), 0.f, 0.001f);
		TestNearlyEqual(TEXT("Off: no 3D tufts"), FGameSettings::GrassDensityScale(EGrassQuality::Off), 0.f, 0.001f);
		TestNearlyEqual(TEXT("Off: no far grass cards"), FGameSettings::FarGrassDensityScale(EGrassQuality::Off), 0.f, 0.001f);

		// Weakest phone GPU detection (defaults to Grass Off on Android).
		TestTrue(TEXT("Adreno 610 is weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Adreno (TM) 610")));
		TestTrue(TEXT("Adreno 506 is weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Adreno (TM) 506")));
		TestTrue(TEXT("Adreno 702 is weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Adreno (TM) 702")));
		TestTrue(TEXT("Mali-G52 is weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Mali-G52 MC2")));
		TestTrue(TEXT("Mali-G57 is weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Mali-G57")));
		TestTrue(TEXT("PowerVR GE8320 is weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("PowerVR Rogue GE8320")));
		TestFalse(TEXT("Adreno 750 is not weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Adreno (TM) 750")));
		TestFalse(TEXT("Adreno 650 is not weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Adreno (TM) 650")));
		TestFalse(TEXT("Mali-G78 is not weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("Mali-G78")));
		TestFalse(TEXT("Desktop RTX is not weakest"), FGameSettings::IsWeakestPhoneGpu(TEXT("NVIDIA GeForce RTX 4050")));

		FGameSettings& S = FGameSettings::Get();
		const EGrassQuality SavedGrass = S.Grass;
		S.Grass = EGrassQuality::High;
		FTestGameWorld Test;
		ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
		if (TestNotNull(TEXT("Lake spawned for grass quality"), Lake) && Lake->GetGrassRing() && Lake->GetFarGrass())
		{
			const int32 HighNear = Lake->GetGrassRing()->GetVisibleCount();
			const int32 HighFar = Lake->GetFarGrass()->GetVisibleCount();
			S.Grass = EGrassQuality::Medium;
			Lake->ApplyGrassQuality();
			const int32 MedNear = Lake->GetGrassRing()->GetVisibleCount();
			const int32 MedFar = Lake->GetFarGrass()->GetVisibleCount();
			TestTrue(TEXT("Medium halves near grass"), MedNear > 0 && MedNear < HighNear * 0.7f);
			TestTrue(TEXT("Medium halves far grass"), MedFar > 0 && MedFar < HighFar * 0.7f);

			S.Grass = EGrassQuality::Low;
			Lake->ApplyGrassQuality();
			const int32 LowNear = Lake->GetGrassRing()->GetVisibleCount();
			TestTrue(TEXT("Low cuts near grass further"), LowNear > 0 && LowNear < MedNear * 0.75f);
			TestEqual(TEXT("Low disables far 2D grass"), Lake->GetFarGrass()->GetVisibleCount(), 0);

			S.Grass = EGrassQuality::Lowest;
			Lake->ApplyGrassQuality();
			TestEqual(TEXT("Lowest clears the 3D tufts"), Lake->GetGrassRing()->GetVisibleCount(), 0);
			TestTrue(TEXT("Lowest: flat grass pictures right up to the player too"), Lake->GetFarGrass()->GetVisibleCount() > HighFar);

			S.Grass = EGrassQuality::Off;
			Lake->ApplyGrassQuality();
			TestEqual(TEXT("Off clears the 3D tufts"), Lake->GetGrassRing()->GetVisibleCount(), 0);
			TestEqual(TEXT("Off clears the 2D far grass cards"), Lake->GetFarGrass()->GetVisibleCount(), 0);
			if (Lake->GetGrassField())
			{
				TestFalse(TEXT("Off disables the aiming 2D grass field"), Lake->GetGrassField()->IsEnabled());
			}

			S.Grass = EGrassQuality::High;
			Lake->ApplyGrassQuality();
			TestEqual(TEXT("High restores exact near grass count"), Lake->GetGrassRing()->GetVisibleCount(), HighNear);
			TestEqual(TEXT("High restores exact far grass count"), Lake->GetFarGrass()->GetVisibleCount(), HighFar);
			if (Lake->GetGrassField())
			{
				TestTrue(TEXT("High re-enables the aiming 2D grass field"), Lake->GetGrassField()->IsEnabled());
			}
		}
		S.Grass = SavedGrass;
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakePhotosTest, "AndroidGame2.Lake.PathAndSkyPhotos",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakePhotosTest::RunTest(const FString& Parameters)
{
	// The footpath wears its photo ground all the way round, the grass beside it doesn't.
	const FLakeTerrain T;
	for (int32 i = 0; i < 36; ++i)
	{
		const float Theta = UE_TWO_PI * i / 36.f;
		const FVector2D Shore = T.ShorePoint(Theta);
		const FVector2D In = T.InlandNormal(Shore.X, Shore.Y);
		const FVector2D Path = Shore + In * T.PathOffset(Theta);
		TestTrue(TEXT("Photo ground on the path"), T.SurfaceWeights(Path.X, Path.Y).G > 0.9f);
	}
	const FVector2D Hut = T.HutFrame().ToWorld(0.f, 0.f);
	TestEqual(TEXT("None on the meadow"), T.SurfaceWeights(Hut.X, Hut.Y).G, 0.f);
	// The photo's blue by day, not at sunset, sunrise or night; the clouds are dark at night.
	TestEqual(TEXT("Noon"), DayRules::PhotoSky(DayRules::Stage(0)).Day, 1.f);
	TestEqual(TEXT("Morning"), DayRules::PhotoSky(DayRules::Stage(7)).Day, 1.f);
	for (int32 Low : { 4, 5, 6 })
	{
		TestTrue(TEXT("Low sun / night: the engine's sky"), DayRules::PhotoSky(DayRules::Stage(Low)).Day < 0.05f);
	}
	TestTrue(TEXT("Dark clouds at night"), DayRules::PhotoSky(DayRules::Stage(5)).CloudTint.B < 0.2f);
	for (const TCHAR* Name : { TEXT("/Game/Lake/Materials/M_LakeSky.M_LakeSky"), TEXT("/Game/Lake/Textures/T_LakeSky.T_LakeSky"), TEXT("/Game/Lake/Textures/T_Path.T_Path") })
	{
		TestNotNull(Name, LoadObject<UObject>(nullptr, Name));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeStonesBlockTest, "AndroidGame2.Lake.StonesBlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakeStonesBlockTest::RunTest(const FString& Parameters)
{
	// The player walked through stones on the phone: each big stone (and bigger rock) now has its own invisible box,
	// so a walking capsule is stopped before it reaches the stone's middle; a taken stone stops blocking.
	FTestGameWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	const TArray<ALakeWorld::FBigStone>& Stones = Lake->GetBigStones();
	TestTrue(TEXT("Big stones registered"), Stones.Num() >= 9);
	int32 Blocked = 0;
	for (const ALakeWorld::FBigStone& St : Stones)
	{
		const FVector C = St.Location;
		// Capsule (34 x 90) walking in from 4 m (4 sides: one may start inside a rock), its feet 20 cm over the higher
		// of the ground there and the stone's base.
		bool bStopped = false;
		FHitResult Hit;
		for (int32 Side = 0; Side < 4 && !bStopped; ++Side)
		{
			const FVector2D Dir = FVector2D(1.f, 0.f).GetRotated(90.f * Side);
			const float Z = FMath::Max(C.Z, Lake->GetGroundZ(FVector2D(C) + Dir * 400.f)) + 110.f;
			const FVector From(C.X + Dir.X * 400.f, C.Y + Dir.Y * 400.f, Z);
			const FVector To(C.X, C.Y, Z);
			const bool bHit = Test.World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
			bStopped = bHit && !Hit.bStartPenetrating && Cast<UBoxComponent>(Hit.GetComponent()) && FVector::Dist2D(Hit.Location, C) > 30.f;
		}
		if (bStopped)
		{
			++Blocked;
		}
		else
		{
			AddInfo(FString::Printf(TEXT("Stone at %s r=%.0f: last hit %s"), *C.ToString(), St.RadiusCm, Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-")));
		}
	}
	TestEqual(TEXT("Every big stone stops a walking capsule"), Blocked, Stones.Num());

	TArray<UBoxComponent*> Boxes;
	Lake->GetComponents(Boxes);
	int32 RockBoxes = 0;
	for (const UBoxComponent* B : Boxes)
	{
		RockBoxes += B->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? 1 : 0;
	}
	TestTrue(TEXT("Rocks have their own colliders too"), RockBoxes > Stones.Num());

	// The mossy boulders in the yard are solid too.
	int32 Boulders = 0, BouldersBlock = 0;
	for (UBoxComponent* B : Boxes)
	{
		if (!B->ComponentHasTag(TEXT("Boulder")))
		{
			continue;
		}
		++Boulders;
		const FVector C = B->GetComponentLocation();
		bool bStopped = false;
		for (int32 Side = 0; Side < 4 && !bStopped; ++Side)
		{
			const FVector2D Dir = FVector2D(1.f, 0.f).GetRotated(90.f * Side);
			const float Z = FMath::Max(Lake->GetGroundZ(FVector2D(C)), Lake->GetGroundZ(FVector2D(C) + Dir * 120.f)) + 110.f;
			FHitResult Hit;
			bStopped = Test.World->SweepSingleByChannel(Hit, FVector(C.X + Dir.X * 120.f, C.Y + Dir.Y * 120.f, Z), FVector(C.X, C.Y, Z), FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeCapsule(34.f, 90.f)) && !Hit.bStartPenetrating && Hit.GetComponent() == B;
		}
		BouldersBlock += bStopped ? 1 : 0;
	}
	TestEqual(TEXT("5 mossy boulders"), Boulders, 5);
	TestEqual(TEXT("... each stops a walking capsule"), BouldersBlock, Boulders);

	// Taking a stone (a giant picks it up) makes it hidden and walk-through; it can't be taken twice.
	if (Stones.Num() > 0)
	{
		UStaticMesh* Mesh = nullptr;
		FTransform Xf;
		TestTrue(TEXT("Take a stone"), Lake->TakeBigStone(0, Mesh, Xf) && Mesh != nullptr);
		TestFalse(TEXT("Not twice"), Lake->TakeBigStone(0, Mesh, Xf));
		TestTrue(TEXT("Taken stone no longer collides"), !Stones[0].Collider.IsValid() || Stones[0].Collider->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
		TestTrue(TEXT("Taken stone is not found as free"), Lake->FindFreeBigStone(Stones[0].Location, 50.f) != 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeHouseAndRuinsTest, "AndroidGame2.Lake.HouseAndRuins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakeHouseAndRuinsTest::RunTest(const FString& Parameters)
{
	// Rule: house always stands intact on every day (never turns into ruins) and its doors stay permanently closed.
	TestFalse(TEXT("Day 1 house is intact"), ALakeWorld::IsHouseRuinedOnDay(1));
	TestFalse(TEXT("Day 2 house is intact"), ALakeWorld::IsHouseRuinedOnDay(2));
	TestFalse(TEXT("Day 3 house stays intact"), ALakeWorld::IsHouseRuinedOnDay(3));
	TestFalse(TEXT("Day 5 house stays intact"), ALakeWorld::IsHouseRuinedOnDay(5));
	TestFalse(TEXT("Day 10 house stays intact"), ALakeWorld::IsHouseRuinedOnDay(10));

	FTestGameWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	TestFalse(TEXT("House starts intact"), Lake->IsHouseRuined());

	const FLakeTerrain& T = Lake->GetTerrain();
	const FLakeTerrain::FFrame Yard = T.YardFrame();
	const FVector2D H = FLakeTerrain::HouseLocal();
	auto WorldAt = [&](float LX, float LY, float ZOffM)
	{
		const FVector2D P = Yard.ToWorld(H.X + LX, H.Y + LY);
		return Lake->GetActorLocation() + FVector(P.X * 100.f, P.Y * 100.f, (T.Height(P.X, P.Y) + ZOffM) * 100.f);
	};

	// Intact 2-storey house has roof overhead and permanently closed, solid front and balcony doors.
	FHitResult Hit;
	const bool bHasRoofIntact = Test.World->LineTraceSingleByChannel(Hit, WorldAt(0.f, 4.0f, 12.f), WorldAt(0.f, 4.0f, 7.2f), ECC_Visibility);
	TestTrue(TEXT("Intact house has 2nd-storey roof overhead"), bHasRoofIntact);
	const bool bFrontDoorClosed = Test.World->SweepSingleByChannel(Hit, WorldAt(0.f, -1.0f, 1.6f), WorldAt(0.f, 1.5f, 1.6f),
		FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(32.f, 80.f));
	TestTrue(TEXT("Front door is permanently closed and blocks player"), bFrontDoorClosed);
	const bool bBalconyDoorClosed = Test.World->SweepSingleByChannel(Hit, WorldAt(0.f, -1.0f, 4.6f), WorldAt(0.f, 1.5f, 4.6f),
		FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(32.f, 80.f));
	TestTrue(TEXT("2nd-floor balcony French doors are permanently closed and block player"), bBalconyDoorClosed);
	return true;
}
// Every map is the same actor: it must load the scenery of the map being played and of no other (it used to load all of them,
// which costs the phone more memory with every map added), and everything that map shows must be there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOnlyOwnSceneryTest, "AndroidGame2.World.OnlyOwnScenery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOnlyOwnSceneryTest::RunTest(const FString& Parameters)
{
	struct FMapCase
	{
		const TCHAR* Name;
		TArray<const TCHAR*> Options;
		TArray<const TCHAR*> Needs;
		TArray<const TCHAR*> Never;
	};
	const TArray<FMapCase> Maps = {
		{ TEXT("Lake"), {},
			{ TEXT("MI_Brick"), TEXT("M_LakeCastleStone"), TEXT("SM_QT_Tree_1"), TEXT("M_Terrain"), TEXT("MI_CastleWood"), TEXT("MI_CastleStoneTrim") },
			{ TEXT("MI_CastleStone"), TEXT("MI_CastleCobbleStone"), TEXT("MI_CastleSteps"), TEXT("MI_CastleRailStone"), TEXT("M_CastleFloor"), TEXT("T_CastleGrass"), TEXT("M_Mountain"), TEXT("SM_MountainPeak_0"), TEXT("Ruins"), TEXT("M_StormSky") } },
		{ TEXT("Castle"), { TEXT("Castle") },
			{ TEXT("MI_CastleStone"), TEXT("MI_CastleRailStone"), TEXT("T_CastleGrass"), TEXT("SM_MountainPeak_0"), TEXT("SM_QT_Tree_1"), TEXT("M_Terrain") },
			{ TEXT("MI_Brick"), TEXT("M_LakeCastleStone"), TEXT("MI_Hydrangea"), TEXT("Ruins"), TEXT("M_StormSky") } },
		{ TEXT("Tutorial"), { TEXT("Test"), TEXT("Tutorial") },
			{ TEXT("SM_QT_Tree_1"), TEXT("M_Terrain"), TEXT("MI_CastleStone") },
			{ TEXT("MI_Brick"), TEXT("M_LakeCastleStone"), TEXT("SM_DeadTree"), TEXT("SM_MountainPeak_0"), TEXT("Ruins") } },
		{ TEXT("Ruins"), { TEXT("Survival2") },
			{ TEXT("M_RuinsFloor"), TEXT("MI_RuinsConcrete"), TEXT("M_StormSky"), TEXT("SM_Rock0") },
			{ TEXT("Castle"), TEXT("SM_QT_"), TEXT("MI_Brick"), TEXT("M_Terrain"), TEXT("M_Water") } },
		{ TEXT("GrandCastle"), { TEXT("GrandCastle") },
			{ TEXT("M_LakeCastleStone"), TEXT("MI_CastleStone"), TEXT("MI_CastleCobbleStone"), TEXT("MI_CastleRailStone"), TEXT("MI_CastleWood"), TEXT("SM_CastleColumn"), TEXT("SM_CastleArch"), TEXT("SM_CastleBrazier"), TEXT("SM_CastleBanner") },
			{ TEXT("SM_QT_"), TEXT("SM_Rock"), TEXT("SM_MountainPeak"), TEXT("MI_Brick"), TEXT("M_Terrain"), TEXT("M_Water"), TEXT("Ruins"), TEXT("M_StormSky"), TEXT("T_CastleGrass") } },
		{ TEXT("BigCastle"), { TEXT("BigCastle") },
			{ TEXT("M_LakeCastleStone"), TEXT("MI_CastleStone"), TEXT("MI_CastleCobbleStone"), TEXT("MI_CastleSteps"), TEXT("MI_CastleRailStone"), TEXT("MI_CastleWood"), TEXT("MI_Brick"), TEXT("M_Water") },
			{ TEXT("SM_QT_"), TEXT("SM_Rock"), TEXT("SM_MountainPeak"), TEXT("M_Terrain"), TEXT("Ruins"), TEXT("M_StormSky"), TEXT("T_CastleGrass") } },
		{ TEXT("Fog"), { TEXT("Survival") }, {}, { TEXT("Castle"), TEXT("Ruins"), TEXT("SM_QT_"), TEXT("SM_Rock"), TEXT("MI_Brick"), TEXT("M_Terrain"), TEXT("M_Water") } },
		{ TEXT("Nothingness"), { TEXT("Survival"), TEXT("Nothingness") }, { TEXT("MI_Concrete") }, { TEXT("Castle"), TEXT("Ruins"), TEXT("SM_QT_"), TEXT("SM_Rock"), TEXT("MI_Brick"), TEXT("M_Terrain"), TEXT("M_Water") } },
		{ TEXT("Multiplayer ruins"), { TEXT("Survival"), TEXT("Multi"), TEXT("MultiMap=Ruins") }, { TEXT("M_RuinsFloor"), TEXT("M_StormSky") }, { TEXT("Castle"), TEXT("SM_QT_"), TEXT("M_Terrain") } },
		{ TEXT("Multiplayer"), { TEXT("Survival"), TEXT("Multi") }, { TEXT("MI_Concrete") }, { TEXT("Castle"), TEXT("Ruins"), TEXT("SM_QT_"), TEXT("SM_Rock"), TEXT("MI_Brick"), TEXT("M_Terrain"), TEXT("M_Water") } },
		{ TEXT("Labyrinth"), { TEXT("Labyrinth") }, { TEXT("MI_LabyrinthWall"), TEXT("MI_CastleRailStone") }, { TEXT("SM_QT_"), TEXT("SM_Rock"), TEXT("MI_Brick"), TEXT("M_Terrain"), TEXT("M_Water"), TEXT("Ruins"), TEXT("M_StormSky"), TEXT("M_LakeCastleStone") } },
		{ TEXT("Labyrinth 2"), { TEXT("Labyrinth"), TEXT("LabyrinthLevel=2") }, { TEXT("MI_QT_Blossom"), TEXT("SM_Boulder_0"), TEXT("SM_QT_TwistedTree_1") }, { TEXT("MI_CastleRailStone"), TEXT("MI_Brick"), TEXT("Ruins"), TEXT("SM_Rock") } },
		{ TEXT("Labyrinth 7"), { TEXT("Labyrinth"), TEXT("LabyrinthLevel=7") }, { TEXT("MI_RuinsConcrete"), TEXT("SM_RuinsPillar_0") }, { TEXT("MI_LabyrinthWall"), TEXT("MI_Leaves"), TEXT("SM_QT_"), TEXT("SM_Rock") } },
	};
	for (const FMapCase& Map : Maps)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("OwnSceneryWorld"));
		FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
		Ctx.SetCurrentWorld(World);
		FURL URL;
		for (const TCHAR* Option : Map.Options)
		{
			URL.AddOption(Option);
		}
		World->InitializeActorsForPlay(URL);
		ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
		if (TestNotNull(TEXT("world built"), Lake))
		{
			// All the /Game assets the actor holds, straight or through its own material instances.
			TSet<FString> Held;
			auto Note = [&Held](const UObject* O)
			{
				if (const UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(O))
				{
					O = D->Parent;
				}
				if (O && O->GetPathName().StartsWith(TEXT("/Game/")))
				{
					Held.Add(O->GetName());
				}
			};
			for (TFieldIterator<FProperty> It(ALakeWorld::StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				if (const FObjectProperty* P = CastField<FObjectProperty>(*It))
				{
					Note(P->GetObjectPropertyValue_InContainer(Lake));
				}
				else if (const FArrayProperty* A = CastField<FArrayProperty>(*It))
				{
					if (const FObjectProperty* Inner = CastField<FObjectProperty>(A->Inner))
					{
						FScriptArrayHelper Helper(A, A->ContainerPtrToValuePtr<void>(Lake));
						for (int32 i = 0; i < Helper.Num(); ++i)
						{
							Note(Inner->GetObjectPropertyValue(Helper.GetRawPtr(i)));
						}
					}
				}
			}
			AddInfo(FString::Printf(TEXT("%s holds %d assets: %s"), Map.Name, Held.Num(), *FString::Join(Held, TEXT(" "))));
			for (const TCHAR* Need : Map.Needs)
			{
				TestTrue(FString::Printf(TEXT("%s loads %s"), Map.Name, Need), Held.Contains(Need));
			}
			for (const TCHAR* Never : Map.Never)
			{
				// A whole asset name, or a word / prefix that no asset of this map may have in its name.
				const bool bWord = !FString(Never).StartsWith(TEXT("M")) && !FString(Never).StartsWith(TEXT("T_"));
				for (const FString& Name : Held)
				{
					TestFalse(FString::Printf(TEXT("%s doesn't load %s"), Map.Name, *Name), bWord ? Name.Contains(Never) : Name == Never);
				}
			}
			// Lamps: more in reach of one spot than the phone may use per screen tile = black patches that jump about (Grand Castle, Dec 2026).
			TArray<UPointLightComponent*> Lamps;
			Lake->GetComponents(Lamps);
			int32 MostLamps = 0;
			for (const UPointLightComponent* At : Lamps)
			{
				// Around every lamp, and halfway to every other: where they overlap most.
				for (const UPointLightComponent* Other : Lamps)
				{
					const FVector Spot = (At->GetComponentLocation() + Other->GetComponentLocation()) * 0.5;
					int32 Reaching = 0;
					for (const UPointLightComponent* L : Lamps)
					{
						Reaching += FVector::Dist(L->GetComponentLocation(), Spot) < L->AttenuationRadius ? 1 : 0;
					}
					MostLamps = FMath::Max(MostLamps, Reaching);
				}
			}
			AddInfo(FString::Printf(TEXT("%s: %d lamps, at most %d reach one spot (limit per tile %d)"), Map.Name, Lamps.Num(), MostLamps, ALakeWorld::MaxLightsPerTile));
			TestTrue(FString::Printf(TEXT("%s: %d lamps on one spot, well under the limit"), Map.Name, MostLamps), MostLamps * 3 / 2 <= ALakeWorld::MaxLightsPerTile);
			// Nothing shown may have lost its material.
			TArray<UMeshComponent*> Meshes;
			Lake->GetComponents(Meshes);
			TestTrue(FString::Printf(TEXT("%s shows something"), Map.Name), Meshes.Num() > 0);
			for (const UMeshComponent* Mesh : Meshes)
			{
				for (int32 i = 0; Mesh->IsVisible() && i < Mesh->GetNumMaterials(); ++i)
				{
					const UMaterialInterface* Used = Mesh->GetMaterial(i);
					TestTrue(FString::Printf(TEXT("%s: %s has its material"), Map.Name, *Mesh->GetName()), Used && Used->GetMaterial() != UMaterial::GetDefaultMaterial(MD_Surface));
				}
			}
		}
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	return true;
}
#endif
