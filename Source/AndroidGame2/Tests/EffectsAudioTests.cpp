#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Audio/GameAudio.h"
#include "Audio/SoundSynth.h"
#include "Game/SpawnRules.h"
#include "Player/Footsteps.h"
#include "Player/ShotEffects.h"
#include "Player/Weapons.h"
#include "World/LakeTerrain.h"

namespace
{
	constexpr EAutomationTestFlags FxTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallGunTest, "AndroidGame2.Player.WallGun", FxTestFlags)
bool FWallGunTest::RunTest(const FString& Parameters)
{
	const FWeaponSpec& Wall = FWeaponSpec::Get(EWeapon::WallGun);
	TestTrue(TEXT("Wall gun builds walls, does no damage"), Wall.bBuildsWall && Wall.Damage == 0.f && Wall.MagazineSize > 0);
	TestFalse(TEXT("Other guns don't"), FWeaponSpec::Get(EWeapon::Pistol).bBuildsWall);
	TestEqual(TEXT("Wall 5.5 m wide"), WallRules::WidthCm, 550.f);
	TestEqual(TEXT("Wall 3 m tall"), WallRules::HeightCm, 300.f);

	float Yaw = 0.f;
	const FVector Base = WallRules::Placement(FVector(0, 0, 100), FVector(2000, 0, 30), Yaw);
	TestTrue(TEXT("Stands where the shot landed"), Base.Equals(FVector(2000, 0, 30), 0.1f));
	// Shooting along +X: the wall runs along Y (its local X turned 90 degrees), facing the shooter.
	TestTrue(TEXT("Across the line of fire"), FMath::IsNearlyEqual(FMath::Abs(FMath::Fmod(Yaw, 180.f)), 90.f, 0.1f));
	const FVector Near = WallRules::Placement(FVector(0, 0, 100), FVector(50, 0, 30), Yaw);
	TestTrue(TEXT("Never right on top of the player"), FVector::Dist2D(Near, FVector::ZeroVector) >= WallRules::MinDistanceCm - 0.1f);
	TestEqual(TEXT("Pick-up sign normal size up close"), PickupRules::SignScale(FVector(200, 0, 0), FVector::ZeroVector), 1.f);
	TestEqual(TEXT("... 2x at 30 m"), PickupRules::SignScale(FVector(3000, 0, 0), FVector::ZeroVector), 2.f);
	TestEqual(TEXT("... capped far away"), PickupRules::SignScale(FVector(100000, 0, 0), FVector::ZeroVector), PickupRules::MaxSignScale);
	TestTrue(TEXT("Min distance clears the wall's thickness and the capsule"), WallRules::MinDistanceCm > WallRules::ThicknessCm + 34.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShotFxTest, "AndroidGame2.Player.ShotEffects", FxTestFlags)
bool FShotFxTest::RunTest(const FString& Parameters)
{
	using namespace ShotFx;
	TestTrue(TEXT("Ground -> dirt"), SurfaceForMaterialName(TEXT("M_Terrain")).Kind == EImpactKind::Dirt);
	TestTrue(TEXT("House brick -> dust"), SurfaceForMaterialName(TEXT("MI_Brick M_WorldTex")).Kind == EImpactKind::Dust);
	TestTrue(TEXT("... in brick red"), SurfaceForMaterialName(TEXT("MI_Brick M_WorldTex")).Color.R > 2.f * SurfaceForMaterialName(TEXT("MI_Brick M_WorldTex")).Color.B);
	TestTrue(TEXT("White plaster -> white dust"), SurfaceForMaterialName(TEXT("MI_Plaster")).Color.G > 0.8f);
	TestTrue(TEXT("Metal -> sparks"), SurfaceForMaterialName(TEXT("MI_Metal")).Kind == EImpactKind::Sparks);
	TestTrue(TEXT("Glass -> glass"), SurfaceForMaterialName(TEXT("MI_Glass M_WorldTex")).Kind == EImpactKind::Glass);
	TestTrue(TEXT("Tree bark -> brown"), SurfaceForMaterialName(TEXT("MI_QT_Bark")).Color.R > SurfaceForMaterialName(TEXT("MI_QT_Bark")).Color.B);

	FVector P;
	TestTrue(TEXT("Shot down into the lake crosses the surface"), WaterCrossing(FVector(0, 0, 200), FVector(400, 0, -200), 0.f, P));
	TestTrue(TEXT("... half way"), P.Equals(FVector(200, 0, 0), 0.1f));
	TestFalse(TEXT("Shot above the water doesn't"), WaterCrossing(FVector(0, 0, 200), FVector(400, 0, 50), 0.f, P));

	TestTrue(TEXT("Tracer visible even point blank"), TracerFlightTime(100.f) >= 0.1f);
	TestTrue(TEXT("Tracer not sluggish far away"), TracerFlightTime(40000.f) <= 0.35f);

	// The five landing sounds.
	TestTrue(TEXT("Flesh"), SoundFor(EImpactKind::Blood) == SoundSynth::EImpactSound::Flesh);
	TestTrue(TEXT("Dirt"), SoundFor(EImpactKind::Dirt) == SoundSynth::EImpactSound::Dirt);
	TestTrue(TEXT("Wall"), SoundFor(EImpactKind::Dust) == SoundSynth::EImpactSound::Wall);
	TestTrue(TEXT("Water"), SoundFor(EImpactKind::Water) == SoundSynth::EImpactSound::Water);
	TestTrue(TEXT("Glass"), SoundFor(EImpactKind::Glass) == SoundSynth::EImpactSound::Glass);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSoundSynthTest, "AndroidGame2.Audio.Synth", FxTestFlags)
bool FSoundSynthTest::RunTest(const FString& Parameters)
{
	auto Audible = [this](const TCHAR* What, const TArray<int16>& Pcm, float MaxSeconds)
	{
		TestTrue(FString(What) + TEXT(": audible"), SoundSynth::Peak(Pcm) > 8000);
		TestTrue(FString(What) + TEXT(": short"), Pcm.Num() > 0 && Pcm.Num() <= int32(MaxSeconds * SoundSynth::SampleRate));
	};
	for (int32 W = 0; W < int32(EWeapon::Count); ++W)
	{
		Audible(FWeaponSpec::Get(EWeapon(W)).Name, SoundSynth::GunShot(EWeapon(W)), 0.6f);
	}
	// Reloading: as long as the reload itself (faster with upgrades), different for every kind of gun.
	TArray<TArray<int16>> Reloads;
	for (int32 W = 0; W < int32(EWeapon::Count); ++W)
	{
		const FWeaponSpec& Spec = FWeaponSpec::Get(EWeapon(W));
		if (Spec.ReloadTime > 0.f)
		{
			Audible(Spec.Name, SoundSynth::Reload(EWeapon(W), Spec.ReloadTime), Spec.ReloadTime + 0.01f);
			Audible(Spec.Name, SoundSynth::Reload(EWeapon(W), Spec.ReloadTime / 1.6f), Spec.ReloadTime / 1.6f + 0.01f);
			if (LooksLike(EWeapon(W)) == EWeapon(W))
			{
				const TArray<int16> Pcm = SoundSynth::Reload(EWeapon(W), 2.f);
				TestFalse(FString(Spec.Name) + TEXT(": its own reload sound"), Reloads.Contains(Pcm));
				Reloads.Add(Pcm);
			}
		}
	}
	TestNotEqual(TEXT("Each gun sounds different"), SoundSynth::GunShot(EWeapon::Pistol).Num(), SoundSynth::GunShot(EWeapon::Shotgun).Num());
	for (int32 S = 0; S < int32(SoundSynth::EImpactSound::Count); ++S)
	{
		Audible(TEXT("Impact"), SoundSynth::Impact(SoundSynth::EImpactSound(S), 0), 0.6f);
	}
	for (int32 S = 0; S < int32(Footsteps::ESurface::Count); ++S)
	{
		Audible(TEXT("Step"), Footsteps::Synthesize(Footsteps::ESurface(S), 1), 0.3f);
	}
	Audible(TEXT("Hiss"), SoundSynth::Hiss(0), 1.1f);
	const TArray<int16> AnaRoar0 = SoundSynth::AnacondaRoar(0);
	const TArray<int16> AnaRoar1 = SoundSynth::AnacondaRoar(1);
	Audible(TEXT("Anaconda roar 0"), AnaRoar0, 4.2f);
	Audible(TEXT("Anaconda roar 1"), AnaRoar1, 4.2f);
	TestTrue(TEXT("Anaconda roar has strong loudness"), SoundSynth::Loudness(AnaRoar0) > 2000.f);
	TestNotEqual(TEXT("Anaconda roar differs from giant roar"), AnaRoar0, SoundSynth::GiantRoar(0));
	Audible(TEXT("Wall rising"), SoundSynth::WallRise(), 0.6f);
	Audible(TEXT("Landmine click"), SoundSynth::MineClick(), 0.25f);

	const TArray<int16> Small = SoundSynth::DeathYell(SoundSynth::CreatureVoice(0), 0);
	const TArray<int16> Giant = SoundSynth::DeathYell(SoundSynth::GiantVoice(0), 0);
	Audible(TEXT("Creature yell"), Small, 1.f);
	Audible(TEXT("Giant yell"), Giant, 1.6f);
	Audible(TEXT("Snake yell"), SoundSynth::DeathYell(SoundSynth::SnakeVoice(0), 0), 1.2f);
	Audible(TEXT("Grunt"), SoundSynth::HurtGrunt(SoundSynth::CreatureVoice(1), 1), 0.6f);
	TestTrue(TEXT("Giant's voice far deeper"), SoundSynth::GiantVoice(2).PitchHz < 0.4f * SoundSynth::CreatureVoice(2).PitchHz);
	TestTrue(TEXT("... and it sounds lower"), SoundSynth::ZeroCrossingRate(Giant) < SoundSynth::ZeroCrossingRate(Small));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemySoundRulesTest, "AndroidGame2.Audio.EnemySounds", FxTestFlags)
bool FEnemySoundRulesTest::RunTest(const FString& Parameters)
{
	using namespace EnemySounds;
	TestTrue(TEXT("Small creatures cry out on any hit"), ShouldGrunt(EVoiceKind::Creature, 5.f, 90.f, 100.f));
	TestTrue(TEXT("Snakes too"), ShouldGrunt(EVoiceKind::Snake, 5.f, 90.f, 100.f));
	TestFalse(TEXT("Healthy giant shrugs off a small hit"), ShouldGrunt(EVoiceKind::Giant, 40.f, 3000.f, 4000.f));
	TestTrue(TEXT("Giant grunts at a big hit (>10%)"), ShouldGrunt(EVoiceKind::Giant, 500.f, 3000.f, 4000.f));
	TestTrue(TEXT("Giant grunts when below 40%"), ShouldGrunt(EVoiceKind::Giant, 40.f, 1500.f, 4000.f));
	TestFalse(TEXT("The dead yell instead"), ShouldGrunt(EVoiceKind::Creature, 50.f, 0.f, 100.f));

	TestTrue(TEXT("Footsteps: grass on plain ground"), Footsteps::SurfaceFor(true, FLinearColor(0, 0, 0, 1)) == Footsteps::ESurface::Grass);
	TestTrue(TEXT("Footsteps: dirt on paths"), Footsteps::SurfaceFor(true, FLinearColor(0, 0, 0.85f, 1)) == Footsteps::ESurface::Dirt);
	TestTrue(TEXT("Footsteps: floor off the ground"), Footsteps::SurfaceFor(false, FLinearColor(0, 0, 0, 1)) == Footsteps::ESurface::Floor);

	TestTrue(TEXT("7 m giants wade the lake"), SpawnRules::GiantWadesLake(7.f) && SpawnRules::GiantWadesLake(8.f));
	TestFalse(TEXT("Smaller ones walk round"), SpawnRules::GiantWadesLake(6.9f));

	SpawnRules::FLakeSnakeClock Clock;
	TestFalse(TEXT("No lake snake before 2 minutes"), Clock.Tick(119.f, true));
	TestFalse(TEXT("Waits while the player is off the ground"), Clock.Tick(5.f, false));
	TestTrue(TEXT("... and comes once they stand on it"), Clock.Tick(0.1f, true));
	TestFalse(TEXT("Then another 2 minutes"), Clock.Tick(60.f, true));
	const FLakeTerrain Terrain;
	const FVector2D Player = Terrain.PlayerSpawnXY();
	const FVector2D Up = SpawnRules::LakeSnakeSpawn(Terrain, Player);
	TestTrue(TEXT("Lake snake comes up in the water"), Terrain.ShoreDistance(Up.X, Up.Y) < -3.f);
	TestTrue(TEXT("... near the player"), FVector2D::Distance(Up, Player) < 40.f);
	return true;
}

#include "Game/GameSettings.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSettingsTest, "AndroidGame2.UI.Settings", FxTestFlags)
bool FGameSettingsTest::RunTest(const FString& Parameters)
{
	FGameSettings S;
	TestEqual(TEXT("Sounds on by default"), S.EffectiveSoundVolume(), S.SoundVolume);
	S.bSounds = false;
	TestEqual(TEXT("Sounds off = silent"), S.EffectiveSoundVolume(), 0.f);
	S.bMusic = false;
	TestEqual(TEXT("Music off = silent"), S.EffectiveMusicVolume(), 0.f);
	S.SetSensitivityFromSlider(0.f);
	TestEqual(TEXT("Slider left = slowest look"), S.Sensitivity, FGameSettings::MinSensitivity);
	S.SetSensitivityFromSlider(1.f);
	TestEqual(TEXT("Slider right = fastest look"), S.Sensitivity, FGameSettings::MaxSensitivity);
	S.SetSensitivityFromSlider(0.2857f);
	TestEqual(TEXT("Middle-ish lands on a round number"), S.SensitivityLabel(), FString(TEXT("1.0")));
	TestTrue(TEXT("Slider position round-trips"), FMath::IsNearlyEqual(S.SensitivityToSlider(), (1.f - 0.2f) / 2.8f, 0.01f));
	TestFalse(TEXT("Auto fire off by default (user's wish)"), FGameSettings().bAutoFire);
	TestTrue(TEXT("Strangers don't see the IP address by default"), FGameSettings().bRelay);
	S.SoundVolume = 3.f;
	S.Clamp();
	TestEqual(TEXT("Volume clamped"), S.SoundVolume, 1.f);
	return true;
}

#include "Enemy/MosquitoEnemy.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNightMosquitoTest, "AndroidGame2.Lake.NightMosquito", FxTestFlags)
bool FNightMosquitoTest::RunTest(const FString& Parameters)
{
	// Every 1.5-3 minutes at night, a fresh random wait each time; never by day.
	FRandomStream Rng(7);
	SpawnRules::FNightMosquitoClock Day;
	TestFalse(TEXT("No mosquitoes by day"), Day.Tick(1000.f, false, Rng));
	TestEqual(TEXT("... the clock doesn't run by day"), Day.Time, 0.f);
	float MinGap = 1e9f, MaxGap = 0.f;
	SpawnRules::FNightMosquitoClock Night;
	float Since = 0.f;
	int32 Count = 0;
	for (int32 Step = 0; Step < 20 * 60 * 60; ++Step) // an hour of night in 1/20 s steps
	{
		Since += 0.05f;
		if (Night.Tick(0.05f, true, Rng))
		{
			MinGap = FMath::Min(MinGap, Since);
			MaxGap = FMath::Max(MaxGap, Since);
			Since = 0.f;
			++Count;
		}
	}
	TestTrue(TEXT("Never sooner than 1.5 minutes"), MinGap >= 89.9f);
	TestTrue(TEXT("Never later than 3 minutes"), MaxGap <= 180.1f);
	TestTrue(TEXT("The wait varies"), MaxGap - MinGap > 20.f);
	TestTrue(TEXT("20-40 an hour"), Count >= 20 && Count <= 40);

	// The buzz: a seamless 1 s loop, a high whine.
	const TArray<int16> Buzz = SoundSynth::MosquitoBuzz();
	TestEqual(TEXT("Buzz is one loop long"), Buzz.Num(), FMath::RoundToInt(SoundSynth::MosquitoBuzzSeconds * SoundSynth::SampleRate));
	TestTrue(TEXT("Buzz is loud enough"), SoundSynth::Peak(Buzz) > 15000);
	TestTrue(TEXT("Buzz is a high whine"), SoundSynth::ZeroCrossingRate(Buzz) > 600.f);
	// The end runs into the start like any two neighbouring samples do (no click when it loops).
	int32 MaxStep = 0;
	for (int32 i = 1; i < Buzz.Num(); ++i)
	{
		MaxStep = FMath::Max(MaxStep, FMath::Abs(int32(Buzz[i]) - int32(Buzz[i - 1])));
	}
	const int32 Join = FMath::Abs(int32(Buzz[0]) - int32(Buzz.Last()));
	TestTrue(TEXT("Buzz loops seamlessly"), Join <= MaxStep);
	TestTrue(TEXT("Heard from ~35 m"), MosquitoRules::BuzzNearCm + MosquitoRules::BuzzFalloffCm >= 3000.f);
	TestTrue(TEXT("A dive whines higher"), MosquitoRules::BuzzPitch(1300.f, false) > MosquitoRules::BuzzPitch(700.f, false));
	return true;
}

#endif
