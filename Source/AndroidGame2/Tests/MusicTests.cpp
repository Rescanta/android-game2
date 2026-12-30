#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Audio/MusicRules.h"
#include "Player/HealthRegen.h"
#include "Game/GameSettings.h"
#include "Sound/SoundWave.h"
#include "GameFramework/Actor.h"
#include "UObject/UObjectIterator.h"
#include "Audio/GameAudio.h"

namespace
{
	constexpr EAutomationTestFlags MusicTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	void AppendU16(TArray<uint8>& Out, uint16 V)
	{
		Out.Add(uint8(V & 0xFF));
		Out.Add(uint8((V >> 8) & 0xFF));
	}

	void AppendU32(TArray<uint8>& Out, uint32 V)
	{
		Out.Add(uint8(V & 0xFF));
		Out.Add(uint8((V >> 8) & 0xFF));
		Out.Add(uint8((V >> 16) & 0xFF));
		Out.Add(uint8((V >> 24) & 0xFF));
	}

	void AppendTag(TArray<uint8>& Out, const char* Tag)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			Out.Add(uint8(Tag[i]));
		}
	}

	TArray<uint8> MakeTestWav(uint16 Format, uint16 Channels, uint32 SampleRate, uint16 Bits, uint32 DataBytes, bool bWithExtraJunkChunk)
	{
		TArray<uint8> Wav;
		AppendTag(Wav, "RIFF");
		AppendU32(Wav, 0); // patched below
		AppendTag(Wav, "WAVE");

		if (bWithExtraJunkChunk)
		{
			AppendTag(Wav, "JUNK");
			AppendU32(Wav, 6);
			for (int32 i = 0; i < 6; ++i)
			{
				Wav.Add(0xAB);
			}
		}

		AppendTag(Wav, "fmt ");
		AppendU32(Wav, 16);
		AppendU16(Wav, Format);
		AppendU16(Wav, Channels);
		AppendU32(Wav, SampleRate);
		AppendU32(Wav, SampleRate * Channels * (Bits / 8));
		AppendU16(Wav, Channels * (Bits / 8));
		AppendU16(Wav, Bits);

		AppendTag(Wav, "data");
		AppendU32(Wav, DataBytes);
		for (uint32 i = 0; i < DataBytes; ++i)
		{
			Wav.Add(uint8(i & 0xFF));
		}

		const uint32 RiffSize = uint32(Wav.Num() - 8);
		Wav[4] = uint8(RiffSize & 0xFF);
		Wav[5] = uint8((RiffSize >> 8) & 0xFF);
		Wav[6] = uint8((RiffSize >> 16) & 0xFF);
		Wav[7] = uint8((RiffSize >> 24) & 0xFF);
		return Wav;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMusicRulesTest, "AndroidGame2.Audio.MusicRules", MusicTestFlags)
bool FMusicRulesTest::RunTest(const FString& Parameters)
{
	// 0. Main menu plays the dedicated upbeat 16-bit Menu track (unless custom music is set)
	FMusicStateInput MenuIn;
	MenuIn.Mode = EMusicMode::Lake;
	MenuIn.bInMenu = true;
	TestTrue(TEXT("Main menu -> Menu track"), MusicRules::SelectTrack(MenuIn) == EMusicTrack::Menu);
	MenuIn.bHasCustomMusic = true;
	TestTrue(TEXT("Custom overrides Main menu too"), MusicRules::SelectTrack(MenuIn) == EMusicTrack::Custom);

	// 1. Lake map: normal vs intense (<30% HP AND remaining enemies > 0)
	FMusicStateInput In;
	In.Mode = EMusicMode::Lake;
	In.bInMenu = false;
	In.bPlaying = true;
	In.bPlayerAlive = true;
	In.PlayerMaxHealth = 240.f;
	In.PlayerHealth = 240.f;
	In.RemainingEnemies = 10;
	TestTrue(TEXT("Lake full HP -> Lake normal"), MusicRules::SelectTrack(In) == EMusicTrack::Lake);

	// Exact 30% boundary: 72 / 240 = 0.30 -> NOT intense (must be lower than 30%)
	In.PlayerHealth = 72.f;
	TestTrue(TEXT("Lake exact 30% HP -> still Lake normal"), MusicRules::SelectTrack(In) == EMusicTrack::Lake);

	// Below 30% with remaining enemies -> LakeIntense!
	In.PlayerHealth = 71.5f;
	TestTrue(TEXT("Lake <30% HP with enemies -> Lake intense"), MusicRules::SelectTrack(In) == EMusicTrack::LakeIntense);

	// Below 30% with NO remaining enemies -> back to normal Lake!
	In.RemainingEnemies = 0;
	TestTrue(TEXT("Lake <30% HP with 0 enemies -> Lake normal"), MusicRules::SelectTrack(In) == EMusicTrack::Lake);

	// Below 30% with enemies, but dead or not playing (menu/briefing/day-end) -> normal Lake
	In.RemainingEnemies = 5;
	In.bPlayerAlive = false;
	TestTrue(TEXT("Lake dead -> Lake normal"), MusicRules::SelectTrack(In) == EMusicTrack::Lake);
	In.bPlayerAlive = true;
	In.bPlaying = false;
	TestTrue(TEXT("Lake not playing (day end) -> Lake normal"), MusicRules::SelectTrack(In) == EMusicTrack::Lake);

	// The screen before a Lake day: the calm track on every day; CONTINUE brings the day's own music
	In.bInBriefing = true;
	TestTrue(TEXT("Lake briefing -> calm track"), MusicRules::SelectTrack(In) == EMusicTrack::LakeBriefing);
	In.Day = MusicRules::LakeLateFromDay;
	TestTrue(TEXT("Late Lake briefing -> calm track"), MusicRules::SelectTrack(In) == EMusicTrack::LakeBriefing);
	In.Day = 1;
	In.Mode = EMusicMode::Castle;
	TestTrue(TEXT("Castle briefing keeps the castle music"), MusicRules::SelectTrack(In) == EMusicTrack::Castle);
	In.Mode = EMusicMode::Lake;
	In.bInBriefing = false;
	In.bPlaying = true;
	In.PlayerHealth = 240.f;
	TestTrue(TEXT("CONTINUE -> Lake music"), MusicRules::SelectTrack(In) == EMusicTrack::Lake);

	// 2. Castle Defence: normal vs intense (<30% HP AND remaining enemies > 0)
	In.Mode = EMusicMode::Castle;
	In.bPlaying = true;
	In.bPlayerAlive = true;
	In.PlayerHealth = 240.f;
	In.RemainingEnemies = 6;
	TestTrue(TEXT("Castle full HP -> Castle normal"), MusicRules::SelectTrack(In) == EMusicTrack::Castle);

	In.PlayerHealth = 50.f; // 20.8% HP
	TestTrue(TEXT("Castle <30% HP with enemies -> Castle intense"), MusicRules::SelectTrack(In) == EMusicTrack::CastleIntense);

	// Prep phase (0 enemies remaining) -> normal Castle even at low HP
	In.RemainingEnemies = 0;
	TestTrue(TEXT("Castle prep / 0 enemies -> Castle normal"), MusicRules::SelectTrack(In) == EMusicTrack::Castle);

	// Labyrinth mode plays its own slow 16-bit Labyrinth track (even at low HP with enemies),
	// switching to the boss track while the brute with the axe is after the player.
	In.Mode = EMusicMode::Labyrinth;
	TestTrue(TEXT("Labyrinth -> Labyrinth track"), MusicRules::SelectTrack(In) == EMusicTrack::Labyrinth);
	In.RemainingEnemies = 6;
	TestTrue(TEXT("Labyrinth at low HP with enemies -> still Labyrinth track"), MusicRules::SelectTrack(In) == EMusicTrack::Labyrinth);
	In.bBossActive = true;
	TestTrue(TEXT("... and the boss's while the brute with the axe is after the player"), MusicRules::SelectTrack(In) == EMusicTrack::BossCastle);
	In.bBossActive = false;

	// 3. FOG, RUINS, GRAND CASTLE and NOTHINGNESS: their own track, also at low HP (intense only for Lake and Castle Defence)
	In.Mode = EMusicMode::Fog;
	TestTrue(TEXT("Fog -> Fog track"), MusicRules::SelectTrack(In) == EMusicTrack::Fog);
	In.Mode = EMusicMode::Ruins;
	TestTrue(TEXT("Ruins -> Ruins track"), MusicRules::SelectTrack(In) == EMusicTrack::Ruins);
	In.Mode = EMusicMode::GrandCastle;
	TestTrue(TEXT("GrandCastle -> GrandCastle track"), MusicRules::SelectTrack(In) == EMusicTrack::GrandCastle);
	In.Mode = EMusicMode::Nothingness;
	TestTrue(TEXT("Nothingness -> Nothingness track"), MusicRules::SelectTrack(In) == EMusicTrack::Nothingness);
	In.bInMenu = true;
	TestTrue(TEXT("Main menu over any map -> Menu track"), MusicRules::SelectTrack(In) == EMusicTrack::Menu);
	In.bInMenu = false;

	// 4. Custom music replaces ALL built-in musics (both modes, normal and intense)
	In.bHasCustomMusic = true;
	In.Mode = EMusicMode::Lake;
	TestTrue(TEXT("Custom overrides Lake intense"), MusicRules::SelectTrack(In) == EMusicTrack::Custom);
	In.Mode = EMusicMode::Castle;
	TestTrue(TEXT("Custom overrides Castle intense"), MusicRules::SelectTrack(In) == EMusicTrack::Custom);
	In.PlayerHealth = 240.f;
	TestTrue(TEXT("Custom overrides Castle normal"), MusicRules::SelectTrack(In) == EMusicTrack::Custom);

	// Removing custom music immediately restores built-in Castle intense when <30% HP
	In.bHasCustomMusic = false;
	In.PlayerHealth = 40.f;
	TestTrue(TEXT("Removing custom restores Castle intense"), MusicRules::SelectTrack(In) == EMusicTrack::CastleIntense);

	// Asset paths + filename formatting
	TestTrue(TEXT("Menu asset path set"), FCString::Strlen(MusicRules::AssetPath(EMusicTrack::Menu)) > 0);
	TestTrue(TEXT("Lake asset path set"), FCString::Strlen(MusicRules::AssetPath(EMusicTrack::Lake)) > 0);
	TestTrue(TEXT("Lake intense asset path set"), FCString::Strlen(MusicRules::AssetPath(EMusicTrack::LakeIntense)) > 0);
	TestTrue(TEXT("Castle asset path set"), FCString::Strlen(MusicRules::AssetPath(EMusicTrack::Castle)) > 0);
	TestTrue(TEXT("Castle intense asset path set"), FCString::Strlen(MusicRules::AssetPath(EMusicTrack::CastleIntense)) > 0);
	TestTrue(TEXT("GrandCastle asset path set"), FCString::Strlen(MusicRules::AssetPath(EMusicTrack::GrandCastle)) > 0);
	TestTrue(TEXT("Labyrinth asset path set"), FCString::Strlen(MusicRules::AssetPath(EMusicTrack::Labyrinth)) > 0);
	TestEqual(TEXT("Strips directory"), MusicRules::FormatDisplayName(TEXT("/storage/emulated/0/Music/my_song.mp3"), 24), FString(TEXT("my_song.mp3")));
	TestEqual(TEXT("Truncates long filename"), MusicRules::FormatDisplayName(TEXT("a_very_long_retro_remix_track_name.mp3"), 16), FString(TEXT("a_very_long_r...")));
	TestEqual(TEXT("Empty fallback"), MusicRules::FormatDisplayName(TEXT("   ")), FString(TEXT("Custom Music")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTickWhilePausedTest, "AndroidGame2.Audio.TickWhilePaused", MusicTestFlags)
bool FTickWhilePausedTest::RunTest(const FString& Parameters)
{
	// The engine stops ticks that have an interval for good while the world is paused (the calm briefing music never played).
	TestTrue(TEXT("The music goes on while paused"), GetDefault<AGameAudio>()->PrimaryActorTick.bTickEvenWhenPaused);
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (It->IsChildOf(AActor::StaticClass()) && It->GetOutermost() == AGameAudio::StaticClass()->GetOutermost())
		{
			const FActorTickFunction& T = It->GetDefaultObject<AActor>()->PrimaryActorTick;
			TestFalse(FString::Printf(TEXT("%s: interval + pause"), *It->GetName()), T.bTickEvenWhenPaused && T.TickInterval > 0.f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomWavTest, "AndroidGame2.Audio.CustomWav", MusicTestFlags)
bool FCustomWavTest::RunTest(const FString& Parameters)
{
	// Valid 16-bit stereo WAV with a JUNK chunk before fmt
	const TArray<uint8> StereoWav = MakeTestWav(1, 2, 32000, 16, 12800, true);
	FWavInfo Info;
	TestTrue(TEXT("Parses valid WAV with JUNK chunk"), MusicRules::ParseWavHeader(StereoWav.GetData(), StereoWav.Num(), Info));
	TestEqual(TEXT("SampleRate"), Info.SampleRate, 32000);
	TestEqual(TEXT("Channels"), Info.NumChannels, 2);
	TestEqual(TEXT("Bits"), Info.BitsPerSample, 16);
	TestEqual(TEXT("DataSize"), Info.DataSize, int64(12800));
	TestTrue(TEXT("Duration ~0.1 s"), FMath::IsNearlyEqual(Info.DurationSeconds(), 0.1f, 0.001f));

	// Prefix-only parse with explicit full file size (for disk streaming without loading entire file)
	const TArray<uint8> Prefix(StereoWav.GetData(), FMath::Min(StereoWav.Num(), 128));
	FWavInfo PrefixInfo;
	TestTrue(TEXT("Parses WAV header from prefix"), MusicRules::ParseWavHeader(Prefix.GetData(), Prefix.Num(), PrefixInfo, StereoWav.Num()));
	TestEqual(TEXT("Prefix parse keeps full DataSize"), PrefixInfo.DataSize, int64(12800));

	// Reject non-PCM / 8-bit / invalid header
	const TArray<uint8> FloatWav = MakeTestWav(3, 2, 44100, 32, 1024, false);
	TestFalse(TEXT("Rejects non-PCM format 3"), MusicRules::ParseWavHeader(FloatWav.GetData(), FloatWav.Num(), Info));
	const TArray<uint8> EightBit = MakeTestWav(1, 1, 22050, 8, 1024, false);
	TestFalse(TEXT("Rejects 8-bit WAV"), MusicRules::ParseWavHeader(EightBit.GetData(), EightBit.Num(), Info));
	const uint8 Garbage[64] = {};
	TestFalse(TEXT("Rejects garbage bytes"), MusicRules::ParseWavHeader(Garbage, sizeof(Garbage), Info));

	// Seamless wrap-around PCM looping
	const uint8 SampleData[6] = { 10, 20, 30, 40, 50, 60 };
	int64 Cursor = 4;
	TArray<uint8> Out;
	MusicRules::ReadLoopingPcm(SampleData, sizeof(SampleData), Cursor, 10, Out);
	TestEqual(TEXT("Loop read exact length"), Out.Num(), 10);
	TestEqual(TEXT("Wrap byte 0"), Out[0], uint8(50));
	TestEqual(TEXT("Wrap byte 1"), Out[1], uint8(60));
	TestEqual(TEXT("Wrap byte 2 (wrapped to 0)"), Out[2], uint8(10));
	TestEqual(TEXT("Wrap byte 8 (wrapped twice)"), Out[8], uint8(10));
	TestEqual(TEXT("Cursor updated mod length"), Cursor, int64(2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomMusicSettingsTest, "AndroidGame2.Audio.CustomMusicSettings", MusicTestFlags)
bool FCustomMusicSettingsTest::RunTest(const FString& Parameters)
{
	FGameSettings S;
	TestFalse(TEXT("No custom music by default"), S.HasCustomMusic());
	S.SetCustomMusic(TEXT(" /tmp/CustomMusic/song.wav "), TEXT(" song.mp3 "));
	TestTrue(TEXT("Has custom music after setting"), S.HasCustomMusic());
	TestEqual(TEXT("Path trimmed"), S.CustomMusicPath, FString(TEXT("/tmp/CustomMusic/song.wav")));
	TestEqual(TEXT("Name trimmed"), S.CustomMusicName, FString(TEXT("song.mp3")));
	S.ClearCustomMusic();
	TestFalse(TEXT("Cleared when removed"), S.HasCustomMusic());
	TestTrue(TEXT("Name cleared too"), S.CustomMusicName.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuiltInMusicAssetsTest, "AndroidGame2.Audio.BuiltInAssets", MusicTestFlags)
bool FBuiltInMusicAssetsTest::RunTest(const FString& Parameters)
{
	const EMusicTrack Tracks[] = {
		EMusicTrack::Menu,
		EMusicTrack::Lake,
		EMusicTrack::LakeIntense,
		EMusicTrack::LakeBriefing,
		EMusicTrack::Castle,
		EMusicTrack::CastleIntense,
		EMusicTrack::GrandCastle,
		EMusicTrack::Fog,
		EMusicTrack::Ruins,
		EMusicTrack::Nothingness,
		EMusicTrack::Labyrinth,
	};
	for (EMusicTrack Track : Tracks)
	{
		const TCHAR* Path = MusicRules::AssetPath(Track);
		USoundWave* Wave = LoadObject<USoundWave>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("Loaded %s"), Path), Wave);
		if (Wave)
		{
			TestTrue(FString::Printf(TEXT("%s loops on repeat"), Path), Wave->bLooping);
			TestTrue(FString::Printf(TEXT("%s duration >= 40s (got %.1fs)"), Path, Wave->Duration), Wave->Duration >= 40.f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowHealthRegenTest, "AndroidGame2.Player.LowHealthRegen", MusicTestFlags)
bool FLowHealthRegenTest::RunTest(const FString& Parameters)
{
	auto Run = [](EMusicMode Mode, float Health, float Max, int32 Day, bool bBoss, float Seconds)
	{
		FMusicStateInput In;
		In.Mode = Mode;
		In.bPlaying = In.bPlayerAlive = true;
		In.PlayerHealth = Health;
		In.PlayerMaxHealth = Max;
		In.Day = Day;
		In.bBossActive = bBoss;
		FLowHealthRegen Regen;
		for (int32 i = 0; i < FMath::RoundToInt(Seconds * 60.f); ++i)
		{
			In.PlayerHealth += Regen.Tick(1.f / 60.f, MusicRules::IsLowHealth(In));
		}
		return In.PlayerHealth;
	};
	TestNearlyEqual(TEXT("1 health a second"), Run(EMusicMode::Lake, 20.f, 240.f, 1, false, 10.5f), 30.f, 0.01f);
	TestNearlyEqual(TEXT("up to 30%, no further"), Run(EMusicMode::Lake, 60.f, 240.f, 1, false, 60.f), 72.f, 0.01f);
	TestNearlyEqual(TEXT("castle, against the boss"), Run(EMusicMode::Castle, 20.f, 240.f, 9, true, 10.5f), 30.f, 0.01f);
	TestNearlyEqual(TEXT("late Lake days, whose music never turns intense"), Run(EMusicMode::Lake, 20.f, 240.f, 12, true, 10.5f), 30.f, 0.01f);
	TestNearlyEqual(TEXT("not above the limit"), Run(EMusicMode::Lake, 100.f, 240.f, 1, false, 10.f), 100.f, 0.01f);
	TestNearlyEqual(TEXT("in a labyrinth"), Run(EMusicMode::Labyrinth, 20.f, 240.f, 1, false, 10.5f), 30.f, 0.01f);
	TestNearlyEqual(TEXT("not on the maps without intense music"), Run(EMusicMode::Fog, 20.f, 240.f, 1, false, 10.f), 20.f, 0.01f);
	TestNearlyEqual(TEXT("not on Grand Castle survival"), Run(EMusicMode::GrandCastle, 20.f, 240.f, 1, false, 10.f), 20.f, 0.01f);
	FMusicStateInput Dead;
	Dead.bPlaying = true;
	Dead.PlayerMaxHealth = 240.f;
	TestFalse(TEXT("not the dead"), MusicRules::IsLowHealth(Dead));
	return true;
}

#endif
