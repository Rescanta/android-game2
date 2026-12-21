#pragma once

#include "CoreMinimal.h"

/** Result of the player picking a custom audio file from the OS picker (Android or desktop). */
struct FCustomMusicPickResult
{
	bool bReady = false;
	bool bSuccess = false;
	bool bCancelled = false;
	/** Path to the decoded 16-bit PCM WAV stored in the app's persistent custom music directory. */
	FString WavPath;
	/** Original filename chosen by the user (e.g. "my_track.mp3"). */
	FString DisplayName;
	/** Human-readable error message when !bSuccess && !bCancelled. */
	FString Error;
};

/**
 * Platform bridge for the Settings "ADD MUSIC" button:
 *  - Android: opens ACTION_OPEN_DOCUMENT (audio MIME filter), decodes any Android-supported audio
 *    (MP3/OGG/WAV/M4A/AAC/FLAC/OPUS) via MediaExtractor+MediaCodec on a background thread
 *    into persistent app-private WAV storage, and returns via JNI.
 *  - Linux desktop: opens zenity file picker on a background thread and converts/copies to WAV
 *    using ffmpeg (or direct copy for 16-bit PCM WAV).
 */
namespace CustomMusicPicker
{
	/** Directory where the decoded custom music WAV is stored persistently. */
	ANDROIDGAME2_API FString GetStorageDir();

	/** True while the picker or background audio conversion is currently running. */
	ANDROIDGAME2_API bool IsPicking();

	/** Opens the native audio file picker asynchronously. Returns false if already picking or unavailable. */
	ANDROIDGAME2_API bool LaunchPicker();

	/** Thread-safe poll (call on game thread): fills OutResult and returns true once when a pick finishes. */
	ANDROIDGAME2_API bool ConsumeResult(FCustomMusicPickResult& OutResult);

	/** Removes a previously saved custom music WAV file from disk (safe if missing or outside storage dir). */
	ANDROIDGAME2_API void DeleteCustomMusicFile(const FString& Path);
}
