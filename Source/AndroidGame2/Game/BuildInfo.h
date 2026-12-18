#pragma once

#include "CoreMinimal.h"

/** Which build is running, from tools/stamp-build.sh: the latest commits' subjects name the features. */
struct ANDROIDGAME2_API FBuildInfo
{
	/** "8e5a6ff 12-18 22:03" ("+" after the hash = built with uncommitted changes). */
	static FString VersionTag();
	/** Subjects of the latest commits, newest first (at least one entry). */
	static const TArray<FString>& Features();
	/** One line for the in-game HUD: "8e5a6ff 12-18 22:03 | <latest feature>", cut to MaxChars. */
	static FString HudLine(int32 MaxChars = 100);

	/** Cuts S to at most MaxChars, ending in "..." when cut. */
	static FString Shorten(const FString& S, int32 MaxChars);
};
