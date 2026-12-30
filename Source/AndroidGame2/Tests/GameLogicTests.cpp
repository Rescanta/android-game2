#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Enemy/CreatureBrain.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/EnemyNav.h"
#include "Materials/MaterialInterface.h"
#include "Game/BuildInfo.h"
#include "Game/Friendly.h"
#include "Game/Rewards.h"
#include "Game/SpawnRules.h"
#include "Player/FPSCharacter.h"
#include "Player/Stamina.h"
#include "Player/TouchControls.h"
#include "Player/Weapons.h"
#include "UI/FpsCounter.h"
#include "World/LakeTerrain.h"

namespace
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

// ------------------------------------------------------------------ friendly fire crosshair

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFriendlyTest, "AndroidGame2.UI.FriendlyCrosshair", TestFlags)
bool FFriendlyTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("Nothing hit"), Friendly::IsFriendly(nullptr));
	AActor* A = NewObject<AActor>(GetTransientPackage());
	TestFalse(TEXT("Untagged actor (enemies) is not friendly"), Friendly::IsFriendly(A));
	A->Tags.Add(Friendly::Tag);
	TestTrue(TEXT("Tagged creature is friendly"), Friendly::IsFriendly(A));
	return true;
}

// ------------------------------------------------------------------ build info + fps

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuildInfoTest, "AndroidGame2.UI.BuildInfo", TestFlags)
bool FBuildInfoTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("Version tag is set"), FBuildInfo::VersionTag().IsEmpty());
	TestEqual(TEXT("Size in MB"), FBuildInfo::FormatSize(312400000), FString(TEXT("312 MB")));
	TestEqual(TEXT("Small size"), FBuildInfo::FormatSize(5300000), FString(TEXT("5.3 MB")));
	TestEqual(TEXT("Size in GB"), FBuildInfo::FormatSize(1240000000), FString(TEXT("1.24 GB")));
	TestTrue(TEXT("Unknown size hidden"), FBuildInfo::FormatSize(-1).IsEmpty());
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

	// Egg-shaped lake with 25% more area than the previous one (99 x 76 m radii, same shape), on a map smaller
	// than the 640 x 660 m one before that. Measure the real shorelines (polygons of shore points).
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
	Prev.LakeRadiusX = 99.f;
	Prev.LakeRadiusY = 76.f;
	const float Area = LakeArea(T);
	TestTrue(FString::Printf(TEXT("Lake has about 25%% more area than the previous one (%.0f vs %.0f m2)"), Area, LakeArea(Prev)),
		FMath::IsNearlyEqual(Area / LakeArea(Prev), 1.25f, 0.03f));
	const float East = T.ShorePoint(0.f).X;
	const float West = -T.ShorePoint(UE_PI).X;
	const float NorthSouth = T.ShorePoint(UE_HALF_PI).Y - T.ShorePoint(-UE_HALF_PI).Y;
	TestTrue(TEXT("Lake is egg-shaped: longer than wide"), (East + West) / NorthSouth > 1.2f && (East + West) / NorthSouth < 1.7f);
	TestTrue(TEXT("Lake is egg-shaped: one end broader"), FMath::Abs(East - West) / FMath::Max(East, West) > 0.1f);
	TestTrue(TEXT("Map is smaller than the 640 x 660 m one"), (2.f * T.HalfX) * (2.f * T.HalfY) < 0.85f * 640.f * 660.f);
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
	TestEqual(TEXT("Fog hides everything 7 m past the boundary"), FLakeTerrain::FogLayerDistance[FLakeTerrain::NumFogLayers - 1], 7.f);
	TestEqual(TEXT("Last fog sheet is solid"), FLakeTerrain::FogLayerOpacity[FLakeTerrain::NumFogLayers - 1], 1.f);
	float Seen = 1.f;
	for (int32 L = 0; L < FLakeTerrain::NumFogLayers; ++L)
	{
		TestTrue(TEXT("Fog sheets stand one behind the other"), L == 0 || FLakeTerrain::FogLayerDistance[L] > FLakeTerrain::FogLayerDistance[L - 1]);
		if (FLakeTerrain::FogLayerDistance[L] < 4.5f)
		{
			Seen *= 1.f - FLakeTerrain::FogLayerOpacity[L];
		}
	}
	TestTrue(TEXT("Trees 4.5 m into the fog are mostly hidden but still show"), Seen > 0.15f && Seen < 0.5f);
	TestTrue(TEXT("Thin fog first, getting thicker"), FLakeTerrain::FogLayerOpacity[0] <= 0.1f);
	for (int32 L = 1; L < FLakeTerrain::NumFogLayers; ++L)
	{
		TestTrue(TEXT("Each sheet hides more than the one before"), FLakeTerrain::FogLayerOpacity[L] > FLakeTerrain::FogLayerOpacity[L - 1]);
	}
	TestTrue(TEXT("Fog bank is taller than the trees"), FLakeTerrain::FogSolidMetres >= 15.f && FLakeTerrain::FogTopMetres > FLakeTerrain::FogSolidMetres);
	// Real 3D trees in the first metres of the fog, behind the first sheet's start but clear of the boundary;
	// the clump pictures stand behind them and in front of the solid sheet.
	TestTrue(TEXT("3D fog trees stand past the boundary"), FLakeTerrain::FogTreesFrom > 0.f && FLakeTerrain::FogTreesTo > FLakeTerrain::FogTreesFrom);
	TestTrue(TEXT("3D fog trees stand close together"), FLakeTerrain::FogTreeSpacingMax <= 3.5f);
	for (const float Row : FLakeTerrain::ClumpRows)
	{
		TestTrue(TEXT("Clump pictures stand behind the 3D trees"), Row > FLakeTerrain::FogTreesTo + 0.5f);
		TestTrue(TEXT("Clump pictures stand in front of the solid fog"), Row < FLakeTerrain::FogDepth - 0.3f);
	}
	TestTrue(TEXT("Clump pictures overlap along a row (their trees fill the middle half)"),
		FLakeTerrain::ClumpSpacingMax < FLakeTerrain::ClumpCardWidth * 0.5f);
	for (int32 i = 0; i < 180; ++i)
	{
		const float Theta = UE_TWO_PI * i / 180.f - UE_PI;
		const float Fog = T.BoundaryDistance(Theta) + FLakeTerrain::FogLayerDistance[0];
		const FVector2D P = T.PointAt(Theta, Fog);
		TestNearlyEqual(TEXT("PointAt lands at the asked shore distance"), T.ShoreDistance(P.X, P.Y), Fog, 0.05f);
		TestTrue(TEXT("Fog starts gradually a couple of metres before the invisible boundary"),
			T.DistanceInsideBoundary(P.X, P.Y) > 1.f && T.DistanceInsideBoundary(P.X, P.Y) < 3.f);
		TestTrue(TEXT("Fog is >= 30 m from the water"), Fog >= 30.f);
		const FVector2D Deep = T.PointAt(Theta, T.BoundaryDistance(Theta) + FLakeTerrain::FogDepth);
		TestTrue(TEXT("No hills poking out of the fog"), T.Height(Deep.X, Deep.Y) < 6.f);
		const FVector2D Far = T.PointAt(Theta, T.MaxShoreDistance(Theta));
		TestTrue(TEXT("Max shore distance ends on the terrain edge"),
			FMath::IsNearlyEqual(FMath::Max(FMath::Abs(Far.X) / T.HalfX, FMath::Abs(Far.Y) / T.HalfY), 1.f, 0.01f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeBigStonesTest, "AndroidGame2.Lake.BigStones", TestFlags)
bool FLakeBigStonesTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	const TArray<FVector2D> Stones = T.BigStones();
	TestTrue(TEXT("Stones near the house, across the lake and in a few spots"), Stones.Num() >= 5 + 4 + 9);
	const FLakeTerrain::FFrame Yard = T.YardFrame();
	const FVector2D H = FLakeTerrain::HouseLocal();
	int32 NearHouse = 0, FarSide = 0;
	const FVector2D Spawn = T.PlayerSpawnXY();
	for (const FVector2D& P : Stones)
	{
		TestTrue(TEXT("Stone on walkable land"), T.IsWalkable(P.X, P.Y) && T.DistanceInsideBoundary(P.X, P.Y) > 1.5f);
		float Theta = 0.f;
		const float S = T.ShoreDistance(P.X, P.Y, &Theta);
		TestTrue(TEXT("Stone off the footpath"), FMath::Abs(S - T.PathOffset(Theta)) > 2.5f);
		const FVector2D L = Yard.ToLocal(P);
		const bool bInHouse = FMath::Abs(L.X - H.X) < FLakeTerrain::HouseWidth * 0.5f + 1.5f && L.Y > H.Y - 1.5f && L.Y < H.Y + FLakeTerrain::HouseDepth + 1.5f;
		TestFalse(TEXT("Stone clear of the house"), bInHouse);
		TestFalse(TEXT("Stone clear of the door path"), FMath::Abs(L.X - H.X) < 2.f && L.Y < H.Y && L.Y > 0.f);
		NearHouse += FVector2D::Distance(L, FVector2D(H.X, H.Y + 4.f)) < 16.f ? 1 : 0;
		FarSide += FVector2D::Distance(P, Spawn) > 150.f ? 1 : 0;
	}
	TestTrue(TEXT("Some by the house"), NearHouse >= 4);
	TestTrue(TEXT("A group on the far side of the lake"), FarSide >= 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeBumpsTest, "AndroidGame2.Lake.BumpyGround", TestFlags)
bool FLakeBumpsTest::RunTest(const FString& Parameters)
{
	// The meadow is bumpy (height changes a few dm within a few metres), but gently enough to walk anywhere;
	// the yard stays flat.
	const FLakeTerrain T;
	float MaxBump = 0.f, MaxSlope = 0.f;
	for (int32 i = 0; i < 360; ++i)
	{
		const float Theta = UE_TWO_PI * i / 360.f - UE_PI;
		const float S = FMath::Min(T.ShoreWidth(Theta) * 0.6f, 25.f);
		const FVector2D P = T.PointAt(Theta, S);
		const FVector2D In = T.InlandNormal(P.X, P.Y);
		const FVector2D Along(-In.Y, In.X);
		// Height changes along the shore (no slope from the lake there): bumps.
		for (const float Step : { 1.5f, 3.f, 6.f })
		{
			const FVector2D Q = P + Along * Step;
			const float D = FMath::Abs(T.Height(Q.X, Q.Y) - T.Height(P.X, P.Y));
			MaxBump = FMath::Max(MaxBump, D);
			MaxSlope = FMath::Max(MaxSlope, D / Step);
		}
	}
	AddInfo(FString::Printf(TEXT("Biggest bump %.2f m, steepest %.0f%%"), MaxBump, MaxSlope * 100.f));
	TestTrue(TEXT("Meadow has bumps"), MaxBump > 0.25f);
	TestTrue(TEXT("Bumps stay walkable (< 30% slope)"), MaxSlope < 0.3f);
	const FLakeTerrain::FFrame Yard = T.YardFrame();
	const FVector2D A = Yard.ToWorld(0.f, 20.f), B = Yard.ToWorld(3.f, 20.f);
	TestTrue(TEXT("Yard stays flat"), FMath::Abs(T.Height(A.X, A.Y) - T.Height(B.X, B.Y)) < 0.05f);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStaminaTest, "AndroidGame2.Player.Energy", TestFlags)
bool FStaminaTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Running is twice the walk speed"), FStamina::RunSpeedFactor, 2.f);
	TestTrue(TEXT("High jump is twice the old jump's height (height ~ speed^2)"),
		FMath::IsNearlyEqual(FMath::Square(AFPSCharacter::HighJumpSpeed / 470.f) / AFPSCharacter::JumpGravity, 2.f, 0.01f));
	{
		FStamina S;
		S.ToggleRun();
		TestTrue(TEXT("RUN turns running on"), S.bRunning);
		TestEqual(TEXT("Running speed"), S.SpeedFactor(), 2.f);
		for (int32 i = 0; i < 95; ++i) { S.Tick(0.1f, true); }
		TestTrue(TEXT("Still running after 9.5 s"), S.bRunning && S.Energy > 0.f);
		for (int32 i = 0; i < 10; ++i) { S.Tick(0.1f, true); }
		TestFalse(TEXT("A full bar lasts 10 s of running, then running stops"), S.bRunning);
		TestEqual(TEXT("Back to walking"), S.SpeedFactor(), 1.f);
		S.ToggleRun();
		TestFalse(TEXT("Can't run with an empty bar"), S.bRunning);
		for (int32 i = 0; i < 200; ++i) { S.Tick(0.1f, false); }
		TestTrue(TEXT("Refills when resting"), S.Energy >= 1.f);
		S.ToggleRun();
		S.Tick(5.f, false);
		TestTrue(TEXT("Standing still while RUN is on costs nothing"), S.Energy >= 1.f && S.bRunning);
		S.ToggleRun();
		TestFalse(TEXT("RUN again turns it off"), S.bRunning);
	}
	{
		FStamina S;
		int32 High = 0;
		for (int32 i = 0; i < 12; ++i) { High += S.TryHighJump() ? 1 : 0; }
		TestEqual(TEXT("A full bar = 10 high jumps"), High, FStamina::JumpsPerBar);
		TestFalse(TEXT("Then only low jumps"), S.TryHighJump());
		S.Tick(0.5f, false);
		TestTrue(TEXT("No refill right after using energy"), S.Energy < 0.01f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTouchControlsTest, "AndroidGame2.Input.Touch", TestFlags)
bool FTouchControlsTest::RunTest(const FString& Parameters)
{
	FTouchControls T;
	{
		// A camera cutout: the buttons at that edge move inwards, and react where they are drawn.
		FTouchControls Plain, Cut;
		Plain.SetViewport(FVector2D(2400.f, 1080.f));
		Cut.SetViewport(FVector2D(2400.f, 1080.f), 100.f, 60.f);
		TestEqual(TEXT("180 clear of the cutout"), Cut.TurnCenter().X, Plain.TurnCenter().X + 100.0);
		TestEqual(TEXT("RUN clear of the right edge"), Cut.RunCenter().X, Plain.RunCenter().X - 60.0);
		TestEqual(TEXT("FIRE clear of the right edge"), Cut.FireCenter().X, Plain.FireCenter().X - 60.0);
		TestEqual(TEXT("TAKE stays in the middle"), Cut.TakeRect().GetCenter().X, 1200.0);
		Cut.TouchBegin(0, Cut.FireCenter());
		TestTrue(TEXT("FIRE reacts where it is drawn"), Cut.IsFireHeld());
	}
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
	T.TouchMove(1, FVector2D(1600.f - T.MaxLookStep() - 50.f, 350.f));
	TestEqual(TEXT("A jump across the screen in one frame doesn't turn the camera"), T.ConsumeLook(), FVector2D::ZeroVector);
	T.TouchMove(1, FVector2D(1600.f - T.MaxLookStep() - 30.f, 350.f));
	TestTrue(TEXT("... dragging on from there does"), T.ConsumeLook().X > 0.f);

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
	TestTrue(TEXT("A tap already over still jumps"), T.ConsumeJump());
	TestFalse(TEXT("... once"), T.ConsumeJump());
	T.TouchBegin(3, T.JumpCenter() + (T.FireCenter() - T.JumpCenter()).GetSafeNormal() * T.SmallButtonRadius() * 1.4f);
	TestTrue(TEXT("The edge of JUMP towards FIRE is JUMP"), T.ConsumeJump() && !T.IsFireHeld());
	T.TouchEnd(3);
	TestTrue(TEXT("JUMP stays out of FIRE's circle"), FVector2D::Distance(T.JumpCenter(), T.FireCenter()) > T.FireRadius() + T.SmallButtonRadius() * 1.5f);
	T.TouchEnd(0);
	TestEqual(TEXT("Stick released = no move"), T.GetMove(), FVector2D::ZeroVector);

	// SWAP (weapon) button: one switch per press, and it doesn't overlap the fire button.
	T.TouchBegin(4, T.SwitchCenter());
	TestTrue(TEXT("Swap press"), T.ConsumeSwitch());
	TestFalse(TEXT("Swap consumed"), T.ConsumeSwitch());
	TestFalse(TEXT("Swap is not fire"), T.IsFireHeld());
	T.TouchEnd(4);
	T.TouchBegin(5, T.AimCenter());
	TestTrue(TEXT("Aim press"), T.ConsumeAim());
	TestFalse(TEXT("Aim is not fire"), T.IsFireHeld());
	T.TouchEnd(5);
	TestTrue(TEXT("Aim clear of fire"), FVector2D::Distance(T.AimCenter(), T.FireCenter()) > T.FireRadius() * 1.25f + T.SmallButtonRadius() * 1.3f);
	// TAKE only while a pick-up is in reach; it's big.
	T.TouchBegin(6, T.TakeRect().GetCenter());
	TestFalse(TEXT("No TAKE without a pick-up"), T.ConsumeTake());
	T.TouchEnd(6);
	T.SetTakeAvailable(true);
	T.TouchBegin(6, T.TakeRect().GetCenter());
	TestTrue(TEXT("TAKE press"), T.ConsumeTake());
	T.TouchEnd(6);
	TestTrue(TEXT("TAKE is very big"), T.TakeRect().GetSize().Y >= 2.f * T.SmallButtonRadius() && T.TakeRect().GetSize().X >= 400.f);
	TestFalse(TEXT("TAKE clear of fire"), T.TakeRect().ExpandBy(T.FireRadius() * 1.25f).IsInsideOrOn(T.FireCenter()));
	T.SetTakeAvailable(false);
	TestTrue(TEXT("Swap clear of fire"), FVector2D::Distance(T.SwitchCenter(), T.FireCenter()) > T.FireRadius() * 1.25f + T.SmallButtonRadius() * 1.3f);

	// RUN toggle (left of R): one toggle per press, not a stick touch.
	T.TouchBegin(7, T.RunCenter());
	TestTrue(TEXT("Run press"), T.ConsumeRun());
	TestFalse(TEXT("Run consumed"), T.ConsumeRun());
	TestFalse(TEXT("Run is not the stick"), T.IsStickActive());
	T.TouchEnd(7);
	TestTrue(TEXT("The top row is below the weapon slots, money and score"), T.RunCenter().Y - T.SmallButtonRadius() > 250.f);

	// The group above FIRE: AIM beside SWAP, R above SWAP, RUN and DASH left and right of R; close, not overlapping.
	const FVector2D Swap = T.SwitchCenter(), Rel = T.ReloadCenter();
	TestTrue(TEXT("AIM left of SWAP"), T.AimCenter().Y == Swap.Y && T.AimCenter().X < Swap.X);
	TestTrue(TEXT("R above SWAP"), Rel.X == Swap.X && Rel.Y < Swap.Y);
	TestTrue(TEXT("RUN | R | DASH"), T.RunCenter().Y == Rel.Y && T.DashCenter().Y == Rel.Y && T.RunCenter().X < Rel.X && Rel.X < T.DashCenter().X);
	TestTrue(TEXT("Very close, not touching"), T.GroupStep() > 2.f * T.SmallButtonRadius() && T.GroupStep() < 2.3f * T.SmallButtonRadius());
	TestTrue(TEXT("DASH on the screen"), T.DashCenter().X + T.SmallButtonRadius() < 2400.f);
	// Between two buttons the nearer one gets the finger.
	T.TouchBegin(7, Swap + (Rel - Swap) * 0.55f);
	TestTrue(TEXT("Nearer to R: R, not SWAP"), T.ConsumeReload() && !T.ConsumeSwitch());
	T.TouchEnd(7);
	T.TouchBegin(7, Swap + (T.AimCenter() - Swap) * 0.45f);
	TestTrue(TEXT("Nearer to SWAP: SWAP, not AIM"), T.ConsumeSwitch() && !T.ConsumeAim());
	T.TouchEnd(7);

	// GRENADE: only in multiplayer, clear of its neighbours.
	T.TouchBegin(8, T.GrenadeCenter());
	TestFalse(TEXT("No GRENADE elsewhere"), T.ConsumeGrenade());
	T.TouchEnd(8);
	T.SetGrenadeAvailable(true);
	T.TouchBegin(8, T.GrenadeCenter());
	TestTrue(TEXT("Grenade press, once"), T.ConsumeGrenade() && !T.ConsumeGrenade());
	T.TouchEnd(8);
	T.SetGrenadeAvailable(false);
	TestTrue(TEXT("Grenade clear of FIRE and JUMP"), FVector2D::Distance(T.GrenadeCenter(), T.FireCenter()) > T.FireRadius() * 1.25f + T.SmallButtonRadius() * 1.3f
		&& FVector2D::Distance(T.GrenadeCenter(), T.JumpCenter()) > T.SmallButtonRadius() * 2.8f);

	// DASH: only for those who have it; clear of its neighbours.
	T.TouchBegin(8, T.DashCenter());
	TestFalse(TEXT("No DASH without the item"), T.ConsumeDash());
	T.TouchEnd(8);
	T.SetDashAvailable(true);
	T.TouchBegin(8, T.DashCenter());
	TestTrue(TEXT("Dash press"), T.ConsumeDash());
	TestFalse(TEXT("Dash consumed"), T.ConsumeDash());
	TestFalse(TEXT("Dash is not the stick"), T.IsStickActive());
	T.TouchEnd(8);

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
	TestEqual(TEXT("The gun starts from up"), R.Lowered(), 0.f);
	TestEqual(TEXT("The bar starts empty"), R.ReloadShare(), 0.f);
	{
		FRifleState Half = R;
		Half.Tick(R.ReloadTime * 0.5f);
		TestEqual(TEXT("Out of sight half way"), Half.Lowered(), 1.f);
		TestTrue(TEXT("Bar half full"), FMath::IsNearlyEqual(Half.ReloadShare(), 0.5f, 0.01f));
		TestFalse(TEXT("No shooting while reloading"), Half.TryFire() || Half.CanFireNow());
		Half.Tick(R.ReloadTime * 0.49f);
		TestTrue(TEXT("Nearly up again at the end"), Half.Lowered() > 0.f && Half.Lowered() < 0.05f);
	}
	R.Tick(R.ReloadTime + 0.01f);
	TestEqual(TEXT("Reload refills"), R.Ammo, R.MagazineSize);
	TestEqual(TEXT("Up again"), R.Lowered(), 0.f);
	TestTrue(TEXT("No bar, can fire again"), R.ReloadShare() == 0.f && R.CanFireNow());
	TestFalse(TEXT("No reload when full"), R.StartReload());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponsTest, "AndroidGame2.Player.Weapons", TestFlags)
bool FWeaponsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("At most 4 weapons carried"), FArsenal::MaxWeapons, 4);
	TestTrue(TEXT("Player walks faster than the spear creature runs"), AFPSCharacter::WalkSpeed > FCreatureBrain::ChaseSpeed);

	FArsenal A;
	TestTrue(TEXT("Starts with the pistol"), A.GetCurrent() == EWeapon::Pistol);
	TestFalse(TEXT("Sniper not carried at the start"), A.Has(EWeapon::Sniper));
	TestEqual(TEXT("Pistol magazine from its spec"), A.State().MagazineSize, 12);
	A.State().TryFire();
	A.SwitchNext();
	TestTrue(TEXT("Second weapon: shock gun"), A.GetCurrent() == EWeapon::Shock);
	TestFalse(TEXT("Can't fire while bringing it up"), A.State().TryFire());
	A.Tick(FArsenal::SwitchTime + 0.01f);
	TestTrue(TEXT("Fires after the switch"), A.State().TryFire());
	A.SwitchNext();
	TestTrue(TEXT("Third: shotgun"), A.GetCurrent() == EWeapon::Shotgun);
	A.SwitchNext();
	TestTrue(TEXT("Fourth: knife"), A.GetCurrent() == EWeapon::Knife);
	A.SwitchNext();
	TestTrue(TEXT("Wraps to the pistol"), A.GetCurrent() == EWeapon::Pistol);
	TestEqual(TEXT("Each weapon keeps its own ammo"), A.State().Ammo, 11);

	// Shock gun hits a wide cone; shotgun fires a spread of pellets; knife is short-range melee without ammo.
	const FWeaponSpec& Shock = FWeaponSpec::Get(EWeapon::Shock);
	TestTrue(TEXT("Shock is a wide cone"), Shock.IsCone() && Shock.ConeHalfAngleDegrees >= 10.f);
	TestTrue(TEXT("Shock streams while FIRE is held"), Shock.FireInterval <= 0.12f && Shock.MagazineSize >= 40);
	TestTrue(TEXT("Shock stream does about the old damage per second"), FMath::IsNearlyEqual(Shock.Damage / Shock.FireInterval, 34.f / 0.55f, 15.f));
	for (const EWeapon W : { EWeapon::Pistol, EWeapon::Shock, EWeapon::Shotgun, EWeapon::Knife, EWeapon::Sniper, EWeapon::Rifle, EWeapon::Laser, EWeapon::MachineGun })
	{
		TestTrue(FString::Printf(TEXT("%s can auto fire"), FWeaponSpec::Get(W).Name), FWeaponSpec::Get(W).CanAutoFire());
	}
	for (const EWeapon W : { EWeapon::Blaster, EWeapon::WallGun, EWeapon::Rocket, EWeapon::C4, EWeapon::Grenade, EWeapon::Dynamite })
	{
		TestFalse(FString::Printf(TEXT("%s never auto fires"), FWeaponSpec::Get(W).Name), FWeaponSpec::Get(W).CanAutoFire());
	}
	TestEqual(TEXT("Knife auto fires only within reach"), FWeaponSpec::Get(EWeapon::Knife).AutoFireRangeCm(), FWeaponSpec::Get(EWeapon::Knife).RangeCm);
	const FWeaponSpec& Shotgun = FWeaponSpec::Get(EWeapon::Shotgun);
	TestTrue(TEXT("Shotgun pellets spread"), Shotgun.Pellets > 1 && Shotgun.SpreadDegrees > 0.f);
	TestTrue(TEXT("Shotgun out-damages a pistol shot up close"), Shotgun.Pellets * Shotgun.Damage > FWeaponSpec::Get(EWeapon::Pistol).Damage * 2.f);
	const FWeaponSpec& Knife = FWeaponSpec::Get(EWeapon::Knife);
	TestTrue(TEXT("Knife is melee"), Knife.IsMelee() && Knife.RangeCm < 400.f);
	TestFalse(TEXT("Knife can't aim"), Knife.CanAim());
	const FWeaponSpec& Sniper = FWeaponSpec::Get(EWeapon::Sniper);
	TestTrue(TEXT("Sniper aims through a scope with strong zoom"), Sniper.bScope && Sniper.AimFov <= 25.f);
	TestTrue(TEXT("Sniper one-shots a creature (100 hp)"), Sniper.Damage >= 100.f);
	const FWeaponSpec& Rifle = FWeaponSpec::Get(EWeapon::Rifle);
	TestNearlyEqual(TEXT("Rifle: 40% less damage than the sniper"), Rifle.Damage, Sniper.Damage * 0.6f, 0.1f);
	TestTrue(TEXT("Rifle: more bullets in the magazine"), Rifle.MagazineSize > Sniper.MagazineSize);
	TestTrue(TEXT("Guns can aim"), FWeaponSpec::Get(EWeapon::Pistol).CanAim() && Shotgun.CanAim() && Shock.CanAim());

	A.SelectSlot(3);
	A.Tick(1.f);
	for (int32 i = 0; i < 50; ++i)
	{
		A.Tick(Knife.FireInterval);
		TestTrue(TEXT("Knife never runs dry"), A.State().TryFire());
	}
	TestFalse(TEXT("Knife has no reload"), A.State().StartReload());

	// Switching away cancels a reload.
	A.SelectSlot(2);
	A.Tick(1.f);
	A.State().TryFire();
	TestTrue(TEXT("Shotgun reloads"), A.State().StartReload());
	A.SelectSlot(0);
	TestFalse(TEXT("Reload cancelled by switching"), A.StateOfSlot(2).IsReloading());

	// Taking the sniper off the ground replaces the weapon in hand (still 4 carried) and returns the dropped one.
	A.SelectSlot(1);
	const EWeapon Dropped = A.TakeWeapon(EWeapon::Sniper);
	TestTrue(TEXT("Shock gun dropped"), Dropped == EWeapon::Shock);
	TestTrue(TEXT("Sniper now in hand"), A.GetCurrent() == EWeapon::Sniper && A.GetSlot() == 1);
	TestFalse(TEXT("Shock gun no longer carried"), A.Has(EWeapon::Shock));
	TestEqual(TEXT("Sniper fully loaded"), A.State().Ammo, Sniper.MagazineSize);
	TestTrue(TEXT("Other slots untouched"), A.GetWeaponInSlot(0) == EWeapon::Pistol && A.GetWeaponInSlot(2) == EWeapon::Shotgun && A.GetWeaponInSlot(3) == EWeapon::Knife);

	// Blaster: explosive, and throws the shooter ~5 m away from the aim (straight up when aiming down).
	const FWeaponSpec& Blaster = FWeaponSpec::Get(EWeapon::Blaster);
	TestTrue(TEXT("Blaster explodes"), Blaster.BlastRadiusCm > 200.f && Blaster.BlastDamage > 0.f && Blaster.Damage >= 100.f);
	const FVector Up = Blaster.KnockbackVelocity(FVector(0, 0, -1));
	const float Height = FMath::Square(Up.Z) / (2.f * 980.f);
	TestTrue(TEXT("Aiming down launches ~5 m up"), Up.Z > 0.f && Height > 400.f && Height < 650.f);
	const FVector Back = Blaster.KnockbackVelocity(FVector(1, 0, 0));
	TestTrue(TEXT("Aiming ahead throws backwards and a bit up"), Back.X < -800.f && Back.Z > 0.f);
	const float Flight = 2.f * Back.Z / 980.f;
	TestTrue(TEXT("... about 5 m back"), -Back.X * Flight > 400.f && -Back.X * Flight < 800.f);
	TestTrue(TEXT("Other guns don't kick you around"), FWeaponSpec::Get(EWeapon::Pistol).KnockbackVelocity(FVector(1, 0, 0)).IsZero());

	// The TAKE button appears only close to the weapon.
	TestTrue(TEXT("In reach next to it"), PickupRules::InReach(FVector(100, 0, 90), FVector::ZeroVector));
	TestFalse(TEXT("Out of reach 5 m away"), PickupRules::InReach(FVector(500, 0, 90), FVector::ZeroVector));

	// Money.
	TestEqual(TEXT("100 EUR per creature"), Rewards::EurosPerKill, 100);
	TestEqual(TEXT("Small-winged flyer (200 HP) = 100 EUR"), Rewards::EurosForKill(200.f), 100);
	TestEqual(TEXT("Big-winged flyer (375 HP) = 188 EUR"), Rewards::EurosForKill(375.f), 188);
	TestEqual(TEXT("Assist = kill - 50"), Rewards::Payout(375.f, false, true), 138);
	TestEqual(TEXT("Not touched, not killed = 0"), Rewards::Payout(375.f, false, false), 0);
	TestEqual(TEXT("Killing blow = full"), Rewards::Payout(200.f, true, true), 100);
	TestEqual(TEXT("Assist never negative"), Rewards::Payout(40.f, false, true), 0);
	return true;
}

// ------------------------------------------------------------------ enemies

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnRulesTest, "AndroidGame2.Enemy.Spawning", TestFlags)
bool FSpawnRulesTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	const FVector2D Player = T.PlayerSpawnXY();
	FRandomStream Rng(42);
	int32 Found = 0;
	for (int32 i = 0; i < 40; ++i)
	{
		SpawnRules::FWoodsEntry E;
		if (SpawnRules::ChooseAcrossEntry(T, Rng, E))
		{
			++Found;
			const FVector2D P = E.From;
			TestTrue(TEXT("Spawn is behind the solid fog"), T.DistanceInsideBoundary(P.X, P.Y) < -FLakeTerrain::FogDepth);
			TestTrue(TEXT("Comes out on the grass"), T.IsWalkable(E.Entry.X, E.Entry.Y) && T.DistanceInsideBoundary(E.Entry.X, E.Entry.Y) > 2.f);
			TestTrue(TEXT("Spawn is far from the player"), FVector2D::Distance(P, Player) > SpawnRules::MinDistance);
		}
	}
	TestTrue(TEXT("Spawn points are found"), Found > 30);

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
	TestEqual(TEXT("... walking"), B.MoveSpeed(), FCreatureBrain::WalkSpeed);
	{
		// What makes it run: seeing the player within 70 m, being hurt, or something close by (Alert).
		FCreatureBrain Sees, Hurt, Hears;
		FCreatureBrain::FInput Far;
		Far.bLineOfSight = true;
		Far.DistanceToPlayer = 7100.f;
		Sees.Update(0.1f, Far);
		TestFalse(TEXT("Seen from 71 m: still walks"), Sees.IsRunning());
		Far.DistanceToPlayer = 6900.f;
		Sees.Update(0.1f, Far);
		TestTrue(TEXT("Seen from 69 m: runs, not throwing yet"), Sees.IsRunning() && Sees.State == EState::Approach);
		Far.bLineOfSight = false;
		Sees.Update(0.1f, Far);
		TestEqual(TEXT("Goes on running out of sight"), Sees.MoveSpeed(), FCreatureBrain::ChaseSpeed);
		Hurt.OnHurt();
		Hears.Alert();
		TestTrue(TEXT("Hurt or alerted: runs"), Hurt.IsRunning() && Hears.IsRunning());
	}
	TestTrue(TEXT("Runs faster than it walks"), FCreatureBrain::ChaseSpeed > FCreatureBrain::WalkSpeed);
	TestEqual(TEXT("Body twice as thick as the slim original"), AEnemyCreature::BodyThickness, 2.f);

	// In range and visible: wind up, then throw exactly once.
	In.DistanceToPlayer = 1500.f;
	In.bLineOfSight = true;
	B.Update(0.1f, In);
	TestEqual(TEXT("Winds up the throw"), B.State, EState::ThrowWindup);
	TestTrue(TEXT("Stands still while winding up the throw"), !B.Update(0.01f, In).bMove && B.IsAttacking());
	int32 Throws = 0;
	for (int32 i = 0; i < 40; ++i)
	{
		Throws += B.Update(0.1f, In).bReleaseThrow ? 1 : 0;
	}
	TestEqual(TEXT("Throws one spear"), Throws, 1);
	TestFalse(TEXT("Throw spear is gone"), B.bHasThrowSpear);
	TestEqual(TEXT("Then charges with the second spear"), B.State, EState::Chase);

	// Close in: a slow stab every 1.4 s that one sees coming, standing still.
	In.DistanceToPlayer = 150.f;
	auto Stabs = [&In](FCreatureBrain& Who, float Seconds, bool& bAlwaysMoving, bool& bEverMoving)
	{
		int32 Hits = 0;
		bAlwaysMoving = true;
		bEverMoving = false;
		for (int32 i = 0; i < FMath::RoundToInt(Seconds * 100.f); ++i)
		{
			const FCreatureBrain::FOutput Out = Who.Update(0.01f, In);
			Hits += Out.bStabHit ? 1 : 0;
			bAlwaysMoving &= Out.bMove;
			bEverMoving |= Out.bMove && Who.IsAttacking();
		}
		return Hits;
	};
	bool bAlways = false, bEver = false;
	int32 Hits = Stabs(B, 7.f, bAlways, bEver);
	TestTrue(FString::Printf(TEXT("Stabs every 1.4 s (%d in 7 s)"), Hits), Hits >= 4 && Hits <= 5);
	TestFalse(TEXT("Stands still while it stabs"), bEver);
	TestNearlyEqual(TEXT("Stab cycle"), B.StabWindup + B.StabTime + B.RecoverTime, 1.4f, 0.001f);
	TestNearlyEqual(TEXT("Throw + draw"), B.ThrowWindup + B.DrawTime, 1.65f, 0.001f);
	// A brute: the same slow attacks, but it walks on meanwhile.
	FCreatureBrain Brute = B;
	Brute.AttackMoveSpeed = FCreatureBrain::WalkSpeed;
	Hits = Stabs(Brute, 7.f, bAlways, bEver);
	TestTrue(TEXT("Brute: as slow, always walking"), Hits >= 4 && Hits <= 5 && bAlways && !Brute.IsRunning());
	// The runner: three times as many, at a run.
	FCreatureBrain Quick = B;
	Quick.MakeQuick();
	Hits = Stabs(Quick, 7.f, bAlways, bEver);
	TestTrue(FString::Printf(TEXT("Runner: 3x as many (%d in 7 s), never stopping"), Hits), Hits >= 14 && Hits <= 16 && bAlways && Quick.IsRunning());

	In.bPlayerAlive = false;
	B.Update(0.1f, In);
	TestEqual(TEXT("Stops when the player is dead"), B.State, EState::Idle);
	// Multiplayer: the target it was after fell, the other player still stands: back at them.
	In.bPlayerAlive = true;
	const FCreatureBrain::FOutput Again = B.Update(0.1f, In);
	TestTrue(TEXT("Goes for a living target again"), B.State != EState::Idle && (Again.bMove || B.IsAttacking()));
	return true;
}

static float AngleOfYard(const FLakeTerrain& T) { return EnemyNav::AngleOf(T, T.PlayerSpawnXY()); }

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

	// Somebody in the lake: round it on land first, in only from the nearest shore; allies never go in.
	const FVector2D Wet = T.PointAt(AngleOfYard(T), -15.f);
	TestTrue(TEXT("In the lake"), T.IsUnderWater(Wet.X, Wet.Y));
	P = Far;
	float DryWay = 0.f, WetWay = 0.f;
	for (int32 Step = 0; Step < 400 && FVector2D::Distance(P, Wet) > 1.f; ++Step)
	{
		TestTrue(TEXT("Same way as before while on land"), T.IsUnderWater(P.X, P.Y) || EnemyNav::NextWaypoint(T, P, Wet, true) == Wet
			|| EnemyNav::NextWaypoint(T, P, Wet, true) == EnemyNav::NextWaypoint(T, P, Wet));
		const FVector2D D = (EnemyNav::NextWaypoint(T, P, Wet, true) - P).GetClampedToMaxSize(5.f);
		P += D;
		(T.IsUnderWater(P.X, P.Y) ? WetWay : DryWay) += D.Size();
	}
	TestTrue(FString::Printf(TEXT("Gets to somebody in the lake (%.0f m on land, %.0f m in water)"), DryWay, WetWay), FVector2D::Distance(P, Wet) <= 1.f && DryWay > 100.f && WetWay < 40.f);
	const FVector2D Stay = EnemyNav::NextWaypoint(T, T.PlayerSpawnXY(), Wet);
	TestFalse(TEXT("Not without bMayWade"), T.IsUnderWater(Stay.X, Stay.Y));
	return true;
}

#endif
