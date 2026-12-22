#include "Store/StoreBilling.h"

#include "Game/DayLock.h"
#include "Misc/ScopeLock.h"

#define GUNS_GOOGLE_BILLING (GUNS_STORE_BUILD && PLATFORM_ANDROID && USE_ANDROID_JNI)

#if GUNS_GOOGLE_BILLING
#include "Android/AndroidJavaEnv.h"
#include "Android/AndroidJNI.h"

namespace
{
	FCriticalSection GStoreNewsMutex;
	StoreBilling::FNews GStoreNews;
	bool GHasStoreNews = false;

	FString StoreJavaString(JNIEnv* Env, jstring Str)
	{
		const char* Utf = Str ? Env->GetStringUTFChars(Str, nullptr) : nullptr;
		const FString Out = Utf ? FString(UTF8_TO_TCHAR(Utf)) : FString();
		if (Utf)
		{
			Env->ReleaseStringUTFChars(Str, Utf);
		}
		return Out;
	}

	bool CallStoreMethod(const char* Name)
	{
		JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
		const jmethodID Method = Env ? FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, Name, "(Ljava/lang/String;)V", false) : nullptr;
		if (!Method)
		{
			return false;
		}
		const jstring Product = Env->NewStringUTF(TCHAR_TO_UTF8(DayLock::ProductId));
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, Product);
		Env->DeleteLocalRef(Product);
		return true;
	}
}

/** Owned: 1 yes, 0 no, -1 not known. Called on a Java thread. */
extern "C" JNIEXPORT void JNICALL
Java_com_epicgames_unreal_GameActivity_nativeOnStoreNews(JNIEnv* Env, jobject /*Thiz*/, jint Owned, jstring JPrice, jstring JMessage)
{
	const FString Price = StoreJavaString(Env, JPrice);
	const FString Message = StoreJavaString(Env, JMessage);
	FScopeLock Lock(&GStoreNewsMutex);
	if (Owned >= 0)
	{
		GStoreNews.bOwnershipKnown = true;
		GStoreNews.bOwned = Owned == 1;
	}
	if (!Price.IsEmpty())
	{
		GStoreNews.Price = Price;
	}
	if (!Message.IsEmpty())
	{
		GStoreNews.Message = Message;
	}
	GHasStoreNews = true;
}
#endif

void StoreBilling::Start()
{
#if GUNS_GOOGLE_BILLING
	CallStoreMethod("AndroidThunkJava_StoreStart");
#endif
}

bool StoreBilling::Buy()
{
#if GUNS_GOOGLE_BILLING
	return CallStoreMethod("AndroidThunkJava_StoreBuy");
#else
	return false;
#endif
}

bool StoreBilling::Consume(FNews& OutNews)
{
#if GUNS_GOOGLE_BILLING
	FScopeLock Lock(&GStoreNewsMutex);
	if (!GHasStoreNews)
	{
		return false;
	}
	OutNews = GStoreNews;
	GStoreNews = FNews();
	GHasStoreNews = false;
	return true;
#else
	return false;
#endif
}
