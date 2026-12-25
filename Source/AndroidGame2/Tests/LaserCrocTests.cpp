#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Audio/SoundSynth.h"
#include "Game/DayCycle.h"
#include "Game/LakeSave.h"
#include "Game/Rewards.h"
#include "Game/Shop.h"
#include "Player/ShotEffects.h"
#include "Player/Weapons.h"
#include "World/Crocodile.h"
#include "World/LakeTerrain.h"
#include "World/LandmineRules.h"

namespace LaserCrocTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrocodileTest, "AndroidGame2.World.Crocodile", LaserCrocTestsLocal::Flags)
bool FCrocodileTest::RunTest(const FString& Parameters)
{
	using namespace CrocodileRules;
	TestFalse(TEXT("ankle deep (20 cm): safe"), InReach(true, 20.f));
	TestFalse(TEXT("34 cm: safe"), InReach(true, 34.f));
	TestTrue(TEXT("35 cm: it strikes"), InReach(true, 35.f));
	TestTrue(TEXT("swimming (1.35 m): it strikes"), InReach(true, 135.f));
	TestFalse(TEXT("not over the lake (a puddle, the house): never"), InReach(false, 200.f));
	// It strikes on the very first frame in reach: no warning, nothing to dodge.
	FWatch Watch;
	TestFalse(TEXT("dry: nothing"), Watch.Tick(1.f / 60.f, false));
	TestTrue(TEXT("first frame deep enough: strike"), Watch.Tick(1.f / 60.f, true));
	TestFalse(TEXT("not twice in a row"), Watch.Tick(1.f / 60.f, true));
	TestTrue(TEXT("again after the re-arm time (invincible players only)"), Watch.Tick(RearmSeconds, true));
	// The strike: jaws open while it bursts out, shut at the kill; out of the water at the snap, gone at the end.
	TestTrue(TEXT("jaws open while bursting out"), JawDeg(0.f) > 30.f);
	TestEqual(TEXT("jaws shut at the snap"), JawDeg(SnapSeconds), 0.f);
	TestEqual(TEXT("fully out at the snap"), Rise(SnapSeconds), 1.f);
	TestEqual(TEXT("back under at the end"), Rise(LifeSeconds), 0.f);
	TestTrue(TEXT("the kill comes fast"), SnapSeconds < 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLandmineTest, "AndroidGame2.World.Landmine", LaserCrocTestsLocal::Flags)
bool FLandmineTest::RunTest(const FString& Parameters)
{
	using namespace LandmineRules;
	TestFalse(TEXT("neither pier nor house roof: safe"), ShouldDetonate(false, false));
	TestTrue(TEXT("on pier: detonates"), ShouldDetonate(true, false));
	TestTrue(TEXT("on brick house roof: detonates"), ShouldDetonate(false, true));

	const FLakeTerrain T;
	// Wooden pier (bridge) triggers landmine, not crocodile.
	{
		const FVector2D Shore = T.ShorePoint(T.YardAngle + FLakeTerrain::PierAngleOffset);
		const FVector2D In = T.InlandNormal(Shore.X, Shore.Y);
		const FVector2D Along(In.Y, -In.X);
		TestFalse(TEXT("grass inland of the pier: safe"), T.IsOnPier(Shore + In * 4.5f));
		TestFalse(TEXT("beside the pier: safe"), T.IsOnPier(Shore + Along * 3.f));
		TestTrue(TEXT("stepping onto the start of the pier: landmine triggers"), T.IsOnPier(Shore + In * 2.0f));
		TestTrue(TEXT("middle of the pier over the lake: landmine triggers"), T.IsOnPier(Shore - In * 6.f));
		TestTrue(TEXT("far tip of the pier: landmine triggers"), T.IsOnPier(Shore - In * 14.5f));
	}

	// Brick house roof triggers landmine; ground, 2nd-floor balcony and wooden chicken hut stay safe.
	{
		const FLakeTerrain::FFrame Yard = T.YardFrame();
		const FVector2D HouseL = FLakeTerrain::HouseLocal();
		const float BaseZ = T.HouseBaseZ();
		auto HousePos = [&](float LX, float LY, float LZ)
		{
			const FVector2D XY = Yard.ToWorld(HouseL.X + LX, HouseL.Y + LY);
			return FVector(XY.X, XY.Y, BaseZ + LZ);
		};
		TestFalse(TEXT("yard in front of brick house: safe"), T.IsOnHouseRoof(HousePos(0.f, -4.f, 0.f)));
		TestFalse(TEXT("brick house ground porch: safe"), T.IsOnHouseRoof(HousePos(0.f, -1.f, 0.46f)));
		TestFalse(TEXT("brick house 2nd-floor balcony: safe"), T.IsOnHouseRoof(HousePos(0.f, -1.f, 3.56f)));
		TestFalse(TEXT("beside brick house at roof height: safe"), T.IsOnHouseRoof(HousePos(7.5f, 4.f, 7.5f)));
		TestTrue(TEXT("brick house main roof eave: landmine triggers"), T.IsOnHouseRoof(HousePos(0.f, 0.2f, 6.25f)));
		TestTrue(TEXT("brick house main roof ridge: landmine triggers"), T.IsOnHouseRoof(HousePos(0.f, 4.f, 9.6f)));
		TestTrue(TEXT("brick house front portico roof: landmine triggers"), T.IsOnHouseRoof(HousePos(0.f, -1.5f, 6.8f)));

		// Wooden chicken hut across the lake is NOT mined.
		const FLakeTerrain::FFrame Hut = T.HutFrame();
		TestFalse(TEXT("wooden chicken hut roof: safe"), T.IsOnHouseRoof(FVector(Hut.Origin.X, Hut.Origin.Y, BaseZ + 18.f)));

		// Other game modes never trigger Lake house roof mines.
		TestFalse(TEXT("arena mode: safe"), FLakeTerrain::MakeArena(60.f).IsOnHouseRoof(HousePos(0.f, 4.f, 8.f)));
		TestFalse(TEXT("castle mode: safe"), FLakeTerrain::MakeCastle().IsOnHouseRoof(HousePos(0.f, 4.f, 8.f)));
		TestFalse(TEXT("ruins mode: safe"), FLakeTerrain::MakeRuins().IsOnHouseRoof(HousePos(0.f, 4.f, 8.f)));
	}

	// The blast is seen from inside: every ring's fire keeps clear of the player's eyes, and all of it can burn at once.
	for (const FFireRing& Ring : FireRings)
	{
		TestTrue(TEXT("fire ring clear of the player"), Ring.DistanceCm - Ring.RadiusCm * 1.3f > 100.f);
		TestTrue(TEXT("fire ring closes round the player"), Ring.Count * Ring.RadiusCm * 2.f > Ring.DistanceCm * 2.f);
	}

	TestTrue(TEXT("fire: big at once, gone at the end"), FireSize(0.15f) > 0.9f && FireSize(0.5f) > 0.9f && FireSize(1.f) == 0.f);
	TestTrue(TEXT("fire: bright first, black smoke last"), FireColor(0.f).R > 3.f && FireColor(0.3f).R > 1.f && FireColor(0.9f).R < 0.05f);

	// Watch: detonates immediately on entry, doesn't spam, re-arms after cooldown (for invincible players).
	FWatch Watch;
	TestFalse(TEXT("safe ground: nothing"), Watch.Tick(1.f / 60.f, false));
	TestTrue(TEXT("first frame on mine: explodes"), Watch.Tick(1.f / 60.f, true));
	TestFalse(TEXT("not twice in a row"), Watch.Tick(1.f / 60.f, true));
	TestTrue(TEXT("re-arms after cooldown"), Watch.Tick(RearmSeconds, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLaserGunTest, "AndroidGame2.Weapons.LaserGun", LaserCrocTestsLocal::Flags)
bool FLaserGunTest::RunTest(const FString& Parameters)
{
	const FWeaponSpec& Laser = FWeaponSpec::Get(EWeapon::Laser);
	TestEqual(TEXT("laser gun: 240 damage"), Laser.Damage, 240.f);
	TestTrue(TEXT("laser gun: a gun that aims, hitscan, no blast"), !Laser.IsMelee() && Laser.CanAim() && !Laser.IsProjectile() && Laser.BlastRadiusCm == 0.f);
	TestTrue(TEXT("laser gun: in the shop for 40000"), Shop::BuyList().Contains(EWeapon::Laser) && Shop::BuyPrice(EWeapon::Laser) == 40000);
	TestTrue(TEXT("beam: full at once, gone after its life"), ShotFx::LaserBeamThickness(0.f) > 0.f && ShotFx::LaserBeamThickness(ShotFx::LaserBeamLife) == 0.f);
	// Sounds: the laser has the pistol's old cartoon "pew", the pistol a serious, longer, punchier report.
	const TArray<int16> Pew = SoundSynth::GunShot(EWeapon::Laser);
	const TArray<int16> Bang = SoundSynth::GunShot(EWeapon::Pistol);
	TestEqual(TEXT("laser: the old 0.2 s pew"), Pew.Num(), int32(0.2f * SoundSynth::SampleRate));
	TestTrue(TEXT("pistol: a new, longer sound"), Bang.Num() > Pew.Num());
	TestTrue(TEXT("pistol: loud"), SoundSynth::Peak(Bang) > 25000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOldSaveSlotsTest, "AndroidGame2.Game.OldSaveSlots", LaserCrocTestsLocal::Flags)
bool FOldSaveSlotsTest::RunTest(const FString& Parameters)
{
	// A save from before the laser gun: 12 weapons, an empty slot written as 12 (the old weapon count).
	FLakeSaveEntry Old;
	Old.Slots = { uint8(EWeapon::Pistol), 12, 12, 12 };
	Old.Ammo = { 12, 0, 0, 0 };
	Old.Reserve = { 100, 0, 0, 0 };
	Old.Upgrades.Init(0, 12 * int32(EUpgrade::Count));
	FArsenal A = FArsenal::Empty();
	Old.RestoreArsenal(A);
	TestTrue(TEXT("old empty slots stay empty (not laser guns)"), A.GetWeaponInSlot(0) == EWeapon::Pistol && !A.Has(EWeapon::Laser) && A.NumCarried() == 1);

	// New saves round-trip a laser gun and empty slots.
	FArsenal B = FArsenal::Empty();
	B.TakeWeapon(EWeapon::Laser);
	FLakeSaveEntry New;
	New.StoreArsenal(B);
	FArsenal C = FArsenal::Empty();
	New.RestoreArsenal(C);
	TestTrue(TEXT("laser gun saved and loaded"), C.Has(EWeapon::Laser) && C.NumCarried() == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKillPopupTest, "AndroidGame2.Game.KillPopup", LaserCrocTestsLocal::Flags)
bool FKillPopupTest::RunTest(const FString& Parameters)
{
	Rewards::FKillPopup P;
	P.Euros = Rewards::EurosPerKill;
	TestEqual(TEXT("reads +100 \u20AC"), P.Label(), FString(TEXT("+100 \u20AC")));
	TestTrue(TEXT("starts solid, on the spot"), P.Alpha() == 1.f && P.Rise() == 0.f);
	P.Age = Rewards::FKillPopup::Life * 0.9f;
	TestTrue(TEXT("rises and fades"), P.Rise() > 100.f && P.Alpha() < 0.5f && !P.IsDone());
	P.Age = Rewards::FKillPopup::Life;
	TestTrue(TEXT("then gone"), P.IsDone());
	TestFalse(TEXT("no HEADSHOT by default"), P.bHeadshot);
	TestEqual(TEXT("headshots do 2.5x damage"), Rewards::HeadshotMultiplier, 2.5f);
	TestEqual(TEXT("headshot kills say so"), FString(Rewards::FKillPopup::HeadshotLabel()), FString(TEXT("HEADSHOT!")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHighscoreTest, "AndroidGame2.Game.Highscore", LaserCrocTestsLocal::Flags)
bool FHighscoreTest::RunTest(const FString& Parameters)
{
	FHighscore H;
	TestFalse(TEXT("none at first"), H.IsSet());
	TestTrue(TEXT("the first euros earned set it"), H.Offer(800, 1) && H.Score == 800 && H.Level == 1);
	TestTrue(TEXT("a higher score beats it (even if that game died early)"), H.Offer(2500, 3) && H.Score == 2500 && H.Level == 3);
	TestFalse(TEXT("a lower score doesn't, whatever the level"), H.Offer(2000, 9));
	TestFalse(TEXT("an equal score doesn't"), H.Offer(2500, 4));
	TestTrue(TEXT("kept"), H.Score == 2500 && H.Level == 3);
	return true;
}

#endif
