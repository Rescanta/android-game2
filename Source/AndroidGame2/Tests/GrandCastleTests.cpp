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

	// Floor 1 (full 4/4 = 16,384 m², 36 rooms) + Floor 2 Part 1 (SW 1/4 = 4,096 m², 9 rooms) = 20,480 m², 45 rooms!
	TestEqual(TEXT("Floor 1: all 4 quarters built"), BuiltQuarters, 4);
	TestEqual(TEXT("Floor 2: Part 1 (SW quarter) built"), Floor2BuiltQuarters, 1);
	TestNearlyEqual(TEXT("Floor 1 footprint is 16,384 m²"), FootprintAreaM2, 16384.f, 1.f);
	TestNearlyEqual(TEXT("Floor 2 Part 1 footprint is 4,096 m²"), Floor2FootprintAreaM2, 4096.f, 1.f);
	TestNearlyEqual(TEXT("Total footprint is 20,480 m²"), TotalFootprintAreaM2, 20480.f, 1.f);
	TestTrue(TEXT("Floor 1 walkable area exceeds 14,500 m²"), InteriorWalkableAreaM2(0) >= 14500.f && InteriorWalkableAreaM2(0) <= 16500.f);
	TestTrue(TEXT("Floor 2 Part 1 walkable area exceeds 3,400 m²"), InteriorWalkableAreaM2(1) >= 3400.f && InteriorWalkableAreaM2(1) <= 4100.f);
	TestTrue(TEXT("Floor 2 elevation cleanly clears Floor 1 ceiling"), FloorZ(1) > CeilingZOf(0) && FloorZ(1) - FloorZ(0) >= 6.f);
	TestTrue(TEXT("Floor 3 elevation cleanly clears Floor 2 ceiling"), FloorZ(2) > CeilingZOf(1) && FloorZ(2) - FloorZ(1) >= 6.f);

	const FLakeTerrain T = FLakeTerrain::MakeGrandCastle();
	TestTrue(TEXT("GrandCastle flag set"), T.bGrandCastle);
	TestFalse(TEXT("Not Fog Survival"), T.bArena);
	TestFalse(TEXT("Not Castle Defence"), T.bCastle);
	TestFalse(TEXT("Not Ruins"), T.bRuins);
	TestFalse(TEXT("No chicken hut"), T.HasHut());
	TestFalse(TEXT("No Lake castle"), T.HasLakeCastle());
	TestEqual(TEXT("Spawn in South Entry Vestibule (Floor 1)"), RoomAt(float(T.PlayerSpawnXY().X), float(T.PlayerSpawnXY().Y), FloorZ(0) + 1.f), RoomIdAtCell(0, 1, 0));
	TestEqual(TEXT("Floor 2 Royal Audience Hall lookup by Z"), RoomAt(-33.5f, -33.5f, FloorZ(1) + 1.f), RoomIdAtCell(1, 1, 1));
	TestTrue(TEXT("Spawn is walkable"), T.IsWalkable(float(T.PlayerSpawnXY().X), float(T.PlayerSpawnXY().Y)));
	TestTrue(TEXT("Part 4 Imperial Ballroom center is walkable"), T.IsWalkable(33.5f, 33.5f));
	TestFalse(TEXT("Outside outer curtain wall is not walkable"), T.IsWalkable(66.f, 0.f));

	// 45 total rooms: 36 on Floor 1 (9 per quarter) + 9 on Floor 2 Part 1!
	TestEqual(TEXT("45 total halls/chambers across Floor 1 + Floor 2 Part 1"), Rooms().Num(), 45);
	int32 Floor1PerQ[5] = {};
	int32 Floor2Count = 0;
	for (const FRoomSpec& R : Rooms())
	{
		if (R.Floor == 0) { Floor1PerQ[R.Quarter]++; }
		else if (R.Floor == 1) { Floor2Count++; }
		TestTrue(FString::Printf(TEXT("Room %s has positive area"), R.Name), R.AreaM2() > 300.f);
		const FVector2D C = R.Center();
		TestEqual(FString::Printf(TEXT("Center maps back to %s"), R.Name), RoomAt(float(C.X), float(C.Y), R.BaseFloorZ() + 1.f), R.Id);
	}
	TestEqual(TEXT("Floor 1 Part 1 has 9 rooms"), Floor1PerQ[1], 9);
	TestEqual(TEXT("Floor 1 Part 2 has 9 rooms"), Floor1PerQ[2], 9);
	TestEqual(TEXT("Floor 1 Part 3 has 9 rooms"), Floor1PerQ[3], 9);
	TestEqual(TEXT("Floor 1 Part 4 has 9 rooms"), Floor1PerQ[4], 9);
	TestEqual(TEXT("Floor 2 Part 1 has 9 rooms"), Floor2Count, 9);

	// 4 outer Floor-1 fortress gatehouses + 6 Floor-2 Part-1 expansion seam gates = 10 sealed gates.
	TestEqual(TEXT("10 sealed gates (4 Floor-1 outer + 6 Floor-2 seam)"), SealedGates().Num(), 10);

	// Every one of the 45 rooms has wall torches and warm torchlight!
	TestTrue(TEXT("At least 300 wall torches placed"), Torches().Num() >= 300);
	TestTrue(TEXT("At least 60 standing fire braziers placed"), Braziers().Num() >= 60);
	TestTrue(TEXT("At least 90 warm room point lights placed"), RoomLights().Num() >= 90);
	// Lamps that reach one spot: well under what the phone may use per screen tile (a tile also catches lamps near its spot), or patches go black.
	int32 MostLamps = 0;
	for (float X = -62.f; X <= 62.f; X += 2.f)
	{
		for (float Y = -62.f; Y <= 62.f; Y += 2.f)
		{
			for (const float Z : { FloorZ(0), CeilingZOf(0), FloorZ(1), CeilingZOf(1) })
			{
				int32 Lamps = 0;
				for (const FRoomLightSpec& L : RoomLights())
				{
					Lamps += FVector::Dist(L.PosM, FVector(X, Y, Z)) < L.RadiusM ? 1 : 0;
				}
				MostLamps = FMath::Max(MostLamps, Lamps);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("At most %d lamps reach one spot (limit per tile %d)"), MostLamps, ALakeWorld::MaxLightsPerTile), MostLamps * 3 / 2 <= ALakeWorld::MaxLightsPerTile);
	for (const FRoomSpec& R : Rooms())
	{
		const bool bHasTorch = Torches().ContainsByPredicate([Id = R.Id](const FTorchSpec& X) { return X.RoomId == Id; });
		const bool bHasLight = RoomLights().ContainsByPredicate([Id = R.Id](const FRoomLightSpec& X) { return X.RoomId == Id; });
		TestTrue(FString::Printf(TEXT("Room %s has wall torches"), R.Name), bHasTorch);
		TestTrue(FString::Printf(TEXT("Room %s has torchlight"), R.Name), bHasLight);
	}

	// 5 staircases (1 open switchback Floor 1->2 + 3 gated Floor 1->2 + 1 gated Floor 2->3).
	TestEqual(TEXT("5 grand staircases"), GrandStairs().Num(), 5);
	const FGrandStairSpec& OpenSW = GrandStairs()[0];
	TestTrue(TEXT("SW Grand Stairwell is open to Floor 2"), OpenSW.bOpenToNextFloor);
	TestEqual(TEXT("SW Grand Stairwell opens into Floor 2 SW Upper Stairwell"), OpenSW.UpperRoomId, RoomIdAtCell(0, 2, 1));
	TestNearlyEqual(TEXT("Open switchback lower mid-flight Z"),
		FloorHeightAt((OpenSW.StartX + OpenSW.EndX) * 0.5f, (OpenSW.Y0 + OpenSW.Y1) * 0.5f, FloorZ(0) + 2.f),
		(OpenSW.StartZ + OpenSW.LandingZ) * 0.5f, 0.05f);
	TestNearlyEqual(TEXT("Open switchback mezzanine Z"),
		FloorHeightAt((OpenSW.LandX0 + OpenSW.LandX1) * 0.5f, (OpenSW.LandY0 + OpenSW.LandY1) * 0.5f, OpenSW.LandingZ + 0.5f),
		OpenSW.LandingZ, 0.05f);
	TestNearlyEqual(TEXT("Open switchback upper mid-flight Z"),
		FloorHeightAt((OpenSW.StartX + OpenSW.EndX) * 0.5f, (OpenSW.UpperY0 + OpenSW.UpperY1) * 0.5f, OpenSW.LandingZ + 1.5f),
		(OpenSW.LandingZ + OpenSW.UpperEndZ) * 0.5f, 0.05f);
	TestNearlyEqual(TEXT("Floor 2 Royal Audience Hall elevation"),
		FloorHeightAt(-33.5f, -33.5f, FloorZ(1) + 1.f), FloorZ(1), 0.05f);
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

	// 1. Solid flagstone floor and solid vaulted ceiling in ALL 45 rooms across Floor 1 + Floor 2 Part 1!
	for (const FRoomSpec& R : Rooms())
	{
		// Probe off-center near the room's North-West promenade (clear of corner crates, column plinths, and stairwell hole!).
		const FVector2D Probe(R.X1 - 2.6f, R.Y0 + 4.4f);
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

	// 2. EVERY SINGLE ONE of the 84 interior doorways (72 on Floor 1 + 12 on Floor 2) is unobstructed for a walking capsule!
	TestTrue(TEXT("At least 84 interior doorways connect Floor 1 + Floor 2 Part 1"), Doorways().Num() >= 84);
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

	// 3. Outer curtain walls AND Floor-2 Part-1 expansion seam walls solidly contain the player!
	{
		const float Z1 = (FloorZ(0) + 1.2f) * 100.f;
		const float Z2 = (FloorZ(1) + 1.2f) * 100.f;
		struct FWallCheck { const TCHAR* Name; FVector From, To; };
		const FWallCheck Checks[] = {
			{ TEXT("F1 South outer gate blocks leaving South"),         FVector(-6100.f, -3350.f, Z1), FVector(-6500.f, -3350.f, Z1) },
			{ TEXT("F1 North outer gate blocks leaving North"),         FVector( 6100.f, -3350.f, Z1), FVector( 6500.f, -3350.f, Z1) },
			{ TEXT("F1 West outer wall blocks leaving West"),           FVector( 3350.f, -6100.f, Z1), FVector( 3350.f, -6500.f, Z1) },
			{ TEXT("F1 East outer wall blocks leaving East"),           FVector( 3350.f,  6100.f, Z1), FVector( 3350.f,  6500.f, Z1) },
			{ TEXT("F2 South outer wall blocks leaving South"),         FVector(-6100.f, -3350.f, Z2), FVector(-6500.f, -3350.f, Z2) },
			{ TEXT("F2 West outer wall blocks leaving West"),           FVector(-3350.f, -6100.f, Z2), FVector(-3350.f, -6500.f, Z2) },
			{ TEXT("F2 North Part-2 seam gate blocks entering Part 2"), FVector( -200.f, -3350.f, Z2), FVector(  200.f, -3350.f, Z2) },
			{ TEXT("F2 East Part-3 seam gate blocks entering Part 3"),  FVector(-3350.f,  -200.f, Z2), FVector(-3350.f,   200.f, Z2) },
		};
		for (const FWallCheck& C : Checks)
		{
			FHitResult Hit;
			const bool bBlocked = Test.World->SweepSingleByChannel(Hit, C.From, C.To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
			TestTrue(C.Name, bBlocked);
		}
	}

	// 4. Open SW Switchback Staircase lets a real player capsule walk all the way from Floor 1 -> Mezzanine -> Floor 2 unobstructed!
	{
		const FGrandStairSpec& OpenSW = GrandStairs()[0];
		const float LowY = (OpenSW.Y0 + OpenSW.Y1) * 0.5f;
		const float UpY = (OpenSW.UpperY0 + OpenSW.UpperY1) * 0.5f;
		const float LandX = (OpenSW.LandX0 + OpenSW.LandX1) * 0.5f;

		// Solid upper flight mid-step & solid Floor-2 arrival promenade
		FHitResult UpStepHit;
		const float MidX = (OpenSW.StartX + OpenSW.EndX) * 0.5f;
		const bool bUpStep = Test.World->LineTraceSingleByChannel(UpStepHit,
			FVector(MidX * 100.f, UpY * 100.f, (OpenSW.UpperEndZ + 1.5f) * 100.f),
			FVector(MidX * 100.f, UpY * 100.f, (OpenSW.LandingZ - 0.5f) * 100.f), ECC_WorldStatic);
		TestTrue(TEXT("SW open upper switchback flight has solid steps"), bUpStep);
		if (bUpStep)
		{
			TestNearlyEqual(TEXT("SW upper flight mid-step Z"), float(UpStepHit.Location.Z), ((OpenSW.LandingZ + OpenSW.UpperEndZ) * 0.5f) * 100.f, 25.f);
		}

		// Double-height open stairwell shaft directly above upper flight must open cleanly up to Floor 2's ceiling (no Floor-1 ceiling slab/beam)!
		FHitResult OverheadHit;
		const bool bOverhead = Test.World->LineTraceSingleByChannel(OverheadHit,
			FVector(MidX * 100.f, UpY * 100.f, (OpenSW.UpperEndZ - 0.8f) * 100.f),
			FVector(MidX * 100.f, UpY * 100.f, (CeilingZOf(1) + 1.5f) * 100.f), ECC_WorldStatic);
		TestTrue(TEXT("SW double-height stairwell reaches Floor 2 ceiling"), bOverhead);
		if (bOverhead)
		{
			TestTrue(TEXT("No Floor-1 ceiling or beam blocking stairwell shaft (hits > 12 m)"), OverheadHit.Location.Z > 1200.f);
		}

		// Walking capsule ascending the upper flight (+1.45 m above stair slope clears step noses cleanly) & stepping onto Floor 2!
		FHitResult ShaftCheck;
		const bool bShaftBlocked = Test.World->SweepSingleByChannel(ShaftCheck,
			FVector(OpenSW.EndX * 100.f, UpY * 100.f, (OpenSW.LandingZ + 1.45f) * 100.f),
			FVector(OpenSW.StartX * 100.f, UpY * 100.f, (OpenSW.UpperEndZ + 1.45f) * 100.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(TEXT("SW upper switchback flight to Floor 2 is 100% unobstructed"), bShaftBlocked);

		FHitResult ExitCheck;
		const bool bExitBlocked = Test.World->SweepSingleByChannel(ExitCheck,
			FVector(OpenSW.StartX * 100.f, UpY * 100.f, (OpenSW.UpperEndZ + 1.15f) * 100.f),
			FVector((OpenSW.StartX + 3.0f) * 100.f, UpY * 100.f, (OpenSW.UpperEndZ + 1.15f) * 100.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(TEXT("Stepping off SW upper flight onto Floor 2 promenade is unobstructed"), bExitBlocked);

		// Turning across the mezzanine from lower flight to upper flight is unobstructed!
		FHitResult TurnCheck;
		const bool bTurnBlocked = Test.World->SweepSingleByChannel(TurnCheck,
			FVector(LandX * 100.f, LowY * 100.f, (OpenSW.LandingZ + 1.15f) * 100.f),
			FVector(LandX * 100.f, UpY * 100.f, (OpenSW.LandingZ + 1.15f) * 100.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestFalse(TEXT("SW mezzanine turn from lower to upper flight is unobstructed"), bTurnBlocked);
	}

	// 5. All 4 gated staircases (Floor 1 NW/SE/NE + Floor 2 SW -> Floor 3) have solid landings & sealed wrought-iron gates!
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

	// 6. Animated real flames (M_Flame) + warm point lights + lean mobile instance budget!
	UCastleFlameComponent* Flames = Castle->FindComponentByClass<UCastleFlameComponent>();
	if (TestNotNull(TEXT("Animated castle torch flames component created"), Flames))
	{
		TestTrue(TEXT("Flames cover all wall torches, braziers, and hearths"), Flames->NumFlames() >= Torches().Num() + Braziers().Num());
		TestEqual(TEXT("Every room light flickers gently"), Flames->NumFlickerLights(), RoomLights().Num());

		// Only what could be in the picture is animated (the phone's processor time).
		using F = UCastleFlameComponent;
		const FVector Eye(0.f, 0.f, 200.f), East(1.f, 0.f, 0.f);
		TestTrue(TEXT("Ahead is in view"), F::IsInView(FVector(9000.f, 0.f, 200.f), 500.f, Eye, East));
		TestTrue(TEXT("Beyond the picture's edge still counts (quick turns)"), F::IsInView(FVector(3000.f, 9000.f, 200.f), 100.f, Eye, East));
		TestFalse(TEXT("Far behind is not"), F::IsInView(FVector(-9000.f, 0.f, 200.f), 500.f, Eye, East));
		TestTrue(TEXT("Close behind is"), F::IsInView(FVector(-700.f, 0.f, 200.f), 100.f, Eye, East));
		TestTrue(TEXT("Flames are split into a few groups"), Flames->NumGroups() >= 16 && Flames->NumGroups() <= 60);
		Flames->Animate(0.03f, Eye, FVector::ZeroVector);
		TestEqual(TEXT("No camera yet: every flame"), Flames->NumFlamesAnimated(), Flames->NumFlames());
		TestEqual(TEXT("No camera yet: every light"), Flames->NumLightsAnimated(), Flames->NumFlickerLights());
		const FVector Corner(-5700.f, -3100.f, 220.f);
		Flames->Animate(0.03f, Corner, -East);
		AddInfo(FString::Printf(TEXT("%d groups; looking away: %d of %d flames, %d of %d lights"), Flames->NumGroups(), Flames->NumFlamesAnimated(),
			Flames->NumFlames(), Flames->NumLightsAnimated(), Flames->NumFlickerLights()));
		TestTrue(TEXT("Looking away from the castle: few flames"), Flames->NumFlamesAnimated() > 0 && Flames->NumFlamesAnimated() < Flames->NumFlames() / 2);
		TestTrue(TEXT("Looking away from the castle: few lights"), Flames->NumLightsAnimated() > 0 && Flames->NumLightsAnimated() < Flames->NumFlickerLights() / 2);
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
	AddInfo(FString::Printf(TEXT("Grand Castle (F1 4/4 + F2 1/4, 20480 m2): %d ISM components (%d instances), %d point lights"), ISMs.Num(), Instances, Lights.Num()));
	TestTrue(TEXT("Grand Castle stays well within mobile instance budget"), Instances > 200 && Instances < 3000);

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
