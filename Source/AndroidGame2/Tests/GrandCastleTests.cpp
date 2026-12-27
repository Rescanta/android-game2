#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/LakeGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "ProceduralMeshComponent.h"
#include "World/CastleTorches.h"
#include "World/GrandCastleLayout.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"

namespace GrandCastleTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FGrandCastleTestWorld
	{
		UWorld* World = nullptr;
		FGrandCastleTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("GrandCastleTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			FURL URL;
			URL.AddOption(TEXT("GrandCastle"));
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
		}
		~FGrandCastleTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandCastleLayoutTest, "AndroidGame2.World.GrandCastleLayout", GrandCastleTestsLocal::Flags)
bool FGrandCastleLayoutTest::RunTest(const FString& Parameters)
{
	using namespace GrandCastleLayout;

	// Complete First Floor: all 4 quarters built (4 x 4,096 m² = 16,384 m², 128 x 128 m!).
	TestEqual(TEXT("All 4 quarters built (SW, NW, SE, NE)"), BuiltQuarters, 4);
	TestNearlyEqual(TEXT("Total footprint is 16,384 m² (4 x 4,096 m²)"), FootprintAreaM2, 16384.f, 1.f);
	TestTrue(TEXT("Interior walkable area exceeds 14,500 m²"), InteriorWalkableAreaM2() >= 14500.f && InteriorWalkableAreaM2() <= 16500.f);
	TestTrue(TEXT("Floor 2 elevation cleanly clears Floor 1 ceiling"), FloorZ(1) > CeilingZ && FloorZ(1) - FloorZ(0) >= 6.f);

	const FLakeTerrain T = FLakeTerrain::MakeGrandCastle();
	TestTrue(TEXT("GrandCastle flag set"), T.bGrandCastle);
	TestFalse(TEXT("Not Fog Survival"), T.bArena);
	TestFalse(TEXT("Not Castle Defence"), T.bCastle);
	TestFalse(TEXT("Not Ruins"), T.bRuins);
	TestFalse(TEXT("No chicken hut"), T.HasHut());
	TestFalse(TEXT("No Lake castle"), T.HasLakeCastle());
	TestEqual(TEXT("Spawn in South Entry Vestibule"), RoomAt(float(T.PlayerSpawnXY().X), float(T.PlayerSpawnXY().Y)), RoomIdAtCell(0, 1));
	TestTrue(TEXT("Spawn is walkable"), T.IsWalkable(float(T.PlayerSpawnXY().X), float(T.PlayerSpawnXY().Y)));
	TestTrue(TEXT("Part 4 Imperial Ballroom center is walkable"), T.IsWalkable(33.5f, 33.5f));
	TestFalse(TEXT("Outside outer curtain wall is not walkable"), T.IsWalkable(66.f, 0.f));

	// All 36 rooms exist (9 per quarter across Parts 1, 2, 3, 4), each > 300 m².
	TestEqual(TEXT("36 grand halls/chambers across all 4 quarters"), Rooms().Num(), 36);
	int32 PerQuarter[5] = {};
	for (const FRoomSpec& R : Rooms())
	{
		PerQuarter[R.Quarter]++;
		TestTrue(FString::Printf(TEXT("Room %s has positive area"), R.Name), R.AreaM2() > 300.f);
		const FVector2D C = R.Center();
		TestEqual(FString::Printf(TEXT("Center maps back to %s"), R.Name), RoomAt(float(C.X), float(C.Y)), R.Id);
	}
	TestEqual(TEXT("Part 1 has 9 rooms"), PerQuarter[1], 9);
	TestEqual(TEXT("Part 2 has 9 rooms"), PerQuarter[2], 9);
	TestEqual(TEXT("Part 3 has 9 rooms"), PerQuarter[3], 9);
	TestEqual(TEXT("Part 4 has 9 rooms"), PerQuarter[4], 9);

	// 4 outer fortified gatehouse portals (SW, NW, SE, NE).
	TestEqual(TEXT("4 sealed outer fortress gatehouses"), SealedGates().Num(), 4);

	// Every one of the 36 rooms has wall torches and warm torchlight!
	TestTrue(TEXT("At least 240 wall torches placed"), Torches().Num() >= 240);
	TestTrue(TEXT("At least 48 standing fire braziers placed"), Braziers().Num() >= 48);
	TestTrue(TEXT("At least 72 warm room point lights placed"), RoomLights().Num() >= 72);
	for (const FRoomSpec& R : Rooms())
	{
		const bool bHasTorch = Torches().ContainsByPredicate([Id = R.Id](const FTorchSpec& X) { return X.RoomId == Id; });
		const bool bHasLight = RoomLights().ContainsByPredicate([Id = R.Id](const FRoomLightSpec& X) { return X.RoomId == Id; });
		TestTrue(FString::Printf(TEXT("Room %s has wall torches"), R.Name), bHasTorch);
		TestTrue(FString::Printf(TEXT("Room %s has torchlight"), R.Name), bHasLight);
	}

	// All 4 grand staircases rise smoothly from BaseZ to LandingZ.
	TestEqual(TEXT("4 grand staircases (one per quarter)"), GrandStairs().Num(), 4);
	for (const FGrandStairSpec& St : GrandStairs())
	{
		const float MidX = (St.StartX + St.EndX) * 0.5f;
		const float MidY = (St.Y0 + St.Y1) * 0.5f;
		TestNearlyEqual(TEXT("Mid-stair elevation is halfway to landing"), FloorHeightAt(MidX, MidY, BaseZ + 2.f), (St.StartZ + St.LandingZ) * 0.5f, 0.05f);
		TestNearlyEqual(TEXT("Mezzanine landing elevation"), FloorHeightAt((St.LandX0 + St.LandX1) * 0.5f, MidY, St.LandingZ + 0.5f), St.LandingZ, 0.05f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandCastleWorldBuildTest, "AndroidGame2.World.GrandCastleBuild", GrandCastleTestsLocal::Flags)
bool FGrandCastleWorldBuildTest::RunTest(const FString& Parameters)
{
	using namespace GrandCastleLayout;
	GrandCastleTestsLocal::FGrandCastleTestWorld Test;
	ALakeWorld* Castle = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Grand Castle world spawned"), Castle))
	{
		return false;
	}
	TestTrue(TEXT("World built in GrandCastle mode"), Castle->IsGrandCastle());
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}

	// 1. Solid flagstone floor and solid vaulted ceiling in ALL 36 rooms!
	for (const FRoomSpec& R : Rooms())
	{
		const FVector2D Probe(R.X0 + 3.2f, R.Y0 + 3.2f);
		FHitResult FloorHit;
		const bool bFloor = Test.World->LineTraceSingleByChannel(FloorHit,
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (BaseZ + 2.5f) * 100.f),
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (BaseZ - 2.0f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("Room %s has solid floor"), R.Name), bFloor);
		if (bFloor)
		{
			TestNearlyEqual(FString::Printf(TEXT("Room %s floor elevation"), R.Name), float(FloorHit.Location.Z), BaseZ * 100.f, 25.f);
		}
		FHitResult CeilHit;
		const bool bCeil = Test.World->LineTraceSingleByChannel(CeilHit,
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (BaseZ + 2.5f) * 100.f),
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (CeilingZ + 2.0f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("Room %s has solid ceiling"), R.Name), bCeil);
	}

	// 2. EVERY SINGLE ONE of the 72 interior doorways allows a walking player capsule to pass cleanly through unobstructed!
	TestTrue(TEXT("At least 68 interior doorways connect all 36 rooms"), Doorways().Num() >= 68);
	for (int32 i = 0; i < Doorways().Num(); ++i)
	{
		const FDoorway& D = Doorways()[i];
		const float MidA = D.MidAlong();
		const float Z = (BaseZ + 1.15f) * 100.f;
		const FVector From = D.bAlongX
			? FVector(MidA * 100.f, (D.WallMin - 1.4f) * 100.f, Z)
			: FVector((D.WallMin - 1.4f) * 100.f, MidA * 100.f, Z);
		const FVector To = D.bAlongX
			? FVector(MidA * 100.f, (D.WallMax + 1.4f) * 100.f, Z)
			: FVector((D.WallMax + 1.4f) * 100.f, MidA * 100.f, Z);
		FHitResult Sweep;
		const bool bBlocked = Test.World->SweepSingleByChannel(Sweep, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(FString::Printf(TEXT("Doorway %d (%s <-> %s) unobstructed"), i, Room(D.RoomA).Name, Room(D.RoomB).Name), bBlocked);
	}

	// 3. All 4 outer fortress curtain walls solidly contain the player inside the 128 x 128 m castle!
	{
		const float Z = (BaseZ + 1.2f) * 100.f;
		struct FWallCheck { const TCHAR* Name; FVector From, To; };
		const FWallCheck Checks[] = {
			{ TEXT("South outer gate blocks leaving South (Part 1)"), FVector(-6100.f, -3350.f, Z), FVector(-6500.f, -3350.f, Z) },
			{ TEXT("North outer gate blocks leaving North (Part 2)"), FVector( 6100.f, -3350.f, Z), FVector( 6500.f, -3350.f, Z) },
			{ TEXT("North outer gate blocks leaving North (Part 4)"), FVector( 6100.f,  3350.f, Z), FVector( 6500.f,  3350.f, Z) },
			{ TEXT("West outer wall blocks leaving West"),            FVector( 3350.f, -6100.f, Z), FVector( 3350.f, -6500.f, Z) },
			{ TEXT("East outer wall blocks leaving East (Part 4)"),   FVector( 3350.f,  6100.f, Z), FVector( 3350.f,  6500.f, Z) },
		};
		for (const FWallCheck& C : Checks)
		{
			FHitResult Hit;
			const bool bBlocked = Test.World->SweepSingleByChannel(Hit, C.From, C.To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
			TestTrue(C.Name, bBlocked);
		}
	}

	// 4. All 4 Grand Staircases have solid elevated mezzanine landings and sealed Floor-2 iron gates!
	for (const FGrandStairSpec& St : GrandStairs())
	{
		const float MX = (St.LandX0 + St.LandX1) * 0.5f;
		const float MY = (St.Y0 + St.Y1) * 0.5f;
		FHitResult LandingHit;
		const bool bLand = Test.World->LineTraceSingleByChannel(LandingHit,
			FVector(MX * 100.f, MY * 100.f, (St.LandingZ + 1.8f) * 100.f),
			FVector(MX * 100.f, MY * 100.f, (St.LandingZ - 1.5f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("Stairwell %s mezzanine landing is solid"), Room(St.RoomId).Name), bLand);
		if (bLand)
		{
			TestNearlyEqual(TEXT("Mezzanine landing Z matches spec"), float(LandingHit.Location.Z), St.LandingZ * 100.f, 15.f);
		}
		FHitResult GateHit;
		const bool bGateBlocks = Test.World->SweepSingleByChannel(GateHit,
			FVector(MX * 100.f, (St.GateY - 1.2f) * 100.f, (St.LandingZ + 1.1f) * 100.f),
			FVector(MX * 100.f, (St.GateY + 1.2f) * 100.f, (St.LandingZ + 1.1f) * 100.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestTrue(FString::Printf(TEXT("Stairwell %s Floor-2 iron gate blocks further ascent"), Room(St.RoomId).Name), bGateBlocks);
	}

	// 5. Animated real flames (M_Flame) + warm point lights + lean mobile instance budget!
	UCastleFlameComponent* Flames = Castle->FindComponentByClass<UCastleFlameComponent>();
	if (TestNotNull(TEXT("Animated castle torch flames component created"), Flames))
	{
		TestTrue(TEXT("Flames cover all wall torches, braziers, and hearths"), Flames->NumFlames() >= Torches().Num() + Braziers().Num());
		TestEqual(TEXT("Every room light flickers gently"), Flames->NumFlickerLights(), RoomLights().Num());
	}
	TArray<UPointLightComponent*> Lights;
	Castle->GetComponents(Lights);
	TestEqual(TEXT("Exact warm room light count"), Lights.Num(), RoomLights().Num());

	int32 Instances = 0;
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Castle->GetComponents(ISMs);
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		Instances += ISM->GetInstanceCount();
	}
	AddInfo(FString::Printf(TEXT("Grand Castle 1F (full 4/4, 16384 m2): %d ISM components (%d instances), %d point lights"), ISMs.Num(), Instances, Lights.Num()));
	TestTrue(TEXT("Grand Castle stays well within mobile instance budget"), Instances > 150 && Instances < 2500);

	// 6. Game mode spawns ZERO enemies in Grand Castle mode.
	ALakeGameMode* GM = Test.World->SpawnActor<ALakeGameMode>();
	if (TestNotNull(TEXT("GameMode spawned"), GM))
	{
		FString Err;
		GM->InitGame(TEXT("/Game/Maps/Lake"), TEXT("?NewGame?GrandCastle"), Err);
		TestTrue(TEXT("GameMode recognizes GrandCastle option"), GM->IsGrandCastle());
		TestFalse(TEXT("Not Lake campaign"), GM->IsLakeCampaign());
		GM->StartNewGame(false);
		TestEqual(TEXT("Zero enemies spawned on Grand Castle"), GM->GetAliveEnemies(), 0);
		for (int32 i = 0; i < 10; ++i)
		{
			GM->Tick(0.5f);
		}
		TestEqual(TEXT("Still zero enemies after ticking"), GM->GetAliveEnemies(), 0);
		TestEqual(TEXT("Never auto-ends exploration match"), int32(GM->GetMatchState()), int32(ELakeMatchState::Playing));
		TestTrue(TEXT("Uses gothic castle music"), GM->GetMusicState().Mode == EMusicMode::Castle);
		GM->Destroy();
	}

	Castle->Destroy();
	return true;
}

#endif
