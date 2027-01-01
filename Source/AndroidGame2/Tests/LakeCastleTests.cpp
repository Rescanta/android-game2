#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/FighterRules.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/SpawnRules.h"
#include "ProceduralMeshComponent.h"
#include "World/ChickenHutHunt.h"
#include "World/ChickenHutWalk.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SpiderEnemy.h"
#include "Game/GameSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "World/LakeCastleNav.h"
#include "World/LakeCastleRules.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"

namespace LakeCastleTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FLakeCastleTestWorld
	{
		UWorld* World = nullptr;
		FLakeCastleTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LakeCastleTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FLakeCastleTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeCastleRulesTest, "AndroidGame2.LakeCastle.Rules", LakeCastleTestsLocal::Flags)
bool FLakeCastleRulesTest::RunTest(const FString& Parameters)
{
	using namespace LakeCastleRules;
	TestTrue(TEXT("At least 3 full interior storeys"), NumInteriorStoreys >= 3);
	TestTrue(TEXT("Grand storey headroom >= 4 m"), StoreyHeight - FloorSlab >= 4.0f);
	TestTrue(TEXT("Walkable roof battlements above 3rd storey"), RoofZ >= 13.5f);
	TestTrue(TEXT("Front watchtower decks rise 4 storeys high"), FrontTowerDeckZ >= 18.f);
	TestTrue(TEXT("Rear citadel spires rise > 25 m"), RearTowerWallZ + RearTowerSpireH >= 25.f);
	TestTrue(TEXT("Front gateway wide and tall enough for player"), GateOpenHalfW * 2.f >= 4.0f && GateOpenHeight >= 3.5f);
	TestTrue(TEXT("Rear sally-port wide and tall enough"), BackOpenHalfW * 2.f >= 3.0f && BackOpenHeight >= 3.2f);

	const TArray<FStairFlight> Flights = Stairs();
	TestEqual(TEXT("Six climbable stair flights (3 interior + gatehouse + 2 watchtowers)"), Flights.Num(), 6);
	for (int32 i = 0; i < Flights.Num(); ++i)
	{
		const FStairFlight& S = Flights[i];
		TestTrue(FString::Printf(TEXT("Flight %d riser climbable (%.2f m <= 0.30 m)"), i, S.RiserHeight()), S.RiserHeight() > 0.05f && S.RiserHeight() <= 0.30f);
		TestTrue(FString::Printf(TEXT("Flight %d tread comfortable (%.2f m >= 0.40 m)"), i, S.TreadDepth()), S.TreadDepth() >= 0.40f);
		TestTrue(FString::Printf(TEXT("Flight %d slope walkable (%.1f deg <= 35 deg)"), i, S.SlopeDegrees()), S.SlopeDegrees() > 10.f && S.SlopeDegrees() <= 35.f);
		TestTrue(FString::Printf(TEXT("Flight %d width generous (%.1f m >= 1.8 m)"), i, S.Width), S.Width >= 1.8f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeCastlePlacementTest, "AndroidGame2.LakeCastle.Placement", LakeCastleTestsLocal::Flags)
bool FLakeCastlePlacementTest::RunTest(const FString& Parameters)
{
	using namespace LakeCastleRules;
	const FLakeTerrain T;
	TestTrue(TEXT("Lake map has the old castle"), T.HasLakeCastle());
	TestFalse(TEXT("Survival field has no Lake castle"), FLakeTerrain::MakeArena(60.f).HasLakeCastle());
	TestFalse(TEXT("Castle Defence has no Lake castle"), FLakeTerrain::MakeCastle().HasLakeCastle());
	TestFalse(TEXT("Survival 2 ruins has no Lake castle"), FLakeTerrain::MakeRuins().HasLakeCastle());

	const FLakeTerrain::FFrame F = T.LakeCastleFrame();
	// Across the lake from the player spawn, front (+Y) facing the water.
	const FVector2D Spawn = T.PlayerSpawnXY();
	TestTrue(TEXT("Castle sits far across the lake from player spawn"), FVector2D::Distance(Spawn, F.Origin) > 150.f);
	const FVector2D Front = F.ToWorld(0.f, 15.f);
	TestTrue(TEXT("Castle front (+Y) faces the lake"), T.ShoreDistance(Front.X, Front.Y) < T.ShoreDistance(F.Origin.X, F.Origin.Y));

	// Flattened clearing: walkable, dry, behind the footpath, well inside the forest boundary, flat.
	const float BaseZ = T.LakeCastleBaseZ();
	bool bAllFlat = true;
	for (float X = ClearX0; X <= ClearX1; X += 2.f)
	{
		for (float Y = ClearY0; Y <= ClearY1; Y += 2.f)
		{
			const FVector2D P = F.ToWorld(X, Y);
			const bool bOk = T.IsWalkable(P.X, P.Y) && T.ShoreDistance(P.X, P.Y) > 14.f
				&& T.DistanceInsideBoundary(P.X, P.Y) > 8.f
				&& FMath::Abs(T.Height(P.X, P.Y) - BaseZ) < 0.02f
				&& T.IsNearLakeCastle(P.X, P.Y, 0.01f);
			if (!bOk && bAllFlat)
			{
				AddError(FString::Printf(TEXT("Castle clearing issue at local (%.0f, %.0f): walkable=%d shore=%.1f boundary=%.1f H=%.2f vs %.2f"),
					X, Y, T.IsWalkable(P.X, P.Y), T.ShoreDistance(P.X, P.Y), T.DistanceInsideBoundary(P.X, P.Y), T.Height(P.X, P.Y), BaseZ));
			}
			bAllFlat &= bOk;
		}
	}
	TestTrue(TEXT("Entire castle clearing is flat, walkable and clear of shore/boundary"), bAllFlat);

	// No overlap with existing Lake landmarks: big stones, night fires, fighter spawn, footpath, chicken hut.
	for (const FVector2D& S : T.BigStones())
	{
		TestFalse(TEXT("No big stone inside castle clearing"), T.IsNearLakeCastle(S.X, S.Y, 2.f));
	}
	for (const FVector2D& Fire : T.FirePlaces())
	{
		TestFalse(TEXT("No night fire inside castle clearing"), T.IsNearLakeCastle(Fire.X, Fire.Y, 4.f));
	}
	const FVector2D Fighter = FighterRules::SpawnXY(T);
	TestFalse(TEXT("Fighter ally does not spawn inside castle clearing"), T.IsNearLakeCastle(Fighter.X, Fighter.Y, 4.f));
	const FVector2D HutPos = T.HutFrame().Origin;
	TestFalse(TEXT("Chicken hut start is well clear of castle"), T.IsNearLakeCastle(HutPos.X, HutPos.Y, 15.f));
	TestFalse(TEXT("Castle is well clear of chicken hut walk corridor"), T.IsNearHut(F.Origin.X, F.Origin.Y, 15.f));
	// Footpath around the lake stays clear of the castle's stone masonry footprint.
	for (int32 i = 0; i < 180; ++i)
	{
		const float Theta = -UE_PI + UE_TWO_PI * i / 180.f;
		const FVector2D Shore = T.ShorePoint(Theta);
		const FVector2D Path = Shore + T.InlandNormal(Shore.X, Shore.Y) * T.PathOffset(Theta);
		TestFalse(TEXT("Footpath stays outside castle masonry footprint"), T.IsInsideLakeCastle(Path.X, Path.Y, 0.5f));
	}
	// Day-12 hunting hut treats the castle as blocked, and boss woods entries avoid it.
	TestTrue(TEXT("Hunting chicken hut avoids the Lake castle"),
		ChickenHutWalk::FHutHunt::IsBlocked(T, T.BigStones(), T.FirePlaces(), F.Origin));
	FRandomStream Rng(42);
	for (int32 i = 0; i < 20; ++i)
	{
		SpawnRules::FWoodsEntry Entry;
		if (SpawnRules::ChooseAcrossEntry(T, Rng, Entry))
		{
			TestFalse(TEXT("Entry across the lake avoids castle"), T.IsNearLakeCastle(Entry.Entry.X, Entry.Entry.Y, 7.5f));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeCastleWalkableTest, "AndroidGame2.LakeCastle.WalkableAndSolid", LakeCastleTestsLocal::Flags)
bool FLakeCastleWalkableTest::RunTest(const FString& Parameters)
{
	using namespace LakeCastleRules;
	LakeCastleTestsLocal::FLakeCastleTestWorld Test;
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
	const FLakeTerrain::FFrame F = T.LakeCastleFrame();
	const float BaseZ = T.LakeCastleBaseZ();
	const FVector O = Lake->GetActorLocation();
	auto At = [&](float LX, float LY, float LZ) -> FVector
	{
		const FVector2D W = F.ToWorld(LX, LY);
		return O + FVector(W.X * 100.f, W.Y * 100.f, (BaseZ + LZ) * 100.f);
	};

	// 1. Photo stone texture & material assets exist and are applied to the castle's walls.
	TestNotNull(TEXT("T_LakeCastleStone texture exists"), LoadObject<UObject>(nullptr, TEXT("/Game/Lake/Textures/T_LakeCastleStone.T_LakeCastleStone")));
	TestNotNull(TEXT("M_LakeCastleStone material exists"), LoadObject<UObject>(nullptr, TEXT("/Game/Lake/Materials/M_LakeCastleStone.M_LakeCastleStone")));
	int32 PhotoWallMeshes = 0;
	TArray<UProceduralMeshComponent*> PMCs;
	Lake->GetComponents(PMCs);
	for (const UProceduralMeshComponent* PMC : PMCs)
	{
		if (PMC->GetMaterial(0) && PMC->GetMaterial(0)->GetName().Contains(TEXT("LakeCastleStone")))
		{
			++PhotoWallMeshes;
		}
	}
	TestTrue(FString::Printf(TEXT("Castle walls wear M_LakeCastleStone (%d meshes)"), PhotoWallMeshes), PhotoWallMeshes >= 6);

	// 2. Solid exterior stone walls stop a walking player capsule.
	const FCollisionShape PlayerCap = FCollisionShape::MakeCapsule(34.f, 90.f);
	FHitResult Hit;
	const bool bFrontWallBlocks = Test.World->SweepSingleByChannel(Hit, At(10.f, 16.f, 1.6f), At(10.f, 8.f, 1.6f), FQuat::Identity, ECC_Pawn, PlayerCap);
	TestTrue(TEXT("Solid front stone wall blocks player capsule"), bFrontWallBlocks && !Hit.bStartPenetrating);
	const bool bSideWallBlocks = Test.World->SweepSingleByChannel(Hit, At(19.f, 0.f, 1.6f), At(12.f, 0.f, 1.6f), FQuat::Identity, ECC_Pawn, PlayerCap);
	TestTrue(TEXT("Solid side stone wall blocks player capsule"), bSideWallBlocks && !Hit.bStartPenetrating);

	// 3. Open arched Front Gatehouse entrance and Back Sally-Port let a standing player walk straight inside!
	const bool bFrontGateBlocked = Test.World->SweepSingleByChannel(Hit, At(0.f, 16.5f, GroundFloorZ + 1.0f), At(0.f, 6.f, GroundFloorZ + 1.0f), FQuat::Identity, ECC_Pawn, PlayerCap);
	TestFalse(TEXT("Front arched gatehouse doorway is clear to walk through"), bFrontGateBlocked);
	const bool bBackGateBlocked = Test.World->SweepSingleByChannel(Hit, At(0.f, -14.5f, GroundFloorZ + 1.0f), At(0.f, -6.f, GroundFloorZ + 1.0f), FQuat::Identity, ECC_Pawn, PlayerCap);
	TestFalse(TEXT("Back arched sally-port is clear to walk through"), bBackGateBlocked);

	// 4. Solid walkable floors on ALL 3 interior storeys + Level 4 Roof Battlements + Gatehouse Deck + Both Front Watchtowers!
	const struct { const TCHAR* Name; float X, Y, ExpectedZ; } Floors[] = {
		{ TEXT("Storey 1 (ground hall)"),         0.f,  0.f, FloorZ(0) },
		{ TEXT("Storey 2 (middle hall)"),         0.f,  0.f, FloorZ(1) },
		{ TEXT("Storey 3 (upper chamber)"),       0.f,  0.f, FloorZ(2) },
		{ TEXT("Level 4 (roof battlements)"),     0.f,  2.f, RoofZ },
		{ TEXT("Gatehouse overlook deck"),        0.f, 13.5f, GatehouseDeckZ },
		{ TEXT("Front-West watchtower deck"), -TowerOffsetX, TowerOffsetY, FrontTowerDeckZ },
		{ TEXT("Front-East watchtower deck"),  TowerOffsetX, TowerOffsetY, FrontTowerDeckZ },
	};
	for (const auto& Fl : Floors)
	{
		const bool bHitFloor = Test.World->LineTraceSingleByChannel(Hit, At(Fl.X, Fl.Y, Fl.ExpectedZ + 2.0f), At(Fl.X, Fl.Y, Fl.ExpectedZ - 1.5f), ECC_WorldStatic);
		const float GotLocalZ = (float(Hit.Location.Z) - float(O.Z)) / 100.f - BaseZ;
		TestTrue(FString::Printf(TEXT("%s has solid floor at %.2f m (got %.2f m)"), Fl.Name, Fl.ExpectedZ, GotLocalZ),
			bHitFloor && FMath::IsNearlyEqual(GotLocalZ, Fl.ExpectedZ, 0.15f));
	}

	// 5. All 6 staircases have solid treads and unobstructed capsule headroom from bottom to top!
	const TArray<FStairFlight> Flights = Stairs();
	for (int32 f = 0; f < Flights.Num(); ++f)
	{
		const FStairFlight& S = Flights[f];
		bool bFlightOk = true;
		for (int32 k = 1; k < S.Steps; k += 3)
		{
			const float TFrac = (float(k) + 0.5f) / float(S.Steps);
			const FVector2D XY = FMath::Lerp(S.StartXY, S.EndXY, TFrac);
			const float StepTopZ = S.StartZ + float(k + 1) * S.RiserHeight();
			const bool bHasStep = Test.World->LineTraceSingleByChannel(Hit, At(float(XY.X), float(XY.Y), StepTopZ + 1.2f), At(float(XY.X), float(XY.Y), StepTopZ - 1.0f), ECC_WorldStatic);
			const float GotZ = (float(Hit.Location.Z) - float(O.Z)) / 100.f - BaseZ;
			// Check standing capsule headroom clear of walls/ceilings/beams (bottom sits above the next step riser).
			const bool bClearHead = !Test.World->OverlapAnyTestByChannel(At(float(XY.X), float(XY.Y), StepTopZ + S.RiserHeight() + 0.95f), FQuat::Identity, ECC_Pawn, PlayerCap);
			if (!bHasStep || FMath::Abs(GotZ - StepTopZ) > 0.15f || !bClearHead)
			{
				AddError(FString::Printf(TEXT("Flight %d step %d failed: hit=%d gotZ=%.2f expected=%.2f clearHead=%d"),
					f, k, bHasStep, GotZ, StepTopZ, bClearHead));
				bFlightOk = false;
				break;
			}
		}
		TestTrue(FString::Printf(TEXT("Stair flight %d has solid steps and clear headroom"), f), bFlightOk);
	}

	// 5B. Solid handrails guard every open stair edge, gatehouse rear drop, watchtower bridge & back entrance steps,
	// while keeping the stair centerlines and watchtower bridge doorways cleanly walkable!
	for (int32 f = 0; f < Flights.Num(); ++f)
	{
		const FStairFlight& S = Flights[f];
		const FVector2D Dir = (S.EndXY - S.StartXY).GetSafeNormal();
		const FVector2D Side(-Dir.Y, Dir.X);
		const FVector2D MidXY = FMath::Lerp(S.StartXY, S.EndXY, 0.5f);
		// Lift capsule bottom clear of the uphill step riser inside the 34 cm capsule radius, while still squarely hitting the 1.02 m handrail.
		const float MidZ = FMath::Lerp(S.StartZ, S.EndZ, 0.5f) + S.RiserHeight() * 1.6f + 0.95f;
		const float OutDist = S.Width * 0.5f + 0.65f;
		if (S.bIndoors)
		{
			const float OpenSign = (S.StartXY.X < 0.f) ? -1.f : 1.f;
			const FVector2D OutXY = MidXY + Side * (OpenSign * OutDist);
			const bool bBlocked = Test.World->SweepSingleByChannel(Hit, At(float(MidXY.X), float(MidXY.Y), MidZ),
				At(float(OutXY.X), float(OutXY.Y), MidZ), FQuat::Identity, ECC_Pawn, PlayerCap);
			TestTrue(FString::Printf(TEXT("Interior flight %d open-side handrail blocks sideways fall (hit=%d pen=%d dist=%.0f)"),
				f, bBlocked, Hit.bStartPenetrating, Hit.Distance), bBlocked && !Hit.bStartPenetrating);
		}
		else
		{
			for (const float LR : { -1.f, 1.f })
			{
				const FVector2D OutXY = MidXY + Side * (LR * OutDist);
				const bool bBlocked = Test.World->SweepSingleByChannel(Hit, At(float(MidXY.X), float(MidXY.Y), MidZ),
					At(float(OutXY.X), float(OutXY.Y), MidZ), FQuat::Identity, ECC_Pawn, PlayerCap);
				TestTrue(FString::Printf(TEXT("Outdoor flight %d side %.0f handrail blocks sideways fall (hit=%d pen=%d dist=%.0f)"),
					f, LR, bBlocked, Hit.bStartPenetrating, Hit.Distance), bBlocked && !Hit.bStartPenetrating);
			}
		}
	}
	// Gatehouse overlook deck rear railings block walking backward off the 15.45 m deck.
	for (const float SideSign : { -1.f, 1.f })
	{
		const bool bGateRailBlocks = Test.World->SweepSingleByChannel(Hit,
			At(SideSign * 2.8f, HalfD + 0.5f, GatehouseDeckZ + 1.0f),
			At(SideSign * 2.8f, HalfD - 2.0f, GatehouseDeckZ + 1.0f), FQuat::Identity, ECC_Pawn, PlayerCap);
		TestTrue(TEXT("Gatehouse overlook rear railing blocks falling off deck"), bGateRailBlocks && !Hit.bStartPenetrating);
	}
	// Watchtower bridges: both side rails block falls, and the path from stair top into both watchtower decks is clear!
	for (const float SideSign : { -1.f, 1.f })
	{
		for (const float OutY : { 7.5f, 12.1f })
		{
			const bool bBridgeRailBlocks = Test.World->SweepSingleByChannel(Hit,
				At(SideSign * 13.5f, 9.8f, FrontTowerDeckZ + 1.0f),
				At(SideSign * 13.5f, OutY, FrontTowerDeckZ + 1.0f), FQuat::Identity, ECC_Pawn, PlayerCap);
			TestTrue(TEXT("Front watchtower bridge handrail blocks sideways fall"), bBridgeRailBlocks && !Hit.bStartPenetrating);
		}
		const bool bBridgeWalkClear = !Test.World->SweepSingleByChannel(Hit,
			At(SideSign * 12.3f, 9.8f, FrontTowerDeckZ + 1.0f),
			At(SideSign * 15.4f, 9.8f, FrontTowerDeckZ + 1.0f), FQuat::Identity, ECC_Pawn, PlayerCap)
			&& !Test.World->SweepSingleByChannel(Hit,
			At(SideSign * 15.4f, 9.8f, FrontTowerDeckZ + 1.0f),
			At(SideSign * TowerOffsetX, TowerOffsetY, FrontTowerDeckZ + 1.0f), FQuat::Identity, ECC_Pawn, PlayerCap);
		TestTrue(TEXT("Player walks cleanly across bridge through watchtower doorway"), bBridgeWalkClear);
	}
	// Back sally-port exterior steps are flanked by handrails on both sides.
	for (const float SideSign : { -1.f, 1.f })
	{
		const bool bBackStepRailBlocks = Test.World->SweepSingleByChannel(Hit,
			At(0.f, -HalfD - 0.8f, GroundFloorZ + 0.8f),
			At(SideSign * (BackOpenHalfW + 1.2f), -HalfD - 0.8f, GroundFloorZ + 0.8f), FQuat::Identity, ECC_Pawn, PlayerCap);
		TestTrue(TEXT("Back sally-port exterior step handrail blocks sideways step-off"), bBackStepRailBlocks && !Hit.bStartPenetrating);
	}

	// 6. Drawn shadow casters exist for the Lake castle.
	int32 CastleCasters = 0;
	for (const FShadowCaster& C : Lake->GetShadowCasters())
	{
		if (FVector2D::DistSquared(C.XY, F.Origin) < FMath::Square(26.f))
		{
			++CastleCasters;
		}
	}
	TestTrue(FString::Printf(TEXT("Lake castle registers drawn shadow casters (%d)"), CastleCasters), CastleCasters >= 5);

	// 7. GetFloorZ reports upper castle storeys accurately (e.g. for corpses/stones landing on roof).
	const float RoofFloorCm = Lake->GetFloorZ(At(0.f, 2.f, RoofZ + 0.5f));
	TestNearlyEqual(TEXT("GetFloorZ returns Level 4 roof height"), RoofFloorCm, float(O.Z) + (BaseZ + RoofZ) * 100.f, 15.f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeCastleSpiderRulesTest, "AndroidGame2.LakeCastle.SpiderRules", LakeCastleTestsLocal::Flags)
bool FLakeCastleSpiderRulesTest::RunTest(const FString& Parameters)
{
	using namespace LakeCastleRules;
	// Two at once as the player comes in, two more every 30 s, none while away, and never more than MaxAlive.
	LakeCastleNav::FNest Nest;
	TestEqual(TEXT("none while the player is elsewhere"), Nest.Tick(1.f, false, 0), 0);
	TestEqual(TEXT("two at once"), Nest.Tick(0.1f, true, 0), 2);
	int32 Came = 0;
	for (int32 i = 0; i < 299; ++i)
	{
		Came += Nest.Tick(0.1f, i % 20 < 10, 2); // (runs in and out)
	}
	TestEqual(TEXT("no more within 30 s"), Came, 0);
	TestEqual(TEXT("two more after 30 s"), Nest.Tick(0.2f, true, 2), 2);
	TestEqual(TEXT("not too many for the phone"), Nest.Tick(60.f, true, LakeCastleNav::FNest::MaxAlive), 0);
	TestEqual(TEXT("then as soon as there is room"), Nest.Tick(0.1f, true, LakeCastleNav::FNest::MaxAlive - 1), 1);

	TestTrue(TEXT("called in the ground hall"), LakeCastleNav::CallsSpiders(FVector(0.f, 0.f, FloorZ(0))));
	TestTrue(TEXT("called in the gatehouse"), LakeCastleNav::CallsSpiders(FVector(0.f, 13.f, FloorZ(0))));
	TestFalse(TEXT("not outside"), LakeCastleNav::CallsSpiders(FVector(0.f, 20.f, 0.f)));
	TestFalse(TEXT("not on the storey above"), LakeCastleNav::CallsSpiders(FVector(0.f, 0.f, FloorZ(1))));
	TestFalse(TEXT("not on the roof"), LakeCastleNav::CallsSpiders(FVector(0.f, 0.f, RoofZ)));
	for (const FVector& S : LakeCastleNav::NestSpots())
	{
		TestEqual(TEXT("they come on the storey above"), LakeCastleNav::LevelAt(S), 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeCastleSpiderHuntTest, "AndroidGame2.LakeCastle.SpidersReachThePlayer", LakeCastleTestsLocal::Flags)
bool FLakeCastleSpiderHuntTest::RunTest(const FString& Parameters)
{
	using namespace LakeCastleRules;
	LakeCastleTestsLocal::FLakeCastleTestWorld Test;
	UWorld* World = Test.World;
	if (AWorldSettings* WS = World->GetWorldSettings())
	{
		WS->NotifyBeginPlay();
	}
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	auto Tick = [&]() { ++GFrameCounter; World->Tick(LEVELTICK_All, 1.f / 60.f); };
	Tick();
	const FLakeTerrain::FFrame F = Lake->GetTerrain().LakeCastleFrame();
	const float BaseZ = Lake->GetTerrain().LakeCastleBaseZ();
	const FVector O = Lake->GetActorLocation();
	auto At = [&](const FVector& L, float Up) { return O + FVector(F.ToWorld(L.X, L.Y), BaseZ + L.Z + Up) * 100.f; };
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), FTransform(At(FVector(0.f, 0.f, FloorZ(0)), 1.f)), SP);
	APlayerController* PC = World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	TGuardValue<bool> NoAutoFire(FGameSettings::Get().bAutoFire, false);
	// Wherever the player waits on the ground storey, and also upstairs or out on the grass afterwards.
	const FVector Places[] = { FVector(0.f, 0.f, FloorZ(0)), FVector(10.f, -9.f, FloorZ(0)), FVector(-10.f, 9.f, FloorZ(0)), FVector(0.f, 13.f, FloorZ(0)),
		FVector(9.f, 0.f, FloorZ(1)), FVector(0.f, 6.f, FloorZ(2)), FVector(0.f, 2.f, RoofZ), FVector(10.f, 19.f, 0.f), FVector(-22.f, 0.f, 0.f) };
	const TArray<FVector> Nest = LakeCastleNav::NestSpots();
	for (int32 p = 0; p < UE_ARRAY_COUNT(Places); ++p)
	{
		for (const FVector& From : { Nest[p % Nest.Num()], Nest[(p + 3) % Nest.Num()] })
		{
			Player->Revive(FTransform(At(Places[p], 1.f)));
			ASpiderEnemy* Spider = World->SpawnActor<ASpiderEnemy>(ASpiderEnemy::StaticClass(), FTransform(At(From, 0.75f)), SP);
			float BittenAfter = -1.f;
			const float Before = Player->GetHealth();
			for (int32 i = 0; i < 60 * 30 && BittenAfter < 0.f; ++i)
			{
				Tick();
				BittenAfter = Player->GetHealth() < Before ? i / 60.f : -1.f;
			}
			const FVector S = (Spider->GetActorLocation() - O) / 100.f;
			const FVector2D SL = F.ToLocal(FVector2D(S));
			const FString What = FString::Printf(TEXT("spider from (%.1f, %.1f) bites the player at %s after %.1f s (it is at %.1f, %.1f, %.1f)"), From.X, From.Y, *Places[p].ToString(), BittenAfter,
				SL.X, SL.Y, S.Z - BaseZ);
			AddInfo(What);
			TestTrue(What, BittenAfter > 0.f && BittenAfter < 25.f);
			Spider->Destroy();
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeCastleNobodyStaysTest, "AndroidGame2.LakeCastle.NobodyStaysThere", LakeCastleTestsLocal::Flags)
bool FLakeCastleNobodyStaysTest::RunTest(const FString& Parameters)
{
	// Found by the computer playing whole games (Level.FullGames): giants stood between the castle's towers for good, and flyers that had got in through
	// a window pushed against its walls from inside, while the player waited across the lake.
	using namespace LakeCastleRules;
	LakeCastleTestsLocal::FLakeCastleTestWorld Test;
	UWorld* World = Test.World;
	World->GetWorldSettings()->NotifyBeginPlay();
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	const FLakeTerrain::FFrame F = Lake->GetTerrain().LakeCastleFrame();
	const float BaseZ = Lake->GetTerrain().LakeCastleBaseZ();
	const FVector O = Lake->GetActorLocation();
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform(), SP);
	APlayerController* PC = World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	Player->SetInvincible(1.e6f);
	TGuardValue<bool> NoAutoFire(FGameSettings::Get().bAutoFire, false);
	struct FStart { EEnemyKind Kind; float Height; FVector At; };
	TArray<FStart> Starts;
	for (const float H : { 4.f, 8.f })
	{
		for (const FVector& At : { FVector(-9.3f, -14.f, 0.f), FVector(0.f, -21.f, 0.f), FVector(9.f, -14.5f, 0.f), FVector(18.6f, 0.f, 0.f), FVector(-18.6f, 3.f, 0.f), FVector(-10.f, 15.f, 0.f) })
		{
			Starts.Add({ EEnemyKind::Giant, H, At });
		}
	}
	Starts.Add({ EEnemyKind::Spear, 0.f, FVector(-9.3f, -13.f, 0.f) });
	for (int32 S = 0; S < NumInteriorStoreys; ++S)
	{
		for (const FVector2D& At : { FVector2D(-12.3f, 10.f), FVector2D(8.f, 10.f), FVector2D(9.f, -9.f) })
		{
			Starts.Add({ EEnemyKind::Flyer, 0.f, FVector(At, FloorZ(S) + 2.f) });
		}
	}
	Starts.Add({ EEnemyKind::Flyer, 0.f, FVector(0.f, -30.f, 8.f) });
	for (const FStart& S : Starts)
	{
		const FTransform T(O + FVector(F.ToWorld(S.At.X, S.At.Y), BaseZ + S.At.Z) * 100.f);
		AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		C->SetKind(S.Kind, S.Height);
		FTransform Up = T;
		Up.AddToTranslation(FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 20.f));
		C->FinishSpawning(Up);
		float After = -1.f;
		for (int32 i = 0; i < 45 * 30 && After < 0.f; ++i)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 30.f);
			After = FVector::Dist2D(C->GetActorLocation(), T.GetLocation()) > 4500.f ? i / 30.f : -1.f;
		}
		const FVector2D Now = F.ToLocal(FVector2D(Lake->ToMetres(C->GetActorLocation())));
		const FString What = FString::Printf(TEXT("%s %.0f m from (%.1f, %.1f, %.1f) left the castle behind after %.1f s (now at %.1f, %.1f, %.1f)"), SpawnRules::Spec(S.Kind).Name, S.Height, S.At.X, S.At.Y, S.At.Z, After, Now.X, Now.Y,
			Lake->ToMetres(C->GetActorLocation()).Z - BaseZ);
		AddInfo(What);
		TestTrue(What, After > 0.f);
		C->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNobodyHeldUpTest, "AndroidGame2.Enemy.NobodyHeldUp", LakeCastleTestsLocal::Flags)
bool FNobodyHeldUpTest::RunTest(const FString& Parameters)
{
	// From everywhere on the Lake map those on foot get going towards the player: nobody stays behind a stone, a trunk or a wall. (Found by
	// Level.FullGames: a brute stood in the corner between two big stones for good.) "-heldup=N": N rounds, every one with other places.
	LakeCastleTestsLocal::FLakeCastleTestWorld Test;
	UWorld* World = Test.World;
	World->GetWorldSettings()->NotifyBeginPlay();
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	const FLakeTerrain& T = Lake->GetTerrain();
	const FVector O = Lake->GetActorLocation();
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform(), SP);
	APlayerController* PC = World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	Player->SetInvincible(1.e6f);
	TGuardValue<bool> NoAutoFire(FGameSettings::Get().bAutoFire, false);
	const FVector2D Home = T.PlayerSpawnXY();
	int32 Rounds = 3;
	FParse::Value(FCommandLine::Get(), TEXT("heldup="), Rounds);
	FRandomStream Rng(5);
	TArray<FVector2D> Spots = { FVector2D(110.4f, 83.9f) };
	for (const FVector2D& S : T.BigStones())
	{
		Spots.Add(S + (S - Home).GetSafeNormal() * 2.5f); // right behind every big stone
	}
	struct FWalker { AEnemyCreature* C; FVector2D From; float Furthest; FString Name; };
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		TArray<FWalker> All;
		for (int32 i = 0; i < 36; ++i)
		{
			FVector2D P;
			for (int32 Try = 0; Try < 50; ++Try)
			{
				const float Theta = Rng.FRandRange(-UE_PI, UE_PI);
				P = Spots.Num() > 0 ? Spots.Pop() : T.PointAt(Theta, Rng.FRandRange(4.f, T.BoundaryDistance(Theta) - 4.f));
				if (T.IsWalkable(P.X, P.Y) && !T.IsInsideLakeCastle(P.X, P.Y, 5.f) && FVector2D::Distance(P, Home) > 45.f && !All.ContainsByPredicate([&](const FWalker& W) { return FVector2D::Distance(W.From, P) < 9.f; }))
				{
					break;
				}
			}
			const FVector2D At = FVector2D(O) + P * 100.f;
			const FTransform Where(FVector(At, Lake->GetGroundZ(At)));
			AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			const int32 Who = i % 4;
			C->SetKind(Who == 2 ? EEnemyKind::Giant : EEnemyKind::Spear, Who == 2 ? 4.f + 4.f * ((i / 4) % 3) / 2.f : 0.f);
			if (Who == 1)
			{
				C->SetVariant(EEnemyVariant::Brute);
			}
			FTransform Up = Where;
			Up.AddToTranslation(FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 20.f));
			C->FinishSpawning(Up);
			All.Add({ C, P, 0.f, Who == 2 ? TEXT("giant") : Who == 1 ? TEXT("brute") : TEXT("spear") });
		}
		for (int32 f = 0; f < 45 * 30; ++f)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 30.f);
			for (FWalker& W : All)
			{
				W.Furthest = FMath::Max(W.Furthest, float(FVector2D::Distance(FVector2D(Lake->ToMetres(W.C->GetActorLocation())), W.From)));
			}
		}
		for (const FWalker& W : All)
		{
			const FVector2D Now(Lake->ToMetres(W.C->GetActorLocation()));
			TestTrue(FString::Printf(TEXT("%s from (%.1f, %.1f): %.0f m in 45 s, now at (%.1f, %.1f)"), *W.Name, W.From.X, W.From.Y, W.Furthest, Now.X, Now.Y), W.Furthest > 28.f);
			W.C->Destroy();
		}
	}
	return true;
}

#endif
