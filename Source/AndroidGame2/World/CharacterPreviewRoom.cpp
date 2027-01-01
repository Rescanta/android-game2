#include "World/CharacterPreviewRoom.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/CharacterFigure.h"
#include "Player/WeaponModels.h"
#include "World/LakeWorld.h"
#include "World/ShopRoomRules.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace
{
	/** High above every map and 500 m clear of AShopRoom (0, 0, 200000). */
	const FVector StudioPlace(0.f, 50000.f, 200000.f);
	constexpr float FullDepthCm = 405.f;
	constexpr float CloseDepthCm = 200.f;
	constexpr float FullFloorZCm = -92.f;
	constexpr float CloseFloorZCm = -148.f;

	UMaterialInterface* LoadStudioMat(const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

ACharacterPreviewRoom::ACharacterPreviewRoom()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

ACharacterPreviewRoom* ACharacterPreviewRoom::Find(const UWorld* World)
{
	TActorIterator<ACharacterPreviewRoom> It(const_cast<UWorld*>(World));
	return It ? *It : nullptr;
}

ACharacterPreviewRoom* ACharacterPreviewRoom::FindOrMake(UWorld* World)
{
	if (ACharacterPreviewRoom* Room = Find(World))
	{
		return Room;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACharacterPreviewRoom* Room = World->SpawnActor<ACharacterPreviewRoom>(StaticClass(), StudioPlace, FRotator::ZeroRotator, P);
	if (Room)
	{
		Room->Build();
	}
	return Room;
}

float ACharacterPreviewRoom::CmPerUnit(float Depth) const
{
	return 2.f * Depth * FMath::Tan(FMath::DegreesToRadians(VerticalFov * 0.5f)) / ShopRoomRules::ScreenUnits;
}

void ACharacterPreviewRoom::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	if (UMaterialInterface* Plaster = LoadStudioMat(TEXT("MI_Plaster")))
	{
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Plaster, this);
		D->SetVectorParameterValue(TEXT("TintA"), FLinearColor(0.032f, 0.048f, 0.072f, 1.f));
		D->SetVectorParameterValue(TEXT("TintB"), FLinearColor(0.025f, 0.038f, 0.058f, 1.f));
		WallMaterial = D;
	}
	if (UMaterialInterface* Metal = LoadStudioMat(TEXT("MI_GunMetal")))
	{
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Metal, this);
		D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.08f, 0.10f, 0.14f, 1.f));
		D->SetScalarParameterValue(TEXT("Metallic"), 0.35f);
		D->SetScalarParameterValue(TEXT("Roughness"), 0.48f);
		D->SetScalarParameterValue(TEXT("Glow"), 0.16f);
		PedestalMaterial = D;

		// Subtle warm brass outer rim band (lit metal, never blown-out emissive!)
		UMaterialInstanceDynamic* R = UMaterialInstanceDynamic::Create(Metal, this);
		R->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.42f, 0.28f, 0.06f, 1.f));
		R->SetScalarParameterValue(TEXT("Metallic"), 0.55f);
		R->SetScalarParameterValue(TEXT("Roughness"), 0.35f);
		R->SetScalarParameterValue(TEXT("Glow"), 0.26f);
		RingMaterial = R;
	}

	auto AddProp = [&](USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm)
	{
		if (!Mesh)
		{
			return;
		}
		UStaticMeshComponent* C = WeaponModels::AddPart(this, Parent, Mesh, Mat, Loc, SizeCm);
		C->SetLightingChannels(false, true, false);
		Scenery.Add(C);
	};

	// Wide studio backdrop wall & dark floor behind the turntable (covers all aspect ratios & zoom levels).
	AddProp(Root, Cube, WallMaterial, FVector(560.f, 0.f, 0.f), FVector(20.f, 1600.f, 900.f));

	Turntable = NewObject<USceneComponent>(this, TEXT("Turntable"));
	Turntable->SetupAttachment(Root);
	Turntable->RegisterComponent();

	// Sleek dark metallic turntable disc (top at Z=0 under boots) + thin recessed warm-brass outer edge rim.
	AddProp(Turntable, Cyl, PedestalMaterial, FVector(0.f, 0.f, -5.f), FVector(104.f, 104.f, 10.f));
	AddProp(Turntable, Cyl, RingMaterial, FVector(0.f, 0.f, -2.6f), FVector(107.f, 107.f, 2.4f));

	Figure = NewObject<UCharacterFigureComponent>(this, TEXT("PreviewFigure"));
	Figure->SetupAttachment(Turntable);
	Figure->RegisterComponent();
	Figure->Build(/*bOwnerNoSee=*/false, /*bStudioChannel1=*/true, /*bCastShadow=*/false);
	Figure->ApplyLook(FCharacterLook::Get());
	Figure->SetHeldWeapon(EWeapon::Pistol);

	// Studio key light in channel 1 from front-left-above, shining onto the character's face & front.
	UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(this);
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetRelativeRotation(FRotator(-26.f, 22.f, 0.f));
	Light->SetIntensity(5.8f);
	Light->SetLightColor(FLinearColor(1.f, 0.97f, 0.94f));
	Light->SetAtmosphereSunLight(false);
	Light->SetCastShadows(false);
	Light->SetLightingChannels(false, true, false);
	Light->ForwardShadingPriority = -1;
	Light->RegisterComponent();

	UpdateFraming(0.f, true);
	SetActorHiddenInGame(true);
}

void ACharacterPreviewRoom::UpdateFraming(float DeltaSeconds, bool bSnap)
{
	const float TargetDepth = bCloseUp ? CloseDepthCm : FullDepthCm;
	const float TargetFloorZ = bCloseUp ? CloseFloorZCm : FullFloorZCm;
	const float TargetOffsetY = (StageCenterX - ScreenWidth * 0.5f) * CmPerUnit(TargetDepth);
	if (bSnap)
	{
		CurDepth = TargetDepth;
		CurFloorZ = TargetFloorZ;
		CurOffsetY = TargetOffsetY;
	}
	else
	{
		const float Rate = 10.f;
		CurDepth = FMath::FInterpTo(CurDepth, TargetDepth, DeltaSeconds, Rate);
		CurFloorZ = FMath::FInterpTo(CurFloorZ, TargetFloorZ, DeltaSeconds, Rate);
		CurOffsetY = FMath::FInterpTo(CurOffsetY, TargetOffsetY, DeltaSeconds, Rate);
	}
	if (Turntable)
	{
		Turntable->SetRelativeLocation(FVector(CurDepth, CurOffsetY, CurFloorZ));
	}
	if (Figure)
	{
		Figure->SetRelativeRotation(FRotator(0.f, TurnYaw, 0.f));
	}
}

void ACharacterPreviewRoom::Prepare(float ScreenWidthUnits, float StageCenterXUnits)
{
	const bool bChanged = !FMath::IsNearlyEqual(ScreenWidth, ScreenWidthUnits, 0.5f)
		|| !FMath::IsNearlyEqual(StageCenterX, StageCenterXUnits, 0.5f);
	ScreenWidth = ScreenWidthUnits;
	StageCenterX = StageCenterXUnits;
	if (bChanged)
	{
		UpdateFraming(0.f, !bOpen);
	}
}

bool ACharacterPreviewRoom::IsDrawable() const
{
	if (!bOpen || Scenery.Num() == 0 || !Figure || !Figure->IsBuilt())
	{
		return false;
	}
	for (const UStaticMeshComponent* C : Scenery)
	{
		if (C && !C->GetSceneProxy())
		{
			return false;
		}
	}
	TArray<UPrimitiveComponent*> FigPrims;
	Figure->GetAllPrimitives(FigPrims);
	if (FigPrims.Num() == 0)
	{
		return false;
	}
	for (const UPrimitiveComponent* P : FigPrims)
	{
		if (P && P->IsVisible() && !P->GetSceneProxy())
		{
			return false;
		}
	}
#if WITH_EDITOR
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
	{
		return false;
	}
#endif
	return true;
}

void ACharacterPreviewRoom::Open(float ScreenWidthUnits, float StageCenterXUnits)
{
	Prepare(ScreenWidthUnits, StageCenterXUnits);
	if (bOpen)
	{
		return;
	}
	bOpen = true;
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
	if (Figure)
	{
		Figure->ApplyLook(FCharacterLook::Get());
	}
	UpdateFraming(0.f, true);
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		if (UExponentialHeightFogComponent* Fog = Lake->FindComponentByClass<UExponentialHeightFogComponent>())
		{
			Fog->SetVisibility(false);
		}
		if (USkyLightComponent* Sky = Lake->FindComponentByClass<USkyLightComponent>())
		{
			SkyIntensity = Sky->Intensity;
			Sky->SetIntensity(0.f);
		}
	}
}

void ACharacterPreviewRoom::Close()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		if (UExponentialHeightFogComponent* Fog = Lake->FindComponentByClass<UExponentialHeightFogComponent>())
		{
			Fog->SetVisibility(true);
		}
		if (USkyLightComponent* Sky = Lake->FindComponentByClass<USkyLightComponent>(); Sky && Sky->Intensity == 0.f)
		{
			Sky->SetIntensity(SkyIntensity);
		}
	}
}

void ACharacterPreviewRoom::GetView(FMinimalViewInfo& Out) const
{
	Out.Location = GetActorLocation();
	Out.Rotation = GetActorRotation();
	const float TanHalfV = FMath::Tan(FMath::DegreesToRadians(VerticalFov * 0.5f));
	Out.FOV = FMath::RadiansToDegrees(2.f * FMath::Atan(TanHalfV * ScreenWidth / ShopRoomRules::ScreenUnits));
	Out.DesiredFOV = Out.FOV;
	Out.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
	Out.bConstrainAspectRatio = false;
	Out.ProjectionMode = ECameraProjectionMode::Perspective;
	Out.PostProcessBlendWeight = 1.f;
	FPostProcessSettings& PP = Out.PostProcessSettings;
	PP.bOverride_AutoExposureMinBrightness = PP.bOverride_AutoExposureMaxBrightness = true;
	PP.AutoExposureMinBrightness = PP.AutoExposureMaxBrightness = ALakeWorld::NightExposure();
}

void ACharacterPreviewRoom::SetLook(const FCharacterLook& Look)
{
	if (Figure)
	{
		Figure->ApplyLook(Look);
	}
}

void ACharacterPreviewRoom::SetPreviewWeapon(EWeapon Weapon)
{
	if (Figure)
	{
		Figure->SetHeldWeapon(Weapon);
	}
}

void ACharacterPreviewRoom::SetCloseUp(bool bInCloseUp, bool bSnap)
{
	bCloseUp = bInCloseUp;
	if (bSnap)
	{
		UpdateFraming(0.f, true);
	}
}

void ACharacterPreviewRoom::AddTurnYaw(float DeltaDeg)
{
	TurnYaw = FRotator::NormalizeAxis(TurnYaw + DeltaDeg);
	if (Figure)
	{
		Figure->SetRelativeRotation(FRotator(0.f, TurnYaw, 0.f));
	}
}

void ACharacterPreviewRoom::SetTurnYaw(float YawDeg)
{
	TurnYaw = FRotator::NormalizeAxis(YawDeg);
	if (Figure)
	{
		Figure->SetRelativeRotation(FRotator(0.f, TurnYaw, 0.f));
	}
}

void ACharacterPreviewRoom::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateFraming(DeltaSeconds, false);
	if (Figure)
	{
		Figure->UpdateAnimation(DeltaSeconds, 0.f, false, false, /*bInStudio=*/true);
	}
}
