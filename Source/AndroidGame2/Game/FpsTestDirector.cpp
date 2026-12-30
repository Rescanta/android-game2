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
#include "World/GrassField.h"
#include "World/LakeWorld.h"
#include "World/TreeImpostors.h"

DEFINE_LOG_CATEGORY_STATIC(LogFpsTest, Log, All);

namespace FpsTestLocal
{
	constexpr float SettleSeconds = 1.6f;
	constexpr float MeasureSeconds = 3.f;
	const TCHAR* const Views[] = { TEXT("yard"), TEXT("forest"), TEXT("fight"), TEXT("scope"), TEXT("walk"), TEXT("fog"), TEXT("crowd") };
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
		FVariant& V = Variants.AddDefaulted_GetRef();
		V.Name = Name;
		V.bHighest = bHighest;
		V.Resolution = uint8(R);
		V.HideMaterials = MoveTemp(Hide);
		V.CVars = MoveTemp(CVars);
	};
	if (View == 3)
	{
		for (const bool bHigh : { false, true })
		{
			for (int32 i = 0; i < 4; ++i)
			{
				Add(i % 2 == 0 ? TEXT("no grass there") : TEXT("2D field"), bHigh);
				Variants.Last().Name += FString(i >= 2 ? TEXT(", black ring") : TEXT("")) + (bHigh ? TEXT(", highest") : TEXT(", lowest"));
				Variants.Last().Scope = i % 2 == 0 ? 1 : 3;
				Variants.Last().bScopeMask = i >= 2;
			}
		}
		return;
	}
	if (View == 6)
	{
		// 30 spear enemies 65-90 m away.
		for (int32 i = 0; i < 2; ++i)
		{
			Add(TEXT("highest"), true);
			Add(TEXT("lowest"), false);
		}
		return;
	}
	if (View == 5)
	{
		for (int32 i = 0; i < 2; ++i)
		{
			for (const bool bHigh : { false, true })
			{
				for (const int32 Lod : { 0, 1, 2 })
				{
					Add(*FString::Printf(TEXT("%s, fog trees %s"), bHigh ? TEXT("highest") : TEXT("lowest"), Lod == 0 ? TEXT("full") : Lod == 1 ? TEXT("a third") : TEXT("simplest")), bHigh);
					Variants.Last().FogTreeLod = Lod;
				}
			}
		}
		return;
	}
	for (int32 i = 0; i < 2; ++i)
	{
		// (twice in turn: the phone gets warm)
		Add(TEXT("highest, full tufts"), true);
		Variants.Last().bSimpleTufts = false;
		Add(TEXT("highest"), true);
	}
	Add(TEXT("highest, 360p"), true, EResolution::P360);
	Add(TEXT("lowest"), false);
	for (const bool bHigh : { true, false })
	{
		Add(bHigh ? TEXT("highest, 2D grass to the trees") : TEXT("lowest, 2D grass to the trees"), bHigh);
		Variants.Last().Scope = 4;
	}
	Add(TEXT("highest - grass"), true, EResolution::P504, { TEXT("Grass") });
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
		LookAt = InView == 3 ? (On(2.45f, 20.f) - On(1.7f, 15.f) - FVector(0.f, 0.f, 170.f)).Rotation() : InView == 1 ? (On(1.75f, 40.f) - On(1.7f, 15.f)).GetSafeNormal2D().Rotation() : (On(2.f, 17.f) - On(1.7f, 15.f)).GetSafeNormal2D().Rotation();
	}
	if (InView == 5)
	{
		// At the invisible wall, looking along the trees in the fog.
		const float Edge = T.BoundaryDistance(1.7f);
		Home = On(1.7f, Edge - 1.f) + FVector(0, 0, 100.f);
		LookAt = (On(1.78f, Edge + 3.f) - On(1.7f, Edge - 1.f)).GetSafeNormal2D().Rotation();
	}
	if (InView >= 3)
	{
		// (The fight's creatures would stand in the way.)
		for (AEnemyBase* E : GM->GetEnemies())
		{
			if (IsValid(E))
			{
				E->SetActorHiddenInGame(true);
			}
		}
	}
	Player->ResetToSpawn(FTransform(LookAt, Home));
	PC->SetViewTarget(Player);
	if (InView == 6)
	{
		LookAt = (On(2.35f, 15.f) - On(1.7f, 15.f)).GetSafeNormal2D().Rotation();
	}
	if (InView == 2 || InView == 6)
	{
		for (int32 i = 0; i < (InView == 6 ? 30 : 12); ++i)
		{
			const FVector Feet = InView == 6 ? On(2.3f + 0.01f * i, 5.f + (i * 7) % 22) : On(1.7f + 0.12f + 0.025f * i, 8.f + (i * 7) % 15);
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
		Lake->SetFogTreeLod(V.FogTreeLod);
		if (Lake->GetGrassRing())
		{
			Lake->GetGrassRing()->SetSimpleTufts(V.bSimpleTufts);
		}
		if (V.bTrees3D && Lake->GetTreeSwap())
		{
			Lake->GetTreeSwap()->SetNearMetres(100000.f);
		}
		if (Lake->GetGrassField())
		{
			Lake->GetGrassField()->ForceShown = V.Scope == 3 || V.Scope == 4 ? 1 : 0;
		}
	}
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(GetWorld()->GetFirstPlayerController()->GetPawn()))
	{
		Player->bScopeMask = V.bScopeMask;
		const bool bScope = V.Scope >= 1 && V.Scope <= 3;
		if (V.Scope > 0)
		{
			Player->GetArsenalMutable().TakeWeapon(EWeapon::Sniper);
			Player->WeaponsChanged();
		}
		if (Player->IsAiming() != bScope)
		{
			Player->ToggleAim();
		}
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
		// Through the scope the view wanders over the meadow far away, as when looking for somebody.
		LookedFor += Real;
		PC->SetControlRotation(LookAt + FRotator(0.f, View == 3 ? 7.f * FMath::Sin(LookedFor * 0.9f) : 0.f, 0.f));
		if (AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn()))
		{
			if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && View == 4)
			{
				// Running round the lake, looking a little to both sides: the same way for every variant.
				const FLakeTerrain& T = Lake->GetTerrain();
				const float Way = FMath::Max(Time, 0.f) * 0.11f;
				auto At = [&](float Th)
				{
					const FVector2D S = T.ShorePoint(Th);
					const FVector2D XY = (S + T.InlandNormal(S.X, S.Y) * 15.f) * 100.f + FVector2D(Lake->GetActorLocation());
					return FVector(XY, Lake->GetGroundZ(XY) + 100.f);
				};
				Player->SetActorLocation(At(1.7f + Way), false, nullptr, ETeleportType::TeleportPhysics);
				PC->SetControlRotation((At(1.75f + Way) - At(1.7f + Way)).GetSafeNormal2D().Rotation() + FRotator(0.f, 25.f * FMath::Sin(FMath::Max(Time, 0.f) * 1.5f), 0.f));
			}
			Player->Heal(1000.f);
		}
	}
	if (Time < SettleSeconds)
	{
		return;
	}
	++Frames;
	Seconds += Real;
	Longest.Add(Real * 1000.f);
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
	Longest.Sort();
	const float Slow = Longest[FMath::Max(0, FMath::FloorToInt(Longest.Num() * 0.97f) - 1)];
	Worst = Longest.Last();
	Longest.Reset();
	UE_LOG(LogFpsTest, Log, TEXT("[fpstest] %-7s | %-34s | %5.1f fps | frame %5.1f, 3%% over %5.1f, worst %5.1f ms | game %5.1f | render %5.1f | rhi %5.1f | gpu %5.1f | %dx%d"),
		Views[View], *Variants[Variant].Name, Frames / Seconds, Seconds / Frames * 1000.0, Slow, Worst, GameMs / Frames, RenderMs / Frames, RhiMs / Frames, GpuMs / Frames, Size.X, Size.Y);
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
		Variants.Reset();
		MakeVariants();
		SetView(View);
		Time = -2.f;
	}
	Apply(Variants[Variant]);
}
