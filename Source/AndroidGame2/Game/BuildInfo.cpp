#include "Game/BuildInfo.h"

#if PLATFORM_ANDROID
#include <sys/stat.h>
extern FString GAPKFilename; // set by the Android launcher (Core, AndroidPlatformFile.cpp)
#endif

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

int64 FBuildInfo::InstallSizeBytes()
{
#if PLATFORM_ANDROID
	static const int64 Size = []() -> int64
	{
		struct stat St;
		return (!GAPKFilename.IsEmpty() && stat(TCHAR_TO_UTF8(*GAPKFilename), &St) == 0) ? int64(St.st_size) : -1;
	}();
	return Size;
#else
	return -1;
#endif
}

FString FBuildInfo::FormatSize(int64 Bytes)
{
	if (Bytes < 0)
	{
		return FString();
	}
	const double MB = double(Bytes) / 1e6;
	if (MB >= 1000.0)
	{
		return FString::Printf(TEXT("%.2f GB"), MB / 1000.0);
	}
	return MB >= 10.0 ? FString::Printf(TEXT("%.0f MB"), MB) : FString::Printf(TEXT("%.1f MB"), MB);
}
