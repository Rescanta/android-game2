#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/LakeGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "ProceduralMeshComponent.h"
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
		TestEqual(TEXT("16 pooled flickering point lights"), Torches->GetLightPoolCount(), UBigCastleTorchesComponent::LightPoolSize);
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

// Surfaces that flicker: two of them in the same plane, looking different, where one can see them. The phone draws now one, now the other.
namespace BigCastleFlicker
{
	struct FTri
	{
		FVector P[3], N;
		FVector2D UV[3];
		FName Mat;
		bool bByUV = false; // its picture goes by the mesh's own coordinates (all others by the place in the world: the same on both)
	};

	/** All triangles of the map, with a tree of boxes round them for rays. */
	struct FSoup
	{
		TArray<FTri> Tris;
		TArray<FBox> Solids; // the stone blocks, beams, floors...: whatever is inside one can't be seen
		struct FNode { FBox3f Box; int32 First = 0, Num = 0, Left = 0; };
		TArray<FNode> Nodes;
		TArray<int32> Order;

		void Build()
		{
			Order.Reset();
			for (int32 i = 0; i < Tris.Num(); ++i)
			{
				Order.Add(i);
			}
			Nodes.Reset();
			Nodes.Add({ FBox3f(ForceInit), 0, Tris.Num(), 0 });
			for (int32 n = 0; n < Nodes.Num(); ++n)
			{
				FBox3f Box(ForceInit), Middles(ForceInit);
				for (int32 i = 0; i < Nodes[n].Num; ++i)
				{
					const FTri& T = Tris[Order[Nodes[n].First + i]];
					Box += FVector3f(T.P[0]);
					Box += FVector3f(T.P[1]);
					Box += FVector3f(T.P[2]);
					Middles += FVector3f((T.P[0] + T.P[1] + T.P[2]) / 3.0);
				}
				Nodes[n].Box = Box.ExpandBy(0.1f);
				if (Nodes[n].Num <= 6)
				{
					continue;
				}
				const FVector3f Size = Middles.GetSize();
				const int32 Axis = Size.X >= Size.Y && Size.X >= Size.Z ? 0 : Size.Y >= Size.Z ? 1 : 2;
				const int32 First = Nodes[n].First, Num = Nodes[n].Num, Half = Num / 2;
				Algo::SortBy(MakeArrayView(Order.GetData() + First, Num), [&](int32 i) { return Tris[i].P[0][Axis] + Tris[i].P[1][Axis] + Tris[i].P[2][Axis]; });
				Nodes[n].Left = Nodes.Num();
				Nodes[n].Num = 0;
				Nodes.Add({ FBox3f(ForceInit), First, Half, 0 });
				Nodes.Add({ FBox3f(ForceInit), First + Half, Num - Half, 0 });
			}
		}

		/** Does the ray get at least 40 cm far through the open before it meets a surface (and does it start in the open, not inside something solid)? */
		bool IsFree(const FVector& From, const FVector& Dir) const
		{
			TArray<TPair<double, int32>, TInlineAllocator<64>> Hits; // how far, 1 = into something solid, -1 = out of it
			const FVector Inv(1.0 / Dir.X, 1.0 / Dir.Y, 1.0 / Dir.Z);
			TArray<int32, TInlineAllocator<64>> Stack;
			Stack.Add(0);
			while (Stack.Num() > 0)
			{
				const FNode& Node = Nodes[Stack.Pop(EAllowShrinking::No)];
				const FVector A = (FVector(Node.Box.Min) - From) * Inv, B = (FVector(Node.Box.Max) - From) * Inv;
				const double In = FMath::Max3(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Min(A.Z, B.Z));
				const double Out = FMath::Min3(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), FMath::Max(A.Z, B.Z));
				if (Out < 0.0 || In > Out)
				{
					continue;
				}
				if (Node.Left > 0)
				{
					Stack.Add(Node.Left);
					Stack.Add(Node.Left + 1);
					continue;
				}
				for (int32 i = 0; i < Node.Num; ++i)
				{
					const FTri& T = Tris[Order[Node.First + i]];
					const FVector E1 = T.P[1] - T.P[0], E2 = T.P[2] - T.P[0], H = Dir ^ E2;
					const double Det = E1 | H;
					if (FMath::Abs(Det) < 1.e-9)
					{
						continue;
					}
					const FVector S = From - T.P[0], Q = S ^ E1;
					const double U = (S | H) / Det, V = (Dir | Q) / Det, D = (E2 | Q) / Det;
					if (U >= 0.0 && V >= 0.0 && U + V <= 1.0 && D > 0.0)
					{
						const int32 Into = (Dir | T.N) < 0.0 ? 1 : -1;
						if (Into > 0 && D < 40.0)
						{
							return false;
						}
						Hits.Add({ D - (Into > 0 ? 0.01 : 0.0), Into }); // (where two boxes touch: first into the next one, then out of this one)
					}
				}
			}
			Hits.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
			if (Hits.Num() > 1 && Hits[1].Value < 0 && Hits[1].Key - Hits[0].Key < 0.02)
			{
				return false; // out of one thing straight into the next: it started in there
			}
			int32 Depth = 0;
			for (const TPair<double, int32>& Hit : Hits)
			{
				Depth += Hit.Value;
				if (Depth < 0)
				{
					return false; // out of something it never went into: it started in there
				}
			}
			return Hits.Num() > 0; // (nothing at all: out into the night)
		}

		/** Can one look at this spot of a surface from somewhere in the castle? (Not buried in a wall, in a crack or outside.) */
		bool IsSeen(const FVector& Above, const FVector& N, const TArray<FVector>& Dirs) const
		{
			int32 Free = 0, Tried = 0;
			if (Solids.ContainsByPredicate([&](const FBox& S) { return S.IsInsideOrOn(Above); }))
			{
				return false;
			}
			for (const FVector& D : Dirs)
			{
				if ((D | N) > 0.15)
				{
					++Tried;
					Free += IsFree(Above, D) ? 1 : 0;
				}
			}
			return Free * 8 >= Tried;
		}
	};

	/** The part of triangle A that triangle B covers too (in A's plane). */
	TArray<FVector2D, TInlineAllocator<12>> Overlap(const FVector2D (&A)[3], const FVector2D (&B)[3])
	{
		TArray<FVector2D, TInlineAllocator<12>> Poly(A, 3);
		const double Turn = FMath::Sign((B[1] - B[0]) ^ (B[2] - B[0]));
		for (int32 e = 0; e < 3 && Poly.Num() > 0; ++e)
		{
			const FVector2D O = B[e], D = B[(e + 1) % 3] - O;
			TArray<FVector2D, TInlineAllocator<12>> Kept;
			for (int32 i = 0; i < Poly.Num(); ++i)
			{
				const FVector2D P = Poly[i], Q = Poly[(i + 1) % Poly.Num()];
				const double SP = (D ^ (P - O)) * Turn, SQ = (D ^ (Q - O)) * Turn;
				if (SP >= 0.0)
				{
					Kept.Add(P);
				}
				if ((SP > 0.0 && SQ < 0.0) || (SP < 0.0 && SQ > 0.0))
				{
					Kept.Add(P + (Q - P) * (SP / (SP - SQ)));
				}
			}
			Poly = MoveTemp(Kept);
		}
		return Poly;
	}

	FVector2D UVAt(const FTri& T, const FVector& Q)
	{
		const FVector U = T.P[1] - T.P[0], V = T.P[2] - T.P[0], D = Q - T.P[0];
		const double UU = U | U, VV = V | V, UV = U | V, DU = D | U, DV = D | V, Det = UU * VV - UV * UV;
		const double A = (DU * VV - DV * UV) / Det, B = (DV * UU - DU * UV) / Det;
		return T.UV[0] * (1.0 - A - B) + T.UV[1] * A + T.UV[2] * B;
	}

	struct FSpot { FString What; FVector N; FBox Where; double Area; };

	/** The whole map as it was built (cm from its middle). */
	FSoup Collect(const ALakeWorld& World)
	{
		FSoup Soup;
		TArray<UProceduralMeshComponent*> Meshes;
		World.GetComponents(Meshes);
		const FVector O = World.GetActorLocation();
		for (const UProceduralMeshComponent* M : Meshes)
		{
			if (!M->GetName().StartsWith(TEXT("BC_Chunk"))) // (the flames and the sky)
			{
				continue;
			}
			const FProcMeshSection* Sec = const_cast<UProceduralMeshComponent*>(M)->GetProcMeshSection(0);
			const FString Mat = GetNameSafe(M->GetMaterial(0));
			for (int32 i = 0; i + 2 < Sec->ProcIndexBuffer.Num(); i += 3)
			{
				FTri T;
				for (int32 k = 0; k < 3; ++k)
				{
					const FProcMeshVertex& V = Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[i + k]];
					T.P[k] = V.Position - O;
					T.UV[k] = V.UV0;
					T.N = V.Normal;
				}
				T.Mat = FName(*Mat);
				T.bByUV = Mat.Contains(TEXT("Mossy")) || Mat.Contains(TEXT("Banner"));
				if (((T.P[1] - T.P[0]) ^ (T.P[2] - T.P[0])).Size() > 1.0)
				{
					Soup.Tris.Add(T);
				}
			}
		}
		// A block is written as its north, south, east and west side one after the other (AddBoxRaw), top and bottom not always.
		const FVector Sides[4] = { FVector(0, 1, 0), FVector(0, -1, 0), FVector(1, 0, 0), FVector(-1, 0, 0) };
		for (int32 i = 0; i + 8 <= Soup.Tris.Num(); ++i)
		{
			bool bBlock = true;
			FBox Block(ForceInit);
			for (int32 k = 0; k < 8 && bBlock; ++k)
			{
				bBlock = Soup.Tris[i + k].N.Equals(Sides[k / 2]) && Soup.Tris[i + k].Mat == Soup.Tris[i].Mat;
				Block += FBox(Soup.Tris[i + k].P, 3);
			}
			if (bBlock)
			{
				Soup.Solids.Add(Block);
			}
		}
		Soup.Build();
		return Soup;
	}

	/** Every place where two surfaces lie in the same plane (closer than Apart cm), look different and can be seen. Metres. */
	TArray<FSpot> Find(const FSoup& Soup, double Apart)
	{
		TArray<FVector> Dirs; // evenly all round
		for (int32 i = 0; i < 96; ++i)
		{
			const double Z = 1.0 - (2.0 * i + 1.0) / 96.0, Turn = i * 2.399963, R = FMath::Sqrt(1.0 - Z * Z);
			Dirs.Add(FVector(FMath::Cos(Turn) * R + 1.e-5, FMath::Sin(Turn) * R + 1.e-5, Z));
		}
		// By plane: steps of Apart, so that whatever is closer than that lies in the same step or the next one.
		auto Key = [&](const FTri& T, int32 Off) { return FIntVector4(FMath::RoundToInt(T.N.X * 200), FMath::RoundToInt(T.N.Y * 200), FMath::RoundToInt(T.N.Z * 200), FMath::FloorToInt32((T.P[0] | T.N) / Apart) + Off); };
		TMap<FIntVector4, TArray<int32>> Planes;
		for (int32 i = 0; i < Soup.Tris.Num(); ++i)
		{
			Planes.FindOrAdd(Key(Soup.Tris[i], 0)).Add(i);
		}
		TArray<FSpot> Spots;
		for (int32 i = 0; i < Soup.Tris.Num(); ++i)
		{
			const FTri& A = Soup.Tris[i];
			const FVector U = (A.P[1] - A.P[0]).GetSafeNormal(), V = A.N ^ U;
			auto Flat = [&](const FVector& P) { return FVector2D((P - A.P[0]) | U, (P - A.P[0]) | V); };
			const FBox BoxA = FBox(A.P, 3).ExpandBy(Apart);
			for (const int32 Off : { -1, 0, 1 })
			{
				const TArray<int32>* Near = Planes.Find(Key(A, Off));
				for (const int32 j : Near ? *Near : TArray<int32>())
				{
					const FTri& B = Soup.Tris[j];
					if (j <= i || (A.Mat == B.Mat && !A.bByUV) || (A.N | B.N) < 0.9999 || FMath::Abs((B.P[0] - A.P[0]) | A.N) >= Apart || !BoxA.Intersect(FBox(B.P, 3)))
					{
						continue;
					}
					const FVector2D FA[3] = { Flat(A.P[0]), Flat(A.P[1]), Flat(A.P[2]) }, FB[3] = { Flat(B.P[0]), Flat(B.P[1]), Flat(B.P[2]) };
					const auto Poly = Overlap(FA, FB);
					double Area = 0.0;
					for (int32 k = 1; k + 1 < Poly.Num(); ++k)
					{
						Area += FMath::Abs((Poly[k] - Poly[0]) ^ (Poly[k + 1] - Poly[0])) * 0.5;
					}
					if (Area < 4.0)
					{
						continue;
					}
					// Spots all over that part: is one of them in sight, and do the two look different there?
					FBox Seen(ForceInit);
					const int32 PerPiece = FMath::Clamp(FMath::CeilToInt32(Area / 400.0), 6, 60);
					int32 NumSeen = 0, NumTried = 0;
					for (int32 k = 1; k + 1 < Poly.Num(); ++k)
					{
						for (int32 s = 0; s < PerPiece; ++s)
						{
							double R1 = FMath::Frac(0.5 + s * 0.7548776662), R2 = FMath::Frac(0.5 + s * 0.5698402910);
							if (R1 + R2 > 1.0)
							{
								R1 = 1.0 - R1;
								R2 = 1.0 - R2;
							}
							R1 = 0.01 + R1 * 0.97; // (never on the very edge)
							R2 = 0.01 + R2 * 0.97;
							const FVector2D F = Poly[0] + (Poly[k] - Poly[0]) * R1 + (Poly[k + 1] - Poly[0]) * R2;
							const FVector Q = A.P[0] + U * F.X + V * F.Y;
							++NumTried;
							if (A.Mat == B.Mat)
							{
								const FVector2D D = UVAt(A, Q) - UVAt(B, Q);
								if (FMath::Abs(D.X - FMath::RoundToDouble(D.X)) < 0.01 && FMath::Abs(D.Y - FMath::RoundToDouble(D.Y)) < 0.01)
								{
									continue;
								}
							}
							if (Soup.IsSeen(Q + A.N * (FMath::Max(0.0, (B.P[0] - A.P[0]) | A.N) + 1.0), A.N, Dirs))
							{
								++NumSeen;
								Seen += Q / 100.0;
							}
						}
					}
					if (NumSeen == 0)
					{
						continue;
					}
					const FString What = A.Mat.LexicalLess(B.Mat) ? A.Mat.ToString() + TEXT(" / ") + B.Mat.ToString() : B.Mat.ToString() + TEXT(" / ") + A.Mat.ToString();
					const double SeenArea = Area * NumSeen / FMath::Max(1, NumTried) / 10000.0;
					// The triangles of one surface together.
					FSpot* Same = Spots.FindByPredicate([&](const FSpot& S) { return S.What == What && (S.N | A.N) > 0.999 && S.Where.ExpandBy(0.3).Intersect(Seen); });
					if (Same)
					{
						Same->Where += Seen;
						Same->Area += SeenArea;
					}
					else
					{
						Spots.Add({ What, A.N, Seen, SeenArea });
					}
				}
			}
		}
		for (int32 i = 0; i < Spots.Num(); ++i)
		{
			for (int32 j = Spots.Num() - 1; j > i; --j)
			{
				if (Spots[i].What == Spots[j].What && (Spots[i].N | Spots[j].N) > 0.999 && Spots[i].Where.ExpandBy(0.3).Intersect(Spots[j].Where))
				{
					Spots[i].Where += Spots[j].Where;
					Spots[i].Area += Spots[j].Area;
					Spots.RemoveAt(j);
					j = Spots.Num();
				}
			}
		}
		return Spots;
	}
}

/** No two surfaces that look different in the same plane, where one can see them: they flicker through each other. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigCastleNoFlickerTest, "AndroidGame2.World.BigCastleNoFlicker", BigCastleTestsLocal::Flags)
bool FBigCastleNoFlickerTest::RunTest(const FString& Parameters)
{
	BigCastleTestsLocal::FBigCastleTestWorld Test;
	const ALakeWorld* Castle = Test.World->SpawnActor<ALakeWorld>();
	const BigCastleFlicker::FSoup Soup = BigCastleFlicker::Collect(*Castle);
	AddInfo(FString::Printf(TEXT("%d triangles, %d blocks"), Soup.Tris.Num(), Soup.Solids.Num()));
	TestTrue(TEXT("The castle's surfaces were found"), Soup.Tris.Num() > 20000 && Soup.Solids.Num() > 2000);
	const TArray<BigCastleFlicker::FSpot> Spots = BigCastleFlicker::Find(Soup, 1.4);
	for (const BigCastleFlicker::FSpot& S : Spots)
	{
		AddError(FString::Printf(TEXT("%s facing (%.1f %.1f %.1f), %.2f m2, x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f"), *S.What, S.N.X, S.N.Y, S.N.Z, S.Area,
			S.Where.Min.X, S.Where.Max.X, S.Where.Min.Y, S.Where.Max.Y, S.Where.Min.Z, S.Where.Max.Z));
	}
	TestEqual(TEXT("Flickering places"), Spots.Num(), 0);

	// No torch or fire inside a wall or pillar: its flame must have at least 15 cm of air behind it.
	for (const BigCastleLayout::FTorchSpec& Torch : BigCastleLayout::Torches())
	{
		if (Torch.Kind == BigCastleLayout::ETorchKind::HangingCage)
		{
			continue; // (hangs free in the middle of a tower, its chain goes through the flames)
		}
		const FVector Flame = (Torch.PosM + FVector(0.f, 0.f, 0.3f)) * 100.0;
		bool bInside = Soup.Solids.ContainsByPredicate([&](const FBox& S) { return S.IsInsideOrOn(Flame); });
		if (Torch.Kind == BigCastleLayout::ETorchKind::WallSconce)
		{
			const FVector Out(Torch.WallOut.GetSafeNormal(), 0.0), From = Flame + Out * 60.0;
			for (const BigCastleFlicker::FTri& T : Soup.Tris)
			{
				const double Speed = -(Out | T.N), Far = ((T.P[0] - From) | T.N) / (Speed != 0.0 ? Speed : 1.0);
				if (Speed < -0.1 && Far > 0.0 && Far < 75.0)
				{
					const FVector Q = From - Out * Far;
					const FVector C0 = (T.P[1] - T.P[0]) ^ (Q - T.P[0]), C1 = (T.P[2] - T.P[1]) ^ (Q - T.P[1]), C2 = (T.P[0] - T.P[2]) ^ (Q - T.P[2]);
					bInside |= (C0 | C1) >= 0.0 && (C1 | C2) >= 0.0;
				}
			}
		}
		TestFalse(FString::Printf(TEXT("Torch at %.1f %.1f %.1f is stuck in stone"), Torch.PosM.X, Torch.PosM.Y, Torch.PosM.Z), bInside);
	}
	return true;
}

/** Only the nearest torches give real light. Walking about, none of them may go on or off at once: that looks like flickering walls. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigCastleTorchPopTest, "AndroidGame2.World.BigCastleTorchPop", BigCastleTestsLocal::Flags)
bool FBigCastleTorchPopTest::RunTest(const FString& Parameters)
{
	BigCastleTestsLocal::FBigCastleTestWorld Test;
	const ALakeWorld* Castle = Test.World->SpawnActor<ALakeWorld>();
	UBigCastleTorchesComponent* Torches = Castle->GetBigCastleTorches();
	if (!TestNotNull(TEXT("Torches"), Torches))
	{
		return false;
	}
	TArray<UPointLightComponent*> Lights;
	Castle->GetComponents(Lights);
	Lights.RemoveAll([](const UPointLightComponent* L) { return !L->GetName().StartsWith(TEXT("BigCastleTorchLight")); });
	TestEqual(TEXT("Lights"), Lights.Num(), UBigCastleTorchesComponent::LightPoolSize);

	// Right across both storeys, 3 m apart, in steps of 10 cm (what the player walks in 1/77 s).
	const FVector Origin = Castle->GetActorLocation();
	float Worst = 0.f, Nearest = 1000.f;
	int32 Jumps = 0;
	double Lit = 0.0;
	int64 Steps = 0;
	for (const float EyeM : { 1.75f, BigCastleLayout::Floor2Z + 1.75f })
	{
		for (int32 Line = 0; Line < 74; ++Line)
		{
			TMap<FIntVector, float> Before;
			for (int32 Step = 0; Step <= 1100; ++Step)
			{
				const float Along = -55.f + Step * 0.1f, Aside = -54.f + (Line / 2) * 3.f;
				const FVector Eye = Origin + FVector((Line & 1) ? Along : Aside, (Line & 1) ? Aside : Along, EyeM) * 100.0;
				Torches->UpdateForView(Eye, 0.f);
				TMap<FIntVector, float> Now;
				for (const UPointLightComponent* L : Lights)
				{
					if (L->IsVisible() && L->Intensity > 0.f)
					{
						const FVector At = L->GetComponentLocation() / 10.0; // (to 10 cm: which torch it is)
						Now.Add(FIntVector(FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y), FMath::RoundToInt32(At.Z)), L->Intensity);
						Lit += L->Intensity;
					}
				}
				++Steps;
				if (Step > 0)
				{
					for (const TPair<FIntVector, float>& L : Now) { Before.FindOrAdd(L.Key); }
					for (const TPair<FIntVector, float>& L : Before)
					{
						const float Jump = FMath::Abs(Now.FindRef(L.Key) - L.Value);
						Worst = FMath::Max(Worst, Jump);
						if (Jump > 3.f)
						{
							++Jumps;
							Nearest = FMath::Min(Nearest, float(FVector::Dist(FVector(L.Key) * 10.0, Eye)) / 100.f);
						}
					}
				}
				Before = MoveTemp(Now);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Torch light: the biggest jump in one step %.1f cd, %d jumps over 3 cd, the nearest %.1f m away; all lights together %.0f cd on average"),
		Worst, Jumps, Jumps > 0 ? Nearest : 0.f, Lit / double(Steps)));
	TestTrue(TEXT("No torch light goes on or off at once"), Worst < 3.f);
	return true;
}

#endif
