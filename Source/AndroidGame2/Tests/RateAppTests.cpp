#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeSave.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "Store/RateApp.h"
#include "UI/FPSHUD.h"
#include "World/LakeWorld.h"

namespace RateAppTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The game on this map, with a player and a HUD, in the main menu. What it writes into the saves is put back at the end. */
	struct FGame
	{
		UWorld* World = nullptr;
		ALakeGameMode* GM = nullptr;
		const ALakeWorld* Lake = nullptr;
		APlayerController* PC = nullptr;
		AFPSCharacter* Player = nullptr;
		AFPSHUD* HUD = nullptr;
		uint8 OldAnswer = 0;
		int32 OldLake = 0, OldCastle = 0;

		explicit FGame(const TCHAR* Mode)
		{
			ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate();
			OldAnswer = Saves->RateAnswer;
			OldLake = Saves->BestLakeLevelBeaten;
			OldCastle = Saves->BestCastleDayBeaten;
			Saves->RateAnswer = 0;
			Saves->Write();
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("RateAppWorld"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
			FURL URL;
			if (*Mode)
			{
				URL.AddOption(Mode);
			}
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			Lake = World->SpawnActor<ALakeWorld>();
			GM = World->GetAuthGameMode<ALakeGameMode>();
			PC = World->SpawnActor<APlayerController>();
			PC->SetAsLocalPlayerController(); // (or the body would not move at all)
			Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform());
			PC->Possess(Player);
			HUD = World->SpawnActor<AFPSHUD>();
			PC->MyHUD = HUD;
		}
		~FGame()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate();
			Saves->RateAnswer = OldAnswer;
			Saves->BestLakeLevelBeaten = OldLake;
			Saves->BestCastleDayBeaten = OldCastle;
			Saves->Write();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRateAppTest, "AndroidGame2.Game.RateApp", RateAppTestsLocal::Flags)
bool FRateAppTest::RunTest(const FString& Parameters)
{
	using RateApp::EAnswer;
	for (int32 Day = 1; Day <= 14; ++Day)
	{
		TestEqual(FString::Printf(TEXT("mission %d"), Day), RateApp::ShouldAsk(false, Day, EAnswer::Later), Day == 8 || Day == 12);
		TestEqual(FString::Printf(TEXT("castle day %d"), Day), RateApp::ShouldAsk(true, Day, EAnswer::Later), Day == 6 || Day == 9);
		TestFalse(TEXT("never again"), RateApp::ShouldAsk(false, Day, EAnswer::Never) || RateApp::ShouldAsk(true, Day, EAnswer::Never) || RateApp::ShouldAsk(false, Day, EAnswer::Done) || RateApp::ShouldAsk(true, Day, EAnswer::Done));
	}
	{
		RateAppTestsLocal::FGame G(TEXT(""));
		G.GM->StartNewGame(false);
		auto Win = [&](int32 Day)
		{
			G.GM->GoToDay(Day);
			G.GM->ContinueFromBriefing();
			G.HUD->SetScreen(EMenuScreen::None);
			G.GM->EndDayForShots(0);
			return G.GM->GetMatchState() == ELakeMatchState::DayEnd && G.HUD->GetScreen() == EMenuScreen::RateApp;
		};
		TestFalse(TEXT("mission 7 won"), Win(7));
		TestTrue(TEXT("mission 8 won: asked"), Win(8));
		TestTrue(TEXT("LATER: again after the same mission"), Win(8));
		TestTrue(TEXT("... and after mission 12"), Win(12));
		RateApp::SetAnswer(EAnswer::Never);
		TestFalse(TEXT("DON'T REMIND ME: not any more"), Win(8) || Win(12));
		TestTrue(TEXT("kept in the save"), RateApp::GetAnswer() == EAnswer::Never);
	}
	{
		RateAppTestsLocal::FGame G(TEXT("Castle"));
		G.GM->StartNewGame(false);
		for (const int32 Day : { 5, 6, 9 })
		{
			G.HUD->SetScreen(EMenuScreen::None);
			G.GM->EndCastleDayForTests(Day);
			TestEqual(FString::Printf(TEXT("castle day %d won"), Day), G.HUD->GetScreen() == EMenuScreen::RateApp, Day != 5);
		}
		RateApp::SetAnswer(EAnswer::Done);
		G.HUD->SetScreen(EMenuScreen::None);
		G.GM->EndCastleDayForTests(6);
		TestTrue(TEXT("ALREADY DONE: not any more"), G.HUD->GetScreen() == EMenuScreen::None);
	}
	return true;
}

#endif
