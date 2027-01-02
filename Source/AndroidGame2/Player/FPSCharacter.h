#pragma once

#include "CoreMinimal.h"
#include "Game/MultiRules.h"
#include "GameFramework/Character.h"
#include "Game/CharacterLook.h"
#include "Player/ViewShake.h"
#include "Player/Weapons.h"
#include "Player/Stamina.h"
#include "Player/SpecialItems.h"
#include "World/Crocodile.h"
#include "World/LandmineRules.h"
#include "Engine/NetSerialization.h"

/** The night torch (AFPSCharacter::Torch). */
namespace TorchRules
{
	constexpr float IntensityCd = 600.f;
	constexpr float RangeM = 32.f;
	constexpr float InnerConeDeg = 11.f;
	constexpr float OuterConeDeg = 24.f;
}
#include "FPSCharacter.generated.h"

class UCameraComponent;
class USceneComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class AWeaponPickup;
class AShotEffects;
class AEnemyBase;
class UCharacterFigureComponent;

/** The player: first-person camera, 4 weapons (pistol, shock gun, shotgun, knife), health, walking and swimming. */
UCLASS()
class ANDROIDGAME2_API AFPSCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AFPSCharacter();

	virtual void Tick(float DeltaSeconds) override;
	/** The view, plus the shake (FViewShake) if there is one: the camera itself, and so the aim, never moves. */
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;
	/** Shakes the view of every player from something heavy at Where, less the further away they are. */
	static void ShakeViews(UWorld* World, const FVector& Where, float Strength);
	const FViewShake& GetViewShake() const { return ViewShake; }
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** SURVIVAL MULTIPLAYER (server): a dead player is back at the next level, full health, at Spawn. */
	void Revive(const FTransform& Spawn);
	/** SURVIVAL MULTIPLAYER (server): a new level fills every gun up again (on the phone that owns this player). */
	void NewLevelRefill();
	/** Networked game (host or joined phone): shots / hits go through the host, the other player is drawn. */
	bool IsNetworked() const { return bNetworked; }
	/** SURVIVAL MULTIPLAYER square: the pistol never runs out (the HUD shows only its magazine). */
	bool HasUnlimitedPistol() const { return bMultiplayer || bWaveWeapons; }
	/** This weapon's bullets never run out: the pistol there, on NOTHINGNESS the shotgun too. */
	bool IsEndless(EWeapon Weapon) const { return HasUnlimitedPistol() && MultiRules::IsUnlimited(Weapon, bEndlessShotgun); }
	/** NOTHINGNESS for one: that map's weapons and grenades of multiplayer, filled up by NewLevelRefill. */
	void UseWaveWeapons(MultiRules::EMap Map);
	/** Multiplayer character look & third-person figure (shared with Create a Character preview). */
	FCharacterLook GetCharacterLook() const { return FCharacterLook::Unpack(RepCharacterLook); }
	bool HasReplicatedCharacterLook() const { return RepCharacterLook != 0; }
	EWeapon GetReplicatedHeldWeapon() const { return EWeapon(FMath::Min<uint8>(RepHeldWeapon, uint8(EWeapon::Count) - 1)); }
	UCharacterFigureComponent* GetCharacterFigure() const { return CharacterFigure; }
	FVector GetThirdPersonMuzzle() const { return ThirdPersonMuzzle(); }
	/** Tests & offscreen screenshots: show the third-person figure with Look and Weapon right now. */
	void SetCharacterLookForPreview(const FCharacterLook& Look, EWeapon Weapon, bool bVisibleToOwner = false);
	/** The host's creatures have broken this player's wall down: the other phone's copy goes too. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastWallDown();

	void Move(const FVector2D& Input);
	void Look(const FVector2D& DegreesYawPitch);
	void StartJump();
	void StopJump();
	/** RUN button: toggles running at FStamina::RunSpeedFactor x the walk speed while there is energy. */
	void ToggleRun() { Stamina.ToggleRun(); }
	bool IsRunning() const { return Stamina.bRunning; }
	const FStamina& GetStamina() const { return Stamina; }
	void SetFiring(bool bInFiring)
	{
		bInFiring |= bHoldFireForShots;
		bFirePressed |= bInFiring && !bWantsFire;
		bWantsFire = bInFiring;
	}
	/** Screenshots: FIRE is held (eating). */
	bool bHoldFireForShots = false;
	/** Wire gun: hooked onto something and being pulled there. */
	bool IsWired() const { return bWired; }
	void ReleaseWire();
	/** Chicken thighs: how much of the one in hand is eaten (0..1), and whether the player is chewing right now. */
	float GetThighEaten() const { return Eating.Eaten; }
	bool IsEating() const { return bEating; }
	/** The weapon in hand can't be left on the ground for the one in reach (thighs): the HUD says so. */
	bool IsPickupBlocked() const;
	void Reload() { Arsenal.State().StartReload(); }
	void SwitchWeapon();
	void SelectSlot(int32 Slot);
	/** Aim down the sights (zoom; the sniper looks through its scope). Ignored for the knife. */
	void SetAiming(bool bAim);
	void ToggleAim() { SetAiming(!bAiming); }
	bool IsAiming() const { return bAiming; }
	/** FIRE is held (or was just tapped) with nothing left to shoot: the HUD says NO AMMO. */
	bool IsOutOfAmmo() const { return bNoAmmo; }
	/** A red barrel couldn't be put down a moment ago: no room there. */
	bool HadNoRoom() const { return NoRoomLeft > 0.f; }
	/** Where one would stand, put down now (ABarrel::FindSpot). False: nowhere. */
	bool FindBarrelSpot(FVector& OutBase) const;
	/** Looking through the sniper scope right now (HUD draws the scope, the gun model is hidden). */
	bool IsScoped() const;
	/** Zooming in with a scoped rifle: true from the first moment on, before the scope itself is in the picture. */
	/** For measurements: false = no black ring in front of the camera. */
	bool bScopeMask = true;
	/** Aiming with any gun, or the view still going back afterwards. */
	bool IsZoomedIn() const { return Arsenal.GetSpec().CanAim() && (bAiming || AimBlend > 0.05f); }
	bool IsLookingThroughScope() const { return Arsenal.GetSpec().bScope && (bAiming || AimBlend > 0.05f); }
	/** A weapon on the ground close enough to take (HUD shows the TAKE button), or null. */
	AWeaponPickup* GetPickupInReach() const;
	/** Take the weapon in reach: it replaces the one in hand, which is left on the ground. */
	bool TakePickup();
	/** Screenshot tool (-lakeshots): take Weapon in hand and fire it once right now. */
	void FireForShots(EWeapon Weapon);
	/** tools/trailer.sh: a shot of player 2 as the other phone shows it. */
	void ShowShotForTrailer(const TArray<FVector_NetQuantize>& Ends);
	/** SURVIVAL MULTIPLAYER, LABYRINTH: the GRENADE button throws one (no weapon slot needed), as long as there are any this wave. */
	bool ThrowGrenade();
	int32 GetGrenades() const { return Grenades; }
	/** LABYRINTH: this many to throw, for the whole play (nothing fills them up again). */
	void GiveGrenades(int32 Count) { Grenades = Count; bGrenadeBag = true; }
	/** The GRENADE button is there (also when none are left). */
	bool HasGrenadeButton() const { return MultiGrenades > 0 || bGrenadeBag; }
	/** Every gun full again: in the hand and in reserve. */
	void RefillWeapons();
	/** A bomb of ours hurt an enemy: the hit marker on the phone of whoever threw it. */
	void ShowBlastMarker();
	/** The host's blast, seen and heard on the other phone. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastBlast(FVector_NetQuantize Center, float Radius);
	/** DETONATE: sets off every C4 charge lying around. */
	void DetonateC4();
	/** Multiplayer, the host: a flyer lifts this joined player up / lets them go / the axe's brute shoves them (their own phone moves them). */
	UFUNCTION(Client, Reliable)
	void ClientGrabbed(AActor* By);
	UFUNCTION(Client, Reliable)
	void ClientLetGo(FVector At, FVector Velocity);
	UFUNCTION(Client, Reliable)
	void ClientShove(FVector2D Way, float Seconds);
	/** Multiplayer, the host: is a joined player where their own phone says? (not while a flyer carries them) */
	void TrustTheirPhone(bool bTrust);
	/** Puts the player somewhere else at once, on a joined phone too. */
	void PlaceAt(const FVector& Where);
	void StopDead();

	/** The shop and loading change the weapons directly; call WeaponsChanged() afterwards. */
	FArsenal& GetArsenalMutable() { return Arsenal; }
	void WeaponsChanged() { OnWeaponChanged(); }
	/** Marking places for landmines before a mission (ALakeGameMode::BeginPlanting): nothing in the hands but landmines, FIRE marks a
	 *  place, nothing hurts, no tiring; EndPlanting gives the weapons back (does nothing otherwise). */
	void BeginPlanting();
	void EndPlanting();
	bool IsPlanting() const { return KeptArsenal.IsSet(); }
	/** The player's own weapons, also while planting. */
	const FArsenal& GetArsenalToSave() const { return KeptArsenal.IsSet() ? KeptArsenal.GetValue() : Arsenal; }
	/** What the last FIRE did while planting, shown for a moment (empty: nothing to say). */
	FString GetMarkMessage() const { return MarkMessageLeft > 0.f ? MarkMessage : FString(); }
	/** FIRE while planting: marks the place looked at. */
	void MarkMine();
	/** A new day / a loaded game: back to the spawn point, standing still. */
	void ResetToSpawn(const FTransform& Spawn);
	void SetHealth(float InHealth) { Health = FMath::Clamp(InHealth, 1.f, MaxHealth); }
	/** Health without the timed bonuses (what a save keeps). */
	float GetBaseMaxHealth() const;
	float GetHealthToSave() const { return FMath::Min(Health, GetBaseMaxHealth()); }
	/** MAX HEALTH upgrades bought in the shop (Shop::MaxHealthWith). A higher level gives the added health at once too. */
	int32 GetMaxHealthLevel() const { return MaxHealthLevel; }
	void SetMaxHealthLevel(int32 Level);
	/** Code invincibility10: on for Seconds (0 = off). */
	void SetInvincible(float Seconds) { InvincibleLeft = FMath::Max(0.f, Seconds); }
	bool IsInvincible() const { return InvincibleLeft > 0.f; }
	float GetInvincibleLeft() const { return InvincibleLeft; }
	/** Code addHealth10<N>: N more health and max health for Seconds, then the max goes back down. */
	void AddHealthBonus(float Amount, float Seconds);
	/** Seconds until the last timed health bonus runs out (0 = none). */
	float GetHealthBonusLeft() const;
	/** A shot / blast of ours hurt an enemy (HUD hit marker; the hired soldier may see it, AAllySoldier). */
	void ShowHitMarker() { OnHitEnemy(); }
	/** The hired soldier turned on the player and shot them: dead (unless invincible). */
	void ShotByTraitor(AActor* Soldier);
	bool WasShotByAlly() const { return bShotByAlly; }
	/** End of a level: Amount more health (never past the max). */
	void Heal(float Amount);
	/** DASH (special item): a burst straight ahead. False if the player doesn't have it, it isn't ready or can't be now. */
	bool TryDash();
	const DashRules::FDash& GetDash() const { return Dash; }
	/** The rage's extra damage (none without that special item); AEnemyBase::TakeDamage applies it. */
	const RageRules::FRage& GetRage() const { return Rage; }
	void SetRageForShots(float Bonus) { Rage.Bonus = Bonus; }
	/** GRAND CASTLE's survival, FURY picked up: everything the player does hurts GrandSurvival::FuryFactor times as much for so long. */
	void GiveFury(float Seconds) { FuryLeft = FMath::Max(FuryLeft, Seconds); }
	float GetFuryLeft() const { return FuryLeft; }
	float GetFuryFactor() const;
	/** 180 degree turn (the 180 button / T key): the view swings round in TurnTime seconds. */
	void TurnAround();
	static constexpr float TurnTime = 0.18f;
	bool IsTurning() const { return TurnLeft > 0.f; }

	/** Where recent hits came from (world positions) and how fresh they are (1 = just now): the HUD's red arrows. */
	struct FDamageArrow
	{
		FVector From = FVector::ZeroVector;
		float Fresh = 0.f;
	};
	const TArray<FDamageArrow>& GetDamageArrows() const { return DamageArrows; }

	/** Top walking speed (cm/s): FCreatureBrain::ChaseSpeed; the plain spear creature runs at 90% of it (VariantRules). */
	static constexpr float WalkSpeed = 770.f;
	/** Jumps run at twice the real-world pace: same height, up and down in half the time (gravity goes with the square).
	 *  Every other fall that isn't a throw uses the same gravity, so coming down always looks the same. */
	static constexpr float JumpPace = 2.f;
	static constexpr float JumpGravity = JumpPace * JumpPace;
	/** Jump speed of a high (energy) jump: twice the old 470 cm/s jump's height (height ~ speed squared). */
	static constexpr float HighJumpSpeed = 665.f * JumpPace;
	/** JUMP pressed this shortly before landing still jumps, on landing. */
	static constexpr float JumpBufferSeconds = 0.2f;
	/** Off the ground without a jump (a bump taken at a run, a ledge) for less than this: can still jump. */
	static constexpr float JumpGraceSeconds = 0.2f;
	/** "Falling" without moving up or down for this long = held up by something too steep to stand on: can jump off it. */
	static constexpr float JumpStuckSeconds = 0.2f;

	virtual void LaunchCharacter(FVector LaunchVelocity, bool bXYOverride, bool bZOverride) override;
	virtual bool CanJumpWhileFalling() const override;
	virtual void OnJumped_Implementation() override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	bool IsDead() const { return Health <= 0.f; }
	bool IsSwimming() const { return bSwimming; }
	/** Ammo state of the weapon in hand. */
	const FRifleState& GetRifle() const { return Arsenal.State(); }
	const FArsenal& GetArsenal() const { return Arsenal; }
	/** The blaster's heat (HUD bar) and smoke (can't fire while it smokes). */
	const FBlasterHeat& GetBlasterHeat() const { return BlasterHeat; }
	/** 0..1, fades after being hit (HUD red flash). */
	float GetHurtFlash() const { return HurtFlash; }
	/** 1 as a landmine goes off under the player, fading to 0 (LandmineRules::FlashSeconds). */
	float GetBlastFlash() const { return BlastFlash; }
	/** 0..1, fades after a shot hits an enemy (HUD hit marker). */
	float GetHitMarker() const { return HitMarker; }
	/** True while the crosshair is on a friendly (non-enemy) creature: the HUD draws it green. */
	bool IsAimingAtFriendly() const;
	/** The crosshair is on (or just next to) a living enemy within the weapon's AUTO FIRE range. */
	bool IsAimingAtEnemy(float RangeCm) const;
	/** A red barrel so close that its blast would hurt the player stands where this gun's shots go: AUTO FIRE holds back. */
	bool IsBarrelInFrontOfGun(const FWeaponSpec& Spec) const;

	UPROPERTY(EditAnywhere, Category = "Player")
	float MaxHealth = 240.f;
	int32 MaxHealthLevel = 0;
	/** The lake's crocodile: strikes the moment the feet are 35 cm+ deep in the lake (CrocodileRules). */
	CrocodileRules::FWatch CrocWatch;
	/** Hidden landmines on the Lake map (top of the brick house). */
	LandmineRules::FWatch LandmineWatch;
	/** Called by the crocodile when its jaws shut: dead at once (unless invincible: then let go again). */
	void EatenByCrocodile(AActor* Croc);
	/** True once the crocodile got the player (the death screen says so). */
	bool WasEatenByCrocodile() const { return bEatenByCroc; }
	/** Lake map landmine explosion (brick house roof): dead at once unless invincible. */
	/** bEffects false: the blast is already seen and heard (ALandmine). */
	void KilledByLandmine(const FVector& BlastCenter, bool bEffects = true);
	bool WasKilledByLandmine() const { return bKilledByLandmine; }
	/** CASTLE DEFENCE: a big-winged flyer threw the player off the castle (dead; invincible: back to the spawn). */
	void ThrownOffCastle(AActor* Flyer);
	bool WasThrownOffCastle() const { return bThrownOffCastle; }
	/** CASTLE DEFENCE: the player walked or jumped off the castle (dead; invincible: back to the spawn). */
	void FellOffCastle();
	bool WasFellOffCastle() const { return bFellOffCastle; }
	/** A rocket / grenade / dynamite / C4 of the player's own went off here: hurts when too close (SelfDamageAt), not
	 *  through solid cover. */
	void HurtByOwnBlast(const FVector& Center, float BlastRadius);
	bool WasKilledByOwnBlast() const { return bKilledByOwnBlast; }

	static constexpr float BaseMaxHealth = 240.f;

protected:
	virtual void BeginPlay() override;

private:
	void FireShot();
	void FireTraces(const FWeaponSpec& Spec);
	void FireShock(const FWeaponSpec& Spec);
	void TickShockStream(float DeltaSeconds);
	void FireBlast(const FWeaponSpec& Spec);
	void FireWall(const FWeaponSpec& Spec);
	void FireExplosive(const FWeaponSpec& Spec);
	void FireConfusion(const FWeaponSpec& Spec);
	void FireSwap(const FWeaponSpec& Spec);
	/** Puts a red barrel down where the player looks (ABarrel::FindSpot). */
	void PutBarrel();
	/** The shock gun's stream sets off the red barrels in its cone. */
	void ShockBarrels(const FVector& Start, const FVector& Aim, float RangeCm, float CosCone) const;
	void SwapPlaces(AEnemyBase* Enemy);
	void FireWire(const FWeaponSpec& Spec);
	void TickWire(float DeltaSeconds);
	void DrawWire(float DeltaSeconds);
	void TickEating(float DeltaSeconds);
	void TickDash(float DeltaSeconds);
	void StopDash();
	void TickRage(float DeltaSeconds);
	/** Dark laser in hand: nothing can be seen past SpecialRules::DarkVisionCm. */
	void UpdateDarkness();
	/** What the crosshair points at: a thin trace, then a fat one so a near miss of an enemy still counts. */
	bool TraceTool(float RangeCm, float FatCm, FHitResult& Hit, FVector& OutEnd) const;
	/** Jumps if JUMP was pressed a moment ago and it is possible now. */
	void TryWantedJump();
	void TickJump(float DeltaSeconds);
	/** The faster gravity of a jump, on / off (falls, blasts and throws keep the normal one). */
	void SetJumpGravity(bool bOn);
	float JumpWantedLeft = 0.f;
	float JumpGraceLeft = 0.f;
	float JumpStuckTime = 0.f;
	float LastJumpTickZ = 0.f;
	bool bJumpGravity = false;
	bool bThrown = false; // in the air because something threw the player
	bool bGraceJump = false; // the jump under way was allowed by the grace time
	/** Jump boots on / off. */
	void UpdateJumpPerk();
	void UpdateCodes(float DeltaSeconds);
	/** Muzzle fire for this many seconds, Size x the pistol's (bigger guns, bigger flames). */
	void StartMuzzleFire(float Seconds, float Size);
	void UpdateMuzzleFire(float DeltaSeconds);
	AShotEffects* Effects();
	void UpdateFootsteps(float DeltaSeconds);
	void PlayFootstep();
	/** Bolts use the blue lightning or the red blaster beam material. */
	void SetBoltStyle(bool bRed);
	bool DealPointDamage(const FHitResult& Hit, float Damage, const FVector& Dir);
	/** Our weapon hurt an enemy: hit marker, and the hired soldier notices what it was. */
	void OnHitEnemy();
	void UpdateSwimming(float DeltaSeconds);
	void BuildViewModel();
	void OnWeaponChanged();
	void ShowWeapon();
	FVector MuzzleWorld() const;
	void UpdateBolts(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	/** A black ring just in front of the camera where the HUD paints the black round the sniper's scope: the graphics chip
	 *  then leaves out everything behind it (more than half of the picture). Made at the first look through a scope. */
	UPROPERTY(Transient)
	TObjectPtr<class UProceduralMeshComponent> ScopeMask;
	void UpdateScopeMask();

	/** The torch: at night a beam lights (and throws real shadows) where the player looks. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class USpotLightComponent> Torch;
	void UpdateTorch();
	bool bTorchWasOn = true;
	mutable bool bCachedAimFriendly = false;
	mutable double LastFriendlyAimTrace = -10.0;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> GunRoot;

	/** Muzzle fire: a bright core, a long forward flame and side petals (all under one root at the muzzle). */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> FireRoot;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> FireParts;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FireCoreMat;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FireOuterMat;

	float StepDistance = 0.f;
	bool bWasOnGround = true;

	/** One root per weapon kind (EWeapon) under GunRoot; only the one in hand is visible. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> WeaponRoots;

	/** Pool of thin glowing boxes (world space) that draw the shock gun's lightning. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BoltSegments;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BlueBoltMat;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> RedBoltMat;

	/** Red fireball where a blaster shot lands. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ImpactFlash;

	FArsenal Arsenal;
	TOptional<FArsenal> KeptArsenal; // set while planting
	FString MarkMessage;
	float MarkMessageLeft = 0.f;
	FStamina Stamina;
	FBlasterHeat BlasterHeat;
	/** Grey puffs rising from the blaster's muzzle while it smokes (world space). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> SmokePuffs;
	float SmokeClock = 0.f;
	void UpdateBlasterSmoke(float DeltaSeconds);
	bool bRedBolts = false;
	float ImpactTime = 0.f;
	/** Shock bolts: end points in world space (they start at the muzzle); re-jagged every frame while shown. */
	TArray<FVector> BoltEnds;
	float BoltTime = 0.f;
	float KnifeSwing = 0.f;
	float SwitchDip = 0.f;
	bool bAiming = false;
	float AimBlend = 0.f;
	/** Aimed further than this = looking through the scope. */
	static constexpr float ScopeBlend = 0.85f;
	bool bWasScopeReload = false;
	TWeakObjectPtr<AWeaponPickup> NearbyPickup;
	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 240.f;
	UFUNCTION()
	void OnRep_Health(float OldHealth);
	/** Packed FCharacterLook replicated to the other phone; host always unpacks & sanitizes client input. */
	UPROPERTY(ReplicatedUsing = OnRep_CharacterLook)
	uint64 RepCharacterLook = 0;
	UFUNCTION()
	void OnRep_CharacterLook();
	UFUNCTION(Server, Reliable)
	void ServerSetCharacterLook(uint64 Packed);
	/** Currently held weapon (EWeapon) replicated as one byte so the other phone sees the real gun in hand. */
	UPROPERTY(ReplicatedUsing = OnRep_HeldWeapon)
	uint8 RepHeldWeapon = 0;
	UFUNCTION()
	void OnRep_HeldWeapon();
	UFUNCTION(Server, Reliable)
	void ServerSetHeldWeapon(uint8 Weapon);
	void SyncLocalCharacterLook();
	void SyncHeldWeapon();
	void ApplyCharacterLook();
	void ApplyHeldWeapon();
	void ApplyViewModelWeaponColor(uint16 WeaponColor);
	bool bLocalLookSynced = false;
	uint16 AppliedViewWeaponColor = 0;
	/** Joined phone: our shot hit this enemy; the host deals the damage (bHead: a headshot, x2). */
	UFUNCTION(Server, Reliable)
	void ServerHitEnemy(AEnemyBase* Enemy, float Damage, FVector_NetQuantizeNormal Dir, bool bHead);
	/** Our gun went off (where the bullets landed): the other phone draws the tracers and plays the shot. */
	UFUNCTION(Server, Unreliable)
	void ServerShot(uint8 Weapon, const TArray<FVector_NetQuantize>& Ends);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShot(uint8 Weapon, const TArray<FVector_NetQuantize>& Ends);
	void ShareShot(const TArray<FVector_NetQuantize>& Ends);
	/** The host hurt us: the red arrow pointing where it came from. */
	UFUNCTION(Client, Reliable)
	void ClientHurtFrom(FVector From);
	UFUNCTION(Client, Reliable)
	void ClientRevive(FVector Location, float Yaw);
	UFUNCTION(Client, Reliable)
	void ClientRefill();
	UFUNCTION(Client, Unreliable)
	void ClientBlastMarker();
	/** Our grenade, rocket, C4 ...: the host throws the real one, the other phones show a picture of it. */
	void ShareBomb(EWeapon Kind, const FVector& From, const FVector& Velocity);
	UFUNCTION(Server, Reliable)
	void ServerBomb(uint8 Kind, FVector_NetQuantize From, FVector_NetQuantize Velocity);
	UFUNCTION(NetMulticast, Reliable)
	void MulticastBomb(uint8 Kind, FVector_NetQuantize From, FVector_NetQuantize Velocity);
	UFUNCTION(Server, Reliable)
	void ServerDetonate();
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDetonate();
	UFUNCTION(Server, Reliable)
	void ServerBlasterBlast(FVector_NetQuantize Center);
	/** Joined phone: what the shock gun's stream has done since it was last sent. */
	TMap<TWeakObjectPtr<AEnemyBase>, float> ShockDue;
	void SendShockDamage();
	/** Joined phone: the flyer carrying us. */
	TWeakObjectPtr<AActor> GrabbedBy;
	double RevivedAt = -10.0;
	int32 MultiGrenades = 0;
	/** Our wall: it rises on every phone (the host's stops the creatures, each phone's own its player and shots). */
	UFUNCTION(Server, Reliable)
	void ServerRaiseWall(FVector_NetQuantize Base, float Yaw);
	UFUNCTION(NetMulticast, Reliable)
	void MulticastRaiseWall(FVector_NetQuantize Base, float Yaw);
	int32 Grenades = 0;
	bool bGrenadeBag = false;
	double LastGrenade = -10.0;
	void RefillAll();
	void AddDamageArrow(const FVector& From);
	/** What the other player sees of us: the created 3D character holding their real weapon (never drawn for ourselves). */
	void BuildThirdPersonBody();
	FVector ThirdPersonMuzzle() const;
	UPROPERTY(Transient)
	TObjectPtr<UCharacterFigureComponent> CharacterFigure;
	bool bNetworked = false;
	/** SURVIVAL MULTIPLAYER square: pistol + knife + shotgun, the pistol never runs out. */
	bool bMultiplayer = false;
	bool bWaveWeapons = false;
	bool bEndlessShotgun = false;
	bool bWantsFire = false;
	/** FIRE went down since the last tick (the wire gun and the swap gun shoot once per press). */
	bool bFirePressed = false;
	/** FIRE is down and the weapon in hand has no bullets at all. */
	bool bNoAmmo = false;
	float NoRoomLeft = 0.f;
	/** The reload whose sound was started last: its weapon, and the time left of it at the last tick. */
	EWeapon ReloadWeapon = NoWeapon;
	float LastReloadLeft = 0.f;
	void UpdateReloadSound();
	bool bWired = false;
	/** What the hook sits in: a moving thing (WireActor, local point) or a fixed point. */
	TWeakObjectPtr<AActor> WireActor;
	FVector WirePoint = FVector::ZeroVector;
	/** Seconds a missed wire stays drawn. */
	float WireMissTime = 0.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> WireLine;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> WireHook;
	DashRules::FDash Dash;
	RageRules::FRage Rage;
	float FuryLeft = 0.f;
	/** The dash's push in the movement component (a root motion source). */
	uint16 DashPush = 0;
	ThighRules::FEating Eating;
	bool bEating = false;
	float EatBlend = 0.f;
	float BiteNod = 0.f;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> MeatPivot;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> DarkShells;
	/** Continuous Shock stream: fractional ammo accumulator + splash timer + crackle sound clock. */
	double LastShockSound = -10.0;
	int32 ShockZaps = 0;
	float ShockAmmoCarry = 0.f;
	float ShockSplashAccum = 0.f;
	bool bSwimming = false;
	/** Held by the crocodile: from its strike until its jaws shut. */
	bool bCrocHolding = false;
	bool bEatenByCroc = false;
	bool bKilledByLandmine = false;
	bool bShotByAlly = false;
	bool bThrownOffCastle = false;
	bool bFellOffCastle = false;
	bool bKilledByOwnBlast = false;
	void LoseHealth(float Amount, const TCHAR* By);
	/** Degrees of the 180 turn still to go. */
	float TurnLeft = 0.f;
	float Recoil = 0.f;
	float FlashTime = 0.f;
	float FlashDuration = 0.1f;
	float FlashSize = 1.f;
	TArray<FVector> FireJitter; // per part, re-rolled every shot
	TWeakObjectPtr<AShotEffects> ShotFxActor;
	float HurtFlash = 0.f;
	float BlastFlash = 0.f;
	FViewShake ViewShake;
	float HitMarker = 0.f;
	float InvincibleLeft = 0.f;
	struct FHealthBonus
	{
		float Amount = 0.f;
		float Left = 0.f;
	};
	TArray<FHealthBonus> HealthBonuses;
	TArray<FDamageArrow> DamageArrows;
	float BobPhase = 0.f;
};
