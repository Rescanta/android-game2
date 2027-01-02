#include "World/LakeWorld.h"
#include "World/LabyrinthLayout.h"
#include "World/LabyrinthThemes.h"
#include "World/LakeCastleRules.h"
#include "World/TreeShapes.h"
#include "Async/Async.h"
#include "EngineUtils.h"
#include "World/FallenTree.h"
#include "World/ChickenHut.h"
#include "World/HutArchers.h"
#include "Game/GameSettings.h"
#include "Engine/OverlapResult.h"
#include "Game/MultiRules.h"
#include "Player/WallBlock.h"
#include "World/CastleLayout.h"
#include "World/CastleNav.h"
#include "World/RuinsLayout.h"
#include "World/BigCastleLayout.h"
#include "World/BigCastleTorches.h"
#include "World/GrandCastleLayout.h"
#include "Game/SurvivalRules.h"
#include "Game/TestRules.h"
#include "World/GrassField.h"
#include "World/GrassRing.h"
#include "World/TreeColours.h"
#include "World/TreeImpostors.h"

#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/Texture2D.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "World/Fireplace.h"
#include "Components/DirectionalLightComponent.h"
#include "Game/DayCycle.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLakeWorld, Log, All);

namespace
{
#ifndef ANDROIDGAME2_LAKE_METRES
#define ANDROIDGAME2_LAKE_METRES // both World/*.cpp define it; unity builds may put them in one file
	constexpr float M = 100.f; // metres -> cm
#endif

	template <typename T>
	T* LoadAsset(const TCHAR* Path)
	{
		T* Obj = LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Obj)
		{
			UE_LOG(LogLakeWorld, Warning, TEXT("Missing asset %s (run tools/build-content.sh)"), Path);
		}
		return Obj;
	}

	FQuat YawQuat(float Degrees)
	{
		return FQuat(FVector::UpVector, FMath::DegreesToRadians(Degrees));
	}
	/** Rocks at least this big (scale, ~0.6 m across) get an invisible solid box; smaller ones are stepped over. */
	constexpr float StoneColliderMinScale = 0.55f;
}

ALakeWorld::ALakeWorld()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;

	// Sunny summer day like the reference video: sun behind the player's left shoulder.
	const float SpawnYaw = Terrain.PlayerSpawnYawDegrees();
	UDirectionalLightComponent* Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetWorldRotation(FRotator(-48.f, SpawnYaw - 35.f, 0.f));
	Sun->SetIntensity(9.f);
	Sun->SetAtmosphereSunLight(true);
	Sun->DynamicShadowDistanceMovableLight = 6000.f;
	// Real sun shadows only from creatures and allies (their parts are marked bCastCinematicShadow,
	// World/CinematicShadows.h); trees, the house and rocks have theirs drawn on the ground (SetSunStage).
	Sun->bCastShadowsFromCinematicObjectsOnly = true;
	Sun->DynamicShadowCascades = 2;

	USkyLightComponent* Sky = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	Sky->SetupAttachment(Root);
	Sky->SetMobility(EComponentMobility::Movable);
	Sky->bRealTimeCapture = true;
	Sky->SetIntensity(1.f);

	USkyAtmosphereComponent* Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(Root);
	// Brighter, lighter-blue summer sky (the mobile renderer otherwise shows a deep navy zenith).
	Atmosphere->SkyLuminanceFactor = FLinearColor(1.7f, 1.7f, 1.7f);

	// Unbound post process: at night it holds the exposure (SetSunStage); by day it changes nothing.
	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(Root);
	PostProcess->bUnbound = true;

	UExponentialHeightFogComponent* Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Root);
	Fog->SetFogDensity(0.0035f);
	Fog->SetFogHeightFalloff(0.08f);
}

ALakeWorld* ALakeWorld::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	static TWeakObjectPtr<const UWorld> CachedWorld;
	static TWeakObjectPtr<ALakeWorld> CachedLake;
	if (CachedWorld.Get() == World && CachedLake.IsValid() && CachedLake->GetWorld() == World)
	{
		return CachedLake.Get();
	}
	TActorIterator<ALakeWorld> It(const_cast<UWorld*>(World));
	ALakeWorld* Found = It ? *It : nullptr;
	if (Found)
	{
		CachedWorld = World;
		CachedLake = Found;
	}
	return Found;
}

bool ALakeWorld::UseLowEndRendering()
{
#if PLATFORM_ANDROID || PLATFORM_IOS
	return true;
#else
	return FParse::Param(FCommandLine::Get(), TEXT("mobileperf"));
#endif
}

void ALakeWorld::ApplyLowEndRenderingSettings()
{
	auto Set = [](const TCHAR* Name, const TCHAR* Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	};
#if !PLATFORM_ANDROID
	// Desktop -mobileperf: mirror Android_Low in Config/DefaultDeviceProfiles.ini.
	// On Android, DefaultDeviceProfiles.ini already sets the right tier for Low / Mid / High GPUs.
	Set(TEXT("r.Mobile.AntiAliasing"), TEXT("0"));
	Set(TEXT("r.BloomQuality"), TEXT("0"));
	Set(TEXT("r.AmbientOcclusionLevels"), TEXT("0"));
	Set(TEXT("r.DepthOfFieldQuality"), TEXT("0"));
	Set(TEXT("r.LensFlareQuality"), TEXT("0"));
	Set(TEXT("r.LightShaftQuality"), TEXT("0"));
	Set(TEXT("r.RefractionQuality"), TEXT("0"));
	Set(TEXT("r.Tonemapper.Quality"), TEXT("1"));
	Set(TEXT("r.MaxAnisotropy"), TEXT("2"));
	Set(TEXT("r.ShadowQuality"), TEXT("1"));
	Set(TEXT("r.Shadow.CSM.MaxMobileCascades"), TEXT("1"));
	Set(TEXT("r.Shadow.MaxCSMResolution"), TEXT("512"));
	Set(TEXT("r.Shadow.DistanceScale"), TEXT("0.5"));
	Set(TEXT("r.Mobile.SupportInsetShadows"), TEXT("0"));
	Set(TEXT("r.SkeletalMeshLODBias"), TEXT("1"));
#endif
	// Lamps per screen tile (the other two are what Unreal uses on Android anyway: here so that -mobileperf shows the same).
	Set(TEXT("r.Forward.MaxCulledLightsPerCell"), *FString::FromInt(MaxLightsPerTile));
	Set(TEXT("r.Forward.LightGridSizeZ"), TEXT("8"));
	Set(TEXT("r.Forward.LightLinkedListCulling"), TEXT("0"));
}

void ALakeWorld::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UWorld* World = GetWorld();
	if (World && !World->IsGameWorld() && bPreviewInEditor && !IsTemplate())
	{
		Build();
	}
}

void ALakeWorld::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	UWorld* World = GetWorld();
	// Build before players spawn so the ground has collision when the pawn appears.
	if (World && World->IsGameWorld() && !bBuilt)
	{
		// TEST ("?Test" on the map URL): a totally plain flat square floor (no grass, no fog, nothing else).
		// SURVIVAL ("?Survival" on the map URL): the same actor builds the flat square field in fog instead.
		// CASTLE DEFENCE ("?Castle" on the map URL): open hilltop 3D castle courtyard overlooking an alpine valley.
		bMultiplayer = World->URL.HasOption(TEXT("Survival")) && World->URL.HasOption(TEXT("Multi"));
		if (bMultiplayer)
		{
			// SURVIVAL MULTIPLAYER (MultiRules::HostOptions, the joining phone "<ip>?Survival?Multi"): the map the host chose.
			switch (MultiMapOf(*World))
			{
			case MultiRules::EMap::Fog:         Terrain = FLakeTerrain::MakeArena(SurvivalRules::ArenaHalfMetres); break;
			case MultiRules::EMap::Ruins:       Terrain = FLakeTerrain::MakeRuins(); break;
			case MultiRules::EMap::GrandCastle: Terrain = FLakeTerrain::MakeGrandCastle(); break;
			case MultiRules::EMap::BigCastle:   Terrain = FLakeTerrain::MakeBigCastle(); break;
			case MultiRules::EMap::CastleDefence: Terrain = FLakeTerrain::MakeCastle(); break;
			case MultiRules::EMap::Labyrinth:   Terrain = FLakeTerrain::MakeLabyrinth(MultiRules::MazeFromOption(MultiOptionOf(*World))); break;
			default:                            Terrain = FLakeTerrain::MakeMultiArena(); break;
			}
		}
		else if (World->URL.HasOption(TEXT("BigCastle")))
		{
			Terrain = FLakeTerrain::MakeBigCastle();
		}
		else if (World->URL.HasOption(TEXT("Labyrinth")))
		{
			int32 LabLevel = 1;
			if (const TCHAR* Opt = World->URL.GetOption(TEXT("LabyrinthLevel="), nullptr))
			{
				LabLevel = FMath::Max(1, FCString::Atoi(Opt));
			}
			Terrain = FLakeTerrain::MakeLabyrinth(LabLevel);
		}
		else if (World->URL.HasOption(TEXT("GrandCastle")))
		{
			Terrain = FLakeTerrain::MakeGrandCastle();
		}
		else if (World->URL.HasOption(TEXT("Survival2")))
		{
			Terrain = FLakeTerrain::MakeRuins();
		}
		else if (World->URL.HasOption(TEXT("Castle")))
		{
			Terrain = FLakeTerrain::MakeCastle();
		}
		else if (World->URL.HasOption(TEXT("Test")))
		{
			Terrain = World->URL.HasOption(TEXT("Tutorial")) ? FLakeTerrain::MakeTutorial() : FLakeTerrain::MakePlainArena(TestRules::ArenaHalfMetres);
		}
		else if (World->URL.HasOption(TEXT("Survival")))
		{
			Terrain = World->URL.HasOption(TEXT("Nothingness")) ? FLakeTerrain::MakeMultiArena() : FLakeTerrain::MakeArena(SurvivalRules::ArenaHalfMetres);
		}
		if (UseLowEndRendering())
		{
			ApplyLowEndRenderingSettings();
			if (USkyLightComponent* Sky = FindComponentByClass<USkyLightComponent>())
			{
				// Capture the sky once (after the world is built) instead of re-rendering it every frame.
				Sky->bRealTimeCapture = false;
				Sky->SourceType = SLS_CapturedScene;
			}
		}
		if (FGameSettings::Get().Shadows != EShadowQuality::High || FGameSettings::Get().Post != EPostQuality::High)
		{
			FGameSettings::Get().ApplyGraphicsCVars();
		}
		Build();
		if (UseLowEndRendering())
		{
			if (USkyLightComponent* Sky = FindComponentByClass<USkyLightComponent>())
			{
				Sky->RecaptureSky();
			}
		}
		BakeLightIfAsked();
		if (World->GetNetMode() == NM_Client)
		{
			SetSunStage(Terrain.bCastle ? 7 : 0); // the map's light and drawn shadows (as ALakeGameMode::UpdateSun): no game mode on the joining phone to set them
		}
	}
}

FString ALakeWorld::MultiOptionOf(const UWorld& World)
{
	// (The host sends its choice as the "redirect URL" of the welcome message, which the engine keeps in the URL.)
	return World.GetNetMode() == NM_Client ? World.URL.RedirectURL : FString(World.URL.GetOption(TEXT("MultiMap="), TEXT("")));
}

MultiRules::EMap ALakeWorld::MultiMapOf(const UWorld& World)
{
	return MultiRules::FromOption(MultiOptionOf(World));
}

MultiRules::EMap ALakeWorld::GetMultiMap() const
{
	return Terrain.bCastle ? MultiRules::EMap::CastleDefence : Terrain.bLabyrinth ? MultiRules::EMap::Labyrinth : Terrain.bBigCastle ? MultiRules::EMap::BigCastle : Terrain.bGrandCastle ? MultiRules::EMap::GrandCastle : Terrain.bRuins ? MultiRules::EMap::Ruins
		: Terrain.bEdgeFog ? MultiRules::EMap::Nothingness : MultiRules::EMap::Fog;
}

FGrandCastleNav& ALakeWorld::GetGrandCastleNav() const
{
	UWorld* World = GetWorld();
	const FVector Origin = GetActorLocation();
	if (!GrandCastleNav.IsBuilt())
	{
		const double Start = FPlatformTime::Seconds();
		// A body with its feet a little off the floor (steps and thresholds aren't in the way): a man-sized one, or a giant's.
		// Only the castle itself counts.
		constexpr float Lift = 0.35f;
		GrandCastleNav.Build([&](const FVector& Feet, float Radius)
		{
			const float Half = Radius > FGrandCastleNav::BodyRadius ? 1.8f : 0.7f;
			TArray<FOverlapResult> Hits;
			World->OverlapMultiByObjectType(Hits, Origin + (Feet + FVector(0, 0, Lift + Half)) * M, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
				FCollisionShape::MakeCapsule(Radius * M, Half * M));
			return !Hits.ContainsByPredicate([this](const FOverlapResult& H) { return H.GetActor() == this; });
		});
		UE_LOG(LogLakeWorld, Log, TEXT("Grand Castle: ways through the halls found in %.2fs"), FPlatformTime::Seconds() - Start);
	}
	GrandCastleNav.SetWalls(StandingWalls());
	return GrandCastleNav;
}

FBigCastleNav& ALakeWorld::GetBigCastleNav() const
{
	if (!BigCastleNav.IsBuilt())
	{
		const double Start = FPlatformTime::Seconds();
		UWorld* World = GetWorld();
		const FVector Origin = GetActorLocation();
		// (As in the Grand Castle: the feet a little off the floor, and only the castle itself counts.)
		constexpr float Lift = 0.35f, Half = 0.7f;
		const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		auto Middle = [&](const FVector& Feet) { return Origin + (Feet + FVector(0, 0, Lift + Half)) * M; };
		BigCastleNav.Build([&](const FVector& Feet)
		{
			TArray<FOverlapResult> Hits;
			World->OverlapMultiByObjectType(Hits, Middle(Feet), FQuat::Identity, Solid, FCollisionShape::MakeCapsule(FBigCastleNav::BodyRadius * M, Half * M));
			FHitResult Floor;
			return !Hits.ContainsByPredicate([this](const FOverlapResult& H) { return H.GetActor() == this; })
				&& World->LineTraceSingleByObjectType(Floor, Middle(Feet), Origin + (Feet - FVector(0, 0, 0.45f)) * M, Solid); // (there really is a floor)
		},
		[&](const FVector& From, const FVector& To)
		{
			FHitResult Hit;
			return !World->SweepSingleByObjectType(Hit, Middle(From), Middle(To), FQuat::Identity, Solid, FCollisionShape::MakeCapsule(0.33f * M, Half * M));
		});
		UE_LOG(LogLakeWorld, Log, TEXT("Big Castle: ways through the halls found in %.2fs (%d places)"), FPlatformTime::Seconds() - Start, BigCastleNav.CountOpen());
	}
	BigCastleNav.SetWalls(StandingWalls());
	return BigCastleNav;
}

TArray<FGrandCastleNav::FWall> ALakeWorld::StandingWalls() const
{
	TArray<FGrandCastleNav::FWall> Walls;
	for (TActorIterator<AWallBlock> It(GetWorld()); It; ++It)
	{
		if (!It->IsCrumbling())
		{
			FGrandCastleNav::FWall W;
			W.Centre = FVector2D(ToMetres(It->GetBase()));
			W.Along = FVector2D(It->GetActorForwardVector());
			W.HalfLength = It->GetWidth() / 200.f;
			W.HalfThickness = WallRules::ThicknessCm / 200.f;
			W.FloorZ = ToMetres(It->GetBase()).Z;
			Walls.Add(W);
		}
	}
	return Walls;
}

float ALakeWorld::SunYawFor(int32 StageIndex) const
{
	// Noon light comes from behind the player's left shoulder at the spawn (like the reference video).
	return Terrain.PlayerSpawnYawDegrees() - 35.f + DayRules::Stage(StageIndex).Azimuth;
}

UMaterialParameterCollection* ALakeWorld::GetLakeParameters()
{
	static TWeakObjectPtr<UMaterialParameterCollection> Cached;
	if (!Cached.IsValid())
	{
		Cached = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Lake/Materials/MPC_Lake.MPC_Lake"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	return Cached.Get();
}

ALakeWorld::FShadowJob ALakeWorld::MakeShadowJob(int32 StageIndex) const
{
	const DayRules::FSunStage& S = DayRules::Stage(StageIndex);
	FShadowJob Job;
	Job.Casters = ShadowCasters;
	Job.Half = Terrain.bRuins ? FVector2D(RuinsLayout::ShadowHalfM) : Terrain.bCastle ? FVector2D(CastleLayout::ShadowHalfM) : FVector2D(Terrain.HalfX, Terrain.HalfY);
	Job.Mid = FVector2D(Terrain.bCastle ? CastleLayout::ShadowCenterX : 0.f, 0.f);
	Job.YardCasters = YardShadowCasters;
	Job.bNight = S.bNight;
	if (S.bNight)
	{
		Job.Fires = Terrain.FirePlaces();
	}
	Job.Elevation = Terrain.bRuins ? 34.f : S.Elevation;
	Job.Yaw = Terrain.bRuins ? 128.f : SunYawFor(StageIndex);
	Job.Blur = (Terrain.bCastle || Terrain.bRuins) ? 2 : 1;
	return Job;
}

TArray<uint8> ALakeWorld::PaintShadowJob(const FShadowJob& Job)
{
	FShadowPainter Painter(Job.Mid - Job.Half, Job.Mid + Job.Half, ShadowMapSize);
	if (Job.bNight)
	{
		// No moon shadows; the fires throw them (their light and the torch light the rest).
		for (const FVector2D& Fire : Job.Fires)
		{
			Painter.PaintPoint(Job.Casters, Fire, FireRules::LightHeightM, FireRules::LightRadiusM);
		}
	}
	else
	{
		Painter.PaintSun(Job.Casters, Job.Elevation, Job.Yaw);
	}
	Painter.Blur(Job.Blur);
	if (!Job.YardCasters.Num() || Job.bNight)
	{
		return Painter.GetPixels();
	}
	// The closed yard lies two storeys lower: its ground gets a picture of its own, set into the big one.
	using namespace CastleLayout;
	constexpr int32 YardSize = 768;
	FShadowPainter Yard(FVector2D(YardX0, -YardHalfY), FVector2D(YardX1, YardHalfY), YardSize);
	Yard.PaintSun(Job.YardCasters, Job.Elevation, Job.Yaw);
	Yard.Blur(2);
	TArray<uint8> Pixels = Painter.GetPixels();
	const FVector2D Min = Job.Mid - Job.Half, PxPerM = FVector2D(ShadowMapSize) / (2. * Job.Half);
	auto PixelX = [&](float X) { return FMath::Clamp(FMath::RoundToInt((X - Min.X) * PxPerM.X), 0, ShadowMapSize); };
	auto PixelY = [&](float Y) { return FMath::Clamp(FMath::RoundToInt((Y - Min.Y) * PxPerM.Y), 0, ShadowMapSize); };
	for (int32 PY = PixelY(-YardHalfY); PY < PixelY(YardHalfY); ++PY)
	{
		for (int32 PX = PixelX(YardX0); PX < PixelX(YardX1); ++PX)
		{
			Pixels[PY * ShadowMapSize + PX] = Yard.At(FVector2D((PX + 0.5) / PxPerM.X, (PY + 0.5) / PxPerM.Y) + Min);
		}
	}
	return Pixels;
}

TArray<uint8> ALakeWorld::PaintShadows(int32 StageIndex) const
{
	return PaintShadowJob(MakeShadowJob(StageIndex));
}

void ALakeWorld::RepaintShadows()
{
	// The other stages are painted anew when they come.
	const int32 Stage = CurrentStage;
	TObjectPtr<UTexture2D> Now = ShadowTextures.FindRef(Stage);
	ShadowTextures.Reset();
	const int32 Serial = ++ShadowSerial;
	if (Stage == INDEX_NONE || !Now)
	{
		return;
	}
	ShadowTextures.Add(Stage, Now);
	TWeakObjectPtr<ALakeWorld> Me(this);
	Async(EAsyncExecution::ThreadPool, [Me, Serial, Stage, Job = MakeShadowJob(Stage)]()
	{
		TArray<uint8> Pixels = PaintShadowJob(Job);
		AsyncTask(ENamedThreads::GameThread, [Me, Serial, Stage, Pixels = MoveTemp(Pixels)]()
		{
			ALakeWorld* World = Me.Get();
			UTexture2D* Tex = World && World->ShadowSerial == Serial ? World->ShadowTextures.FindRef(Stage).Get() : nullptr;
			if (!Tex || !Tex->GetResource())
			{
				return;
			}
			uint8* Data = new uint8[Pixels.Num()];
			FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num());
			Tex->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, ShadowMapSize, ShadowMapSize), ShadowMapSize, 1, Data,
				[](uint8* SrcData, const FUpdateTextureRegion2D* Regions)
				{
					delete[] SrcData;
					delete Regions;
				});
		});
	});
}

void ALakeWorld::RegisterTrunks(UInstancedStaticMeshComponent* Trunks, const TArray<FTransform>& TrunkTransforms)
{
	for (int32 i = 0; i < TrunkTransforms.Num(); ++i)
	{
		if (const FFellableTree* Known = TreesByFoot.Find(FootKey(TrunkTransforms[i].GetLocation())))
		{
			FFellableTree Tree = *Known;
			Tree.Trunk = Trunks;
			Tree.TrunkInstance = i;
			Tree.TrunkT = TrunkTransforms[i];
			FellableTrees.Add(Tree);
		}
	}
	TreesByFoot.Reset();
}

int32 ALakeWorld::FindTree(const UPrimitiveComponent* Comp, const FVector& Where) const
{
	int32 Best = INDEX_NONE;
	float BestDist = 250.f; // (a trunk is at most ~60 cm thick)
	for (int32 i = 0; i < FellableTrees.Num(); ++i)
	{
		const FFellableTree& T = FellableTrees[i];
		if (T.bFelled || !Comp || T.Trunk.Get() != Comp)
		{
			continue;
		}
		const float D = FVector::Dist2D(T.TrunkT.GetLocation(), Where);
		if (D < BestDist)
		{
			BestDist = D;
			Best = i;
		}
	}
	return Best;
}

void ALakeWorld::SetTreeStanding(FFellableTree& T, bool bStanding)
{
	T.bFelled = !bStanding;
	const FVector Away(0.f, 0.f, bStanding ? 0.f : -50000.f); // a felled tree's trunk is kept far below the ground
	if (UInstancedStaticMeshComponent* Trunk = T.Trunk.Get())
	{
		FTransform At = T.TrunkT;
		At.AddToTranslation(Away);
		Trunk->UpdateInstanceTransform(T.TrunkInstance, At, true, true, true);
	}
	if (T.Swap != INDEX_NONE && TreeSwap)
	{
		TreeSwap->SetGone(T.Swap, !bStanding);
	}
	else if (UInstancedStaticMeshComponent* Layer = T.Layer.Get())
	{
		FTransform At = T.MeshT;
		At.AddToTranslation(Away);
		Layer->UpdateInstanceTransform(T.LayerInstance, At, true, true, true);
	}
	// Its drawn shadow (crown + trunk) goes with it.
	const FVector2D Foot(FVector2D(T.TrunkT.GetLocation() - GetActorLocation()) / M);
	for (TArray<FShadowCaster>* Casters : { &ShadowCasters, &YardShadowCasters })
	{
		for (FShadowCaster& C : *Casters)
		{
			if (C.Kind != FShadowCaster::EKind::Box && FVector2D::DistSquared(C.XY, Foot) < 0.0025)
			{
				C.bGone = !bStanding;
			}
		}
	}
}

bool ALakeWorld::FellTree(int32 Index, const FVector& Dir)
{
	if (!FellableTrees.IsValidIndex(Index) || FellableTrees[Index].bFelled)
	{
		return false;
	}
	FFellableTree& T = FellableTrees[Index];
	SetTreeStanding(T, false);
	RepaintShadows();
	UMaterialInterface* Leaves = T.Leaves.Get();
	if (Leaves && T.LeafColour.GetMax() > 0.f)
	{
		// The falling copy is no instance: its leaf colour goes in as a parameter.
		UMaterialInstanceDynamic* Coloured = UMaterialInstanceDynamic::Create(Leaves, this);
		Coloured->SetVectorParameterValue(TEXT("Recolour"), T.LeafColour);
		Leaves = Coloured;
	}
	AFallenTree::Fell(GetWorld(), T.Mesh.Get(), T.Bark.Get(), Leaves, T.MeshT, Dir, FMath::Clamp(T.TrunkT.GetScale3D().X * M * 0.8f, 15.f, 60.f));
	UE_LOG(LogLakeWorld, Log, TEXT("A tree is struck down at %s"), *T.MeshT.GetLocation().ToCompactString());
	return true;
}

bool ALakeWorld::TraceTrees(const FVector& Start, const FVector& Dir, float Near, float Range, FVector& OutHook) const
{
	constexpr float WidestCrown = 1200.f;
	float Best = Range;
	bool bHit = false;
	for (const FFellableTree& T : FellableTrees)
	{
		if (T.bFelled || !T.Mesh.IsValid() || FVector::Dist2D(T.MeshT.GetLocation(), Start) > Range + WidestCrown)
		{
			continue;
		}
		const FTreeShape* Shape = FTreeShape::Find(T.Mesh->GetName());
		FVector Hook;
		const float D = Shape ? Shape->Trace(T.MeshT, Start, Dir, Near, Best, Hook) : -1.f;
		if (D >= 0.f)
		{
			Best = D;
			OutHook = Hook;
			bHit = true;
		}
	}
	return bHit;
}

void ALakeWorld::RestoreTrees()
{
	int32 N = 0;
	for (FFellableTree& T : FellableTrees)
	{
		if (T.bFelled)
		{
			SetTreeStanding(T, true);
			++N;
		}
	}
	if (N > 0)
	{
		for (TActorIterator<AFallenTree> It(GetWorld()); It; ++It)
		{
			It->Destroy();
		}
		RepaintShadows();
	}
}

UTexture2D* ALakeWorld::GetShadowTexture(int32 StageIndex)
{
	if (TObjectPtr<UTexture2D>* Found = ShadowTextures.Find(StageIndex))
	{
		return *Found;
	}
	const double Start = FPlatformTime::Seconds();
	const TArray<uint8> Pixels = PaintShadows(StageIndex);
	if (FParse::Param(FCommandLine::Get(), TEXT("dumpshadows")))
	{
		// Debug: the picture as a greyscale PGM in Saved/.
		TArray<uint8> File;
		const FString Header = FString::Printf(TEXT("P5\n%d %d\n255\n"), ShadowMapSize, ShadowMapSize);
		File.Append((const uint8*)TCHAR_TO_ANSI(*Header), Header.Len());
		File.Append(Pixels);
		FFileHelper::SaveArrayToFile(File, *(FPaths::ProjectSavedDir() / FString::Printf(TEXT("shadows_%d.pgm"), StageIndex)));
	}
	UTexture2D* Tex = UTexture2D::CreateTransient(ShadowMapSize, ShadowMapSize, PF_G8, *FString::Printf(TEXT("T_DrawnShadows_%d"), StageIndex));
	if (!Tex)
	{
		return nullptr;
	}
	Tex->SRGB = false;
	Tex->Filter = TF_Bilinear;
	Tex->AddressX = TA_Clamp;
	Tex->AddressY = TA_Clamp;
	Tex->NeverStream = true;
	FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num());
	Mip.BulkData.Unlock();
	Tex->UpdateResource();
	ShadowTextures.Add(StageIndex, Tex);
	UE_LOG(LogLakeWorld, Log, TEXT("Drawn shadows for stage %d (%s): %d casters, %.0f ms"), StageIndex, DayRules::Stage(StageIndex).Name,
		ShadowCasters.Num(), (FPlatformTime::Seconds() - Start) * 1000.0);
	return Tex;
}

void ALakeWorld::SetSunStage(int32 StageIndex)
{
	StageIndex = ((StageIndex % DayRules::NumStages) + DayRules::NumStages) % DayRules::NumStages;
	const LabyrinthThemes::FTheme* const Maze = Terrain.bLabyrinth ? &LabyrinthThemes::Get(Terrain.LabyrinthLevel) : nullptr;
	if (Maze)
	{
		StageIndex = Maze->bNight ? DayRules::NightStage : 0; // each labyrinth level has its own light
	}
	if (StageIndex == CurrentStage)
	{
		return;
	}
	CurrentStage = StageIndex;
	const DayRules::FSunStage& S = DayRules::Stage(StageIndex);
	bNight = S.bNight;
	UDirectionalLightComponent* Sun = FindComponentByClass<UDirectionalLightComponent>();
	USkyLightComponent* Sky = FindComponentByClass<USkyLightComponent>();
	if (Sun)
	{
		Sun->SetWorldRotation(FRotator(-S.Elevation, SunYawFor(StageIndex), 0.f));
		if (Terrain.bBigCastle)
		{
			// Subtle cold midnight moonlight through lancets & open Cloister while warm torchlight rules every hall!
			Sun->SetWorldRotation(FRotator(-34.f, 145.f, 0.f));
			Sun->SetIntensity(0.10f);
			Sun->SetLightColor(FLinearColor(0.38f, 0.52f, 0.96f));
		}
		else if (Maze)
		{
			// On the open top storey (indoors is on lighting channel 1, which the sun isn't).
			if (!Maze->bNight)
			{
				Sun->SetWorldRotation(Maze->Sun);
			}
			Sun->SetIntensity(Maze->SunIntensity);
			Sun->SetLightColor(Maze->SunColor);
		}
		else if (Terrain.bGrandCastle)
		{
			// Indoors (Floors 1-5): baked torch light on channel 1. Open-air Rooftop (Z >= 33.5 m): golden-hour sunlight on channel 0.
			// Calibrated for locked CastleEV = 0.85 so limestone arches stay richly detailed and M_Sky shows warm golden-hour blue!
			Sun->SetWorldRotation(FRotator(-15.f, 38.f, 0.f));
			Sun->SetIntensity(1.25f);
			Sun->SetLightColor(FLinearColor(1.f, 0.82f, 0.56f));
			Sun->SetCastShadows(false);
			MoversLight = -1.f;
		}
		else if (Terrain.bRuins)
		{
			// Brooding overcast storm lighting with dramatic cool silver sunlight slicing from the cloud break!
			Sun->SetWorldRotation(FRotator(-34.f, 128.f, 0.f));
			Sun->SetIntensity(7.8f);
			Sun->SetLightColor(FLinearColor(0.84f, 0.89f, 0.96f));
		}
		else if (S.bNight)
		{
			// Moonlight: faint and blue (the sky atmosphere follows it, so the sky goes dark too).
			Sun->SetIntensity(MoonIntensity);
			Sun->SetLightColor(FLinearColor(0.55f, 0.65f, 1.f));
		}
		else
		{
			Sun->SetIntensity(9.f * DayRules::SunBrightness(S.Elevation));
			const float Warm = 1.f - FMath::Clamp((S.Elevation - 4.f) / 26.f, 0.f, 1.f);
			Sun->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor::White, FLinearColor(1.f, 0.72f, 0.45f), Warm));
		}
	}
	ApplySkyStage(); // before the sky light captures it
	if (Sky)
	{
		// A low sun barely lights the flat ground, while the unlit grass stays bright: more sky light then, so the ground
		// between the grass blades doesn't go black.
		const float LowSun = 1.f - FMath::Clamp((S.Elevation - 6.f) / 30.f, 0.f, 1.f);
		if (Terrain.bBigCastle)
		{
			// Deep mysterious midnight slate ambience so unlit vaults fall into dark blue-grey shadow between warm amber torch pools!
			Sky->bLowerHemisphereIsBlack = false;
			Sky->LowerHemisphereColor = FLinearColor(0.015f, 0.022f, 0.045f, 1.f);
			Sky->SetLightColor(FLinearColor(0.42f, 0.56f, 0.98f));
			Sky->SetIntensity(0.18f);
			Sky->MarkRenderStateDirty();
			if (!Sky->bRealTimeCapture)
			{
				Sky->RecaptureSky();
			}
		}
		else if (Terrain.bGrandCastle)
		{
			// Capture the golden-hour SkyAtmosphere once at low warm intensity so Floors 1-5 keep rich dim torchlight
			// while the open-air Rooftop battlements enjoy crisp natural sky fill in shadows!
			Sky->bRealTimeCapture = false;
			Sky->SourceType = SLS_CapturedScene;
			Sky->bLowerHemisphereIsBlack = false;
			Sky->LowerHemisphereColor = FLinearColor(0.28f, 0.19f, 0.11f, 1.f);
			Sky->SetLightColor(FLinearColor(1.f, 0.88f, 0.72f));
			Sky->SetIntensity(0.18f);
			Sky->RecaptureSky();
		}
		else
		{
			if (Maze && Maze->Ambient.A > 0.f)
			{
				Sky->bLowerHemisphereIsBlack = false;
				Sky->SetLowerHemisphereColor(Maze->Ambient);
			}
			if (Terrain.bScenery)
			{
				// No black sides: behind the player at the start everything is seen from its shaded side.
				Sky->bLowerHemisphereIsBlack = false;
				Sky->SetLowerHemisphereColor(FLinearColor(0.42f, 0.46f, 0.34f));
			}
			Sky->SetLightColor(Terrain.bScenery ? FLinearColor(1.f, 0.74f, 0.48f) : FLinearColor::White);
			Sky->SetIntensity(Terrain.bScenery ? 2.2f : Maze ? Maze->SkyIntensity : Terrain.bRuins ? 1.25f : S.bNight ? 0.25f : 1.f + 2.5f * LowSun);
			if (!Sky->bRealTimeCapture)
			{
				Sky->RecaptureSky();
			}
		}
	}
	// Night (and Grand Castle's torchlit interior): hold exposure so torchlit shadows stay rich and warm.
	if (PostProcess)
	{
		FPostProcessSettings& PP = PostProcess->Settings;
		const bool bHold = S.bNight || Terrain.bGrandCastle || Terrain.bBigCastle;
		PP.bOverride_AutoExposureMinBrightness = bHold;
		PP.bOverride_AutoExposureMaxBrightness = bHold;
		if (Terrain.bGrandCastle || Terrain.bBigCastle)
		{
			const IConsoleVariable* Extended = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"));
			const bool bEV = !Extended || Extended->GetInt() != 0;
			const float CastleEV = bEV ? 0.85f : FMath::Pow(2.f, 0.85f) * 0.125f;
			PP.AutoExposureMinBrightness = CastleEV;
			PP.AutoExposureMaxBrightness = CastleEV;
		}
		else
		{
			PP.AutoExposureMinBrightness = NightExposure();
			PP.AutoExposureMaxBrightness = NightExposure();
		}
	}

	// The drawn shadows on the ground, grass and water.
	UTexture2D* Shadows = GetShadowTexture(StageIndex);
	auto ApplyTex = [Shadows](UMaterialInterface* Mat)
	{
		if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Mat))
		{
			D->SetTextureParameterValue(TEXT("ShadowTex"), Shadows);
		}
	};
	ApplyTex(MatTerrain);
	ApplyTex(MatWater);
	ApplyTex(MatCastleFloor);
	ApplyTex(MatRuinsFloor);
	for (UGrassRingComponent* G : { GrassRing.Get(), FarGrass.Get() })
	{
		if (G)
		{
			ApplyTex(G->GetMaterialInstance());
		}
	}
	if (GrassField)
	{
		ApplyTex(GrassField->GetMaterialInstance());
	}
	if (UMaterialParameterCollection* MPC = GetLakeParameters(); MPC && GetWorld())
	{
		const FVector O = GetActorLocation();
		const float SHX = Terrain.bRuins ? RuinsLayout::ShadowHalfM : Terrain.bCastle ? CastleLayout::ShadowHalfM : Terrain.HalfX;
		const float SHY = Terrain.bRuins ? RuinsLayout::ShadowHalfM : Terrain.bCastle ? CastleLayout::ShadowHalfM : Terrain.HalfY;
		UKismetMaterialLibrary::SetVectorParameterValue(this, MPC, TEXT("ShadowRect"),
			FLinearColor(O.X + (Terrain.bCastle ? CastleLayout::ShadowCenterX * M : 0.f) - SHX * M, O.Y - SHY * M, 1.f / (2.f * SHX * M), 1.f / (2.f * SHY * M)));
		UKismetMaterialLibrary::SetScalarParameterValue(this, MPC, TEXT("Unlit"), DayRules::UnlitBrightness(S));
		UKismetMaterialLibrary::SetScalarParameterValue(this, MPC, TEXT("Night"), S.bNight ? 1.f : 0.f);
		if (!S.bNight)
		{
			UKismetMaterialLibrary::SetScalarParameterValue(this, MPC, TEXT("TorchPower"), 0.f);
		}
	}

	// The fires: lit at night only.
	for (AActor* Fire : Fires)
	{
		if (IsValid(Fire))
		{
			Fire->Destroy();
		}
	}
	Fires.Reset();
	if (S.bNight && GetWorld() && GetWorld()->IsGameWorld())
	{
		const TArray<FVector2D> Places = Terrain.FirePlaces();
		for (int32 i = 0; i < Places.Num(); ++i)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AFireplace* Fire = GetWorld()->SpawnActor<AFireplace>(AFireplace::StaticClass(), GroundPoint(Places[i]), FRotator::ZeroRotator, P))
			{
				Fire->SetIndex(i);
				Fires.Add(Fire);
			}
		}
	}
	UE_LOG(LogLakeWorld, Log, TEXT("Sun stage %d: %s"), StageIndex, S.Name);
}

float ALakeWorld::NightExposure()
{
	// Auto exposure brightness is in EV100 with the extended luminance range (UE5 default for new projects),
	// otherwise a scene luminance: lock it at a typical sunny-day value.
	const IConsoleVariable* Extended = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"));
	const bool bEV = !Extended || Extended->GetInt() != 0;
	return bEV ? NightExposureEV100 : FMath::Pow(2.f, NightExposureEV100) * 0.125f;
}

void ALakeWorld::Rebuild()
{
	Build();
}

float ALakeWorld::GetWaterZ() const
{
	return GetActorLocation().Z + (Terrain.bCastle ? CastleLayout::ValleyWaterZ * M : 0.f);
}

float ALakeWorld::GetGroundZ(const FVector2D& WorldXY) const
{
	const FVector2D Local = (WorldXY - FVector2D(GetActorLocation())) / M;
	return GetActorLocation().Z + Terrain.Height(Local.X, Local.Y) * M;
}

float ALakeWorld::GetFloorZ(const FVector& World) const
{
	if (Terrain.bBigCastle)
	{
		return GetActorLocation().Z + BigCastleLayout::FloorZAt(ToMetres(World)) * M;
	}
	if (Terrain.bLabyrinth)
	{
		const FVector P = ToMetres(World);
		return GetActorLocation().Z + LabyrinthLayout::GetMaze(Terrain.LabyrinthLevel).FloorBelow(P.X, P.Y, P.Z) * M;
	}
	if (Terrain.bGrandCastle)
	{
		const FVector P = ToMetres(World);
		return GetActorLocation().Z + GrandCastleLayout::FloorHeightAt(P.X, P.Y, P.Z) * M;
	}
	if (Terrain.bCastle)
	{
		const FVector P = ToMetres(World);
		return GetActorLocation().Z + CastleLayout::FloorBelow(P.X, P.Y, P.Z) * M;
	}
	if (Terrain.HasLakeCastle())
	{
		const FVector P = ToMetres(World);
		const FLakeTerrain::FFrame F = Terrain.LakeCastleFrame();
		if (FVector2D::DistSquared(F.Origin, FVector2D(P.X, P.Y)) <= FMath::Square(32.f))
		{
			const float BaseZ = Terrain.LakeCastleBaseZ();
			const float Floor = LakeCastleRules::FloorBelow(F.ToLocal(FVector2D(P.X, P.Y)), P.Z - BaseZ);
			if (Floor >= 0.f)
			{
				return GetActorLocation().Z + (BaseZ + Floor) * M;
			}
		}
	}
	return GetGroundZ(FVector2D(World));
}

FVector2D ALakeWorld::CastleWalkPoint(const FVector& FromFeet, const FVector& ToFeet, float* OutLengthCm) const
{
	const FVector From = ToMetres(FromFeet), Goal = ToMetres(ToFeet);
	const CastleNav::EZone Zone = CastleNav::ZoneAt(Goal);
	const FVector To(CastleNav::ClampToZone(Zone, FVector2D(Goal)), CastleNav::FloorOf(Zone));
	const FVector Next = CastleNav::NextWalkPoint(From, To, bCastleGateBroken, OutLengthCm);
	if (OutLengthCm)
	{
		*OutLengthCm *= M;
	}
	return FVector2D(GetActorLocation()) + FVector2D(Next) * M;
}

bool ALakeWorld::IsOverWater(const FVector2D& WorldXY) const
{
	if (Terrain.bCastle || Terrain.bGrandCastle || Terrain.bLabyrinth)
	{
		return false; // no swimming/crocodile inside castle or labyrinth maps
	}
	return GetGroundZ(WorldXY) < GetWaterZ();
}

bool ALakeWorld::IsOnPier(const FVector2D& WorldXY) const
{
	const FVector2D Local = (WorldXY - FVector2D(GetActorLocation())) / M;
	return Terrain.IsOnPier(Local);
}

bool ALakeWorld::IsOnHouseRoof(const FVector& WorldFeetPos) const
{
	if (bHouseRuined)
	{
		return false;
	}
	const FVector LocalM = (WorldFeetPos - GetActorLocation()) / M;
	return Terrain.IsOnHouseRoof(LocalM);
}

FTransform ALakeWorld::GetPlayerSpawnTransform() const
{
	if (Terrain.bLabyrinth)
	{
		const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(Terrain.LabyrinthLevel);
		const FVector P = Maze.PlayerSpawnMetres();
		const FVector Location = GetActorLocation() + FVector(P.X, P.Y, P.Z + 1.05f) * M;
		return FTransform(FRotator(0.f, Maze.PlayerSpawnYawDeg(), 0.f), Location);
	}
	const FVector2D XY = Terrain.PlayerSpawnXY();
	const FVector Location = GroundPoint(XY, 1.05f);
	return FTransform(FRotator(0.f, Terrain.PlayerSpawnYawDegrees(), 0.f), Location);
}

FVector ALakeWorld::GroundPoint(const FVector2D& MetresXY, float ZOffsetMetres) const
{
	return GetActorLocation() + FVector(MetresXY.X * M, MetresXY.Y * M, (Terrain.Height(MetresXY.X, MetresXY.Y) + ZOffsetMetres) * M);
}

void ALakeWorld::LoadAssets()
{
	// Every map is this same actor, so load ONLY what the map being built shows: whatever is held here stays in the phone's
	// memory while that map is played. A new map gets its own block below (test World.OnlyOwnScenery).
	const bool bPlainField = Terrain.bArena || Terrain.bPlainArena;
	const bool bCastle = Terrain.bCastle;
	const bool bRuins = Terrain.bRuins;
	const bool bLabyrinth = Terrain.bLabyrinth;
	const bool bGrandCastle = Terrain.bGrandCastle;
	const bool bBigCastle = Terrain.bBigCastle;
	const bool bLake = !bPlainField && !bCastle && !bRuins && !bGrandCastle && !bBigCastle && !bLabyrinth;

	auto LoadOptional = [](const FString& Name) -> UStaticMesh*
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/%s.%s"), *Name, *Name);
		return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	auto Mat = [](const TCHAR* Name) -> UMaterialInterface*
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name);
		return LoadAsset<UMaterialInterface>(*Path);
	};
	auto MatOptional = [](const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};

	// ---- every map
	CubeMesh = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	CylinderMesh = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	RockMeshes.Reset();
	if (!bPlainField && !bGrandCastle && !bBigCastle && !bLabyrinth)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/SM_Rock%d.SM_Rock%d"), i, i);
			if (UStaticMesh* Rock = LoadAsset<UStaticMesh>(*Path))
			{
				RockMeshes.Add(Rock);
			}
		}
	}

	NiceLeafy.Reset();
	NicePine.Reset();
	NiceTwisted.Reset();
	DeadTrees.Reset();
	DeadTreeCards.Reset();
	GrassMeshes.Reset();
	if (bLake || bCastle || Terrain.bScenery)
	{
		LoadNatureAssets();
	}
	if (Terrain.bScenery)
	{
		MatCastleStone = MatOptional(TEXT("MI_CastleStone")); // the ruined gate
	}

	if (bLake)
	{
		CanopyRoundMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_CanopyRound.SM_CanopyRound"));
		CanopyTallMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_CanopyTall.SM_CanopyTall"));
		MatLeaves = Mat(TEXT("MI_Leaves"));
		MatHydrangea = Mat(TEXT("MI_Hydrangea"));
		MatBrick = Mat(TEXT("MI_Brick"));
		MatRoof = Mat(TEXT("MI_Roof"));
		MatWood = Mat(TEXT("MI_Wood"));
		MatPierDeck = Mat(TEXT("MI_PierDeck"));
		MatPlaster = Mat(TEXT("MI_Plaster"));
		MatPlastic = Mat(TEXT("MI_Plastic"));
		MatMetal = Mat(TEXT("MI_Metal"));
		MatGlass = Mat(TEXT("MI_Glass"));
		MatWhitePaint = Mat(TEXT("MI_WhitePaint"));
		MatLakeCastleStone = MatOptional(TEXT("M_LakeCastleStone"));
	}

	if (bLake || Terrain.bPlainArena)
	{
		MatConcrete = Mat(TEXT("MI_Concrete"));
	}

	if (bLake || bCastle || bGrandCastle)
	{
		// Made for Castle Defence, also shared by the Lake's castle and the Grand Castle first-floor survival map.
		if (!bGrandCastle)
		{
			CastleRoofConeMesh = LoadOptional(TEXT("SM_CastleRoofCone"));
			MatCastleSlateRoof = MatOptional(TEXT("MI_CastleSlateRoof"));
			MatCastleGlass = MatOptional(TEXT("MI_CastleGlass"));
		}
		CastleColumnMesh = LoadOptional(TEXT("SM_CastleColumn"));
		CastleBrazierMesh = LoadOptional(TEXT("SM_CastleBrazier"));
		CastleFinialMesh = LoadOptional(TEXT("SM_CastleFinial"));
		MatCastleStoneTrim = MatOptional(TEXT("MI_CastleStoneTrim"));
		MatCastleStoneDark = MatOptional(TEXT("MI_CastleStoneDark"));
		MatCastleWood = MatOptional(TEXT("MI_CastleWood"));
		MatCastleGold = MatOptional(TEXT("MI_CastleGoldMetal"));
		MatCastleIron = MatOptional(TEXT("MI_CastleIronMetal"));
		MatCastleBannerRed = MatOptional(TEXT("MI_CastleBannerRed"));
	}

	if (bGrandCastle)
	{
		// Reuses only existing in-game castle textures/meshes (no downloaded images, no nature/mountain/ruins assets).
		CastleArchMesh = LoadOptional(TEXT("SM_CastleArch"));
		CastleBannerMesh = LoadOptional(TEXT("SM_CastleBanner"));
		MatLakeCastleStone = MatOptional(TEXT("M_LakeCastleStone"));
		MatCastleStone = MatOptional(TEXT("MI_CastleStone"));
		MatCastleCobble = MatOptional(TEXT("MI_CastleCobbleStone"));
		MatCastleRailStone = MatOptional(TEXT("MI_CastleRailStone"));
		MatCastleBannerBlue = MatOptional(TEXT("MI_CastleBannerBlue"));
	}

	MountainMeshes.Reset();
	if (bCastle)
	{
		CastleArchMesh = LoadOptional(TEXT("SM_CastleArch"));
		CastleCrenelMesh = LoadOptional(TEXT("SM_CastleCrenel"));
		CastleBannerMesh = LoadOptional(TEXT("SM_CastleBanner"));
		for (int32 i = 0; i < 3; ++i)
		{
			if (UStaticMesh* Peak = LoadOptional(FString::Printf(TEXT("SM_MountainPeak_%d"), i)))
			{
				MountainMeshes.Add(Peak);
			}
		}
		MatCastleFloor = MatOptional(TEXT("M_CastleFloor"));
		if (MatCastleFloor)
		{
			MatCastleFloor = UMaterialInstanceDynamic::Create(MatCastleFloor, this, TEXT("M_CastleFloor_Shadowed"));
		}
		MatCastleStone = MatOptional(TEXT("MI_CastleStone"));
		MatCastleCobble = MatOptional(TEXT("MI_CastleCobbleStone"));
		MatCastleSteps = MatOptional(TEXT("MI_CastleSteps"));
		MatCastleRailStone = MatOptional(TEXT("MI_CastleRailStone"));
		MatCastleTower = MatOptional(TEXT("MI_CastleTower"));
		MatCastleTowerBox = MatOptional(TEXT("MI_CastleTowerBox"));
		MatCastleSlateCone = MatOptional(TEXT("MI_CastleSlateCone"));
		MatCastleBannerBlue = MatOptional(TEXT("MI_CastleBannerBlue"));
		MatMountain = MatOptional(TEXT("M_Mountain"));
		TexCastleGrass = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Lake/Textures/T_CastleGrass.T_CastleGrass"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	if (bLabyrinth)
	{
		MatMetal = MatOptional(TEXT("MI_Metal"));
		LoadLabyrinthAssets(); // the level's own
	}

	// Survival 2 (Ruined Arena) meshes & materials.
	RuinsPillarMeshes.Reset();
	RuinsSlabMeshes.Reset();
	RuinsRubbleMeshes.Reset();
	if (bRuins)
	{
		for (int32 i = 0; i < 2; ++i)
		{
			if (UStaticMesh* P = LoadOptional(FString::Printf(TEXT("SM_RuinsPillar_%d"), i))) { RuinsPillarMeshes.Add(P); }
			if (UStaticMesh* S = LoadOptional(FString::Printf(TEXT("SM_RuinsSlab_%d"), i))) { RuinsSlabMeshes.Add(S); }
			if (UStaticMesh* R = LoadOptional(FString::Printf(TEXT("SM_RuinsRubble_%d"), i))) { RuinsRubbleMeshes.Add(R); }
		}
		RuinsBeamMesh = LoadOptional(TEXT("SM_RuinsBeam"));
		SpriteQuadMesh = LoadOptional(TEXT("SM_Sprite"));
		MatRuinsFloor = MatOptional(TEXT("M_RuinsFloor"));
		if (MatRuinsFloor)
		{
			MatRuinsFloor = UMaterialInstanceDynamic::Create(MatRuinsFloor, this, TEXT("M_RuinsFloor_Shadowed"));
		}
		MatRuinsConcrete = MatOptional(TEXT("MI_RuinsConcrete"));
		MatRuinsConcreteDark = MatOptional(TEXT("MI_RuinsConcreteDark"));
		MatRuinsRubble = MatOptional(TEXT("MI_RuinsRubble"));
		MatStormSky = MatOptional(TEXT("M_StormSky"));
		MatDustWisp = MatOptional(TEXT("M_DustWisp"));
	}

	// Survival -> Big Castle (14,400 m^2 Floor 1): loads only the stone, timber, metal, banner and cistern water materials it uses.
	if (bBigCastle)
	{
		MatLakeCastleStone = MatOptional(TEXT("M_LakeCastleStone"));
		MatCastleStone = MatOptional(TEXT("MI_CastleStone"));
		MatCastleStoneTrim = MatOptional(TEXT("MI_CastleStoneTrim"));
		MatCastleStoneDark = MatOptional(TEXT("MI_CastleStoneDark"));
		MatCastleCobble = MatOptional(TEXT("MI_CastleCobbleStone"));
		MatCastleSteps = MatOptional(TEXT("MI_CastleSteps"));
		MatCastleRailStone = MatOptional(TEXT("MI_CastleRailStone"));
		MatBrick = Mat(TEXT("MI_Brick"));
		MatCastleWood = MatOptional(TEXT("MI_CastleWood"));
		MatCastleIron = MatOptional(TEXT("MI_CastleIronMetal"));
		MatCastleGold = MatOptional(TEXT("MI_CastleGoldMetal"));
		MatCastleBannerRed = MatOptional(TEXT("MI_CastleBannerRed"));
		MatCastleBannerBlue = MatOptional(TEXT("MI_CastleBannerBlue"));
		MatWater = Mat(TEXT("M_Water"));
	}
}

/** The ground, water, trees and grass the Lake and Castle Defence share. */
void ALakeWorld::LoadNatureAssets()
{
	auto LoadOptional = [](const FString& Name) -> UStaticMesh*
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/%s.%s"), *Name, *Name);
		return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	auto Mat = [](const TCHAR* Name) -> UMaterialInterface*
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name);
		return LoadAsset<UMaterialInterface>(*Path);
	};
	auto MatOptional = [](const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};

	TrunkMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_Trunk.SM_Trunk"));
	for (int32 i = 1; i <= 5; ++i)
	{
		if (UStaticMesh* T = LoadOptional(FString::Printf(TEXT("SM_QT_Tree_%d"), i))) { NiceLeafy.Add(T); }
		if (UStaticMesh* T = LoadOptional(FString::Printf(TEXT("SM_QT_Pine_%d"), i))) { NicePine.Add(T); }
		if (UStaticMesh* T = LoadOptional(FString::Printf(TEXT("SM_QT_TwistedTree_%d"), i))) { NiceTwisted.Add(T); }
	}
	for (int32 i = 0; !Terrain.bCastle && !Terrain.bScenery && i < 5; ++i)
	{
		const FString Path = FString::Printf(TEXT("/Game/DeadTree/SM_DeadTree_%d.SM_DeadTree_%d"), i, i);
		if (UStaticMesh* T = LoadAsset<UStaticMesh>(*Path)) { DeadTrees.Add(T); }
		const FString Card = FString::Printf(TEXT("/Game/DeadTree/SM_DeadTreeCard_%d.SM_DeadTreeCard_%d"), i, i);
		if (UStaticMesh* T = LoadAsset<UStaticMesh>(*Card)) { DeadTreeCards.Add(T); }
	}
	GrassCardMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_GrassCard.SM_GrassCard"));
	for (const TCHAR* Kind : { TEXT("SM_GrassTuft"), TEXT("SM_GrassTuftFar") })
	{
		for (int32 i = 0; i < 3; ++i)
		{
			const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/%s_%d.%s_%d"), Kind, i, Kind, i);
			if (UStaticMesh* Tuft = LoadAsset<UStaticMesh>(*Path))
			{
				GrassMeshes.Add(Tuft);
			}
		}
	}

	// Own instances: the drawn shadows (ShadowTex) are set on them for each sun stage. Named after the material, so
	// the shot effects still tell the ground and the water by name.
	MatTerrain = Mat(TEXT("M_Terrain"));
	MatWater = Mat(TEXT("M_Water"));
	if (MatTerrain)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(MatTerrain, this, TEXT("M_Terrain_Shadowed"));
		if (!Terrain.bCastle && !Terrain.bScenery)
		{
			// The Lake: the photo grass alone under every grass tuft (IsGrassSpot).
			MID->SetScalarParameterValue(TEXT("GrassMaxGravel"), FLakeTerrain::GrassMaxGravel);
			MID->SetScalarParameterValue(TEXT("GrassMaxDirt"), FLakeTerrain::GrassMaxDirt);
			MID->SetScalarParameterValue(TEXT("PathAlphaMetres"), FLakeTerrain::PathAlphaMetres);
			MID->SetScalarParameterValue(TEXT("PathHalf"), FLakeTerrain::PathHalfMetres);
			const TStaticArray<FLakeTerrain::FPathStrip, 2> Strips = Terrain.PathStrips();
			for (int32 i = 0; i < Strips.Num(); ++i)
			{
				const FLakeTerrain::FPathStrip& S = Strips[i];
				const FVector2D O = S.Origin + FVector2D(GetActorLocation()) / M;
				MID->SetVectorParameterValue(*FString::Printf(TEXT("Strip%dLine"), i), FLinearColor(O.X, O.Y, S.Along.X, S.Along.Y));
				MID->SetVectorParameterValue(*FString::Printf(TEXT("Strip%dSize"), i), FLinearColor(S.Half, S.From, S.To, 0.f));
			}
		}
		MatTerrain = MID;
	}
	if (MatWater)
	{
		MatWater = UMaterialInstanceDynamic::Create(MatWater, this, TEXT("M_Water_Shadowed"));
	}
	MatNiceBark = MatOptional(TEXT("MI_QT_Bark"));
	MatNiceBarkTwisted = MatOptional(TEXT("MI_QT_BarkTwisted"));
	MatNiceLeaves = MatOptional(TEXT("MI_QT_Leaves"));
	MatNicePine = MatOptional(TEXT("MI_QT_Pine"));
	MatNiceBlossom = MatOptional(TEXT("MI_QT_Blossom"));
	MatBark = Mat(TEXT("MI_Bark"));
	MatGrass = Mat(TEXT("M_Grass"));
	MatGrassFar = Mat(TEXT("M_GrassFar"));
	MatRock = Mat(TEXT("MI_Rock"));
}

void ALakeWorld::ClearGenerated()
{
	ClearHouse();
	GrandCastleNav = FGrandCastleNav();
	BigCastleNav = FBigCastleNav();
	LabyrinthNav = FLabyrinthNav();
	BakedLight = FBakedLight();
	BakedLightTexture = nullptr;
	TorchFlames = nullptr;
	MoversLight = -1.f;
	for (UActorComponent* Comp : Generated)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	Generated.Reset();
	Batches.Reset();
	CastleBoundary = nullptr;
	Boundary = nullptr;
	FellableTrees.Reset();
	TreesByFoot.Reset();
	BigStones.Reset();
	CastleGateParts.Reset();
	CastleGateWreck.Reset();
	LabyrinthGateMovers.Reset();
	LabyrinthGateBlocks.Reset();
	LabyrinthKeyMovers.Reset();
	LabyrinthLamps.Reset();
	LabyrinthLampsCell = INDEX_NONE;
	bCastleGateBroken = false;
	FountainJets = nullptr;
	BigCastleTorches = nullptr;
	HouseShadowCasterIndex = INDEX_NONE;
}

void ALakeWorld::Build()
{
	const double Start = FPlatformTime::Seconds();
	ClearGenerated();
	ShadowCasters.Reset();
	YardShadowCasters.Reset();
	ShadeMaterials.Reset();
	ShadowTextures.Reset();
	LoadAssets();
	if (Terrain.bBigCastle)
	{
		BuildBigCastle();
		BuildSky();
		bBuilt = true;
		if (CurrentStage != INDEX_NONE)
		{
			const int32 Stage = CurrentStage;
			CurrentStage = INDEX_NONE;
			SetSunStage(Stage);
		}
		UE_LOG(LogLakeWorld, Log, TEXT("Big Castle complete (Floor 1 + Floor 2, 28800 m^2) built in %.2fs: %d components"),
			FPlatformTime::Seconds() - Start, Generated.Num());
		return;
	}
	if (Terrain.bLabyrinth)
	{
		BuildLabyrinth();
		BuildSky();
		bBuilt = true;
		if (CurrentStage != INDEX_NONE)
		{
			const int32 Stage = CurrentStage;
			CurrentStage = INDEX_NONE;
			SetSunStage(Stage);
		}
		int32 Instances = 0;
		for (UActorComponent* Comp : Generated)
		{
			if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Comp))
			{
				Instances += ISM->GetInstanceCount();
			}
		}
		UE_LOG(LogLakeWorld, Log, TEXT("Labyrinth level %d built in %.2fs: %d components, %d instances"),
			Terrain.LabyrinthLevel, FPlatformTime::Seconds() - Start, Generated.Num(), Instances);
		return;
	}
	if (Terrain.bGrandCastle)
	{
		BuildGrandCastle();
		BuildSky();
		bBuilt = true;
		if (CurrentStage != INDEX_NONE)
		{
			const int32 Stage = CurrentStage;
			CurrentStage = INDEX_NONE;
			SetSunStage(Stage);
		}
		int32 Instances = 0;
		for (UActorComponent* Comp : Generated)
		{
			if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Comp))
			{
				Instances += ISM->GetInstanceCount();
			}
		}
		UE_LOG(LogLakeWorld, Log, TEXT("Grand Castle (Floors 1-5 full + Open-Air Rooftop, 98304 m2, 180 halls) built in %.2fs: %d components, %d instances"),
			FPlatformTime::Seconds() - Start, Generated.Num(), Instances);
		return;
	}
	if (Terrain.bRuins)
	{
		BuildRuins();
		bBuilt = true;
		if (CurrentStage != INDEX_NONE)
		{
			const int32 Stage = CurrentStage;
			CurrentStage = INDEX_NONE;
			SetSunStage(Stage);
		}
		int32 Instances = 0;
		for (UActorComponent* Comp : Generated)
		{
			if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Comp))
			{
				Instances += ISM->GetInstanceCount();
			}
		}
		UE_LOG(LogLakeWorld, Log, TEXT("Survival 2 ruined arena built in %.2fs: %d components, %d instances"),
			FPlatformTime::Seconds() - Start, Generated.Num(), Instances);
		return;
	}
	if (Terrain.bCastle)
	{
		BuildCastle();
		BuildSky();
		bBuilt = true;
		if (CurrentStage != INDEX_NONE)
		{
			const int32 Stage = CurrentStage;
			CurrentStage = INDEX_NONE;
			SetSunStage(Stage);
		}
		int32 Instances = 0;
		for (UActorComponent* Comp : Generated)
		{
			if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Comp))
			{
				Instances += ISM->GetInstanceCount();
			}
		}
		UE_LOG(LogLakeWorld, Log, TEXT("Castle world built in %.2fs: %d components, %d instances"),
			FPlatformTime::Seconds() - Start, Generated.Num(), Instances);
		return;
	}
	if (Terrain.bPlainArena)
	{
		BuildPlainArena();
		if (Terrain.bScenery)
		{
			BuildTutorialScenery();
			BuildGrassRing();
		}
		BuildSky();
		if (Terrain.bEdgeFog)
		{
			BuildEdgeFog();
		}
		bBuilt = true;
		if (CurrentStage != INDEX_NONE)
		{
			const int32 Stage = CurrentStage;
			CurrentStage = INDEX_NONE;
			SetSunStage(Stage);
		}
		UE_LOG(LogLakeWorld, Log, TEXT("Plain test square built in %.2fs"), FPlatformTime::Seconds() - Start);
		return;
	}
	if (Terrain.bArena)
	{
		// Survival: no grass at all, the field is a plain grey floor (BuildTerrain picks the material).
		BuildTerrain();
		BuildArena();
		bBuilt = true;
		if (CurrentStage != INDEX_NONE)
		{
			const int32 Stage = CurrentStage;
			CurrentStage = INDEX_NONE;
			SetSunStage(Stage);
		}
		UE_LOG(LogLakeWorld, Log, TEXT("Survival field built in %.2fs"), FPlatformTime::Seconds() - Start);
		return;
	}
	BuildTerrain();
	BuildWater();
	BuildVegetation();
	BuildForest();
	BuildGrassRing();
	BuildShoreStones();
	BuildYard();
	BuildHouse();
	BuildLakeCastle();
	BuildChickenHut();
	BuildPier();
	BuildBoundary();
	BuildSky();
	bBuilt = true;
	if (CurrentStage != INDEX_NONE)
	{
		const int32 Stage = CurrentStage;
		CurrentStage = INDEX_NONE;
		SetSunStage(Stage);
	}

	int32 Instances = 0;
	for (UActorComponent* Comp : Generated)
	{
		if (const UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Comp))
		{
			Instances += ISM->GetInstanceCount();
		}
	}
	UE_LOG(LogLakeWorld, Log, TEXT("Lake world built in %.2fs: %d components, %d instances"),
		FPlatformTime::Seconds() - Start, Generated.Num(), Instances);
}

// ------------------------------------------------------------------ terrain & water

UMaterialInterface* ALakeWorld::ArenaFloorMaterial()
{
	// Plain lit grey, like an empty editor floor: the engine's basic shape material (cooked with the basic shapes).
	if (!ArenaFloorMat)
	{
		if (UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Basic, this);
			D->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.32f, 0.32f, 0.32f));
			ArenaFloorMat = D;
		}
	}
	return ArenaFloorMat ? ArenaFloorMat.Get() : MatTerrain.Get();
}

void ALakeWorld::BuildTerrain()
{
	const float Sp = Terrain.bScenery ? 5.f : FMath::Max(GridSpacing, 1.f); // (the tutorial's ground is flat)
	const int32 NX = FMath::CeilToInt(2.f * Terrain.HalfX / Sp);
	const int32 NY = FMath::CeilToInt(2.f * Terrain.HalfY / Sp);
	const int32 VX = NX + 1;
	auto X = [&](int32 I) { return -Terrain.HalfX + I * Sp; };
	auto Y = [&](int32 J) { return -Terrain.HalfY + J * Sp; };

	TArray<float> Heights;
	TArray<FColor> Colors;
	const bool bLake = !Terrain.bArena && !Terrain.bCastle && !Terrain.bRuins && !Terrain.bGrandCastle && !Terrain.bBigCastle && !Terrain.bLabyrinth;
	TArray<bool> Deep; // out in the lake past the shore band: no lake bed there (an invisible floor instead)
	Deep.SetNumUninitialized(VX * (NY + 1));
	Heights.SetNumUninitialized(VX * (NY + 1));
	Colors.SetNumUninitialized(VX * (NY + 1));
	for (int32 J = 0; J <= NY; ++J)
	{
		for (int32 I = 0; I <= NX; ++I)
		{
			Heights[J * VX + I] = Terrain.Height(X(I), Y(J));
			Deep[J * VX + I] = Terrain.ShoreDistance(X(I), Y(J)) < -(FLakeTerrain::ShoreBandMetres + Sp);
			const FLinearColor W = Terrain.SurfaceWeights(X(I), Y(J));
			Colors[J * VX + I] = FColor(uint8(W.R * 255.f), uint8(W.G * 255.f), uint8(W.B * 255.f), bLake ? uint8(FMath::RoundToInt(255.f * Terrain.PathAlpha(X(I), Y(J)))) : uint8(255));
		}
	}
	auto H = [&](int32 I, int32 J) { return Heights[FMath::Clamp(J, 0, NY) * VX + FMath::Clamp(I, 0, NX)]; };

	// One component per chunk: small collision meshes (one huge trimesh lost collision in Chaos) and the renderer
	// can cull whole chunks behind the player.
	constexpr int32 Chunk = 32;
	for (int32 CJ = 0; CJ < NY; CJ += Chunk)
	{
		for (int32 CI = 0; CI < NX; CI += Chunk)
		{
			const int32 I1 = FMath::Min(CI + Chunk, NX);
			const int32 J1 = FMath::Min(CJ + Chunk, NY);
			const int32 W = I1 - CI + 1;
			// Chunks entirely deep in the fog are never seen: don't build them (enemies start up to SpawnRules::AcrossStart past the boundary).
			bool bVisible = Terrain.bScenery;
			for (int32 J = CJ; J <= J1 && !bVisible; J += 2)
			{
				for (int32 I = CI; I <= I1 && !bVisible; I += 2)
				{
					bVisible = Terrain.DistanceInsideBoundary(X(I), Y(J)) > -(FLakeTerrain::FogDepth + 16.f);
				}
			}
			if (!bVisible)
			{
				continue;
			}
			TArray<FVector> Verts;
			TArray<FVector> Normals;
			TArray<FVector2D> UVs;
			TArray<FColor> VColors;
			TArray<int32> Tris;
			for (int32 J = CJ; J <= J1; ++J)
			{
				for (int32 I = CI; I <= I1; ++I)
				{
					Verts.Add(FVector(X(I) * M, Y(J) * M, H(I, J) * M));
					const FVector N(-(H(I + 1, J) - H(I - 1, J)) / (2.f * Sp), -(H(I, J + 1) - H(I, J - 1)) / (2.f * Sp), 1.f);
					Normals.Add(N.GetSafeNormal());
					UVs.Add(FVector2D(X(I) / 3.f, Y(J) / 3.f));
					VColors.Add(Colors[J * VX + I]);
				}
			}
			for (int32 J = 0; J < J1 - CJ; ++J)
			{
				for (int32 I = 0; I < I1 - CI; ++I)
				{
					const int32 GI = CI + I, GJ = CJ + J;
					if (Deep[GJ * VX + GI] && Deep[GJ * VX + GI + 1] && Deep[(GJ + 1) * VX + GI] && Deep[(GJ + 1) * VX + GI + 1])
					{
						continue;
					}
					const int32 A = J * W + I, B = A + 1, C = A + W, D = C + 1;
					// Winding verified by screenshot: this order faces up (+Z) in Unreal.
					Tris.Append({ A, C, B, B, C, D });
				}
			}
			if (Tris.Num() == 0)
			{
				continue; // all deep lake
			}
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			Mesh->SetupAttachment(Root);
			Mesh->bUseAsyncCooking = false;
			Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Mesh->SetMobility(EComponentMobility::Static);
			Mesh->CreateMeshSection(0, Verts, Tris, Normals, UVs, VColors, TArray<FProcMeshTangent>(), true);
			Mesh->SetMaterial(0, Terrain.bArena && !Terrain.bScenery ? ArenaFloorMaterial() : MatTerrain.Get());
			Mesh->RegisterComponent();
			Generated.Add(Mesh);
		}
	}
}

void ALakeWorld::BuildWater()
{
	// The lake surface (water level = 0), built along rays from the lake centre (FLakeTerrain::PointAt never folds):
	//  - a detailed band from just inland of the shoreline out to ShoreBandMetres + 1 m, with the depth below each
	//    vertex in its vertex colour (R: 0 at the water's edge .. 1 at the floor) for M_Water's sandy shallows ->
	//    deep colour and the foam line,
	//  - inside that, one flat fan of "deep" water with nothing under it (no lake bed is built there; an invisible
	//    floor at the lake-floor depth keeps wading giants and anything else from falling for ever).
	constexpr int32 Rays = 480;
	const float Rings[] = { 1.5f, 0.8f, 0.3f, -0.2f, -0.7f, -1.2f, -1.8f, -2.5f, -3.3f, -4.2f, -5.f, -(FLakeTerrain::ShoreBandMetres + 1.f) };
	constexpr int32 NumRings = UE_ARRAY_COUNT(Rings);
	TArray<FVector> Verts;
	TArray<FVector> Normals;
	TArray<FColor> Colors;
	TArray<int32> Tris;
	auto DepthColor = [](float Height)
	{
		const float D = FMath::Clamp(-Height / FLakeTerrain::LakeFloorDepth, 0.f, 1.f);
		return FColor(uint8(FMath::RoundToInt(D * 255.f)), 0, 0, 255);
	};
	for (int32 R = 0; R < Rays; ++R)
	{
		const float Theta = -UE_PI + UE_TWO_PI * R / Rays;
		for (int32 K = 0; K < NumRings; ++K)
		{
			const FVector2D P = Terrain.PointAt(Theta, Rings[K]);
			Verts.Add(FVector(P.X, P.Y, 0.f) * M);
			Normals.Add(FVector::UpVector);
			Colors.Add(DepthColor(Terrain.Height(P.X, P.Y)));
		}
	}
	const int32 Centre = Verts.Num();
	Verts.Add(FVector::ZeroVector);
	Normals.Add(FVector::UpVector);
	Colors.Add(FColor(255, 0, 0, 255));
	for (int32 R = 0; R < Rays; ++R)
	{
		const int32 Next = (R + 1) % Rays;
		for (int32 K = 0; K + 1 < NumRings; ++K)
		{
			// Ring K is further out (inland) than K + 1; same up-facing winding as the terrain (A, C, B / B, C, D
			// with A..D laid out like a grid whose rows run inwards).
			const int32 A = R * NumRings + K, B = Next * NumRings + K, C = R * NumRings + K + 1, D = Next * NumRings + K + 1;
			Tris.Append({ A, C, B, B, C, D }); // faces up (checked in the offscreen shots)
		}
		Tris.Append({ R * NumRings + NumRings - 1, Centre, Next * NumRings + NumRings - 1 });
	}
	UProceduralMeshComponent* Water = NewObject<UProceduralMeshComponent>(this, TEXT("Water"), RF_Transient);
	Water->SetupAttachment(Root);
	Water->bUseAsyncCooking = false;
	TArray<FProcMeshTangent> Tangents;
	Tangents.Init(FProcMeshTangent(1.f, 0.f, 0.f), Verts.Num()); // wave normal maps need a tangent basis
	Water->CreateMeshSection(0, Verts, Tris, Normals, TArray<FVector2D>(), Colors, Tangents, false);
	Water->SetMaterial(0, MatWater);
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Water->SetCastShadow(false);
	Water->SetMobility(EComponentMobility::Static);
	Water->RegisterComponent();
	Generated.Add(Water);
	UE_LOG(LogLakeWorld, Log, TEXT("Water: %d vertices, %d triangles"), Verts.Num(), Tris.Num() / 3);

	// The invisible lake floor (flat, at the floor depth) under the deep water.
	UBoxComponent* Floor = NewObject<UBoxComponent>(this, TEXT("LakeFloor"), RF_Transient);
	Floor->SetupAttachment(Root);
	const FVector Extent(Terrain.LakeRadiusX * 1.4f * M, Terrain.LakeRadiusY * 1.4f * M, 50.f);
	Floor->SetBoxExtent(Extent, false);
	Floor->SetRelativeLocation(FVector(0.f, 0.f, -FLakeTerrain::LakeFloorDepth * M - Extent.Z));
	Floor->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Floor->SetHiddenInGame(true);
	Floor->SetMobility(EComponentMobility::Static);
	Floor->RegisterComponent();
	Generated.Add(Floor);
}

// ------------------------------------------------------------------ helpers

UHierarchicalInstancedStaticMeshComponent* ALakeWorld::MakeFoliage(UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollide, bool bShadows, float CullStartMetres)
{
	UHierarchicalInstancedStaticMeshComponent* Comp = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Comp->SetupAttachment(Root);
	Comp->SetStaticMesh(Mesh);
	if (Material)
	{
		Comp->SetMaterial(0, Material);
	}
	Comp->SetMobility(EComponentMobility::Static);
	Comp->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	Comp->SetCastShadow(bShadows);
	if (CullStartMetres > 0.f)
	{
		Comp->SetCullDistances(int32(CullStartMetres * M), int32(CullStartMetres * 1.25f * M));
	}
	Comp->RegisterComponent();
	Generated.Add(Comp);
	return Comp;
}

UInstancedStaticMeshComponent* ALakeWorld::GetBatch(UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollide)
{
	const FString Key = FString::Printf(TEXT("%s|%s|%d"), *GetNameSafe(Mesh), *GetNameSafe(Material), bCollide ? 1 : 0);
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = Batches.Find(Key))
	{
		return *Found;
	}
	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Comp->SetupAttachment(Root);
	Comp->SetStaticMesh(Mesh);
	if (Material)
	{
		Comp->SetMaterial(0, Material);
	}
	Comp->SetMobility(EComponentMobility::Static);
	if (Material && Material->GetName().EndsWith(ShadeSuffix))
	{
		Comp->SetLightingChannels(false, true, false); // indoors: the sun shines on channel 0 only (Shade)
	}
	if (bCollide)
	{
		Comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
	else
	{
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Comp->RegisterComponent();
	Generated.Add(Comp);
	Batches.Add(Key, Comp);
	return Comp;
}

void ALakeWorld::AddMeshInstance(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& WorldTransform, bool bCollide)
{
	if (!Mesh)
	{
		return;
	}
	GetBatch(Mesh, Material, bCollide)->AddInstance(WorldTransform, true);
}

void ALakeWorld::AddBox(UMaterialInterface* Material, const FVector& Center, const FVector& Size, const FQuat& Rotation)
{
	if (!CubeMesh)
	{
		return;
	}
	// Engine cube: 100 cm, pivot at its centre.
	GetBatch(CubeMesh, Material)->AddInstance(FTransform(Rotation, Center, Size / 100.f), true);
}

void ALakeWorld::AddCylinder(UMaterialInterface* Material, const FVector& A, const FVector& B, float Radius)
{
	if (!CylinderMesh)
	{
		return;
	}
	// Engine cylinder: 100 cm tall along Z, 100 cm diameter, pivot at its centre.
	const FVector Axis = B - A;
	const float Length = Axis.Size();
	const FQuat Rot = FQuat::FindBetweenNormals(FVector::UpVector, Axis / FMath::Max(Length, 1.f));
	GetBatch(CylinderMesh, Material)->AddInstance(FTransform(Rot, (A + B) * 0.5f, FVector(Radius * 2.f / 100.f, Radius * 2.f / 100.f, Length / 100.f)), true);
}

// ------------------------------------------------------------------ vegetation

void ALakeWorld::PlaceTrees(const TMap<UStaticMesh*, TArray<FTransform>>& NiceT, const TMap<const UStaticMesh*, TArray<FLinearColor>>& NiceColour,
	const TArray<FTransform>& TrunkCollideT, const UStaticMesh* OldTree)
{
	// Each downloaded tree is its real 3D model near the camera (and where the sniper points), a simple 3D one of ~100 triangles
	// elsewhere (user's wish: no tree outside the fog turns into a flat picture; tools/art/tree_far.py). Without these models, or
	// with -flattrees to compare, it is a picture as before.
	auto MakeFarLayer = [&](int32 Picture) -> UInstancedStaticMeshComponent*
	{
		const FString Path = FTreeImpostorRules::FarMesh(Picture);
		if (Path.IsEmpty())
		{
			return nullptr;
		}
		UMaterialInterface* CardMat = nullptr; // (the simple model brings its two materials)
		UStaticMesh* Mesh = FParse::Param(FCommandLine::Get(), TEXT("flattrees")) ? nullptr : LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh)
		{
			Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Lake/Meshes/SM_TreeCard_%d.SM_TreeCard_%d"), Picture, Picture), nullptr, LOAD_NoWarn | LOAD_Quiet);
			CardMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_TreeView.M_TreeView"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Mesh || !CardMat)
			{
				return nullptr;
			}
		}
		UInstancedStaticMeshComponent* Layer = MakeFoliage(Mesh, CardMat, false, false, 0.f);
		Layer->SetNumCustomDataFloats(FTreeColours::NumFloats);
		return Layer;
	};
	TArray<UInstancedStaticMeshComponent*> ModelLayers, PictureLayers;
	TArray<UTreeImpostorComponent::FTree> Trees;
	{
		for (const TPair<UStaticMesh*, TArray<FTransform>>& Pair : NiceT)
		{
			const bool bPine = NicePine.Contains(Pair.Key);
			const bool bTwisted = NiceTwisted.Contains(Pair.Key);
			UHierarchicalInstancedStaticMeshComponent* Layer = MakeFoliage(Pair.Key, bTwisted && MatNiceBarkTwisted ? MatNiceBarkTwisted.Get() : MatNiceBark.Get(), false, true, 0.f);
			UMaterialInterface* Leaves = bPine ? MatNicePine.Get() : (bTwisted ? MatNiceBlossom.Get() : MatNiceLeaves.Get());
			Layer->SetMaterial(1, Leaves ? Leaves : MatNiceLeaves.Get());
			Layer->SetNumCustomDataFloats(FTreeColours::NumFloats);
			if (Pair.Key == OldTree)
			{
				Layer->SetMaterial(0, OldTree->GetMaterial(0));
				Layer->SetMaterial(1, OldTree->GetMaterial(1));
			}
			const int32 Model = ModelLayers.Add(Layer);
			// (none: always 3D)
			UInstancedStaticMeshComponent* Far = MakeFarLayer(FTreeImpostorRules::PictureFor(Pair.Key->GetName()));
			const int32 Picture = Far ? PictureLayers.Add(Far) : INDEX_NONE;
			const TArray<FLinearColor>* Leafage = NiceColour.Find(Pair.Key); // (none: the old tree, green)
			for (int32 i = 0; i < Pair.Value.Num(); ++i)
			{
				const FTransform& T = Pair.Value[i];
				const FLinearColor Colour = Leafage ? (*Leafage)[i] : FLinearColor(0.f, 0.f, 0.f);
				const bool bHasPicture = PictureLayers.IsValidIndex(Picture) && PictureLayers[Picture];
				FFellableTree& Known = TreesByFoot.Add(FootKey(T.GetLocation()));
				Known.Mesh = Pair.Key;
				Known.MeshT = T;
				Known.Bark = Layer->GetMaterial(0);
				Known.Leaves = Layer->GetMaterial(1);
				Known.LeafColour = Colour;
				if (!bHasPicture)
				{
					Known.Layer = Layer;
					Known.LayerInstance = Layer->AddInstance(T, true); // no picture of this one: always 3D
					Layer->SetCustomData(Known.LayerInstance, MakeArrayView(&Colour.R, FTreeColours::NumFloats), true);
					continue;
				}
				Known.Swap = Trees.Num();
				UTreeImpostorComponent::FTree Tree;
				Tree.Model = Model;
				Tree.Picture = Picture;
				Tree.Transform = T;
				Tree.Leaves = Colour;
				Tree.CardTransform = T; // the simple model (or picture) has the model's true size and foot
				Trees.Add(Tree);
			}
		}
	}
	if (Trees.Num() > 0)
	{
		UTreeImpostorComponent* Swap = NewObject<UTreeImpostorComponent>(this, NAME_None, RF_Transient);
		Swap->RegisterComponent();
		Generated.Add(Swap);
		Swap->Init(ModelLayers, PictureLayers, MoveTemp(Trees));
		float NearMetres = FGameSettings::TreeNearMetres(FGameSettings::Get().Trees, !Terrain.bCastle && !Terrain.bScenery);
		FParse::Value(FCommandLine::Get(), TEXT("-treenear="), NearMetres); // offscreen checks: all pictures (5) or all models (300)
		Swap->SetNearMetres(NearMetres);
		Swap->Update(GetPlayerSpawnTransform().GetLocation() + FVector(0, 0, 170.f), false, FVector::ForwardVector);
		TreeSwap = Swap;
	}
	if (TrunkCollideT.Num() > 0)
	{
		UHierarchicalInstancedStaticMeshComponent* Collide = MakeFoliage(TrunkMesh, MatBark, true, false, 0.f);
		Collide->SetVisibility(false);
		Collide->SetHiddenInGame(true);
		Collide->AddInstances(TrunkCollideT, false, true, false);
		RegisterTrunks(Collide, TrunkCollideT);
	}
}

void ALakeWorld::AddTreeShadow(const UStaticMesh& Mesh, const FTransform& T, bool bPine, bool bOldTree)
{
	const FBox Box = Mesh.GetBoundingBox();
	const FVector At = T.GetLocation() - GetActorLocation();
	const FVector2D P = FVector2D(At) / M;
	const float S = T.GetScale3D().Z;
	const float Top = Box.Max.Z * S / M + At.Z / M - Terrain.Height(P.X, P.Y);
	const float Radius = FMath::Max(Box.GetSize().X, Box.GetSize().Y) * 0.5f * S / M * (bPine ? 0.7f : 0.8f);
	const float Centre = FMath::Max(Top - Radius, Radius * 0.9f);
	ShadowCasters.Add(FShadowCaster::MakeBlob(P, Radius, Centre - Radius, Centre + Radius * (bPine ? 1.2f : 1.f), bPine ? 0.5f : 0.45f));
	ShadowCasters.Add(FShadowCaster::MakeTrunk(P, bOldTree ? 0.75f : 0.22f * S, Centre, 0.5f));
}

void ALakeWorld::BuildVegetation()
{
	TreeSwap = nullptr;
	if (!TrunkMesh || !CanopyRoundMesh || !CanopyTallMesh)
	{
		return;
	}
	UHierarchicalInstancedStaticMeshComponent* Trunks = MakeFoliage(TrunkMesh, MatBark, true, true, 0.f);
	UHierarchicalInstancedStaticMeshComponent* Round = MakeFoliage(CanopyRoundMesh, MatLeaves, false, true, 0.f);
	UHierarchicalInstancedStaticMeshComponent* Tall = MakeFoliage(CanopyTallMesh, MatLeaves, false, true, 0.f);
	TArray<UHierarchicalInstancedStaticMeshComponent*> Rocks;
	for (UStaticMesh* Rock : RockMeshes)
	{
		Rocks.Add(MakeFoliage(Rock, MatRock, true, true, 160.f));
	}

	// Close-up only: extra leaf clumps and branches that make each tree richer within NearDetailMetres.
	const float NearCull = NearDetailMetres * 0.8f; // MakeFoliage fades out between 0.8x and 1.0x of this
	UHierarchicalInstancedStaticMeshComponent* NearClumps = MakeFoliage(CanopyRoundMesh, MatLeaves, false, false, NearCull);
	UHierarchicalInstancedStaticMeshComponent* NearBranches = CylinderMesh ? MakeFoliage(CylinderMesh, MatBark, false, false, NearCull) : nullptr;
	TArray<FTransform> TrunkT, RoundT, TallT, ClumpT, BranchT;
	TArray<TArray<FTransform>> RockT;
	RockT.SetNum(Rocks.Num());
	int32 BushRocks = 0;

	FRandomStream Rng(Seed);
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();

	// Downloaded trees (each tree one mesh: bark + leaves, LODs further away), one instanced component per model.
	// Kinds: 0 leafy meadow tree, 1 pink blossom (twisted tree), 2 pine (NumSpruces on the Lake).
	const bool bNice = NiceLeafy.Num() > 0 && NicePine.Num() > 0 && NiceTwisted.Num() > 0 && MatNiceBark && MatNiceLeaves;
	TMap<UStaticMesh*, TArray<FTransform>> NiceT, FogT, FogPictureT; // (FogT: the bare trees in the fog, FogPictureT: those behind them, only pictures)
	TArray<FTransform> TrunkCollideT; // invisible trunks so the player and creatures bump into the trees
	int32 NiceCount = 0;
	// Leaf colours (user's wish: six, the same chance for each; pines always green), from packs of their own so the trees themselves stay where they are.
	FTreeColours::FBag Colours(Seed + 61);
	TMap<const UStaticMesh*, TArray<FLinearColor>> NiceColour; // as NiceT
	int32 RoundTrees = 0;
	auto AddNiceTree = [&](const FVector2D& P, int32 Kind)
	{
		if (Kind == 0 && RoundTrees++ % 3 != 2)
		{
			Kind = 1; // two of every three round leafy trees are twisted ones instead (user's wish)
		}
		const TArray<TObjectPtr<UStaticMesh>>& Pool = Kind == 0 ? NiceLeafy : (Kind == 1 ? NiceTwisted : NicePine);
		UStaticMesh* Mesh = Pool[Rng.RandRange(0, Pool.Num() - 1)];
		// Models are ~7-9 m (leafy, pine) and ~16-19 m (twisted) tall.
		const float Scale = Kind == 0 ? Rng.FRandRange(1.0f, 1.45f) : (Kind == 1 ? Rng.FRandRange(0.5f, 0.65f) : Rng.FRandRange(1.3f, 1.8f));
		const FQuat Yaw = YawQuat(Rng.FRandRange(0.f, 360.f));
		const FVector Base = GroundPoint(P, -0.1f);
		NiceT.FindOrAdd(Mesh).Add(FTransform(Yaw, Base, FVector(Scale)));
		const FTreeColours::EKind Leaves = Kind == 0 ? FTreeColours::EKind::Leafy : (Kind == 1 ? FTreeColours::EKind::Twisted : FTreeColours::EKind::Pine);
		NiceColour.FindOrAdd(Mesh).Add(FTreeColours::InstanceData(Colours.DrawFor(Leaves), Leaves));
		// SM_Trunk (radius 1, tapering; its collision tapers too) widened per kind to the model's trunk where a
		// player bumps into it (Quaternius: twisted trunks are ~2x as thick per unit of scale; one 0.35 for all
		// left the pink twisted trees' colliders ~0.3 m inside the bark, Lake.TreesBlock).
		const float Half = (Kind == 0 ? 0.4f : (Kind == 1 ? 0.95f : 0.3f)) * Scale;
		TrunkCollideT.Add(FTransform(Yaw, Base, FVector(Half, Half, 3.f)));
		++NiceCount;
	};

	// Broadleaf tree: short visible trunk, big canopy; forest trees get extra lower foliage so the forest reads as
	// a solid leafy wall (like the far shore in the video) instead of canopies on poles.
	auto AddTree = [&](const FVector2D& P, float Height, float CanopyRadius, bool bLowFoliage = false)
	{
		const float TrunkHeight = FMath::Max(Height - CanopyRadius * 1.8f, 1.8f);
		const float TrunkRadius = FMath::Clamp(Height * 0.022f, 0.16f, 0.45f) * Rng.FRandRange(0.85f, 1.15f);
		const FQuat Yaw = YawQuat(Rng.FRandRange(0.f, 360.f));
		const FVector Base = GroundPoint(P, -0.15f);
		TrunkT.Add(FTransform(Yaw, Base, FVector(TrunkRadius, TrunkRadius, TrunkHeight)));
		const FVector Top = Base + FVector(0, 0, (TrunkHeight + CanopyRadius * 0.45f) * M);
		if (Rng.FRand() < 0.3f)
		{
			TallT.Add(FTransform(Yaw, Top + FVector(0, 0, CanopyRadius * 0.4f * M), FVector(CanopyRadius * 0.95f)));
		}
		else
		{
			RoundT.Add(FTransform(Yaw, Top, FVector(CanopyRadius / 1.5f)));
		}
		// Near detail: branches from the upper trunk into the crown, and small leaf clumps all over the crown.
		for (int32 B = 0; B < 3; ++B)
		{
			const float A = Rng.FRandRange(0.f, UE_TWO_PI);
			const FVector From = Base + FVector(0, 0, TrunkHeight * Rng.FRandRange(0.6f, 0.9f) * M);
			const FVector To = Top + FVector(FMath::Cos(A), FMath::Sin(A), Rng.FRandRange(0.1f, 0.5f)) * CanopyRadius * 0.65f * M;
			const FVector Axis = To - From;
			const float Len = Axis.Size();
			const float R = TrunkRadius * 0.35f * M;
			BranchT.Add(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Axis / FMath::Max(Len, 1.f)), (From + To) * 0.5f,
				FVector(2.f * R / 100.f, 2.f * R / 100.f, Len / 100.f)));
		}
		for (int32 K = 0; K < 8; ++K)
		{
			const float A = Rng.FRandRange(0.f, UE_TWO_PI);
			const float Z = Rng.FRandRange(-0.45f, 0.95f);
			const float XY = FMath::Sqrt(1.f - Z * Z);
			const FVector Dir(FMath::Cos(A) * XY, FMath::Sin(A) * XY, Z);
			ClumpT.Add(FTransform(YawQuat(Rng.FRandRange(0.f, 360.f)), Top + Dir * CanopyRadius * 0.85f * M,
				FVector(CanopyRadius * Rng.FRandRange(0.2f, 0.3f) / 1.5f)));
		}
		if (bLowFoliage)
		{
			const float R2 = CanopyRadius * Rng.FRandRange(0.6f, 0.8f);
			const FVector Off(Rng.FRandRange(-0.5f, 0.5f) * CanopyRadius * M, Rng.FRandRange(-0.5f, 0.5f) * CanopyRadius * M, 0.f);
			RoundT.Add(FTransform(YawQuat(Rng.FRandRange(0.f, 360.f)), Base + Off + FVector(0, 0, (TrunkHeight * 0.45f + R2 * 0.5f) * M), FVector(R2 / 1.5f)));
		}
	};
	auto AddRock = [&](const FVector2D& P, float Size, float Sink)
	{
		if (RockT.Num() == 0)
		{
			return;
		}
		const int32 Index = Rng.RandRange(0, RockT.Num() - 1);
		const FVector Scale(Size * Rng.FRandRange(0.8f, 1.3f), Size * Rng.FRandRange(0.8f, 1.2f), Size * Rng.FRandRange(0.5f, 0.9f));
		RockT[Index].Add(FTransform(YawQuat(Rng.FRandRange(0.f, 360.f)), GroundPoint(P, -Sink * Size), Scale));
	};

	// Rocks where low-poly green bushes used to stand (the user took those for rocks one can walk through): always big
	// enough for a collider. Own random stream, so the trees stay where they were.
	FRandomStream BushRockRng(Seed + 53);
	auto AddBushRock = [&](const FVector2D& P, float Yaw, float Size)
	{
		if (RockT.Num() > 0)
		{
			const FVector Scale(Size, Size * BushRockRng.FRandRange(0.8f, 1.1f), Size * BushRockRng.FRandRange(0.7f, 1.f));
			RockT[BushRockRng.RandRange(0, RockT.Num() - 1)].Add(FTransform(YawQuat(Yaw), GroundPoint(P, -0.15f * Size), Scale));
			++BushRocks;
		}
	};

	// Areas kept clear for the hand-placed yard, the house and the pier approach.
	auto InYardReserve = [&](const FVector2D& P)
	{
		const FVector2D L = Yard.ToLocal(P);
		const FVector2D H = FLakeTerrain::HouseLocal();
		const bool bYard = L.X > -20.f && L.X < 16.f && L.Y > -2.f && L.Y < 34.f;
		const bool bHouse = FMath::Abs(L.X - H.X) < 11.f && L.Y > H.Y - 8.f && L.Y < H.Y + 14.f;
		const bool bHousePath = FMath::Abs(L.X - H.X) < 3.f && L.Y > 0.f && L.Y < H.Y;
		return bYard || bHouse || bHousePath;
	};

	const float Cell = 5.f / FMath::Sqrt(ForestDensity);
	for (float GY = -Terrain.HalfY; GY < Terrain.HalfY; GY += Cell)
	{
		for (float GX = -Terrain.HalfX; GX < Terrain.HalfX; GX += Cell)
		{
			const FVector2D P(GX + Rng.FRandRange(0.f, Cell), GY + Rng.FRandRange(0.f, Cell));
			float Theta = 0.f;
			const float S = Terrain.ShoreDistance(P.X, P.Y, &Theta);
			const float Width = Terrain.ShoreWidth(Theta);
			// Ragged forest edge rather than a ruler-straight wall.
			const float EdgeJitter = 3.f * FMath::PerlinNoise2D(P / 25.f);
			const float Beyond = S - Width - EdgeJitter;

			if (S < 2.f)
			{
				continue; // lake and shoreline
			}
			if (Terrain.IsNearHut(P.X, P.Y, 2.f) || Terrain.IsNearLakeCastle(P.X, P.Y, 2.f))
			{
				continue; // the hut on chicken legs and the big old castle across the lake
			}
			if (Beyond < -2.f)
			{
				// Open meadow: scattered trees and rocks like the yard in the video.
				if (InYardReserve(P) || FMath::Abs(S - Terrain.PathOffset(Theta)) < 3.5f)
				{
					continue;
				}
				const float R = Rng.FRand();
				if (S > 7.f && R < 0.035f)
				{
					if (Terrain.IsInLakeCastleVista(P.X, P.Y))
					{
						continue; // keep the front vista of the castle across the lake open
					}
					if (bNice)
					{
						AddNiceTree(P, Rng.FRand() < 0.25f ? 1 : 0);
					}
					else
					{
						AddTree(P, Rng.FRandRange(8.f, 13.f), Rng.FRandRange(2.8f, 4.f));
					}
				}
				else if (R < 0.065f)
				{
					AddRock(P, Rng.FRandRange(0.35f, 1.1f), 0.25f);
				}
				else if (R < 0.09f && Beyond > -15.f)
				{
					const float Yaw = Rng.FRandRange(0.f, 360.f);
					AddBushRock(P, Yaw, Rng.FRandRange(0.7f, 1.2f));
				}
			}
			else if (Beyond < Terrain.BoundaryInset - 1.f && S < Width + Terrain.BoundaryInset - 0.5f)
			{
				// Strip between the meadow and the forest wall: a loose row of separate trees and rocks in front of
				// the wall gives it depth (and cover for creatures arriving from the forest).
				// Half as many trees here as before (user: 0.18 -> 0.09); the gap is left open. Few rocks: they are solid,
				// and enemies come out of the fog through here.
				const float R = Rng.FRand();
				if (R < 0.09f)
				{
					if (bNice)
					{
						AddNiceTree(P, 1); // twisted (spruces, kind 2, until the bare trees in the fog saved the triangles: user's wish)
					}
					else
					{
						AddTree(P, Rng.FRandRange(10.f, 16.f), Rng.FRandRange(2.8f, 4.f), true);
					}
				}
				else if (R >= 0.18f && R < 0.65f)
				{
					const float Yaw = Rng.FRandRange(0.f, 360.f);
					const float Size = Rng.FRandRange(0.8f, 1.4f); // (drawn for each, or the trees would move)
					if (R < 0.26f)
					{
						AddBushRock(P, Yaw, Size);
					}
				}
			}
		}
	}

	// Bare, dead trees in the fog, close together all the way round: a row of 3D ones, behind it one of pictures (user's wish; FLakeTerrain::FogTrees*). Past the boundary nobody
	// reaches them: no trunk collision.
	if (bNice)
	{
		FRandomStream DeepRng(Seed + 7);
		for (const bool bDeep : { false, true })
		{
			FRandomStream& R = bDeep ? DeepRng : Rng;
			float Theta = -UE_PI + R.FRandRange(0.f, 0.02f);
			while (Theta < UE_PI)
			{
				const float D = bDeep ? R.FRandRange(FLakeTerrain::FogTreesDeepFrom, FLakeTerrain::FogTreesDeepTo) : R.FRandRange(FLakeTerrain::FogTreesFrom, FLakeTerrain::FogTreesTo);
				const FVector2D P = Terrain.PointAt(Theta, Terrain.BoundaryDistance(Theta) + D);
				const int32 Which = FMath::Min(int32(R.FRand() * DeadTrees.Num()), DeadTrees.Num() - 1);
				const float Lean = R.FRandRange(-5.f, 5.f), Scale = R.FRandRange(0.95f, 1.4f), Yaw = R.FRandRange(0.f, 360.f); // (as many numbers as ever, or the trees in the yard would move)
				if (bDeep)
				{
					if (DeadTreeCards.IsValidIndex(Which))
					{
						FogPictureT.FindOrAdd(DeadTreeCards[Which]).Add(FTransform(FRotator(0.f, Yaw, 0.f), GroundPoint(P, -0.1f), FVector(Scale)));
					}
				}
				else if (DeadTrees.IsValidIndex(Which))
				{
					FogT.FindOrAdd(DeadTrees[Which]).Add(FTransform(FRotator(Lean, Yaw, 0.f), GroundPoint(P, -0.1f), FVector(Scale)));
				}
				// Metres -> radians along the ring (its local radius here).
				Theta += R.FRandRange(FLakeTerrain::FogTreeSpacingMin, FLakeTerrain::FogTreeSpacingMax) / FMath::Max(P.Size(), 10.f);
			}
		}
	}

	// Big (~1 m) stones (FLakeTerrain::BigStones): own random stream, so they don't move everything else around.
	// Each is its own component (a hurt giant may pick it up and throw it: FGiantStoneThrow), solid by a box.
	TArray<TPair<int32, FTransform>> BigStoneT;
	if (RockT.Num() > 0)
	{
		FRandomStream StoneRng(Seed + 31);
		for (const FVector2D& P : Terrain.BigStones())
		{
			const float Size = StoneRng.FRandRange(1.1f, 1.4f);
			const FVector Scale(Size * StoneRng.FRandRange(0.9f, 1.15f), Size * StoneRng.FRandRange(0.9f, 1.1f), Size * StoneRng.FRandRange(0.85f, 1.f));
			const int32 MeshIndex = StoneRng.RandRange(0, RockT.Num() - 1);
			BigStoneT.Add({ MeshIndex, FTransform(YawQuat(StoneRng.FRandRange(0.f, 360.f)), GroundPoint(P, -0.06f * Size), Scale) });
		}
	}

	// Yard trees from the video (behind and beside the camera position).
	const FVector2D YardTrees[] = { { -3.f, 22.f }, { 8.f, 27.f }, { -15.f, 19.f }, { 13.f, 15.f }, { -19.f, 30.f } };
	for (int32 i = 0; i < UE_ARRAY_COUNT(YardTrees); ++i)
	{
		const FVector2D P = Yard.ToWorld(YardTrees[i].X, YardTrees[i].Y);
		if (bNice)
		{
			AddNiceTree(P, i == 1 ? 1 : 0); // one blossom tree in the yard
		}
		else
		{
			AddTree(P, Rng.FRandRange(8.f, 11.f), Rng.FRandRange(2.8f, 3.6f));
		}
	}

	// User's wish: hardly any tree close to the fog, and 10 green spruces. Own random stream, so all the others stay where they are.
	if (bNice)
	{
		FRandomStream SpotRng(Seed + 71);
		// A free place on the open meadow, far from the fog, near this angle round the lake.
		auto FreeSpot = [&](float Theta, float Spread, FVector2D& Out)
		{
			for (int32 Try = 0; Try < 1500; ++Try)
			{
				const float A = Theta + SpotRng.FRandRange(-1.f, 1.f) * Spread * (1.f + Try / 100.f);
				const float Far = Terrain.BoundaryDistance(A) - FarFromFogMetres;
				const float S = SpotRng.FRandRange(8.f, FMath::Max(Far, 9.f));
				const FVector2D P = Terrain.PointAt(A, S);
				if (S > Far || Terrain.DistanceInsideBoundary(P.X, P.Y) < FarFromFogMetres || InYardReserve(P) || FMath::Abs(S - Terrain.PathOffset(A)) < 4.f
					|| Terrain.IsNearHut(P.X, P.Y, 5.f) || Terrain.IsNearLakeCastle(P.X, P.Y, 5.f) || Terrain.IsInLakeCastleVista(P.X, P.Y))
				{
					continue;
				}
				auto Near = [&P](const FVector& At, float Metres) { return FVector2D::DistSquared(P, FVector2D(At) / M) < FMath::Square(Metres); };
				bool bFree = true;
				for (const FTransform& T : TrunkCollideT) { bFree &= !Near(T.GetLocation(), 7.f); }
				for (const TArray<FTransform>& Kind : RockT)
				{
					for (const FTransform& T : Kind) { bFree &= !Near(T.GetLocation(), 2.5f); }
				}
				for (const TPair<int32, FTransform>& Big : BigStoneT) { bFree &= !Near(Big.Value.GetLocation(), 4.f); }
				for (const FVector2D& Fire : Terrain.FirePlaces()) { bFree &= FVector2D::Distance(P, Fire) > 6.f; }
				if (bFree)
				{
					Out = P;
					return true;
				}
			}
			return false;
		};
		int32 Close = 0, Moved = 0;
		for (TPair<UStaticMesh*, TArray<FTransform>>& Pair : NiceT)
		{
			for (FTransform& T : Pair.Value)
			{
				const FVector Old = T.GetLocation();
				const FVector2D P = FVector2D(Old) / M;
				FVector2D To;
				float Theta = 0.f;
				Terrain.ShoreDistance(P.X, P.Y, &Theta);
				if (Terrain.DistanceInsideBoundary(P.X, P.Y) >= CloseToFogMetres || Close++ < TreesLeftAtFog || !FreeSpot(Theta, 0.05f, To))
				{
					continue;
				}
				FTransform* Trunk = TrunkCollideT.FindByPredicate([&Old](const FTransform& C) { return C.GetLocation().Equals(Old, 0.1f); });
				T.SetLocation(GroundPoint(To, -0.1f));
				if (Trunk) { Trunk->SetLocation(T.GetLocation()); }
				++Moved;
			}
		}
		const FRandomStream Before = Rng;
		for (int32 i = 0; i < NumSpruces; ++i)
		{
			FVector2D P;
			if (FreeSpot(-UE_PI + (i + 0.5f) * UE_TWO_PI / NumSpruces, 0.15f, P))
			{
				AddNiceTree(P, 2);
			}
		}
		Rng = Before;
		UE_LOG(LogLakeWorld, Log, TEXT("Trees close to the fog: %d, %d of them moved away"), Close, Moved);
	}

	// The old tree in the yard: a big one modelled round the user's photo of its bark (tools/art/old_tree.py).
	UStaticMesh* OldTree = bNice && !FParse::Param(FCommandLine::Get(), TEXT("nooldtree"))
		? LoadObject<UStaticMesh>(nullptr, TEXT("/Game/OldTree/SM_OldTree.SM_OldTree"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	if (OldTree)
	{
		const FVector2D At = OldTreeLocal();
		const FVector Base = GroundPoint(Yard.ToWorld(At.X, At.Y), 0.f); // (its roots go on below the ground)
		const FQuat Yaw = YawQuat(50.f); // the bare wood towards the house
		NiceT.FindOrAdd(OldTree).Add(FTransform(Yaw, Base, FVector::OneVector));
		TrunkCollideT.Add(FTransform(Yaw, Base, FVector(0.8f, 0.8f, 3.f)));
		++NiceCount;
	}

	PlaceTrees(NiceT, NiceColour, TrunkCollideT, OldTree);
	FogTreeLayers.Reset();
	FogPictureLayers.Reset();
	int32 FogCount = 0;
	for (const TPair<UStaticMesh*, TArray<FTransform>>& Pair : FogT)
	{
		UHierarchicalInstancedStaticMeshComponent* Layer = MakeFoliage(Pair.Key, Pair.Key->GetMaterial(0), false, false, 0.f);
		Layer->AddInstances(Pair.Value, false, true, false);
		FogTreeLayers.Add(Layer);
		FogCount += Pair.Value.Num();
	}
	for (const TPair<UStaticMesh*, TArray<FTransform>>& Pair : FogPictureT)
	{
		UHierarchicalInstancedStaticMeshComponent* Layer = MakeFoliage(Pair.Key, Pair.Key->GetMaterial(0), false, false, 0.f);
		Layer->AddInstances(Pair.Value, false, true, false);
		FogPictureLayers.Add(Layer);
	}
	SetFogTreeLod(FogTreeLod);

	Trunks->AddInstances(TrunkT, false, true, false);
	NearClumps->AddInstances(ClumpT, false, true, false);
	if (NearBranches)
	{
		NearBranches->AddInstances(BranchT, false, true, false);
	}
	Round->AddInstances(RoundT, false, true, false);
	Tall->AddInstances(TallT, false, true, false);
	// Drawn shadows (World/ShadowPainter): what each tree and rock would throw on the ground.
	{
		const FVector Origin = GetActorLocation();
		auto Local = [&](const FVector& W) { return FVector2D(W - Origin) / M; };
		auto AboveGround = [&](const FVector& W) { const FVector2D P = Local(W); return (W.Z - Origin.Z) / M - Terrain.Height(P.X, P.Y); };
		for (const TMap<UStaticMesh*, TArray<FTransform>>* Set : { &NiceT, &FogT })
		{
			for (const TPair<UStaticMesh*, TArray<FTransform>>& Pair : *Set)
			{
				const FBox Box = Pair.Key->GetBoundingBox();
				const bool bPine = NicePine.Contains(Pair.Key);
				for (const FTransform& T : Pair.Value)
				{
					if (Set == &FogT)
					{
						ShadowCasters.Add(FShadowCaster::MakeTrunk(Local(T.GetLocation()), 0.3f * T.GetScale3D().Z, Box.Max.Z * T.GetScale3D().Z / M, 0.5f)); // (no crown)
						continue;
					}
					AddTreeShadow(*Pair.Key, T, bPine, Pair.Key == OldTree);
				}
			}
		}
		for (const FTransform& T : TrunkT)
		{
			ShadowCasters.Add(FShadowCaster::MakeTrunk(Local(T.GetLocation()), T.GetScale3D().X, T.GetScale3D().Z, 0.5f));
		}
		for (const FTransform& T : RoundT)
		{
			const float R = T.GetScale3D().X * 1.5f, H = AboveGround(T.GetLocation());
			ShadowCasters.Add(FShadowCaster::MakeBlob(Local(T.GetLocation()), R, H - R, H + R, 0.45f));
		}
		for (const FTransform& T : TallT)
		{
			const float R = T.GetScale3D().X, H = AboveGround(T.GetLocation());
			ShadowCasters.Add(FShadowCaster::MakeBlob(Local(T.GetLocation()), R * 0.8f, H - R * 1.3f, H + R * 1.3f, 0.45f));
		}
		for (const TArray<FTransform>& Set : RockT)
		{
			for (const FTransform& T : Set)
			{
				const FVector Sc = T.GetScale3D();
				ShadowCasters.Add(FShadowCaster::MakeBlob(Local(T.GetLocation()), 0.5f * FMath::Max(Sc.X, Sc.Y), 0.f, 0.6f * Sc.Z, 0.55f));
			}
		}
		for (const TPair<int32, FTransform>& Big : BigStoneT)
		{
			const FVector Sc = Big.Value.GetScale3D();
			ShadowCasters.Add(FShadowCaster::MakeBlob(Local(Big.Value.GetLocation()), 0.5f * FMath::Max(Sc.X, Sc.Y), 0.f, 0.6f * Sc.Z, 0.55f));
		}
	}

	for (int32 i = 0; i < Rocks.Num(); ++i)
	{
		Rocks[i]->AddInstances(RockT[i], false, true, false);
		// The rock meshes' cooked hulls let the player walk through on the phone: every rock big enough to stand in
		// the way also gets a plain invisible box (no cooking needed, like the hut's collision boxes).
		for (const FTransform& T : RockT[i])
		{
			if (FMath::Max(T.GetScale3D().X, T.GetScale3D().Y) >= StoneColliderMinScale)
			{
				Generated.Add(MakeStoneCollider(this, Root, RockMeshes[i], T, false));
			}
		}
	}
	for (const TPair<int32, FTransform>& Big : BigStoneT)
	{
		UStaticMesh* Mesh = RockMeshes.IsValidIndex(Big.Key) ? RockMeshes[Big.Key].Get() : nullptr;
		if (!Mesh)
		{
			continue;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetupAttachment(Root);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, MatRock);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); // the box below is what's solid
		C->SetWorldTransform(Big.Value);
		C->SetCullDistance(160.f * M * 1.25f);
		C->RegisterComponent();
		Generated.Add(C);
		UBoxComponent* Box = MakeStoneCollider(this, Root, Mesh, Big.Value, true);
		Generated.Add(Box);
		const FVector Sc = Big.Value.GetScale3D();
		AddBigStone(C, Box, 0.5f * Mesh->GetBoundingBox().GetSize().GetMax() * FMath::Max(Sc.X, Sc.Y) * 0.85f);
	}
	UE_LOG(LogLakeWorld, Log, TEXT("Vegetation: %d separate trees (%d downloaded models, %d kinds), %d rocks where bushes were, %d bare trees in the fog"),
		TrunkT.Num() + NiceCount, NiceCount, NiceT.Num(), BushRocks, FogCount);
}

void ALakeWorld::SetFogTreeLod(int32 Lod)
{
	for (UHierarchicalInstancedStaticMeshComponent* Layer : FogTreeLayers)
	{
		// (Instanced trees take this number as the version itself, 0 = "by distance", not as version + 1.)
		Layer->SetForcedLodModel(Lod);
	}
}

void ALakeWorld::BuildForest()
{
	// Fog round the map (instead of the old wall of forest + hills): see-through fog sheets standing one behind
	// the other past the invisible boundary (FLakeTerrain::FogLayerDistance), the last one solid, so things fade
	// the deeper they stand in the fog and nothing past FogDepth shows. Bare 3D trees stand in it (BuildVegetation).
	// The sheets are procedural meshes in a few sectors round the lake (the renderer skips the ones behind
	// the camera). All the fog sheets share one colour, so the order they are drawn in doesn't matter.
	const int32 Columns = FMath::Max(ForestColumns, 64);
	constexpr int32 Sectors = 8;
	const float FogSolid = FLakeTerrain::FogSolidMetres;
	const float FogTop = FLakeTerrain::FogTopMetres;

	// Ring geometry of the sheets: column angles and the boundary distance there.
	const int32 NC = Columns + 1;
	TArray<float> Thetas, SB;
	Thetas.SetNumUninitialized(NC);
	SB.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C)
	{
		Thetas[C] = UE_TWO_PI * (C % Columns) / Columns - UE_PI;
		SB[C] = Terrain.BoundaryDistance(Thetas[C]);
	}

	UMaterialInterface* FogMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_FogSheet.M_FogSheet"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!FogMat)
	{
		UE_LOG(LogLakeWorld, Warning, TEXT("Missing M_FogSheet (run tools/build-content.sh)"));
	}

	int32 SheetTris = 0;
	for (int32 Sec = 0; Sec < Sectors; ++Sec)
	{
		const int32 C0 = Columns * Sec / Sectors;
		const int32 C1 = Columns * (Sec + 1) / Sectors;

		// Fog sheets: per layer a strip of 3 rows (below the ground, solid height, fully faded top).
		TArray<FVector> V, Nrm;
		TArray<FColor> VC;
		TArray<int32> Tris;
		for (int32 L = 0; L < FLakeTerrain::NumFogLayers; ++L)
		{
			const float D = FLakeTerrain::FogLayerDistance[L];
			const uint8 A = uint8(FMath::Clamp(FLakeTerrain::FogLayerOpacity[L], 0.f, 1.f) * 255.f);
			const int32 Base = V.Num();
			for (int32 C = C0; C <= C1; ++C)
			{
				const FVector2D P = Terrain.PointAt(Thetas[C], SB[C] + D);
				const float G = Terrain.Height(P.X, P.Y);
				const FVector2D In = Terrain.InlandNormal(P.X, P.Y);
				const float Z[3] = { G - 2.f, G + FogSolid, G + FogTop };
				const uint8 Alpha[3] = { A, A, 0 };
				for (int32 R = 0; R < 3; ++R)
				{
					V.Add(FVector(P.X * M, P.Y * M, Z[R] * M));
					Nrm.Add(FVector(-In.X, -In.Y, 0.f));
					VC.Add(FColor(255, 255, 255, Alpha[R]));
				}
			}
			for (int32 C = 0; C < C1 - C0; ++C)
			{
				for (int32 R = 0; R < 2; ++R)
				{
					const int32 I = Base + C * 3 + R, Up = I + 1, Next = I + 3, NextUp = Next + 1;
					// Both windings: the sheet is seen from the lake side, but also from above/behind in odd spots.
					Tris.Append({ I, Next, Up, Up, Next, NextUp });
				}
			}
		}
		SheetTris += Tris.Num() / 3;
		if (FogMat)
		{
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			Mesh->SetupAttachment(Root);
			Mesh->SetMobility(EComponentMobility::Static);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCastShadow(false);
			Mesh->CreateMeshSection(0, V, Tris, Nrm, TArray<FVector2D>(), VC, TArray<FProcMeshTangent>(), false);
			Mesh->SetMaterial(0, FogMat);
			Mesh->RegisterComponent();
			Generated.Add(Mesh);
		}

	}
	UE_LOG(LogLakeWorld, Log, TEXT("Fog forest: %d fog layers (%d triangles)"), FLakeTerrain::NumFogLayers, SheetTris);
}

bool ALakeWorld::IsGrassSpot(const FVector2D& P) const
{
	if (Terrain.bCastle)
	{
		// Lush living 3D grass inside the 4 framed castle courtyard garden beds (never poking through cobblestones).
		return CastleLayout::IsGardenBed(P.X, P.Y, 0.55f);
	}
	if (Terrain.bScenery)
	{
		return Terrain.DistanceInsideBoundary(P.X, P.Y) > -45.f && !IsInTutorialRuin(P);
	}
	if (Terrain.bPlainArena)
	{
		return false; // no grass on the plain test square
	}
	if (Terrain.bArena)
	{
		return Terrain.DistanceInsideBoundary(P.X, P.Y) > -2.f; // grass everywhere on the field
	}
	float Theta = 0.f;
	const float S = Terrain.ShoreDistance(P.X, P.Y, &Theta);
	// Cheap rejects first: water/shore gravel, and beyond the forest wall.
	if (S < 3.f || S > Terrain.BoundaryDistance(Theta) + 1.f)
	{
		return false;
	}
	const FLinearColor W = Terrain.SurfaceWeights(P.X, P.Y);
	if (W.R > FLakeTerrain::GrassMaxGravel || W.B > FLakeTerrain::GrassMaxDirt)
	{
		return false; // gravel, footpaths, forest floor
	}
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();
	const FVector2D House = FLakeTerrain::HouseLocal();
	const FVector2D L = Yard.ToLocal(P);
	const bool bInHouseBody = FMath::Abs(L.X - House.X) < FLakeTerrain::HouseWidth * 0.5f + 0.6f && L.Y > House.Y - 0.6f && L.Y < House.Y + FLakeTerrain::HouseDepth + 0.6f;
	const bool bInFrontPorch = FMath::Abs(L.X - House.X) < 3.0f && L.Y > House.Y - 3.6f && L.Y <= House.Y;
	return !(bInHouseBody || bInFrontPorch || Terrain.IsInsideLakeCastle(P.X, P.Y, 0.5f));
}

void ALakeWorld::GenerateGrassCell(const FIntPoint& Cell, const FGrassPatchSpec& Spec, int32 Variants, uint32 Salt, TArray<FGrassCandidate>& Out) const
{
	// Deterministic per cell: walking away and back regenerates exactly the same tufts.
	FRandomStream Rng(HashCombine(GetTypeHash(Cell), uint32(Seed + 29) + Salt));
	const float CellM = Spec.CellM;
	const FVector Origin = GetActorLocation() / M; // world metres of the terrain origin
	const int32 Count = FMath::RoundToInt(CellM * CellM * Spec.NearDensity);
	Variants = FMath::Max(Variants, 1);
	Out.Reserve(Count);
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector2D World((Cell.X + Rng.FRand()) * CellM, (Cell.Y + Rng.FRand()) * CellM);
		const FVector2D P = World - FVector2D(Origin.X, Origin.Y);
		const float Yaw = Rng.FRandRange(0.f, 360.f);
		const float Scale = Rng.FRandRange(0.8f, 1.3f);
		const float Keep = Rng.FRand();
		const uint8 Variant = uint8(Rng.RandHelper(Variants));
		if (!IsGrassSpot(P))
		{
			continue;
		}
		FGrassCandidate G;
		G.Location = GroundPoint(P, -0.02f);
		G.Yaw = Yaw;
		G.Scale = Scale;
		G.Keep = Keep;
		G.Variant = Variant;
		Out.Add(G);
	}
}

void ALakeWorld::BuildGrassRing()
{
	GrassRing = nullptr;
	FarGrass = nullptr;
	GrassField = nullptr;
	if (GrassMeshes.Num() == 0)
	{
		return;
	}
	TArray<UStaticMesh*> Meshes;
	for (UStaticMesh* Mesh : GrassMeshes)
	{
		Meshes.Add(Mesh);
	}
	auto Make = [this](const TArray<UStaticMesh*>& InMeshes, UMaterialInterface* Mat, const FGrassPatchSpec& Spec, uint32 Salt)
	{
		UGrassRingComponent* Ring = NewObject<UGrassRingComponent>(this, NAME_None, RF_Transient);
		Ring->RegisterComponent();
		const int32 Variants = Spec.SimpleFromM < Spec.RadiusM ? InMeshes.Num() / 2 : InMeshes.Num(); // (the simple versions aren't kinds of their own)
		Ring->Init(Root, InMeshes, Mat, [this, Spec, Variants, Salt](const FIntPoint& Cell, TArray<FGrassCandidate>& Out) { GenerateGrassCell(Cell, Spec, Variants, Salt, Out); }, Spec);
		Generated.Add(Ring);
		for (UInstancedStaticMeshComponent* L : Ring->GetLayers())
		{
			Generated.Add(L);
		}
		return Ring;
	};
	// Dense 3D tufts round the camera, flat 2D grass in a wide ring further out.
	GrassRing = Make(Meshes, MatGrass, FGrassRingRules::Spec(), 0);
	if (GrassCardMesh && MatGrassFar)
	{
		FarGrass = Make({ GrassCardMesh.Get() }, MatGrassFar, FGrassFarRules::Spec(), 101);
		GrassField = NewObject<UGrassFieldComponent>(this, NAME_None, RF_Transient);
		GrassField->Init(Root, GrassCardMesh, MatGrassFar, [this](const FIntPoint& Cell, TArray<FGrassCandidate>& Out)
			{ GenerateGrassCell(Cell, FGrassFieldRules::Spec(), 1, 202, Out); }, FVector2D(Terrain.HalfX, Terrain.HalfY));
		GrassField->RegisterComponent();
		Generated.Add(GrassField);
	}
	// Start around the player's spawn (the patches then follow the camera in game).
	ApplyGrassQuality();
	const FTransform SpawnT = GetPlayerSpawnTransform();
	const FVector Spawn = FGrassRingRules::PatchCenter(SpawnT.GetLocation(), SpawnT.GetRotation().GetForwardVector());
	GrassRing->Refresh(Spawn, true);
	if (FarGrass)
	{
		FarGrass->Refresh(Spawn, true);
	}
	UE_LOG(LogLakeWorld, Log, TEXT("Grass: %d tuft kinds around the camera, %d now (budget ~%.0f within %.0f m); 2D grass %d now (budget ~%.0f within %.0f m)"),
		Meshes.Num(), GrassRing->GetVisibleCount(), FGrassRingRules::ExpectedCount(), FGrassRingRules::RadiusM,
		FarGrass ? FarGrass->GetVisibleCount() : 0, FGrassFarRules::Spec().ExpectedCount(), FGrassFarRules::RadiusM);
}

UBoxComponent* ALakeWorld::MakeStoneCollider(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FTransform& WorldT, bool bMovable)
{
	// The rock mesh's bounds, a little inside its rounded sides, turned and scaled like the rock.
	const FBox Bounds = Mesh ? Mesh->GetBoundingBox() : FBox(FVector(-55.f, -55.f, -10.f), FVector(55.f, 55.f, 70.f));
	const FVector Sc = WorldT.GetScale3D();
	const FVector Extent = Bounds.GetExtent() * FVector(0.82f, 0.82f, 1.f) * Sc.GetAbs();
	UBoxComponent* Box = NewObject<UBoxComponent>(Owner, NAME_None, RF_Transient);
	Box->SetupAttachment(Parent);
	Box->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	Box->SetBoxExtent(Extent, false);
	Box->SetWorldLocationAndRotation(WorldT.TransformPosition(Bounds.GetCenter()), WorldT.GetRotation());
	Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Box->SetHiddenInGame(true);
	Box->SetCanEverAffectNavigation(false);
	Box->RegisterComponent();
	return Box;
}

int32 ALakeWorld::AddBigStone(UStaticMeshComponent* Mesh, UPrimitiveComponent* Collider, float RadiusCm)
{
	FBigStone S;
	S.Mesh = Mesh;
	S.Collider = Collider;
	S.Location = Mesh ? Mesh->GetComponentLocation() : FVector::ZeroVector;
	S.RadiusCm = FMath::Max(RadiusCm, 20.f);
	return BigStones.Add(S);
}

float ALakeWorld::DistanceToBigStone(int32 Index, const FVector& Near) const
{
	if (!BigStones.IsValidIndex(Index) || BigStones[Index].bTaken || !BigStones[Index].Mesh.IsValid())
	{
		return -1.f;
	}
	const FBigStone& S = BigStones[Index];
	return FMath::Max(0.f, FVector::Dist2D(S.Location, Near) - S.RadiusCm);
}

int32 ALakeWorld::FindFreeBigStone(const FVector& Near, float MaxDistCm, float* OutDistCm) const
{
	int32 Best = INDEX_NONE;
	float BestDist = MaxDistCm;
	for (int32 i = 0; i < BigStones.Num(); ++i)
	{
		const float D = DistanceToBigStone(i, Near);
		if (D >= 0.f && D <= BestDist && FMath::Abs(BigStones[i].Location.Z - Near.Z) < 1500.f)
		{
			Best = i;
			BestDist = D;
		}
	}
	if (OutDistCm)
	{
		*OutDistCm = Best == INDEX_NONE ? -1.f : BestDist;
	}
	return Best;
}

bool ALakeWorld::TakeBigStone(int32 Index, UStaticMesh*& OutMesh, FTransform& OutTransform)
{
	if (DistanceToBigStone(Index, FVector::ZeroVector) < 0.f)
	{
		return false;
	}
	FBigStone& S = BigStones[Index];
	S.bTaken = true;
	UStaticMeshComponent* Mesh = S.Mesh.Get();
	OutMesh = Mesh->GetStaticMesh();
	OutTransform = Mesh->GetComponentTransform();
	Mesh->SetVisibility(false);
	if (UPrimitiveComponent* Box = S.Collider.Get())
	{
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	return true;
}

void ALakeWorld::ApplyTreeQuality()
{
	if (TreeSwap)
	{
		TreeSwap->SetNearMetres(FGameSettings::TreeNearMetres(FGameSettings::Get().Trees, !Terrain.bCastle && !Terrain.bScenery));
	}
}

void ALakeWorld::ApplyGrassQuality()
{
	const EGrassQuality Q = FGameSettings::Get().Grass;
	const float NearScale = FGameSettings::GrassDensityScale(Q);
	const float FarScale = FGameSettings::FarGrassDensityScale(Q);
	if (GrassRing)
	{
		GrassRing->SetDensityScale(NearScale);
	}
	if (FarGrass)
	{
		// LOWEST: the flat grass pictures stand everywhere, right up to the player, instead of the 3D tufts.
		FarGrass->SetReachesIn(Q == EGrassQuality::Lowest);
		FarGrass->SetDensityScale(FarScale);
	}
	if (GrassField)
	{
		GrassField->SetEnabled(Q != EGrassQuality::Off);
		// Through a scope: from where the grass round the camera ends (LOW has no 2D ring: from the tufts' edge).
		const bool bRing = FarScale > 0.f;
		const FGrassPatchSpec Spec = bRing ? FGrassFarRules::Spec() : FGrassRingRules::Spec();
		GrassField->SetInner(bRing ? FarGrass : GrassRing, Spec.FadeStartM(), Spec.FadeEndM());
	}
}

void ALakeWorld::BuildShoreStones()
{
	if (RockMeshes.Num() == 0)
	{
		return;
	}
	// The stone-lined bank in front of the yard (video: big flat stones where the grass meets the water).
	UHierarchicalInstancedStaticMeshComponent* Stones = MakeFoliage(RockMeshes[0], MatRock, true, true, 0.f);
	TArray<FTransform> T;
	FRandomStream Rng(Seed + 7);
	const float Span = 0.24f;
	float Theta = Terrain.YardAngle - Span;
	while (Theta < Terrain.YardAngle + Span)
	{
		const FVector2D Shore = Terrain.ShorePoint(Theta);
		const FVector2D In = Terrain.InlandNormal(Shore.X, Shore.Y);
		const FVector2D Along(In.Y, -In.X);
		for (int32 Row = 0; Row < 2; ++Row)
		{
			const FVector2D P = Shore + In * (Row * 1.1f - 0.6f + Rng.FRandRange(-0.2f, 0.2f)) + Along * Rng.FRandRange(-0.3f, 0.3f);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)) + Rng.FRandRange(-12.f, 12.f);
			const FVector Scale(Rng.FRandRange(0.9f, 1.4f), Rng.FRandRange(0.7f, 1.0f), Rng.FRandRange(0.22f, 0.32f));
			FVector Loc = GroundPoint(P, -0.06f);
			Loc.Z = FMath::Max(Loc.Z, GetWaterZ() - 0.25f * M);
			T.Add(FTransform(YawQuat(Yaw), Loc, Scale));
		}
		Theta += 1.25f / Terrain.LakeRadiusY;
	}
	Stones->AddInstances(T, false, true, false);
}

// ------------------------------------------------------------------ yard props (reference video)

void ALakeWorld::BuildYard()
{
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();
	const FQuat FrameRot = YawQuat(Yard.YawDegrees());

	// Prop group helper: local offsets (metres) around an anchor in yard coordinates, on level ground.
	struct FGroup
	{
		const ALakeWorld* World;
		FVector2D Anchor;
		FQuat Rot;
		float BaseZ;
		FLakeTerrain::FFrame Frame;
		FVector P(float DU, float DV, float Z) const
		{
			const FVector2D Off = FVector2D(Rot.RotateVector(FVector(DU, DV, 0.f)));
			const FVector2D XY = Frame.ToWorld(Anchor.X, Anchor.Y);
			const FVector2D AxisOff = Frame.AxisX * Off.X + Frame.AxisY * Off.Y;
			return World->GetActorLocation() + FVector((XY.X + AxisOff.X) * M, (XY.Y + AxisOff.Y) * M, (BaseZ + Z) * M);
		}
	};
	auto MakeGroup = [&](float U, float V, float YawOffset) -> FGroup
	{
		const FVector2D XY = Yard.ToWorld(U, V);
		return FGroup{ this, FVector2D(U, V), YawQuat(YawOffset), Terrain.Height(XY.X, XY.Y), Yard };
	};
	auto Rot = [&](const FGroup& G) { return FrameRot * G.Rot; };

	// IBC water tank in its metal cage, on a pallet (left of the camera in the video).
	{
		const FGroup G = MakeGroup(-9.f, 8.f, 8.f);
		const FQuat R = Rot(G);
		AddBox(MatWood, G.P(0, 0, 0.07f), FVector(120, 100, 14), R);
		AddBox(MatPlastic, G.P(0, 0, 0.66f), FVector(108, 92, 104), R);
		AddBox(MatMetal, G.P(0, 0, 1.2f), FVector(26, 26, 6), R); // filler cap
		const float HX = 0.57f, HY = 0.48f;
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			for (int32 SY = -1; SY <= 1; SY += 2)
			{
				AddBox(MatMetal, G.P(SX * HX, SY * HY, 0.7f), FVector(4, 4, 112), R);
			}
		}
		for (float Z : { 0.2f, 0.7f, 1.2f })
		{
			for (int32 S = -1; S <= 1; S += 2)
			{
				AddBox(MatMetal, G.P(0, S * HY, Z), FVector(118, 3, 3), R);
				AddBox(MatMetal, G.P(S * HX, 0, Z), FVector(3, 100, 3), R);
			}
		}
		for (float X : { -0.28f, 0.f, 0.28f })
		{
			for (int32 S = -1; S <= 1; S += 2)
			{
				AddBox(MatMetal, G.P(X, S * HY, 0.7f), FVector(3, 3, 104), R);
			}
		}
	}

	// Mossy boulders beside the tank (the castle gardens' ones, tools/art/boulder.py), each with an invisible box.
	{
		const FVector3f Spots[] = { { -7.5f, 7.0f, 1.0f }, { -7.9f, 8.8f, 1.15f }, { -7.1f, 10.1f, 0.95f }, { -8.4f, 5.9f, 0.9f }, { -10.6f, 9.9f, 0.85f } };
		for (int32 Kind = 0; Kind < 2; ++Kind)
		{
			UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boulder/SM_Boulder_%d.SM_Boulder_%d"), Kind, Kind));
			if (!Mesh)
			{
				continue;
			}
			TArray<FTransform> BoulderT;
			for (int32 i = Kind; i < UE_ARRAY_COUNT(Spots); i += 2)
			{
				const FVector3f& S = Spots[i];
				const FVector2D XY = Yard.ToWorld(S.X, S.Y);
				BoulderT.Add(FTransform(YawQuat(S.X * 77.f), GroundPoint(XY, -0.16f), FVector(S.Z)));
				UBoxComponent* Box = MakeStoneCollider(this, Root, Mesh, BoulderT.Last(), false);
				Box->ComponentTags.Add(TEXT("Boulder"));
				Generated.Add(Box);
				ShadowCasters.Add(FShadowCaster::MakeBlob(XY, 0.5f * S.Z, 0.f, 0.7f * S.Z, 0.55f));
			}
			// A little darker than in the castle: the Lake's sun bleaches them.
			UMaterialInstanceDynamic* const Look = UMaterialInstanceDynamic::Create(Mesh->GetMaterial(0), this);
			Look->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.60f, 0.60f, 0.62f));
			MakeFoliage(Mesh, Look, false, false, 0.f)->AddInstances(BoulderT, false, true, false);
		}
	}

	// Old wooden tripod frame behind the tank.
	{
		const FGroup G = MakeGroup(-11.5f, 13.f, 0.f);
		const FVector Apex = G.P(0, 0, 4.3f);
		for (int32 i = 0; i < 3; ++i)
		{
			const float A = UE_TWO_PI * i / 3.f + 0.3f;
			AddCylinder(MatWood, G.P(FMath::Cos(A) * 1.0f, FMath::Sin(A) * 1.0f, -0.2f), Apex + FVector(0, 0, 25), 5.f);
		}
		AddCylinder(MatWood, G.P(-0.6f, -0.35f, 1.6f), G.P(0.6f, -0.35f, 1.6f), 3.5f);
	}

	// Wooden boards/steps at the water's edge.
	{
		const FGroup G = MakeGroup(3.2f, 2.6f, -6.f);
		const FQuat R = Rot(G);
		AddBox(MatWood, G.P(0, 0, 0.04f), FVector(190, 34, 8), R);
		AddBox(MatWood, G.P(0, 0.36f, 0.12f), FVector(190, 34, 8), R);
		AddBox(MatWood, G.P(-0.8f, 0.18f, 0.0f), FVector(8, 80, 10), R);
		AddBox(MatWood, G.P(0.8f, 0.18f, 0.0f), FVector(8, 80, 10), R);
	}
	{
		const FGroup G = MakeGroup(7.5f, 5.5f, 14.f);
		AddBox(MatWood, G.P(0, 0, 0.05f), FVector(160, 30, 6), Rot(G));
	}

	// Big rocks lying in the grass (like the one carried in the video).
	if (RockMeshes.Num() > 0)
	{
		UHierarchicalInstancedStaticMeshComponent* Boulders = MakeFoliage(RockMeshes.Last(), MatRock, true, true, 0.f);
		const FVector3f Spots[] = { { 0.5f, 5.2f, 0.75f }, { -2.4f, 4.3f, 0.6f }, { 5.2f, 7.0f, 0.65f }, { -5.0f, 13.f, 0.5f } };
		TArray<FTransform> T;
		for (const FVector3f& S : Spots)
		{
			const FVector2D XY = Yard.ToWorld(S.X, S.Y);
			T.Add(FTransform(YawQuat(S.Y * 53.f), GroundPoint(XY, -0.12f), FVector(S.Z * 1.2f, S.Z, S.Z * 0.75f)));
		}
		Boulders->AddInstances(T, false, true, false);
		for (const FTransform& BT : T)
		{
			Generated.Add(MakeStoneCollider(this, Root, RockMeshes.Last(), BT, false));
		}
	}
}

// ------------------------------------------------------------------ pier & boundary

void ALakeWorld::BuildChickenHut()
{
	// Its own actor (it may walk one day), only in the game: on the flattened meadow across the lake.
	UWorld* World = GetWorld();
	if (!Terrain.HasHut() || !World || !World->IsGameWorld() || IsValid(ChickenHut))
	{
		return;
	}
	const FLakeTerrain::FFrame F = Terrain.HutFrame();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ChickenHut = World->SpawnActor<AChickenHut>(AChickenHut::StaticClass(), GroundPoint(F.Origin), FRotator(0.f, F.YawDegrees(), 0.f), P);
	if (ChickenHut)
	{
		ChickenHut->StartWalking(this);
	}
}

bool ALakeWorld::IsChickenHutOnDay(int32 Day)
{
	return HutArcherRules::IsHutOnDay(Day);
}

void ALakeWorld::SetChickenHutPresent(bool bPresent)
{
	if (IsValid(ChickenHut))
	{
		ChickenHut->SetPresent(bPresent);
	}
}

void ALakeWorld::BuildPier()
{
	// A small wooden pier further along the shore.
	const float Theta = Terrain.YardAngle + FLakeTerrain::PierAngleOffset;
	const FVector2D Shore = Terrain.ShorePoint(Theta);
	const FVector2D In = Terrain.InlandNormal(Shore.X, Shore.Y);
	const FVector2D Along(In.Y, -In.X);
	const FQuat Rot = YawQuat(FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)));
	const float DeckZ = FLakeTerrain::PierDeckZMetres;
	const float Start = FLakeTerrain::PierInlandMetres;
	const float Length = FLakeTerrain::PierLengthMetres;
	// The deck: ONE solid box with its boards and gaps drawn on it. It was 75 boards with real gaps, which far away were thinner than a
	// pixel: they broke up into bent rows of dashes (the phone has no anti-aliasing). A picture's smaller versions just blur them.
	{
		constexpr float HalfW = 1.f, HalfThick = 0.025f;
		const float PictureM = FLakeTerrain::PierBoardsPerPicture * FLakeTerrain::PierBoardMetres;
		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> Tris;
		// Along: metres from the inland end; Across: -1..1; the picture wraps over the sides, so the boards' ends show there.
		auto At = [&](float D, float Across, float Z)
		{
			const FVector2D P = Shore + In * (Start + 0.12f - D) + Along * Across;
			return FVector(P.X, P.Y, DeckZ + Z) * M;
		};
		auto Quad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Normal, const FVector2D& UvA, const FVector2D& UvC)
		{
			// A, B, C, D round the edge; A -> B runs along the pier (V), B -> C across it (U).
			const int32 Base = V.Num();
			V.Append({ A, B, C, D });
			N.Append({ Normal, Normal, Normal, Normal });
			UV.Append({ UvA, FVector2D(UvA.X, UvC.Y), UvC, FVector2D(UvC.X, UvA.Y) });
			const bool bFlip = FVector::DotProduct(FVector::CrossProduct(B - A, C - A), Normal) > 0.f;
			if (bFlip) { Tris.Append({ Base, Base + 2, Base + 1, Base, Base + 3, Base + 2 }); }
			else       { Tris.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3 }); }
		};
		const FVector Side(Along.X, Along.Y, 0.f), Out(-In.X, -In.Y, 0.f);
		const float EndV = Length / PictureM;
		const float T = HalfThick, L = Length;
		Quad(At(0, -HalfW, T), At(L, -HalfW, T), At(L, HalfW, T), At(0, HalfW, T), FVector::UpVector, FVector2D(0, 0), FVector2D(1, EndV));
		Quad(At(0, -HalfW, -T), At(L, -HalfW, -T), At(L, HalfW, -T), At(0, HalfW, -T), FVector::DownVector, FVector2D(0, 0), FVector2D(1, EndV));
		Quad(At(0, HalfW, T), At(L, HalfW, T), At(L, HalfW, -T), At(0, HalfW, -T), Side, FVector2D(0, 0), FVector2D(0.025f, EndV));
		Quad(At(0, -HalfW, T), At(L, -HalfW, T), At(L, -HalfW, -T), At(0, -HalfW, -T), -Side, FVector2D(0, 0), FVector2D(0.025f, EndV));
		// The two ends: the edge of the first / last board (V inside one board, clear of its gap).
		const float Mid = 0.5f / FLakeTerrain::PierBoardsPerPicture;
		Quad(At(L, -HalfW, T), At(L, -HalfW, -T), At(L, HalfW, -T), At(L, HalfW, T), Out, FVector2D(0, Mid), FVector2D(1, Mid + 0.02f));
		Quad(At(0, -HalfW, T), At(0, -HalfW, -T), At(0, HalfW, -T), At(0, HalfW, T), -Out, FVector2D(0, Mid), FVector2D(1, Mid + 0.02f));

		UProceduralMeshComponent* Deck = NewObject<UProceduralMeshComponent>(this, TEXT("PierDeck"), RF_Transient);
		Deck->SetupAttachment(Root);
		Deck->SetMobility(EComponentMobility::Static);
		Deck->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Deck->bUseComplexAsSimpleCollision = false;
		Deck->SetCastShadow(false);
		Deck->CreateMeshSection(0, V, Tris, N, UV, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		Deck->AddCollisionConvexMesh(V);
		Deck->SetMaterial(0, MatPierDeck);
		Deck->RegisterComponent();
		Generated.Add(Deck);
	}
	for (float D = 0.f; D <= Length; D += 2.f)
	{
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FVector2D P = Shore + In * (Start - D) + Along * (Side * 0.95f);
			const float Ground = FMath::Min(Terrain.Height(P.X, P.Y), DeckZ - 0.3f);
			AddCylinder(MatWood, GetActorLocation() + FVector(P.X * M, P.Y * M, (Ground - 0.4f) * M), GetActorLocation() + FVector(P.X * M, P.Y * M, (DeckZ + 0.05f) * M), 9.f);
		}
		// Side beams under the planks.
		const FVector2D P = Shore + In * (Start - D);
		AddBox(MatWood, GetActorLocation() + FVector(P.X * M, P.Y * M, (DeckZ - 0.1f) * M), FVector(200, 12, 12), Rot);
	}
}

void ALakeWorld::ApplySkyStage()
{
	if (!MatLakeSky || CurrentStage == INDEX_NONE)
	{
		return;
	}
	const DayRules::FSunStage& S = DayRules::Stage(CurrentStage);
	const DayRules::FPhotoSky Look = DayRules::PhotoSky(S);
	MatLakeSky->SetScalarParameterValue(TEXT("Day"), Look.Day);
	MatLakeSky->SetVectorParameterValue(TEXT("CloudTint"), Look.CloudTint);
}

void ALakeWorld::BuildSky()
{
	const TCHAR* const SkyName = Terrain.bLabyrinth ? LabyrinthThemes::Get(Terrain.LabyrinthLevel).Sky : TEXT("M_Sky");
	UMaterialInterface* SkyMat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), SkyName, SkyName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	MatLakeSky = nullptr;
	if (Terrain.bScenery || (!Terrain.bArena && !Terrain.bCastle && !Terrain.bRuins && !Terrain.bGrandCastle && !Terrain.bBigCastle && !Terrain.bLabyrinth))
	{
		if (UMaterialInterface* Photo = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_LakeSky.M_LakeSky"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			MatLakeSky = UMaterialInstanceDynamic::Create(Photo, this);
			SkyMat = MatLakeSky;
			ApplySkyStage();
		}
	}
	if (!SkyMat)
	{
		UE_LOG(LogLakeWorld, Warning, TEXT("Missing M_Sky (run tools/build-content.sh)"));
		return;
	}
	// A big low-poly sphere round the map (2 km radius), seen from inside.
	constexpr int32 Rings = 16, Segs = 24;
	constexpr float Radius = 200000.f;
	TArray<FVector> V, N;
	TArray<int32> Tris;
	for (int32 R = 0; R <= Rings; ++R)
	{
		const float Phi = UE_PI * R / Rings;
		for (int32 S = 0; S <= Segs; ++S)
		{
			const float Th = UE_TWO_PI * S / Segs;
			const FVector D(FMath::Sin(Phi) * FMath::Cos(Th), FMath::Sin(Phi) * FMath::Sin(Th), FMath::Cos(Phi));
			V.Add(D * Radius);
			N.Add(-D);
		}
	}
	for (int32 R = 0; R < Rings; ++R)
	{
		for (int32 S = 0; S < Segs; ++S)
		{
			const int32 A = R * (Segs + 1) + S, B = A + 1, C = A + Segs + 1, D = C + 1;
			Tris.Append({ A, B, C, B, D, C }); // the material is two-sided, so the winding doesn't matter
		}
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, TEXT("SkyDome"), RF_Transient);
	Mesh->SetupAttachment(Root);
	Mesh->SetMobility(EComponentMobility::Static);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->bVisibleInRealTimeSkyCaptures = true;
	Mesh->CreateMeshSection(0, V, Tris, N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, SkyMat);
	Mesh->RegisterComponent();
	Generated.Add(Mesh);
}

void ALakeWorld::BuildBoundary()
{
	if (!CubeMesh)
	{
		return;
	}
	// Invisible wall a few metres inside the forest, all the way round.
	UInstancedStaticMeshComponent* Wall = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Boundary"), RF_Transient);
	Wall->SetupAttachment(Root);
	Wall->SetStaticMesh(CubeMesh);
	Wall->SetMobility(EComponentMobility::Static);
	Wall->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Wall->SetVisibility(false);
	Wall->SetHiddenInGame(true);
	Wall->SetCastShadow(false);
	Wall->RegisterComponent();
	Generated.Add(Wall);
	Boundary = Wall;

	constexpr int32 Segments = 260;
	auto Point = [&](int32 K)
	{
		const float Theta = UE_TWO_PI * K / Segments;
		const FVector2D Shore = Terrain.ShorePoint(Theta);
		const FVector2D In = Terrain.InlandNormal(Shore.X, Shore.Y);
		FVector2D P = Shore + In * (Terrain.ShoreWidth(Theta) + Terrain.BoundaryInset);
		// Walk along the normal until the boundary distance is ~0 (the ellipse metric is approximate).
		for (int32 It = 0; It < 4; ++It)
		{
			P += In * Terrain.DistanceInsideBoundary(P.X, P.Y);
		}
		return P;
	};
	TArray<FTransform> T;
	FVector2D Prev = Point(0);
	for (int32 K = 1; K <= Segments; ++K)
	{
		const FVector2D Next = Point(K % Segments);
		const FVector2D Mid = (Prev + Next) * 0.5f;
		const FVector2D Dir = Next - Prev;
		const float Len = Dir.Size();
		const FQuat Rot = YawQuat(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)));
		const FVector Center = GroundPoint(Mid, 15.f);
		T.Add(FTransform(Rot, Center, FVector((Len + 1.5f), 1.f, 40.f)));
		Prev = Next;
	}
	Wall->AddInstances(T, false, true, false);
}

// ------------------------------------------------------------------ survival field

void ALakeWorld::BuildArena()
{
	const float Half = Terrain.ArenaHalf;
	// Invisible walls round the square.
	if (CubeMesh)
	{
		UInstancedStaticMeshComponent* Wall = NewObject<UInstancedStaticMeshComponent>(this, TEXT("ArenaBoundary"), RF_Transient);
		Wall->SetupAttachment(Root);
		Wall->SetStaticMesh(CubeMesh);
		Wall->SetMobility(EComponentMobility::Static);
		Wall->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Wall->SetVisibility(false);
		Wall->SetHiddenInGame(true);
		Wall->SetCastShadow(false);
		Wall->RegisterComponent();
		Generated.Add(Wall);
		const float Len = (Half * 2.f + 4.f) * M / 100.f; // the cube is 1 m
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const float Yaw = Side * 90.f;
			const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
			const FVector Center = GroundPoint(Out * (Half + 0.5f), 15.f);
			Wall->AddInstance(FTransform(YawQuat(Yaw + 90.f), Center, FVector(Len, 1.f, 40.f)));
		}
	}
	// A big inside-out ball round the field: the fog needs something to cover (there is no sky here).
	if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		UStaticMeshComponent* Dome = NewObject<UStaticMeshComponent>(this, TEXT("ArenaFogDome"), RF_Transient);
		Dome->SetupAttachment(Root);
		Dome->SetStaticMesh(Sphere);
		Dome->SetMobility(EComponentMobility::Static);
		Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dome->SetCastShadow(false);
		Dome->SetRelativeScale3D(FVector(-600.f, 600.f, 600.f)); // 300 m radius; negative X turns it inside out
		if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Emissive, this);
			D->SetVectorParameterValue(TEXT("Color"), ArenaFogColor);
			Dome->SetMaterial(0, D);
		}
		Dome->RegisterComponent();
		Generated.Add(Dome);
	}
	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>())
	{
		Fog->SetFogInscatteringColor(ArenaFogColor);
		Fog->SetDirectionalInscatteringColor(FLinearColor::Black);
		Fog->SkyAtmosphereAmbientContributionColorScale = FLinearColor::Black;
		Fog->SetFogHeightFalloff(0.01f);
		Fog->SetFogMaxOpacity(1.f);
		Fog->MarkRenderStateDirty();
	}
	if (USkyAtmosphereComponent* Atmosphere = FindComponentByClass<USkyAtmosphereComponent>())
	{
		Atmosphere->SetVisibility(false);
	}
	UpdateArenaFog(GetActorLocation());
}

void ALakeWorld::BuildPlainArena()
{
	const float Half = Terrain.ArenaHalf;
	if (Terrain.bScenery)
	{
		BuildTerrain(); // a meadow instead of the bare floor
	}
	if (CubeMesh)
	{
		if (!Terrain.bScenery)
		{
			// One totally plain flat square floor: top surface sits at ArenaGround * M (50 cm).
			UStaticMeshComponent* Floor = NewObject<UStaticMeshComponent>(this, TEXT("PlainFloor"), RF_Transient);
			Floor->SetupAttachment(Root);
			Floor->SetStaticMesh(CubeMesh);
			Floor->SetMobility(EComponentMobility::Static);
			Floor->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Floor->SetCastShadow(false);
			Floor->SetRelativeLocation(FVector(0.f, 0.f, (FLakeTerrain::ArenaGround - 0.5f) * M));
			// (Multiplayer: the floor runs on under the fog band past the wall.)
			const float FloorHalf = Terrain.bEdgeFog ? MultiRules::FloorHalfMetres : Half;
			Floor->SetRelativeScale3D(FVector(FloorHalf * 2.f, FloorHalf * 2.f, 1.f));
			if (MatConcrete)
			{
				Floor->SetMaterial(0, MatConcrete);
			}
			Floor->RegisterComponent();
			Generated.Add(Floor);
		}

		// Invisible walls right at the square's edges so nothing walks off.
		UInstancedStaticMeshComponent* Wall = NewObject<UInstancedStaticMeshComponent>(this, TEXT("ArenaBoundary"), RF_Transient);
		Wall->SetupAttachment(Root);
		Wall->SetStaticMesh(CubeMesh);
		Wall->SetMobility(EComponentMobility::Static);
		Wall->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Wall->SetVisibility(false);
		Wall->SetHiddenInGame(true);
		Wall->SetCastShadow(false);
		Wall->RegisterComponent();
		Generated.Add(Wall);
		const float Len = (Half * 2.f + 4.f) * M / 100.f;
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const float Yaw = Side * 90.f;
			const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
			const FVector Center = GroundPoint(Out * (Half + 0.5f), 15.f);
			Wall->AddInstance(FTransform(YawQuat(Yaw + 90.f), Center, FVector(Len, 1.f, 40.f)));
		}
	}
	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>(); Fog && !Terrain.bScenery) // (the tutorial has the Lake's light haze)
	{
		Fog->SetFogDensity(0.f);
		Fog->SetVisibility(false);
		Fog->MarkRenderStateDirty();
	}
}

void ALakeWorld::BuildEdgeFog()
{
	UMaterialInterface* FogMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_FogSheet.M_FogSheet"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!FogMat)
	{
		UE_LOG(LogLakeWorld, Warning, TEXT("Missing M_FogSheet (run tools/build-content.sh)"));
		return;
	}
	// Per side of the square one procedural mesh (so the renderer can skip the ones behind the camera): each layer a
	// strip of 3 rows (below the floor, solid height, fully faded top), long enough to meet the next side's.
	const float G = FLakeTerrain::ArenaGround;
	const float Z[3] = { G - 2.f, G + FLakeTerrain::FogSolidMetres, G + FLakeTerrain::FogTopMetres };
	constexpr int32 Pieces = 8;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const float Yaw = FMath::DegreesToRadians(Side * 90.f);
		const FVector2D Out(FMath::Cos(Yaw), FMath::Sin(Yaw));
		const FVector2D Along(-Out.Y, Out.X);
		TArray<FVector> V, Nrm;
		TArray<FColor> VC;
		TArray<int32> Tris;
		for (int32 L = 0; L < MultiRules::NumFogLayers; ++L)
		{
			const float D = MultiRules::WalkHalfMetres + MultiRules::FogLayerDistance[L];
			const uint8 A = uint8(FMath::Clamp(MultiRules::FogLayerOpacity[L], 0.f, 1.f) * 255.f);
			const int32 Base = V.Num();
			for (int32 C = 0; C <= Pieces; ++C)
			{
				const FVector2D P = Out * D + Along * FMath::Lerp(-D, D, float(C) / Pieces);
				const uint8 Alpha[3] = { A, A, 0 };
				for (int32 R = 0; R < 3; ++R)
				{
					V.Add(FVector(P.X * M, P.Y * M, Z[R] * M));
					Nrm.Add(FVector(-Out.X, -Out.Y, 0.f));
					VC.Add(FColor(255, 255, 255, Alpha[R]));
				}
			}
			for (int32 C = 0; C < Pieces; ++C)
			{
				for (int32 R = 0; R < 2; ++R)
				{
					const int32 I = Base + C * 3 + R, Up = I + 1, Next = I + 3, NextUp = Next + 1;
					Tris.Append({ I, Next, Up, Up, Next, NextUp });
				}
			}
		}
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		Mesh->SetupAttachment(Root);
		Mesh->SetMobility(EComponentMobility::Static);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->CreateMeshSection(0, V, Tris, Nrm, TArray<FVector2D>(), VC, TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, FogMat);
		Mesh->RegisterComponent();
		Generated.Add(Mesh);
	}
}

void ALakeWorld::UpdateArenaFog(const FVector& ViewLocation)
{
	if (!Terrain.bArena || Terrain.bPlainArena)
	{
		return;
	}
	UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>();
	if (!Fog)
	{
		return;
	}
	// Rounded to 0.25 m so the fog isn't re-sent to the renderer every frame.
	const float Visible = FMath::RoundToFloat(SurvivalRules::VisibleMetres(FVector2D(ViewLocation - GetActorLocation()) / M) * 4.f) / 4.f;
	if (Visible == ArenaVisible)
	{
		return;
	}
	ArenaVisible = Visible;
	Fog->SetStartDistance(SurvivalRules::FogStartCm(Visible));
	Fog->SetFogDensity(SurvivalRules::FogDensity(Visible));
}
