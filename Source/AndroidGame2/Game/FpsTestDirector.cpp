#include "Game/FpsTestDirector.h"

#include "Components/PrimitiveComponent.h"
#include "DynamicRHI.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeShotDirector.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Player/FPSCharacter.h"
#include "RenderTimer.h"
#include "UnrealClient.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogFpsTest, Log, All);

namespace FpsTestLocal
{
	constexpr float SettleSeconds = 1.6f;
	constexpr float MeasureSeconds = 3.f;
	const TCHAR* const Views[] = { TEXT("yard"), TEXT("forest"), TEXT("fight") };
}

AFpsTestDirector::AFpsTestDirector()
{
	PrimaryActorTick.bCanEverTick = true;
}

bool AFpsTestDirector::IsRequested()
{
	return FParse::Param(FCommandLine::Get(), TEXT("fpstest"));
}

void AFpsTestDirector::MakeVariants()
{
	auto Add = [this](const TCHAR* Name, bool bHighest, EResolution R = EResolution::P504, TArray<FString> Hide = {}, TArray<TPair<FString, FString>> CVars = {})
	{
		Variants.Add({ Name, bHighest, uint8(R), false, MoveTemp(Hide), MoveTemp(CVars) });
	};
	Add(TEXT("lowest"), false);
	Add(TEXT("highest"), true);
	Add(TEXT("highest 720p"), true, EResolution::P720);
	Add(TEXT("highest full"), true, EResolution::Full);
	Add(TEXT("highest 360p"), true, EResolution::P360);
	Add(TEXT("highest, adaptive"), true);
	Variants.Last().bAdaptive = true;
	Add(TEXT("lowest 360p"), false, EResolution::P360);
	Add(TEXT("highest - grass"), true, EResolution::P504, { TEXT("Grass") });
	Add(TEXT("highest - trees"), true, EResolution::P504, { TEXT("QT_"), TEXT("TreeC"), TEXT("OldTree") });
	Add(TEXT("highest - fog sheets"), true, EResolution::P504, { TEXT("FogSheet") });
	Add(TEXT("highest - ground"), true, EResolution::P504, { TEXT("Terrain") });
	Add(TEXT("highest - water"), true, EResolution::P504, { TEXT("Water") });
	Add(TEXT("highest - sky"), true, EResolution::P504, { TEXT("Sky") });
	Add(TEXT("highest - shadows"), true, EResolution::P504, {}, { { TEXT("r.ShadowQuality"), TEXT("0") } });
	Add(TEXT("highest - anything"), true, EResolution::P504, { TEXT("") });
	Add(TEXT("highest again"), true); // the phone gets warm: how much slower than at the start
}

void AFpsTestDirector::SetView(int32 InView)
{
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AFPSCharacter* Player = PC ? Cast<AFPSCharacter>(PC->GetPawn()) : nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!GM || !Player || !Lake)
	{
		return;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	auto On = [&](float Th, float D)
	{
		const FVector2D S = T.ShorePoint(Th);
		const FVector2D XY = (S + T.InlandNormal(S.X, S.Y) * D) * 100.f + FVector2D(Lake->GetActorLocation());
		return FVector(XY, Lake->GetGroundZ(XY));
	};
	if (InView == 0)
	{
		const FTransform Spawn = Lake->GetPlayerSpawnTransform();
		Home = Spawn.GetLocation();
		LookAt = Spawn.Rotator();
	}
	else
	{
		Home = On(1.7f, 15.f) + FVector(0, 0, 100.f);
		LookAt = InView == 1 ? (On(1.75f, 40.f) - On(1.7f, 15.f)).GetSafeNormal2D().Rotation() : (On(2.f, 17.f) - On(1.7f, 15.f)).GetSafeNormal2D().Rotation();
	}
	Player->ResetToSpawn(FTransform(LookAt, Home));
	PC->SetViewTarget(Player);
	if (InView == 2)
	{
		for (int32 i = 0; i < 12; ++i)
		{
			const FVector Feet = On(1.7f + 0.12f + 0.025f * i, 8.f + (i * 7) % 15);
			const FTransform At((Home - Feet).GetSafeNormal2D().Rotation(), Feet + FVector(0, 0, 110.f));
			if (AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				C->SetKind(EEnemyKind::Spear, 6.f);
				C->FinishSpawning(At);
				C->Tags.Add(TEXT("FpsTest"));
				GM->RegisterEnemy(C);
			}
		}
	}
}

void AFpsTestDirector::Apply(const FVariant& V)
{
	FGameSettings& S = FGameSettings::Get();
	S.Resolution = EResolution(V.Resolution);
	S.Grass = V.bHighest ? EGrassQuality::High : EGrassQuality::Lowest;
	S.Enemies = S.Trees = V.bHighest ? EGraphicsQuality::Highest : EGraphicsQuality::Low;
	S.bAdaptive = V.bAdaptive;
	S.bAutoFire = false;
	if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		Lake->ApplyGrassQuality();
		Lake->ApplyTreeQuality();
	}
	for (const TPair<FString, FString>& C : V.CVars)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*C.Key))
		{
			OldCVars.Emplace(C.Key, Var->GetString());
			Var->Set(*C.Value, ECVF_SetByConsole);
		}
	}
	if (V.HideMaterials.Num() == 0)
	{
		return;
	}
	TSet<FString> Names;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UPrimitiveComponent*> Comps(*It);
		for (UPrimitiveComponent* P : Comps)
		{
			if (!P->IsVisible() || P->GetNumMaterials() == 0)
			{
				continue;
			}
			bool bHide = false;
			for (int32 m = 0; m < P->GetNumMaterials() && !bHide; ++m)
			{
				const UMaterialInterface* M = P->GetMaterial(m);
				// (material instances made at run time are named after nothing: their parent tells)
				const FString Name = M ? M->GetPathName() + TEXT(" ") + (Cast<UMaterialInstance>(M) && Cast<UMaterialInstance>(M)->Parent ? Cast<UMaterialInstance>(M)->Parent->GetName() : FString()) : FString();
				for (const FString& Want : V.HideMaterials)
				{
					bHide |= Want.IsEmpty() || Name.Contains(Want, ESearchCase::CaseSensitive);
				}
				if (bHide)
				{
					Names.Add(FPaths::GetBaseFilename(Name));
				}
			}
			if (bHide)
			{
				P->SetVisibility(false);
				Hidden.Add(P);
			}
		}
	}
	UE_LOG(LogFpsTest, Log, TEXT("[fpstest] hidden: %d things: %s"), Hidden.Num(), *FString::Join(Names, TEXT(", ")).Left(300));
}

void AFpsTestDirector::Undo()
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& P : Hidden)
	{
		if (P.IsValid())
		{
			P->SetVisibility(true);
		}
	}
	Hidden.Reset();
	for (const TPair<FString, FString>& C : OldCVars)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*C.Key))
		{
			Var->Set(*C.Value, ECVF_SetByConsole);
		}
	}
	OldCVars.Reset();
}

void AFpsTestDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	using namespace FpsTestLocal;
	const float Real = float(FApp::GetDeltaTime());
	Time += Real;
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (Time < 0.f || !GM)
	{
		return;
	}
	if (Variant < 0)
	{
		MakeVariants();
		GM->StartNewGame(false);
		ALakeShotDirector::ShowHud();
		Variant = 0;
		SetView(0);
		Apply(Variants[0]);
		Time = -2.f;
		return;
	}
	// The same picture all the time: nobody but the fight's own creatures, and they stay where they are.
	for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
	{
		if (IsValid(E))
		{
			if (E->ActorHasTag(TEXT("FpsTest")))
			{
				E->CustomTimeDilation = 0.02f;
			}
			else
			{
				// (Not destroyed: that would win the day.)
				E->SetActorHiddenInGame(true);
				E->CustomTimeDilation = 0.0001f;
			}
		}
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetControlRotation(LookAt);
		if (AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn()))
		{
			Player->Heal(1000.f);
		}
	}
	if (Time < SettleSeconds)
	{
		return;
	}
	++Frames;
	Seconds += Real;
	GameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
	RenderMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
	RhiMs += FPlatformTime::ToMilliseconds(GRHIThreadTime);
	GpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	if (Seconds < MeasureSeconds)
	{
		return;
	}
	FIntPoint Size(0, 0);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		Size = GEngine->GameViewport->Viewport->GetSizeXY();
	}
	UE_LOG(LogFpsTest, Log, TEXT("[fpstest] %-7s | %-24s | %5.1f fps | frame %5.1f ms | game %5.1f | render %5.1f | rhi %5.1f | gpu %5.1f | %dx%d"),
		Views[View], *Variants[Variant].Name, Frames / Seconds, Seconds / Frames * 1000.0, GameMs / Frames, RenderMs / Frames, RhiMs / Frames, GpuMs / Frames, Size.X, Size.Y);
	Frames = 0;
	Seconds = GameMs = RenderMs = RhiMs = GpuMs = 0.0;
	Time = 0.f;
	Undo();
	if (++Variant >= Variants.Num())
	{
		Variant = 0;
		if (++View >= int32(UE_ARRAY_COUNT(Views)))
		{
			UE_LOG(LogFpsTest, Log, TEXT("[fpstest] done"));
			SetActorTickEnabled(false);
			UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
			return;
		}
		SetView(View);
		Time = -2.f;
	}
	Apply(Variants[Variant]);
}
