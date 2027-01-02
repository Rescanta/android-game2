#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Game/CharacterLook.h"
#include "Player/WeaponModels.h"
#include "Player/Weapons.h"
#include "CharacterFigure.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * Shared articulated 3D character figure built from /Game/Character modular meshes.
 * Used identically on the Create a Character preview page (ACharacterPreviewRoom) and for
 * the remote player's third-person body in multiplayer (AFPSCharacter), so they can never diverge.
 */
UCLASS()
class ANDROIDGAME2_API UCharacterFigureComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UCharacterFigureComponent();

	/** Builds the joint hierarchy, mesh components and dynamic materials. Safe to call once. */
	void Build(bool bInOwnerNoSee, bool bInStudioChannel1, bool bInCastShadow);

	/** Applies a character look in-place (swaps outfit/helmet/mask meshes, updates all colours & weapon finish). */
	void ApplyLook(const FCharacterLook& InLook);

	/** Equips the real FWeaponModelKit weapon model in the character's hands and poses both arms onto its grips. */
	void SetHeldWeapon(EWeapon Weapon);

	/** World position of the held weapon's muzzle (replaces the old box muzzle in AFPSCharacter::ThirdPersonMuzzle). */
	FVector GetMuzzleWorldLocation() const;

	/** Animates smooth leg walk swing, idle breathing, and death fall / revive recovery. */
	void UpdateAnimation(float DeltaSeconds, float HorizontalSpeedCmS, bool bInAir, bool bDead, bool bInStudio);

	/** Adjusts material self-light gently for day/night in gameplay worlds (studio keeps its own lighting). */
	void UpdateWorldLighting(const UWorld* World);
	/** Under a roof of the Labyrinth: lit by that room's lights, not by the sun (like AEnemyCreature::UpdateRoomLight). */
	void SetIndoors(bool bNowIndoors);

	/** Shared weapon colour tinting for both first-person view models and third-person character figures. */
	static FWeaponModelKit MakeWeaponKit(UObject* Outer, uint16 WeaponColorIndex, bool bStudioLighting = false);

	// Inspection helpers (tests & diagnostics)
	const FCharacterLook& GetLook() const { return CurrentLook; }
	EWeapon GetHeldWeapon() const { return CurrentWeapon; }
	bool IsBuilt() const { return bBuilt; }
	bool HasAllRequiredMeshes() const;
	int32 TotalTriangleCount() const;
	/** Collects every primitive component owned by this figure (body + weapon). */
	void GetAllPrimitives(TArray<UPrimitiveComponent*>& Out) const;
	/** Exact fist & weapon grip world locations (used by hand-grip tests). */
	FVector GetRightFistWorldLocation() const;
	FVector GetLeftFistWorldLocation() const;
	FVector GetExpectedRightGripWorldLocation() const;
	FVector GetExpectedLeftGripWorldLocation() const;
	bool IsLeftHandOnWeapon() const;

private:
	UStaticMeshComponent* MakePart(const TCHAR* Name, USceneComponent* Parent);
	void ConfigurePrimitive(UPrimitiveComponent* Prim) const;
	void RebuildWeaponModel();
	void PoseArmsForWeapon(EWeapon Weapon);
	void SolveArmIK(USceneComponent* Shoulder, USceneComponent* Elbow, const FVector& TargetPelvisSpace, bool bRight) const;
	void UpdateMaterials();

	UPROPERTY(Transient) TObjectPtr<USceneComponent> PelvisRoot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> NeckJoint;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HipL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HipR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KneeL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KneeR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ShoulderL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ShoulderR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ElbowL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ElbowR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> WeaponAnchor;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> WeaponModelRoot;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HeadMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> MaskMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HelmetMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> PelvisMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> TorsoMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> UpperArmLMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> UpperArmRMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ForearmLMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ForearmRMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ThighLMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ThighRMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ShinLMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ShinRMesh;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> WeaponParts;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HeadMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TorsoMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ArmMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LegMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HelmetMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MaskMat;

	FCharacterLook CurrentLook = FCharacterLook::Default();
	EWeapon CurrentWeapon = EWeapon::Pistol;
	uint16 BuiltWeaponColor = MAX_uint16;
	EWeapon BuiltWeaponKind = NoWeapon;

	bool bBuilt = false;
	bool bOwnerNoSee = false;
	bool bStudioChannel1 = false;
	bool bIndoors = false;
	bool bCastShadow = false;
	float WalkPhase = 0.f;
	float WalkBlend = 0.f;
	float IdlePhase = 0.f;
	float DeathBlend = 0.f;
};
