#include "Misc/AutomationTest.h"
#include "Animation/AnimSequence.h"
#include "Misc/ConfigCacheIni.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Enemy/EnemyBrains.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SnakeEnemy.h"
#include "Game/SpawnRules.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"

namespace EnemyTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Runs a brain for Seconds in small steps with a fixed sense; counts how often Pred(output) was true. */
	template <typename TBrain, typename TPred>
	int32 Run(TBrain& Brain, const FEnemySense& In, float Seconds, TPred Pred)
	{
		int32 N = 0;
		for (float T = 0.f; T < Seconds; T += 0.01f)
		{
			N += Pred(Brain.Update(0.01f, In)) ? 1 : 0;
		}
		return N;
	}

	FEnemySense Sense(float Dist, bool bSight = true, float Horizontal = -1.f)
	{
		FEnemySense S;
		S.DistanceToPlayer = Dist;
		S.HorizontalDistance = Horizontal < 0.f ? Dist : Horizontal;
		S.bLineOfSight = bSight;
		return S;
	}

	struct FEnemyTestWorld
	{
		UWorld* World = nullptr;
		FEnemyTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("EnemyTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FEnemyTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyKindsSpawnTest, "AndroidGame2.Enemy.KindsSpawning", EnemyTestsLocal::Flags)
bool FEnemyKindsSpawnTest::RunTest(const FString& Parameters)
{
	using namespace SpawnRules;
	auto Check = [&](EEnemyKind K, int32 Initial, int32 Max, float Interval)
	{
		const FKindSpec& S = Spec(K);
		TestEqual(FString::Printf(TEXT("%s: %d at first"), S.Name, Initial), S.Initial, Initial);
		TestEqual(FString::Printf(TEXT("%s: at most %d"), S.Name, Max), S.MaxAlive, Max);
		TestEqual(FString::Printf(TEXT("%s: one every %.0f s"), S.Name, Interval), S.Interval, Interval);
	};
	Check(EEnemyKind::Spear, 3, 8, 7.f);
	Check(EEnemyKind::Archer, 3, 3, 30.f);
	Check(EEnemyKind::Snake, 1, 2, 60.f);
	Check(EEnemyKind::Giant, 1, 1, 300.f);
	Check(EEnemyKind::Flyer, 3, 10, 30.f);

	// The clock: waits a full interval, holds at the cap, and a replacement comes one interval after a kill.
	FClock Clock;
	TestFalse(TEXT("Not before 30 s"), Clock.Tick(EEnemyKind::Flyer, 0, 1, 29.9f));
	TestTrue(TEXT("At 30 s"), Clock.Tick(EEnemyKind::Flyer, 0, 1, 0.2f));
	TestFalse(TEXT("Restarts after a spawn"), Clock.Tick(EEnemyKind::Flyer, 0, 2, 1.f));
	FClock Giant;
	TestFalse(TEXT("Day 5: 7 giants alive, no 8th even after an hour"), Giant.Tick(EEnemyKind::Giant, 5, 7, 3600.f));
	TestFalse(TEXT("Giant killed: none straight away"), Giant.Tick(EEnemyKind::Giant, 5, 0, 1.f));
	TestTrue(TEXT("Day 5 giants: next one 30 s later"), Giant.Tick(EEnemyKind::Giant, 5, 0, 29.f));

	// Random sizes.
	FRandomStream Rng(7);
	float MinS = 100.f, MaxS = 0.f, MinG = 100.f, MaxG = 0.f;
	for (int32 i = 0; i < 500; ++i)
	{
		const float L = RandomSnakeLength(Rng);
		MinS = FMath::Min(MinS, L);
		MaxS = FMath::Max(MaxS, L);
		const float H = RandomGiantHeight(Rng);
		MinG = FMath::Min(MinG, H);
		MaxG = FMath::Max(MaxG, H);
	}
	TestTrue(FString::Printf(TEXT("Snakes 4-9 m long (%.2f..%.2f)"), MinS, MaxS), MinS >= 4.f && MaxS <= 9.f && MinS < 4.3f && MaxS > 8.7f);
	TestTrue(FString::Printf(TEXT("Giants 4-8 m tall (%.2f..%.2f)"), MinG, MaxG), MinG >= 4.f && MaxG <= 8.f && MinG < 4.3f && MaxG > 7.7f);
	TestEqual(TEXT("4 m giant: 20x a spear creature's health"), GiantHealth(4.f), 20.f * AEnemyCreature::MaxHealthFor(EEnemyKind::Spear));
	TestEqual(TEXT("8 m giant: 55x"), GiantHealth(8.f), 55.f * AEnemyCreature::MaxHealthFor(EEnemyKind::Spear));
	TestTrue(TEXT("Health grows with height"), GiantHealth(6.f) > GiantHealth(5.f));
	TestEqual(TEXT("Flyers fly 4-22 m up"), FVector2D(FlyMinHeight, FlyMaxHeight), FVector2D(4.f, 22.f));
	{
		FRandomStream FlyRng(5);
		float Lo = 1e9f, Hi = -1e9f;
		for (int32 i = 0; i < 3000; ++i)
		{
			const float H = RandomFlyHeight(FlyRng);
			Lo = FMath::Min(Lo, H);
			Hi = FMath::Max(Hi, H);
		}
		TestTrue(TEXT("Flying heights spread over 4-22 m"), Lo >= 4.f && Lo < 5.f && Hi <= 22.f && Hi > 21.f);
		// Flyers come in threes (3 at the start, 3 more every 30 s while under 10).
		TestEqual(TEXT("3 flyers at the start"), Spec(EEnemyKind::Flyer).Initial, 3);
		TestEqual(TEXT("3 flyers at a time"), GroupToSpawn(EEnemyKind::Flyer, 0, 0), 3);
		TestEqual(TEXT("...but never past 10"), GroupToSpawn(EEnemyKind::Flyer, 0, 8), 2);
		TestEqual(TEXT("None at the cap"), GroupToSpawn(EEnemyKind::Flyer, 0, 10), 0);
		TestEqual(TEXT("Spear creatures still one at a time"), GroupToSpawn(EEnemyKind::Spear, 0, 0), 1);
		// Highest and lowest of a group climb back up, the middle one keeps attacking.
		const TArray<bool> Roles = FlyersClimbBack({ 12.f, 20.f, 5.f });
		TestTrue(TEXT("Middle flyer keeps attacking, highest and lowest climb"), Roles[1] && Roles[2] && !Roles[0]);
		const TArray<bool> Two = FlyersClimbBack({ 9.f, 15.f });
		TestTrue(TEXT("Group of two: both climb"), Two[0] && Two[1]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArcherBrainTest, "AndroidGame2.Enemy.ArcherBehaviour", EnemyTestsLocal::Flags)
bool FArcherBrainTest::RunTest(const FString& Parameters)
{
	using namespace EnemyTestsLocal;
	FArcherBrain B;
	TestTrue(TEXT("Out of sight: runs up"), B.Update(0.1f, Sense(3000.f, false)).bMove);
	// In sight and range: stands still and shoots every draw + nock.
	int32 Shots = 0;
	bool bStood = true;
	for (float T = 0.f; T < 8.f; T += 0.01f)
	{
		const FArcherBrain::FOutput Out = B.Update(0.01f, Sense(2000.f));
		Shots += Out.bLoose ? 1 : 0;
		bStood &= !Out.bMove || B.State == FArcherBrain::EState::Approach;
	}
	const int32 Expected = FMath::FloorToInt(8.f / (B.DrawTime + B.NockTime));
	TestTrue(FString::Printf(TEXT("Shoots an arrow every %.1f s (%d in 8 s)"), B.DrawTime + B.NockTime, Shots), FMath::Abs(Shots - Expected) <= 1);
	TestTrue(TEXT("Stands while shooting"), bStood);
	// Up close: hits with the bow instead.
	FArcherBrain C;
	const int32 Bashes = Run(C, Sense(120.f), 3.f, [](const FArcherBrain::FOutput& O) { return O.bBashHit; });
	const int32 Arrows = Run(C, Sense(120.f), 3.f, [](const FArcherBrain::FOutput& O) { return O.bLoose; });
	TestTrue(TEXT("Bashes in melee"), Bashes >= 3);
	TestEqual(TEXT("No arrows point blank"), Arrows, 0);
	FEnemySense Dead = Sense(500.f);
	Dead.bPlayerAlive = false;
	C.Update(0.1f, Dead);
	TestEqual(TEXT("Stops when the player is dead"), C.State, FArcherBrain::EState::Idle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFootPlacementTest, "AndroidGame2.Enemy.FootPlacement", EnemyTestsLocal::Flags)
bool FFootPlacementTest::RunTest(const FString& Parameters)
{
	// Flat ground: nothing changes.
	const FFootPlacement Flat = FFootPlacement::Solve(0.f, 0.f, 0.f, 200.f);
	TestTrue(TEXT("Flat: no drop, no lift"), Flat.Drop == 0.f && Flat.Lift[0] == 0.f && Flat.Lift[1] == 0.f);
	// Right foot over a 90 cm stone, the capsule not lifted: the right foot goes up onto it.
	const FFootPlacement Step = FFootPlacement::Solve(0.f, 90.f, 0.f, 200.f);
	TestTrue(TEXT("Foot on the stone is lifted onto it"), Step.Drop == 0.f && Step.Lift[0] == 0.f && FMath::IsNearlyEqual(Step.Lift[1], 90.f));
	// The capsule rode up 60 cm onto the stone, both feet beside it: the body comes back down to the ground.
	const FFootPlacement Ride = FFootPlacement::Solve(0.f, 0.f, 60.f, 200.f);
	TestTrue(TEXT("Body lowered to the ground beside the stone"), FMath::IsNearlyEqual(Ride.Drop, -60.f) && Ride.Lift[0] == 0.f && Ride.Lift[1] == 0.f);
	// Capsule up 60 cm, right foot on the 90 cm stone.
	const FFootPlacement Both = FFootPlacement::Solve(0.f, 90.f, 60.f, 200.f);
	TestTrue(TEXT("Lower foot on the ground, the other on the stone"), FMath::IsNearlyEqual(Both.Drop, -60.f) && FMath::IsNearlyEqual(Both.Lift[1], 90.f));
	// Knee bend: thigh + shin of 100 cm each, foot under the hip 2*100*cos(a) below it.
	const float A = FFootPlacement::KneeBendDegrees(50.f, 100.f);
	TestNearlyEqual(TEXT("Knee bend lifts the foot by the asked height"), 200.f * (1.f - FMath::Cos(FMath::DegreesToRadians(A))), 50.f, 0.5f);
	TestEqual(TEXT("No lift, no bend"), FFootPlacement::KneeBendDegrees(0.f, 100.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActionClipTest, "AndroidGame2.Enemy.ActionClips", EnemyTestsLocal::Flags)
bool FActionClipTest::RunTest(const FString& Parameters)
{
	using EG = FGiantBrain::EState;
	using EA = FArcherBrain::EState;
	// The user's clips are imported (tools/build-models.sh from SourceArt/Meshy/<Name>/<Name>_anims.fbx).
	const UAnimSequence* Attack = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Models/Titan/A_Titan_Attack.A_Titan_Attack"));
	const UAnimSequence* Shoot = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Models/Grimwing/A_Grimwing_Shoot.A_Grimwing_Shoot"));
	TestNotNull(TEXT("Giant attack clip imported"), Attack);
	TestNotNull(TEXT("Archer shot clip imported"), Shoot);
	const float GiantLen = Attack ? Attack->GetPlayLength() : 2.8f;
	const float ShootLen = Shoot ? Shoot->GetPlayLength() : 1.f;
	TestTrue(FString::Printf(TEXT("Attack clip is the 2.8 s smash (%.2f s)"), GiantLen), GiantLen > FActionClip::GiantLandS + 1.f);

	// Giant: the clip's club lands exactly when the smash hits (end of the Smash state), runs once per attack.
	TestEqual(TEXT("Approach: coded pose only"), FActionClip::Giant(EG::Approach, 0.5f, GiantLen).Weight, 0.f);
	TestEqual(TEXT("Windup starts at the clip's start, faded out"), FActionClip::Giant(EG::Windup, 0.f, GiantLen).Weight, 0.f);
	TestNearlyEqual(TEXT("Windup ends with the club up"), FActionClip::Giant(EG::Windup, 1.f, GiantLen).Time, FActionClip::GiantRaisedS);
	TestNearlyEqual(TEXT("Smash starts where the windup ended"), FActionClip::Giant(EG::Smash, 0.f, GiantLen).Time, FActionClip::GiantRaisedS);
	TestNearlyEqual(TEXT("Club lands as the hit is dealt"), FActionClip::Giant(EG::Smash, 1.f, GiantLen).Time, FActionClip::GiantLandS);
	TestEqual(TEXT("Full clip during the smash"), FActionClip::Giant(EG::Smash, 0.5f, GiantLen).Weight, 1.f);
	TestNearlyEqual(TEXT("Recovery plays to the clip's end"), FActionClip::Giant(EG::Recover, 1.f, GiantLen).Time, GiantLen);
	TestEqual(TEXT("Faded out at the end of the recovery"), FActionClip::Giant(EG::Recover, 1.f, GiantLen).Weight, 0.f);
	float Last = -1.f;
	bool bForward = true;
	for (const EG S : { EG::Windup, EG::Smash, EG::Recover })
	{
		for (int32 i = 0; i <= 10; ++i)
		{
			const float T = FActionClip::Giant(S, i / 10.f, GiantLen).Time;
			bForward &= T >= Last - KINDA_SMALL_NUMBER;
			Last = T;
		}
	}
	TestTrue(TEXT("The clip only ever plays forward"), bForward);
	// Club: back over the shoulder with the arm raised, swung out in front onto the ground as it lands.
	TestTrue(TEXT("Arm up in the windup: club tilted back"), FActionClip::GiantClubPitch(85.f, 0.8f) > 60.f);
	TestNearlyEqual(TEXT("Landing: club head on the ground in front, whatever the arms do"), FActionClip::GiantClubPitch(-80.f, FActionClip::GiantLandS + 0.05f), FActionClip::GiantLandPitch, 1.f);
	TestNearlyEqual(TEXT("Clip start: carried forward like the coded pose"), FActionClip::GiantClubPitch(-55.f, 0.f), -40.f, 1.f);

	// Archer: the whole clip in the draw (looses at full draw), held, then faded out while nocking.
	TestEqual(TEXT("Archer approach: coded pose"), FActionClip::Archer(EA::Approach, 0.5f, ShootLen).Weight, 0.f);
	TestNearlyEqual(TEXT("Full draw when the arrow flies"), FActionClip::Archer(EA::Draw, 1.f, ShootLen).Time, ShootLen);
	TestEqual(TEXT("Side-on at full draw"), FActionClip::Archer(EA::Draw, 1.f, ShootLen).TurnDeg, FActionClip::ArcherTurnDeg);
	TestEqual(TEXT("Nock starts from the drawn pose"), FActionClip::Archer(EA::Nock, 0.f, ShootLen).Weight, 1.f);
	const FActionClip Back = FActionClip::Archer(EA::Nock, 1.f, ShootLen);
	TestTrue(TEXT("Back to the coded pose, facing forward, after the nock"), Back.Weight == 0.f && Back.TurnDeg == 0.f);

	// Death fall (spear creature + archer): once, from the moment of death, then lying still on the last frame.
	const UAnimSequence* Death = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Models/Grimwing/A_Grimwing_Death.A_Grimwing_Death"));
	TestNotNull(TEXT("Death fall clip imported"), Death);
	const float DeathLen = Death ? Death->GetPlayLength() : 4.4f;
	TestEqual(TEXT("Death starts from the pose it died in"), FActionClip::Death(0.f, DeathLen).Weight, 0.f);
	TestEqual(TEXT("Death fall fully playing"), FActionClip::Death(0.5f, DeathLen).Weight, 1.f);
	TestNearlyEqual(TEXT("Lies still at the end"), FActionClip::Death(DeathLen + 3.f, DeathLen).Time, DeathLen);
	TestTrue(TEXT("Fall ends before the body is removed (8 s)"), DeathLen < 8.f);
	// The spear creature (Swampling) has two falls: backwards and onto its face.
	for (const TCHAR* Clip : { TEXT("A_Swampling_Death"), TEXT("A_Swampling_DeathForward") })
	{
		const UAnimSequence* Fall = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Models/Swampling/%s.%s"), Clip, Clip));
		if (TestNotNull(FString::Printf(TEXT("%s imported"), Clip), Fall))
		{
			TestTrue(FString::Printf(TEXT("%s ends before the body is removed"), Clip), Fall->GetPlayLength() < 8.f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGiantBrainTest, "AndroidGame2.Enemy.GiantBehaviour", EnemyTestsLocal::Flags)
bool FGiantBrainTest::RunTest(const FString& Parameters)
{
	using namespace EnemyTestsLocal;
	FGiantBrain B;
	TestTrue(TEXT("Far: walks up"), B.Update(0.1f, Sense(3000.f)).bMove);
	const int32 Smashes = Run(B, Sense(300.f), 5.f, [](const FGiantBrain::FOutput& O) { return O.bSmashHit; });
	const float Cycle = B.WindupTime + B.SmashTime + B.RecoverTime;
	TestTrue(FString::Printf(TEXT("Smashes every %.2f s (%d in 5 s)"), Cycle, Smashes), FMath::Abs(Smashes - FMath::FloorToInt(5.f / Cycle)) <= 1);
	FGiantBrain Miss;
	Miss.Update(0.01f, Sense(300.f));
	TestEqual(TEXT("Raises the club when in reach"), Miss.State, FGiantBrain::EState::Windup);
	const int32 Hits = Run(Miss, Sense(Miss.Reach + 200.f), 1.2f, [](const FGiantBrain::FOutput& O) { return O.bSmashHit; });
	TestEqual(TEXT("Stepping out of reach dodges the smash"), Hits, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlyerBrainTest, "AndroidGame2.Enemy.FlyerBehaviour", EnemyTestsLocal::Flags)
bool FFlyerBrainTest::RunTest(const FString& Parameters)
{
	using namespace EnemyTestsLocal;
	FFlyerBrain B;
	const FFlyerBrain::FOutput Far = B.Update(0.1f, Sense(3000.f));
	TestTrue(TEXT("Far: flies towards the player"), Far.bMove && !Far.bDive);
	TestEqual(TEXT("Keeps 5 m up"), Far.HeightCm, 500.f);
	// Overhead (5 m up, 3 m across): swoops.
	B.Update(0.1f, Sense(580.f, true, 300.f));
	TestEqual(TEXT("Dives when close"), B.State, FFlyerBrain::EState::Dive);
	const FFlyerBrain::FOutput Close = B.Update(0.01f, Sense(150.f, true, 100.f));
	TestTrue(TEXT("Claws connect at the bottom of the dive"), Close.bSlashHit);
	Run(B, Sense(400.f, true, 300.f), B.SlashTime + 0.05f, [](const FFlyerBrain::FOutput&) { return false; });
	TestEqual(TEXT("Climbs back up after the slash"), B.State, FFlyerBrain::EState::Climb);
	const int32 Slashes = Run(B, Sense(150.f, true, 100.f), 0.5f, [](const FFlyerBrain::FOutput& O) { return O.bSlashHit; });
	TestEqual(TEXT("No slashing while climbing"), Slashes, 0);
	// A dive that never reaches the player gives up.
	FFlyerBrain M;
	M.Update(0.01f, Sense(600.f, true, 400.f));
	Run(M, Sense(600.f, true, 400.f), M.MaxDiveTime + 0.05f, [](const FFlyerBrain::FOutput&) { return false; });
	TestEqual(TEXT("Missed dive: climbs"), M.State, FFlyerBrain::EState::Climb);
	FFlyerBrain H;
	H.Update(0.01f, Sense(600.f, true, 400.f));
	H.OnHurt();
	TestEqual(TEXT("Shot during the dive: pulls up"), H.State, FFlyerBrain::EState::Climb);
	// Non-climbers (2 in 3) stay down after a slash and go straight into the next attack.
	FFlyerBrain Low;
	Low.bClimbsBack = false;
	Low.Update(0.1f, Sense(580.f, true, 300.f));
	Low.Update(0.01f, Sense(150.f, true, 100.f));
	TestEqual(TEXT("Non-climber slashes"), Low.State, FFlyerBrain::EState::Slash);
	Run(Low, Sense(400.f, true, 300.f), Low.SlashTime + 0.05f, [](const FFlyerBrain::FOutput&) { return false; });
	TestEqual(TEXT("Non-climber keeps attacking (no climb)"), Low.State, FFlyerBrain::EState::Dive);
	Low.OnHurt();
	TestEqual(TEXT("Non-climber shot mid-dive keeps diving"), Low.State, FFlyerBrain::EState::Dive);
	Run(Low, Sense(400.f, true, 300.f), Low.MaxDiveTime + 0.05f, [](const FFlyerBrain::FOutput&) { return false; });
	TestEqual(TEXT("Non-climber stays down while the player is near"), Low.State, FFlyerBrain::EState::Dive);
	Low.Update(0.01f, Sense(2500.f, true, 2400.f));
	TestEqual(TEXT("Non-climber climbs once the player gets away"), Low.State, FFlyerBrain::EState::Climb);
	// A high flyer starts its swoop further out and dives for longer.
	FFlyerBrain High;
	High.SetHeight(2200.f);
	TestTrue(TEXT("22 m flyer: longer, earlier dive"), High.DiveStartRange > Low.DiveStartRange && High.MaxDiveTime > Low.MaxDiveTime);
	TestTrue(TEXT("22 m flyer can reach the ground in one dive"), High.MaxDiveTime * FFlyerBrain::DiveSpeed > 2200.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeBrainTest, "AndroidGame2.Enemy.SnakeBehaviour", EnemyTestsLocal::Flags)
bool FSnakeBrainTest::RunTest(const FString& Parameters)
{
	using namespace EnemyTestsLocal;
	FSnakeBrain Short, Long;
	Short.LengthCm = 400.f;
	Long.LengthCm = 900.f;
	TestTrue(TEXT("Longer snake reaches further"), Long.LungeRange() > Short.LungeRange());
	TestTrue(TEXT("Longer snake bites harder"), Long.BiteDamage() > Short.BiteDamage());
	TestNearlyEqual(TEXT("4 m snake bites for 25"), Short.BiteDamage(), 25.f, 0.01f);
	TestNearlyEqual(TEXT("9 m snake bites for 40"), Long.BiteDamage(), 40.f, 0.01f);
	TestTrue(TEXT("Far: slithers up"), Short.Update(0.1f, Sense(3000.f)).bMove);
	const int32 Bites = Run(Short, Sense(200.f), 3.f, [](const FSnakeBrain::FOutput& O) { return O.bBiteHit; });
	TestTrue(FString::Printf(TEXT("Bites repeatedly up close (%d in 3 s)"), Bites), Bites >= 2);
	TestTrue(TEXT("Snake thickness grows with length"), ASnakeEnemy::RadiusForLength(900.f) > ASnakeEnemy::RadiusForLength(400.f) * 1.5f);

	// A snake outside on the ground must never bite a player up on the house's 2nd storey (3.1 m+ up),
	// even if horizontally close and within 3D lunge range, nor through a solid wall without line of sight.
	{
		FEnemySense SecondStorey = Sense(360.f, true, 120.f);
		SecondStorey.VerticalDistance = 340.f;
		const int32 HighBites = Run(Long, SecondStorey, 3.f, [](const FSnakeBrain::FOutput& O) { return O.bBiteHit; });
		TestEqual(TEXT("9 m snake outside cannot bite player on 2nd storey"), HighBites, 0);

		FSnakeBrain Anaconda;
		Anaconda.LengthCm = ASnakeEnemy::AnacondaMetres * 100.f;
		const int32 AnaHighBites = Run(Anaconda, SecondStorey, 3.f, [](const FSnakeBrain::FOutput& O) { return O.bBiteHit; });
		TestEqual(TEXT("16 m anaconda outside cannot bite player on 2nd storey"), AnaHighBites, 0);

		FSnakeBrain Blocked;
		Blocked.LengthCm = 900.f;
		const int32 WallBites = Run(Blocked, Sense(200.f, false), 3.f, [](const FSnakeBrain::FOutput& O) { return O.bBiteHit; });
		TestEqual(TEXT("Snake cannot bite through a wall without line of sight"), WallBites, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyBodiesTest, "AndroidGame2.Enemy.Bodies", EnemyTestsLocal::Flags)
bool FEnemyBodiesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Wings about the creature's size"), FMath::Abs(AEnemyCreature::WingLength - AEnemyCreature::HeightCm) <= 0.15f * AEnemyCreature::HeightCm);
	TestTrue(TEXT("Claws about hand size (15-25 cm)"), AEnemyCreature::ClawLength >= 15.f && AEnemyCreature::ClawLength <= 25.f);
	TestEqual(TEXT("Player walks at the creatures' base run speed"), AFPSCharacter::WalkSpeed, FCreatureBrain::ChaseSpeed);
	TestEqual(TEXT("Player has 240 health points"), GetDefault<AFPSCharacter>()->GetMaxHealth(), 240.f);
	TestEqual(TEXT("Giant club head 1.5x the original"), AEnemyCreature::ClubHeadScale, 1.5f);
	{
		// The models are loaded by name, so the packager must be told to include their folder (it was not, and the
		// phone build silently fell back to the primitive bodies).
		TArray<FString> Cooked;
		GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"), TEXT("DirectoriesToAlwaysCook"), Cooked, GGameIni);
		const FString All = FString::Join(Cooked, TEXT(" "));
		TestTrue(TEXT("Packaged builds include /Game/Models"), All.Contains(TEXT("\"/Game/Models\"")));
		TestTrue(TEXT("Packaged builds include /Game/Lake"), All.Contains(TEXT("\"/Game/Lake\"")));
	}

	// Spawn one of every kind in a throwaway world: bodies build, sizes and health follow the rules.
	EnemyTestsLocal::FEnemyTestWorld Test;
	UWorld* W = Test.World;
	const FTransform At(FRotator::ZeroRotator, FVector(0, 0, 500.f));
	for (const EEnemyKind K : { EEnemyKind::Spear, EEnemyKind::Archer, EEnemyKind::Giant, EEnemyKind::Flyer })
	{
		AEnemyCreature* C = W->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!TestNotNull(TEXT("Creature spawned"), C))
		{
			return false;
		}
		C->SetKind(K, 8.f);
		C->FinishSpawning(At);
		if (!C->HasActorBegunPlay())
		{
			C->DispatchBeginPlay(); // the throwaway world has no game mode to start play
		}
		const TCHAR* Name = SpawnRules::Spec(K).Name;
		TestEqual(FString::Printf(TEXT("%s has the right kind"), Name), C->GetKind(), K);
		// The user's Meshy models (Swampling for the spear creature, Grimwing; Titan for the giant), sized to the creature's height.
		if (TestTrue(FString::Printf(TEXT("%s uses its Meshy model"), Name), C->UsesModel()))
		{
			const USkeletalMeshComponent* M = C->GetModel();
			const float Tall = M->GetSkeletalMeshAsset()->GetImportedBounds().GetBox().GetSize().Z * M->GetComponentScale().Z;
			TestNearlyEqual(FString::Printf(TEXT("%s model as tall as the creature"), Name), Tall, AEnemyCreature::HeightCm * C->GetBodyScale(), 0.02f * Tall);
			TestFalse(FString::Printf(TEXT("%s model has no dark outline"), Name), C->HasModelOutline());
			TestTrue(FString::Printf(TEXT("%s wears %s"), Name, AEnemyCreature::ModelName(K)), M->GetSkeletalMeshAsset()->GetName().Contains(AEnemyCreature::ModelName(K)));
			if (K == EEnemyKind::Archer || K == EEnemyKind::Flyer)
			{
				// Grimwing: shots through the air round the wings must not count (no wing hitboxes).
				AddInfo(FString::Printf(TEXT("%s: %d wing hitboxes off"), Name, C->GetWingBodiesOff()));
				TestTrue(FString::Printf(TEXT("%s wing hitboxes off"), Name), C->GetWingBodiesOff() > 0);
			}
			// Faces where it walks (the Titan once ran backwards): toes point along the actor's forward.
			const FVector Toes = M->GetSocketLocation(TEXT("LeftToeBase")) - M->GetSocketLocation(TEXT("LeftFoot"))
				+ M->GetSocketLocation(TEXT("RightToeBase")) - M->GetSocketLocation(TEXT("RightFoot"));
			TestTrue(FString::Printf(TEXT("%s model faces forward (toes %s)"), Name, *Toes.ToString()), FVector::DotProduct(Toes.GetSafeNormal2D(), C->GetActorForwardVector()) > 0.7f);
		}
		else
		{
			TestEqual(FString::Printf(TEXT("%s has no dark outlines"), Name), C->NumOutlines(), 0);
		}
		if (K == EEnemyKind::Giant)
		{
			TestEqual(TEXT("8 m giant has 55x health"), C->GetHealth(), 5500.f);
			TestEqual(TEXT("Giant's run clip"), GetNameSafe(C->GetRunClip()), FString(TEXT("A_Titan_Run")));
			const UAnimSequence* Jump = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Models/Titan/A_Titan_Jump.A_Titan_Jump"));
			TestTrue(TEXT("Giant has the old model's jump, on his own skeleton"), Jump && C->GetModel() && Jump->GetSkeleton() == C->GetModel()->GetSkeletalMeshAsset()->GetSkeleton());
			TestNearlyEqual(TEXT("8 m giant is 8 m tall"), C->GetBodyScale() * AEnemyCreature::HeightCm, 800.f, 1.f);
			TestNearlyEqual(TEXT("Giant capsule scaled"), C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), 90.f * C->GetBodyScale(), 1.f);
		}
		if (K == EEnemyKind::Spear && TestTrue(TEXT("Spear creature has its far-away picture (tools/build-content.sh)"), C->HasSprite()))
		{
			// Flat picture 60 m or further away, unless the sniper rifle points at it; 3D close up.
			const FVector Pos = C->GetActorLocation();
			const FVector FarEye = Pos + FVector(0, 9000.f, 0);
			TestTrue(TEXT("90 m away: flat picture"), C->UpdateFlat(FarEye, false, FVector(1, 0, 0), 0.1f));
			TestFalse(TEXT("90 m away, sniper pointing at it: 3D"), C->UpdateFlat(FarEye, true, (Pos - FarEye).GetSafeNormal(), 0.1f));
			TestTrue(TEXT("90 m away, sniper pointing elsewhere: flat"), C->UpdateFlat(FarEye, true, FVector(1, 0, 0), 0.1f));
			TestFalse(TEXT("model hidden while flat"), C->GetModel()->IsVisible());
			TestFalse(TEXT("30 m away: 3D"), C->UpdateFlat(Pos + FVector(0, 3000.f, 0), false, FVector(1, 0, 0), 0.1f));
			TestTrue(TEXT("model shown again"), C->GetModel()->IsVisible());
		}
		if (K == EEnemyKind::Flyer)
		{
			TestEqual(TEXT("Flyer flies"), C->GetCharacterMovement()->MovementMode.GetValue(), MOVE_Flying);
			// Killed in the air it falls to the ground (it once lay there in mid-air).
			const float Z0 = C->GetActorLocation().Z;
			C->TakeDamage(1.e7f, FDamageEvent(), nullptr, nullptr);
			TestTrue(TEXT("Dead flyer drops"), C->IsDead() && C->IsCorpseFalling());
			for (int32 i = 0; i < 5; ++i)
			{
				C->Tick(0.1f);
			}
			TestTrue(TEXT("Dead flyer falls"), C->GetActorLocation().Z < Z0 - 50.f);
		}
		C->Destroy();
	}
	// Brute and runner: the same Swampling model, sized and tinted as before; the runner in its fast run clip.
	for (const EEnemyVariant V : { EEnemyVariant::Brute, EEnemyVariant::Runner })
	{
		AEnemyCreature* C = W->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!TestNotNull(TEXT("Variant spawned"), C))
		{
			return false;
		}
		C->SetKind(EEnemyKind::Spear);
		C->SetVariant(V);
		C->FinishSpawning(At);
		if (!C->HasActorBegunPlay())
		{
			C->DispatchBeginPlay();
		}
		const TCHAR* VName = V == EEnemyVariant::Brute ? TEXT("Brute") : TEXT("Runner");
		TestEqual(FString::Printf(TEXT("%s speed"), VName), C->GetSpeedFactor(), VariantRules::SpeedFactor(V));
		TestNearlyEqual(FString::Printf(TEXT("%s stab damage"), VName), C->GetStabDamage(), 18.f * VariantRules::DamageFactor(V));
		TestNearlyEqual(FString::Printf(TEXT("%s keeps its size"), VName), C->GetBodyScale(), VariantRules::Scale(V));
		if (TestTrue(FString::Printf(TEXT("%s uses the Swampling model"), VName), C->UsesModel() && C->GetModel()->GetSkeletalMeshAsset()->GetName() == TEXT("SK_Swampling")))
		{
			const FString Run = GetNameSafe(C->GetRunClip());
			TestEqual(FString::Printf(TEXT("%s run clip"), VName), Run, FString(V == EEnemyVariant::Runner ? TEXT("A_Swampling_RunFast") : TEXT("A_Swampling_Run")));
			TestTrue(FString::Printf(TEXT("%s has a death fall"), VName), GetNameSafe(C->GetDeathClip()).StartsWith(TEXT("A_Swampling_Death")));
		}
		C->Destroy();
	}
	for (const float Len : { 4.f, 9.f })
	{
		ASnakeEnemy* S = W->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!TestNotNull(TEXT("Snake spawned"), S))
		{
			return false;
		}
		S->SetLength(Len);
		S->FinishSpawning(At);
		if (!S->HasActorBegunPlay())
		{
			S->DispatchBeginPlay();
		}
		TestEqual(TEXT("Snake length"), S->GetLengthCm(), Len * 100.f);
		TestTrue(TEXT("Snake has a body of segments"), S->NumSegments() >= 12);
		TestEqual(TEXT("Snake kind"), S->GetKind(), EEnemyKind::Snake);
		S->Destroy();
	}
	return true;
}

#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FC4BlastDamageTest, "AndroidGame2.Enemy.C4BlastDamage", EnemyTestsLocal::Flags)
bool FC4BlastDamageTest::RunTest(const FString& Parameters)
{
	// A C4 charge lying on the ground hurts a creature 10 m away (it used to do nothing: the line-of-sight test of
	// the engine's radial damage was blocked by the bumpy ground), and nothing past the radius.
	EnemyTestsLocal::FEnemyTestWorld Test;
	UWorld* W = Test.World;
	const FTransform At(FRotator::ZeroRotator, FVector(0, 0, 500.f));
	AEnemyCreature* C = W->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!TestNotNull(TEXT("Creature spawned"), C))
	{
		return false;
	}
	C->SetKind(EEnemyKind::Giant, 8.f);
	C->FinishSpawning(At);
	if (!C->HasActorBegunPlay())
	{
		C->DispatchBeginPlay();
	}
	const FWeaponSpec& S = FWeaponSpec::Get(EWeapon::C4);
	TestTrue(TEXT("C4 reaches 14 m"), S.BlastRadiusCm >= 1400.f);
	const float Full = C->GetHealth();
	const float Feet = 500.f - C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	AExplosive::Blast(W, FVector(S.BlastRadiusCm + 900.f, 0, Feet + 4.f), S.BlastRadiusCm, S.BlastDamage, nullptr, nullptr);
	TestEqual(TEXT("Out of range: no damage"), C->GetHealth(), Full);
	AExplosive::Blast(W, FVector(1000.f, 0, Feet + 4.f), S.BlastRadiusCm, S.BlastDamage, nullptr, nullptr);
	TestTrue(TEXT("10 m away on the ground: big damage"), Full - C->GetHealth() >= S.BlastDamage * 0.4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGiantJumpTest, "AndroidGame2.Enemy.GiantJump", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGiantJumpTest::RunTest(const FString& Parameters)
{
	// A 6 m giant running along +X at 500 cm/s.
	const FVector2D Pos(0.f, 0.f), Fwd(1.f, 0.f);
	const float Speed = 500.f, Height = 600.f;
	const float JustRight = FGiantJump::StoneRadiusCm + Speed * 0.3f; // reached 0.3 s from now
	TestTrue(TEXT("Jumps a stone just ahead on his path"), FGiantJump::StoneAhead(Pos, Fwd, Speed, FVector2D(JustRight, 0.f), Height));
	TestTrue(TEXT("... also one under a foot, off the centre line"), FGiantJump::StoneAhead(Pos, Fwd, Speed, FVector2D(JustRight, 120.f), Height));
	TestFalse(TEXT("Not yet when it is far ahead"), FGiantJump::StoneAhead(Pos, Fwd, Speed, FVector2D(2000.f, 0.f), Height));
	TestFalse(TEXT("Not for one behind him"), FGiantJump::StoneAhead(Pos, Fwd, Speed, FVector2D(-JustRight, 0.f), Height));
	TestFalse(TEXT("Not for one well off to the side"), FGiantJump::StoneAhead(Pos, Fwd, Speed, FVector2D(JustRight, 600.f), Height));
	TestFalse(TEXT("Not while standing still"), FGiantJump::StoneAhead(Pos, Fwd, 0.f, FVector2D(JustRight, 0.f), Height));
	TestEqual(TEXT("Clip faded in at the start"), FGiantJump::Weight(0.f, 0.87f), 0.f);
	TestEqual(TEXT("Full in the air"), FGiantJump::Weight(0.4f, 0.87f), 1.f);
	TestEqual(TEXT("Off after the clip"), FGiantJump::Weight(1.f, 0.87f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCreatureWalkClipTest, "AndroidGame2.Enemy.WalkClip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCreatureWalkClipTest::RunTest(const FString& Parameters)
{
	// Walking up (before anything alerts it) uses the walk clip at about 1x, not the run clip in slow motion.
	TestTrue(TEXT("walk speed uses the walk clip"), FCreatureBrain::WalkSpeed < CreatureAnimRules::WalkClipBelow);
	TestTrue(TEXT("chase speed uses the run clip"), FCreatureBrain::ChaseSpeed >= CreatureAnimRules::WalkClipBelow);
	const float WalkRate = FCreatureBrain::WalkSpeed / CreatureAnimRules::WalkClipSpeed;
	TestTrue(TEXT("walk clip plays near 1x"), WalkRate > 0.8f && WalkRate < 1.4f);
	TestNotNull(TEXT("A_Grimwing_Walk exists (tools/build-models.sh)"), LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Models/Grimwing/A_Grimwing_Walk.A_Grimwing_Walk")));
	TestNotNull(TEXT("A_Swampling_Walk exists (tools/build-models.sh)"), LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Models/Swampling/A_Swampling_Walk.A_Swampling_Walk")));
	// The runner sprints in the faster run clip, at a quicker pace than the plain run.
	TestTrue(TEXT("fast run clip plays at a higher ground speed"), CreatureAnimRules::RunFastClipSpeed > CreatureAnimRules::RunClipSpeed);
	const float RunnerRate = FCreatureBrain::ChaseSpeed * VariantRules::SpeedFactor(EEnemyVariant::Runner) / CreatureAnimRules::RunFastClipSpeed;
	TestTrue(FString::Printf(TEXT("runner's fast run plays near 1x (%.2f)"), RunnerRate), RunnerRate > 0.9f && RunnerRate < 1.6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCreatureRelaxedArmsTest, "AndroidGame2.Enemy.RelaxedArms", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCreatureRelaxedArmsTest::RunTest(const FString& Parameters)
{
	// Swampling (spear creature, brute, runner) has a ~39 deg A-pose bind; upper arm tucks to a natural elbow gap
	// (~18 deg) and forearm tucks straight down (~4 deg), matching the relaxed "no pose" reference model.
	const float UpperTuck = CreatureAnimRules::ArmTuckDeg(EEnemyKind::Spear);
	const float ForeTuck = CreatureAnimRules::ForeArmTuckDeg(EEnemyKind::Spear);
	TestTrue(TEXT("Spear creature upper arm tucks naturally without pinching elbows"), UpperTuck >= 15.f && UpperTuck <= 25.f);
	TestTrue(TEXT("Spear creature forearm tucks straight down"), ForeTuck >= 10.f && ForeTuck <= 20.f);
	TestEqual(TEXT("Other kinds keep their own bind pose"), CreatureAnimRules::ArmTuckDeg(EEnemyKind::Giant), 0.f);
	TestEqual(TEXT("Archer keeps its own bind pose"), CreatureAnimRules::ForeArmTuckDeg(EEnemyKind::Archer), 0.f);

	const float Rad = FMath::DegreesToRadians(39.f);
	const FVector SplayedL(0.f, -FMath::Sin(Rad), -FMath::Cos(Rad));
	const FVector SplayedR(0.f, FMath::Sin(Rad), -FMath::Cos(Rad));
	const FQuat UpL = CreatureAnimRules::UpperArmRotation(0.f, -1.f, UpperTuck);
	const FQuat UpR = CreatureAnimRules::UpperArmRotation(0.f, 1.f, UpperTuck);
	const FVector UpperL = UpL.RotateVector(SplayedL);
	const FVector UpperR = UpR.RotateVector(SplayedR);
	// Upper arm hangs gently out (~18 deg): natural gap between elbow and ribs, not pinched inward.
	TestTrue(TEXT("Left upper arm keeps a natural elbow gap"), UpperL.Y < -0.20f && UpperL.Y > -0.40f && UpperL.Z < -0.90f);
	TestTrue(TEXT("Right upper arm keeps a natural elbow gap"), UpperR.Y > 0.20f && UpperR.Y < 0.40f && UpperR.Z < -0.90f);

	// Forearm hangs nearly vertical beside the hips and bends straight forward without kicking outward.
	const FQuat ForeL = CreatureAnimRules::ForeArmRotation(25.f, -1.f, UpperTuck, ForeTuck);
	const FQuat ForeR = CreatureAnimRules::ForeArmRotation(25.f, 1.f, UpperTuck, ForeTuck);
	const FVector LowerL = (UpL * ForeL).RotateVector(SplayedL);
	const FVector LowerR = (UpR * ForeR).RotateVector(SplayedR);
	TestTrue(TEXT("Left forearm hangs straight beside the body"), FMath::Abs(LowerL.Y) < 0.15f && LowerL.X > 0.35f);
	TestTrue(TEXT("Right forearm hangs straight beside the body"), FMath::Abs(LowerR.Y) < 0.15f && LowerR.X > 0.35f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponGripTest, "AndroidGame2.Enemy.WeaponGrip", EnemyTestsLocal::Flags)
bool FWeaponGripTest::RunTest(const FString& Parameters)
{
	// Synthetic hand: wrist at origin, palm along +Y (20 cm to Middle1), fingers curving toward +Z (palm out), thumb at +X.
	const FVector Wrist(0.f, 0.f, 0.f);
	const FVector M1(0.f, 20.f, 0.f);
	const FVector M2(0.f, 25.f, 1.f);
	const FVector M3(0.f, 29.f, 4.f);
	const FVector Thumb(6.f, 10.f, 3.f);

	const FVector PalmOut = WeaponGripRules::PalmOutCS(Wrist, M1, M2, M3, Thumb);
	TestTrue(TEXT("PalmOut points out of the inner palm (+Z)"), PalmOut.Z > 0.95f && FMath::Abs(PalmOut.Y) < 0.05f);

	const FVector CurlAxis = WeaponGripRules::FingerCurlAxisCS(Wrist, M1, M2, M3, Thumb);
	const FVector Curled = FQuat(CurlAxis, FMath::DegreesToRadians(90.f)).RotateVector(FVector(0.f, 1.f, 0.f));
	TestTrue(TEXT("FingerCurlAxis curls fingers from Along (+Y) toward PalmOut (+Z)"), Curled.Z > 0.95f);

	for (const EEnemyKind K : { EEnemyKind::Spear, EEnemyKind::Archer, EEnemyKind::Giant })
	{
		const WeaponGripRules::FHandGrip Spec = WeaponGripRules::ForKind(K);
		const FVector Grip = WeaponGripRules::GripPointCS(Wrist, M1, M2, M3, Thumb, Spec);
		TestTrue(FString::Printf(TEXT("Kind %d grip sits near the knuckles, not inside the wrist/palm midpoint"), int32(K)), Grip.Y > 18.f && Grip.Y < 26.f);
		TestTrue(FString::Printf(TEXT("Kind %d grip sits outside the inner palm surface (+Z)"), int32(K)), Grip.Z > 4.f && Grip.Z < 12.f);
		TestTrue(FString::Printf(TEXT("Kind %d curls fingers around the weapon"), int32(K)), Spec.FingerCurlDeg >= 40.f && Spec.FingerCurlDeg <= 75.f);
	}

	// Real Meshy models: verify every weapon-holding enemy places its weapon pivot past the old palm midpoint.
	EnemyTestsLocal::FEnemyTestWorld W;
	for (const EEnemyKind K : { EEnemyKind::Spear, EEnemyKind::Archer, EEnemyKind::Giant })
	{
		AEnemyCreature* C = W.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform::Identity);
		TestNotNull(TEXT("Creature spawned"), C);
		if (!C)
		{
			continue;
		}
		C->SetKind(K, 6.f);
		C->FinishSpawning(FTransform::Identity);
		if (!C->HasActorBegunPlay())
		{
			C->DispatchBeginPlay();
		}
		USceneComponent* Pivot = C->GetHeldWeaponPivot();
		TestNotNull(FString::Printf(TEXT("Kind %d has a held weapon pivot"), int32(K)), Pivot);
		if (Pivot && C->UsesModel())
		{
			const USkeletalMesh* Mesh = C->GetModel()->GetSkeletalMeshAsset();
			const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
			const FName Bone = Pivot->GetAttachSocketName();
			const FString Side = Bone.ToString().StartsWith(TEXT("Left")) ? TEXT("Left") : TEXT("Right");
			const int32 HandIdx = Ref.FindBoneIndex(Bone);
			const int32 M1Idx = Ref.FindBoneIndex(*(Side + TEXT("HandMiddle1")));
			TestTrue(FString::Printf(TEXT("Kind %d attached to hand bone"), int32(K)), HandIdx != INDEX_NONE && M1Idx != INDEX_NONE);
			if (HandIdx != INDEX_NONE && M1Idx != INDEX_NONE)
			{
				auto BindT = [&](int32 Idx)
				{
					FTransform T = FTransform::Identity;
					for (int32 i = Idx; i != INDEX_NONE; i = Ref.GetParentIndex(i))
					{
						T = T * Ref.GetRefBonePose()[i];
					}
					return T;
				};
				const FTransform HandCS = BindT(HandIdx);
				const FVector M1Local = HandCS.InverseTransformPosition(BindT(M1Idx).GetLocation());
				const float PalmLen = M1Local.Size();
				const FVector Rel = Pivot->GetRelativeLocation();
				TestTrue(FString::Printf(TEXT("Kind %d pivot is further from wrist than old 0.5x palm midpoint (%.2f vs %.2f)"), int32(K), Rel.Size(), PalmLen * 0.5f),
					Rel.Size() > PalmLen * 0.85f && Rel.Size() < PalmLen * 1.6f);
			}
		}
	}
	return true;
}
