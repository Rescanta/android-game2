// Castle Defence days, swift wave, the day-4 gate giant; money (kill / assist), shop heal / map / prices; blaster
// heat; graphics quality settings; giant stone throws and run speed; fountain droplets.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Audio/SoundSynth.h"
#include "Player/ViewShake.h"
#include "Enemy/EnemyBrains.h"
#include "Enemy/CreatureBrain.h"
#include "Game/AdaptiveResolution.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/LevelPlan.h"
#include "Game/DayCycle.h"
#include "Game/GameSettings.h"
#include "Game/Rewards.h"
#include "Game/Shop.h"
#include "Player/FPSCharacter.h"
#include "Player/Stamina.h"
#include "Player/Weapons.h"
#include "World/FountainJets.h"

namespace
{
	constexpr EAutomationTestFlags CastleDefenceFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleDefenceDaysTest, "AndroidGame2.Castle.Days", CastleDefenceFlags)
bool FCastleDefenceDaysTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;
	TestEqual(TEXT("9 days of 6 waves = 54"), TotalWaves, 54);
	TestEqual(TEXT("wave 1 = day 1"), DayOfWave(1), 1);
	TestEqual(TEXT("wave 6 = day 1"), DayOfWave(6), 1);
	TestEqual(TEXT("wave 7 = day 2, its 1st"), DayOfWave(7) * 10 + WaveInDay(7), 21);
	TestEqual(TEXT("wave 54 = day 9, its 6th"), DayOfWave(54) * 10 + WaveInDay(54), 96);
	TestEqual(TEXT("day 4 starts at wave 19"), FirstWaveOfDay(4), 19);
	TestEqual(TEXT("each day starts with the same calm as day 1"), DayPrepSeconds, FirstWaveDelay);
	// Waves keep their sizes over the whole game (3, 5, 6, 7, 8, 8...), counted across days.
	TestEqual(TEXT("wave 1: 3"), WaveCount(1), 3);
	TestEqual(TEXT("wave 7 (day 2): 8"), WaveCount(7), 8);
	TestEqual(TEXT("wave 54: 8"), WaveCount(54), 8);
	// Shop after day 3 and again after day 5; day 9 = the last one (victory).
	for (int32 D = 1; D <= Days; ++D)
	{
		TestEqual(*FString::Printf(TEXT("shop after day %d"), D), ShopAfterDay(D), D == 3 || D == 5);
	}
	TestTrue(TEXT("day 9 is the last"), IsLastDay(9) && !IsLastDay(8));
	// The day ends only after its 6th wave, when everything is dead.
	TestFalse(TEXT("5th wave dead: day not over"), DayCleared(5, 0));
	TestFalse(TEXT("6th wave, 1 left: not over"), DayCleared(6, 1));
	TestTrue(TEXT("6th wave all dead: day over"), DayCleared(6, 0));
	TestTrue(TEXT("day 2 too"), DayCleared(12, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleDefenceSwiftTest, "AndroidGame2.Castle.SwiftWave", CastleDefenceFlags)
bool FCastleDefenceSwiftTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;
	// One of the first 4 waves of every day.
	TestEqual(TEXT("roll 0 -> wave 1"), RollSwiftWaveInDay(0.f), 1);
	TestEqual(TEXT("roll 0.99 -> wave 4"), RollSwiftWaveInDay(0.999f), 4);
	TestEqual(TEXT("roll 1 stays 4"), RollSwiftWaveInDay(1.f), 4);
	for (const int32 W : { 2, 9, 30 })
	{
		TestNearlyEqual(TEXT("half a small flyer's health"), SwiftHealth(W), WaveHealth(false, W) * 0.5f, 0.01f);
		TestNearlyEqual(TEXT("half its damage"), SwiftDamage(W), WaveDamage(false, W) * 0.5f, 0.01f);
	}
	TestEqual(TEXT("50% faster"), SwiftSpeedFactor, 1.5f);
	FRandomStream Rng(7);
	const TArray<FCastleFlyerSpawn> Swift = RollWave(9, Rng, true);
	TestEqual(TEXT("same count as a normal wave"), Swift.Num(), WaveCount(9));
	bool bAll = true;
	for (const FCastleFlyerSpawn& S : Swift)
	{
		bAll &= S.bSwift && !S.bBigWings;
	}
	TestTrue(TEXT("all swift, none a strong big-winged one"), bAll);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleDefenceGiantTest, "AndroidGame2.Castle.GateGiant", CastleDefenceFlags)
bool FCastleDefenceGiantTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;
	TestTrue(TEXT("arrives at day 4's wave 4"), GiantArrives(FirstWaveOfDay(4) + 3));
	for (int32 D = 1; D <= Days; ++D)
	{
		TestEqual(*FString::Printf(TEXT("day %d: a giant from day 4 on"), D), GiantArrives(FirstWaveOfDay(D) + 3), D >= 4);
		TestEqual(*FString::Printf(TEXT("day %d: starts with the gate broken after day 4"), D), GateBrokenAtDayStart(D), D >= 5);
		int32 Giants = 0;
		for (const FBriefingLine& L : DayBriefing(D, 1))
		{
			Giants += L.Text.Contains(TEXT("GIANT")) ? 1 : 0;
		}
		TestEqual(*FString::Printf(TEXT("day %d: the briefing warns of him"), D), Giants, D >= 4 ? 1 : 0);
	}
	const int32 Counts[Days] = { 0, 0, 0, 1, 1, 2, 2, 2, 3 };
	for (int32 D = 1; D <= Days; ++D)
	{
		TestEqual(*FString::Printf(TEXT("day %d: how many giants"), D), GiantCountOnDay(D), Counts[D - 1]);
		const FString Said = FString::Printf(TEXT("+ %d GIANTS come in through the broken gate  -  %d HP each"), Counts[D - 1], FMath::RoundToInt(GiantHealth() * LevelPlans::EnemyHealthFactor));
		TestEqual(*FString::Printf(TEXT("day %d: the briefing says how many"), D),
			DayBriefing(D, 1).ContainsByPredicate([&](const FBriefingLine& L) { return L.Text.Contains(Said); }), Counts[D - 1] > 1);
	}
	TestEqual(TEXT("3x the health of others his size"), GiantHealth(), 6525.f, 0.5f);
	TestFalse(TEXT("later giants have no gate to break"), GiantBreaksIn(FirstWaveOfDay(5) + 5, 0, 8));
	TestFalse(TEXT("not on day 4's wave 3"), GiantArrives(FirstWaveOfDay(4) + 2));
	const int32 W6 = FirstWaveOfDay(4) + 5;
	TestFalse(TEXT("wave 6, all 8 still alive: still at the gate"), GiantBreaksIn(W6, 8, 8));
	TestTrue(TEXT("wave 6, 7 of 8 left: breaks in"), GiantBreaksIn(W6, 7, 8));
	TestFalse(TEXT("wave 5 never"), GiantBreaksIn(W6 - 1, 0, 8));
	TestTrue(TEXT("fits through the 4.4 m gate"), GiantHeightMetres < 4.4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGateShakeTest, "AndroidGame2.Castle.GateShakeAndSounds", CastleDefenceFlags)
bool FGateShakeTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;
	TestTrue(TEXT("shakes most near the gate"), GateShake(GateBlowShake, 5.f) > GateShake(GateBlowShake, 60.f));
	TestTrue(TEXT("still felt at the far end of the castle"), GateShake(GateBlowShake, 200.f) > 0.1f);
	TestTrue(TEXT("the gate giving way shakes far more than a blow"), GateBurstShake > 2.f * GateBlowShake);

	FViewShake Shake;
	TestTrue(TEXT("still at rest"), Shake.Rotation().IsNearlyZero() && FMath::IsNearlyZero(Shake.HeightCm()));
	Shake.Add(GateBlowShake);
	Shake.Add(0.1f);
	TestEqual(TEXT("a weaker jolt doesn't cut it short"), Shake.Strength, GateBlowShake);
	float Most = 0.f, Seconds = 0.f;
	while (Shake.IsActive() && Seconds < 5.f)
	{
		const FRotator R = Shake.Rotation();
		Most = FMath::Max(Most, FMath::Max3(FMath::Abs(R.Pitch), FMath::Abs(R.Yaw), FMath::Abs(R.Roll)));
		Shake.Tick(1.f / 60.f);
		Seconds += 1.f / 60.f;
	}
	TestTrue(FString::Printf(TEXT("a blow shakes only a little (%.2f deg)"), Most), Most > 0.3f && Most < 1.2f);
	TestTrue(FString::Printf(TEXT("and it is over before the next one (%.2f s)"), Seconds), Seconds < 0.8f);

	// Much louder than what they replace (the wall thud, the far-away roar, the plain explosion).
	const TArray<int16> Slam = SoundSynth::GateSlam(0), Roar = SoundSynth::GateRoar(0), Burst = SoundSynth::GateBurst();
	auto Louder = [&](const TCHAR* What, const TArray<int16>& New, const TArray<int16>& Old, float Factor)
	{
		const float A = SoundSynth::Loudness(New), B = SoundSynth::Loudness(Old);
		TestTrue(FString::Printf(TEXT("%s: %.0f vs %.0f"), What, A, B), A > B * Factor);
	};
	Louder(TEXT("slam"), Slam, SoundSynth::WallRise(), 1.3f);
	Louder(TEXT("roar"), Roar, SoundSynth::GiantRoar(0), 1.3f);
	Louder(TEXT("burst"), Burst, SoundSynth::Explosion(0), 1.3f);
	TestTrue(TEXT("the roar is no far-away mumble: it has highs a phone can play"),
		SoundSynth::ZeroCrossingRate(Roar) > 2.f * SoundSynth::ZeroCrossingRate(SoundSynth::GiantRoar(0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGiantStoneThrowTest, "AndroidGame2.Enemy.GiantStoneThrow", CastleDefenceFlags)
bool FGiantStoneThrowTest::RunTest(const FString& Parameters)
{
	FGiantStoneThrow T;
	TestEqual(TEXT("roll 0 -> 1 throw"), FGiantStoneThrow::RollAllowed(0.f), 1);
	TestEqual(TEXT("roll 0.5 -> 2 throws"), FGiantStoneThrow::RollAllowed(0.5f), 2);
	TestEqual(TEXT("roll 1 -> 3 throws"), FGiantStoneThrow::RollAllowed(1.f), 3);
	T.Allowed = 2;
	TestFalse(TEXT("healthy: no"), T.WantsToStart(0.6f, 2000.f, true, true));
	TestFalse(TEXT("can't see the player: no"), T.WantsToStart(0.4f, 2000.f, false, true));
	TestFalse(TEXT("player in club reach: no"), T.WantsToStart(0.4f, 300.f, true, true));
	TestTrue(TEXT("hurt, sees the player: yes"), T.WantsToStart(0.45f, 2000.f, true, true));

	int32 Released = 0;
	for (int32 Throw = 0; Throw < 5; ++Throw)
	{
		if (!T.WantsToStart(0.3f, 2000.f, true, true))
		{
			break;
		}
		T.Start();
		TestTrue(TEXT("walks to the stone"), T.Update(0.1f, 300.f, 150.f, true).bMoveToStone);
		TestTrue(TEXT("picks it up there"), T.Update(0.1f, 100.f, 150.f, true).bPickUp);
		for (int32 i = 0; i < 100 && T.IsBusy(); ++i)
		{
			Released += T.Update(0.05f, 100.f, 150.f, true).bRelease ? 1 : 0;
		}
	}
	TestEqual(TEXT("never more throws than rolled"), Released, 2);
	TestFalse(TEXT("no throws left"), T.HasThrowsLeft());

	// No big stone near: straight to lifting one out of the ground, then the throw.
	FGiantStoneThrow G;
	G.StartFromGround();
	int32 FromGround = 0;
	for (int32 i = 0; i < 100 && G.IsBusy(); ++i)
	{
		const FGiantStoneThrow::FOutput Out = G.Update(0.05f, 0.f, 150.f, true);
		TestFalse(TEXT("nowhere to walk to"), Out.bMoveToStone);
		FromGround += Out.bRelease ? 1 : 0;
	}
	TestEqual(TEXT("one rock out of the ground thrown"), FromGround, 1);

	// Gait: a bigger giant walks and runs faster, his steps always at their natural pace; a walk can be outwalked, a run only outrun.
	for (float M = 4.f; M <= 8.f; M += 0.25f)
	{
		const float Walk = GiantGait::WalkSpeed(M), Run = GiantGait::RunSpeed(M);
		TestTrue(TEXT("bigger = faster"), GiantGait::WalkSpeed(M + 0.25f) > Walk && GiantGait::RunSpeed(M + 0.25f) > Run);
		TestTrue(TEXT("walks slower than the player"), Walk < AFPSCharacter::WalkSpeed);
		TestTrue(TEXT("runs faster than the player walks"), Run > AFPSCharacter::WalkSpeed);
		TestTrue(TEXT("walk clip for the walk, run clip for the run"), GiantGait::PlaysWalk(Walk, M) && !GiantGait::PlaysWalk(Run, M));
		TestNearlyEqual(TEXT("walk clip at 1x"), GiantGait::ClipRate(Walk, M, true), 1.f, 0.001f);
		TestNearlyEqual(TEXT("run clip a little heavier"), GiantGait::ClipRate(Run, M, false), GiantGait::RunRate, 0.001f);
	}

	// The stone lands on its target under gravity.
	const FVector From(0, 0, 500), Target(3000, 1000, 100);
	float Secs = 0.f;
	const FVector V = FGiantStoneThrow::LaunchVelocity(From, Target, Secs);
	const FVector Land = From + V * Secs + FVector(0, 0, -0.5f * 980.f * Secs * Secs);
	TestTrue(TEXT("lands on target"), FVector::Dist(Land, Target) < 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMoneyShopRulesTest, "AndroidGame2.Game.MoneyAndHeal", CastleDefenceFlags)
bool FMoneyShopRulesTest::RunTest(const FString& Parameters)
{
	// 100 EUR x enemy health / the first wave's small-winged flyer (200 HP); an assist pays 50 less.
	TestEqual(TEXT("reference flyer 100"), Rewards::EurosForKill(CastleSurvivalRules::SmallBaseHealth), 100);
	TestEqual(TEXT("80 HP spear creature 40"), Rewards::EurosForKill(80.f), 40);
	TestEqual(TEXT("giant 20x = 800"), Rewards::EurosForKill(1600.f), 800);
	TestEqual(TEXT("assist on a giant 750"), Rewards::Payout(1600.f, false, true), 750);
	TestEqual(TEXT("ally kill never touched: 0"), Rewards::Payout(1600.f, false, false), 0);

	// Heal: 40% of max health for 200, once per shop.
	float Health = 100.f;
	int32 Money = 150;
	bool bUsed = false;
	TestTrue(TEXT("can't afford it"), Shop::BuyHeal(Health, 240.f, Money, bUsed) == Shop::EResult::NotEnoughMoney && !bUsed);
	Money = 1000;
	TestTrue(TEXT("heal bought"), Shop::BuyHeal(Health, 240.f, Money, bUsed) == Shop::EResult::Ok && bUsed);
	TestNearlyEqual(TEXT("+96 (40% of 240)"), Health, 196.f, 0.01f);
	TestEqual(TEXT("paid 200"), Money, 800);
	TestTrue(TEXT("no second heal in the same shop"), Shop::BuyHeal(Health, 240.f, Money, bUsed) == Shop::EResult::AlreadyUsed && Money == 800);
	bUsed = false; // the next shop
	TestTrue(TEXT("tops up to max only"), Shop::BuyHeal(Health, 240.f, Money, bUsed) == Shop::EResult::Ok && FMath::IsNearlyEqual(Health, 240.f));
	bUsed = false;
	TestTrue(TEXT("full: nothing to heal, not used up"), Shop::BuyHeal(Health, 240.f, Money, bUsed) == Shop::EResult::Maxed && Money == 600 && !bUsed);

	// MAX HEALTH: +10% of the health now for 4000, each further one 10% dearer than the last; no limit.
	int32 Level = 0;
	Money = 3999;
	TestTrue(TEXT("max health: can't afford it"), Shop::BuyMaxHealth(Level, Money) == Shop::EResult::NotEnoughMoney && Level == 0 && Money == 3999);
	Money = 4000 + 4400 + 4840;
	const float Wanted[] = { 240.f, 264.f, 290.f, 319.f };
	for (int32 i = 0; i < 3; ++i)
	{
		TestEqual(FString::Printf(TEXT("max health after %d"), i), Shop::MaxHealthWith(240.f, Level), Wanted[i]);
		TestTrue(TEXT("bought"), Shop::BuyMaxHealth(Level, Money) == Shop::EResult::Ok);
	}
	TestEqual(TEXT("max health after 3"), Shop::MaxHealthWith(240.f, Level), Wanted[3]);
	TestEqual(TEXT("4000 + 4400 + 4840 paid"), Money, 0);
	TestTrue(TEXT("never a broken price"), Shop::MaxHealthCost(1000) > Shop::MaxHealthCost(50) && Shop::MaxHealthCost(50) > 400000);

	TestEqual(TEXT("castle map 20000"), Shop::CastleMapPrice, 20000);
	TestEqual(TEXT("upgrades start at 400"), Shop::UpgradeCost(0), 400);
	TestEqual(TEXT("laser 40000"), Shop::BuyPrice(EWeapon::Laser), 40000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlasterHeatTest, "AndroidGame2.Weapons.BlasterHeat", CastleDefenceFlags)
bool FBlasterHeatTest::RunTest(const FString& Parameters)
{
	const FWeaponSpec& B = FWeaponSpec::Get(EWeapon::Blaster);
	TestEqual(TEXT("60 shots in all"), B.TotalAmmo, 60);
	TestEqual(TEXT("3x damage"), B.Damage, 450.f);
	TestEqual(TEXT("3x blast"), B.BlastDamage, 270.f);

	// Simulate non-stop firing at level-0 blaster speeds (3-shot mag, 0.9 s interval, 2.0 s reload).
	auto ShotsToOverheat = [&](float SpeedMult) -> int32
	{
		FBlasterHeat H;
		int32 Shots = 0;
		for (int32 i = 0; i < 60 && !H.IsSmoking(); ++i)
		{
			H.OnShot();
			++Shots;
			if (H.IsSmoking())
			{
				break;
			}
			const bool bReload = (Shots % B.MagazineSize) == 0;
			const float Dt = (bReload ? B.ReloadTime : B.FireInterval) / SpeedMult;
			H.Tick(Dt, bReload);
		}
		return Shots;
	};
	const int32 Lv0Shots = ShotsToOverheat(1.f);
	const int32 FastShots = ShotsToOverheat(1.61f); // level 5 fire rate + reload speed
	TestTrue(TEXT("level-0 overheats at ~20 non-stop shots"), Lv0Shots >= 19 && Lv0Shots <= 21);
	TestTrue(TEXT("upgraded speed overheats in FEWER shots"), FastShots < Lv0Shots);

	// Cooling & smoking lockout
	FBlasterHeat H;
	for (int32 i = 0; i < 20 && !H.IsSmoking(); ++i)
	{
		H.OnShot();
	}
	TestTrue(TEXT("smoking locks firing"), H.IsSmoking() && !H.CanFire());
	H.Tick(FBlasterHeat::SmokeSeconds * 0.5f, false);
	TestTrue(TEXT("still smoking halfway"), H.IsSmoking());
	H.Tick(FBlasterHeat::SmokeSeconds, false);
	TestTrue(TEXT("cooled: can fire again"), H.CanFire() && H.Heat <= 0.f);

	// Passive cooling works even during short intervals
	FBlasterHeat S;
	S.OnShot();
	const float After1 = S.Heat;
	S.Tick(1.f, false);
	TestTrue(TEXT("heat drains slowly every second"), S.Heat < After1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphicsQualityTest, "AndroidGame2.Game.GraphicsQuality", CastleDefenceFlags)
bool FGraphicsQualityTest::RunTest(const FString& Parameters)
{
	using Q = EGraphicsQuality;
	TestTrue(TEXT("enemies: animate less often from nearer on lower settings"),
		FGameSettings::EnemyFarMetres(Q::Low) < FGameSettings::EnemyFarMetres(Q::Medium) && FGameSettings::EnemyFarMetres(Q::Medium) < FGameSettings::EnemyFarMetres(Q::Highest));
	TestEqual(TEXT("highest: from 60 m"), FGameSettings::EnemyFarMetres(Q::Highest), 60.f);
	TestTrue(TEXT("low: no enemy shadows"), !FGameSettings::EnemyShadows(Q::Low) && FGameSettings::EnemyShadows(Q::Highest));
	TestTrue(TEXT("highest: full-rate animation"), !FGameSettings::EnemyAnimThrottle(Q::Highest) && FGameSettings::EnemyAnimThrottle(Q::Low));
	TestTrue(TEXT("trees: 3D closer on lower settings"),
		FGameSettings::TreeNearMetres(Q::Low) < FGameSettings::TreeNearMetres(Q::Medium) && FGameSettings::TreeNearMetres(Q::Medium) < FGameSettings::TreeNearMetres(Q::Higher));
	TestEqual(TEXT("trees on the Lake, higher: the full models up to 125 m (user's wish)"), FGameSettings::TreeNearMetres(Q::Higher), 125.f);
	TestTrue(TEXT("... highest: on the whole map (user's wish)"), FGameSettings::TreeNearMetres(Q::Highest) > FMath::Sqrt(564.f * 564.f + 600.f * 600.f));
	TestEqual(TEXT("... in Castle Defence 50 m"), FGameSettings::TreeNearMetres(Q::Highest, false), 50.f);
	TestEqual(TEXT("labels"), FString(FGameSettings::GraphicsLabel(Q::Highest)), FString(TEXT("HIGHEST")));
	FGameSettings S;
	S.Enemies = S.Trees = Q::Higher;
	S.Clamp();
	TestTrue(TEXT("HIGHER is only for the trees"), S.Trees == Q::Higher && S.Enemies == Q::Highest);
	S.Enemies = EGraphicsQuality(9);
	S.Trees = EGraphicsQuality(7);
	S.Resolution = EResolution(9);
	S.Shadows = EShadowQuality(9);
	S.Post = EPostQuality(9);
	S.Clamp();
	TestTrue(TEXT("resolution clamped"), int32(S.Resolution) < int32(EResolution::Count));
	TestTrue(TEXT("shadows/post clamped"),
		int32(S.Shadows) < int32(EShadowQuality::Count) && int32(S.Post) < int32(EPostQuality::Count));
	TestEqual(TEXT("shadows off = cvar 0"), FGameSettings::ShadowQualityCVar(EShadowQuality::Off), 0);
	TestEqual(TEXT("shadows low = 256px"), FGameSettings::ShadowResolutionCVar(EShadowQuality::Low), 256);
	TestEqual(TEXT("shadows high = 512px"), FGameSettings::ShadowResolutionCVar(EShadowQuality::High), 512);
	TestEqual(TEXT("post fast = tonemapper 0, aniso 1"), FGameSettings::TonemapperQualityCVar(EPostQuality::Fast), 0);
	TestEqual(TEXT("post fast = aniso 1"), FGameSettings::MaxAnisotropyCVar(EPostQuality::Fast), 1);
	TestEqual(TEXT("post high = aniso 4"), FGameSettings::MaxAnisotropyCVar(EPostQuality::High), 4);
	TestEqual(TEXT("default resolution = the device profile's"), FGameSettings::ResolutionScale(FGameSettings().Resolution), 0.7f);
	TestEqual(TEXT("full shows the phone's numbers, long side first"), FGameSettings::ResolutionLabel(EResolution::Full, FIntPoint(1080, 2400)), FString(TEXT("2400x1080")));
	TestEqual(TEXT("full, screen unknown"), FGameSettings::ResolutionLabel(EResolution::Full, FIntPoint::ZeroValue), FString(TEXT("FULL")));
	TestEqual(TEXT("full = the screen's own"), FGameSettings::ResolutionScale(EResolution::Full), 0.f);
	const FIntPoint Redmi(1080, 2400);
	float Before = 0.f;
	for (const EResolution R : FGameSettings::ResolutionOrder())
	{
		TestTrue(TEXT("shown from the fewest lines to the most"), FGameSettings::PictureLines(R, Redmi) >= Before);
		Before = FGameSettings::PictureLines(R, Redmi);
	}
	TestEqual(TEXT("every resolution has its button"), FGameSettings::ResolutionOrder().Num(), int32(EResolution::Count));
	TestTrue(TEXT("360p has 360 lines"), FMath::IsNearlyEqual(FGameSettings::PictureLines(EResolution::P360, Redmi), 360.f, 0.5f));
	TestTrue(TEXT("clamped into range"), int32(S.Enemies) < int32(Q::Count) && int32(S.Trees) < int32(Q::Count));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAdaptiveResolutionTest, "AndroidGame2.Game.AdaptiveResolution", CastleDefenceFlags)
bool FAdaptiveResolutionTest::RunTest(const FString& Parameters)
{
	// A phone whose graphics chip needs FixedMs + PixelMs (at the chosen resolution) for a frame.
	auto Play = [](FAdaptiveResolution& A, float Seconds, float FixedMs, float PixelMs, float Lines)
	{
		int32 Changes = 0;
		for (float T = 0.f; T < Seconds;)
		{
			const float Ms = FixedMs + PixelMs * FMath::Square(A.GetShare());
			const float Old = A.GetShare();
			A.Tick(Ms / 1000.f, Ms, Lines);
			Changes += A.GetShare() != Old;
			T += Ms / 1000.f;
		}
		return Changes;
	};
	const float Goal = FAdaptiveResolution::GoalMs;
	FAdaptiveResolution A;
	Play(A, 10.f, 3.f, Goal * 0.6f, 1080.f);
	TestEqual(TEXT("fast enough: the resolution chosen"), A.GetShare(), 1.f);
	Play(A, 3.f, 3.f, Goal * 1.7f, 1080.f);
	TestTrue(TEXT("a heavy fight: lower within 3 s"), A.GetShare() < 1.f);
	TestTrue(TEXT("and fast again"), 3.f + Goal * 1.7f * FMath::Square(A.GetShare()) <= Goal);
	TestTrue(TEXT("no see-saw"), Play(A, 60.f, 3.f, Goal * 1.7f, 1080.f) <= 1);
	Play(A, 30.f, 3.f, Goal * 0.6f, 1080.f);
	TestEqual(TEXT("the fight is over: all lines again"), A.GetShare(), 1.f);
	Play(A, 20.f, 3.f, Goal * 40.f / 8.f, 504.f);
	TestTrue(TEXT("never fewer lines than the least"), A.GetShare() < 1.f && 504.f * A.GetShare() >= FAdaptiveResolution::MinLines);
	FAdaptiveResolution B;
	for (int32 i = 0; i < 200; ++i)
	{
		B.Tick(0.05f, i % 2 ? 0.f : 8.f, 1080.f);
	}
	TestEqual(TEXT("the processor is slow, not the graphics chip: no blur for nothing"), B.GetShare(), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFountainJetsTest, "AndroidGame2.Castle.FountainJets", CastleDefenceFlags)
bool FFountainJetsTest::RunTest(const FString& Parameters)
{
	using namespace FountainJetRules;
	const float Z0 = 100.f, Z1 = 174.f;
	for (int32 S = 0; S < Streams; ++S)
	{
		const FVector Top = PourPoint(S, 0.f, Z0, Z1);
		const FVector Bottom = PourPoint(S, 1.f, Z0, Z1);
		TestNearlyEqual(TEXT("starts at the bowl lip"), float(FVector2D(Top).Size()), 145.f, 1.f);
		TestNearlyEqual(TEXT("starts at the bowl height"), float(Top.Z), Z0 + 255.f, 1.f);
		TestNearlyEqual(TEXT("ends in the pool"), float(FVector2D(Bottom).Size()), 275.f, 1.f);
		TestNearlyEqual(TEXT("at the water"), float(Bottom.Z), Z1 - 15.f, 1.f);
		float LastZ = Top.Z;
		bool bFalls = true;
		for (int32 i = 1; i <= 10; ++i)
		{
			const float Z = PourPoint(S, i / 10.f, Z0, Z1).Z;
			bFalls &= Z <= LastZ + 0.01f;
			LastZ = Z;
		}
		TestTrue(TEXT("water only falls"), bFalls);
	}
	TestTrue(TEXT("top drops rise then fall"), TopPoint(0, 0.3f, Z0).Z > TopPoint(0, 0.f, Z0).Z && TopPoint(0, 1.f, Z0).Z < TopPoint(0, 0.f, Z0).Z);
	TestTrue(TEXT("cheap: few droplets"), Total <= 48);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleDefenceGrabTest, "AndroidGame2.Castle.FlyerGrab", CastleDefenceFlags)
bool FCastleDefenceGrabTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;
	namespace G = CastleSurvivalRules::Grab;
	// Who grabs: big wings, 400+ max health, 85%+ of it left.
	TestTrue(TEXT("big, 400, full"), G::CanGrab(true, true, 400.f, 400.f));
	TestTrue(TEXT("big, 500, exactly 85%"), G::CanGrab(true, true, 500.f, 425.f));
	TestFalse(TEXT("below 85%"), G::CanGrab(true, true, 500.f, 424.f));
	TestFalse(TEXT("small wings never"), G::CanGrab(true, false, 1000.f, 1000.f));
	TestFalse(TEXT("under 400 max health"), G::CanGrab(true, true, 399.f, 399.f));
	TestFalse(TEXT("not a castle flyer"), G::CanGrab(false, true, 1000.f, 1000.f));
	TestFalse(TEXT("wave 1 big flyer (375) can't"), G::CanGrab(true, true, WaveHealth(true, 1), WaveHealth(true, 1)));
	TestTrue(TEXT("wave 6 big flyer (412) can"), G::CanGrab(true, true, WaveHealth(true, 6), WaveHealth(true, 6)));
	// Lets go below 65%.
	TestFalse(TEXT("holds at 65%"), G::LetsGo(400.f, 260.f));
	TestTrue(TEXT("lets go below 65%"), G::LetsGo(400.f, 259.f));
	// Carried out over the nearest North / East / West edge, never the keep.
	TestTrue(TEXT("from the spawn: east or west"), FMath::Abs(G::ThrowDir(CastleLayout::PlayerSpawnXY()).Y) == 1.f);
	TestEqual(TEXT("terrace: north"), G::ThrowDir(FVector2D(28.f, 0.f)), FVector2D(1.f, 0.f));
	TestEqual(TEXT("west rampart: west"), G::ThrowDir(FVector2D(0.f, -28.f)), FVector2D(0.f, -1.f));
	TestTrue(TEXT("great hall: not south"), G::ThrowDir(FVector2D(-35.f, 3.f)).X >= 0.f);
	TestEqual(TEXT("ward's south roof: east or west, the road is close under the south edge"), G::ThrowDir(FVector2D(-89.f, 3.f)), FVector2D(0.f, 1.f));
	TestEqual(TEXT("just outside the back gate: not over the keep"), G::ThrowDir(FVector2D(-46.f, -3.f)), FVector2D(0.f, -1.f));
	// From anywhere walkable it is thrown within a few seconds, high over the walls when it crosses them.
	const FVector Starts[] = { FVector(CastleLayout::PlayerSpawnXY(), CastleLayout::GroundZ), FVector(4.f, 10.f, CastleLayout::GroundZ),
		FVector(31.f, -10.f, CastleLayout::TerraceZ), FVector(-35.f, 0.f, CastleLayout::GroundZ), FVector(0.f, 28.f, CastleLayout::RampartZ),
		FVector(-89.f, 0.f, CastleLayout::GroundZ), FVector(-48.f, 5.f, CastleLayout::GroundZ), FVector(-68.f, 0.f, CastleLayout::LowZ) };
	for (const FVector& S : Starts)
	{
		FVector P(S.X, S.Y, S.Z + 0.9f);
		const FVector2D Dir = G::ThrowDir(FVector2D(S));
		float T = 0.f;
		bool bLowOverWall = false;
		while (!G::ReadyToThrow(P) && T < 30.f)
		{
			const FVector Before = P;
			P = G::Step(P, Dir, 1.f / 30.f);
			T += 1.f / 30.f;
			const float Inside = CastleLayout::DistanceInsideCastle(P.X, P.Y);
			const bool bMovedOut = FVector2D::Distance(FVector2D(P), FVector2D(Before)) > 1e-4f;
			bLowOverWall |= bMovedOut && Inside < 3.5f && Inside > -2.f && P.Z < CastleLayout::RampartZ + 2.f;
		}
		TestTrue(FString::Printf(TEXT("thrown from (%.0f, %.0f) within 15 s (%.1f)"), S.X, S.Y, T), T < 15.f);
		TestTrue(TEXT("never skims the wall tops"), !bLowOverWall);
		TestTrue(TEXT("ends outside"), CastleLayout::DistanceInsideCastle(P.X, P.Y) <= -G::ThrowOutsideM);
		TestTrue(TEXT("no higher than the carry height"), P.Z <= G::CarryZ + 0.01f);
	}
	// A thrown victim is dead once it hits the valley far below, or after a while anyway.
	TestFalse(TEXT("still in the air"), G::FellOff(20.f, 1.5f));
	TestTrue(TEXT("landed in the valley"), G::FellOff(0.5f, 3.5f));
	TestTrue(TEXT("timed out"), G::FellOff(20.f, G::DeadAfterSeconds));
	const float Drop = CastleLayout::GroundZ - CastleLayout::TerrainHeight(CastleLayout::WallNorthX + 25.f, 0.f);
	TestTrue(FString::Printf(TEXT("it is a long way down (%.0f m)"), Drop), Drop > 40.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleRecordTest, "AndroidGame2.Castle.Record",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCastleRecordTest::RunTest(const FString& Parameters)
{
	namespace R = CastleSurvivalRules;
	TestEqual(TEXT("never played"), R::RecordLine(0, 0), FString(TEXT("RECORD: -")));
	TestEqual(TEXT("fell on day 1"), R::RecordLine(2, 0), FString(TEXT("RECORD: day 1 reached")));
	TestEqual(TEXT("fell on day 5"), R::RecordLine(R::FirstWaveOfDay(5), 4), FString(TEXT("RECORD: day 5 reached")));
	TestEqual(TEXT("day 4 beaten, fell in day 5's calm"), R::RecordLine(4 * R::WavesPerDay, 4), FString(TEXT("RECORD: day 5 reached")));
	TestEqual(TEXT("beaten"), R::RecordLine(R::TotalWaves, R::Days), FString(TEXT("RECORD: beaten")));

	// The victory screen's time is the whole one only with every day in it.
	FRunStats Run;
	for (int32 Day = 1; Day < R::Days; ++Day)
	{
		Run.Tick(10.f, Day);
	}
	TestFalse(TEXT("the last day is missing"), Run.IsWhole(R::Days));
	Run.Tick(10.f, R::Days);
	TestTrue(TEXT("all days"), Run.IsWhole(R::Days));
	Run.Seconds = FRunStats::Unknown;
	TestFalse(TEXT("an older save"), Run.IsWhole(R::Days));
	return true;
}

#endif
