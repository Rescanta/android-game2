#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Actor.h"
#include "Player/Weapons.h"
#include "ShopRoom.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMeshComponent;

/** One weapon for sale on its stand. */
USTRUCT()
struct FShopDisplay
{
	GENERATED_BODY()

	/** Tilted towards the customer; Spin turns in it. */
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	UPROPERTY() TObjectPtr<USceneComponent> Spin;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Disc;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	/** The parts' own materials (shown while the weapon can be paid for). */
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Colours;
	/** Model size before fitting (cm): across the circle it turns in, and upright. */
	float Length = 0.f;
	float Height = 0.f;
	bool bGrey = false;
};

/**
 * The room the shop screen shows: high above the map (nothing of it in view), two long shelves with every weapon for sale
 * turning upright on its stand. Those that cost more than the player has are black,
 * white and grey. The names and prices are drawn over the shelves by the HUD (ShopRoomRules has the common layout).
 * Built as soon as the map runs (Prepare); the camera goes there while it is open (AFPSCameraManager).
 */
UCLASS()
class ANDROIDGAME2_API AShopRoom : public AActor
{
	GENERATED_BODY()

public:
	AShopRoom();

	static AShopRoom* Find(const UWorld* World);
	static AShopRoom* FindOrMake(UWorld* World);

	virtual void Tick(float DeltaSeconds) override;

	/** Build everything for a screen this wide without showing it: done while the main menu shows, so the phone has the
	 *  room's shaders ready before NEW GAME opens the shop. */
	void Prepare(float ScreenWidth);
	/** The renderer really has the room (on the phone it can come later than asked for); until then the HUD covers the sky. */
	bool IsDrawable() const;
	/** Show the room for a screen this wide (ShopRoomRules units), or put it away. */
	void Open(float ScreenWidth);
	void Close();
	bool IsOpen() const { return bOpen; }
	/** The customer's eyes. */
	void GetView(FMinimalViewInfo& Out) const;

	/** Colour (can be paid for) or black / white / grey. Index = position in Shop::BuyList(). */
	void SetAffordable(int32 Index, bool bAffordable);
	bool IsGrey(int32 Index) const { return Displays.IsValidIndex(Index) && Displays[Index].bGrey; }
	int32 NumDisplays() const { return Displays.Num(); }

private:
	void Build();
	void Layout(float ScreenWidth);
	UMaterialInterface* GreyOf(UMaterialInterface* Mat);
	UStaticMeshComponent* Box(UMaterialInterface* Mat, const FVector& Min, const FVector& Max);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TArray<FShopDisplay> Displays;
	/** Shelves, walls, stands: made again for another screen shape. */
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Furniture;
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>> GreyMaterials;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LampGlow;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SteelMetal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WallMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WoodMaterial;

	bool bOpen = false;
	float LaidOutFor = 0.f;
	float LongestWeapon = 1.f;
	float Age = 0.f;
	/** The map's sky light, off while the shop is open so it looks the same by day and night. */
	float SkyIntensity = 0.f;
};

/** The normal camera, except that it stands in the shop while the shop's screen is open. */
UCLASS()
class ANDROIDGAME2_API AFPSCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	virtual void UpdateCamera(float DeltaTime) override;
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;
};
