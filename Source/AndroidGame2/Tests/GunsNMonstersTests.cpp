#include "Misc/AutomationTest.h"

#include "Audio/SoundSynth.h"
#include "Enemy/SpiderEnemy.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/GameSettings.h"
#include "Game/LevelPlan.h"
#include "Game/TestRules.h"
#include "Player/Weapons.h"

namespace GunsNMonstersTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDifficultySettingTest, "AndroidGame2.Game.DifficultySetting", GunsNMonstersTestsLocal::Flags)
bool FDifficultySettingTest::RunTest(const FString& Parameters)
{
	FGameSettings S;
	TestNearlyEqual(TEXT("default 0.0"), S.Difficulty, 0.f, 0.001f);
	TestNearlyEqual(TEXT("default 1.0x"), S.DifficultyScale(), 1.f, 0.001f);
	TestEqual(TEXT("default label"), S.DifficultyLabel(), FString(TEXT("0.0")));

	S.SetDifficultyFromSlider(1.f);
	TestNearlyEqual(TEXT("+10.0 at max"), S.Difficulty, 10.f, 0.001f);
	TestNearlyEqual(TEXT("+10 -> +1000% more = 11x"), S.DifficultyScale(), 11.f, 0.001f);
	TestEqual(TEXT("+10.0 label"), S.DifficultyLabel(), FString(TEXT("+10.0")));

	S.SetDifficultyFromSlider(0.f);
	TestNearlyEqual(TEXT("-10.0 at min"), S.Difficulty, -10.f, 0.001f);
	TestNearlyEqual(TEXT("-10 -> exact inverse 1/11x"), S.DifficultyScale(), 1.f / 11.f, 0.001f);
	TestEqual(TEXT("-10.0 label"), S.DifficultyLabel(), FString(TEXT("-10.0")));

	S.Difficulty = -8.5f;
	TestEqual(TEXT("-8.5 label"), S.DifficultyLabel(), FString(TEXT("-8.5")));
	S.Difficulty = 7.3f;
	TestEqual(TEXT("+7.3 label"), S.DifficultyLabel(), FString(TEXT("+7.3")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleBossBruteTest, "AndroidGame2.Castle.BossBrute", GunsNMonstersTestsLocal::Flags)
bool FCastleBossBruteTest::RunTest(const FString& Parameters)
{
	namespace B = CastleSurvivalRules::BossBrute;
	TestNearlyEqual(TEXT("2x brute scale"), B::Scale, VariantRules::Scale(EEnemyVariant::Brute) * 2.f, 0.001f);
	TestNearlyEqual(TEXT("10x brute health"), B::Health, 100.f * VariantRules::HealthFactor(EEnemyVariant::Brute) * 10.f, 0.1f);
	TestNearlyEqual(TEXT("15% faster than brute"), B::RunSpeedCmS, 770.f * VariantRules::SpeedFactor(EEnemyVariant::Brute) * 1.15f, 0.1f);

	// Ballistic jump reaches 3 m high and 5 m horizontal distance.
	const FVector V = B::JumpVelocity(FVector2D(1.f, 0.f));
	const float MaxH = (V.Z * V.Z) / (2.f * B::GravityCmS2);
	const float AirT = 2.f * V.Z / B::GravityCmS2;
	const float Dist = V.X * AirT;
	TestNearlyEqual(TEXT("3 m jump height"), MaxH, 300.f, 1.f);
	TestNearlyEqual(TEXT("5 m jump distance"), Dist, 500.f, 1.f);

	// 60 m straight sprint limit -> tired -> walks and recovers fully in 12 s.
	B::FStamina St;
	TestTrue(TEXT("starts fresh"), St.CanRunAndJump());
	St.Tick(1.f, true, 5999.f);
	TestTrue(TEXT("still running under 60 m"), St.CanRunAndJump());
	St.Tick(0.1f, true, 2.f);
	TestFalse(TEXT("tired at 60 m"), St.CanRunAndJump());
	St.Tick(11.5f, false, 0.f);
	TestFalse(TEXT("not yet recovered at 11.5 s"), St.CanRunAndJump());
	St.Tick(0.6f, false, 0.f);
	TestTrue(TEXT("fully recovered after 12 s"), St.CanRunAndJump());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVictoryAndKillSoundsTest, "AndroidGame2.Audio.VictoryAndKill", GunsNMonstersTestsLocal::Flags)
bool FVictoryAndKillSoundsTest::RunTest(const FString& Parameters)
{
	const TArray<int16> Vic = SoundSynth::VictoryFanfare();
	const float VicSec = float(Vic.Num()) / SoundSynth::SampleRate;
	TestTrue(TEXT("victory fanfare ~5 seconds"), VicSec >= 4.8f && VicSec <= 5.2f);
	TestTrue(TEXT("victory fanfare audible"), SoundSynth::Peak(Vic) > 8000);

	const TArray<int16> Kill = SoundSynth::KillConfirm(false);
	const TArray<int16> Assist = SoundSynth::KillConfirm(true);
	TestTrue(TEXT("kill confirm audible"), SoundSynth::Peak(Kill) > 5000);
	TestTrue(TEXT("assist confirm audible"), SoundSynth::Peak(Assist) > 4000);
	TestTrue(TEXT("kill pitch higher than assist"), SoundSynth::ZeroCrossingRate(Kill) > SoundSynth::ZeroCrossingRate(Assist));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FContinuousShockAndSpiderTest, "AndroidGame2.Game.ShockAndSpider", GunsNMonstersTestsLocal::Flags)
bool FContinuousShockAndSpiderTest::RunTest(const FString& Parameters)
{
	const FWeaponSpec& Shock = FWeaponSpec::Get(EWeapon::Shock);
	TestTrue(TEXT("shock gun is continuous"), Shock.IsContinuous());
	TestEqual(TEXT("shock gun continuous battery = 600"), Shock.MagazineSize, 600);
	TestEqual(TEXT("shock gun total ammo = 600"), Shock.TotalAmmo, 600);

	TestEqual(TEXT("Lake max day is 12"), LevelPlans::MaxLakeDays, 12);
	TestEqual(TEXT("Spider has 20 body hairs"), SpiderRules::NumBodyHairs, 20);
	TestEqual(TEXT("Spider listed in TestRules"), TestRules::Option(12).Kind, EEnemyKind::Spider);
	return true;
}
