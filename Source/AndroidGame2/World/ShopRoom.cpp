#include "World/ShopRoom.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Game/LakeGameMode.h"
#include "Game/Shop.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/WeaponModels.h"
#include "UI/FPSHUD.h"
#include "World/CharacterPreviewRoom.h"
#include "World/LakeWorld.h"
#include "World/ShopRoomRules.h"

namespace
{
	/** Far above every map: seen level, nothing of the map is in the picture. */
	const FVector ShopPlace(0.f, 0.f, 200000.f);

	UMaterialInterface* LoadShopMaterial(const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name));
	}
}

AShopRoom::AShopRoom()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bTickEvenWhenPaused = true; // the world stands still while shopping
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

AShopRoom* AShopRoom::Find(const UWorld* World)
{
	TActorIterator<AShopRoom> It(const_cast<UWorld*>(World));
	return It ? *It : nullptr;
}

AShopRoom* AShopRoom::FindOrMake(UWorld* World)
{
	if (AShopRoom* Room = Find(World))
	{
		return Room;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShopRoom* Room = World->SpawnActor<AShopRoom>(StaticClass(), ShopPlace, FRotator::ZeroRotator, P);
	if (Room)
	{
		Room->Build();
	}
	return Room;
}

UMaterialInterface* AShopRoom::GreyOf(UMaterialInterface* Mat)
{
	if (!Mat)
	{
		return nullptr;
	}
	if (const TObjectPtr<UMaterialInterface>* Found = GreyMaterials.Find(Mat))
	{
		return *Found;
	}
	UMaterialInterface* Grey = Mat;
	FLinearColor Colour;
	if (Mat->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Colour))
	{
		// Flat paint and glows (M_Emissive).
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Mat->GetMaterial(), this); // (a dynamic one can't be a parent)
		D->SetVectorParameterValue(TEXT("Color"), ShopRoomRules::Grey(Colour));
		Grey = D;
	}
	else if (UMaterialInterface* Metal = LoadShopMaterial(TEXT("MI_GunMetal")))
	{
		// Metal and wood: both in the metal's colourless texture, keeping relative brightness.
		FLinearColor Tint;
		float Shade = Mat == SteelMetal ? 0.1f : 0.32f;
		if (Mat != SteelMetal && Mat->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint))
		{
			Shade = FMath::Clamp(ShopRoomRules::Grey(Tint).R * 0.65f, 0.06f, 0.45f);
		}
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Metal, this);
		D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Shade, Shade, Shade, 1.f));
		D->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		D->SetScalarParameterValue(TEXT("Glow"), 0.35f);
		Grey = D;
	}
	GreyMaterials.Add(Mat, Grey);
	return Grey;
}

void AShopRoom::Build()
{
	FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	if (Kit.Metal)
	{
		// The guns' nearly black metal mirrors the sky outside; in here it is bluish steel.
		UMaterialInstanceDynamic* Steel = UMaterialInstanceDynamic::Create(Kit.Metal, this);
		Steel->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.17f, 0.24f, 0.38f, 1.f));
		Steel->SetScalarParameterValue(TEXT("Metallic"), 0.25f);
		Steel->SetScalarParameterValue(TEXT("Glow"), 0.35f);
		Kit.Metal = SteelMetal = Steel;
	}
	LampGlow = Kit.FireCore;
	const TArray<EWeapon>& List = Shop::BuyList();
	Displays.SetNum(List.Num());
	for (int32 i = 0; i < List.Num(); ++i)
	{
		FShopDisplay& D = Displays[i];
		D.Pivot = NewObject<USceneComponent>(this);
		D.Pivot->SetupAttachment(Root);
		D.Pivot->RegisterComponent();
		D.Spin = NewObject<USceneComponent>(this);
		D.Spin->SetupAttachment(D.Pivot);
		D.Spin->RegisterComponent();
		USceneComponent* Model = NewObject<USceneComponent>(this);
		Model->SetupAttachment(D.Spin);
		Model->RegisterComponent();
		WeaponModels::Build(this, Model, List[i], Kit);

		// Turn it about its middle.
		FBox Bounds(ForceInit);
		TArray<USceneComponent*> Children;
		Model->GetChildrenComponents(true, Children);
		const FTransform ModelXf = Model->GetComponentTransform();
		for (USceneComponent* C : Children)
		{
			if (UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(C))
			{
				Bounds += Part->CalcBounds(Part->GetComponentTransform().GetRelativeTransform(ModelXf)).GetBox();
				Part->SetLightingChannels(false, true, false); // the shop's lamps only, not the sun
				D.Parts.Add(Part);
				D.Colours.Add(Part->GetMaterial(0));
			}
		}
		// The glowing disc under it, like on the ground; it goes grey with the weapon.
		D.Disc = WeaponModels::AddPart(this, Root, Kit.Cyl, Kit.Glow, FVector::ZeroVector, FVector(36.f, 36.f, 1.f));
		D.Disc->SetLightingChannels(false, true, false);
		D.Parts.Add(D.Disc);
		D.Colours.Add(Kit.Glow);
		if (Bounds.IsValid)
		{
			Model->SetRelativeLocation(-Bounds.GetCenter());
			D.Length = Bounds.GetSize().Size2D();
			D.Height = Bounds.GetSize().Z;
			LongestWeapon = FMath::Max(LongestWeapon, D.Length);
		}
	}
	// The shop's own light, from over the customer's shoulder. Everything in here is in lighting channel 1, which the sun
	// isn't, and on the phone each channel has its own directional light (point lights did nothing here).
	UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(this);
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetRelativeRotation(FRotator(-38.f, 18.f, 0.f));
	Light->SetIntensity(7.f);
	Light->SetAtmosphereSunLight(false);
	Light->SetCastShadows(false);
	Light->SetLightingChannels(false, true, false);
	Light->ForwardShadingPriority = -1; // never instead of the sun
	Light->RegisterComponent();
	SetActorHiddenInGame(true);
}

UStaticMeshComponent* AShopRoom::Box(UMaterialInterface* Mat, const FVector& Min, const FVector& Max)
{
	static const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	UStaticMeshComponent* C = WeaponModels::AddPart(this, Root, LoadObject<UStaticMesh>(nullptr, Cube), Mat, (Min + Max) * 0.5f, Max - Min);
	C->SetLightingChannels(false, true, false);
	Furniture.Add(C);
	return C;
}

void AShopRoom::Layout(float ScreenWidth)
{
	using namespace ShopRoomRules;
	LaidOutFor = ScreenWidth;
	for (USceneComponent* C : Furniture)
	{
		C->DestroyComponent();
	}
	Furniture.Reset();
	if (!WallMaterial)
	{
		// Darker than in the castle: the weapons and the writing must stand out.
		auto Painted = [this](const TCHAR* Name, const FLinearColor& Tint)
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(LoadShopMaterial(Name), this);
			D->SetVectorParameterValue(TEXT("TintA"), Tint);
			D->SetVectorParameterValue(TEXT("TintB"), Tint);
			return D;
		};
		WallMaterial = Painted(TEXT("MI_Plaster"), FLinearColor(0.035f, 0.06f, 0.07f, 1.f));
		WoodMaterial = Painted(TEXT("MI_CastleWood"), FLinearColor(0.42f, 0.34f, 0.27f, 1.f));
	}
	UMaterialInterface* const Wall = WallMaterial;
	UMaterialInterface* const Wood = WoodMaterial;
	UMaterialInterface* const Metal = LoadShopMaterial(TEXT("MI_GunMetal"));
	UStaticMesh* const Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	const int32 Count = Displays.Num();
	const float HalfGrid = GridWidth(ScreenWidth) * 0.5f, Mid = ScreenWidth * 0.5f;
	const float Side = (Mid + 60.f) * CmPerUnit(WallDepth); // the room, a little wider than the picture
	const float Ceiling = At(FVector2D(Mid, 0.f), ScreenWidth, WallDepth).Z + 25.f;
	const float Floor = At(FVector2D(Mid, ScreenUnits), ScreenWidth, FrontDepth).Z - 40.f;
	Box(Wall, FVector(WallDepth, -Side, Floor), FVector(WallDepth + 10.f, Side, Ceiling));

	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const float Top = GridTop + Row * RowHeight;
		// The shelf's front board (names and prices are drawn on it) and the shelf behind its top edge.
		const FVector A = At(FVector2D(Mid - HalfGrid - 12.f, Top + ShelfY), ScreenWidth, FrontDepth);
		const FVector B = At(FVector2D(Mid + HalfGrid + 12.f, Top + RowHeight - 4.f), ScreenWidth, FrontDepth);
		Box(Wood, FVector(FrontDepth, A.Y, B.Z), FVector(FrontDepth + 4.f, B.Y, A.Z));
		Box(Wood, FVector(FrontDepth + 4.f, A.Y, A.Z - 4.f), FVector(WallDepth, B.Y, A.Z));
		// A strip of light under the edge above each shelf.
		const FVector L = At(FVector2D(Mid, Top + 3.f), ScreenWidth, WallDepth - 6.f);
		Box(LampGlow, FVector(WallDepth - 6.f, A.Y * WallDepth / FrontDepth, L.Z - 1.f), FVector(WallDepth, B.Y * WallDepth / FrontDepth, L.Z + 1.f));
	}
	// Counter under the shelves, posts at the ends.
	const float CounterZ = At(FVector2D(Mid, GridTop + Rows * RowHeight + 8.f), ScreenWidth, FrontDepth - 30.f).Z;
	Box(Wood, FVector(FrontDepth - 30.f, -Side, Floor), FVector(FrontDepth, Side, CounterZ));
	for (const float S : { -1.f, 1.f })
	{
		const float Y = S * (HalfGrid + 24.f) * CmPerUnit(FrontDepth);
		Box(Wood, FVector(FrontDepth - 4.f, Y - 5.f, Floor), FVector(FrontDepth + 8.f, Y + 5.f, Ceiling));
	}

	const float MaxLength = MaxWeaponLength(ScreenWidth, Count);
	for (int32 i = 0; i < Count; ++i)
	{
		FShopDisplay& D = Displays[i];
		const FBox2D C = Cell(i, Count, ScreenWidth);
		D.Pivot->SetRelativeLocation(At(FVector2D(C.GetCenter().X, C.Min.Y + WeaponY), ScreenWidth, WeaponDepth));
		D.Pivot->SetRelativeRotation(FRotator(Tilt, 0.f, 0.f)); // its up axis leans towards the customer
		D.Pivot->SetRelativeScale3D(FVector(ShownScale(D.Length, D.Height, LongestWeapon, MaxLength)));
		// The stand.
		const float ShelfZ = At(FVector2D(0.f, C.Min.Y + ShelfY), ScreenWidth, FrontDepth).Z;
		UStaticMeshComponent* Stand = WeaponModels::AddPart(this, Root, Cyl, Metal,
			FVector(WeaponDepth, D.Pivot->GetRelativeLocation().Y, ShelfZ + 1.5f), FVector(44.f, 44.f, 3.f));
		Stand->SetLightingChannels(false, true, false);
		D.Disc->SetRelativeLocation(FVector(WeaponDepth, D.Pivot->GetRelativeLocation().Y, ShelfZ + 3.5f));
		Furniture.Add(Stand);
	}
}

void AShopRoom::Prepare(float ScreenWidth)
{
	if (!FMath::IsNearlyEqual(ScreenWidth, LaidOutFor, 0.5f))
	{
		Layout(ScreenWidth);
	}
}

bool AShopRoom::IsDrawable() const
{
	for (const USceneComponent* C : Furniture)
	{
		const UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C);
		if (P && !P->GetSceneProxy())
		{
			return false;
		}
	}
	return bOpen && Furniture.Num() > 0;
}

void AShopRoom::Open(float ScreenWidth)
{
	Prepare(ScreenWidth);
	if (bOpen)
	{
		return;
	}
	bOpen = true;
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
	// The survival field's fog and the sky's light have no business in here.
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

void AShopRoom::Close()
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
		// (A new day may have set its own sky light in the meantime: that one stays.)
		if (USkyLightComponent* Sky = Lake->FindComponentByClass<USkyLightComponent>(); Sky && Sky->Intensity == 0.f)
		{
			Sky->SetIntensity(SkyIntensity);
		}
	}
}

void AShopRoom::GetView(FMinimalViewInfo& Out) const
{
	Out.Location = GetActorLocation();
	Out.Rotation = GetActorRotation();
	Out.FOV = ShopRoomRules::HorizontalFov(LaidOutFor);
	Out.DesiredFOV = Out.FOV;
	Out.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
	Out.bConstrainAspectRatio = false;
	Out.ProjectionMode = ECameraProjectionMode::Perspective;
	// Always the same exposure, whatever the map outside looks like.
	Out.PostProcessBlendWeight = 1.f;
	FPostProcessSettings& PP = Out.PostProcessSettings;
	PP.bOverride_AutoExposureMinBrightness = PP.bOverride_AutoExposureMaxBrightness = true;
	PP.AutoExposureMinBrightness = PP.AutoExposureMaxBrightness = ALakeWorld::NightExposure();
}

void AShopRoom::SetAffordable(int32 Index, bool bAffordable)
{
	if (!Displays.IsValidIndex(Index) || Displays[Index].bGrey == !bAffordable)
	{
		return;
	}
	FShopDisplay& D = Displays[Index];
	D.bGrey = !bAffordable;
	for (int32 i = 0; i < D.Parts.Num(); ++i)
	{
		D.Parts[i]->SetMaterial(0, D.bGrey ? GreyOf(D.Colours[i]) : D.Colours[i].Get());
	}
}

void AShopRoom::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	for (const FShopDisplay& D : Displays)
	{
		// Bobbing and turning like a weapon on the ground (AWeaponPickup::Tick), but upright (user's wish).
		D.Spin->SetRelativeLocationAndRotation(FVector(0.f, 0.f, FMath::Sin(Age * 2.f)), FRotator(0.f, Age * 40.f, 0.f));
	}
}

void AFPSCameraManager::UpdateCamera(float DeltaTime)
{
	Super::UpdateCamera(DeltaTime);
	// NEW GAME after a death: the reloaded map is paused by the start shop before its clock has moved. A camera last updated
	// at time 0 counts as never updated (APlayerController::GetPlayerViewPoint): the pawn's own view, the lake, was shown.
	if (GetCameraCacheTime() <= 0.f)
	{
		SetCameraCacheTime(UE_KINDA_SMALL_NUMBER);
	}
}

void AFPSCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);
	const AFPSHUD* HUD = PCOwner ? PCOwner->GetHUD<AFPSHUD>() : nullptr;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	int32 W = 0, H = 0;
	if (!HUD || !GM || GM->IsMulti()) // (multiplayer has no shop)
	{
		return;
	}
	PCOwner->GetViewportSize(W, H);
	if (W <= 0 || H <= 0)
	{
		return;
	}
	const bool bCharOpen = HUD->GetScreen() == EMenuScreen::CharacterCreator && GM->IsMenuVisible();
	const bool bPrepareChar = bCharOpen || (HUD->GetScreen() == EMenuScreen::Multi && GM->IsMenuVisible());
	if (bPrepareChar)
	{
		const FCharacterPageLayout Layout = FCharacterPageLayout::Compute(float(W), float(H), HUD->GetSafeLeft(), HUD->GetSafeRight());
		if (ACharacterPreviewRoom* CharRoom = ACharacterPreviewRoom::FindOrMake(GetWorld()))
		{
			const bool bWasCharOpen = CharRoom->IsOpen();
			if (bCharOpen)
			{
				if (AShopRoom* Shop = AShopRoom::Find(GetWorld()))
				{
					Shop->Close();
				}
				CharRoom->Open(Layout.ScreenWidthUnits(), Layout.StageCenterXUnits());
				CharRoom->GetView(OutVT.POV);
				if (!bWasCharOpen)
				{
					SetGameCameraCutThisFrame();
				}
				return;
			}
			CharRoom->Prepare(Layout.ScreenWidthUnits(), Layout.StageCenterXUnits());
			CharRoom->Close();
			if (bWasCharOpen)
			{
				SetGameCameraCutThisFrame();
			}
		}
	}
	else if (ACharacterPreviewRoom* CharRoom = ACharacterPreviewRoom::Find(GetWorld()); CharRoom && CharRoom->IsOpen())
	{
		CharRoom->Close();
		SetGameCameraCutThisFrame();
	}
	AShopRoom* Room = AShopRoom::FindOrMake(GetWorld());
	if (!Room)
	{
		return;
	}
	Room->Prepare(W * ShopRoomRules::ScreenUnits / H);
	const bool bWasOpen = Room->IsOpen();
	if (HUD->GetScreen() == EMenuScreen::Shop && GM->IsMenuVisible())
	{
		Room->Open(W * ShopRoomRules::ScreenUnits / H);
		Room->GetView(OutVT.POV);
	}
	else
	{
		Room->Close();
	}
	if (Room->IsOpen() != bWasOpen)
	{
		SetGameCameraCutThisFrame();
	}
}
