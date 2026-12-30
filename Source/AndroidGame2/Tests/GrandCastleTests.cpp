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

	// Floors 1-4 (COMPLETE 4/4 each = 16,384 m², 36 rooms per floor) = 65,536 m², 144 rooms across 4 storeys!
	TestEqual(TEXT("Floor 1: all 4 quarters built"), BuiltQuarters, 4);
	TestEqual(TEXT("Floor 2: all 4 quarters built"), Floor2BuiltQuarters, 4);
	TestEqual(TEXT("Floor 3: all 4 quarters built"), Floor3BuiltQuarters, 4);
	TestEqual(TEXT("Floor 4: all 4 quarters built"), Floor4BuiltQuarters, 4);
	TestNearlyEqual(TEXT("Floor 1 footprint is 16,384 m²"), FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 2 footprint is 16,384 m²"), Floor2FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 3 footprint is 16,384 m²"), Floor3FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 4 footprint is 16,384 m²"), Floor4FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Total footprint is 65,536 m²"), TotalFootprintAreaM2, 65536.f, 1.f);
	TestTrue(TEXT("Floor 1 walkable area exceeds 14,500 m²"), InteriorWalkableAreaM2(0) >= 14500.f && InteriorWalkableAreaM2(0) <= 16500.f);
	TestTrue(TEXT("Floor 2 walkable area exceeds 14,000 m²"), InteriorWalkableAreaM2(1) >= 14000.f && InteriorWalkableAreaM2(1) <= 16500.f);
	TestTrue(TEXT("Floor 3 walkable area exceeds 14,000 m²"), InteriorWalkableAreaM2(2) >= 14000.f && InteriorWalkableAreaM2(2) <= 16500.f);
	TestTrue(TEXT("Floor 4 walkable area exceeds 14,000 m²"), InteriorWalkableAreaM2(3) >= 14000.f && InteriorWalkableAreaM2(3) <= 16500.f);
	TestTrue(TEXT("Floor 2 elevation cleanly clears Floor 1 ceiling"), FloorZ(1) > CeilingZOf(0) && FloorZ(1) - FloorZ(0) >= 6.f);
	TestTrue(TEXT("Floor 3 elevation cleanly clears Floor 2 ceiling"), FloorZ(2) > CeilingZOf(1) && FloorZ(2) - FloorZ(1) >= 6.f);
	TestTrue(TEXT("Floor 4 elevation cleanly clears Floor 3 ceiling"), FloorZ(3) > CeilingZOf(2) && FloorZ(3) - FloorZ(2) >= 6.f);
	TestTrue(TEXT("Floor 5 elevation cleanly clears Floor 4 ceiling"), FloorZ(4) > CeilingZOf(3) && FloorZ(4) - FloorZ(3) >= 6.f);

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
	TestTrue(TEXT("Spawn is walkable"), T.IsWalkable(float(T.PlayerSpawnXY().X), float(T.PlayerSpawnXY().Y)));
	TestTrue(TEXT("Part 4 Imperial Ballroom center is walkable"), T.IsWalkable(33.5f, 33.5f));
	TestFalse(TEXT("Outside outer curtain wall is not walkable"), T.IsWalkable(66.f, 0.f));

	// 144 total rooms: 36 on Floor 1 + 36 on Floor 2 + 36 on Floor 3 + 36 on Floor 4!
	TestEqual(TEXT("144 total halls/chambers across complete Floors 1-4"), Rooms().Num(), 144);
	int32 Floor1PerQ[5] = {};
	int32 Floor2PerQ[5] = {};
	int32 Floor3PerQ[5] = {};
	int32 Floor4PerQ[5] = {};
	for (const FRoomSpec& R : Rooms())
	{
		if (R.Floor == 0) { Floor1PerQ[R.Quarter]++; }
		else if (R.Floor == 1) { Floor2PerQ[R.Quarter]++; }
		else if (R.Floor == 2) { Floor3PerQ[R.Quarter]++; }
		else if (R.Floor == 3) { Floor4PerQ[R.Quarter]++; }
		TestTrue(FString::Printf(TEXT("Room %s has positive area"), R.Name), R.AreaM2() > 300.f);
		const FVector2D C = R.Center();
		TestEqual(FString::Printf(TEXT("Center maps back to %s"), R.Name), RoomAt(float(C.X), float(C.Y), R.BaseFloorZ() + 1.f), R.Id);
	}
	for (int32 Q = 1; Q <= 4; ++Q)
	{
		TestEqual(FString::Printf(TEXT("Floor 1 Part %d has 9 rooms"), Q), Floor1PerQ[Q], 9);
		TestEqual(FString::Printf(TEXT("Floor 2 Part %d has 9 rooms"), Q), Floor2PerQ[Q], 9);
		TestEqual(FString::Printf(TEXT("Floor 3 Part %d has 9 rooms"), Q), Floor3PerQ[Q], 9);
		TestEqual(FString::Printf(TEXT("Floor 4 Part %d has 9 rooms"), Q), Floor4PerQ[Q], 9);
	}

	// Only the 4 outer Floor-1 fortress gatehouses remain (all 4 floors complete 4/4!).
	TestEqual(TEXT("4 sealed outer fortress gatehouses"), SealedGates().Num(), 4);

	// Every one of the 144 rooms has wall torches (their light: Tests/BakedLightTests.cpp).
	TestTrue(TEXT("At least 900 wall torches placed"), Torches().Num() >= 900);
	TestTrue(TEXT("At least 180 standing fire braziers placed"), Braziers().Num() >= 180);
	for (const FRoomSpec& R : Rooms())
	{
		const bool bHasTorch = Torches().ContainsByPredicate([Id = R.Id](const FTorchSpec& X) { return X.RoomId == Id; });
		TestTrue(FString::Printf(TEXT("Room %s has wall torches"), R.Name), bHasTorch);
	}

	// 16 grand staircases (4 open F1->F2 + 4 open F2->F3 + 4 open F3->F4 + 4 gated F4->F5).
	TestEqual(TEXT("16 grand staircases (12 open + 4 gated)"), GrandStairs().Num(), 16);
	int32 OpenCount = 0, GatedCount = 0;
	for (const FGrandStairSpec& St : GrandStairs())
	{
		if (St.bOpenToNextFloor)
		{
			TestTrue(TEXT("Has matching UpperRoomId"), St.UpperRoomId != INDEX_NONE);
			++OpenCount;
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
	TestEqual(TEXT("12 open switchback staircases (4 F1->F2 + 4 F2->F3 + 4 F3->F4)"), OpenCount, 12);
	TestEqual(TEXT("4 gated Floor 4->5 starter staircases (SW, NW, SE, NE)"), GatedCount, 4);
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

	// 2. EVERY SINGLE ONE of the 288 interior doorways (72 per floor across all 4 floors!) is unobstructed for a walking capsule!
	TestEqual(TEXT("288 interior doorways connect complete Floors 1-4"), Doorways().Num(), 288);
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

	// 3. All 16 outer curtain walls (South/North/West/East on Floors 1-4) solidly contain the player!
	{
		const float Z1 = (FloorZ(0) + 1.2f) * 100.f;
		const float Z2 = (FloorZ(1) + 1.2f) * 100.f;
		const float Z3 = (FloorZ(2) + 1.2f) * 100.f;
		const float Z4 = (FloorZ(3) + 1.2f) * 100.f;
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
		};
		for (const FWallCheck& C : Checks)
		{
			FHitResult Hit;
			const bool bBlocked = Test.World->SweepSingleByChannel(Hit, C.From, C.To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
			TestTrue(C.Name, bBlocked);
		}
	}

	// 4. ALL 5 Open Switchback Staircases (4 F1->F2 + SW F2->F3) let a real player walk smoothly to the next floor unobstructed!
	for (const FGrandStairSpec& St : GrandStairs())
	{
		if (!St.bOpenToNextFloor) { continue; }
		const TCHAR* Name = Room(St.RoomId).Name;
		const float LowY = (St.Y0 + St.Y1) * 0.5f;
		const float UpY = (St.UpperY0 + St.UpperY1) * 0.5f;
		const float LandX = (St.LandX0 + St.LandX1) * 0.5f;
		const float MidX = (St.StartX + St.EndX) * 0.5f;
		const float ExitDir = St.bClimbNorth ? -1.f : 1.f;
		const float NextCeilZ = CeilingZOf(St.Floor + 1);

		FHitResult UpStepHit;
		const bool bUpStep = Test.World->LineTraceSingleByChannel(UpStepHit,
			FVector(MidX * 100.f, UpY * 100.f, (St.UpperEndZ + 1.5f) * 100.f),
			FVector(MidX * 100.f, UpY * 100.f, (St.LandingZ - 0.5f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("%s open upper switchback flight has solid steps"), Name), bUpStep);
		if (bUpStep)
		{
			TestNearlyEqual(FString::Printf(TEXT("%s upper flight mid-step Z"), Name), float(UpStepHit.Location.Z), ((St.LandingZ + St.UpperEndZ) * 0.5f) * 100.f, 25.f);
		}

		// Double-height open stairwell shaft directly above upper flight must open cleanly up to the next floor's ceiling!
		FHitResult OverheadHit;
		const bool bOverhead = Test.World->LineTraceSingleByChannel(OverheadHit,
			FVector(MidX * 100.f, UpY * 100.f, (St.UpperEndZ - 0.8f) * 100.f),
			FVector(MidX * 100.f, UpY * 100.f, (NextCeilZ + 1.5f) * 100.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("%s double-height stairwell reaches F%d ceiling"), Name, St.Floor + 2), bOverhead);
		if (bOverhead)
		{
			TestTrue(FString::Printf(TEXT("%s has no lower ceiling blocking stairwell shaft"), Name), OverheadHit.Location.Z > (NextCeilZ - 1.2f) * 100.f);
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
		TestTrue(TEXT("Flames are split into a few groups"), Flames->NumGroups() >= 16 && Flames->NumGroups() <= 80);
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
	AddInfo(FString::Printf(TEXT("Grand Castle (Floors 1-4 full 4/4, 65536 m2, 144 halls): %d ISM components (%d instances), %d point lights"), ISMs.Num(), Instances, Lights.Num()));
	TestTrue(TEXT("Grand Castle stays well within mobile instance budget"), Instances > 400 && Instances < 3000);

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
		TestTrue(TEXT("Uses gothic castle music"), GM->GetMusicState().Mode == EMusicMode::Castle);
		GM->Destroy();
	}

	Castle->Destroy();
	return true;
}

#endif
