#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/DamageEvents.h"
#include "Game/HutArcherRules.h"
#include "GameFramework/WorldSettings.h"
#include "World/ChickenHut.h"
#include "World/ChickenHutRules.h"
#include "World/ChickenHutWalk.h"
#include "World/Fireplace.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutRulesTest, "AndroidGame2.ChickenHut.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutRulesTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	// The legs reach the ground: toe bottoms at 0 (a little into it is fine).
	TestTrue(TEXT("Toes on the ground"), FMath::Abs(FootGroundZ()) < 0.05f);
	// Legs 2-3x as long as in the picture (~5.4 m there for this cabin): hip at 12 m.
	TestTrue(TEXT("Long legs"), HipHeight >= 10.8f && HipHeight <= 16.2f);
	// The stair: every step low enough for the player (MaxStepHeight 45 cm), the last level with the porch, not too
	// steep to walk (WalkableFloorAngle 50 deg).
	const float Rise = StepTopZ(0);
	TestTrue(TEXT("Steps the player can climb"), Rise < 0.4f);
	TestNearlyEqual(TEXT("Last step level with the porch"), StepTopZ(StairSteps - 1), FloorHeight, 0.001f);
	const float Tread = (StairFootX - StairTopX) / StairSteps;
	TestTrue(TEXT("Stair not too steep"), FMath::RadiansToDegrees(FMath::Atan2(Rise, Tread)) < 45.f);
	// Doorway wide enough for the player (capsule radius 34 cm).
	TestTrue(TEXT("Door wide enough"), DoorX1 - DoorX0 > 0.9f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutPlaceTest, "AndroidGame2.ChickenHut.Placement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutPlaceTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	const FLakeTerrain T;
	TestTrue(TEXT("Lake map has the hut"), T.HasHut());
	TestFalse(TEXT("Survival field has no hut"), FLakeTerrain::MakeArena(60.f).HasHut());
	TestFalse(TEXT("Castle has no hut"), FLakeTerrain::MakeCastle().HasHut());
	const FLakeTerrain::FFrame F = T.HutFrame();
	// Its front faces the lake.
	const FVector2D Front = F.ToWorld(0.f, 10.f);
	TestTrue(TEXT("Front towards the lake"), T.ShoreDistance(Front.X, Front.Y) < T.ShoreDistance(F.Origin.X, F.Origin.Y));
	// The whole cleared area (cabin, legs, stair) is on walkable dry land, clear of the boundary, and flat.
	const float Flat = T.Height(F.Origin.X, F.Origin.Y);
	bool bAllGood = true;
	for (float X = ClearX0; X <= ClearX1; X += 1.f)
	{
		for (float Y = ClearY0; Y <= ClearY1; Y += 1.f)
		{
			const FVector2D P = F.ToWorld(X, Y);
			const bool bOk = T.IsWalkable(P.X, P.Y) && T.ShoreDistance(P.X, P.Y) > 4.f && T.DistanceInsideBoundary(P.X, P.Y) > 3.f
				&& FMath::Abs(T.Height(P.X, P.Y) - Flat) < 0.01f && T.IsNearHut(P.X, P.Y, 0.01f);
			if (!bOk && bAllGood)
			{
				AddError(FString::Printf(TEXT("Hut ground not clear/flat at local (%.0f, %.0f): walkable %d, shore %.1f m, boundary %.1f m, height %.2f vs %.2f, near %d"),
					X, Y, T.IsWalkable(P.X, P.Y), T.ShoreDistance(P.X, P.Y), T.DistanceInsideBoundary(P.X, P.Y), T.Height(P.X, P.Y), Flat, T.IsNearHut(P.X, P.Y, 0.01f)));
			}
			bAllGood &= bOk;
		}
	}
	// Smooth edge: the flattening fades out (no cliff) and is gone past the margin.
	const FVector2D Edge = F.ToWorld(ClearX1 + FlattenMargin * 0.5f, 0.f);
	const FVector2D Outside = F.ToWorld(ClearX1 + FlattenMargin + 3.f, 0.f);
	TestTrue(TEXT("Gentle slope at the edge"), FMath::Abs(T.Height(Edge.X, Edge.Y) - Flat) < 1.5f);
	TestFalse(TEXT("Not near the hut far away"), T.IsNearHut(Outside.X, Outside.Y));
	// Nothing else stands there: big stones, the fires, the yard, the spawn.
	for (const FVector2D& S : T.BigStones())
	{
		TestFalse(TEXT("No big stone at the hut"), T.IsNearHut(S.X, S.Y, 3.f));
	}
	for (const FVector2D& Fire : T.FirePlaces())
	{
		TestFalse(TEXT("No fire at the hut"), T.IsNearHut(Fire.X, Fire.Y, 5.f));
	}
	const FVector2D Spawn = T.PlayerSpawnXY();
	TestTrue(TEXT("Far from the spawn"), FVector2D::Distance(Spawn, F.Origin) > 80.f);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutLegIKTest, "AndroidGame2.ChickenHut.LegIK",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutLegIKTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	using namespace ChickenHutWalk;
	// The modelled pose needs no turn at all.
	const FLegPose Rest = SolveLeg(HipToKnee() + KneeToAnkle());
	TestTrue(TEXT("Rest pose: hip unturned"), Rest.Hip.Equals(FQuat::Identity, 1e-3f));
	TestTrue(TEXT("Rest pose: knee unturned"), Rest.Knee.Equals(FQuat::Identity, 1e-3f));
	// Reachable targets ahead / behind / sideways / higher: the ankle lands on them, the knee bends backwards.
	const FVector Targets[] = { FVector(0.f, 2.f, -11.f), FVector(0.f, -2.f, -11.f), FVector(0.6f, 0.5f, -11.2f), FVector(-0.5f, 1.f, -9.5f), FVector(0.f, 0.f, -8.f) };
	for (const FVector& T : Targets)
	{
		const FLegPose P = SolveLeg(T);
		const FVector Got = AnkleOf(P);
		TestTrue(FString::Printf(TEXT("Ankle reaches %s (got %s)"), *T.ToString(), *Got.ToString()), P.bReached && Got.Equals(T, 0.002f));
		const FVector Knee = P.Hip.RotateVector(HipToKnee());
		// Behind the hip-ankle line (seen from the side): the knee points back (-Y).
		const FVector2D A(T.Y, T.Z), K(Knee.Y, Knee.Z);
		TestTrue(TEXT("Knee bends backwards"), A.X * K.Y - A.Y * K.X < 0.f);
	}
	TestFalse(TEXT("Too far is not reached"), SolveLeg(FVector(0.f, 0.f, -13.f)).bReached);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutWalkTest, "AndroidGame2.ChickenHut.Walk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutWalkTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	using namespace ChickenHutWalk;
	const FLakeTerrain T;
	const FLakeTerrain::FFrame F = T.HutFrame();
	FHutRoute Route = FHutRoute::Make(T);
	TestTrue(TEXT("Starts docked at its stair"), Route.IsDocked() && Route.GetPos().Equals(F.Origin, 0.01f));
	auto Ground = [&T](const FVector2D& P) { return T.Height(P.X, P.Y); };
	FHutGait Gait;
	Gait.Reset(Route.GetPos(), Route.GetYaw(), Ground);
	const float Dt = 1.f / 30.f;
	float MaxAway = 0.f, WorstReach = 0.f, MaxSlide = 0.f;
	bool bLeft = false, bBack = false, bInBand = true, bOneFoot = true, bDockedFirst = true;
	float DockedAt = -1.f;
	FVector Planted[2] = { Gait.Foot(0).Planted, Gait.Foot(1).Planted };
	bool WasPlanted[2] = { true, true };
	const float Reach = ThighLength() + ShinLength();
	for (int32 Tick = 0; Tick < 30 * 240 && !bBack; ++Tick)
	{
		Route.Advance(Dt);
		Gait.Update(Dt, Route.GetPos(), Route.GetYaw(), Ground);
		const FVector2D P = Route.GetPos();
		if (Route.GetTime() < FirstRestSeconds - 0.1f)
		{
			bDockedFirst &= Route.IsDocked() && P.Equals(F.Origin, 0.001f);
		}
		const float Away = FVector2D::Distance(P, F.Origin);
		MaxAway = FMath::Max(MaxAway, Away);
		bLeft |= Away > 30.f;
		if (bLeft && Route.IsDocked())
		{
			bBack = true;
			DockedAt = Route.GetTime();
		}
		bInBand &= T.IsNearHut(P.X, P.Y) && T.IsWalkable(P.X, P.Y) && T.ShoreDistance(P.X, P.Y) > 8.f;
		bOneFoot &= !(Gait.Foot(0).IsSwinging() && Gait.Foot(1).IsSwinging());
		for (int32 I = 0; I < 2; ++I)
		{
			const FHutGait::FFoot& Foot = Gait.Foot(I);
			const FVector2D HipXY = ToWorld(P, Route.GetYaw(), FVector2D(I == 0 ? -HipX : HipX, HipY));
			const FVector HipW(HipXY.X, HipXY.Y, Gait.BodyZ() + HipHeight);
			const FVector AnkleW = Foot.Pos + FVector(0.f, 0.f, AnkleHeight);
			WorstReach = FMath::Max(WorstReach, FVector::Distance(HipW, AnkleW) - Reach);
			if (!Foot.IsSwinging() && WasPlanted[I])
			{
				MaxSlide = FMath::Max(MaxSlide, float(FVector::Distance(Foot.Planted, Planted[I])));
			}
			WasPlanted[I] = !Foot.IsSwinging();
			Planted[I] = Foot.Planted;
		}
	}
	AddInfo(FString::Printf(TEXT("Walked %.1f m away, back docked after %.0f s; legs short by at most %.2f m; feet slid %.3f m"), MaxAway, DockedAt, WorstReach, MaxSlide));
	TestTrue(TEXT("Rests at the stair first"), bDockedFirst);
	TestTrue(TEXT("Walks off along the meadow"), bLeft);
	TestTrue(TEXT("Comes back and docks"), bBack);
	TestTrue(TEXT("Docks exactly at its stair"), Route.GetPos().Equals(F.Origin, 0.01f) && FMath::Abs(FMath::FindDeltaAngleDegrees(Route.GetYaw(), F.YawDegrees())) < 0.1f);
	TestTrue(TEXT("Stays on its cleared band of meadow"), bInBand);
	TestTrue(TEXT("One foot in the air at a time"), bOneFoot);
	TestTrue(TEXT("Legs always reach the feet"), WorstReach < 0.05f);
	TestTrue(TEXT("Planted feet don't slide"), MaxSlide < 0.001f);
	// Nothing in its way: no big stone or fire on the band.
	for (const FVector2D& S : T.BigStones())
	{
		TestFalse(TEXT("No big stone on the walk"), T.IsNearHut(S.X, S.Y, 3.f));
	}
	for (const FVector2D& Fire : T.FirePlaces())
	{
		TestFalse(TEXT("No fire on the walk"), T.IsNearHut(Fire.X, Fire.Y, 4.f));
	}
	return true;
}

namespace
{
	struct FHutTestWorld
	{
		UWorld* World = nullptr;
		FHutTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HutTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FHutTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutReplayTest, "AndroidGame2.ChickenHut.Replay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutReplayTest::RunTest(const FString& Parameters)
{
	// A gait Reset after walking a while replays exactly like a fresh one (AChickenHut::ShowAt restarts the walk for
	// screenshots / video frames; a leftover "next foot" made the feet swap every frame through the turn).
	using namespace ChickenHutWalk;
	const FLakeTerrain T;
	auto Ground = [&T](const FVector2D& P) { return T.Height(P.X, P.Y); };
	auto Run = [&](FHutGait& G, float Seconds, TArray<FVector>* Out)
	{
		FHutRoute R = FHutRoute::Make(T);
		G.Reset(R.GetPos(), R.GetYaw(), Ground);
		while (R.GetTime() < Seconds)
		{
			R.Advance(1.f / 30.f);
			G.Update(1.f / 30.f, R.GetPos(), R.GetYaw(), Ground);
			if (Out)
			{
				Out->Add(G.Foot(0).Pos);
				Out->Add(G.Foot(1).Pos);
			}
		}
	};
	FHutGait Fresh, Used;
	TArray<FVector> A, B;
	Run(Fresh, FirstRestSeconds + 12.f, &A);
	Run(Used, FirstRestSeconds + 3.3f, nullptr);
	Run(Used, FirstRestSeconds + 12.f, &B);
	bool bSame = A.Num() == B.Num();
	for (int32 I = 0; bSame && I < A.Num(); ++I)
	{
		bSame = A[I].Equals(B[I], 1e-4f);
	}
	TestTrue(TEXT("Reset gait replays the same steps"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutWalkableTest, "AndroidGame2.ChickenHut.Walkable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutWalkableTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	FHutTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	AChickenHut* Hut = nullptr;
	for (TActorIterator<AChickenHut> It(Test.World); It; ++It)
	{
		Hut = *It;
	}
	if (!TestNotNull(TEXT("The hut stands on the Lake map"), Hut) || !TestTrue(TEXT("Hut model imported (tools/build-hut.sh)"), Hut->HasModel()))
	{
		return false;
	}
	const FLakeTerrain::FFrame F = Lake->GetTerrain().HutFrame();
	const FVector Base = Hut->GetActorLocation();
	auto At = [&](float X, float Y, float Z)
	{
		const FVector2D P = F.ToWorld(X, Y) * 100.f + FVector2D(Lake->GetActorLocation());
		return FVector(P.X, P.Y, Base.Z + Z * 100.f);
	};
	// Let the physics scene pick up the new bodies, as a few game frames would.
	FHitResult Probe;
	for (int32 i = 0; i < 300; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
		if (Test.World->LineTraceSingleByChannel(Probe, At(-0.5f, 0.f, 40.f), At(-0.5f, 0.f, -2.f), ECC_Visibility) && Probe.GetActor() == Hut)
		{
			break;
		}
		FPlatformProcess::Sleep(0.01f);
	}
	TestTrue(TEXT("The hut collides"), Probe.GetActor() == Hut);
	// What the character movement does: sweep the player's capsule down and see where it stands.
	auto StandZ = [&](float X, float Y, float FromZ, float& OutZ)
	{
		FHitResult Hit;
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(34.f, 90.f);
		const bool bHit = Test.World->SweepSingleByChannel(Hit, At(X, Y, FromZ), At(X, Y, -2.f), FQuat::Identity, ECC_Pawn, Capsule);
		OutZ = bHit ? float((Hit.Location.Z - 90.f - Base.Z) / 100.f) : -99.f;
		return bHit && Hit.bBlockingHit && Hit.ImpactNormal.Z > FMath::Cos(FMath::DegreesToRadians(50.f));
	};
	float Z = 0.f;
	// Inside: a capsule dropped from under the roof stands on the floor (walls and roof around it).
	TestTrue(TEXT("Floor inside"), StandZ(-0.5f, 0.f, FloorHeight + 2.f, Z) && FMath::Abs(Z - FloorHeight) < 0.1f);
	AddInfo(FString::Printf(TEXT("Inside floor at %.2f m"), Z));
	// The porch in front of the door and the doorway itself.
	TestTrue(TEXT("Porch"), StandZ((DoorX0 + DoorX1) * 0.5f, 3.6f, FloorHeight + 2.f, Z) && FMath::Abs(Z - FloorHeight) < 0.1f);
	// Steps to the hut were removed: no stair mesh and nothing blocking mid-air where the steps used to be.
	const float Tread = (StairFootX - StairTopX) / StairSteps;
	const float MidY = (StairY0 + StairY1) * 0.5f;
	{
		const float MidStepX = StairFootX - 28.5f * Tread;
		const bool bOnStep = StandZ(MidStepX, MidY, StepTopZ(28) + 2.5f, Z);
		TestFalse(TEXT("No stair steps blocking mid-air"), bOnStep && FMath::Abs(Z - StepTopZ(28)) < 0.5f);
	}
	// The doorway is open: a capsule fits through at head height (a sweep from the porch into the room hits nothing).
	{
		FHitResult Hit;
		const FVector From = At((DoorX0 + DoorX1) * 0.5f, 3.4f, FloorHeight + 0.95f);
		const FVector To = At((DoorX0 + DoorX1) * 0.5f, 1.2f, FloorHeight + 0.95f);
		const bool bBlocked = Test.World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f));
		TestFalse(FString::Printf(TEXT("Doorway open (hit %s)"), *GetNameSafe(Hit.GetComponent())), bBlocked);
	}
	// And the walls block: a capsule walking out through the back wall stops.
	{
		FHitResult Hit;
		const bool bBlocked = Test.World->SweepSingleByChannel(Hit, At(0.f, 0.f, FloorHeight + 1.f), At(0.f, -5.f, FloorHeight + 1.f), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(34.f, 88.f));
		TestTrue(TEXT("Back wall blocks"), bBlocked);
	}
	// Walking: the cabin walks off normally without any stair.
	Hut->FastForwardTo(ChickenHutWalk::FirstRestSeconds + 30.f);
	AddInfo(FString::Printf(TEXT("After walking: hut %.1f m from where it stood"),
		FVector::Dist2D(Hut->GetActorLocation(), Base) / 100.f));
	TestTrue(TEXT("The hut walked off"), FVector::Dist2D(Hut->GetActorLocation(), Base) > 1000.f);
	// Day 1 has no hut; every other day does, back at its dock and walking.
	TestFalse(TEXT("No hut on day 1"), ALakeWorld::IsChickenHutOnDay(1));
	for (int32 Day = 2; Day <= 12; ++Day)
	{
		TestTrue(FString::Printf(TEXT("Hut on day %d"), Day), ALakeWorld::IsChickenHutOnDay(Day));
	}
	auto HitsHut = [&]()
	{
		// Through the roof at the dock.
		for (int32 i = 0; i < 5; ++i)
		{
			Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
		}
		FHitResult Hit;
		return Test.World->LineTraceSingleByChannel(Hit, At(-0.5f, 0.f, 40.f), At(-0.5f, 0.f, -2.f), ECC_Visibility) && Hit.GetActor() == Hut;
	};
	Hut->StopWalkingForever(); // as after the day-12 victory
	Lake->SetChickenHutPresent(true);
	TestFalse(TEXT("Already there: left as it is"), Hut->IsWalking());
	Lake->SetChickenHutPresent(false);
	TestTrue(TEXT("Hut gone: hidden"), Hut->IsHidden());
	TestFalse(TEXT("Hut gone: stands still"), Hut->IsActorTickEnabled());
	TestFalse(TEXT("Hut gone: no collision"), HitsHut());
	Lake->SetChickenHutPresent(true);
	TestFalse(TEXT("Hut back: visible"), Hut->IsHidden());
	TestTrue(TEXT("Hut back: at its dock"), FVector::Dist2D(Hut->GetActorLocation(), Base) < 10.f);
	TestTrue(TEXT("Hut back: walks again"), Hut->IsWalking() && Hut->IsActorTickEnabled());
	TestTrue(TEXT("Hut back: collides"), HitsHut());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHutArcherSquadTest, "AndroidGame2.ChickenHut.ArcherSquad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHutArcherSquadTest::RunTest(const FString& Parameters)
{
	using namespace HutArcherRules;
	FSquad S;
	TestTrue(TEXT("Other days: nobody"), S.IsBeaten() && CountOnDay(1) == 0 && CountOnDay(12) == 0);
	for (int32 Day = 2; Day <= 11; ++Day)
	{
		TestEqual(FString::Printf(TEXT("18 on day %d"), Day), CountOnDay(Day), 18);
	}
	S.Start(CountOnDay(2));
	FSquad::FOrder O;
	auto Settle = [&](int32& New, int32& Out)
	{
		New = Out = 0;
		for (int32 i = 0; i < 200; ++i)
		{
			if (S.Tick(0.05f, O))
			{
				(O.bNew ? New : Out) += 1;
				if (O.bNew && S.Came > NumSpots)
				{
					TestFalse(TEXT("later ones appear inside"), IsOutside(O.Spot));
				}
			}
		}
	};
	int32 New = 0, Out = 0;
	Settle(New, Out);
	TestTrue(TEXT("four at first, each in his place"), New == 4 && Out == 0 && S.Alive() == 4 && S.Left() == 18);
	for (int32 Dead = 1; Dead <= 18; ++Dead)
	{
		// One of those outside falls.
		const int32 Victim = S.At[0] != INDEX_NONE ? S.At[0] : S.At[1];
		TestTrue(TEXT("somebody outside"), Victim != INDEX_NONE);
		S.OnGone(Victim);
		Settle(New, Out);
		TestEqual(FString::Printf(TEXT("%d dead: a new one while there are any"), Dead), New, Dead <= 14 ? 1 : 0);
		TestEqual(FString::Printf(TEXT("%d dead: replaced from inside"), Dead), Out, Dead <= 16 ? 1 : 0);
		TestEqual(FString::Printf(TEXT("%d dead: left"), Dead), S.Left(), 18 - Dead);
		TestEqual(FString::Printf(TEXT("%d dead: alive"), Dead), S.Alive(), FMath::Min(4, 18 - Dead));
		TestEqual(FString::Printf(TEXT("%d dead: beaten"), Dead), S.IsBeaten(), Dead == 18);
	}
	TestEqual(TEXT("18 came in all"), S.Came, 18);
	// All four at once (a rocket): the next ones come and go out.
	S.Start(18);
	Settle(New, Out);
	for (int32 i = 0; i < 4; ++i)
	{
		S.OnGone(i);
	}
	Settle(New, Out);
	TestTrue(TEXT("a whole new four"), New == 4 && Out == 2 && S.Alive() == 4 && S.At[0] != INDEX_NONE && S.At[1] != INDEX_NONE);
	// Every place and the way out are free of walls and furniture.
	auto IsFree = [&](const FVector2D& P)
	{
		for (const ChickenHutRules::FHutBox& B : ChickenHutRules::CollisionBoxes())
		{
			const float Z = ChickenHutRules::FloorHeight + 0.5f;
			if (!B.bStair && FMath::Abs(B.PitchDeg) < 0.01f && FMath::Abs(Z - B.Centre.Z) < B.Half.Z
				&& FMath::Abs(P.X - B.Centre.X) < B.Half.X + 0.3f && FMath::Abs(P.Y - B.Centre.Y) < B.Half.Y + 0.3f)
			{
				return false;
			}
		}
		return true;
	};
	for (int32 From = NumOutside; From < NumSpots; ++From)
	{
		for (int32 To = 0; To < NumOutside; ++To)
		{
			FVector2D P = Spot(From);
			for (const FVector2D& Next : WayOut(To))
			{
				for (float T = 0.f; T <= 1.f; T += 0.05f)
				{
					const FVector2D Q = FMath::Lerp(P, Next, T);
					if (!IsFree(Q))
					{
						AddError(FString::Printf(TEXT("Way %d -> %d blocked at (%.2f, %.2f)"), From, To, Q.X, Q.Y));
					}
				}
				P = Next;
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHutArcherWorldTest, "AndroidGame2.ChickenHut.Archers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHutArcherWorldTest::RunTest(const FString& Parameters)
{
	using namespace HutArcherRules;
	FHutTestWorld Test;
	Test.World->GetWorldSettings()->NotifyBeginPlay(); // creatures tick only once play has begun
	Test.World->SpawnActor<ALakeWorld>();
	AChickenHut* Hut = nullptr;
	for (TActorIterator<AChickenHut> It(Test.World); It; ++It)
	{
		Hut = *It;
	}
	if (!TestNotNull(TEXT("Hut"), Hut))
	{
		return false;
	}
	const FTransform Start(Hut->GetActorLocation() + FVector(0, 0, 1400.f));
	AEnemyCreature* Archer = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), Start, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!TestNotNull(TEXT("Archer"), Archer))
	{
		return false;
	}
	Archer->SetKind(EEnemyKind::Archer);
	Archer->FinishSpawning(Start);
	Archer->StationInHut(Hut, Spot(2));
	auto Local = [&]()
	{
		const FVector Feet = Archer->GetActorLocation() - FVector(0, 0, Archer->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		return Hut->GetActorTransform().InverseTransformPosition(Feet) / 100.f;
	};
	auto StandsAt = [&](int32 I) { return FVector::Dist(Local(), FVector(Spot(I), ChickenHutRules::FloorHeight)) < 0.05f; };
	TestTrue(TEXT("Waits inside"), StandsAt(2) && Archer->IsStationedInHut() && !Archer->CanBeSwapped());
	Archer->WalkInHut(WayOut(0));
	for (int32 i = 0; i < 30 * 6; ++i)
	{
		++GFrameCounter; // (actors tick once per engine frame)
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	TestTrue(FString::Printf(TEXT("Went out to the porch (at %s)"), *Local().ToString()), StandsAt(0) && !Archer->IsWalkingInHut());
	// The hut walks off with him.
	const FVector Before = Archer->GetActorLocation();
	Hut->FastForwardTo(ChickenHutWalk::FirstRestSeconds + 30.f);
	for (int32 i = 0; i < 5; ++i)
	{
		++GFrameCounter; // (actors tick once per engine frame)
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	TestTrue(TEXT("Carried along by the hut"), StandsAt(0) && FVector::Dist2D(Before, Archer->GetActorLocation()) > 1000.f);
	Archer->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
	for (int32 i = 0; i < 5; ++i)
	{
		++GFrameCounter; // (actors tick once per engine frame)
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	TestTrue(TEXT("Dies and lies on the porch"), Archer->IsDead() && StandsAt(0));
	return true;
}

#endif
