#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/LakeGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "World/BigCastleLayout.h"
#include "World/BigCastleTorches.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"

namespace BigCastleTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FBigCastleTestWorld
	{
		UWorld* World = nullptr;
		FBigCastleTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BigCastleTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			FURL URL;
			URL.AddOption(TEXT("BigCastle"));
			URL.AddOption(TEXT("NewGame"));
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
		}
		~FBigCastleTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigCastleLayoutTest, "AndroidGame2.World.BigCastleLayout", BigCastleTestsLocal::Flags)
bool FBigCastleLayoutTest::RunTest(const FString& Parameters)
{
	using namespace BigCastleLayout;

	// Floor 1 built area: all 4 quarters (4 x 3,600 m^2 = 14,400 m^2, full 120 x 120 m footprint).
	TestNearlyEqual(TEXT("One quarter area is 3,600 m^2"), QuarterAreaSqM, 3600.f, 1.f);
	TestEqual(TEXT("All four quarters built"), BuiltQuarters, 4);
	TestNearlyEqual(TEXT("Built Floor 1 (Q1 + Q2 + Q3 + Q4) footprint is 14,400 m^2"), BuiltAreaSqM, 14400.f, 1.f);
	TestNearlyEqual(TEXT("Storey height ready for Floor 2"), StoreyHeight, 6.0f, 0.01f);

	const FLakeTerrain T = FLakeTerrain::MakeBigCastle();
	TestTrue(TEXT("BigCastle flag set"), T.bBigCastle);
	TestFalse(TEXT("Not Survival 1"), T.bArena);
	TestFalse(TEXT("Not Ruins"), T.bRuins);
	TestFalse(TEXT("Not Castle Defence"), T.bCastle);
	TestFalse(TEXT("Never Lake underwater"), T.IsUnderWater(PlayerSpawnXY().X, PlayerSpawnXY().Y));
	TestEqual(TEXT("Spawn in Q1 Dungeon Cell Block"), T.PlayerSpawnXY(), PlayerSpawnXY());
	TestTrue(TEXT("Spawn is inside castle"), IsInsideCastle(PlayerSpawnXY().X, PlayerSpawnXY().Y));
	TestTrue(TEXT("Spawn room label identifies Q1 Dungeon"), RoomLabelAt(PlayerSpawnXY()).Contains(TEXT("DUNGEON")));

	// Verify rooms exist across all 4 quarters.
	int32 Q1Rooms = 0, Q2Rooms = 0, Q3Rooms = 0, Q4Rooms = 0;
	for (const FRoom& R : Rooms())
	{
		if (R.Quarter == EQuarter::Q1_SouthWest) { ++Q1Rooms; }
		if (R.Quarter == EQuarter::Q2_SouthEast) { ++Q2Rooms; }
		if (R.Quarter == EQuarter::Q3_NorthWest) { ++Q3Rooms; }
		if (R.Quarter == EQuarter::Q4_NorthEast) { ++Q4Rooms; }
	}
	TestTrue(TEXT("Quarter 1 has at least 6 named rooms"), Q1Rooms >= 6);
	TestTrue(TEXT("Quarter 2 has at least 6 named rooms"), Q2Rooms >= 6);
	TestTrue(TEXT("Quarter 3 has at least 6 named rooms"), Q3Rooms >= 6);
	TestTrue(TEXT("Quarter 4 has at least 6 named rooms"), Q4Rooms >= 6);

	// Verify torches cover all four quarters richly.
	int32 Q1Torches = 0, Q2Torches = 0, Q3Torches = 0, Q4Torches = 0;
	for (const FTorchSpec& Torch : Torches())
	{
		if (Torch.PosM.Y >= 0.f)
		{
			if (Torch.PosM.X < 0.f) { ++Q3Torches; } else { ++Q4Torches; }
		}
		else
		{
			if (Torch.PosM.X < 0.f) { ++Q1Torches; } else { ++Q2Torches; }
		}
	}
	TestTrue(TEXT("Quarter 1 has >= 25 torches/braziers"), Q1Torches >= 25);
	TestTrue(TEXT("Quarter 2 has >= 25 torches/braziers"), Q2Torches >= 25);
	TestTrue(TEXT("Quarter 3 has >= 25 torches/braziers"), Q3Torches >= 25);
	TestTrue(TEXT("Quarter 4 has >= 25 torches/braziers"), Q4Torches >= 25);

	// Elevation checks: sunken Granary & Undercroft, raised Council & Throne daises, Cistern water vs bridges, 4 elevated balconies.
	TestNearlyEqual(TEXT("Lower Granary Vault floor sunken to -0.6 m"), GroundZAt(-44.f, -25.5f), SunkenFloorZ, 0.01f);
	TestNearlyEqual(TEXT("Q4 Sunken Grand Undercroft floor sunken to -0.6 m"), GroundZAt(16.f, 30.f), SunkenFloorZ, 0.01f);
	TestNearlyEqual(TEXT("Royal Council Chamber dais raised to +0.6 m"), GroundZAt(55.f, -25.5f), CouncilDaisZ, 0.01f);
	TestNearlyEqual(TEXT("Sovereign Throne dais raised to +0.6 m"), GroundZAt(-17.5f, 55.f), ThroneDaisZ, 0.01f);
	TestTrue(TEXT("Cloister courtyard sky well detected"), IsInCloisterSkyWell(-41.5f, 30.f));
	TestTrue(TEXT("Cistern pool detected as water"), IsOverCisternWater(8.f, -43.f));
	TestFalse(TEXT("Cistern N-S stone bridge is dry"), IsOverCisternWater(15.f, -47.5f));
	TestFalse(TEXT("Cistern E-W stone bridge is dry"), IsOverCisternWater(9.f, -47.5f));
	TestNearlyEqual(TEXT("Guardhouse overlook balcony floor at +2.8 m"), FloorZAt(FVector(-18.f, -33.f, 3.0f)), 2.8f, 0.05f);
	TestNearlyEqual(TEXT("War Hall overlook balcony floor at +2.8 m"), FloorZAt(FVector(4.f, -33.f, 3.0f)), 2.8f, 0.05f);
	TestNearlyEqual(TEXT("Q3 Royal overlook balcony floor at +2.8 m"), FloorZAt(FVector(-30.f, 42.5f, 3.0f)), 2.8f, 0.05f);
	TestNearlyEqual(TEXT("Q4 Command overlook balcony floor at +2.8 m"), FloorZAt(FVector(4.f, 42.5f, 3.0f)), 2.8f, 0.05f);

	// Complete Floor 2 (all 4 quarters = 14,400 m^2) layout & elevation checks!
	TestEqual(TEXT("All four Floor 2 quarters built (4/4)"), Floor2BuiltQuarters, 4);
	TestNearlyEqual(TEXT("Complete Floor 2 built area = 14,400 m^2"), Floor2BuiltAreaSqM, 14400.f, 1.f);
	int32 F2Rooms = 0, F2Torches = 0;
	for (const FRoom& R : Rooms()) { if (R.Floor == 2) { ++F2Rooms; } }
	for (const FTorchSpec& Torch : Torches()) { if (Torch.PosM.Z >= Floor2Z) { ++F2Torches; } }
	TestTrue(TEXT("Complete Floor 2 has >= 28 rooms (24 halls + 4 Upper Bastion Towers)"), F2Rooms >= 28);
	TestTrue(TEXT("Complete Floor 2 has >= 120 torches/braziers/fireplaces"), F2Torches >= 120);
	TestTrue(TEXT("Floor 2 room label differs from Floor 1 at same XY (Q1)"),
		RoomLabelAt(FVector(-44.f, -25.5f, Floor2Z + 1.f)) != RoomLabelAt(FVector(-44.f, -25.5f, 1.f)));
	TestTrue(TEXT("Floor 2 room label differs from Floor 1 at same XY (Q2)"),
		RoomLabelAt(FVector(44.f, -25.5f, Floor2Z + 1.f)) != RoomLabelAt(FVector(44.f, -25.5f, 1.f)));
	TestTrue(TEXT("Floor 2 room label differs from Floor 1 at same XY (Q3)"),
		RoomLabelAt(FVector(-17.5f, 48.f, Floor2Z + 1.f)) != RoomLabelAt(FVector(-17.5f, 48.f, 1.f)));
	TestTrue(TEXT("Floor 2 room label differs from Floor 1 at same XY (Q4)"),
		RoomLabelAt(FVector(17.5f, 48.f, Floor2Z + 1.f)) != RoomLabelAt(FVector(17.5f, 48.f, 1.f)));
	TestNearlyEqual(TEXT("Floor 2 Q1 deck elevation is 6.0 m"), FloorZAt(FVector(-44.f, -25.5f, Floor2Z + 0.5f)), Floor2Z, 0.02f);
	TestNearlyEqual(TEXT("Floor 2 Q2 deck elevation is 6.0 m"), FloorZAt(FVector(44.f, -25.5f, Floor2Z + 0.5f)), Floor2Z, 0.02f);
	TestNearlyEqual(TEXT("Floor 2 Q3 deck elevation is 6.0 m"), FloorZAt(FVector(-15.5f, 4.5f, Floor2Z + 0.5f)), Floor2Z, 0.02f);
	TestNearlyEqual(TEXT("Floor 2 Q3 Upper Crown dais elevation is 6.6 m"), FloorZAt(FVector(-17.5f, 55.f, Floor2CrownDaisZ + 0.5f)), Floor2CrownDaisZ, 0.02f);
	TestNearlyEqual(TEXT("Floor 2 Q4 deck elevation is 6.0 m"), FloorZAt(FVector(17.5f, 46.f, Floor2Z + 0.5f)), Floor2Z, 0.02f);
	TestTrue(TEXT("Q1 stair well is open down to stairs"), FloorZAt(FVector(-13.f, -34.45f, Floor2Z + 0.2f)) < Floor2Z - 0.5f);
	TestTrue(TEXT("Q2 stair well is open down to stairs"), FloorZAt(FVector(9.f, -34.45f, Floor2Z + 0.2f)) < Floor2Z - 0.5f);
	TestTrue(TEXT("Q3 stair well is open down to stairs"), FloorZAt(FVector(-25.f, 41.55f, Floor2Z + 0.2f)) < Floor2Z - 0.5f);
	TestTrue(TEXT("Q4 stair well is open down to stairs"), FloorZAt(FVector(9.f, 41.55f, Floor2Z + 0.2f)) < Floor2Z - 0.5f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigCastleWorldBuildTest, "AndroidGame2.World.BigCastleBuild", BigCastleTestsLocal::Flags)
bool FBigCastleWorldBuildTest::RunTest(const FString& Parameters)
{
	using namespace BigCastleLayout;
	BigCastleTestsLocal::FBigCastleTestWorld Test;
	ALakeWorld* WorldActor = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("BigCastle world actor spawned"), WorldActor))
	{
		return false;
	}
	TestTrue(TEXT("World built in BigCastle mode"), WorldActor->IsBigCastle());
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}

	// Verify torches & mobile-friendly dynamic light pool exist.
	const UBigCastleTorchesComponent* Torches = WorldActor->GetBigCastleTorches();
	if (TestNotNull(TEXT("BigCastleTorches component built"), Torches))
	{
		TestTrue(TEXT("At least 230 torches & braziers placed across complete Floor 1 + Floor 2"), Torches->GetTorchCount() >= 230);
		TestTrue(TEXT("Flame quad capacity covers every Big Castle torch"), Torches->GetTorchCount() <= UBigCastleTorchesComponent::MaxFlameQuads);
		TestEqual(TEXT("12 pooled flickering point lights"), Torches->GetLightPoolCount(), UBigCastleTorchesComponent::LightPoolSize);
	}

	// 1. Solid floor AND overhead ceiling collision in EVERY key room across all 4 quarters!
	struct FRoomCheck { const TCHAR* Name; FVector2D XY; float ExpectedFloorZ; bool bOpenSky; };
	const FRoomCheck Checks[] = {
		{ TEXT("Q1 Dungeon Spawn"),        PlayerSpawnXY(),                            FloorZ, false },
		{ TEXT("Q1 SW Bastion Tower"),     SWBastionCenter() + FVector2D(1.5f, 0.f),   FloorZ, false },
		{ TEXT("Q1 Garrison Guardroom"),   FVector2D(-24.f, -43.f),                    FloorZ, false },
		{ TEXT("Q1 Vaulted Cellar"),       FVector2D(-8.f, -47.5f),                    FloorZ, false },
		{ TEXT("Q1 Lower Granary Vault"),  FVector2D(-44.f, -25.5f),                   SunkenFloorZ, false },
		{ TEXT("Q1 Guardhouse"),           FVector2D(-15.f, -20.f),                    FloorZ, false },
		{ TEXT("Q1 Spine West"),           FVector2D(-35.f, -8.0f),                    FloorZ, false },
		{ TEXT("Q1/Q2 Spine Crossing"),    FVector2D(0.f, -11.5f),                     FloorZ, false },
		{ TEXT("Q2 Spine East"),           FVector2D(35.f, -8.0f),                     FloorZ, false },
		{ TEXT("Q2 Great War Hall"),       FVector2D(15.f, -20.5f),                    FloorZ, false },
		{ TEXT("Q2 Cistern Bridge"),       FVector2D(15.f, -47.5f),                    FloorZ, false },
		{ TEXT("Q2 Royal Council Nave"),   FVector2D(36.f, -25.5f),                    FloorZ, false },
		{ TEXT("Q2 Royal Council Dais"),   FVector2D(54.2f, -25.5f),                   CouncilDaisZ, false },
		{ TEXT("Q2 Library Archive"),      FVector2D(38.f, -43.5f),                    FloorZ, false },
		{ TEXT("Q2 East Armory"),          FVector2D(52.5f, -43.5f),                   FloorZ, false },
		{ TEXT("Q2 SE Bastion Tower"),     SEBastionCenter() + FVector2D(-1.5f, 0.f),  FloorZ, false },
		{ TEXT("Q3 Carpenter Workshop"),   FVector2D(-44.5f, 4.5f),                    FloorZ, false },
		{ TEXT("Q3 Knight's Rotunda"),     FVector2D(-15.5f, 4.5f),                    FloorZ, false },
		{ TEXT("Q3 Cloister Gallery"),     FVector2D(-54.5f, 30.f),                    FloorZ, false },
		{ TEXT("Q3 Cloister Open Sky"),    FVector2D(-45.5f, 30.f),                    FloorZ, true  },
		{ TEXT("Q3 Inner Garrison Hall"),  FVector2D(-12.5f, 25.f),                    FloorZ, false },
		{ TEXT("Q3 North Barracks"),       FVector2D(-46.5f, 44.f),                    FloorZ, false },
		{ TEXT("Q3 NW Bastion Tower"),     NWBastionCenter() + FVector2D(1.5f, 0.f),   FloorZ, false },
		{ TEXT("Q3 Throne Hall Nave"),     FVector2D(-17.5f, 44.f),                    FloorZ, false },
		{ TEXT("Q3 Sovereign Dais"),       FVector2D(-17.5f, 54.5f),                   ThroneDaisZ, false },
		{ TEXT("Q4 Grand Foundry"),        FVector2D(15.f, 4.5f),                      FloorZ, false },
		{ TEXT("Q4 Royal Wine Cellar"),    FVector2D(41.f, 10.f),                      FloorZ, false },
		{ TEXT("Q4 Sunken Undercroft"),    FVector2D(11.f, 30.f),                      SunkenFloorZ, false },
		{ TEXT("Q4 Royal Treasury"),       FVector2D(42.f, 30.f),                      FloorZ, false },
		{ TEXT("Q4 Royal War Room"),       FVector2D(17.5f, 44.5f),                    FloorZ, false },
		{ TEXT("Q4 NE Keep Guardroom"),    FVector2D(46.f, 44.5f),                     FloorZ, false },
		{ TEXT("Q4 NE Bastion Tower"),     NEBastionCenter() + FVector2D(-1.5f, 0.f),  FloorZ, false },
		// Floor 2 Quarter 1 (all 6 halls + SW Bastion Upper Watchtower at Z = 6.0 m!)
		{ TEXT("F2 Q1 Upper Gothic Gallery"),  FVector2D(-35.f, -8.0f),                    Floor2Z, false },
		{ TEXT("F2 Q1 Knights' Banquet Hall"), FVector2D(-44.f, -25.5f),                   Floor2Z, false },
		{ TEXT("F2 Q1 Grand Stair Hall"),      FVector2D(-15.f, -20.f),                    Floor2Z, false },
		{ TEXT("F2 Q1 Castellan's Solar"),     FVector2D(-44.f, -43.f),                    Floor2Z, false },
		{ TEXT("F2 Q1 Royal Cartography"),     FVector2D(-24.f, -43.f),                    Floor2Z, false },
		{ TEXT("F2 Q1 Upper Armory"),          FVector2D(-8.f, -47.5f),                    Floor2Z, false },
		{ TEXT("F2 Q1 SW Bastion Upper Tower"),SWBastionCenter() + FVector2D(1.5f, 0.f),   Floor2Z, false },
		// Floor 2 Quarter 2 (all 6 halls + SE Bastion Upper Watchtower at Z = 6.0 m!)
		{ TEXT("F2 Q2 Upper Gothic Gallery"),  FVector2D(35.f, -8.0f),                     Floor2Z, false },
		{ TEXT("F2 Q2 Royal Ballroom"),        FVector2D(15.f, -20.0f),                    Floor2Z, false },
		{ TEXT("F2 Q2 High Royal Library"),    FVector2D(44.f, -25.5f),                    Floor2Z, false },
		{ TEXT("F2 Q2 Archery Gallery"),       FVector2D(15.f, -42.0f),                    Floor2Z, false },
		{ TEXT("F2 Q2 Chancellor's Treasury"), FVector2D(38.f, -42.5f),                    Floor2Z, false },
		{ TEXT("F2 Q2 East Captain's Quarters"),FVector2D(52.5f, -43.0f),                  Floor2Z, false },
		{ TEXT("F2 Q2 SE Bastion Upper Tower"),SEBastionCenter() + FVector2D(-1.5f, 0.f),  Floor2Z, false },
		// Floor 2 Quarter 3 (all 6 halls + NW Bastion Upper Watchtower at Z = 6.0 m + Upper Crown Dais at 6.6 m!)
		{ TEXT("F2 Q3 Royal Tapestry Hall"),   FVector2D(-44.5f, 4.5f),                    Floor2Z, false },
		{ TEXT("F2 Q3 Upper Knights' Rotunda"),FVector2D(-15.5f, 4.5f),                    Floor2Z, false },
		{ TEXT("F2 Q3 Upper Cloister Skywalk"),FVector2D(-54.5f, 23.0f),                   Floor2Z, false },
		{ TEXT("F2 Q3 Heralds' Hall & Hearth"),FVector2D(-12.5f, 25.0f),                   Floor2Z, false },
		{ TEXT("F2 Q3 Royal Guest Chambers"),  FVector2D(-46.5f, 44.0f),                   Floor2Z, false },
		{ TEXT("F2 Q3 Upper Crown Hall Nave"), FVector2D(-17.5f, 44.0f),                   Floor2Z, false },
		{ TEXT("F2 Q3 Upper Crown Dais"),      FVector2D(-17.5f, 54.5f),                   Floor2CrownDaisZ, false },
		{ TEXT("F2 Q3 NW Bastion Upper Tower"),NWBastionCenter() + FVector2D(1.5f, 0.f),   Floor2Z, false },
		// Floor 2 Quarter 4 (all 6 halls + NE Bastion Upper Watchtower at Z = 6.0 m!)
		{ TEXT("F2 Q4 Upper Armorsmith's"),    FVector2D(15.f, 4.5f),                      Floor2Z, false },
		{ TEXT("F2 Q4 Upper Steward's Pantry"),FVector2D(41.f, 10.0f),                     Floor2Z, false },
		{ TEXT("F2 Q4 Grand Upper Colonnade"), FVector2D(11.f, 30.0f),                     Floor2Z, false },
		{ TEXT("F2 Q4 Royal Portrait Gallery"),FVector2D(42.f, 30.0f),                     Floor2Z, false },
		{ TEXT("F2 Q4 High Command Council"),  FVector2D(17.5f, 44.5f),                    Floor2Z, false },
		{ TEXT("F2 Q4 NE Watch Command"),      FVector2D(46.f, 44.5f),                     Floor2Z, false },
		{ TEXT("F2 Q4 NE Bastion Upper Tower"),NEBastionCenter() + FVector2D(-1.5f, 0.f),  Floor2Z, false },
	};
	for (const FRoomCheck& C : Checks)
	{
		const FVector Start(C.XY.X * 100.f, C.XY.Y * 100.f, (C.ExpectedFloorZ + 1.8f) * 100.f);
		FHitResult FloorHit;
		const bool bFloor = Test.World->LineTraceSingleByChannel(FloorHit, Start, Start - FVector(0.f, 0.f, 400.f), ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("%s has solid floor"), C.Name), bFloor);
		if (bFloor)
		{
			TestNearlyEqual(FString::Printf(TEXT("%s floor elevation"), C.Name), float(FloorHit.Location.Z), C.ExpectedFloorZ * 100.f, 25.f);
		}
		FHitResult CeilHit;
		const float UpDistCm = C.bOpenSky ? 1400.f : 700.f;
		const bool bCeil = Test.World->LineTraceSingleByChannel(CeilHit, Start, Start + FVector(0.f, 0.f, UpDistCm), ECC_WorldStatic);
		if (C.bOpenSky)
		{
			TestFalse(FString::Printf(TEXT("%s opens to the midnight sky"), C.Name), bCeil);
		}
		else
		{
			TestTrue(FString::Printf(TEXT("%s has solid overhead ceiling"), C.Name), bCeil);
		}
	}

	// 2. Capsule passability sweeps connecting ALL 4 quarters in a complete navigable loop + all 4 corner Bastion Towers!
	struct FPassageCheck { const TCHAR* Name; FVector A; FVector B; };
	const FPassageCheck Passages[] = {
		{ TEXT("Q1<->Q2 Grand Spine Crossing"),        FVector(-4.f, -11.5f, 1.0f),  FVector(4.f, -11.5f, 1.0f) },
		{ TEXT("Q1<->Q2 Triple Gothic Arch (center)"), FVector(-3.f, -25.5f, 1.0f),  FVector(3.f, -25.5f, 1.0f) },
		{ TEXT("Q1<->Q2 South Cistern Tunnel"),        FVector(-3.f, -47.5f, 1.0f),  FVector(3.f, -47.5f, 1.0f) },
		{ TEXT("Q1<->Q3 West Portcullis (lifted!)"),   FVector(-45.f, -3.5f, 1.0f),  FVector(-45.f, 3.0f, 1.0f) },
		{ TEXT("Q1<->Q3 Rotunda Portcullis (lifted!)"),FVector(-15.f, -3.5f, 1.0f),  FVector(-15.f, 3.0f, 1.0f) },
		{ TEXT("Q2<->Q4 Foundry Portcullis (lifted!)"),FVector(15.f, -3.5f, 1.0f),   FVector(15.f, 3.0f, 1.0f) },
		{ TEXT("Q2<->Q4 Cellar Portcullis (lifted!)"), FVector(45.f, -3.5f, 1.0f),   FVector(45.f, 3.0f, 1.0f) },
		{ TEXT("Q3<->Q4 Rotunda-Foundry (lifted!)"),   FVector(-3.5f, 10.0f, 1.0f),  FVector(3.0f, 10.0f, 1.0f) },
		{ TEXT("Q3<->Q4 Throne-WarRoom (lifted!)"),    FVector(-3.5f, 49.5f, 1.0f),  FVector(3.0f, 49.5f, 1.0f) },
		{ TEXT("Q4 Wine Cellar <-> Treasury"),         FVector(45.f, 17.5f, 1.0f),   FVector(45.f, 22.5f, 1.0f) },
		{ TEXT("Q4 Treasury <-> NE Keep"),             FVector(45.f, 37.5f, 1.0f),   FVector(45.f, 42.5f, 1.0f) },
		{ TEXT("Q4 War Room <-> NE Keep"),             FVector(31.f, 49.5f, 1.0f),   FVector(36.f, 49.5f, 1.0f) },
		{ TEXT("Q4 NE Keep <-> NE Bastion Tower"),     FVector(56.f, 50.5f, 1.0f),   FVector(62.5f, 50.5f, 1.0f) },
		{ TEXT("Q3 Barracks <-> NW Bastion Tower"),    FVector(-56.f, 50.5f, 1.0f),  FVector(-62.5f, 50.5f, 1.0f) },
		{ TEXT("Dungeon <-> SW Bastion Tower"),        FVector(-56.f, -50.5f, 1.0f), FVector(-62.5f, -50.5f, 1.0f) },
		{ TEXT("East Armory <-> SE Bastion Tower"),    FVector(56.f, -50.5f, 1.0f),  FVector(62.5f, -50.5f, 1.0f) },
		// Floor 1 -> Floor 2 OPEN switchback stair exit + all Floor 2 Quarter 1 doorways!
		{ TEXT("F1->F2 Q1 Stair Exit to Grand Stair Hall"), FVector(-11.0f, -34.45f, 7.0f), FVector(-7.5f, -34.45f, 7.0f) },
		{ TEXT("F2 Q1 Grand Stair Hall <-> Banquet Hall"),  FVector(-27.f, -25.5f, 7.0f),   FVector(-33.f, -25.5f, 7.0f) },
		{ TEXT("F2 Q1 Banquet Hall <-> Upper Gallery"),     FVector(-44.f, -17.5f, 7.0f),   FVector(-44.f, -12.5f, 7.0f) },
		{ TEXT("F2 Q1 Grand Stair Hall <-> Upper Gallery"), FVector(-15.f, -17.5f, 7.0f),   FVector(-15.f, -12.5f, 7.0f) },
		{ TEXT("F2 Q1 Grand Stair Hall <-> Cartography"),   FVector(-24.f, -33.5f, 7.0f),   FVector(-24.f, -38.5f, 7.0f) },
		{ TEXT("F2 Q1 Grand Stair Hall <-> Upper Armory"),  FVector(-5.f, -33.5f, 7.0f),    FVector(-5.f, -38.5f, 7.0f) },
		{ TEXT("F2 Q1 Cartography <-> Castellan's Solar"),  FVector(-29.5f, -47.5f, 7.0f),  FVector(-34.5f, -47.5f, 7.0f) },
		{ TEXT("F2 Q1 Cartography <-> Upper Armory"),       FVector(-18.5f, -47.5f, 7.0f),  FVector(-13.5f, -47.5f, 7.0f) },
		{ TEXT("F2 Q1 Solar <-> Banquet Hall"),             FVector(-45.f, -38.5f, 7.0f),   FVector(-45.f, -33.5f, 7.0f) },
		{ TEXT("F2 Q1 Solar <-> SW Bastion Upper Tower"),   FVector(-56.f, -50.5f, 7.0f),   FVector(-62.5f, -50.5f, 7.0f) },
		// Floor 2 Q1 <-> Q2 connections + OPEN Q2 Stair Exit + ALL Floor 2 Quarter 2 doorways!
		{ TEXT("F2 Q1<->Q2 Upper Gothic Gallery Crossing"), FVector(-4.f, -8.0f, 7.0f),     FVector(4.f, -8.0f, 7.0f) },
		{ TEXT("F2 Q1<->Q2 Triple Gothic Arch (center)"),   FVector(-3.f, -25.5f, 7.0f),    FVector(3.f, -25.5f, 7.0f) },
		{ TEXT("F2 Q1<->Q2 Upper Armory <-> Archery"),      FVector(-3.f, -47.5f, 7.0f),    FVector(3.f, -47.5f, 7.0f) },
		{ TEXT("F1->F2 Q2 Stair Exit to Royal Ballroom"),   FVector(11.0f, -34.45f, 7.0f),  FVector(14.5f, -34.45f, 7.0f) },
		{ TEXT("F2 Q2 Royal Ballroom <-> Upper Gallery"),   FVector(15.f, -17.5f, 7.0f),    FVector(15.f, -12.5f, 7.0f) },
		{ TEXT("F2 Q2 Royal Ballroom <-> High Library"),    FVector(27.f, -25.5f, 7.0f),    FVector(33.f, -25.5f, 7.0f) },
		{ TEXT("F2 Q2 High Library <-> Upper Gallery"),     FVector(44.f, -17.5f, 7.0f),    FVector(44.f, -12.5f, 7.0f) },
		{ TEXT("F2 Q2 Royal Ballroom <-> Archery Gallery"), FVector(16.f, -33.5f, 7.0f),    FVector(16.f, -38.5f, 7.0f) },
		{ TEXT("F2 Q2 Archery <-> Chancellor's Treasury"),  FVector(27.5f, -47.5f, 7.0f),   FVector(32.5f, -47.5f, 7.0f) },
		{ TEXT("F2 Q2 Treasury <-> High Royal Library"),    FVector(38.f, -38.5f, 7.0f),    FVector(38.f, -33.5f, 7.0f) },
		{ TEXT("F2 Q2 Treasury <-> Captain's Quarters"),    FVector(43.5f, -47.5f, 7.0f),   FVector(48.5f, -47.5f, 7.0f) },
		{ TEXT("F2 Q2 Captain's Quarters <-> Library"),     FVector(52.5f, -38.5f, 7.0f),   FVector(52.5f, -33.5f, 7.0f) },
		{ TEXT("F2 Q2 Captain's <-> SE Bastion Tower"),     FVector(56.f, -50.5f, 7.0f),    FVector(62.5f, -50.5f, 7.0f) },
		// Floor 2 Spine lifted portals -> F2 Q3 & Q4 + Q3<->Q4 portals + OPEN Q3 & Q4 stair exits + NW & NE Upper Towers!
		{ TEXT("F2 Q1<->Q3 Tapestry Portal (lifted!)"),     FVector(-45.f, -3.5f, 7.0f),    FVector(-45.f, 3.0f, 7.0f) },
		{ TEXT("F2 Q1<->Q3 Rotunda Portal (lifted!)"),      FVector(-15.f, -3.5f, 7.0f),    FVector(-15.f, 3.0f, 7.0f) },
		{ TEXT("F2 Q2<->Q4 Armorsmith Portal (lifted!)"),   FVector(15.f, -3.5f, 7.0f),     FVector(15.f, 3.0f, 7.0f) },
		{ TEXT("F2 Q2<->Q4 Pantry Portal (lifted!)"),       FVector(45.f, -3.5f, 7.0f),     FVector(45.f, 3.0f, 7.0f) },
		{ TEXT("F2 Q3<->Q4 Rotunda <-> Armorsmith"),        FVector(-3.5f, 10.0f, 7.0f),    FVector(3.0f, 10.0f, 7.0f) },
		{ TEXT("F2 Q3<->Q4 Heralds <-> Colonnade"),         FVector(-3.5f, 30.0f, 7.0f),    FVector(3.0f, 30.0f, 7.0f) },
		{ TEXT("F2 Q3<->Q4 Crown Hall <-> High Command"),   FVector(-3.5f, 49.5f, 7.0f),    FVector(3.0f, 49.5f, 7.0f) },
		{ TEXT("F1->F2 Q3 Stair Exit to Upper Crown Hall"), FVector(-23.0f, 41.55f, 7.0f),  FVector(-19.5f, 41.55f, 7.0f) },
		{ TEXT("F1->F2 Q4 Stair Exit to High Command"),     FVector(11.0f, 41.55f, 7.0f),   FVector(14.5f, 41.55f, 7.0f) },
		{ TEXT("F2 Q3 Tapestry <-> Upper Cloister"),        FVector(-44.5f, 17.5f, 7.0f),   FVector(-44.5f, 22.5f, 7.0f) },
		{ TEXT("F2 Q3 Upper Cloister <-> Guest Chambers"),  FVector(-46.5f, 37.5f, 7.0f),   FVector(-46.5f, 42.5f, 7.0f) },
		{ TEXT("F2 Q3 Heralds' <-> Upper Crown Hall"),      FVector(-17.5f, 37.5f, 7.0f),   FVector(-17.5f, 42.5f, 7.0f) },
		{ TEXT("F2 Q3 Guest Chambers <-> NW Upper Tower"),  FVector(-56.f, 50.5f, 7.0f),    FVector(-62.5f, 50.5f, 7.0f) },
		{ TEXT("F2 Q4 Pantry <-> Royal Portrait Gallery"),  FVector(45.f, 17.5f, 7.0f),     FVector(45.f, 22.5f, 7.0f) },
		{ TEXT("F2 Q4 Portrait Gallery <-> NE Command"),    FVector(45.f, 37.5f, 7.0f),     FVector(45.f, 42.5f, 7.0f) },
		{ TEXT("F2 Q4 High Command <-> NE Watch Command"),  FVector(31.f, 49.5f, 7.0f),     FVector(36.f, 49.5f, 7.0f) },
		{ TEXT("F2 Q4 NE Command <-> NE Upper Tower"),      FVector(56.f, 50.5f, 7.0f),     FVector(62.5f, 50.5f, 7.0f) },
	};
	const FCollisionShape PlayerCap = FCollisionShape::MakeCapsule(34.f, 88.f);
	for (const FPassageCheck& P : Passages)
	{
		FHitResult Hit;
		const bool bBlocked = Test.World->SweepSingleByChannel(Hit, P.A * 100.f, P.B * 100.f, FQuat::Identity, ECC_Pawn, PlayerCap);
		TestFalse(FString::Printf(TEXT("Player capsule walks cleanly through %s"), P.Name), bBlocked);
	}

	// 3. Outer curtain walls enclose all 4 quarters cleanly (no accidental walk-out gaps along North/East/West/South walls).
	{
		FHitResult NorthHit, EastHit;
		TestTrue(TEXT("North outer curtain wall blocks leaving Q4"),
			Test.World->SweepSingleByChannel(NorthHit, FVector(12.f * 100.f, 56.5f * 100.f, 100.f),
				FVector(12.f * 100.f, 62.f * 100.f, 100.f), FQuat::Identity, ECC_Pawn, PlayerCap));
		TestTrue(TEXT("East outer curtain wall blocks leaving Q4"),
			Test.World->SweepSingleByChannel(EastHit, FVector(56.5f * 100.f, 20.f * 100.f, 100.f),
				FVector(62.f * 100.f, 20.f * 100.f, 100.f), FQuat::Identity, ECC_Pawn, PlayerCap));
		FHitResult F2Q3NorthHit, F2Q4NorthHit, F2Q4EastHit;
		TestTrue(TEXT("Floor 2 Q3 North outer curtain wall blocks leaving Q3"),
			Test.World->SweepSingleByChannel(F2Q3NorthHit, FVector(-38.f * 100.f, 56.5f * 100.f, 700.f),
				FVector(-38.f * 100.f, 62.f * 100.f, 700.f), FQuat::Identity, ECC_Pawn, PlayerCap));
		TestTrue(TEXT("Floor 2 Q4 North outer curtain wall blocks leaving Q4"),
			Test.World->SweepSingleByChannel(F2Q4NorthHit, FVector(12.f * 100.f, 56.5f * 100.f, 700.f),
				FVector(12.f * 100.f, 62.f * 100.f, 700.f), FQuat::Identity, ECC_Pawn, PlayerCap));
		TestTrue(TEXT("Floor 2 Q4 East outer curtain wall blocks leaving Q4"),
			Test.World->SweepSingleByChannel(F2Q4EastHit, FVector(56.5f * 100.f, 20.f * 100.f, 700.f),
				FVector(62.f * 100.f, 20.f * 100.f, 700.f), FQuat::Identity, ECC_Pawn, PlayerCap));
	}

	// 4. Verify zero enemies are spawned in Big Castle mode.
	if (ALakeGameMode* GM = Test.World->GetAuthGameMode<ALakeGameMode>())
	{
		TestTrue(TEXT("GameMode recognizes BigCastle mode"), GM->IsBigCastle());
		TestEqual(TEXT("Zero enemies spawned in Big Castle"), GM->GetAliveEnemies(), 0);
	}

	WorldActor->Destroy();
	return true;
}

#endif
