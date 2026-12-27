#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "World/BakedLight.h"
#include "World/CastleLayout.h"
#include "World/GrandCastleLayout.h"
#include "World/LabyrinthLayout.h"
#include "World/LakeWorld.h"

namespace BakedLightTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FMapWorld
	{
		UWorld* World = nullptr;
		explicit FMapWorld(const TCHAR* Option)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BakedLightTestWorld"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			FURL URL;
			TArray<FString> Options;
			FString(Option).ParseIntoArray(Options, TEXT("?"));
			for (const FString& O : Options)
			{
				URL.AddOption(*O);
			}
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
		}
		~FMapWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

/** Every map with torch-lit rooms has its light worked out, for the walls and torches it has NOW, and no torch is a real light. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBakedLightTest, "AndroidGame2.World.BakedLight", BakedLightTestsLocal::Flags)
bool FBakedLightTest::RunTest(const FString& Parameters)
{
	using namespace BakedLightTestsLocal;
	const struct { const TCHAR* Option; const TCHAR* Name; int32 MinTorches; int32 MaxLamps; } Maps[] = {
		{ TEXT("GrandCastle"), TEXT("GrandCastle"), 360, 0 },
		{ TEXT("Labyrinth"), TEXT("Labyrinth1"), 25, 1 }, // (the exit's golden light)
		{ TEXT("Labyrinth?LabyrinthLevel=5"), TEXT("Labyrinth5"), 20, 1 },
		{ TEXT("Labyrinth?LabyrinthLevel=8"), TEXT("Labyrinth8"), 20, 4 }, // (and the three keys)
		{ TEXT("Labyrinth?LabyrinthLevel=9"), TEXT("Labyrinth9"), 15, 1 },
		{ TEXT("Labyrinth?LabyrinthLevel=11"), TEXT("Labyrinth11"), 30, 1 },
		{ TEXT("Labyrinth?LabyrinthLevel=12"), TEXT("Labyrinth12"), 20, 1 },
		{ TEXT("Labyrinth?LabyrinthLevel=13"), TEXT("Labyrinth13"), 60, 1 },
		{ TEXT("Castle"), TEXT("CastleLower"), 30, 3 },   // (the Great Hall upstairs)
		{ TEXT(""), TEXT("LakeCastle"), 12, 8 },          // (the house, the hut, the fires at night)
	};
	for (const auto& Map : Maps)
	{
		FMapWorld Test(Map.Option);
		ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
		if (!TestNotNull(TEXT("Map built"), Lake))
		{
			continue;
		}
		FBakedLight Light = Lake->GetBakedLight();
		TestEqual(TEXT("Its light's name"), Light.Name, FString(Map.Name));
		TestTrue(FString::Printf(TEXT("%s: %d torches give light"), Map.Name, Light.Emitters.Num()), Light.Emitters.Num() >= Map.MinTorches);
		TArray<UPointLightComponent*> Lamps;
		Lake->GetComponents(Lamps);
		TestTrue(FString::Printf(TEXT("%s: %d real lamps"), Map.Name, Lamps.Num()), Lamps.Num() <= Map.MaxLamps);
		if (!TestTrue(FString::Printf(TEXT("%s: light worked out (tools/bake-light.sh)"), Map.Name), Light.Load()))
		{
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s: worked out for these walls and torches (else run tools/bake-light.sh)"), Map.Name), Light.GetKey(), Light.MakeKey(*Lake));
		// Beside every torch (on its open side; below may be its own bowl) as bright as that torch alone makes it at least, and mostly from there.
		int32 Dark = 0, Wrong = 0;
		for (const FBakedLight::FEmitter& E : Light.Emitters)
		{
			FBakedLight::FSample Best;
			FVector3f ToTorch = FVector3f::UpVector;
			for (int32 i = 0; i < 8; ++i)
			{
				const FVector Off = FVector(120., 0., -30.).RotateAngleAxis(i * 45., FVector::UpVector);
				const FBakedLight::FSample S = Light.At(E.Pos + Off);
				if (S.All > Best.All)
				{
					Best = S;
					ToTorch = FVector3f(-Off.GetSafeNormal());
				}
			}
			// A quarter of Power / (1.24 m squared + 2) reaches a place on average (see Bake), the walls give some back.
			Dark += Best.All < 0.06f * E.Power * Light.Gain ? 1 : 0;
			Wrong += FVector3f::DotProduct(Best.From, ToTorch) < 0.2f ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%s: torches with no light beside them"), Map.Name), Dark, 0);
		TestTrue(FString::Printf(TEXT("%s: the light beside them comes from them (%d not)"), Map.Name, Wrong), Wrong <= Light.Emitters.Num() / 20);

		if (Lake->IsGrandCastle())
		{
			float Darkest = 1.e6f;
			for (const GrandCastleLayout::FRoomSpec& R : GrandCastleLayout::Rooms())
			{
				// Round the middle: a bastion has a thick stone drum in it.
				float Sum = 0.f;
				for (int32 i = 0; i < 8; ++i)
				{
					const FVector P(R.Center().X * 100., R.Center().Y * 100., (R.BaseFloorZ() + 1.5f) * 100.);
					Sum += Light.At(P + FVector(500., 0., 0.).RotateAngleAxis(i * 45., FVector::UpVector)).All;
				}
				AddInfo(FString::Printf(TEXT("%s: %.3f"), R.Name, Sum / 8.f));
				Darkest = FMath::Min(Darkest, Sum / 8.f);
			}
			AddInfo(FString::Printf(TEXT("Darkest hall: %.3f"), Darkest));
			// (The lowest is the NW stairwell: its sealed stairs stand on some of these places; shot 93b.)
			// Measured against Gain, the map's overall brightness: a hall its torches don't reach is what this looks for.
			TestTrue(TEXT("No hall is dark"), Darkest > 0.15f * Light.Gain);
			// What moves gets the light of the place (it is bright by a torch, less so far from all).
			Lake->SetSunStage(0);
			Lake->UpdateMoversLight(Light.Emitters[0].Pos, 0.f);
		}
		Lake->Destroy();
	}
	return true;
}

/** The arithmetic the materials do too: from the torch's side bright, from behind dark, packing loses nothing visible. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBakedLightMathTest, "AndroidGame2.World.BakedLightMath", BakedLightTestsLocal::Flags)
bool FBakedLightMathTest::RunTest(const FString& Parameters)
{
	FBakedLight::FSample S;
	S.All = 0.25f;
	S.From = FVector3f(0.f, 0.f, 2.f);
	TestNearlyEqual(TEXT("Facing one torch"), S.On(FVector3f(0.f, 0.f, 1.f)), 0.75f, 0.001f);
	TestNearlyEqual(TEXT("Side on"), S.On(FVector3f(1.f, 0.f, 0.f)), 0.25f, 0.001f);
	TestEqual(TEXT("Turned away"), S.On(FVector3f(0.f, 0.f, -1.f)), 0.f);

	FBakedLight::FGrid G;
	G.Corner = FVector(1000.f, -500.f, 30.f);
	G.YawDegrees = 68.f;
	G.CellCm = FVector(40.f, 40.f, 45.f);
	G.Cells = FIntVector(10, 6, 4);
	TestTrue(TEXT("There and back"), G.ToLocal(G.ToWorld(FVector(123.f, 45.f, 67.f))).Equals(FVector(123.f, 45.f, 67.f), 0.01f));
	TestTrue(TEXT("Its cells are inside"), G.Contains(G.CellCenter(0, 0, 0)) && G.Contains(G.CellCenter(9, 5, 3)));
	TestFalse(TEXT("Beyond it isn't"), G.Contains(G.CellCenter(10, 5, 3)));
	return true;
}

#endif
