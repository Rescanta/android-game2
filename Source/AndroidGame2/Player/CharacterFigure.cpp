#include "Player/CharacterFigure.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Game/DayCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "StaticMeshResources.h"
#include "World/LakeWorld.h"

namespace
{
	// Joint dimensions in cm (keep in step with tools/art/character.py!).
	constexpr float ZPelvisCm = 88.f;
	constexpr float HipYCm = 9.4f;
	constexpr float ThighLenCm = 41.f;
	constexpr float ShoulderZCm = 138.f;
	constexpr float ShoulderYCm = 19.8f;
	constexpr float UpperArmLenCm = 28.f;
	constexpr float ForearmLenCm = 27.f;
	constexpr float NeckZCm = 146.5f;

	UStaticMesh* LoadCharMesh(const FString& Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Character/Meshes/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	UTexture2D* LoadCharTex(const FString& Name)
	{
		return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Character/Textures/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	UMaterialInterface* LoadCharMat(const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Character/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	int32 MeshTriangles(const UStaticMeshComponent* Comp)
	{
		if (!Comp || !Comp->IsVisible())
		{
			return 0;
		}
		const UStaticMesh* SM = Comp->GetStaticMesh();
		if (!SM || !SM->GetRenderData() || SM->GetRenderData()->LODResources.Num() == 0)
		{
			return 0;
		}
		return SM->GetRenderData()->LODResources[0].GetNumTriangles();
	}

	struct FWeaponPose
	{
		FVector AnchorLoc;
		FRotator AnchorRot;
		float Scale;
		FVector RightGripLocal;
		FVector LeftGripLocal;
		bool bLeftHoldsWeapon;
		FVector LeftGuardPelvis;
	};

	FWeaponPose PoseFor(EWeapon Weapon)
	{
		switch (LooksLike(Weapon))
		{
		case EWeapon::Pistol:
			return { FVector(34.f, 2.f, 126.f), FRotator(0.f, 0.f, 0.f), 1.35f,
				FVector(-1.5f, 0.f, -5.5f), FVector(-1.5f, -2.0f, -6.2f), true, FVector::ZeroVector };
		case EWeapon::Shotgun:
			return { FVector(27.f, 8.f, 126.f), FRotator(0.f, -14.f, 0.f), 1.35f,
				FVector(-6.0f, 0.f, -4.0f), FVector(13.0f, 0.f, -1.0f), true, FVector::ZeroVector };
		case EWeapon::WallGun:
			return { FVector(20.f, 8.f, 123.f), FRotator(0.f, -16.f, 0.f), 1.05f,
				FVector(-1.0f, 0.f, -6.5f), FVector(24.0f, 0.f, -5.5f), true, FVector::ZeroVector };
		case EWeapon::Knife:
			// Right fist closed round knife handle, left arm hanging naturally down by the left thigh!
			return { FVector(25.f, 16.f, 114.f), FRotator(12.f, -14.f, 0.f), 1.35f,
				FVector(0.f, 0.f, 0.f), FVector::ZeroVector, false, FVector(6.f, -23.f, 92.f) };
		// The rest lies on the floor of Castle Defence and is given out in the Labyrinth.
		case EWeapon::Blaster:
			return { FVector(34.f, 2.f, 126.f), FRotator(0.f, 0.f, 0.f), 1.35f,
				FVector(-1.0f, 0.f, -4.8f), FVector(-1.0f, -2.0f, -5.5f), true, FVector::ZeroVector };
		case EWeapon::Sniper:
			return { FVector(24.f, 9.f, 125.f), FRotator(0.f, -16.f, 0.f), 1.2f,
				FVector(-6.0f, 0.f, -4.0f), FVector(15.0f, 0.f, -2.0f), true, FVector::ZeroVector };
		case EWeapon::Rifle:
			return { FVector(22.f, 9.f, 126.f), FRotator(0.f, -16.f, 0.f), 1.2f,
				FVector(-6.0f, 0.f, -7.0f), FVector(16.0f, 0.f, -5.0f), true, FVector::ZeroVector };
		case EWeapon::MachineGun:
			return { FVector(20.f, 9.f, 122.f), FRotator(0.f, -18.f, 0.f), 1.2f,
				FVector(-6.2f, 0.f, -5.2f), FVector(19.0f, 0.f, -1.5f), true, FVector::ZeroVector };
		case EWeapon::Rocket:
			// The tube lies on the right shoulder, both hands on the grips under it.
			return { FVector(18.f, 19.f, 146.f), FRotator(0.f, -10.f, 0.f), 1.25f,
				FVector(0.f, 0.f, -3.0f), FVector(16.0f, 0.f, -2.0f), true, FVector::ZeroVector };
		case EWeapon::C4:
			return { FVector(27.f, 17.f, 117.f), FRotator(8.f, -14.f, 0.f), 1.2f,
				FVector(3.0f, 0.f, -4.0f), FVector::ZeroVector, false, FVector(6.f, -23.f, 92.f) };
		case EWeapon::Grenade:
		case EWeapon::Dynamite:
			return { FVector(27.f, 17.f, 117.f), FRotator(20.f, -14.f, 0.f), 1.3f,
				FVector(2.5f, 0.f, -4.0f), FVector::ZeroVector, false, FVector(6.f, -23.f, 92.f) };
		case EWeapon::LongGrenade:
			// Held by the end of its stick, the can up.
			return { FVector(25.f, 18.f, 116.f), FRotator(55.f, -10.f, 0.f), 1.3f,
				FVector(-3.0f, 0.f, 0.f), FVector::ZeroVector, false, FVector(6.f, -23.f, 92.f) };
		default:
			return { FVector(25.f, 7.f, 124.f), FRotator(0.f, -12.f, 0.f), 1.25f,
				FVector(-2.0f, 0.f, -5.0f), FVector(13.0f, 0.f, -1.0f), true, FVector::ZeroVector };
		}
	}
}

UCharacterFigureComponent::UCharacterFigureComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FWeaponModelKit UCharacterFigureComponent::MakeWeaponKit(UObject* Outer, uint16 WeaponColorIndex, bool bStudioLighting)
{
	FWeaponModelKit Kit = FWeaponModelKit::Load(Outer);
	const int32 Idx = FMath::Clamp(int32(WeaponColorIndex), 0, FCharacterLook::NumWeaponColors - 1);
	if (Idx == 0)
	{
		// ORIGINAL: exact game materials (in the studio room, gently lift black metal like AShopRoom does).
		if (bStudioLighting && Kit.Metal)
		{
			UMaterialInstanceDynamic* Steel = UMaterialInstanceDynamic::Create(Kit.Metal, Outer);
			Steel->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.18f, 0.23f, 0.32f, 1.f));
			Steel->SetScalarParameterValue(TEXT("Metallic"), 0.28f);
			Steel->SetScalarParameterValue(TEXT("Glow"), 0.30f);
			Kit.Metal = Steel;
		}
		return Kit;
	}
	const FCharacterLook::FWeaponPaletteEntry E = FCharacterLook::WeaponPalette(Idx);
	if (Kit.Metal)
	{
		UMaterialInstanceDynamic* Body = UMaterialInstanceDynamic::Create(Kit.Metal, Outer);
		Body->SetVectorParameterValue(TEXT("Tint"), E.BodyLinear);
		Body->SetScalarParameterValue(TEXT("Metallic"), E.Metallic);
		Body->SetScalarParameterValue(TEXT("Roughness"), E.Roughness);
		Body->SetScalarParameterValue(TEXT("Glow"), bStudioLighting ? 0.24f : 0.16f);

		UMaterialInstanceDynamic* Steel = UMaterialInstanceDynamic::Create(Kit.Metal, Outer);
		Steel->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(E.BodyLinear, FLinearColor::White, 0.22f));
		Steel->SetScalarParameterValue(TEXT("Metallic"), FMath::Min(E.Metallic + 0.15f, 0.85f));
		Steel->SetScalarParameterValue(TEXT("Roughness"), FMath::Max(E.Roughness - 0.08f, 0.18f));
		Steel->SetScalarParameterValue(TEXT("Glow"), bStudioLighting ? 0.24f : 0.16f);

		UMaterialInstanceDynamic* Trim = UMaterialInstanceDynamic::Create(Kit.Wood ? Kit.Wood : Kit.Metal, Outer);
		Trim->SetVectorParameterValue(TEXT("Tint"), E.TrimLinear);
		Trim->SetScalarParameterValue(TEXT("Metallic"), 0.10f);
		Trim->SetScalarParameterValue(TEXT("Roughness"), 0.58f);
		Trim->SetScalarParameterValue(TEXT("Glow"), bStudioLighting ? 0.18f : 0.12f);

		Kit.Metal = Body;
		Kit.Steel = Steel;
		Kit.Wood = Trim;
		Kit.Polymer = Trim;
		Kit.OliveMetal = Body;
		Kit.RifleGreen = Body;
		Kit.RifleGreenDark = Trim;
		Kit.BlastRed = Body;
		Kit.BlastRedDark = Trim;
	}
	return Kit;
}

UStaticMeshComponent* UCharacterFigureComponent::MakePart(const TCHAR* Name, USceneComponent* Parent)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), MakeUniqueObjectName(GetOwner(), UStaticMeshComponent::StaticClass(), FName(Name)));
	C->SetupAttachment(Parent);
	ConfigurePrimitive(C);
	C->RegisterComponent();
	return C;
}

void UCharacterFigureComponent::ConfigurePrimitive(UPrimitiveComponent* Prim) const
{
	if (!Prim)
	{
		return;
	}
	Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Prim->SetOwnerNoSee(bOwnerNoSee);
	Prim->SetCastShadow(bCastShadow);
	Prim->bCastCinematicShadow = bCastShadow;
	const bool bChannel1 = bStudioChannel1 || bIndoors;
	Prim->SetLightingChannels(!bChannel1, bChannel1, false);
}

void UCharacterFigureComponent::SetIndoors(bool bNowIndoors)
{
	if (!bBuilt || bIndoors == bNowIndoors)
	{
		return;
	}
	bIndoors = bNowIndoors;
	TArray<UPrimitiveComponent*> Prims;
	GetAllPrimitives(Prims);
	for (UPrimitiveComponent* P : Prims)
	{
		ConfigurePrimitive(P);
	}
}

void UCharacterFigureComponent::Build(bool bInOwnerNoSee, bool bInStudioChannel1, bool bInCastShadow)
{
	if (bBuilt || !GetOwner())
	{
		return;
	}
	bBuilt = true;
	bOwnerNoSee = bInOwnerNoSee;
	bStudioChannel1 = bInStudioChannel1;
	bCastShadow = bInCastShadow;

	auto MakeJoint = [this](const TCHAR* Name, USceneComponent* Parent, const FVector& RelLoc) -> USceneComponent*
	{
		USceneComponent* J = NewObject<USceneComponent>(GetOwner(), MakeUniqueObjectName(GetOwner(), USceneComponent::StaticClass(), FName(Name)));
		J->SetupAttachment(Parent);
		J->SetRelativeLocation(RelLoc);
		J->RegisterComponent();
		return J;
	};

	PelvisRoot = MakeJoint(TEXT("CharPelvisRoot"), this, FVector::ZeroVector);
	NeckJoint = MakeJoint(TEXT("CharNeck"), PelvisRoot, FVector(0.f, 0.f, NeckZCm));

	HipL = MakeJoint(TEXT("CharHipL"), PelvisRoot, FVector(0.f, -HipYCm, ZPelvisCm));
	HipR = MakeJoint(TEXT("CharHipR"), PelvisRoot, FVector(0.f, HipYCm, ZPelvisCm));
	KneeL = MakeJoint(TEXT("CharKneeL"), HipL, FVector(0.f, 0.f, -ThighLenCm));
	KneeR = MakeJoint(TEXT("CharKneeR"), HipR, FVector(0.f, 0.f, -ThighLenCm));

	ShoulderL = MakeJoint(TEXT("CharShoulderL"), PelvisRoot, FVector(0.f, -ShoulderYCm, ShoulderZCm));
	ShoulderR = MakeJoint(TEXT("CharShoulderR"), PelvisRoot, FVector(0.f, ShoulderYCm, ShoulderZCm));
	ElbowL = MakeJoint(TEXT("CharElbowL"), ShoulderL, FVector(0.f, 0.f, -UpperArmLenCm));
	ElbowR = MakeJoint(TEXT("CharElbowR"), ShoulderR, FVector(0.f, 0.f, -UpperArmLenCm));

	WeaponAnchor = MakeJoint(TEXT("CharWeaponAnchor"), PelvisRoot, FVector(34.f, 6.f, 124.f));
	WeaponModelRoot = MakeJoint(TEXT("CharWeaponRoot"), WeaponAnchor, FVector::ZeroVector);

	// Create reusable dynamic materials
	if (UMaterialInterface* FaceBase = LoadCharMat(TEXT("M_CharFace")))
	{
		HeadMat = UMaterialInstanceDynamic::Create(FaceBase, GetOwner());
		if (UTexture2D* Shade = LoadCharTex(TEXT("T_CharSkinShade")))
		{
			HeadMat->SetTextureParameterValue(TEXT("SkinShadeTex"), Shade);
		}
	}
	if (UMaterialInterface* PartBase = LoadCharMat(TEXT("M_CharPart")))
	{
		TorsoMat = UMaterialInstanceDynamic::Create(PartBase, GetOwner());
		ArmMat = UMaterialInstanceDynamic::Create(PartBase, GetOwner());
		LegMat = UMaterialInstanceDynamic::Create(PartBase, GetOwner());
		HelmetMat = UMaterialInstanceDynamic::Create(PartBase, GetOwner());
		MaskMat = UMaterialInstanceDynamic::Create(PartBase, GetOwner());
	}

	HeadMesh = MakePart(TEXT("CharHead"), NeckJoint);
	HeadMesh->SetStaticMesh(LoadCharMesh(TEXT("SM_Char_Head")));
	if (HeadMat) { HeadMesh->SetMaterial(0, HeadMat); }

	MaskMesh = MakePart(TEXT("CharMask"), NeckJoint);
	if (MaskMat) { MaskMesh->SetMaterial(0, MaskMat); }

	HelmetMesh = MakePart(TEXT("CharHelmet"), NeckJoint);
	if (HelmetMat) { HelmetMesh->SetMaterial(0, HelmetMat); }

	PelvisMesh = MakePart(TEXT("CharPelvis"), PelvisRoot);
	PelvisMesh->SetRelativeLocation(FVector(0.f, 0.f, ZPelvisCm));
	if (LegMat) { PelvisMesh->SetMaterial(0, LegMat); }

	TorsoMesh = MakePart(TEXT("CharTorso"), PelvisRoot);
	TorsoMesh->SetRelativeLocation(FVector(0.f, 0.f, ZPelvisCm));
	if (TorsoMat) { TorsoMesh->SetMaterial(0, TorsoMat); }

	UpperArmLMesh = MakePart(TEXT("CharUpperArmL"), ShoulderL);
	UpperArmRMesh = MakePart(TEXT("CharUpperArmR"), ShoulderR);
	ForearmLMesh = MakePart(TEXT("CharForearmL"), ElbowL);
	ForearmRMesh = MakePart(TEXT("CharForearmR"), ElbowR);
	for (UStaticMeshComponent* M : { UpperArmLMesh.Get(), UpperArmRMesh.Get(), ForearmLMesh.Get(), ForearmRMesh.Get() })
	{
		if (ArmMat) { M->SetMaterial(0, ArmMat); }
	}

	ThighLMesh = MakePart(TEXT("CharThighL"), HipL);
	ThighRMesh = MakePart(TEXT("CharThighR"), HipR);
	ShinLMesh = MakePart(TEXT("CharShinL"), KneeL);
	ShinRMesh = MakePart(TEXT("CharShinR"), KneeR);
	for (UStaticMeshComponent* M : { ThighLMesh.Get(), ThighRMesh.Get(), ShinLMesh.Get(), ShinRMesh.Get() })
	{
		if (LegMat) { M->SetMaterial(0, LegMat); }
	}

	ApplyLook(CurrentLook);
	SetHeldWeapon(CurrentWeapon);
}

void UCharacterFigureComponent::ApplyLook(const FCharacterLook& InLook)
{
	CurrentLook = InLook;
	CurrentLook.Sanitize();
	if (!bBuilt)
	{
		return;
	}

	const int32 O = CurrentLook.Outfit;
	if (PelvisMesh) { PelvisMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_Pelvis_%d"), O))); }
	if (TorsoMesh) { TorsoMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_Torso_%d"), O))); }
	if (UpperArmLMesh) { UpperArmLMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_UpperArmL_%d"), O))); }
	if (UpperArmRMesh) { UpperArmRMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_UpperArmR_%d"), O))); }
	if (ForearmLMesh) { ForearmLMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_ForearmL_%d"), O))); }
	if (ForearmRMesh) { ForearmRMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_ForearmR_%d"), O))); }
	if (ThighLMesh) { ThighLMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_ThighL_%d"), O))); }
	if (ThighRMesh) { ThighRMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_ThighR_%d"), O))); }
	if (ShinLMesh) { ShinLMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_ShinL_%d"), O))); }
	if (ShinRMesh) { ShinRMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_ShinR_%d"), O))); }

	if (HelmetMesh)
	{
		HelmetMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_Helmet_%d"), CurrentLook.Helmet)));
		HelmetMesh->SetVisibility(true);
	}
	if (MaskMesh)
	{
		if (CurrentLook.Mask == 0)
		{
			MaskMesh->SetVisibility(false);
		}
		else
		{
			MaskMesh->SetStaticMesh(LoadCharMesh(FString::Printf(TEXT("SM_Char_Mask_%d"), CurrentLook.Mask)));
			MaskMesh->SetVisibility(true);
		}
	}

	UpdateMaterials();
	if (BuiltWeaponColor != CurrentLook.WeaponColor)
	{
		RebuildWeaponModel();
	}
}

void UCharacterFigureComponent::UpdateMaterials()
{
	const FLinearColor TopCol = FCharacterLook::PaletteLinear(CurrentLook.TopColor);
	const FLinearColor LegCol = FCharacterLook::PaletteLinear(CurrentLook.TrousersColor);
	const FLinearColor SkinCol = FCharacterLook::PaletteLinear(CurrentLook.SkinColor);
	const FLinearColor HelmCol = FCharacterLook::PaletteLinear(CurrentLook.HelmetColor);
	const float BaseGlow = bStudioChannel1 ? 0.22f : 0.16f;

	if (HeadMat)
	{
		HeadMat->SetVectorParameterValue(TEXT("SkinColor"), SkinCol);
		HeadMat->SetScalarParameterValue(TEXT("Glow"), BaseGlow);
		if (UTexture2D* FaceTex = LoadCharTex(FString::Printf(TEXT("T_CharFace_%d"), FCharacterLook::FaceTexture(CurrentLook.Face))))
		{
			HeadMat->SetTextureParameterValue(TEXT("FaceTex"), FaceTex);
		}
	}

	UTexture2D* OutfitBase = LoadCharTex(FString::Printf(TEXT("T_CharOutfit_%d_Base"), CurrentLook.Outfit));
	UTexture2D* OutfitZone = LoadCharTex(FString::Printf(TEXT("T_CharOutfit_%d_Zone"), CurrentLook.Outfit));
	const float ClothRough = CurrentLook.Outfit == 3 ? 0.56f : 0.84f;

	if (TorsoMat)
	{
		if (OutfitBase) { TorsoMat->SetTextureParameterValue(TEXT("BaseTex"), OutfitBase); }
		if (OutfitZone) { TorsoMat->SetTextureParameterValue(TEXT("ZoneTex"), OutfitZone); }
		TorsoMat->SetVectorParameterValue(TEXT("ColorA"), TopCol);
		// Outfit-specific secondary torso colour:
		// Overalls: chest bib & shoulder straps match Trousers colour!
		// Army Vest: plate carrier uses a crisp dark tactical complement so the armor pops over every shirt colour!
		// Hoodie: hood lining & ribbed hem use a deeper shade of the top colour.
		FLinearColor TorsoSec = TopCol * 0.55f;
		if (CurrentLook.Outfit == 4)
		{
			TorsoSec = LegCol;
		}
		else if (CurrentLook.Outfit == 2)
		{
			TorsoSec = FLinearColor(0.055f, 0.062f, 0.052f, 1.f);
		}
		TorsoSec.A = 1.f;
		TorsoMat->SetVectorParameterValue(TEXT("ColorB"), TorsoSec);
		TorsoMat->SetVectorParameterValue(TEXT("AccentColor"), FLinearColor::White);
		TorsoMat->SetScalarParameterValue(TEXT("Roughness"), ClothRough);
		TorsoMat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		TorsoMat->SetScalarParameterValue(TEXT("Glow"), BaseGlow);
	}

	if (ArmMat)
	{
		if (OutfitBase) { ArmMat->SetTextureParameterValue(TEXT("BaseTex"), OutfitBase); }
		if (OutfitZone) { ArmMat->SetTextureParameterValue(TEXT("ZoneTex"), OutfitZone); }
		ArmMat->SetVectorParameterValue(TEXT("ColorA"), TopCol);
		// Zone B on arms = Skin colour (bare forearms on T-shirt, bare wrists on Overalls, bare hands on all!)
		// Note: Army Vest shoulder pad also uses Zone B on UpperArm — tinting UpperArm via TorsoMat would clash with hands,
		// so let's keep SkinCol on ArmMat (hands/forearms) and use TorsoMat on Army Vest UpperArm? Even simpler:
		// Army Vest's UpperArm has sleeve (A) + pad (B) -> using TorsoMat on UpperArm only for Outfit 2 gives dark armor shoulder pads AND bare hands on Forearm!
		ArmMat->SetVectorParameterValue(TEXT("ColorB"), SkinCol);
		ArmMat->SetVectorParameterValue(TEXT("AccentColor"), FLinearColor::White);
		ArmMat->SetScalarParameterValue(TEXT("Roughness"), ClothRough);
		ArmMat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		ArmMat->SetScalarParameterValue(TEXT("Glow"), BaseGlow);
	}
	// Army Vest (Outfit 2): upper arm has armored shoulder pad in Zone B -> assign TorsoMat to UpperArms so the pad is dark tactical armor, not skin-colored!
	if (UpperArmLMesh && UpperArmRMesh && TorsoMat && ArmMat)
	{
		UMaterialInterface* UMat = (CurrentLook.Outfit == 2) ? TorsoMat.Get() : ArmMat.Get();
		UpperArmLMesh->SetMaterial(0, UMat);
		UpperArmRMesh->SetMaterial(0, UMat);
	}

	if (LegMat)
	{
		if (OutfitBase) { LegMat->SetTextureParameterValue(TEXT("BaseTex"), OutfitBase); }
		if (OutfitZone) { LegMat->SetTextureParameterValue(TEXT("ZoneTex"), OutfitZone); }
		LegMat->SetVectorParameterValue(TEXT("ColorA"), LegCol);
		FLinearColor LegSec = LegCol * 0.58f;
		LegSec.A = 1.f;
		LegMat->SetVectorParameterValue(TEXT("ColorB"), LegSec);
		LegMat->SetVectorParameterValue(TEXT("AccentColor"), FLinearColor::White);
		LegMat->SetScalarParameterValue(TEXT("Roughness"), ClothRough);
		LegMat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		LegMat->SetScalarParameterValue(TEXT("Glow"), BaseGlow);
	}

	if (HelmetMat)
	{
		if (UTexture2D* HB = LoadCharTex(TEXT("T_CharHelmet_Base"))) { HelmetMat->SetTextureParameterValue(TEXT("BaseTex"), HB); }
		if (UTexture2D* HZ = LoadCharTex(TEXT("T_CharHelmet_Zone"))) { HelmetMat->SetTextureParameterValue(TEXT("ZoneTex"), HZ); }
		HelmetMat->SetVectorParameterValue(TEXT("ColorA"), HelmCol);
		FLinearColor HelmSec = HelmCol * 0.45f;
		HelmSec.A = 1.f;
		HelmetMat->SetVectorParameterValue(TEXT("ColorB"), HelmSec);
		HelmetMat->SetVectorParameterValue(TEXT("AccentColor"), FLinearColor::White);
		const bool bKnight = CurrentLook.Helmet == 4;
		const bool bGlossy = CurrentLook.Helmet == 2 || CurrentLook.Helmet == 3;
		HelmetMat->SetScalarParameterValue(TEXT("Roughness"), bKnight ? 0.32f : bGlossy ? 0.34f : 0.62f);
		HelmetMat->SetScalarParameterValue(TEXT("Metallic"), bKnight ? 0.65f : 0.08f);
		HelmetMat->SetScalarParameterValue(TEXT("Glow"), BaseGlow);
	}

	if (MaskMat && CurrentLook.Mask > 0)
	{
		if (UTexture2D* MB = LoadCharTex(FString::Printf(TEXT("T_CharMask_%d_Base"), CurrentLook.Mask)))
		{
			MaskMat->SetTextureParameterValue(TEXT("BaseTex"), MB);
		}
		if (UTexture2D* MZ = LoadCharTex(TEXT("T_CharMask_Zone")))
		{
			MaskMat->SetTextureParameterValue(TEXT("ZoneTex"), MZ);
		}
		MaskMat->SetVectorParameterValue(TEXT("ColorA"), FLinearColor::White);
		MaskMat->SetVectorParameterValue(TEXT("ColorB"), FLinearColor::White);
		MaskMat->SetVectorParameterValue(TEXT("AccentColor"), FLinearColor::White);
		const bool bWelding = CurrentLook.Mask == 7;
		const bool bGoggles = CurrentLook.Mask == 5 || CurrentLook.Mask == 2 || CurrentLook.Mask == 6;
		MaskMat->SetScalarParameterValue(TEXT("Roughness"), bWelding ? 0.34f : bGoggles ? 0.28f : 0.72f);
		MaskMat->SetScalarParameterValue(TEXT("Metallic"), bWelding ? 0.48f : (CurrentLook.Mask == 5 || CurrentLook.Mask == 6) ? 0.28f : 0.05f);
		MaskMat->SetScalarParameterValue(TEXT("Glow"), BaseGlow);
	}
}

void UCharacterFigureComponent::UpdateWorldLighting(const UWorld* World)
{
	if (!bBuilt || bStudioChannel1)
	{
		return;
	}
	float Day = 1.f;
	if (const ALakeWorld* Lake = ALakeWorld::Find(World))
	{
		Day = DayRules::UnlitBrightness(DayRules::Stage(Lake->GetSunStage()));
	}
	// Daytime: 0.16 lifts shadow side cleanly; Night: drops gently to 0.04 so the player isn't neon-lit in pitch dark!
	const float Glow = FMath::Lerp(0.04f, 0.16f, FMath::Clamp(Day, 0.f, 1.f));
	for (UMaterialInstanceDynamic* M : { HeadMat.Get(), TorsoMat.Get(), ArmMat.Get(), LegMat.Get(), HelmetMat.Get(), MaskMat.Get() })
	{
		if (M)
		{
			M->SetScalarParameterValue(TEXT("Glow"), Glow);
		}
	}
}

void UCharacterFigureComponent::SetHeldWeapon(EWeapon Weapon)
{
	if (int32(Weapon) < 0 || int32(Weapon) >= int32(EWeapon::Count))
	{
		Weapon = EWeapon::Pistol;
	}
	CurrentWeapon = Weapon;
	if (!bBuilt)
	{
		return;
	}
	if (BuiltWeaponKind != CurrentWeapon || BuiltWeaponColor != CurrentLook.WeaponColor)
	{
		RebuildWeaponModel();
	}
	PoseArmsForWeapon(CurrentWeapon);
}

void UCharacterFigureComponent::RebuildWeaponModel()
{
	if (!WeaponModelRoot || !GetOwner())
	{
		return;
	}
	for (UStaticMeshComponent* P : WeaponParts)
	{
		if (IsValid(P))
		{
			P->DestroyComponent();
		}
	}
	WeaponParts.Reset();
	// Also destroy any non-mesh child components (e.g. MeatPivot on Thighs)
	TArray<USceneComponent*> OldChildren;
	WeaponModelRoot->GetChildrenComponents(true, OldChildren);
	for (USceneComponent* C : OldChildren)
	{
		if (IsValid(C))
		{
			C->DestroyComponent();
		}
	}

	const FWeaponPose Pose = PoseFor(CurrentWeapon);
	WeaponAnchor->SetRelativeLocationAndRotation(Pose.AnchorLoc, Pose.AnchorRot);
	WeaponModelRoot->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	WeaponModelRoot->SetRelativeScale3D(FVector(Pose.Scale));

	const FWeaponModelKit Kit = MakeWeaponKit(GetOwner(), CurrentLook.WeaponColor, bStudioChannel1);
	WeaponModels::Build(GetOwner(), WeaponModelRoot, CurrentWeapon, Kit);

	TArray<USceneComponent*> NewChildren;
	WeaponModelRoot->GetChildrenComponents(true, NewChildren);
	for (USceneComponent* C : NewChildren)
	{
		if (UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(C))
		{
			ConfigurePrimitive(SM);
			WeaponParts.Add(SM);
		}
	}
	BuiltWeaponKind = CurrentWeapon;
	BuiltWeaponColor = CurrentLook.WeaponColor;
	PoseArmsForWeapon(CurrentWeapon);
}

void UCharacterFigureComponent::PoseArmsForWeapon(EWeapon Weapon)
{
	if (!ShoulderL || !ShoulderR || !ElbowL || !ElbowR || !WeaponAnchor)
	{
		return;
	}
	const FWeaponPose Pose = PoseFor(Weapon);
	WeaponAnchor->SetRelativeLocationAndRotation(Pose.AnchorLoc, Pose.AnchorRot);
	const FTransform AnchorXf(Pose.AnchorRot, Pose.AnchorLoc, FVector(Pose.Scale));
	const FVector RightTarget = AnchorXf.TransformPosition(Pose.RightGripLocal);
	const FVector LeftTarget = Pose.bLeftHoldsWeapon ? AnchorXf.TransformPosition(Pose.LeftGripLocal) : Pose.LeftGuardPelvis;
	SolveArmIK(ShoulderR, ElbowR, RightTarget, true);
	SolveArmIK(ShoulderL, ElbowL, LeftTarget, false);
}

void UCharacterFigureComponent::SolveArmIK(USceneComponent* Shoulder, USceneComponent* Elbow, const FVector& TargetPelvisSpace, bool bRight) const
{
	const FVector S = Shoulder->GetRelativeLocation();
	const FVector D = TargetPelvisSpace - S;
	const float L1 = UpperArmLenCm;
	const float L2 = ForearmLenCm;
	const float Dist = FMath::Clamp(D.Size(), FMath::Abs(L1 - L2) + 2.f, L1 + L2 - 0.4f);
	const FVector Dir = D.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		return;
	}
	const float CosA = FMath::Clamp((L1 * L1 + Dist * Dist - L2 * L2) / (2.f * L1 * Dist), -1.f, 1.f);
	const float SinA = FMath::Sqrt(FMath::Max(0.f, 1.f - CosA * CosA));
	// Elbow bends naturally outward & downward-back
	const FVector Pole = FVector(-0.32f, bRight ? 0.72f : -0.72f, -0.62f).GetSafeNormal();
	FVector BendDir = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
	if (BendDir.IsNearlyZero())
	{
		BendDir = FVector(0.f, bRight ? 1.f : -1.f, -0.5f).GetSafeNormal();
	}
	const FVector E = S + Dir * (L1 * CosA) + BendDir * (L1 * SinA);
	const FVector UpperDir = (E - S).GetSafeNormal();
	const FVector ForeDir = (TargetPelvisSpace - E).GetSafeNormal();
	const FVector UpperHint = FMath::Abs(UpperDir.Y) > 0.95f ? FVector(0.f, 0.f, 1.f) : FVector(0.f, 1.f, 0.f);
	const FVector ForeHint = FMath::Abs(ForeDir.Y) > 0.95f ? FVector(0.f, 0.f, 1.f) : FVector(0.f, 1.f, 0.f);

	// Meshes extend along local -Z -> MakeFromZY preserves local +Z = -LimbDir EXACTLY so fists land on grips!
	const FQuat ShoulderQuat = FRotationMatrix::MakeFromZY(-UpperDir, UpperHint).ToQuat();
	const FQuat ForeQuat = FRotationMatrix::MakeFromZY(-ForeDir, ForeHint).ToQuat();
	Shoulder->SetRelativeRotation(ShoulderQuat);
	Elbow->SetRelativeRotation(ShoulderQuat.Inverse() * ForeQuat);
}

FVector UCharacterFigureComponent::GetMuzzleWorldLocation() const
{
	if (WeaponModelRoot)
	{
		return WeaponModelRoot->GetComponentTransform().TransformPosition(WeaponModels::MuzzleOffset(CurrentWeapon));
	}
	return GetComponentLocation() + FVector(40.f, 0.f, 130.f);
}

void UCharacterFigureComponent::UpdateAnimation(float DeltaSeconds, float HorizontalSpeedCmS, bool bInAir, bool bDead, bool bInStudio)
{
	if (!bBuilt || !PelvisRoot || !HipL || !HipR || !KneeL || !KneeR)
	{
		return;
	}
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
	IdlePhase += Dt * 2.1f;

	// Smoothly lie down when dead and stand straight back up when revived!
	DeathBlend = FMath::FInterpConstantTo(DeathBlend, bDead ? 1.f : 0.f, Dt, 4.5f);
	if (DeathBlend > 0.001f)
	{
		const float E = DeathBlend * DeathBlend * (3.f - 2.f * DeathBlend);
		PelvisRoot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, E * 16.f), FRotator(E * 86.f, 0.f, 0.f));
		HipL->SetRelativeRotation(FRotator::ZeroRotator);
		HipR->SetRelativeRotation(FRotator::ZeroRotator);
		KneeL->SetRelativeRotation(FRotator::ZeroRotator);
		KneeR->SetRelativeRotation(FRotator::ZeroRotator);
		return;
	}

	const bool bMoving = !bInStudio && !bInAir && HorizontalSpeedCmS > 30.f;
	const float SpeedRatio = FMath::Clamp(HorizontalSpeedCmS / 770.f, 0.f, 1.8f);
	WalkBlend = FMath::FInterpTo(WalkBlend, bMoving ? FMath::Min(SpeedRatio, 1.f) : 0.f, Dt, 10.f);
	if (bMoving)
	{
		WalkPhase += Dt * (6.2f + 3.2f * SpeedRatio);
	}

	// Leg swing: opposite hip pitches + knee flexes backward on recovery stride.
	const float SwingDeg = 32.f * WalkBlend;
	const float LeftSwing = FMath::Sin(WalkPhase);
	const float RightSwing = -LeftSwing;
	const float HipPitchL = LeftSwing * SwingDeg;
	const float HipPitchR = RightSwing * SwingDeg;
	// Knee bends backward (negative pitch in UE: +pitch swings -Z leg forward, -pitch bends shin backward!)
	const float KneeBendL = -FMath::Max(0.f, -FMath::Cos(WalkPhase)) * 38.f * WalkBlend;
	const float KneeBendR = -FMath::Max(0.f, FMath::Cos(WalkPhase)) * 38.f * WalkBlend;

	HipL->SetRelativeRotation(FRotator(HipPitchL, 0.f, 0.f));
	HipR->SetRelativeRotation(FRotator(HipPitchR, 0.f, 0.f));
	KneeL->SetRelativeRotation(FRotator(KneeBendL, 0.f, 0.f));
	KneeR->SetRelativeRotation(FRotator(KneeBendR, 0.f, 0.f));

	const float BobZ = FMath::Abs(FMath::Sin(WalkPhase)) * 3.5f * WalkBlend + FMath::Sin(IdlePhase) * (bInStudio ? 0.5f : 0.8f);
	PelvisRoot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, BobZ), FRotator::ZeroRotator);
}

bool UCharacterFigureComponent::HasAllRequiredMeshes() const
{
	if (!bBuilt)
	{
		return false;
	}
	const UStaticMeshComponent* Required[] = {
		HeadMesh, HelmetMesh, PelvisMesh, TorsoMesh,
		UpperArmLMesh, UpperArmRMesh, ForearmLMesh, ForearmRMesh,
		ThighLMesh, ThighRMesh, ShinLMesh, ShinRMesh,
	};
	for (const UStaticMeshComponent* M : Required)
	{
		if (!M || !M->GetStaticMesh())
		{
			return false;
		}
	}
	if (CurrentLook.Mask > 0 && (!MaskMesh || !MaskMesh->GetStaticMesh() || !MaskMesh->IsVisible()))
	{
		return false;
	}
	if (CurrentLook.Mask == 0 && MaskMesh && MaskMesh->IsVisible())
	{
		return false;
	}
	return WeaponParts.Num() > 0;
}

int32 UCharacterFigureComponent::TotalTriangleCount() const
{
	int32 Total = 0;
	const UStaticMeshComponent* Parts[] = {
		HeadMesh, MaskMesh, HelmetMesh, PelvisMesh, TorsoMesh,
		UpperArmLMesh, UpperArmRMesh, ForearmLMesh, ForearmRMesh,
		ThighLMesh, ThighRMesh, ShinLMesh, ShinRMesh,
	};
	for (const UStaticMeshComponent* M : Parts)
	{
		Total += MeshTriangles(M);
	}
	return Total;
}

void UCharacterFigureComponent::GetAllPrimitives(TArray<UPrimitiveComponent*>& Out) const
{
	UStaticMeshComponent* const Parts[] = {
		HeadMesh, MaskMesh, HelmetMesh, PelvisMesh, TorsoMesh,
		UpperArmLMesh, UpperArmRMesh, ForearmLMesh, ForearmRMesh,
		ThighLMesh, ThighRMesh, ShinLMesh, ShinRMesh,
	};
	for (UStaticMeshComponent* M : Parts)
	{
		if (M) { Out.Add(M); }
	}
	for (UStaticMeshComponent* W : WeaponParts)
	{
		if (W) { Out.Add(W); }
	}
}

FVector UCharacterFigureComponent::GetRightFistWorldLocation() const
{
	return ElbowR ? ElbowR->GetComponentTransform().TransformPosition(FVector(0.f, 0.f, -ForearmLenCm)) : GetComponentLocation();
}

FVector UCharacterFigureComponent::GetLeftFistWorldLocation() const
{
	return ElbowL ? ElbowL->GetComponentTransform().TransformPosition(FVector(0.f, 0.f, -ForearmLenCm)) : GetComponentLocation();
}

FVector UCharacterFigureComponent::GetExpectedRightGripWorldLocation() const
{
	const FWeaponPose Pose = PoseFor(CurrentWeapon);
	return WeaponModelRoot ? WeaponModelRoot->GetComponentTransform().TransformPosition(Pose.RightGripLocal) : GetComponentLocation();
}

FVector UCharacterFigureComponent::GetExpectedLeftGripWorldLocation() const
{
	const FWeaponPose Pose = PoseFor(CurrentWeapon);
	if (Pose.bLeftHoldsWeapon && WeaponModelRoot)
	{
		return WeaponModelRoot->GetComponentTransform().TransformPosition(Pose.LeftGripLocal);
	}
	return PelvisRoot ? PelvisRoot->GetComponentTransform().TransformPosition(Pose.LeftGuardPelvis) : GetComponentLocation();
}

bool UCharacterFigureComponent::IsLeftHandOnWeapon() const
{
	return PoseFor(CurrentWeapon).bLeftHoldsWeapon;
}
