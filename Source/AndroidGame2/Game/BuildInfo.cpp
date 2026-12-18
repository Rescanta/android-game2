#include "Game/BuildInfo.h"

#if __has_include("Game/BuildStamp.h")
#include "Game/BuildStamp.h"
#else
#define BUILD_STAMP_COMMIT TEXT("dev")
#define BUILD_STAMP_WHEN TEXT("")
#define BUILD_STAMP_DIRTY false
#define BUILD_STAMP_FEATURES { TEXT("(no build stamp: run tools/stamp-build.sh)") }
#endif

FString FBuildInfo::VersionTag()
{
	FString Tag = BUILD_STAMP_COMMIT;
	if (BUILD_STAMP_DIRTY)
	{
		Tag += TEXT("+");
	}
	const FString When = BUILD_STAMP_WHEN;
	return When.IsEmpty() ? Tag : Tag + TEXT(" ") + When;
}

const TArray<FString>& FBuildInfo::Features()
{
	static const TArray<FString> List = BUILD_STAMP_FEATURES;
	return List;
}

FString FBuildInfo::HudLine(int32 MaxChars)
{
	return Shorten(VersionTag() + TEXT(" | ") + Features()[0], MaxChars);
}

FString FBuildInfo::Shorten(const FString& S, int32 MaxChars)
{
	if (S.Len() <= MaxChars)
	{
		return S;
	}
	return S.Left(FMath::Max(MaxChars - 3, 0)).TrimEnd() + TEXT("...");
}
