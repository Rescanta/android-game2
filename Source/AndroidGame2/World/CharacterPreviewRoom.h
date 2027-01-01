#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/CharacterLook.h"
#include "Player/Weapons.h"
#include "CharacterPreviewRoom.generated.h"

class UCharacterFigureComponent;
class UMaterialInterface;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Private 3D studio room high above the map for the Create a Character screen (mirrors AShopRoom).
 * Lit exclusively in lighting channel 1 with its own directional light so day/night/fog maps never
 * affect the preview. Uses the exact same UCharacterFigureComponent that multiplayer uses in-game.
 */
UCLASS()
class ANDROIDGAME2_API ACharacterPreviewRoom : public AActor
{
	GENERATED_BODY()

public:
	ACharacterPreviewRoom();

	static ACharacterPreviewRoom* Find(const UWorld* World);
	static ACharacterPreviewRoom* FindOrMake(UWorld* World);

	virtual void Tick(float DeltaSeconds) override;

	/** Pre-build and lay out before the screen opens so shaders/proxies are ready (no map flash). */
	void Prepare(float ScreenWidthUnits, float StageCenterXUnits);
	bool IsDrawable() const;
	void Open(float ScreenWidthUnits, float StageCenterXUnits);
	void Close();
	bool IsOpen() const { return bOpen; }

	/** Camera view looking at the studio stage. */
	void GetView(FMinimalViewInfo& Out) const;

	/** Updates the previewed figure immediately. */
	void SetLook(const FCharacterLook& Look);
	void SetPreviewWeapon(EWeapon Weapon);
	void SetCloseUp(bool bInCloseUp, bool bSnap = false);
	bool IsCloseUp() const { return bCloseUp; }

	/** Dragging over the 3D figure spins it around Z. */
	void AddTurnYaw(float DeltaDeg);
	void SetTurnYaw(float YawDeg);
	float GetTurnYaw() const { return TurnYaw; }

	UCharacterFigureComponent* GetFigure() const { return Figure; }

	static constexpr float VerticalFov = 36.f;

private:
	void Build();
	void UpdateFraming(float DeltaSeconds, bool bSnap);
	float CmPerUnit(float Depth) const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Turntable;
	UPROPERTY(Transient) TObjectPtr<UCharacterFigureComponent> Figure;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Scenery;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WallMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PedestalMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> RingMaterial;

	bool bBuilt = false;
	bool bOpen = false;
	bool bCloseUp = false;
	float ScreenWidth = 1920.f;
	float StageCenterX = 400.f;
	float TurnYaw = 162.f; // 180 = straight at camera (-X); 162 = natural slight 3/4 turn
	float CurDepth = 385.f;
	float CurOffsetY = -140.f;
	float CurFloorZ = -88.f;
	float SkyIntensity = 0.f;
};
