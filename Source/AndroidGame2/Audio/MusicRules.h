#pragma once

#include "CoreMinimal.h"

/** Which map's music: Lake, Castle (Castle Defence), Fog / Ruins / GrandCastle (the SURVIVAL maps), Nothingness
 *  (the plain grey square of MULTIPLAYER and TEST), Labyrinth. */
enum class EMusicMode : uint8
{
	Lake,
	Castle,
	GrandCastle,
	Fog,
	Ruins,
	Nothingness,
	Labyrinth
};

/** Which background music track should currently play on repeat. */
enum class EMusicTrack : uint8
{
	None,
	Menu,
	Lake,
	LakeIntense,
	LakeBriefing,  // the screen before each Lake day (calm, no drums)
	LakeLate,      // Lake Day 6 onward (Ancient Fortress Dirge)
	BossLake,      // Lake Day 14's bosses (giant with bow, brute with axe)
	Castle,
	CastleIntense,
	BossCastle,    // Castle Defence Day 9 final boss (Super-Brute)
	GrandCastle,   // Grand Castle (4-floor survival): energetic Sega/Tekken arcade fighting theme
	Fog,
	Ruins,
	Nothingness,
	Labyrinth,
	Custom
};

/** Snapshot of gameplay state used to pick the active music track (plain data, unit tested). */
struct FMusicStateInput
{
	EMusicMode Mode = EMusicMode::Lake;
	/** True while on the main menu screen (plays the dedicated Menu theme). */
	bool bInMenu = false;
	/** True on the screens before a day (start shop, special item, briefing) until the player can move (Lake: the calm LakeBriefing track). */
	bool bInBriefing = false;
	/** True while actively playing a level/wave (not in Main Menu, Briefing, DayEnd, or Dead). */
	bool bPlaying = false;
	bool bPlayerAlive = false;
	float PlayerHealth = 0.f;
	float PlayerMaxHealth = 0.f;
	/** Living + still-to-spawn enemies remaining in the current level/wave. */
	int32 RemainingEnemies = 0;
	/** Current day (Lake Day 6+ plays LakeLate). */
	int32 Day = 1;
	/** True while the map's final main boss is alive (Lake Day 14 Giant or Castle Day 9 Super-Brute). */
	bool bBossActive = false;
	/** True when the player has added their own custom music in Settings. */
	bool bHasCustomMusic = false;
};

/** Parsed metadata for an uncompressed 16-bit PCM WAV file (for custom music streaming). */
struct ANDROIDGAME2_API FWavInfo
{
	int32 SampleRate = 0;
	int32 NumChannels = 0;
	int32 BitsPerSample = 0;
	int64 DataOffset = 0;
	int64 DataSize = 0;

	bool IsValid() const;
	int32 FrameBytes() const { return FMath::Max(1, NumChannels * (BitsPerSample / 8)); }
	float DurationSeconds() const;
};

/**
 * Pure music selection, display formatting, and WAV streaming rules (plain C++, unit tested).
 *
 * Rules:
 *  - Custom music (if added in Settings) replaces all built-in musics on repeat.
 *  - Otherwise, Lake map plays built-in Lake music, Castle Defence plays built-in Castle music,
 *    and FOG, RUINS, GRAND CASTLE, NOTHINGNESS and LABYRINTH each play their own track (no intense version).
 *  - The screen before a Lake day (briefing) plays its own calm track until CONTINUE starts the day.
 *  - In Lake and Castle Defence modes, while playing & alive, if player HP < 30% of max HP
 *    AND there are remaining enemies in the level, the intense version plays instead.
 */
namespace MusicRules
{
	/** Strictly below 30% HP triggers the intense track (when enemies remain). */
	constexpr float IntenseHealthFraction = 0.30f;
	/** Lake map switches to the Track 3 ancient dirge soundtrack from this day onward. */
	constexpr int32 LakeLateFromDay = 6;

	/** Crossfade duration when transitioning between normal and intense tracks (seconds). */
	constexpr float CrossfadeSeconds = 0.5f;

	/** Playing Lake or Castle Defence, alive, below IntenseHealthFraction: low enough for the intense music, whatever is
	 *  playing (late days and bosses have their own track). The player's health comes back slowly then (FLowHealthRegen). */
	ANDROIDGAME2_API bool IsLowHealth(const FMusicStateInput& Input);
	ANDROIDGAME2_API bool IsIntense(const FMusicStateInput& Input);
	ANDROIDGAME2_API EMusicTrack SelectTrack(const FMusicStateInput& Input);
	ANDROIDGAME2_API const TCHAR* AssetPath(EMusicTrack Track);

	/** Clean, length-capped label for a custom music filename in Settings. */
	ANDROIDGAME2_API FString FormatDisplayName(const FString& RawName, int32 MaxChars = 26);

	/** Parse a standard RIFF/WAVE 16-bit PCM header (handles arbitrary extra chunks before `data`).
	 *  TotalFileSize may be > BufferSize when only a header prefix was read from disk. */
	ANDROIDGAME2_API bool ParseWavHeader(const uint8* Bytes, int64 BufferSize, FWavInfo& OutInfo, int64 TotalFileSize = -1);

	/** Read WantBytes from a PCM byte buffer with seamless wrap-around at DataSize. */
	ANDROIDGAME2_API void ReadLoopingPcm(const uint8* Data, int64 DataSize, int64& InOutCursor, int64 WantBytes, TArray<uint8>& OutBytes);
}
