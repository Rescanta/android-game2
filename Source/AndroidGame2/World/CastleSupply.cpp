#include "World/CastleSupply.h"

#include "Components/StaticMeshComponent.h"
#include "Enemy/EnemyBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/WeaponModels.h"

using GrandSurvival::ESupply;

ACastleSupply::ACastleSupply()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FLinearColor ACastleSupply::Colour(ESupply Kind)
{
	switch (Kind)
	{
	case ESupply::Ammo: return FLinearColor(0.25f, 0.6f, 1.f);
	case ESupply::Food: return FLinearColor(0.25f, 1.f, 0.35f);
	case ESupply::Grenades: return FLinearColor(1.f, 0.45f, 0.1f);
	case ESupply::Gold: return FLinearColor(1.f, 0.78f, 0.15f);
	case ESupply::Fury: return FLinearColor(1.f, 0.08f, 0.05f);
	default: return FLinearColor(0.9f, 0.9f, 0.95f);
	}
}

void ACastleSupply::Setup(ESupply InKind, bool bInDropped)
{
	Kind = InKind;
	bDropped = bInDropped;
	Build();
}

void ACastleSupply::Build()
{
	const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	if (!Kit.IsValid())
	{
		return;
	}
	auto Glowing = [this](const FLinearColor& C) -> UMaterialInterface*
	{
		UMaterialInterface* Base = AEnemyBase::LakeMaterial(TEXT("M_Emissive"));
		if (!Base)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), C);
		return M;
	};
	const FLinearColor C = Colour(Kind);
	UMaterialInterface* Light = Glowing(C * 1.8f);
	auto Add = [&](USceneComponent* To, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& At, const FVector& Size, const FRotator& Rot = FRotator::ZeroRotator)
	{
		return WeaponModels::AddPart(this, To, Mesh, Mat, At, Size, Rot);
	};
	auto Hang = [&](const FVector& At, const FRotator& Rot, float Scale)
	{
		USceneComponent* S = NewObject<USceneComponent>(this);
		S->SetupAttachment(Contents);
		S->SetRelativeLocationAndRotation(At, Rot);
		S->SetRelativeScale3D(FVector(Scale));
		S->RegisterComponent();
		return S;
	};
	if (!bDropped)
	{
		Add(GetRootComponent(), Kit.Cyl, Kit.Black, FVector(0, 0, 2), FVector(120, 120, 5));
	}
	Rim = Add(GetRootComponent(), Kit.Cyl, Light, FVector(0, 0, 1.5f), FVector(134, 134, 3));

	Contents = NewObject<USceneComponent>(this);
	Contents->SetupAttachment(GetRootComponent());
	Contents->RegisterComponent();
	// The beam: thin, up to a man's height, so it is seen across a hall and past a pillar.
	Add(Contents, Kit.Cyl, Light, FVector(0, 0, 95), FVector(5, 5, 190));

	switch (Kind)
	{
	case ESupply::Ammo:
	{
		// An open box, full of cartridges.
		Add(Contents, Kit.Cube, Kit.OliveMetal, FVector(0, 0, 32), FVector(72, 46, 34));
		Add(Contents, Kit.Cube, Kit.Black, FVector(0, 0, 49.5f), FVector(64, 38, 1.5f));
		Add(Contents, Kit.Cube, Kit.OliveMetal, FVector(0, -30, 62), FVector(72, 4, 34), FRotator(0, 0, 18));
		Add(Contents, Kit.Cube, Light, FVector(0, 23.5f, 34), FVector(40, 1, 9)); // a stripe to know it by
		for (int32 i = 0; i < 10; ++i)
		{
			const FVector At(-24.f + (i % 5) * 12.f, i < 5 ? -8.f : 8.f, 54);
			Add(Contents, Kit.Cyl, Kit.Brass, At, FVector(8, 8, 16));
			Add(Contents, Kit.Cone, Kit.Copper, At + FVector(0, 0, 12), FVector(8, 8, 9));
		}
		break;
	}
	case ESupply::Food:
	{
		Add(Contents, Kit.Cyl, Kit.Wood, FVector(0, 0, 26), FVector(74, 74, 5));
		WeaponModels::Build(this, Hang(FVector(-8, -9, 44), FRotator(0, 25, 90), 2.3f), EWeapon::Thighs, Kit);
		WeaponModels::Build(this, Hang(FVector(8, 12, 44), FRotator(0, 200, 90), 2.3f), EWeapon::Thighs, Kit);
		break;
	}
	case ESupply::Grenades:
		WeaponModels::Build(this, Hang(FVector(0, -16, 44), FRotator(0, 0, 12), 3.f), EWeapon::Grenade, Kit);
		WeaponModels::Build(this, Hang(FVector(0, 16, 44), FRotator(0, 180, 12), 3.f), EWeapon::Grenade, Kit);
		break;
	case ESupply::Gold:
	{
		UMaterialInterface* Gold = Glowing(FLinearColor(1.5f, 0.95f, 0.12f));
		UMaterialInterface* Shine = Glowing(FLinearColor(2.8f, 2.f, 0.5f));
		Add(Contents, Kit.Cone, Gold, FVector(0, 0, 25), FVector(84, 84, 40));
		for (int32 i = 0; i < 16; ++i)
		{
			const float A = i * 2.4f, R = 8.f + i * 2.1f;
			Add(Contents, Kit.Cyl, i % 3 ? Gold : Shine, FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 46.f - i * 2.3f), FVector(17, 17, 3.5f), FRotator(20.f + i * 13.f, i * 47.f, i * 9.f));
		}
		break;
	}
	case ESupply::Fury:
	default:
	{
		UMaterialInterface* Hot = Glowing(FLinearColor(6.f, 1.4f, 0.2f));
		UMaterialInterface* Red = Glowing(FLinearColor(3.f, 0.08f, 0.04f));
		Add(Contents, Kit.Sphere, Red, FVector(0, 0, 60), FVector(46, 46, 46));
		Add(Contents, Kit.Cone, Red, FVector(0, 0, 92), FVector(34, 34, 40));
		Add(Contents, Kit.Sphere, Hot, FVector(0, 0, 58), FVector(30, 50, 30));
		Add(Contents, Kit.Sphere, Hot, FVector(0, 0, 58), FVector(50, 30, 30));
		for (int32 i = 0; i < 5; ++i)
		{
			const float A = UE_TWO_PI * i / 5.f;
			Add(Contents, Kit.Cone, i % 2 ? Hot : Red, FVector(FMath::Cos(A) * 20.f, FMath::Sin(A) * 20.f, 78), FVector(14, 14, 34), FRotator(-14.f * FMath::Cos(A), 0, 14.f * FMath::Sin(A)));
		}
		break;
	}
	}
}

void ACastleSupply::SetThere(bool bNow)
{
	bThere = bNow;
	if (Contents)
	{
		Contents->SetVisibility(bNow, true);
	}
	if (Rim)
	{
		Rim->SetVisibility(bNow);
	}
}

void ACastleSupply::SetShown(bool bNow)
{
	if (IsHidden() == bNow)
	{
		SetActorHiddenInGame(!bNow);
	}
}

void ACastleSupply::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (TimeLeft > 0.f && (TimeLeft -= DeltaSeconds) <= 0.f)
	{
		Destroy();
		return;
	}
	if (!Contents || !bThere || IsHidden())
	{
		return;
	}
	Contents->SetRelativeLocation(FVector(0, 0, FMath::Sin(Age * 2.2f) * 4.f));
	Contents->SetRelativeRotation(FRotator(0, Age * 45.f, 0));
	if (TimeLeft > 0.f && TimeLeft < 6.f)
	{
		const bool bOn = FMath::Fmod(TimeLeft, 0.4f) < 0.25f;
		Contents->SetVisibility(bOn, true);
	}
}
