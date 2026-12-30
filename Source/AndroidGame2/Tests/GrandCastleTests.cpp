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

	// Floors 1-5 (COMPLETE 4/4 each = 16,384 m², 36 rooms per floor) + Open-Air Rooftop (16,384 m²) = 98,304 m², 180 enclosed halls!
	TestEqual(TEXT("Floor 1: all 4 quarters built"), BuiltQuarters, 4);
	TestEqual(TEXT("Floor 2: all 4 quarters built"), Floor2BuiltQuarters, 4);
	TestEqual(TEXT("Floor 3: all 4 quarters built"), Floor3BuiltQuarters, 4);
	TestEqual(TEXT("Floor 4: all 4 quarters built"), Floor4BuiltQuarters, 4);
	TestEqual(TEXT("Floor 5: all 4 quarters built"), Floor5BuiltQuarters, 4);
	TestNearlyEqual(TEXT("Floor 1 footprint is 16,384 m²"), FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 2 footprint is 16,384 m²"), Floor2FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 3 footprint is 16,384 m²"), Floor3FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 4 footprint is 16,384 m²"), Floor4FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 5 footprint is 16,384 m²"), Floor5FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Rooftop footprint is 16,384 m²"), RoofFootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Enclosed footprint is 81,920 m²"), TotalFootprintAreaM2, 81920.f, 1.f);
	TestNearlyEqual(TEXT("Total footprint with Rooftop is 98,304 m²"), TotalWithRoofAreaM2, 98304.f, 1.f);
	TestTrue(TEXT("Floor 1 walkable area exceeds 14,500 m²"), InteriorWalkableAreaM2(0) >= 14500.f && InteriorWalkableAreaM2(0) <= 16500.f);
	TestTrue(TEXT("Floor 2 walkable area exceeds 14,000 m²"), InteriorWalkableAreaM2(1) >= 14000.f && InteriorWalkableAreaM2(1) <= 16500.f);
	TestTrue(TEXT("Floor 3 walkable area exceeds 14,000 m²"), InteriorWalkableAreaM2(2) >= 14000.f && InteriorWalkableAreaM2(2) <= 16500.f);
	TestTrue(TEXT("Floor 4 walkable area exceeds 14,000 m²"), InteriorWalkableAreaM2(3) >= 14000.f && InteriorWalkableAreaM2(3) <= 16500.f);
	TestTrue(TEXT("Floor 5 walkable area exceeds 14,000 m²"), InteriorWalkableAreaM2(4) >= 14000.f && InteriorWalkableAreaM2(4) <= 16500.f);
	TestTrue(TEXT("Rooftop walkable area exceeds 15,000 m²"), InteriorWalkableAreaM2(RoofFloorIndex) >= 15000.f && InteriorWalkableAreaM2(RoofFloorIndex) <= 16500.f);
	TestTrue(TEXT("Floor 2 elevation cleanly clears Floor 1 ceiling"), FloorZ(1) > CeilingZOf(0) && FloorZ(1) - FloorZ(0) >= 6.f);
	TestTrue(TEXT("Floor 3 elevation cleanly clears Floor 2 ceiling"), FloorZ(2) > CeilingZOf(1) && FloorZ(2) - FloorZ(1) >= 6.f);
	TestTrue(TEXT("Floor 4 elevation cleanly clears Floor 3 ceiling"), FloorZ(3) > CeilingZOf(2) && FloorZ(3) - FloorZ(2) >= 6.f);
	TestTrue(TEXT("Floor 5 elevation cleanly clears Floor 4 ceiling"), FloorZ(4) > CeilingZOf(3) && FloorZ(4) - FloorZ(3) >= 6.f);
	TestTrue(TEXT("Rooftop elevation cleanly clears Floor 5 ceiling"), RoofZ > CeilingZOf(4) && RoofZ - FloorZ(4) >= 6.f);

	const FLakeTerrain T = FLakeTerrain::MakeGrandCastle();
	TestTrue(TEXT("GrandCastle flag set"), T.bGrandCastle);
	TestFalse(TEXT("Not Fog Survival"), T.bArena);
	TestFalse(TEXT("Not Castle Defence"), T.bCastle);
	TestFalse(TEXT("Not Ruins"), T.bRuins);
	TestFalse(TEXT("No chicken hut"), T.HasHut());
	TestFalse(TEXT("No Lake castle"), T.HasLakeCastle());
	TestEqual(TEXT("Spawn in South Entry Vestibule (Floor 1)"), RoomAt(float(T.PlayerSpawnXY().X), float(T.PlayerSpawnXY().Y), FloorZ(0) + 1.f), RoomIdAtCell(0, 1, 0));
	TestEqual(TEXT("Floor 2 Royal Audience Hall lookup by Z"), RoomAt(-33.5f, -33.5f, FloorZ(1) + 1.f), RoomIdAtCell(1, 1, 1));
	TestEqual(TEXT("Floor 2 High Royal Council lookup by Z"), RoomAt(33.5f, -33.5f, FloorZ(1) + 1.f), RoomIdAtCell(4, 1, 1));
	TestEqual(TEXT("Floor 2 Grand Imperial Ballroom lookup by Z"), RoomAt(33.5f, 33.5f, FloorZ(1) + 1.f), RoomIdAtCell(4, 4, 1));
	TestEqual(TEXT("Floor 3 High Sovereign Hall lookup by Z"), RoomAt(-33.5f, -33.5f, FloorZ(2) + 1.f), RoomIdAtCell(1, 1, 2));
	TestEqual(TEXT("Floor 3 High Imperial Throne lookup by Z"), RoomAt(33.5f, -33.5f, FloorZ(2) + 1.f), RoomIdAtCell(4, 1, 2));
	TestEqual(TEXT("Floor 3 Grand Heraldic Hall lookup by Z"), RoomAt(-33.5f, 33.5f, FloorZ(2) + 1.f), RoomIdAtCell(1, 4, 2));
	TestEqual(TEXT("Floor 3 Celestial Ballroom lookup by Z"), RoomAt(33.5f, 33.5f, FloorZ(2) + 1.f), RoomIdAtCell(4, 4, 2));
	TestEqual(TEXT("Floor 4 High Citadel Throne lookup by Z"), RoomAt(-33.5f, -33.5f, FloorZ(3) + 1.f), RoomIdAtCell(1, 1, 3));
	TestEqual(TEXT("Floor 4 Zenith Imperial Hall lookup by Z"), RoomAt(33.5f, -33.5f, FloorZ(3) + 1.f), RoomIdAtCell(4, 1, 3));
	TestEqual(TEXT("Floor 4 Zenith Tourney Hall lookup by Z"), RoomAt(-33.5f, 33.5f, FloorZ(3) + 1.f), RoomIdAtCell(1, 4, 3));
	TestEqual(TEXT("Floor 4 Sovereign Sky Throne lookup by Z"), RoomAt(33.5f, 33.5f, FloorZ(3) + 1.f), RoomIdAtCell(4, 4, 3));
	TestEqual(TEXT("Floor 5 Apex Imperial Hall lookup by Z"), RoomAt(-33.5f, -33.5f, FloorZ(4) + 1.f), RoomIdAtCell(1, 1, 4));
	TestEqual(TEXT("Floor 5 Apex Sovereign Throne lookup by Z"), RoomAt(33.5f, -33.5f, FloorZ(4) + 1.f), RoomIdAtCell(4, 1, 4));
	TestEqual(TEXT("Floor 5 Crown Sky Ballroom lookup by Z"), RoomAt(33.5f, 33.5f, FloorZ(4) + 1.f), RoomIdAtCell(4, 4, 4));
	TestEqual(TEXT("Rooftop Z maps to RoofFloorIndex"), FloorIndexAtZ(RoofZ + 1.f), RoofFloorIndex);
	TestEqual(TEXT("Rooftop has no enclosed RoomId"), RoomAt(0.f, 0.f, RoofZ + 1.f), INDEX_NONE);
	TestTrue(TEXT("Rooftop center is walkable"), IsWalkableXY(0.f, 0.f, RoofFloorIndex));
	TestFalse(TEXT("Rooftop SW stairwell hole is not flat deck"), IsWalkableXY(-56.f, -13.f, RoofFloorIndex));
	TestTrue(TEXT("Spawn is walkable"), T.IsWalkable(float(T.PlayerSpawnXY().X), float(T.PlayerSpawnXY().Y)));
	TestTrue(TEXT("Part 4 Imperial Ballroom center is walkable"), T.IsWalkable(33.5f, 33.5f));
	TestFalse(TEXT("Outside outer curtain wall is not walkable"), T.IsWalkable(66.f, 0.f));

	// 180 total enclosed rooms: 36 on each of Floors 1-5!
	TestEqual(TEXT("180 total halls/chambers across complete Floors 1-5"), Rooms().Num(), 180);
	int32 PerFloorQ[NumFloors][5] = {};
	for (const FRoomSpec& R : Rooms())
	{
		if (R.Floor >= 0 && R.Floor < NumFloors) { PerFloorQ[R.Floor][R.Quarter]++; }
		TestTrue(FString::Printf(TEXT("Room %s has positive area"), R.Name), R.AreaM2() > 300.f);
		const FVector2D C = R.Center();
		TestEqual(FString::Printf(TEXT("Center maps back to %s"), R.Name), RoomAt(float(C.X), float(C.Y), R.BaseFloorZ() + 1.f), R.Id);
	}
	for (int32 F = 0; F < NumFloors; ++F)
	{
		for (int32 Q = 1; Q <= 4; ++Q)
		{
			TestEqual(FString::Printf(TEXT("Floor %d Part %d has 9 rooms"), F + 1, Q), PerFloorQ[F][Q], 9);
		}
	}

	// Only the 4 outer Floor-1 fortress gatehouses remain (all 5 floors complete 4/4!).
	TestEqual(TEXT("4 sealed outer fortress gatehouses"), SealedGates().Num(), 4);

	// Every one of the 180 rooms has wall torches (their light: Tests/BakedLightTests.cpp).
	TestTrue(TEXT("At least 1,100 wall torches placed"), Torches().Num() >= 1100);
	TestTrue(TEXT("At least 225 standing fire braziers placed"), Braziers().Num() >= 225);
	TestEqual(TEXT("24 rooftop watch-braziers placed"), RoofBraziers().Num(), 24);
	for (const FRoomSpec& R : Rooms())
	{
		const bool bHasTorch = Torches().ContainsByPredicate([Id = R.Id](const FTorchSpec& X) { return X.RoomId == Id; });
		TestTrue(FString::Printf(TEXT("Room %s has wall torches"), R.Name), bHasTorch);
	}

	// 20 grand staircases — ALL 20 OPEN (16 inter-floor F1->F5 + 4 F5->Rooftop, 0 gated dead ends!).
	TestEqual(TEXT("20 grand staircases (all open, 0 gated)"), GrandStairs().Num(), 20);
	int32 OpenCount = 0, RoofCount = 0, GatedCount = 0;
	for (const FGrandStairSpec& St : GrandStairs())
	{
		if (St.bOpenToNextFloor)
		{
			++OpenCount;
			if (St.bOpensToRoof)
			{
				++RoofCount;
				TestEqual(TEXT("Roof stair has INDEX_NONE UpperRoomId"), St.UpperRoomId, INDEX_NONE);
				TestNearlyEqual(TEXT("Roof stair reaches RoofZ"), St.UpperEndZ, RoofZ, 0.01f);
			}
			else
			{
				TestTrue(TEXT("Inter-floor stair has matching UpperRoomId"), St.UpperRoomId != INDEX_NONE);
			}
			TestNearlyEqual(TEXT("Open switchback lower mid-flight Z"),
				FloorHeightAt((St.StartX + St.EndX) * 0.5f, (St.Y0 + St.Y1) * 0.5f, St.StartZ + 2.f),
				(St.StartZ + St.LandingZ) * 0.5f, 0.05f);
			TestNearlyEqual(TEXT("Open switchback mezzanine Z"),
				FloorHeightAt((St.LandX0 + St.LandX1) * 0.5f, (St.LandY0 + St.LandY1) * 0.5f, St.LandingZ + 0.5f),
				St.LandingZ, 0.05f);
			TestNearlyEqual(TEXT("Open switchback upper mid-flight Z"),
				FloorHeightAt((St.StartX + St.EndX) * 0.5f, (St.UpperY0 + St.UpperY1) * 0.5f, St.LandingZ + 1.5f),
				(St.LandingZ + St.UpperEndZ) * 0.5f, 0.05f);
		}
		else
		{
			++GatedCount;
		}
	}
	TestEqual(TEXT("All 20 switchback staircases open"), OpenCount, 20);
	TestEqual(TEXT("4 Floor 5 -> Rooftop staircases"), RoofCount, 4);
	TestEqual(TEXT("0 gated dead-end staircases remain"), GatedCount, 0);
	TestNearlyEqual(TEXT("Floor 2 Royal Audience Hall elevation"),
		FloorHeightAt(-33.5f, -33.5f, FloorZ(1) + 1.f), FloorZ(1), 0.05f);
	TestNearlyEqual(TEXT("Floor 2 High Royal Council dais elevation"),
		FloorHeightAt(33.5f, -33.5f, FloorZ(1) + 1.f), FloorZ(1) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 2 Grand Imperial Ballroom dais elevation"),
		FloorHeightAt(33.5f, 33.5f, FloorZ(1) + 1.f), FloorZ(1) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 3 High Sovereign Hall dais elevation"),
		FloorHeightAt(-33.5f, -33.5f, FloorZ(2) + 1.f), FloorZ(2) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 3 High Imperial Throne dais elevation"),
		FloorHeightAt(33.5f, -33.5f, FloorZ(2) + 1.f), FloorZ(2) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 3 Celestial Ballroom dais elevation"),
		FloorHeightAt(33.5f, 33.5f, FloorZ(2) + 1.f), FloorZ(2) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 3 High South Gallery elevation"),
		FloorHeightAt(-53.8f, -33.5f, FloorZ(2) + 1.f), FloorZ(2), 0.05f);
	TestNearlyEqual(TEXT("Floor 4 High Citadel Throne dais elevation"),
		FloorHeightAt(-33.5f, -33.5f, FloorZ(3) + 1.f), FloorZ(3) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 4 Zenith Imperial Hall dais elevation"),
		FloorHeightAt(33.5f, -33.5f, FloorZ(3) + 1.f), FloorZ(3) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 4 Sovereign Sky Throne dais elevation"),
		FloorHeightAt(33.5f, 33.5f, FloorZ(3) + 1.f), FloorZ(3) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 4 Zenith South Gallery elevation"),
		FloorHeightAt(-53.8f, -33.5f, FloorZ(3) + 1.f), FloorZ(3), 0.05f);
	TestNearlyEqual(TEXT("Floor 5 Apex Imperial Hall dais elevation"),
		FloorHeightAt(-33.5f, -33.5f, FloorZ(4) + 1.f), FloorZ(4) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 5 Apex Sovereign Throne dais elevation"),
		FloorHeightAt(33.5f, -33.5f, FloorZ(4) + 1.f), FloorZ(4) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Floor 5 Crown Sky Ballroom dais elevation"),
		FloorHeightAt(33.5f, 33.5f, FloorZ(4) + 1.f), FloorZ(4) + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Rooftop open courtyard elevation"),
		FloorHeightAt(-30.0f, -30.0f, RoofZ + 1.f), RoofZ, 0.05f);
	TestNearlyEqual(TEXT("Rooftop Central Sky Sanctuary dais elevation"),
		FloorHeightAt(0.0f, 0.0f, RoofZ + 1.f), RoofZ + 0.48f, 0.05f);
	TestNearlyEqual(TEXT("Rooftop SW Corner Watch-Bastion elevation"),
		FloorHeightAt(-57.0f, -57.0f, RoofZ + 1.5f), RoofZ + 1.0f, 0.05f);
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

	// 1. Solid flagstone floor and solid vaulted ceiling in ALL 72 rooms across Floor 1 + Floor 2!
	for (const FRoomSpec& R : Rooms())
	{
		// Probe off-center on open promenade (in stairwells, stay on the inner doorway promenade clear of all stairs & wells!).
		const FVector2D Probe = (R.Kind == ERoomKind::GrandStairwell)
			? FVector2D((R.GX == 0) ? (R.X1 - 2.6f) : (R.X0 + 2.6f), float(R.Center().Y))
			: FVector2D(R.X1 - 2.6f, R.Y0 + 4.4f);
		const float FZ = R.BaseFloorZ();
		const float CZ = R.TopCeilingZ();
		FHitResult FloorHit;
		const bool bFloor = Test.World->LineTraceSingleByChannel(FloorHit,
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (FZ + 2.5f) * 100.f),
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (FZ - 1.5f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("Room %s (F%d) has solid floor"), R.Name, R.Floor + 1), bFloor);
		if (bFloor)
		{
			TestNearlyEqual(FString::Printf(TEXT("Room %s (F%d) floor elevation"), R.Name, R.Floor + 1), float(FloorHit.Location.Z), FZ * 100.f, 25.f);
		}
		FHitResult CeilHit;
		const bool bCeil = Test.World->LineTraceSingleByChannel(CeilHit,
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (FZ + 2.5f) * 100.f),
			FVector(Probe.X * 100.f, Probe.Y * 100.f, (CZ + 1.5f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("Room %s (F%d) has solid ceiling"), R.Name, R.Floor + 1), bCeil);
	}

	// 2. EVERY SINGLE ONE of the 360 interior doorways (72 per floor across all 5 floors!) is unobstructed for a walking capsule!
	TestEqual(TEXT("360 interior doorways connect complete Floors 1-5"), Doorways().Num(), 360);
	for (int32 i = 0; i < Doorways().Num(); ++i)
	{
		const FDoorway& D = Doorways()[i];
		const float MidA = D.MidAlong();
		const float Z = (FloorZ(D.Floor) + 1.15f) * 100.f;
		const FVector From = D.bAlongX
			? FVector(MidA * 100.f, (D.WallMin - 1.4f) * 100.f, Z)
			: FVector((D.WallMin - 1.4f) * 100.f, MidA * 100.f, Z);
		const FVector To = D.bAlongX
			? FVector(MidA * 100.f, (D.WallMax + 1.4f) * 100.f, Z)
			: FVector((D.WallMax + 1.4f) * 100.f, MidA * 100.f, Z);
		FHitResult Sweep;
		const bool bBlocked = Test.World->SweepSingleByChannel(Sweep, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(FString::Printf(TEXT("Doorway %d F%d (%s <-> %s) unobstructed"), i, D.Floor + 1, Room(D.RoomA).Name, Room(D.RoomB).Name), bBlocked);
	}

	// 3. All 20 outer curtain walls (Floors 1-5) + all 4 Rooftop battlement safety barriers solidly contain the player!
	{
		const float Z1 = (FloorZ(0) + 1.2f) * 100.f;
		const float Z2 = (FloorZ(1) + 1.2f) * 100.f;
		const float Z3 = (FloorZ(2) + 1.2f) * 100.f;
		const float Z4 = (FloorZ(3) + 1.2f) * 100.f;
		const float Z5 = (FloorZ(4) + 1.2f) * 100.f;
		const float ZR = (RoofZ + 1.8f) * 100.f; // jumping height over the battlements!
		struct FWallCheck { const TCHAR* Name; FVector From, To; };
		const FWallCheck Checks[] = {
			{ TEXT("F1 South outer gate blocks leaving South"),         FVector(-6100.f, -3350.f, Z1), FVector(-6500.f, -3350.f, Z1) },
			{ TEXT("F1 North outer gate blocks leaving North"),         FVector( 6100.f, -3350.f, Z1), FVector( 6500.f, -3350.f, Z1) },
			{ TEXT("F1 West outer wall blocks leaving West"),           FVector( 3350.f, -6100.f, Z1), FVector( 3350.f, -6500.f, Z1) },
			{ TEXT("F1 East outer wall blocks leaving East"),           FVector( 3350.f,  6100.f, Z1), FVector( 3350.f,  6500.f, Z1) },
			{ TEXT("F2 South outer wall blocks leaving South"),         FVector(-6100.f, -3350.f, Z2), FVector(-6500.f, -3350.f, Z2) },
			{ TEXT("F2 North outer wall blocks leaving North"),         FVector( 6100.f,  3350.f, Z2), FVector( 6500.f,  3350.f, Z2) },
			{ TEXT("F2 West outer wall blocks leaving West"),           FVector(-3350.f, -6100.f, Z2), FVector(-3350.f, -6500.f, Z2) },
			{ TEXT("F2 East outer wall blocks leaving East"),           FVector( 3350.f,  6100.f, Z2), FVector( 3350.f,  6500.f, Z2) },
			{ TEXT("F3 South outer wall blocks leaving South"),         FVector(-6100.f, -3350.f, Z3), FVector(-6500.f, -3350.f, Z3) },
			{ TEXT("F3 North outer wall blocks leaving North"),         FVector( 6100.f,  3350.f, Z3), FVector( 6500.f,  3350.f, Z3) },
			{ TEXT("F3 West outer wall blocks leaving West"),           FVector( 3350.f, -6100.f, Z3), FVector( 3350.f, -6500.f, Z3) },
			{ TEXT("F3 East outer wall blocks leaving East"),           FVector( 3350.f,  6100.f, Z3), FVector( 3350.f,  6500.f, Z3) },
			{ TEXT("F4 South outer wall blocks leaving South"),         FVector(-6100.f, -3350.f, Z4), FVector(-6500.f, -3350.f, Z4) },
			{ TEXT("F4 North outer wall blocks leaving North"),         FVector( 6100.f,  3350.f, Z4), FVector( 6500.f,  3350.f, Z4) },
			{ TEXT("F4 West outer wall blocks leaving West"),           FVector(-3350.f, -6100.f, Z4), FVector(-3350.f, -6500.f, Z4) },
			{ TEXT("F4 East outer wall blocks leaving East"),           FVector( 3350.f,  6100.f, Z4), FVector( 3350.f,  6500.f, Z4) },
			{ TEXT("F5 South outer wall blocks leaving South"),         FVector(-6100.f, -3350.f, Z5), FVector(-6500.f, -3350.f, Z5) },
			{ TEXT("F5 North outer wall blocks leaving North"),         FVector( 6100.f,  3350.f, Z5), FVector( 6500.f,  3350.f, Z5) },
			{ TEXT("F5 West outer wall blocks leaving West"),           FVector(-3350.f, -6100.f, Z5), FVector(-3350.f, -6500.f, Z5) },
			{ TEXT("F5 East outer wall blocks leaving East"),           FVector( 3350.f,  6100.f, Z5), FVector( 3350.f,  6500.f, Z5) },
			{ TEXT("Rooftop South battlement barrier blocks falling"),  FVector(-6100.f, -3350.f, ZR), FVector(-6500.f, -3350.f, ZR) },
			{ TEXT("Rooftop North battlement barrier blocks falling"),  FVector( 6100.f,  3350.f, ZR), FVector( 6500.f,  3350.f, ZR) },
			{ TEXT("Rooftop West battlement barrier blocks falling"),   FVector(-3350.f, -6100.f, ZR), FVector(-3350.f, -6500.f, ZR) },
			{ TEXT("Rooftop East battlement barrier blocks falling"),   FVector( 3350.f,  6100.f, ZR), FVector( 3350.f,  6500.f, ZR) },
		};
		for (const FWallCheck& C : Checks)
		{
			FHitResult Hit;
			const bool bBlocked = Test.World->SweepSingleByChannel(Hit, C.From, C.To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
			TestTrue(C.Name, bBlocked);
		}
		// Open-air Rooftop deck solidity, elevated Corner Watch-Bastion, and unobstructed open sky overhead!
		FHitResult RoofDeckHit, RoofSkyHit, BastionHit;
		TestTrue(TEXT("Rooftop courtyard deck is solid"), Test.World->LineTraceSingleByChannel(RoofDeckHit,
			FVector(-3000.f, -3000.f, (RoofZ + 3.0f) * 100.f), FVector(-3000.f, -3000.f, (RoofZ - 1.5f) * 100.f), ECC_WorldStatic));
		TestNearlyEqual(TEXT("Rooftop courtyard elevation matches RoofZ"), float(RoofDeckHit.Location.Z), RoofZ * 100.f, 15.f);
		TestFalse(TEXT("Rooftop is open to the sky overhead"), Test.World->LineTraceSingleByChannel(RoofSkyHit,
			FVector(-3000.f, -3000.f, (RoofZ + 2.0f) * 100.f), FVector(-3000.f, -3000.f, (RoofZ + 60.0f) * 100.f), ECC_WorldStatic));
		TestTrue(TEXT("Rooftop SW Corner Watch-Bastion platform is solid"), Test.World->LineTraceSingleByChannel(BastionHit,
			FVector(-5700.f, -5700.f, (RoofZ + 3.0f) * 100.f), FVector(-5700.f, -5700.f, (RoofZ - 0.5f) * 100.f), ECC_WorldStatic));
		TestNearlyEqual(TEXT("SW Corner Watch-Bastion elevation is RoofZ + 1 m"), float(BastionHit.Location.Z), (RoofZ + 1.0f) * 100.f, 15.f);
	}

	// 4. ALL 20 Open Switchback Staircases (16 inter-floor F1->F5 + 4 F5->Rooftop) let a real player climb unobstructed!
	for (const FGrandStairSpec& St : GrandStairs())
	{
		if (!St.bOpenToNextFloor) { continue; }
		const TCHAR* Name = Room(St.RoomId).Name;
		const float LowY = (St.Y0 + St.Y1) * 0.5f;
		const float UpY = (St.UpperY0 + St.UpperY1) * 0.5f;
		const float LandX = (St.LandX0 + St.LandX1) * 0.5f;
		const float MidX = (St.StartX + St.EndX) * 0.5f;
		const float ExitDir = St.bClimbNorth ? -1.f : 1.f;

		FHitResult UpStepHit;
		const bool bUpStep = Test.World->LineTraceSingleByChannel(UpStepHit,
			FVector(MidX * 100.f, UpY * 100.f, (St.UpperEndZ + 1.5f) * 100.f),
			FVector(MidX * 100.f, UpY * 100.f, (St.LandingZ - 0.5f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("%s open upper switchback flight has solid steps"), Name), bUpStep);
		if (bUpStep)
		{
			TestNearlyEqual(FString::Printf(TEXT("%s upper flight mid-step Z"), Name), float(UpStepHit.Location.Z), ((St.LandingZ + St.UpperEndZ) * 0.5f) * 100.f, 25.f);
		}

		// Double-height open stairwell shaft directly above upper flight reaches next floor's ceiling (or open sky on Floor 5 -> Rooftop!).
		if (St.bOpensToRoof)
		{
			FHitResult SkyHit;
			const bool bSkyBlocked = Test.World->LineTraceSingleByChannel(SkyHit,
				FVector(MidX * 100.f, UpY * 100.f, (St.UpperEndZ - 0.8f) * 100.f),
				FVector(MidX * 100.f, UpY * 100.f, (RoofZ + 50.0f) * 100.f), ECC_WorldStatic);
			TestFalse(FString::Printf(TEXT("%s opens cleanly to the open Rooftop sky"), Name), bSkyBlocked);
		}
		else
		{
			const float NextCeilZ = CeilingZOf(St.Floor + 1);
			FHitResult OverheadHit;
			const bool bOverhead = Test.World->LineTraceSingleByChannel(OverheadHit,
				FVector(MidX * 100.f, UpY * 100.f, (St.UpperEndZ - 0.8f) * 100.f),
				FVector(MidX * 100.f, UpY * 100.f, (NextCeilZ + 1.5f) * 100.f), ECC_WorldStatic);
			TestTrue(FString::Printf(TEXT("%s double-height stairwell reaches F%d ceiling"), Name, St.Floor + 2), bOverhead);
			if (bOverhead)
			{
				TestTrue(FString::Printf(TEXT("%s has no lower ceiling blocking stairwell shaft"), Name), OverheadHit.Location.Z > (NextCeilZ - 1.2f) * 100.f);
			}
		}

		FHitResult ShaftCheck;
		const bool bShaftBlocked = Test.World->SweepSingleByChannel(ShaftCheck,
			FVector(St.EndX * 100.f, UpY * 100.f, (St.LandingZ + 1.45f) * 100.f),
			FVector(St.StartX * 100.f, UpY * 100.f, (St.UpperEndZ + 1.45f) * 100.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(FString::Printf(TEXT("%s upper switchback flight to F%d is unobstructed"), Name, St.Floor + 2), bShaftBlocked);

		FHitResult ExitCheck;
		const bool bExitBlocked = Test.World->SweepSingleByChannel(ExitCheck,
			FVector(St.StartX * 100.f, UpY * 100.f, (St.UpperEndZ + 1.15f) * 100.f),
			FVector((St.StartX + ExitDir * 3.0f) * 100.f, UpY * 100.f, (St.UpperEndZ + 1.15f) * 100.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(FString::Printf(TEXT("Stepping off %s upper flight onto F%d is unobstructed"), Name, St.Floor + 2), bExitBlocked);

		FHitResult TurnCheck;
		const bool bTurnBlocked = Test.World->SweepSingleByChannel(TurnCheck,
			FVector(LandX * 100.f, LowY * 100.f, (St.LandingZ + 1.15f) * 100.f),
			FVector(LandX * 100.f, UpY * 100.f, (St.LandingZ + 1.15f) * 100.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(FString::Printf(TEXT("%s mezzanine turn from lower to upper flight is unobstructed"), Name), bTurnBlocked);
	}

	// 5. All 9 staircases have solid mezzanine landings & all 4 gated starter flights have sealed wrought-iron gates!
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
		if (!St.bOpenToNextFloor)
		{
			FHitResult GateHit;
			const bool bGateBlocks = Test.World->SweepSingleByChannel(GateHit,
				FVector(MX * 100.f, (St.GateY - 1.2f) * 100.f, (St.LandingZ + 1.1f) * 100.f),
				FVector(MX * 100.f, (St.GateY + 1.2f) * 100.f, (St.LandingZ + 1.1f) * 100.f),
				FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
			TestTrue(FString::Printf(TEXT("Stairwell %s iron gate blocks further ascent"), Room(St.RoomId).Name), bGateBlocks);
		}
	}

	// 6. Animated real flames (M_Flame), no lamps + lean mobile instance budget!
	UCastleFlameComponent* Flames = Castle->FindComponentByClass<UCastleFlameComponent>();
	if (TestNotNull(TEXT("Animated castle torch flames component created"), Flames))
	{
		TestTrue(TEXT("Flames cover all wall torches, braziers, and hearths"), Flames->NumFlames() >= Torches().Num() + Braziers().Num());

		// Only what could be in the picture is animated (the phone's processor time).
		using F = UCastleFlameComponent;
		const FVector Eye(0.f, 0.f, 200.f), East(1.f, 0.f, 0.f);
		TestTrue(TEXT("Ahead is in view"), F::IsInView(FVector(9000.f, 0.f, 200.f), 500.f, Eye, East));
		TestTrue(TEXT("Beyond the picture's edge still counts (quick turns)"), F::IsInView(FVector(3000.f, 9000.f, 200.f), 100.f, Eye, East));
		TestFalse(TEXT("Far behind is not"), F::IsInView(FVector(-9000.f, 0.f, 200.f), 500.f, Eye, East));
		TestTrue(TEXT("Close behind is"), F::IsInView(FVector(-700.f, 0.f, 200.f), 100.f, Eye, East));
		TestTrue(TEXT("Flames are split into a few groups"), Flames->NumGroups() >= 16 && Flames->NumGroups() <= 112);
		Flames->Animate(0.03f, Eye, FVector::ZeroVector);
		TestEqual(TEXT("No camera yet: every flame"), Flames->NumFlamesAnimated(), Flames->NumFlames());
		const FVector Corner(-5700.f, -3100.f, 220.f);
		Flames->Animate(0.03f, Corner, -East);
		AddInfo(FString::Printf(TEXT("%d groups; looking away: %d of %d flames"), Flames->NumGroups(), Flames->NumFlamesAnimated(),
			Flames->NumFlames()));
		TestTrue(TEXT("Looking away from the castle: few flames"), Flames->NumFlamesAnimated() > 0 && Flames->NumFlamesAnimated() < Flames->NumFlames() / 2);
		// Straight down the castle's length: the far flames only every few frames.
		int32 Most = 0, Least = MAX_int32;
		for (int32 i = 0; i < 12; ++i)
		{
			Flames->Animate(0.03f, Corner, East);
			Most = FMath::Max(Most, Flames->NumFlamesAnimated());
			Least = FMath::Min(Least, Flames->NumFlamesAnimated());
		}
		AddInfo(FString::Printf(TEXT("Looking down the castle: %d to %d flames a frame"), Least, Most));
		TestTrue(TEXT("Far flames move seldom"), Most < Flames->NumFlames() * 3 / 4);
	}
	TArray<UPointLightComponent*> Lights;
	Castle->GetComponents(Lights);
	TestEqual(TEXT("No torch is a real light"), Lights.Num(), 0);

	int32 Instances = 0;
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Castle->GetComponents(ISMs);
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		Instances += ISM->GetInstanceCount();
	}
	AddInfo(FString::Printf(TEXT("Grand Castle (Floors 1-5 full + Rooftop, 98304 m2, 180 halls): %d ISM components (%d instances), %d point lights"), ISMs.Num(), Instances, Lights.Num()));
	TestTrue(TEXT("Grand Castle stays well within mobile instance budget"), Instances > 400 && Instances < 4000);

	// 7. Game mode spawns ZERO enemies in Grand Castle mode.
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
		TestTrue(TEXT("Uses Grand Castle arcade music"), GM->GetMusicState().Mode == EMusicMode::GrandCastle);
		GM->Destroy();
	}

	Castle->Destroy();
	return true;
}

#endif
