// CASTLE DEFENCE days 7 and 8: the fire-breathing flyers from inside the castle.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/FireBreath.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/GameSettings.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "World/CastleLayout.h"
#include "World/CastleNav.h"
#include "World/LakeWorld.h"

namespace FireFlyerTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFireFlyerRulesTest, "AndroidGame2.Castle.FireFlyerRules", FireFlyerTestsLocal::Flags)
bool FFireFlyerRulesTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;
	for (int32 Wave = 1; Wave <= TotalWaves; ++Wave)
	{
		const int32 Day = DayOfWave(Wave);
		const int32 Want = WaveInDay(Wave) != WavesPerDay ? 0 : Day == 7 ? 1 : Day == 8 ? 3 : 0;
		const int32 Size = WaveCount(Wave);
		TestEqual(FString::Printf(TEXT("wave %d, all of it alive: none"), Wave), FireFlyer::Coming(Wave, Size, Size), 0);
		TestEqual(FString::Printf(TEXT("wave %d, one down"), Wave), FireFlyer::Coming(Wave, Size - 1, Size), Want);
	}
	for (int32 Day = 1; Day <= Days; ++Day)
	{
		const bool bSaid = DayBriefing(Day, 1).ContainsByPredicate([](const FBriefingLine& L) { return L.bWarning && L.Text.Contains(TEXT("FIRE BREATHER")); });
		TestEqual(FString::Printf(TEXT("day %d briefing"), Day), bSaid, Day == 7 || Day == 8);
	}
	for (const FVector& P : FireFlyer::TakeOffPoints(FVector(0.f, 0.f, CastleLayout::GroundZ)))
	{
		TestEqual(TEXT("take off inside the castle's yard"), int32(CastleNav::FlyZoneAt(P)), int32(CastleNav::EZone::Yard));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFireBreathTest, "AndroidGame2.Castle.FireBreath", FireFlyerTestsLocal::Flags)
bool FFireBreathTest::RunTest(const FString& Parameters)
{
	// Burns taken by somebody 8 m away who stands still / runs sideways at Speed.
	auto Burns = [](float Speed, bool bSees)
	{
		FFireBreath F;
		FEnemySense In;
		In.bLineOfSight = bSees;
		int32 N = 0;
		float Y = 0.f;
		for (int32 i = 0; i < 60 * 3; ++i)
		{
			Y += F.IsBreathing() ? Speed / 60.f : 0.f;
			N += F.Update(1.f / 60.f, In, FVector(800.f, Y, -100.f)).bBurn ? 1 : 0;
		}
		return N;
	};
	const int32 Still = Burns(0.f, true), Running = Burns(1540.f, true);
	AddInfo(FString::Printf(TEXT("burns: standing %d, walking %d, running %d"), Still, Burns(770.f, true), Running));
	TestTrue(TEXT("standing in it: 3-4 burns"), Still >= 3 && Still <= 4);
	TestTrue(TEXT("a whole breath doesn't kill at full health"), Still * FFireBreath::BurnDamage < 100.f);
	TestTrue(TEXT("running sideways gets out of it"), Running <= 1);
	TestEqual(TEXT("not without seeing the victim"), Burns(0.f, false), 0);
	TestFalse(TEXT("nothing behind it"), FFireBreath::IsInJet(FVector::ForwardVector, FVector(-100.f, 0.f, 0.f)));
	TestFalse(TEXT("nothing past the end"), FFireBreath::IsInJet(FVector::ForwardVector, FVector(FFireBreath::ReachCm + 50.f, 0.f, 0.f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFireFlyerFightTest, "AndroidGame2.Castle.FireFlyerFight", FireFlyerTestsLocal::Flags)
bool FFireFlyerFightTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("FireFlyerWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	FURL URL;
	URL.AddOption(TEXT("Castle"));
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	if (AWorldSettings* WS = World->GetWorldSettings())
	{
		WS->NotifyBeginPlay();
	}
	auto Tick = [&]() { ++GFrameCounter; World->Tick(LEVELTICK_All, 1.f / 60.f); };
	ALakeWorld* Castle = World->SpawnActor<ALakeWorld>();
	Tick();
	const FVector O = Castle->GetActorLocation();
	const FVector Stand = O + FVector(CastleLayout::PlayerSpawnXY(), CastleLayout::GroundZ) * 100.f + FVector(0, 0, 100.f);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), FTransform(Stand), SP);
	APlayerController* PC = World->SpawnActor<APlayerController>();
	PC->SetAsLocalPlayerController(); // (or the body would not move at all)
	PC->Possess(Player);
	TGuardValue<bool> NoAutoFire(FGameSettings::Get().bAutoFire, false); // (the player would shoot it down)
	const int32 Wave = CastleSurvivalRules::FirstWaveOfDay(8) + 5;
	for (const FVector& From : CastleSurvivalRules::FireFlyer::TakeOffPoints(Castle->ToMetres(Stand)))
	{
		Player->Revive(FTransform(Stand));
		const FTransform At(FRotator::ZeroRotator, O + From * 100.f);
		AEnemyCreature* F = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At);
		F->SetKind(EEnemyKind::Flyer);
		F->MakeFireFlyer(Wave);
		F->FinishSpawning(At);
		TestNull(TEXT("the creature built in code, not the 3D model"), F->GetMesh()->GetSkeletalMeshAsset());
		TArray<USkeletalMeshComponent*> Skins;
		F->GetComponents(Skins);
		TestEqual(TEXT("no other model on it either"), Skins.Num(), 1);
		float BreathAt = -1.f, BurntAt = -1.f;
		for (int32 i = 0; i < 60 * 40 && BurntAt < 0.f; ++i)
		{
			const float Before = Player->GetHealth();
			Tick();
			BreathAt = BreathAt < 0.f && F->GetFireBreath().IsBreathing() ? i / 60.f : BreathAt;
			BurntAt = F->GetFireBreath().IsBreathing() && Player->GetHealth() < Before ? i / 60.f : BurntAt;
		}
		const UFlameJetComponent* Jet = F->FindComponentByClass<UFlameJetComponent>();
		const FString What = FString::Printf(TEXT("from the yard %s: breathes fire after %.1f s, burns after %.1f s (now at %s, %d flames)"), *From.ToString(), BreathAt, BurntAt,
			*Castle->ToMetres(F->GetActorLocation()).ToString(), Jet ? Jet->NumFlames() : -1);
		AddInfo(What);
		TestTrue(What, BreathAt > 0.f && BurntAt >= BreathAt && Jet && Jet->NumFlames() > 5);
		F->Destroy();
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
