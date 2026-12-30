// The rooms' torch light (World/BakedLight.h): which box of the map has it, what wears it, the burning torches themselves.

#include "World/LakeWorld.h"

#include "Components/DirectionalLightComponent.h"
#include "Containers/Ticker.h"
#include "Engine/VolumeTexture.h"
#include "HAL/PlatformMisc.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "World/CastleTorches.h"
#include "World/GrandCastleLayout.h"

DEFINE_LOG_CATEGORY_STATIC(LogTorchlight, Log, All);

const FLinearColor ALakeWorld::BakedTorchColor(1.f, 0.66f, 0.34f);

void ALakeWorld::UseBakedLight(const FString& Name, const FVector& CornerM, const FVector& SizeM, const FVector& CellM, float Gain, float YawDegrees)
{
	BakedLight = FBakedLight();
	BakedLight.Name = Name;
	BakedLight.Gain = Gain;
	FParse::Value(FCommandLine::Get(), TEXT("bakedgain="), BakedLight.Gain); // to try out
	BakedLight.Grid.Corner = GetActorLocation() + CornerM * 100.;
	BakedLight.Grid.YawDegrees = YawDegrees;
	BakedLight.Grid.CellCm = CellM * 100.;
	BakedLight.Grid.Cells = FIntVector(FMath::CeilToInt32(SizeM.X / CellM.X - 0.01), FMath::CeilToInt32(SizeM.Y / CellM.Y - 0.01), FMath::CeilToInt32(SizeM.Z / CellM.Z - 0.01));
	// Only the Grand Castle looks the light up again while playing (UpdateMoversLight).
	BakedLightTexture = BakedLight.Load() ? BakedLight.MakeTexture(Terrain.bGrandCastle) : nullptr;
}

UMaterialInstanceDynamic* ALakeWorld::Torchlit(UMaterialInterface* Mat, const FString& NewName)
{
	if (!Mat)
	{
		return nullptr;
	}
	// An instance made while the game runs can't be the parent of another one: a second one like it instead.
	UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(Mat);
	UMaterialInterface* const Own = Dynamic ? Dynamic->Parent.Get() : Mat;
	UMaterialInterface* Base = Own;
	if (BakedLightTexture)
	{
		const FString Name = Own->GetName().EndsWith(TEXT("_Baked")) ? Own->GetName() : Own->GetName() + TEXT("_Baked"); // (torchlit already)
		if (UMaterialInterface* Found = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Base = Found;
		}
		else
		{
			UE_LOG(LogTorchlight, Warning, TEXT("%s has no _Baked version (build_content.py BAKED): it stays dark in the rooms"), *Own->GetName());
		}
	}
	UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Base, this, *NewName);
	if (Dynamic)
	{
		Made->CopyParameterOverrides(Dynamic);
	}
	if (BakedLightTexture && Base->GetName().EndsWith(TEXT("_Baked")))
	{
		BakedLight.Apply(*Made, BakedLightTexture);
		Made->SetVectorParameterValue(TEXT("BakedColor"), BakedTorchColor);
	}
	return Made;
}

UCastleFlameComponent* ALakeWorld::GetFlames()
{
	if (!TorchFlames)
	{
		TorchFlames = NewObject<UCastleFlameComponent>(this, NAME_None, RF_Transient);
		TorchFlames->SetupAttachment(Root);
		TorchFlames->RegisterComponent();
		Generated.Add(TorchFlames);
	}
	return TorchFlames;
}

void ALakeWorld::AddTorchFire(const FVector& AtM, const FVector& LightM, float Power, float WidthCm, float HeightCm)
{
	UCastleFlameComponent::FFlameEmitter E;
	E.WorldPos = GetActorLocation() + AtM * 100.;
	E.WidthCm = WidthCm;
	E.HeightCm = HeightCm;
	E.Phase = float(GetFlames()->NumFlames()) * 1.73f;
	E.Hot = 0.92f;
	E.Strength = 1.5f;
	GetFlames()->AddFlame(E);
	if (Power > 0.f)
	{
		BakedLight.Emitters.Add({ GetActorLocation() + LightM * 100., Power, 1400.f });
	}
}

void ALakeWorld::UpdateMoversLight(const FVector& Eye, float DeltaSeconds)
{
	if (!Terrain.bGrandCastle || !BakedLight.IsLoaded())
	{
		return;
	}
	UDirectionalLightComponent* Light = FindComponentByClass<UDirectionalLightComponent>();
	if (!Light)
	{
		return;
	}
	const float LocalEyeZ = float((Eye.Z - GetActorLocation().Z) / 100.0);
	// On Floor 5 (where the 4 stairwell hatches open straight to the sky), smoothly transition the sky/sun toward
	// crisp golden-hour sunlight so both looking up through a hatch and walking out onto the Rooftop look vibrant!
	const float Floor5Z = GrandCastleLayout::FloorZ(GrandCastleLayout::NumFloors - 1);
	const float RoofT = (LocalEyeZ >= Floor5Z - 0.5f)
		? FMath::Max(0.75f, FMath::Clamp((LocalEyeZ - (GrandCastleLayout::RoofZ - 3.3f)) / 2.8f, 0.f, 1.f))
		: 0.f;

	const FBakedLight::FSample Here = BakedLight.At(Eye);
	const float SideLight = Here.From.Size();
	const FVector3f TorchFrom = SideLight > 0.05f ? Here.From / SideLight : FVector3f(0.f, 0.f, 1.f);
	// (A lamp gives a surface facing it intensity / pi.)
	const float TorchBright = UE_PI * Here.All * (1.f + SideLight);

	const FVector3f RoofSunFrom = FVector3f(-FRotator(-15.f, 38.f, 0.f).Vector()).GetSafeNormal();
	constexpr float RoofSunBright = 1.25f;
	const FLinearColor RoofSunColor(1.f, 0.82f, 0.56f);

	const float TargetBright = FMath::Lerp(TorchBright, RoofSunBright, RoofT);
	const FVector3f TargetFrom = FMath::Lerp(TorchFrom, RoofSunFrom, RoofT).GetSafeNormal(UE_SMALL_NUMBER, FVector3f(0.f, 0.f, 1.f));
	const FLinearColor TargetColor = FLinearColor::LerpUsingHSV(BakedTorchColor, RoofSunColor, RoofT);

	const bool bSnap = MoversLight < 0.f || DeltaSeconds <= 0.f || FVector::DistSquared(Eye, LastMoversEye) > 400.f * 400.f;
	const float K = bSnap ? 1.f : 1.f - FMath::Exp(-5.f * DeltaSeconds);
	const float NewLight = FMath::Lerp(FMath::Max(MoversLight, 0.f), TargetBright, K);
	const FVector3f NewFrom = FMath::Lerp(MoversFrom, TargetFrom, K).GetSafeNormal(UE_SMALL_NUMBER, FVector3f(0.f, 0.f, 1.f));
	if (bSnap || FMath::Abs(NewLight - Light->Intensity) > 0.02f * FMath::Max(NewLight, 0.05f))
	{
		Light->SetIntensity(NewLight);
	}
	if (bSnap || FVector::DotProduct(-Light->GetForwardVector(), FVector(NewFrom)) < 0.9995)
	{
		Light->SetWorldRotation((-FVector(NewFrom)).Rotation());
	}
	Light->SetLightColor(TargetColor);
	MoversLight = NewLight;
	MoversFrom = NewFrom;
	LastMoversEye = Eye;
}

void ALakeWorld::BakeLightIfAsked()
{
#if !UE_BUILD_SHIPPING
	if (!BakedLight.IsUsed() || !FParse::Param(FCommandLine::Get(), TEXT("bakelight")))
	{
		return;
	}
	// A few seconds in: by then everything built can be hit by the light's rays.
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		BakedLight.Bake(*GetWorld());
		const bool bSaved = BakedLight.Save(BakedLight.MakeKey(*this));
		UE_LOG(LogTorchlight, Display, TEXT("Baked light %s: %s"), bSaved ? TEXT("saved") : TEXT("NOT SAVED"), *FBakedLight::FilePath(BakedLight.Name));
		FPlatformMisc::RequestExit(false);
		return false;
	}), 5.f);
#endif
}
