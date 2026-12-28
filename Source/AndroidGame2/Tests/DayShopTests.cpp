#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Audio/SoundSynth.h"
#include "Game/DayCycle.h"
#include "Game/LakeSave.h"
#include "Game/Shop.h"
#include "Game/SpawnRules.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/FPSPlayerController.h"
#include "Player/TouchControls.h"
#include "Player/Weapons.h"

namespace
{
	constexpr EAutomationTestFlags DayTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRunStatsTest, "AndroidGame2.Game.RunStats", DayTestFlags)
bool FRunStatsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Hundredths"), FRunStats::FormatExact(65.37), FString(TEXT("1:05.37")));
	TestEqual(TEXT("Cut, not rounded"), FRunStats::FormatExact(59.999), FString(TEXT("0:59.99")));
	TestEqual(TEXT("Hours"), FRunStats::FormatExact(3600.0 * 12 + 9 * 60 + 3.5), FString(TEXT("12:09:03.50")));

	// Hours of 60 fps frames still add up to the hundredth.
	FRunStats Run;
	for (int32 i = 0; i < 60 * 3600 * 3; ++i)
	{
		Run.Tick(1.f / 60.f, 1 + i / (60 * 3600));
	}
	TestTrue(TEXT("3 hours of frames"), FMath::Abs(Run.Seconds - 3.0 * 3600.0) < 0.01);
	TestTrue(TEXT("An hour in each of the 3 days"), Run.DaySeconds.Num() == 3 && FMath::Abs(Run.SecondsOfDay(2) - 3600.0) < 0.01 && Run.SecondsOfDay(4) == 0.0);
	Run.OnKill(true, true);
	Run.OnKill(true, false);
	Run.OnKill(false, true); // an ally's
	TestEqual(TEXT("Only the player's own headshot kills"), Run.Headshots, 1);

	// A save from before they were counted stays unknown.
	const FLakeSaveEntry Old;
	FRunStats Loaded;
	Loaded.Seconds = Old.PlaySeconds;
	Loaded.Headshots = Old.Headshots;
	Loaded.Tick(5.f, 9);
	Loaded.OnKill(true, true);
	TestTrue(TEXT("Old save: unknown"), !Loaded.IsKnown() && Loaded.Seconds == -1.0 && Loaded.Headshots == FRunStats::Unknown);
	TestTrue(TEXT("...but the days since then are counted"), Loaded.CountedSeconds() == 5.0 && Loaded.SecondsOfDay(9) == 5.0);

	// The main menu's CONTINUE: the newest Lake save, whatever else was saved after it.
	TArray<FLakeSaveEntry> Saves;
	TestEqual(TEXT("No save"), ULakeSaveGame::Newest(Saves, ESaveKind::Lake), int32(INDEX_NONE));
	Saves.SetNum(4);
	Saves[0].bCastle = true;
	Saves[1].bSurvival = true;
	TestEqual(TEXT("Newest Lake save"), ULakeSaveGame::Newest(Saves, ESaveKind::Lake), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDayClockTest, "AndroidGame2.Game.DayClock", DayTestFlags)
bool FDayClockTest::RunTest(const FString& Parameters)
{
	FDayClock C;
	TestEqual(TEXT("Level 1 first"), C.Day, 1);
	C.Tick(210.f);
	TestEqual(TEXT("No timer: it only counts the time played"), C.Elapsed(), 210.f);
	C.StartDay(4);
	TestTrue(TEXT("A new level starts from 0"), C.Day == 4 && C.Elapsed() == 0.f);
	C.Skip(300.f);
	TestEqual(TEXT("skipTime5 moves the clock 5 minutes on"), C.Elapsed(), 300.f);
	TestEqual(TEXT("Format"), FDayClock::Format(119.f), FString(TEXT("1:59")));

	// The sun stands still in a level: one of 8 stages per level, in the user's order, then round again.
	using namespace DayRules;
	TestEqual(TEXT("level 1: noon"), StageForLevel(1), 0);
	TestEqual(TEXT("level 6: night"), StageForLevel(6), 5);
	TestEqual(TEXT("level 9: noon again"), StageForLevel(9), 0);
	TestTrue(TEXT("noon: nearly overhead"), Stage(0).Elevation > 75.f);
	TestTrue(TEXT("then lower every 3 hours"), Stage(1).Elevation < Stage(0).Elevation && Stage(2).Elevation < Stage(1).Elevation && Stage(3).Elevation < Stage(2).Elevation);
	TestTrue(TEXT("about to set: just above the horizon"), Stage(4).Elevation > 0.f && Stage(4).Elevation <= 10.f && Stage(4).Elevation < Stage(3).Elevation && !Stage(4).bNight);
	TestTrue(TEXT("then night"), Stage(5).bNight);
	TestTrue(TEXT("sunrise: a little above the ground, the other side of the sky"), Stage(6).Elevation < 10.f && Stage(6).Azimuth < 0.f && Stage(4).Azimuth > 0.f);
	TestTrue(TEXT("morning: between sunrise and noon"), Stage(7).Elevation > Stage(6).Elevation && Stage(7).Elevation < Stage(0).Elevation);
	int32 Nights = 0;
	for (int32 i = 0; i < NumStages; ++i)
	{
		Nights += Stage(i).bNight;
		TestTrue(TEXT("never under the horizon"), Stage(i).Elevation > 0.f);
	}
	TestEqual(TEXT("one night"), Nights, 1);
	TestTrue(TEXT("night: unlit things dark"), UnlitBrightness(Stage(5)) < 0.15f && UnlitBrightness(Stage(0)) == 1.f);
	TestTrue(TEXT("Low sun is dimmer"), SunBrightness(5.f) < SunBrightness(60.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCodesTest, "AndroidGame2.Game.Codes", DayTestFlags)
bool FCodesTest::RunTest(const FString& Parameters)
{
	using namespace Codes;
	TestTrue(TEXT("invincibility10"), Parse(TEXT("invincibility10")).Kind == EKind::Invincibility);
	TestTrue(TEXT("...for 10 minutes"), Parse(TEXT("invincibility10")).Value == 600.f);
	TestTrue(TEXT("Case doesn't matter"), Parse(TEXT("Invincibility10")).Kind == EKind::Invincibility);
	TestTrue(TEXT("skipTime5 = 5 minutes"), Parse(TEXT("skipTime5")).Kind == EKind::SkipTime && Parse(TEXT("skipTime5")).Value == 300.f);
	TestTrue(TEXT("Skip Time8 (with a space) = 8 minutes"), Parse(TEXT("Skip Time8")).Kind == EKind::SkipTime && Parse(TEXT("Skip Time8")).Value == 480.f);
	const FCode H = Parse(TEXT("addHealth10500"));
	TestTrue(TEXT("addHealth10500 adds 500"), H.Kind == EKind::AddHealth && H.Value == 500.f);
	TestTrue(TEXT("addHealth101000 adds 1000"), Parse(TEXT("addHealth101000")).Value == 1000.f);
	TestTrue(TEXT("addHealth10 alone is nothing"), Parse(TEXT("addHealth10")).Kind == EKind::Unknown);
	TestTrue(TEXT("addHealth10abc is nothing"), Parse(TEXT("addHealth10abc")).Kind == EKind::Unknown);
	TestTrue(TEXT("moneyadd10000 adds 10000 euros"), Parse(TEXT("moneyadd10000")).Kind == EKind::AddMoney && Parse(TEXT("moneyadd10000")).Value == 10000.f);
	TestTrue(TEXT("Money Add 10000 (case, spaces)"), Parse(TEXT("Money Add 10000")).Kind == EKind::AddMoney);
	TestTrue(TEXT("unlockEverything is gone"), Parse(TEXT("unlockEverything")).Kind == EKind::Unknown);
	TestTrue(TEXT("Rubbish is unknown"), Parse(TEXT("hello")).Kind == EKind::Unknown);
	TestTrue(TEXT("skipTime6 doesn't exist"), Parse(TEXT("skipTime6")).Kind == EKind::Unknown);
	TestTrue(TEXT("skipLevel3 skips 3 levels"), Parse(TEXT("skipLevel3")).Kind == EKind::SkipDays && Parse(TEXT("skipLevel3")).Value == 3.f);
	TestTrue(TEXT("skipLevel alone is nothing"), Parse(TEXT("skipLevel")).Kind == EKind::Unknown);
	TestTrue(TEXT("skipDay1 skips 1 day"), Parse(TEXT("skipDay1")).Kind == EKind::SkipDays && Parse(TEXT("skipDay1")).Value == 1.f);
	TestTrue(TEXT("Skip Day 12 skips 12 days"), Parse(TEXT("Skip Day 12")).Kind == EKind::SkipDays && Parse(TEXT("Skip Day 12")).Value == 12.f);
	TestTrue(TEXT("skipDay alone is nothing"), Parse(TEXT("skipDay")).Kind == EKind::Unknown);
	TestTrue(TEXT("skipDay0 is nothing"), Parse(TEXT("skipDay0")).Kind == EKind::Unknown);
	TestTrue(TEXT("skipDay1.5: no decimals"), Parse(TEXT("skipDay1.5")).Kind == EKind::Unknown);
	TestTrue(TEXT("skipDay-2 is nothing"), Parse(TEXT("skipDay-2")).Kind == EKind::Unknown);
	TestEqual(TEXT("skipDay2 from day 3 -> day 5"), Codes::DayAfterSkip(3, 2), 5);
	TestEqual(TEXT("huge skips stop at the last day"), Codes::DayAfterSkip(3, 9999999), Codes::MaxDay);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmmoTest, "AndroidGame2.Player.TotalAmmo", DayTestFlags)
bool FAmmoTest::RunTest(const FString& Parameters)
{
	FRifleState P = FRifleState::FromSpec(FWeaponSpec::Get(EWeapon::Pistol));
	TestEqual(TEXT("Pistol carries 240 bullets in all"), P.TotalAmmo(), 240);
	TestEqual(TEXT("12 in the magazine"), P.Ammo, 12);
	P.TryFire();
	P.StartReload();
	P.Tick(P.ReloadTime + 0.01f);
	TestEqual(TEXT("Reload takes from the reserve"), P.Reserve, 240 - 12 - 1);
	TestEqual(TEXT("Total went down by the shot"), P.TotalAmmo(), 239);
	P.Ammo = 0;
	P.Reserve = 0;
	TestTrue(TEXT("Out of bullets"), P.IsEmpty());
	TestFalse(TEXT("Can't fire"), P.TryFire());
	TestFalse(TEXT("Can't reload with nothing left"), P.StartReload());
	P.Refill();
	TestEqual(TEXT("Refill = full again"), P.TotalAmmo(), 240);

	const FWeaponSpec& Rocket = FWeaponSpec::Get(EWeapon::Rocket);
	TestEqual(TEXT("Rocket launcher: 6 rockets"), Rocket.TotalAmmo, 6);
	TestEqual(TEXT("...1 per reload"), Rocket.MagazineSize, 1);
	TestEqual(TEXT("...8000 damage"), Rocket.BlastDamage, 8000.f);
	TestEqual(TEXT("C4: up to 10"), FWeaponSpec::Get(EWeapon::C4).TotalAmmo, 10);
	TestTrue(TEXT("C4 waits for DETONATE"), FWeaponSpec::Get(EWeapon::C4).FuseSeconds < 0.f);
	TestEqual(TEXT("Grenades: 10"), FWeaponSpec::Get(EWeapon::Grenade).TotalAmmo, 10);
	TestEqual(TEXT("Long grenades: 10"), FWeaponSpec::Get(EWeapon::LongGrenade).TotalAmmo, 10);
	TestEqual(TEXT("Dynamite: 8"), FWeaponSpec::Get(EWeapon::Dynamite).TotalAmmo, 8);
	TestTrue(TEXT("Grenades are thrown"), FWeaponSpec::Get(EWeapon::Grenade).IsThrown() && !Rocket.IsThrown() && Rocket.IsProjectile());

	FArsenal A;
	A.SelectSlot(0);
	A.State().Reserve = 3;
	A.SelectSlot(1);
	A.State().Reserve = 0;
	A.RefillGuns();
	TestEqual(TEXT("A new level refills the guns"), A.StateOfSlot(1).TotalAmmo(), FWeaponSpec::Get(EWeapon::Shock).TotalAmmo);
	TestEqual(TEXT("...but not the pistol (its magazines are bought)"), A.StateOfSlot(0).TotalAmmo(), A.StateOfSlot(0).Ammo + 3);
	A.SetSlot(2, EWeapon::Rocket);
	A.SetSlotState(2, [&] { FRifleState S = A.StateOfSlot(2); S.Ammo = 0; S.Reserve = 1; return S; }());
	A.RefillGuns();
	TestEqual(TEXT("...but not the rockets"), A.StateOfSlot(2).TotalAmmo(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopTest, "AndroidGame2.Game.Shop", DayTestFlags)
bool FShopTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("First upgrade 400"), Shop::UpgradeCost(0), 400);
	TestEqual(TEXT("Then 440"), Shop::UpgradeCost(1), 440);
	TestEqual(TEXT("Then 484"), Shop::UpgradeCost(2), 484);

	FArsenal A;
	int32 Money = 2000;
	const float Base = FWeaponSpec::Get(EWeapon::Pistol).Damage;
	TestTrue(TEXT("Upgrade pistol damage"), Shop::Upgrade(A, 0, EUpgrade::Damage, Money) == Shop::EResult::Ok);
	TestEqual(TEXT("Paid 400"), Money, 1600);
	A.SelectSlot(0);
	TestTrue(TEXT("Damage +10%"), FMath::IsNearlyEqual(A.Damage(), Base * 1.1f, 0.01f));
	Shop::Upgrade(A, 0, EUpgrade::Damage, Money);
	TestEqual(TEXT("Second level cost 440"), Money, 1160);
	TestTrue(TEXT("+10% of the current value again"), FMath::IsNearlyEqual(A.Damage(), Base * 1.21f, 0.01f));

	// Fire rate stops at level 5; damage and max ammo go on.
	Money = 100000;
	const float Interval = A.StateOfSlot(0).FireInterval;
	for (int32 i = 0; i < 5; ++i)
	{
		TestTrue(TEXT("Fire rate levels 1-5"), Shop::Upgrade(A, 0, EUpgrade::FireRate, Money) == Shop::EResult::Ok);
	}
	TestTrue(TEXT("Fire rate maxed at 5"), Shop::Upgrade(A, 0, EUpgrade::FireRate, Money) == Shop::EResult::Maxed);
	TestTrue(TEXT("Shots faster"), A.StateOfSlot(0).FireInterval < Interval * 0.65f);
	for (int32 i = 0; i < 8; ++i)
	{
		TestTrue(TEXT("Damage has no cap"), Shop::Upgrade(A, 0, EUpgrade::Damage, Money) == Shop::EResult::Ok);
		TestTrue(TEXT("Max ammo has no cap"), Shop::Upgrade(A, 0, EUpgrade::MaxAmmo, Money) == Shop::EResult::Ok);
	}
	TestEqual(TEXT("Max ammo grew and came filled"), A.StateOfSlot(0).TotalAmmo(), A.StateOfSlot(0).MaxTotal);
	TestTrue(TEXT("...bigger than 240"), A.StateOfSlot(0).MaxTotal > 400);
	TestTrue(TEXT("Knife: no ammo upgrade"), Shop::Upgrade(A, 3, EUpgrade::MaxAmmo, Money) == Shop::EResult::NotAvailable);
	Money = 50;
	TestTrue(TEXT("Not enough money"), Shop::Upgrade(A, 1, EUpgrade::Damage, Money) == Shop::EResult::NotEnoughMoney);

	// Selling: half the price plus half of the upgrades; the slot empties; never the last weapon.
	Money = 0;
	const int32 Price = Shop::SellPrice(EWeapon::Shotgun, A.GetUpgrades(EWeapon::Shotgun));
	TestEqual(TEXT("Plain shotgun sells for half"), Price, Shop::BaseValue(EWeapon::Shotgun) / 2);
	TestTrue(TEXT("Sell shotgun"), Shop::Sell(A, 2, Money) == Shop::EResult::Ok);
	TestEqual(TEXT("Got the money"), Money, Price);
	TestTrue(TEXT("Slot empty"), A.IsSlotEmpty(2));
	TestEqual(TEXT("3 weapons left"), A.NumCarried(), 3);
	TestTrue(TEXT("Upgraded pistol sells for more"), Shop::SellPrice(EWeapon::Pistol, A.GetUpgrades(EWeapon::Pistol)) > Shop::BaseValue(EWeapon::Pistol) / 2);
	Shop::Sell(A, 0, Money);
	Shop::Sell(A, 1, Money);
	TestTrue(TEXT("Never the last weapon"), Shop::Sell(A, 3, Money) == Shop::EResult::LastWeapon);
	TestTrue(TEXT("Hand moved to the knife"), A.GetCurrent() == EWeapon::Knife);
	TestTrue(TEXT("Selling reset the pistol's upgrades"), A.GetUpgrades(EWeapon::Pistol).IsZero());

	// Buying: the pistol 4000, the laser 40000, every other weapon 12000, into a free slot.
	TestEqual(TEXT("Laser 40000"), Shop::BuyPrice(EWeapon::Laser), 40000);
	for (const EWeapon W : { EWeapon::Shock, EWeapon::Shotgun, EWeapon::Knife, EWeapon::Blaster, EWeapon::WallGun, EWeapon::C4, EWeapon::Grenade,
		EWeapon::LongGrenade, EWeapon::Rocket, EWeapon::Dynamite, EWeapon::Sniper, EWeapon::MachineGun, EWeapon::Rifle })
	{
		TestEqual(TEXT("Weapons cost 12000"), Shop::BuyPrice(W), 12000);
		TestTrue(TEXT("... and are in the shop"), Shop::BuyList().Contains(W));
	}
	TestEqual(TEXT("Pistol 4000"), Shop::BuyPrice(EWeapon::Pistol), 4000);
	Money = 11999;
	int32 Slot = INDEX_NONE;
	TestTrue(TEXT("Can't afford the rocket"), Shop::Buy(A, EWeapon::Rocket, Money, Slot) == Shop::EResult::NotEnoughMoney);
	Money = 14000;
	TestTrue(TEXT("Buy the rocket"), Shop::Buy(A, EWeapon::Rocket, Money, Slot) == Shop::EResult::Ok);
	TestEqual(TEXT("Paid 12000"), Money, 2000);
	TestTrue(TEXT("In the first free slot, with 6 rockets"), Slot == 0 && A.GetWeaponInSlot(0) == EWeapon::Rocket && A.StateOfSlot(0).TotalAmmo() == 6);
	Money = 100000;
	Shop::Buy(A, EWeapon::Dynamite, Money, Slot);
	Shop::Buy(A, EWeapon::Grenade, Money, Slot);
	TestTrue(TEXT("All slots full"), A.FirstEmptySlot() == INDEX_NONE);
	TestTrue(TEXT("No room for more"), Shop::Buy(A, EWeapon::LongGrenade, Money, Slot) == Shop::EResult::NoFreeSlot);
	// A carried one is refilled instead: only the missing ammo is paid for, nothing when it is full.
	int32 Before = Money;
	TestTrue(TEXT("Just bought = full, no money taken"), Shop::Buy(A, EWeapon::Grenade, Money, Slot) == Shop::EResult::Maxed && Money == Before);
	A.SelectSlot(2);
	A.State().Ammo = 0;
	A.State().Reserve = 5;
	TestEqual(TEXT("Half the grenades = half of half the price"), Shop::RefillPrice(A, 2), 3000);
	Money = 2999;
	TestTrue(TEXT("Can't afford the refill"), Shop::Buy(A, EWeapon::Grenade, Money, Slot) == Shop::EResult::NotEnoughMoney && Money == 2999);
	Money = 3000;
	TestTrue(TEXT("Refilled"), Shop::Buy(A, EWeapon::Grenade, Money, Slot) == Shop::EResult::Ok && Slot == 2 && Money == 0 && A.StateOfSlot(2).TotalAmmo() == 10);
	const TPair<EWeapon, int32> FromEmpty[] = { { EWeapon::Pistol, 500 }, { EWeapon::MachineGun, 600 }, { EWeapon::Rifle, 1000 }, { EWeapon::Shotgun, 2000 },
		{ EWeapon::Sniper, 2400 }, { EWeapon::Shock, 6000 }, { EWeapon::Laser, 20000 }, { EWeapon::Rocket, 6000 }, { EWeapon::Knife, 0 } };
	for (const TPair<EWeapon, int32>& P : FromEmpty)
	{
		FArsenal E = FArsenal::Empty();
		E.SetSlot(0, P.Key);
		TestEqual(TEXT("Full: no refill to pay"), Shop::RefillPrice(E, 0), 0);
		E.State().Ammo = E.State().Reserve = 0;
		TestEqual(FString::Printf(TEXT("%s refilled from empty"), FWeaponSpec::Get(P.Key).Name), Shop::RefillPrice(E, 0), P.Value);
	}
	FArsenal Knife = FArsenal::Starting();
	Before = Money = 50000;
	TestTrue(TEXT("No second knife"), Shop::Buy(Knife, EWeapon::Knife, Money, Slot) == Shop::EResult::AlreadyOwned && Money == Before);

	// New game: only the knife and 5000 euros (the pistol, 4000, is all that is affordable); shotgun and sniper rifle
	// lie on the ground.
	FArsenal New = FArsenal::Starting();
	TestTrue(TEXT("New game carries the knife"), New.NumCarried() == 1 && New.GetCurrent() == EWeapon::Knife);
	Money = Shop::StartingEuros;
	TestEqual(TEXT("Starts with 5000"), Money, 5000);
	TestTrue(TEXT("Buy the pistol"), Shop::Buy(New, EWeapon::Pistol, Money, Slot) == Shop::EResult::Ok && Slot == 1);
	TestTrue(TEXT("Hand stays on the knife"), New.GetCurrent() == EWeapon::Knife);
	TestEqual(TEXT("1000 left"), Money, 1000);
	TestTrue(TEXT("Can't afford another"), Shop::Buy(New, EWeapon::Shotgun, Money, Slot) == Shop::EResult::NotEnoughMoney);
	TestEqual(TEXT("Two slots left for the shotgun and sniper"), FArsenal::MaxWeapons - New.NumCarried(), 2);
	// SWAP with slots 3 and 4 still empty: 1 -> 2 -> back to 1 (it used to get stuck on the empty slot 3).
	TestEqual(TEXT("Swap from slot 1 goes to slot 2"), New.NextCarriedSlot(), 1);
	New.SelectSlot(New.NextCarriedSlot());
	TestEqual(TEXT("Swap again skips the empty slots back to 1"), New.NextCarriedSlot(), 0);
	New.SelectSlot(New.NextCarriedSlot());
	TestTrue(TEXT("Back on the knife"), New.GetCurrent() == EWeapon::Knife);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSaveEntryTest, "AndroidGame2.Game.SaveEntry", DayTestFlags)
bool FSaveEntryTest::RunTest(const FString& Parameters)
{
	FArsenal A;
	int32 Money = 10000;
	Shop::Upgrade(A, 0, EUpgrade::Damage, Money);
	Shop::Upgrade(A, 0, EUpgrade::Damage, Money);
	Shop::Sell(A, 2, Money);
	int32 Slot = 0;
	Shop::Buy(A, EWeapon::Rocket, Money, Slot);
	A.SelectSlot(1);
	A.State().Ammo = 3;

	FLakeSaveEntry E;
	E.Name = TEXT("Test");
	E.StoreArsenal(A);
	FArsenal B;
	E.RestoreArsenal(B);
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		TestTrue(TEXT("Same weapons"), B.GetWeaponInSlot(i) == A.GetWeaponInSlot(i));
		TestEqual(TEXT("Same ammo"), B.StateOfSlot(i).TotalAmmo(), A.StateOfSlot(i).TotalAmmo());
	}
	TestEqual(TEXT("Upgrades kept"), B.GetUpgrades(EWeapon::Pistol).Get(EUpgrade::Damage), 2);
	TestEqual(TEXT("Hand kept"), B.GetSlot(), 1);

	// An empty slot in the save empties it on load.
	FArsenal C;
	FArsenal Sold;
	Shop::Sell(Sold, 0, Money);
	FLakeSaveEntry E2;
	E2.StoreArsenal(Sold);
	E2.RestoreArsenal(C);
	TestTrue(TEXT("Sold slot stays empty"), C.IsSlotEmpty(0));
	TestTrue(TEXT("Hand on a carried weapon"), C.GetCurrent() != NoWeapon);

	// MAX HEALTH bought in the shop: older saves have none; a loaded level raises the character's health.
	TestEqual(TEXT("No max health upgrades in a new / old save"), E2.MaxHealthLevel, 0);
	AFPSCharacter* Body = NewObject<AFPSCharacter>();
	Body->SetHealth(100.f);
	Body->SetMaxHealthLevel(1);
	TestTrue(TEXT("+10% max health, and those 24 at once"), Body->GetMaxHealth() == 264.f && Body->GetBaseMaxHealth() == 264.f && Body->GetHealth() == 124.f);
	Body->SetHealth(1000.f);
	TestEqual(TEXT("A save keeps the raised health"), Body->GetHealthToSave(), 264.f);
	Body->SetMaxHealthLevel(0);
	TestTrue(TEXT("A new game starts from 240 again"), Body->GetMaxHealth() == 240.f && Body->GetHealth() == 240.f);

	// Saved before buying anything: loads with empty hands (not the old default weapons).
	FLakeSaveEntry E3;
	E3.StoreArsenal(FArsenal::Empty());
	FArsenal D;
	E3.RestoreArsenal(D);
	TestEqual(TEXT("Empty save stays empty"), D.NumCarried(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExplosivesTest, "AndroidGame2.Player.Explosives", DayTestFlags)
bool FExplosivesTest::RunTest(const FString& Parameters)
{
	const FVector Level(1, 0, 0);
	const FVector Rocket = ExplosiveRules::LaunchVelocity(EWeapon::Rocket, Level);
	TestTrue(TEXT("Rockets fly straight"), FMath::IsNearlyZero(Rocket.Z) && Rocket.X > 3000.f);
	const FVector Throw = ExplosiveRules::LaunchVelocity(EWeapon::Grenade, Level);
	TestTrue(TEXT("Throws lob upwards"), Throw.Z > 0.f && Throw.X > 0.f);
	TestTrue(TEXT("Long grenade goes further"), ExplosiveRules::LaunchVelocity(EWeapon::LongGrenade, Level).X > Throw.X);
	const FVector B = ExplosiveRules::Bounce(FVector(500, 0, -500), FVector::UpVector);
	TestTrue(TEXT("Bounces up, slower"), B.Z > 0.f && B.Size() < FVector(500, 0, -500).Size());
	TestEqual(TEXT("Full damage at the centre"), ExplosiveRules::DamageAt(8000.f, 400.f, 0.f), 8000.f);
	TestTrue(TEXT("Less at the edge"), ExplosiveRules::DamageAt(8000.f, 400.f, 390.f) < 8000.f);
	TestEqual(TEXT("None outside"), ExplosiveRules::DamageAt(8000.f, 400.f, 500.f), 0.f);

	FTouchControls T;
	T.SetViewport(FVector2D(2400.f, 1080.f));
	const float R = T.SmallButtonRadius();
	TestTrue(TEXT("DETONATE clear of AIM"), FVector2D::Distance(T.DetonateCenter(), T.AimCenter()) > 2.f * R);
	TestTrue(TEXT("DETONATE clear of SWAP"), FVector2D::Distance(T.DetonateCenter(), T.SwitchCenter()) > 2.f * R);
	TestTrue(TEXT("DETONATE clear of FIRE"), FVector2D::Distance(T.DetonateCenter(), T.FireCenter()) > R + T.FireRadius());
	T.SetDetonateAvailable(true);
	T.TouchBegin(0, T.DetonateCenter());
	TestTrue(TEXT("DETONATE pressed"), T.ConsumeDetonate());
	TestFalse(TEXT("...once"), T.ConsumeDetonate());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopSoundsTest, "AndroidGame2.Audio.ShopSounds", DayTestFlags)
bool FShopSoundsTest::RunTest(const FString& Parameters)
{
	const TArray<int16> Sell = SoundSynth::CoinsSell(), Buy = SoundSynth::CoinsPour(), Up = SoundSynth::UpgradeDone();
	TestTrue(TEXT("Coin sounds are audible"), SoundSynth::Peak(Sell) > 8000 && SoundSynth::Peak(Buy) > 8000 && SoundSynth::Peak(Up) > 8000);
	TestTrue(TEXT("Pouring a bag lasts longer than a few coins"), Buy.Num() > Sell.Num());
	TestTrue(TEXT("Coins are bright"), SoundSynth::ZeroCrossingRate(Sell) > 1500.f);
	const TArray<int16> Roar = SoundSynth::GiantRoar(0);
	TestTrue(TEXT("Giant roar is long"), Roar.Num() > SoundSynth::SampleRate * 2);
	TestTrue(TEXT("...and loud"), SoundSynth::Peak(Roar) > 25000);
	TestTrue(TEXT("...and deep"), SoundSynth::ZeroCrossingRate(Roar) < SoundSynth::ZeroCrossingRate(SoundSynth::DeathYell(SoundSynth::CreatureVoice(0), 0)));
	TestTrue(TEXT("...far away: muffled, no highs"), SoundSynth::ZeroCrossingRate(Roar) < 400.f);
	{
		// Echoes keep rolling after the voice has stopped (the voice is 3 s).
		const TArray<int16> Echo(Roar.GetData() + SoundSynth::SampleRate * 3 + SoundSynth::SampleRate / 4, SoundSynth::SampleRate);
		TestTrue(TEXT("...with echoes after the voice"), SoundSynth::Peak(Echo) > 3000);
		TestTrue(TEXT("...that are quieter than the roar"), SoundSynth::Peak(Echo) < SoundSynth::Peak(Roar));
	}
	TestTrue(TEXT("Explosion booms"), SoundSynth::Peak(SoundSynth::Explosion(0)) > 25000);
	for (int32 W = int32(EWeapon::Rocket); W < int32(EWeapon::Count); ++W)
	{
		TestTrue(TEXT("New weapons have a sound"), SoundSynth::GunShot(EWeapon(W)).Num() > 1000);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDaySpawnsTest, "AndroidGame2.Game.DaySpawns", DayTestFlags)
bool FDaySpawnsTest::RunTest(const FString& Parameters)
{
	using namespace SpawnRules;
	auto Kinds = [](int32 Day)
	{
		FString Out;
		for (int32 K = 0; K < int32(EEnemyKind::Count); ++K)
		{
			if (AppearsOn(EEnemyKind(K), Day))
			{
				Out += Out.IsEmpty() ? TEXT("") : TEXT(",");
				Out += Spec(EEnemyKind(K)).Name;
			}
		}
		return Out;
	};
	TestEqual(TEXT("day 1: spear creatures + snakes"), Kinds(1), FString(TEXT("Spear creature,Snake")));
	TestEqual(TEXT("day 2: + archers"), Kinds(2), FString(TEXT("Spear creature,Archer,Snake")));
	TestEqual(TEXT("day 3: flyers instead of archers"), Kinds(3), FString(TEXT("Spear creature,Snake,Flyer")));
	TestEqual(TEXT("day 4: + giants"), Kinds(4), FString(TEXT("Spear creature,Snake,Giant,Flyer")));
	TestEqual(TEXT("day 5: giants, flyers, snakes"), Kinds(5), FString(TEXT("Snake,Giant,Flyer")));
	TestEqual(TEXT("day 6: everything"), Kinds(6), FString(TEXT("Spear creature,Archer,Snake,Giant,Flyer")));

	TestEqual(TEXT("day 1: no flyers at all"), InitialCount(EEnemyKind::Flyer, 1), 0);
	TestEqual(TEXT("day 1: no flyer spawns"), GroupToSpawn(EEnemyKind::Flyer, 1, 0), 0);
	FClock Archer;
	TestFalse(TEXT("day 3: no archers even after an hour"), Archer.Tick(EEnemyKind::Archer, 3, 0, 3600.f));
	TestEqual(TEXT("day 1: 3 spear creatures at the start"), InitialCount(EEnemyKind::Spear, 1), 3);
	TestEqual(TEXT("day 5: no spear creatures"), InitialCount(EEnemyKind::Spear, 5), 0);
	TestEqual(TEXT("day 3: 3 flyers at the start"), InitialCount(EEnemyKind::Flyer, 3), 3);

	// Giants: one at the start and one every 5 minutes (alive or not) - except day 5: one every 30 s, up to 7.
	TestEqual(TEXT("day 3: no giant"), InitialCount(EEnemyKind::Giant, 3) + ScheduledGroups(EEnemyKind::Giant, 3, 0.f, 600.f), 0);
	TestEqual(TEXT("day 4: one giant at the start"), InitialCount(EEnemyKind::Giant, 4), 1);
	TestFalse(TEXT("day 4: giants only on the 5-min schedule"), UsesNormalClock(EEnemyKind::Giant, 4));
	TestEqual(TEXT("no giant before 5:00"), ScheduledGroups(EEnemyKind::Giant, 4, 0.f, 299.f), 0);
	TestEqual(TEXT("giant at 5:00"), ScheduledGroups(EEnemyKind::Giant, 4, 299.9f, 300.1f), 1);
	TestEqual(TEXT("skipping 8 min from the start brings one giant"), ScheduledGroups(EEnemyKind::Giant, 7, 0.f, 480.f), 1);
	TestTrue(TEXT("day 5: giants on the 30 s clock"), UsesNormalClock(EEnemyKind::Giant, 5) && DaySpec(EEnemyKind::Giant, 5).Interval == 30.f);
	TestEqual(TEXT("day 5: up to 7 giants"), DaySpec(EEnemyKind::Giant, 5).MaxAlive, 7);
	TestEqual(TEXT("day 5: nothing on the 5-min schedule"), ScheduledGroups(EEnemyKind::Giant, 5, 0.f, 600.f), 0);
	FClock Giant;
	TestTrue(TEXT("day 5: a giant 30 s in"), Giant.Tick(EEnemyKind::Giant, 5, 1, 30.f));
	TestTrue(TEXT("day 5: and another 30 s later"), Giant.Tick(EEnemyKind::Giant, 5, 2, 30.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPausedMenuTouchTest, "AndroidGame2.Game.PausedMenuTouch", DayTestFlags)
bool FPausedMenuTouchTest::RunTest(const FString& Parameters)
{
	// Touches are read in PlayerTick: it must keep running while the game is paused (pause, day end, codes menus).
	TestTrue(TEXT("controller ticks fully while paused"), GetDefault<AFPSPlayerController>()->ShouldPerformFullTickWhenPaused());
	return true;
}

#endif
