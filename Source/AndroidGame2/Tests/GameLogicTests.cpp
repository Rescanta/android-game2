#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Enemy/CreatureBrain.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/EnemyNav.h"
#include "Materials/MaterialInterface.h"
#include "Game/BuildInfo.h"
#include "Game/SpawnRules.h"
#include "Player/FPSCharacter.h"
#include "Player/TouchControls.h"
#include "UI/FpsCounter.h"
#include "World/LakeTerrain.h"

namespace
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

// ------------------------------------------------------------------ build info + fps

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuildInfoTest, "AndroidGame2.UI.BuildInfo", TestFlags)
bool FBuildInfoTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("Version tag is set"), FBuildInfo::VersionTag().IsEmpty());
	TestTrue(TEXT("At least one feature name"), FBuildInfo::Features().Num() >= 1 && !FBuildInfo::Features()[0].IsEmpty());
	const FString Line = FBuildInfo::HudLine(60);
	TestTrue(TEXT("HUD line fits"), Line.Len() <= 60);
	TestTrue(TEXT("HUD line starts with the version"), Line.StartsWith(FBuildInfo::VersionTag().Left(7)));
	TestEqual(TEXT("Short text is kept"), FBuildInfo::Shorten(TEXT("Pier"), 10), FString(TEXT("Pier")));
	TestEqual(TEXT("Long text is cut with dots"), FBuildInfo::Shorten(TEXT("Egg-shaped lake outline"), 13), FString(TEXT("Egg-shaped...")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFpsCounterTest, "AndroidGame2.UI.FpsCounter", TestFlags)
bool FFpsCounterTest::RunTest(const FString& Parameters)
{
	FFpsCounter F;
	TestEqual(TEXT("Nothing before the first window"), F.Get(), 0.f);
	for (int32 i = 0; i < 40; ++i)
	{
		F.Tick(1.f / 60.f);
	}
	TestTrue(TEXT("60 fps measured"), FMath::IsNearlyEqual(F.Get(), 60.f, 0.5f));
	for (int32 i = 0; i < 50; ++i)
	{
		F.Tick(1.f / 25.f);
	}
	TestTrue(TEXT("Drops to 25 fps"), FMath::IsNearlyEqual(F.Get(), 25.f, 0.5f));
	F.Tick(0.f);
	TestTrue(TEXT("Zero delta ignored"), FMath::IsNearlyEqual(F.Get(), 25.f, 0.5f));
	return true;
}

// ------------------------------------------------------------------ terrain

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeTerrainLayoutTest, "AndroidGame2.Lake.Layout", TestFlags)
bool FLakeTerrainLayoutTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	TestTrue(TEXT("Lake centre is deep water"), T.Height(0.f, 0.f) < -2.f);
	TestTrue(TEXT("Lake centre is inside the boundary"), T.DistanceInsideBoundary(0.f, 0.f) > 0.f);

	// Walkable all the way round: just inland of the shore at every angle there's dry, walkable ground.
	int32 Blocked = 0;
	for (int32 i = 0; i < 72; ++i)
	{
		const float Theta = UE_TWO_PI * i / 72.f;
		const FVector2D Shore = T.ShorePoint(Theta);
		const FVector2D In = T.InlandNormal(Shore.X, Shore.Y);
		const FVector2D Path = Shore + In * T.PathOffset(Theta);
		if (!T.IsWalkable(Path.X, Path.Y))
		{
			++Blocked;
		}
		// The forest (unwalkable) must not reach the water: at least ~30 m of grass everywhere.
		TestTrue(FString::Printf(TEXT("Shore ring >= 30 m wide at angle %d"), i), T.ShoreWidth(Theta) >= 30.f);
	}
	TestEqual(TEXT("Footpath around the lake is walkable everywhere"), Blocked, 0);

	// Egg-shaped lake with 2.3x less area than the previous one (150 x 115 m radii, same shape), on a map smaller
	// than the previous 640 x 660 m one. Measure the real shorelines (polygons of shore points).
	auto LakeArea = [](const FLakeTerrain& L)
	{
		float A = 0.f;
		constexpr int32 NS = 720;
		for (int32 i = 0; i < NS; ++i)
		{
			const FVector2D P = L.ShorePoint(UE_TWO_PI * i / NS);
			const FVector2D Q = L.ShorePoint(UE_TWO_PI * (i + 1) / NS);
			A += 0.5f * (P.X * Q.Y - Q.X * P.Y);
		}
		return A;
	};
	FLakeTerrain Prev;
	Prev.LakeRadiusX = 150.f;
	Prev.LakeRadiusY = 115.f;
	const float Area = LakeArea(T);
	TestTrue(FString::Printf(TEXT("Lake has about 2.3x less area than the previous one (%.0f vs %.0f m2)"), Area, LakeArea(Prev)),
		FMath::IsNearlyEqual(LakeArea(Prev) / Area, 2.3f, 0.05f));
	const float East = T.ShorePoint(0.f).X;
	const float West = -T.ShorePoint(UE_PI).X;
	const float NorthSouth = T.ShorePoint(UE_HALF_PI).Y - T.ShorePoint(-UE_HALF_PI).Y;
	TestTrue(TEXT("Lake is egg-shaped: longer than wide"), (East + West) / NorthSouth > 1.2f && (East + West) / NorthSouth < 1.7f);
	TestTrue(TEXT("Lake is egg-shaped: one end broader"), FMath::Abs(East - West) / FMath::Max(East, West) > 0.1f);
	TestTrue(TEXT("Map is smaller than the previous one"), (2.f * T.HalfX) * (2.f * T.HalfY) < 0.8f * 640.f * 660.f);
	for (int32 i = 0; i < 72; ++i)
	{
		const float Theta = UE_TWO_PI * i / 72.f - UE_PI;
		TestTrue(FString::Printf(TEXT("At least 40 m of forest/hills behind the boundary at angle %d"), i),
			T.MaxShoreDistance(Theta) - (T.ShoreWidth(Theta) + T.BoundaryInset) >= 40.f);
	}

	// Map corners are outside the boundary (dense forest / hills).
	TestFalse(TEXT("Corner is not walkable"), T.IsWalkable(T.HalfX - 5.f, T.HalfY - 5.f));
	TestFalse(TEXT("Opposite corner is not walkable"), T.IsWalkable(-T.HalfX + 5.f, -T.HalfY + 5.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeForestTest, "AndroidGame2.Lake.Forest", TestFlags)
bool FLakeForestTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	for (int32 i = 0; i < 180; ++i)
	{
		const float Theta = UE_TWO_PI * i / 180.f - UE_PI;
		const float Wall = T.ForestWallDistance(Theta);
		const FVector2D P = T.PointAt(Theta, Wall);
		TestNearlyEqual(TEXT("PointAt lands at the asked shore distance"), T.ShoreDistance(P.X, P.Y), Wall, 0.05f);
		TestTrue(TEXT("Forest wall is behind the invisible boundary"), T.DistanceInsideBoundary(P.X, P.Y) < -0.5f);
		TestTrue(TEXT("Forest wall is >= 30 m from the water"), Wall >= 30.f);
		const FVector2D Far = T.PointAt(Theta, T.MaxShoreDistance(Theta));
		TestTrue(TEXT("Max shore distance ends on the terrain edge"),
			FMath::IsNearlyEqual(FMath::Max(FMath::Abs(Far.X) / T.HalfX, FMath::Abs(Far.Y) / T.HalfY), 1.f, 0.01f));
	}
	float MinH = 1e9f, MaxH = -1e9f;
	for (int32 i = 0; i < 2000; ++i)
	{
		float Shade = -1.f;
		const float H = FLakeTerrain::CanopyHeight(i * 0.73f - 300.f, i * 0.41f + 17.f, &Shade);
		MinH = FMath::Min(MinH, H);
		MaxH = FMath::Max(MaxH, H);
		TestTrue(TEXT("Crown shade is 0..1"), Shade >= 0.f && Shade <= 1.f);
	}
	TestTrue(TEXT("Canopy is tree height (6..20 m)"), MinH >= 6.f && MaxH <= 20.f);
	TestTrue(TEXT("Canopy is bumpy (separate crowns)"), MaxH - MinH > 4.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeYardTest, "AndroidGame2.Lake.YardAndHouse", TestFlags)
bool FLakeYardTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	const FLakeTerrain::FFrame Yard = T.YardFrame();
	TestTrue(TEXT("Yard is on the south shore"), Yard.Origin.Y < -0.8f * T.LakeRadiusY && FMath::Abs(Yard.Origin.X) < 0.3f * T.LakeRadiusX);
	TestTrue(TEXT("Yard inland axis points away from the lake"), T.ShoreDistance(Yard.ToWorld(0, 10).X, Yard.ToWorld(0, 10).Y) > 5.f);
	// Frame is a rotation, not a mirror image.
	TestTrue(TEXT("Yard frame is right-handed"), FVector2D::CrossProduct(Yard.AxisX, Yard.AxisY) > 0.99f);

	const FVector2D Spawn = T.PlayerSpawnXY();
	TestTrue(TEXT("Player spawns on walkable land"), T.IsWalkable(Spawn.X, Spawn.Y));
	// Looking at the spawn yaw leads over the water.
	const float Yaw = FMath::DegreesToRadians(T.PlayerSpawnYawDegrees());
	const FVector2D Ahead = Spawn + FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw)) * 40.f;
	TestTrue(TEXT("Player looks out over the lake"), T.IsUnderWater(Ahead.X, Ahead.Y));

	// The house footprint is flat (plinth hides < 0.6 m) and walkable.
	const FVector2D H = FLakeTerrain::HouseLocal();
	float MinH = 1e9f, MaxH = -1e9f;
	for (float X = -5.f; X <= 5.f; X += 2.5f)
	{
		for (float Y = 0.f; Y <= 8.f; Y += 2.f)
		{
			const FVector2D P = Yard.ToWorld(H.X + X, H.Y + Y);
			MinH = FMath::Min(MinH, T.Height(P.X, P.Y));
			MaxH = FMath::Max(MaxH, T.Height(P.X, P.Y));
			TestTrue(TEXT("House footprint walkable"), T.IsWalkable(P.X, P.Y));
		}
	}
	TestTrue(FString::Printf(TEXT("House ground is level (%.2f m difference)"), MaxH - MinH), MaxH - MinH < 0.6f);
	return true;
}

// ------------------------------------------------------------------ touch controls

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchControlsTest, "AndroidGame2.Input.Touch", TestFlags)
bool FTouchControlsTest::RunTest(const FString& Parameters)
{
	FTouchControls T;
	T.SetViewport(FVector2D(2400.f, 1080.f));

	// Left thumb: floating stick.
	T.TouchBegin(0, FVector2D(300.f, 800.f));
	TestTrue(TEXT("Stick active"), T.IsStickActive());
	T.TouchMove(0, FVector2D(300.f, 800.f - T.StickRadius()));
	TestTrue(TEXT("Dragging up = forward"), T.GetMove().Y > 0.95f);
	T.TouchMove(0, FVector2D(300.f + 5.f, 800.f));
	TestEqual(TEXT("Dead zone"), T.GetMove(), FVector2D::ZeroVector);
	T.TouchMove(0, FVector2D(300.f + 3.f * T.StickRadius(), 800.f));
	TestTrue(TEXT("Clamped to 1"), FMath::IsNearlyEqual(T.GetMove().Size(), 1.f, 0.01f) && T.GetMove().X > 0.9f);

	// Right thumb: look.
	T.TouchBegin(1, FVector2D(1500.f, 400.f));
	T.TouchMove(1, FVector2D(1600.f, 350.f));
	const FVector2D Look = T.ConsumeLook();
	TestTrue(TEXT("Drag right = yaw right"), Look.X > 0.f);
	TestTrue(TEXT("Drag up = pitch up"), Look.Y > 0.f);
	TestEqual(TEXT("Look is consumed"), T.ConsumeLook(), FVector2D::ZeroVector);

	// Fire button (dragging it aims too), jump button.
	T.TouchBegin(2, T.FireCenter());
	TestTrue(TEXT("Fire held"), T.IsFireHeld());
	T.TouchMove(2, T.FireCenter() + FVector2D(20.f, 0.f));
	TestTrue(TEXT("Fire drag aims"), T.ConsumeLook().X > 0.f);
	T.TouchEnd(2);
	TestFalse(TEXT("Fire released"), T.IsFireHeld());
	T.TouchBegin(3, T.JumpCenter());
	TestTrue(TEXT("Jump held"), T.IsJumpHeld());
	T.TouchEnd(3);
	T.TouchEnd(0);
	TestEqual(TEXT("Stick released = no move"), T.GetMove(), FVector2D::ZeroVector);

	// Buttons are big enough for thumbs (>= 96 px at 1080 px tall).
	TestTrue(TEXT("Fire button size"), T.FireRadius() * 2.f >= 96.f);
	TestTrue(TEXT("Small button size"), T.SmallButtonRadius() * 2.f >= 96.f);
	return true;
}

// ------------------------------------------------------------------ rifle

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRifleTest, "AndroidGame2.Player.Rifle", TestFlags)
bool FRifleTest::RunTest(const FString& Parameters)
{
	FRifleState R;
	TestEqual(TEXT("Pistol magazine holds 12"), R.MagazineSize, 12);
	TestTrue(TEXT("Pistol fires slower than the old rifle"), R.FireInterval >= 0.2f);
	TestTrue(TEXT("First shot fires"), R.TryFire());
	TestFalse(TEXT("Fire rate limited"), R.TryFire());
	R.Tick(R.FireInterval);
	TestTrue(TEXT("Fires after the interval"), R.TryFire());
	while (R.Ammo > 0)
	{
		R.Tick(R.FireInterval);
		R.TryFire();
	}
	TestTrue(TEXT("Empty magazine reloads automatically"), R.IsReloading());
	R.Tick(R.ReloadTime + 0.01f);
	TestEqual(TEXT("Reload refills"), R.Ammo, R.MagazineSize);
	TestFalse(TEXT("No reload when full"), R.StartReload());
	return true;
}

// ------------------------------------------------------------------ enemies

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnRulesTest, "AndroidGame2.Enemy.Spawning", TestFlags)
bool FSpawnRulesTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	const FVector2D Player = T.PlayerSpawnXY();
	const float Yaw = FMath::DegreesToRadians(T.PlayerSpawnYawDegrees());
	const FVector2D Forward(FMath::Cos(Yaw), FMath::Sin(Yaw));
	FRandomStream Rng(42);
	int32 Found = 0;
	for (int32 i = 0; i < 40; ++i)
	{
		FVector2D P;
		if (SpawnRules::ChooseSpawn(T, Player, Forward, Rng, P))
		{
			++Found;
			TestTrue(TEXT("Spawn is inside the boundary"), T.DistanceInsideBoundary(P.X, P.Y) > 0.f);
			TestFalse(TEXT("Spawn is not in the lake"), T.IsUnderWater(P.X, P.Y));
			float Theta = 0.f;
			const float S = T.ShoreDistance(P.X, P.Y, &Theta);
			TestTrue(TEXT("Spawn is in the forest edge"), S > T.ShoreWidth(Theta));
			TestTrue(TEXT("Spawn is far from the player"), FVector2D::Distance(P, Player) > SpawnRules::MinDistance);
		}
	}
	TestTrue(TEXT("Spawn points are found"), Found > 30);

	TestEqual(TEXT("Spawns when below the cap"), SpawnRules::HowManyToSpawn(3, SpawnRules::Interval), 1);
	TestEqual(TEXT("Never more than 16 alive"), SpawnRules::HowManyToSpawn(SpawnRules::MaxAlive, 100.f), 0);
	TestEqual(TEXT("Waits for the interval"), SpawnRules::HowManyToSpawn(0, SpawnRules::Interval - 0.1f), 0);
	TestEqual(TEXT("Cap is 16"), SpawnRules::MaxAlive, 16);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCreatureOutlineTest, "AndroidGame2.Enemy.Outline", TestFlags)
bool FCreatureOutlineTest::RunTest(const FString& Parameters)
{
	// Head, torso and limbs get the dark contour; fingers, hems and the like are too small for it.
	TestTrue(TEXT("Cranium outlined"), AEnemyCreature::WantsOutline(FVector(30, 33, 31)));
	TestTrue(TEXT("Thin forearm outlined"), AEnemyCreature::WantsOutline(FVector(4.6f, 4.6f, 28)));
	TestFalse(TEXT("Finger not outlined"), AEnemyCreature::WantsOutline(FVector(1.4f, 1.4f, 8)));
	TestFalse(TEXT("Cloth hem not outlined"), AEnemyCreature::WantsOutline(FVector(3.4f, 15.4f, 3)));
	TestNotNull(TEXT("Outline material exists (tools/build-content.sh)"),
		LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Outline.M_Outline")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCreatureBrainTest, "AndroidGame2.Enemy.Behaviour", TestFlags)
bool FCreatureBrainTest::RunTest(const FString& Parameters)
{
	using EState = FCreatureBrain::EState;
	FCreatureBrain B;
	FCreatureBrain::FInput In;
	In.DistanceToPlayer = 5000.f;
	In.bLineOfSight = false;
	TestTrue(TEXT("Far away: approach"), B.Update(0.1f, In).bMove);
	TestEqual(TEXT("Chase run is 1.75x the old 440"), FCreatureBrain::ChaseSpeed, 440.f * 1.75f);
	TestTrue(TEXT("Runs faster than it walks"), FCreatureBrain::ChaseSpeed > FCreatureBrain::WalkSpeed);
	TestEqual(TEXT("Body twice as thick as the slim original"), AEnemyCreature::BodyThickness, 2.f);

	// In range and visible: wind up, then throw exactly once.
	In.DistanceToPlayer = 1500.f;
	In.bLineOfSight = true;
	B.Update(0.1f, In);
	TestEqual(TEXT("Winds up the throw"), B.State, EState::ThrowWindup);
	int32 Throws = 0;
	for (int32 i = 0; i < 40; ++i)
	{
		Throws += B.Update(0.1f, In).bReleaseThrow ? 1 : 0;
	}
	TestEqual(TEXT("Throws one spear"), Throws, 1);
	TestFalse(TEXT("Throw spear is gone"), B.bHasThrowSpear);
	TestEqual(TEXT("Then charges with the second spear"), B.State, EState::Chase);

	// Close in: stab.
	In.DistanceToPlayer = 150.f;
	int32 Hits = 0;
	for (int32 i = 0; i < 30; ++i)
	{
		Hits += B.Update(0.1f, In).bStabHit ? 1 : 0;
	}
	TestTrue(TEXT("Stabs in melee"), Hits >= 1);
	TestTrue(TEXT("Stabs are spaced out"), Hits <= 3);

	In.bPlayerAlive = false;
	B.Update(0.1f, In);
	TestEqual(TEXT("Stops when the player is dead"), B.State, EState::Idle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyNavTest, "AndroidGame2.Enemy.Navigation", TestFlags)
bool FEnemyNavTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	// From the far shore to the yard: the straight line crosses the lake, so walk around it.
	const FVector2D Far = T.ShorePoint(UE_HALF_PI) + FVector2D(0.f, 20.f);
	const FVector2D Yard = T.PlayerSpawnXY();
	TestFalse(TEXT("Straight line crosses water"), EnemyNav::IsDryLine(T, Far, Yard));

	FVector2D P = Far;
	bool bArrived = false;
	for (int32 Step = 0; Step < 200 && !bArrived; ++Step)
	{
		const FVector2D W = EnemyNav::NextWaypoint(T, P, Yard);
		TestFalse(TEXT("Waypoint is dry"), T.IsUnderWater(W.X, W.Y));
		// Walk up to 15 m towards the waypoint.
		const FVector2D D = W - P;
		P += D.GetClampedToMaxSize(15.f);
		TestFalse(TEXT("Never walks into the lake"), T.IsUnderWater(P.X, P.Y));
		bArrived = FVector2D::Distance(P, Yard) < 5.f;
	}
	TestTrue(TEXT("Reaches the player around the lake"), bArrived);
	return true;
}

#endif
