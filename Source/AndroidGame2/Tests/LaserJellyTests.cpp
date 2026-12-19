#include "Misc/AutomationTest.h"
#include "Audio/SoundSynth.h"
#include "Game/DayCycle.h"
#include "Game/LakeSave.h"
#include "Game/Rewards.h"
#include "Game/Shop.h"
#include "Player/ShotEffects.h"
#include "Player/Weapons.h"
#include "World/Jellyfish.h"

namespace LaserJellyTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJellyfishTest, "AndroidGame2.World.Jellyfish", LaserJellyTestsLocal::Flags)
bool FJellyfishTest::RunTest(const FString& Parameters)
{
	using namespace JellyfishRules;
	// Simulate a player standing in the lake at 60 fps: dead in about 5 seconds, whatever the max health.
	for (const float MaxHealth : { 240.f, 740.f })
	{
		FSting Sting;
		float Health = MaxHealth, Seconds = 0.f;
		while (Health > 0.f && Seconds < 60.f)
		{
			Health -= Sting.Tick(1.f / 60.f, true, MaxHealth);
			Seconds += 1.f / 60.f;
		}
		TestTrue(FString::Printf(TEXT("%.0f health: dead in ~5 s (%.2f s)"), MaxHealth, Seconds), Seconds > 4.8f && Seconds < 5.2f);
	}
	FSting Out;
	TestEqual(TEXT("out of the water: no stings"), Out.Tick(10.f, false, 240.f), 0.f);
	FSting Dip;
	Dip.Tick(0.2f, true, 240.f);
	Dip.Tick(0.1f, false, 240.f);
	TestEqual(TEXT("stepping out resets the clock"), Dip.Tick(0.2f, true, 240.f), 0.f);
	TestTrue(TEXT("a swimmer (feet 1.35 m deep) is stung"), 135.f > StingDepthCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLaserGunTest, "AndroidGame2.Weapons.LaserGun", LaserJellyTestsLocal::Flags)
bool FLaserGunTest::RunTest(const FString& Parameters)
{
	const FWeaponSpec& Laser = FWeaponSpec::Get(EWeapon::Laser);
	TestEqual(TEXT("laser gun: 240 damage"), Laser.Damage, 240.f);
	TestTrue(TEXT("laser gun: a gun that aims, hitscan, no blast"), !Laser.IsMelee() && Laser.CanAim() && !Laser.IsProjectile() && Laser.BlastRadiusCm == 0.f);
	TestTrue(TEXT("laser gun: in the shop for 2000"), Shop::BuyList().Contains(EWeapon::Laser) && Shop::BuyPrice(EWeapon::Laser) == 2000);
	TestTrue(TEXT("beam: full at once, gone after its life"), ShotFx::LaserBeamThickness(0.f) > 0.f && ShotFx::LaserBeamThickness(ShotFx::LaserBeamLife) == 0.f);
	// Sounds: the laser has the pistol's old cartoon "pew", the pistol a serious, longer, punchier report.
	const TArray<int16> Pew = SoundSynth::GunShot(EWeapon::Laser);
	const TArray<int16> Bang = SoundSynth::GunShot(EWeapon::Pistol);
	TestEqual(TEXT("laser: the old 0.2 s pew"), Pew.Num(), int32(0.2f * SoundSynth::SampleRate));
	TestTrue(TEXT("pistol: a new, longer sound"), Bang.Num() > Pew.Num());
	TestTrue(TEXT("pistol: loud"), SoundSynth::Peak(Bang) > 25000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOldSaveSlotsTest, "AndroidGame2.Game.OldSaveSlots", LaserJellyTestsLocal::Flags)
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKillPopupTest, "AndroidGame2.Game.KillPopup", LaserJellyTestsLocal::Flags)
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
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHighscoreTest, "AndroidGame2.Game.Highscore", LaserJellyTestsLocal::Flags)
bool FHighscoreTest::RunTest(const FString& Parameters)
{
	FHighscore H;
	TestFalse(TEXT("none at first"), H.IsSet());
	TestTrue(TEXT("beating level 1 sets it"), H.Offer(1, 10) && H.Level == 1);
	TestTrue(TEXT("a higher level beats it"), H.Offer(3, 5) && H.Level == 3 && H.Kills == 5);
	TestFalse(TEXT("a lower level doesn't, whatever the kills"), H.Offer(2, 999));
	TestTrue(TEXT("same level, more kills: new highscore"), H.Offer(3, 6) && H.Kills == 6);
	TestFalse(TEXT("same level, fewer kills: no"), H.Offer(3, 4));
	return true;
}
