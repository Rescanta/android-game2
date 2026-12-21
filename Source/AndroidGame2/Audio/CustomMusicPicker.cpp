#include "Audio/CustomMusicPicker.h"

#include "Audio/MusicRules.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

#if PLATFORM_ANDROID && USE_ANDROID_JNI
#include "Android/AndroidJavaEnv.h"
#include "Android/AndroidJNI.h"
#endif

namespace
{
	FCriticalSection GPickMutex;
	bool GIsPicking = false;
	FCustomMusicPickResult GPendingResult;

	void PostPickResult(bool bSuccess, bool bCancelled, const FString& WavPath, const FString& DisplayName, const FString& Error)
	{
		FScopeLock Lock(&GPickMutex);
		GIsPicking = false;
		GPendingResult.bReady = true;
		GPendingResult.bSuccess = bSuccess;
		GPendingResult.bCancelled = bCancelled;
		GPendingResult.WavPath = WavPath;
		GPendingResult.DisplayName = DisplayName;
		GPendingResult.Error = Error;
	}
}

#if PLATFORM_ANDROID && USE_ANDROID_JNI
extern "C" JNIEXPORT void JNICALL
Java_com_epicgames_unreal_GameActivity_nativeOnCustomMusicPicked(
	JNIEnv* Env, jobject /*Thiz*/,
	jboolean bSuccess, jboolean bCancelled,
	jstring JWavPath, jstring JDisplayName, jstring JError)
{
	auto ToFString = [Env](jstring Str) -> FString
	{
		if (!Str)
		{
			return FString();
		}
		const char* Utf = Env->GetStringUTFChars(Str, nullptr);
		FString Out = Utf ? FString(UTF8_TO_TCHAR(Utf)) : FString();
		if (Utf)
		{
			Env->ReleaseStringUTFChars(Str, Utf);
		}
		return Out;
	};
	PostPickResult(bSuccess == JNI_TRUE, bCancelled == JNI_TRUE,
		ToFString(JWavPath), ToFString(JDisplayName), ToFString(JError));
}
#endif

FString CustomMusicPicker::GetStorageDir()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("CustomMusic"));
}

bool CustomMusicPicker::IsPicking()
{
	FScopeLock Lock(&GPickMutex);
	return GIsPicking;
}

bool CustomMusicPicker::ConsumeResult(FCustomMusicPickResult& OutResult)
{
	FScopeLock Lock(&GPickMutex);
	if (!GPendingResult.bReady)
	{
		return false;
	}
	OutResult = GPendingResult;
	GPendingResult = FCustomMusicPickResult();
	return true;
}

void CustomMusicPicker::DeleteCustomMusicFile(const FString& Path)
{
	if (Path.IsEmpty())
	{
		return;
	}
	// Only delete files inside a CustomMusic directory so we can never touch unrelated user files.
	const FString Normalized = Path.Replace(TEXT("\\"), TEXT("/"));
	if (!Normalized.Contains(TEXT("/CustomMusic/")))
	{
		return;
	}
	IFileManager::Get().Delete(*Path, false, true, true);
}

bool CustomMusicPicker::LaunchPicker()
{
	{
		FScopeLock Lock(&GPickMutex);
		if (GIsPicking)
		{
			return false;
		}
		GIsPicking = true;
		GPendingResult = FCustomMusicPickResult();
	}

#if PLATFORM_ANDROID && USE_ANDROID_JNI
	if (JNIEnv* Env = AndroidJavaEnv::GetJavaEnv())
	{
		jmethodID Method = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_PickCustomMusic", "()V", false);
		if (Method)
		{
			FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method);
			return true;
		}
	}
	PostPickResult(false, false, FString(), FString(), TEXT("Android music picker unavailable"));
	return false;

#elif PLATFORM_LINUX
	// Desktop Linux: run zenity + ffmpeg conversion off the game thread.
	const FString StorageDir = GetStorageDir();
	AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [StorageDir]()
	{
		int32 ReturnCode = -1;
		FString StdOut, StdErr;
		const FString ZenityArgs = TEXT("--file-selection --title=\"Add Custom Music\" --file-filter=\"Audio files | *.mp3 *.ogg *.wav *.flac *.m4a *.aac *.opus\"");
		if (!FPlatformProcess::ExecProcess(TEXT("/usr/bin/zenity"), *ZenityArgs, &ReturnCode, &StdOut, &StdErr))
		{
			PostPickResult(false, false, FString(), FString(), TEXT("File picker (zenity) not found"));
			return;
		}
		const FString Picked = StdOut.TrimStartAndEnd();
		if (ReturnCode != 0 || Picked.IsEmpty())
		{
			PostPickResult(false, true, FString(), FString(), FString());
			return;
		}
		if (!IFileManager::Get().FileExists(*Picked))
		{
			PostPickResult(false, false, FString(), FString(), TEXT("Selected file does not exist"));
			return;
		}

		IFileManager::Get().MakeDirectory(*StorageDir, true);
		const FString UniqueName = FString::Printf(TEXT("custom_%lld.wav"), FDateTime::UtcNow().GetTicks());
		const FString DestWav = FPaths::Combine(StorageDir, UniqueName);
		const FString DisplayName = FPaths::GetCleanFilename(Picked);

		// Fast path: if already a valid 16-bit PCM WAV, just copy it.
		bool bCopiedDirectly = false;
		if (FPaths::GetExtension(Picked).Equals(TEXT("wav"), ESearchCase::IgnoreCase))
		{
			TArray<uint8> Header;
			if (FFileHelper::LoadFileToArray(Header, *Picked))
			{
				FWavInfo Info;
				if (MusicRules::ParseWavHeader(Header.GetData(), Header.Num(), Info))
				{
					bCopiedDirectly = (IFileManager::Get().Copy(*DestWav, *Picked) == COPY_OK);
				}
			}
		}

		if (!bCopiedDirectly)
		{
			// Decode any audio format into 32 kHz stereo 16-bit PCM WAV via ffmpeg.
			const FString EscSrc = Picked.Replace(TEXT("\""), TEXT("\\\""));
			const FString EscDst = DestWav.Replace(TEXT("\""), TEXT("\\\""));
			const FString FfmpegArgs = FString::Printf(TEXT("-v error -y -i \"%s\" -ac 2 -ar 32000 -c:a pcm_s16le \"%s\""), *EscSrc, *EscDst);
			int32 FfCode = -1;
			FString FfOut, FfErr;
			if (!FPlatformProcess::ExecProcess(TEXT("/usr/bin/ffmpeg"), *FfmpegArgs, &FfCode, &FfOut, &FfErr) || FfCode != 0)
			{
				IFileManager::Get().Delete(*DestWav, false, true, true);
				PostPickResult(false, false, FString(), FString(), TEXT("Could not decode audio file"));
				return;
			}
		}

		// Verify the produced WAV header before accepting.
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*DestWav));
		bool bValid = false;
		if (Reader)
		{
			const int64 FileSize = Reader->TotalSize();
			const int64 ProbeLen = FMath::Min<int64>(FileSize, 4096);
			TArray<uint8> Probe;
			Probe.SetNumUninitialized(int32(ProbeLen));
			Reader->Serialize(Probe.GetData(), ProbeLen);
			FWavInfo Info;
			bValid = MusicRules::ParseWavHeader(Probe.GetData(), Probe.Num(), Info, FileSize);
		}
		if (!bValid)
		{
			IFileManager::Get().Delete(*DestWav, false, true, true);
			PostPickResult(false, false, FString(), FString(), TEXT("Unsupported audio file"));
			return;
		}

		PostPickResult(true, false, DestWav, DisplayName, FString());
	});
	return true;

#else
	PostPickResult(false, false, FString(), FString(), TEXT("Custom music picker not supported on this platform"));
	return false;
#endif
}
