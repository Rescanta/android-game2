#include "Store/RateApp.h"

#include "Game/LakeSave.h"

#if PLATFORM_ANDROID && USE_ANDROID_JNI
#include "Android/AndroidJavaEnv.h"
#include "Android/AndroidJNI.h"
#endif

RateApp::EAnswer RateApp::GetAnswer()
{
	const ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate();
	return Saves && Saves->RateAnswer < uint8(EAnswer::Count) ? EAnswer(Saves->RateAnswer) : EAnswer::Later;
}

void RateApp::SetAnswer(EAnswer Answer)
{
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate(); Saves && Saves->RateAnswer != uint8(Answer))
	{
		Saves->RateAnswer = uint8(Answer);
		Saves->Write();
	}
}

bool RateApp::OpenStorePage()
{
#if PLATFORM_ANDROID && USE_ANDROID_JNI
	JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
	const jmethodID Method = Env ? FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, "AndroidThunkJava_OpenStorePage", "()Z", false) : nullptr;
	return Method && FJavaWrapper::CallBooleanMethod(Env, FJavaWrapper::GameActivityThis, Method);
#else
	return false;
#endif
}
