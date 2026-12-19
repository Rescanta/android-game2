#include "World/LakeWorld.h"
#include "World/GrassRing.h"
#include "World/TreeImpostors.h"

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
	TActorIterator<ALakeWorld> It(const_cast<UWorld*>(World));
	return It ? *It : nullptr;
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
	// SetByCode beats the device profile, but -ExecCmds / the console still win (handy for tuning on the phone).
	auto Set = [](const TCHAR* Name, const TCHAR* Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	};
	Set(TEXT("r.MobileContentScaleFactor"), TEXT("0.7"));
	Set(TEXT("r.Shadow.CSM.MaxMobileCascades"), TEXT("1"));
	Set(TEXT("r.Shadow.MaxCSMResolution"), TEXT("1024"));
	Set(TEXT("r.Shadow.DistanceScale"), TEXT("0.6"));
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
		Build();
		if (UseLowEndRendering())
		{
			if (USkyLightComponent* Sky = FindComponentByClass<USkyLightComponent>())
			{
				Sky->RecaptureSky();
			}
		}
	}
}

void ALakeWorld::SetSunProgress(float Progress)
{
	UDirectionalLightComponent* Sun = FindComponentByClass<UDirectionalLightComponent>();
	if (!Sun)
	{
		return;
	}
	const float Elevation = DayRules::SunElevation(Progress);
	const float Yaw = Terrain.PlayerSpawnYawDegrees() - 35.f + DayRules::SunAzimuth(Progress);
	Sun->SetWorldRotation(FRotator(-Elevation, Yaw, 0.f));
	const float Bright = DayRules::SunBrightness(Elevation);
	Sun->SetIntensity(9.f * Bright);
	// Low sun: warmer light.
	const float Warm = 1.f - FMath::Clamp((Elevation - 4.f) / 26.f, 0.f, 1.f);
	Sun->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor::White, FLinearColor(1.f, 0.72f, 0.45f), Warm));
	if (USkyLightComponent* Sky = FindComponentByClass<USkyLightComponent>())
	{
		Sky->SetIntensity(FMath::Lerp(0.7f, 1.f, Bright));
	}
}

void ALakeWorld::Rebuild()
{
	Build();
}

float ALakeWorld::GetGroundZ(const FVector2D& WorldXY) const
{
	const FVector2D Local = (WorldXY - FVector2D(GetActorLocation())) / M;
	return GetActorLocation().Z + Terrain.Height(Local.X, Local.Y) * M;
}

bool ALakeWorld::IsOverWater(const FVector2D& WorldXY) const
{
	return GetGroundZ(WorldXY) < GetWaterZ();
}

FTransform ALakeWorld::GetPlayerSpawnTransform() const
{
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
	CubeMesh = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	CylinderMesh = LoadAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	TrunkMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_Trunk.SM_Trunk"));
	CanopyRoundMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_CanopyRound.SM_CanopyRound"));
	CanopyTallMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_CanopyTall.SM_CanopyTall"));
	CanopyFarMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_CanopyFar.SM_CanopyFar"));
	BushMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_Bush.SM_Bush"));
	auto LoadOptional = [](const FString& Name) -> UStaticMesh*
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/%s.%s"), *Name, *Name);
		return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	NiceLeafy.Reset();
	NicePine.Reset();
	NiceTwisted.Reset();
	for (int32 i = 1; i <= 5; ++i)
	{
		if (UStaticMesh* T = LoadOptional(FString::Printf(TEXT("SM_QT_Tree_%d"), i))) { NiceLeafy.Add(T); }
		if (UStaticMesh* T = LoadOptional(FString::Printf(TEXT("SM_QT_Pine_%d"), i))) { NicePine.Add(T); }
		if (UStaticMesh* T = LoadOptional(FString::Printf(TEXT("SM_QT_TwistedTree_%d"), i))) { NiceTwisted.Add(T); }
	}
	GrassCardMesh = LoadAsset<UStaticMesh>(TEXT("/Game/Lake/Meshes/SM_GrassCard.SM_GrassCard"));
	GrassMeshes.Reset();
	for (int32 i = 0; i < 3; ++i)
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/SM_GrassTuft_%d.SM_GrassTuft_%d"), i, i);
		if (UStaticMesh* Tuft = LoadAsset<UStaticMesh>(*Path))
		{
			GrassMeshes.Add(Tuft);
		}
	}
	RockMeshes.Reset();
	for (int32 i = 0; i < 3; ++i)
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/SM_Rock%d.SM_Rock%d"), i, i);
		if (UStaticMesh* Rock = LoadAsset<UStaticMesh>(*Path))
		{
			RockMeshes.Add(Rock);
		}
	}

	auto Mat = [](const TCHAR* Name) -> UMaterialInterface*
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name);
		return LoadAsset<UMaterialInterface>(*Path);
	};
	MatTerrain = Mat(TEXT("M_Terrain"));
	MatWater = Mat(TEXT("M_Water"));
	auto MatOptional = [](const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	MatNiceBark = MatOptional(TEXT("MI_QT_Bark"));
	MatNiceBarkTwisted = MatOptional(TEXT("MI_QT_BarkTwisted"));
	MatNiceLeaves = MatOptional(TEXT("MI_QT_Leaves"));
	MatNicePine = MatOptional(TEXT("MI_QT_Pine"));
	MatNiceBlossom = MatOptional(TEXT("MI_QT_Blossom"));
	MatBark = Mat(TEXT("MI_Bark"));
	MatLeaves = Mat(TEXT("MI_Leaves"));
	MatLeavesFar = Mat(TEXT("MI_LeavesFar"));
	MatGrass = Mat(TEXT("M_Grass"));
	MatGrassFar = Mat(TEXT("M_GrassFar"));
	MatHydrangea = Mat(TEXT("MI_Hydrangea"));
	MatRock = Mat(TEXT("MI_Rock"));
	MatBrick = Mat(TEXT("MI_Brick"));
	MatRoof = Mat(TEXT("MI_Roof"));
	MatWood = Mat(TEXT("MI_Wood"));
	MatPlaster = Mat(TEXT("MI_Plaster"));
	MatConcrete = Mat(TEXT("MI_Concrete"));
	MatPlastic = Mat(TEXT("MI_Plastic"));
	MatMetal = Mat(TEXT("MI_Metal"));
	MatGlass = Mat(TEXT("MI_Glass"));
	MatWhitePaint = Mat(TEXT("MI_WhitePaint"));
}

void ALakeWorld::ClearGenerated()
{
	for (UActorComponent* Comp : Generated)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	Generated.Reset();
	Batches.Reset();
}

void ALakeWorld::Build()
{
	const double Start = FPlatformTime::Seconds();
	ClearGenerated();
	LoadAssets();
	BuildTerrain();
	BuildWater();
	BuildVegetation();
	BuildForest();
	BuildGrassRing();
	BuildShoreStones();
	BuildYard();
	BuildHouse();
	BuildPier();
	BuildBoundary();
	BuildSky();
	bBuilt = true;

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

void ALakeWorld::BuildTerrain()
{
	const float Sp = FMath::Max(GridSpacing, 1.f);
	const int32 NX = FMath::CeilToInt(2.f * Terrain.HalfX / Sp);
	const int32 NY = FMath::CeilToInt(2.f * Terrain.HalfY / Sp);
	const int32 VX = NX + 1;
	auto X = [&](int32 I) { return -Terrain.HalfX + I * Sp; };
	auto Y = [&](int32 J) { return -Terrain.HalfY + J * Sp; };

	TArray<float> Heights;
	TArray<FColor> Colors;
	Heights.SetNumUninitialized(VX * (NY + 1));
	Colors.SetNumUninitialized(VX * (NY + 1));
	for (int32 J = 0; J <= NY; ++J)
	{
		for (int32 I = 0; I <= NX; ++I)
		{
			Heights[J * VX + I] = Terrain.Height(X(I), Y(J));
			const FLinearColor W = Terrain.SurfaceWeights(X(I), Y(J));
			Colors[J * VX + I] = FColor(uint8(W.R * 255.f), uint8(W.G * 255.f), uint8(W.B * 255.f), 255);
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
			// Chunks entirely deep in the fog (past the solid fog sheet) are never seen: don't build them.
			bool bVisible = false;
			for (int32 J = CJ; J <= J1 && !bVisible; J += 2)
			{
				for (int32 I = CI; I <= I1 && !bVisible; I += 2)
				{
					bVisible = Terrain.DistanceInsideBoundary(X(I), Y(J)) > -(FLakeTerrain::FogDepth + 12.f);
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
					const int32 A = J * W + I, B = A + 1, C = A + W, D = C + 1;
					// Winding verified by screenshot: this order faces up (+Z) in Unreal.
					Tris.Append({ A, C, B, B, C, D });
				}
			}
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			Mesh->SetupAttachment(Root);
			Mesh->bUseAsyncCooking = false;
			Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Mesh->SetMobility(EComponentMobility::Static);
			Mesh->CreateMeshSection(0, Verts, Tris, Normals, UVs, VColors, TArray<FProcMeshTangent>(), true);
			Mesh->SetMaterial(0, MatTerrain);
			Mesh->RegisterComponent();
			Generated.Add(Mesh);
		}
	}
}

void ALakeWorld::BuildWater()
{
	// The lake surface: a flat grid (water level = 0) only where there is water, with the depth below each vertex
	// in its vertex colour (R: 0 at the shore line .. 1 at WaterDepthFullM). M_Water uses it for clear sandy
	// shallows -> turquoise -> deep blue and a foam line along the shore; still opaque (cheap on the phone).
	constexpr float CellM = 2.5f;
	constexpr float WaterDepthFullM = 4.f;
	const float HX = Terrain.LakeRadiusX * 1.35f;
	const float HY = Terrain.LakeRadiusY * 1.35f;
	const int32 NX = FMath::CeilToInt(2.f * HX / CellM) + 1;
	const int32 NY = FMath::CeilToInt(2.f * HY / CellM) + 1;
	TArray<float> H;
	H.SetNumUninitialized(NX * NY);
	for (int32 J = 0; J < NY; ++J)
	{
		for (int32 I = 0; I < NX; ++I)
		{
			H[J * NX + I] = Terrain.Height(-HX + I * CellM, -HY + J * CellM);
		}
	}
	TArray<FVector> Verts;
	TArray<FVector> Normals;
	TArray<FColor> Colors;
	TArray<int32> Tris;
	TMap<int32, int32> Remap; // grid index -> vertex index (only cells touching water get vertices)
	auto Vertex = [&](int32 G)
	{
		if (const int32* Found = Remap.Find(G))
		{
			return *Found;
		}
		const int32 I = G % NX, J = G / NX;
		const float Depth = FMath::Clamp(-H[G] / WaterDepthFullM, 0.f, 1.f);
		Verts.Add(FVector(-HX + I * CellM, -HY + J * CellM, 0.f) * M);
		Normals.Add(FVector::UpVector);
		Colors.Add(FColor(uint8(FMath::RoundToInt(Depth * 255.f)), 0, 0, 255));
		return Remap.Add(G, Verts.Num() - 1);
	};
	for (int32 J = 0; J + 1 < NY; ++J)
	{
		for (int32 I = 0; I + 1 < NX; ++I)
		{
			const int32 GA = J * NX + I, GB = GA + 1, GC = GA + NX, GD = GC + 1;
			// Skip cells well above the water (the terrain hides the surface there anyway).
			if (FMath::Min(FMath::Min(H[GA], H[GB]), FMath::Min(H[GC], H[GD])) > 0.4f)
			{
				continue;
			}
			const int32 A = Vertex(GA), B = Vertex(GB), C = Vertex(GC), D = Vertex(GD);
			Tris.Append({ A, C, B, B, C, D }); // faces up (see BuildTerrain)
		}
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

UInstancedStaticMeshComponent* ALakeWorld::GetBatch(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	const FString Key = FString::Printf(TEXT("%s|%s"), *GetNameSafe(Mesh), *GetNameSafe(Material));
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
	Comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Comp->RegisterComponent();
	Generated.Add(Comp);
	Batches.Add(Key, Comp);
	return Comp;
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
	UHierarchicalInstancedStaticMeshComponent* Bushes = BushMesh ? MakeFoliage(BushMesh, MatLeaves, false, true, 140.f) : nullptr;
	TArray<UHierarchicalInstancedStaticMeshComponent*> Rocks;
	for (UStaticMesh* Rock : RockMeshes)
	{
		Rocks.Add(MakeFoliage(Rock, MatRock, true, true, 160.f));
	}

	// Close-up only: extra leaf clumps and branches that make each tree richer within NearDetailMetres.
	const float NearCull = NearDetailMetres * 0.8f; // MakeFoliage fades out between 0.8x and 1.0x of this
	UHierarchicalInstancedStaticMeshComponent* NearClumps = MakeFoliage(CanopyRoundMesh, MatLeaves, false, false, NearCull);
	UHierarchicalInstancedStaticMeshComponent* NearBranches = CylinderMesh ? MakeFoliage(CylinderMesh, MatBark, false, false, NearCull) : nullptr;
	TArray<FTransform> TrunkT, RoundT, TallT, BushT, ClumpT, BranchT;
	TArray<TArray<FTransform>> RockT;
	RockT.SetNum(Rocks.Num());

	FRandomStream Rng(Seed);
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();

	// Downloaded trees (each tree one mesh: bark + leaves, LODs further away), one instanced component per model.
	// Kinds: 0 leafy meadow tree, 1 pink blossom (twisted tree), 2 pine (in front of the forest wall).
	const bool bNice = NiceLeafy.Num() > 0 && NicePine.Num() > 0 && NiceTwisted.Num() > 0 && MatNiceBark && MatNiceLeaves;
	TMap<UStaticMesh*, TArray<FTransform>> NiceT;
	TArray<FTransform> TrunkCollideT; // invisible trunks so the player and creatures bump into the trees
	int32 NiceCount = 0;
	auto AddNiceTree = [&](const FVector2D& P, int32 Kind, bool bCollide = true)
	{
		const TArray<TObjectPtr<UStaticMesh>>& Pool = Kind == 0 ? NiceLeafy : (Kind == 1 ? NiceTwisted : NicePine);
		UStaticMesh* Mesh = Pool[Rng.RandRange(0, Pool.Num() - 1)];
		// Models are ~7-9 m (leafy, pine) and ~16-19 m (twisted) tall.
		const float Scale = Kind == 0 ? Rng.FRandRange(1.0f, 1.45f) : (Kind == 1 ? Rng.FRandRange(0.5f, 0.65f) : Rng.FRandRange(1.3f, 1.8f));
		const FQuat Yaw = YawQuat(Rng.FRandRange(0.f, 360.f));
		const FVector Base = GroundPoint(P, -0.1f);
		NiceT.FindOrAdd(Mesh).Add(FTransform(Yaw, Base, FVector(Scale)));
		if (bCollide)
		{
			TrunkCollideT.Add(FTransform(Yaw, Base, FVector(0.35f * Scale, 0.35f * Scale, 3.f)));
		}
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
			if (Beyond < -2.f)
			{
				// Open meadow: scattered trees, rocks and bushes like the yard in the video.
				if (InYardReserve(P) || FMath::Abs(S - Terrain.PathOffset(Theta)) < 3.5f)
				{
					continue;
				}
				const float R = Rng.FRand();
				if (S > 7.f && R < 0.035f)
				{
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
				else if (Bushes && R < 0.09f && Beyond > -15.f)
				{
					BushT.Add(FTransform(YawQuat(Rng.FRandRange(0.f, 360.f)), GroundPoint(P, -0.1f), FVector(Rng.FRandRange(1.f, 1.8f))));
				}
			}
			else if (Beyond < Terrain.BoundaryInset - 1.f && S < Width + Terrain.BoundaryInset - 0.5f)
			{
				// Strip between the meadow and the forest wall: a loose row of separate trees and bushes in front of
				// the wall gives it depth (and cover for creatures arriving from the forest).
				const float R = Rng.FRand();
				if (R < 0.18f)
				{
					if (bNice)
					{
						AddNiceTree(P, 2);
					}
					else
					{
						AddTree(P, Rng.FRandRange(10.f, 16.f), Rng.FRandRange(2.8f, 4.f), true);
					}
				}
				else if (Bushes && R < 0.65f)
				{
					BushT.Add(FTransform(YawQuat(Rng.FRandRange(0.f, 360.f)), GroundPoint(P, -0.1f), FVector(Rng.FRandRange(1.4f, 2.4f))));
				}
			}
		}
	}

	// Real 3D trees in the first metres of the fog, close together all the way round (pictures of tree clumps
	// stand behind them, BuildForest). Past the boundary nobody reaches them: no trunk collision.
	if (bNice)
	{
		float Theta = -UE_PI + Rng.FRandRange(0.f, 0.02f);
		while (Theta < UE_PI)
		{
			const float SBound = Terrain.BoundaryDistance(Theta);
			const float D = Rng.FRandRange(FLakeTerrain::FogTreesFrom, FLakeTerrain::FogTreesTo);
			AddNiceTree(Terrain.PointAt(Theta, SBound + D), Rng.FRand() < 0.72f ? 2 : 0, false);
			// Metres -> radians along the ring (its local radius here).
			const float Radius = FMath::Max(Terrain.PointAt(Theta, SBound + D).Size(), 10.f);
			Theta += Rng.FRandRange(FLakeTerrain::FogTreeSpacingMin, FLakeTerrain::FogTreeSpacingMax) / Radius;
		}
	}

	// Big (~1 m) stones (FLakeTerrain::BigStones), with collision like the other rocks: own random stream, so
	// they don't move everything else around.
	if (RockT.Num() > 0)
	{
		FRandomStream StoneRng(Seed + 31);
		for (const FVector2D& P : Terrain.BigStones())
		{
			const float Size = StoneRng.FRandRange(1.1f, 1.4f);
			const FVector Scale(Size * StoneRng.FRandRange(0.9f, 1.15f), Size * StoneRng.FRandRange(0.9f, 1.1f), Size * StoneRng.FRandRange(0.85f, 1.f));
			RockT[StoneRng.RandRange(0, RockT.Num() - 1)].Add(FTransform(YawQuat(StoneRng.FRandRange(0.f, 360.f)), GroundPoint(P, -0.06f * Size), Scale));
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

	// Each downloaded tree is its real 3D model near the camera (and where the sniper points), a picture elsewhere.
	TArray<UInstancedStaticMeshComponent*> ModelLayers, PictureLayers;
	TArray<UTreeImpostorComponent::FTree> Trees;
	TArray<UStaticMesh*> PictureMeshes;
	for (int32 i = 0; i < FTreeImpostorRules::NumPictures; ++i)
	{
		const FString Path = FString::Printf(TEXT("/Game/Lake/Meshes/SM_TreeCard_%d.SM_TreeCard_%d"), i, i);
		PictureMeshes.Add(LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	UMaterialInterface* CardMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_TreeCard.M_TreeCard"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (int32 i = 0; i < PictureMeshes.Num(); ++i)
	{
		UInstancedStaticMeshComponent* Layer = nullptr;
		if (PictureMeshes[i] && CardMat)
		{
			Layer = MakeFoliage(PictureMeshes[i], CardMat, false, false, 0.f);
		}
		PictureLayers.Add(Layer);
	}
	for (TPair<UStaticMesh*, TArray<FTransform>>& Pair : NiceT)
	{
		const bool bPine = NicePine.Contains(Pair.Key);
		const bool bTwisted = NiceTwisted.Contains(Pair.Key);
		UHierarchicalInstancedStaticMeshComponent* Layer = MakeFoliage(Pair.Key, bTwisted && MatNiceBarkTwisted ? MatNiceBarkTwisted.Get() : MatNiceBark.Get(), false, true, 0.f);
		UMaterialInterface* Leaves = bPine ? MatNicePine.Get() : (bTwisted ? MatNiceBlossom.Get() : MatNiceLeaves.Get());
		Layer->SetMaterial(1, Leaves ? Leaves : MatNiceLeaves.Get());
		const int32 Model = ModelLayers.Add(Layer);
		const int32 Picture = FTreeImpostorRules::PictureFor(Pair.Key->GetName());
		// The picture: square, as big as the tree's larger side (like tools/art/tree_cards.py frames it), base at
		// the bottom of the model's bounds.
		const FBox Box = Pair.Key->GetBoundingBox();
		const FVector Size = Box.GetSize();
		const float Extent = FMath::Max(Size.Z, FMath::Max(Size.X, Size.Y)) * 1.02f;
		for (const FTransform& T : Pair.Value)
		{
			const bool bHasPicture = PictureLayers.IsValidIndex(Picture) && PictureLayers[Picture];
			if (!bHasPicture)
			{
				Layer->AddInstance(T); // no picture of this one: always 3D
				continue;
			}
			UTreeImpostorComponent::FTree Tree;
			Tree.Model = Model;
			Tree.Picture = Picture;
			Tree.Transform = T;
			const float S = T.GetScale3D().Z;
			Tree.CardTransform = FTransform(T.GetRotation(), T.GetLocation() + FVector(0, 0, Box.Min.Z * S), FVector(Extent * S / 100.f));
			Trees.Add(Tree);
		}
	}
	if (Trees.Num() > 0)
	{
		UTreeImpostorComponent* Swap = NewObject<UTreeImpostorComponent>(this, NAME_None, RF_Transient);
		Swap->RegisterComponent();
		Generated.Add(Swap);
		Swap->Init(ModelLayers, PictureLayers, MoveTemp(Trees));
		Swap->Update(GetPlayerSpawnTransform().GetLocation() + FVector(0, 0, 170.f), false, FVector::ForwardVector);
		TreeSwap = Swap;
	}
	if (TrunkCollideT.Num() > 0)
	{
		UHierarchicalInstancedStaticMeshComponent* Collide = MakeFoliage(TrunkMesh, MatBark, true, false, 0.f);
		Collide->SetVisibility(false);
		Collide->SetHiddenInGame(true);
		Collide->AddInstances(TrunkCollideT, false, true, false);
	}

	Trunks->AddInstances(TrunkT, false, true, false);
	NearClumps->AddInstances(ClumpT, false, true, false);
	if (NearBranches)
	{
		NearBranches->AddInstances(BranchT, false, true, false);
	}
	Round->AddInstances(RoundT, false, true, false);
	Tall->AddInstances(TallT, false, true, false);
	if (Bushes)
	{
		Bushes->AddInstances(BushT, false, true, false);
	}
	for (int32 i = 0; i < Rocks.Num(); ++i)
	{
		Rocks[i]->AddInstances(RockT[i], false, true, false);
	}
	UE_LOG(LogLakeWorld, Log, TEXT("Vegetation: %d separate trees (%d downloaded models, %d kinds), %d bushes"),
		TrunkT.Num() + NiceCount, NiceCount, NiceT.Num(), BushT.Num());
}

void ALakeWorld::BuildForest()
{
	// Fog round the map (instead of the old wall of forest + hills): see-through fog sheets standing one behind
	// the other past the invisible boundary (FLakeTerrain::FogLayerDistance), the last one solid, so things fade
	// the deeper they stand in the fog and nothing past FogDepth shows. Real 3D trees stand in the first metres
	// (BuildVegetation); behind them, between the sheets, flat pictures of dense clumps of 5 trees facing the lake
	// (T_TreeClumps: 8 pictures rendered from the downloaded tree models by tools/art/tree_clumps.py, repeated).
	// Sheets and cards are procedural meshes in a few sectors round the lake (the renderer skips the ones behind
	// the camera). All the fog sheets share one colour, so the order they are drawn in doesn't matter.
	const int32 Columns = FMath::Max(ForestColumns, 64);
	constexpr int32 Sectors = 8;
	const float FogSolid = FLakeTerrain::FogSolidMetres;
	const float FogTop = FLakeTerrain::FogTopMetres;

	// Ring geometry shared by sheets and cards: column angles and the boundary distance there.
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
	UMaterialInterface* CardMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_TreeClumps.MI_TreeClumps"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!FogMat || !CardMat)
	{
		UE_LOG(LogLakeWorld, Warning, TEXT("Missing M_FogSheet / MI_TreeClumps (run tools/build-content.sh)"));
	}

	// Clump pictures: rows between the sheets, overlapping (each picture's trees fill its middle half), a random
	// picture from the atlas (2 x 4 cells, each 2:1, the trees' base at the bottom edge), never the same one twice
	// in a row.
	constexpr int32 AtlasX = 2, AtlasY = 4;
	static_assert(AtlasX * AtlasY == FLakeTerrain::NumClumpPictures, "T_TreeClumps layout");
	struct FCard { float Theta; float D; float Scale; int32 Picture; };
	TArray<FCard> Cards;
	FRandomStream Rng(Seed + 7);
	for (const float D : FLakeTerrain::ClumpRows)
	{
		float Theta = -UE_PI + Rng.FRandRange(0.f, 0.05f);
		int32 Last = INDEX_NONE;
		while (Theta < UE_PI)
		{
			const float SBound = Terrain.BoundaryDistance(Theta);
			// Metres -> radians along this ring (local radius of the ring at this angle).
			const float Radius = FMath::Max(Terrain.PointAt(Theta, SBound + D).Size(), 10.f);
			int32 Picture = Rng.RandRange(0, FLakeTerrain::NumClumpPictures - 2);
			Picture += Picture >= Last && Last != INDEX_NONE ? 1 : 0;
			Last = Picture;
			Cards.Add({ Theta, D + Rng.FRandRange(-0.25f, 0.25f), Rng.FRandRange(0.85f, 1.1f), Picture });
			Theta += Rng.FRandRange(FLakeTerrain::ClumpSpacingMin, FLakeTerrain::ClumpSpacingMax) / Radius;
		}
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

		// Clump pictures in this sector.
		const float Th0 = Thetas[C0];
		const float Th1 = C1 == Columns ? UE_PI + 1e-3f : Thetas[C1];
		TArray<FVector> CV, CN;
		TArray<FVector2D> CUV;
		TArray<FColor> CC;
		TArray<int32> CT;
		for (const FCard& Card : Cards)
		{
			if (Card.Theta < Th0 || Card.Theta >= Th1)
			{
				continue;
			}
			const FVector2D P = Terrain.PointAt(Card.Theta, Terrain.BoundaryDistance(Card.Theta) + Card.D);
			const FVector2D In = Terrain.InlandNormal(P.X, P.Y);
			const FVector2D Along(-In.Y, In.X);
			const float Half = FLakeTerrain::ClumpCardWidth * Card.Scale * 0.5f;
			const float Tall = FLakeTerrain::ClumpCardHeight * Card.Scale;
			const FVector2D L = P - Along * Half, R = P + Along * Half;
			// Base on the lowest ground under the picture (bumpy forest floor), so no end floats.
			float G = Terrain.Height(P.X, P.Y);
			for (const FVector2D& Q : { L, R, (P + L) * 0.5f, (P + R) * 0.5f })
			{
				G = FMath::Min(G, Terrain.Height(Q.X, Q.Y));
			}
			G -= 0.3f;
			const float U0 = float(Card.Picture % AtlasX) / AtlasX, V0 = float(Card.Picture / AtlasX) / AtlasY;
			const float U1 = U0 + 1.f / AtlasX, V1 = V0 + 1.f / AtlasY;
			const int32 I = CV.Num();
			CV.Append({ FVector(L.X * M, L.Y * M, G * M), FVector(R.X * M, R.Y * M, G * M),
				FVector(L.X * M, L.Y * M, (G + Tall) * M), FVector(R.X * M, R.Y * M, (G + Tall) * M) });
			const FVector N(-In.X, -In.Y, 0.f);
			CN.Append({ N, N, N, N });
			// Picture's left edge on the viewer's left (viewer looks inland, so its left is -Along... see shots).
			CUV.Append({ FVector2D(U0, V1), FVector2D(U1, V1), FVector2D(U0, V0), FVector2D(U1, V0) });
			// Slight per-picture brightness variation.
			const uint8 Shade = uint8(200 + Rng.RandRange(0, 55));
			CC.Append({ FColor(Shade, Shade, Shade, 255), FColor(Shade, Shade, Shade, 255), FColor(Shade, Shade, Shade, 255), FColor(Shade, Shade, Shade, 255) });
			CT.Append({ I, I + 1, I + 2, I + 2, I + 1, I + 3 });
		}
		if (CardMat && CT.Num() > 0)
		{
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			Mesh->SetupAttachment(Root);
			Mesh->SetMobility(EComponentMobility::Static);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCastShadow(false);
			Mesh->CreateMeshSection(0, CV, CT, CN, CUV, CC, TArray<FProcMeshTangent>(), false);
			Mesh->SetMaterial(0, CardMat);
			Mesh->RegisterComponent();
			Generated.Add(Mesh);
		}
	}
	UE_LOG(LogLakeWorld, Log, TEXT("Fog forest: %d fog layers (%d triangles), %d tree-clump pictures"), FLakeTerrain::NumFogLayers, SheetTris, Cards.Num());
}

bool ALakeWorld::IsGrassSpot(const FVector2D& P) const
{
	float Theta = 0.f;
	const float S = Terrain.ShoreDistance(P.X, P.Y, &Theta);
	// Cheap rejects first: water/shore gravel, and beyond the forest wall.
	if (S < 3.f || S > Terrain.BoundaryDistance(Theta) + 1.f)
	{
		return false;
	}
	const FLinearColor W = Terrain.SurfaceWeights(P.X, P.Y);
	if (W.R > 0.3f || W.B > 0.5f)
	{
		return false; // gravel, footpaths, forest floor
	}
	const FLakeTerrain::FFrame Yard = Terrain.YardFrame();
	const FVector2D House = FLakeTerrain::HouseLocal();
	const FVector2D L = Yard.ToLocal(P);
	return !(FMath::Abs(L.X - House.X) < FLakeTerrain::HouseWidth * 0.5f + 0.6f && L.Y > House.Y - 0.6f && L.Y < House.Y + FLakeTerrain::HouseDepth + 0.6f);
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
	AimGrass = nullptr;
	FarGrass = nullptr;
	if (GrassMeshes.Num() == 0)
	{
		return;
	}
	TArray<UStaticMesh*> Meshes;
	for (UStaticMesh* Mesh : GrassMeshes)
	{
		Meshes.Add(Mesh);
	}
	auto Make = [this](const TArray<UStaticMesh*>& InMeshes, UMaterialInterface* Mat, const FGrassPatchSpec& Spec, EGrassPatchMode Mode, uint32 Salt)
	{
		UGrassRingComponent* Ring = NewObject<UGrassRingComponent>(this, NAME_None, RF_Transient);
		Ring->RegisterComponent();
		const int32 Variants = InMeshes.Num();
		Ring->Init(Root, InMeshes, Mat, [this, Spec, Variants, Salt](const FIntPoint& Cell, TArray<FGrassCandidate>& Out) { GenerateGrassCell(Cell, Spec, Variants, Salt, Out); }, Spec, Mode);
		Generated.Add(Ring);
		for (UInstancedStaticMeshComponent* L : Ring->GetLayers())
		{
			Generated.Add(L);
		}
		return Ring;
	};
	// Dense 3D tufts round the camera, the same where the sniper rifle points, flat 2D grass in a wide ring further out.
	GrassRing = Make(Meshes, MatGrass, FGrassRingRules::Spec(), EGrassPatchMode::Camera, 0);
	AimGrass = Make(Meshes, MatGrass, FGrassRingRules::Spec(), EGrassPatchMode::Aim, 0);
	if (GrassCardMesh && MatGrassFar)
	{
		FarGrass = Make({ GrassCardMesh.Get() }, MatGrassFar, FGrassFarRules::Spec(), EGrassPatchMode::Camera, 101);
	}
	// Start around the player's spawn (the patches then follow the camera in game).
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

	// White hydrangea bushes beside the tank.
	if (BushMesh)
	{
		// Hydrangeas: leafy green bushes covered in round white flower heads.
		UHierarchicalInstancedStaticMeshComponent* Leaves = MakeFoliage(BushMesh, MatLeaves, false, true, 0.f);
		UHierarchicalInstancedStaticMeshComponent* Flowers = MakeFoliage(BushMesh, MatHydrangea, false, false, 0.f);
		const FVector3f Spots[] = { { -7.5f, 7.0f, 1.0f }, { -7.9f, 8.8f, 1.15f }, { -7.1f, 10.1f, 0.95f }, { -8.4f, 5.9f, 0.9f }, { -10.6f, 9.9f, 0.85f } };
		TArray<FTransform> LeafT, FlowerT;
		FRandomStream FlowerRng(Seed + 3);
		for (const FVector3f& S : Spots)
		{
			const FVector2D XY = Yard.ToWorld(S.X, S.Y);
			const FVector Base = GroundPoint(XY, -0.05f);
			LeafT.Add(FTransform(YawQuat(S.X * 77.f), Base, FVector(S.Z)));
			for (int32 i = 0; i < 9; ++i)
			{
				// Points on the upper part of the bush (bush is ~1 m wide, ~0.75 m tall at scale 1).
				const float A = FlowerRng.FRandRange(0.f, UE_TWO_PI);
				const float Up = FlowerRng.FRandRange(0.25f, 1.f);
				const FVector Dir(FMath::Cos(A) * (1.f - Up * 0.6f), FMath::Sin(A) * (1.f - Up * 0.6f), Up);
				const FVector Pos = Base + FVector(0, 0, 35.f * S.Z) + Dir.GetSafeNormal() * FVector(48.f, 48.f, 38.f) * S.Z;
				FlowerT.Add(FTransform(YawQuat(FlowerRng.FRandRange(0.f, 360.f)), Pos, FVector(FlowerRng.FRandRange(0.22f, 0.3f) * S.Z)));
			}
		}
		Leaves->AddInstances(LeafT, false, true, false);
		Flowers->AddInstances(FlowerT, false, true, false);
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
	}
}

// ------------------------------------------------------------------ pier & boundary

void ALakeWorld::BuildPier()
{
	// A small wooden pier further along the shore (not in the video; made up).
	const float Theta = Terrain.YardAngle + 0.75f;
	const FVector2D Shore = Terrain.ShorePoint(Theta);
	const FVector2D In = Terrain.InlandNormal(Shore.X, Shore.Y);
	const FVector2D Along(In.Y, -In.X);
	const FQuat Rot = YawQuat(FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)));
	const float DeckZ = 0.45f;
	const float Start = 3.f;   // inland end
	const float Length = 18.f; // towards the water
	for (float D = 0.f; D < Length; D += 0.24f)
	{
		const FVector2D P = Shore + In * (Start - D);
		AddBox(MatWood, GetActorLocation() + FVector(P.X * M, P.Y * M, DeckZ * M), FVector(20, 200, 5), Rot);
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

void ALakeWorld::BuildSky()
{
	UMaterialInterface* SkyMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Sky.M_Sky"), nullptr, LOAD_NoWarn | LOAD_Quiet);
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
