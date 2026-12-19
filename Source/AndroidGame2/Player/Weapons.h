#pragma once

#include "CoreMinimal.h"

/** Every weapon there is. The player carries at most FArsenal::MaxWeapons of them. */
enum class EWeapon : uint8
{
	Pistol,
	Shock,   // electricity gun: a wide crackling cone that hits every creature in it
	Shotgun,
	Knife,
	Sniper,  // not carried at the start: lies on the ground near the spawn point
	Blaster, // small red handgun (also near the spawn): explosive blast that knocks the shooter back ~5 m
	WallGun, // big gun (also near the spawn): each shot raises a white brick wall where it lands (WallRules)
	Count
};

/** Fixed stats of one weapon (plain data, unit tested). */
struct ANDROIDGAME2_API FWeaponSpec
{
	const TCHAR* Name = TEXT("");
	int32 MagazineSize = 0;     // 0 = no ammo (melee)
	float FireInterval = 0.2f;  // seconds between shots/swings
	float ReloadTime = 0.f;
	float Damage = 0.f;         // per pellet / per creature hit
	int32 Pellets = 1;          // shotgun: traces per shot
	float SpreadDegrees = 0.f;  // shotgun: max pellet deviation from the crosshair
	float RangeCm = 0.f;
	float ConeHalfAngleDegrees = 0.f; // shock gun: everything inside this cone (and range) is hit
	float AimFov = 0.f;         // field of view while aiming; 0 = can't aim (knife)
	bool bScope = false;        // aiming looks through a scope (sniper)
	float BlastRadiusCm = 0.f;  // blaster: explosion at the impact point...
	float BlastDamage = 0.f;    // ...hurting every creature within the radius
	float KnockbackSpeed = 0.f; // blaster: launches the shooter opposite to the aim (cm/s)
	bool bBuildsWall = false;   // wall gun: no damage, raises a brick wall where the shot lands

	/** Launch velocity that pushes the shooter away from where they aim (straight up when aiming down). Horizontal
	 *  shots get a little lift so the player leaves the ground and actually flies back. */
	FVector KnockbackVelocity(const FVector& AimDir) const;

	bool IsMelee() const { return MagazineSize <= 0; }
	bool IsCone() const { return ConeHalfAngleDegrees > 0.f; }
	bool CanAim() const { return AimFov > 0.f; }

	static const FWeaponSpec& Get(EWeapon Weapon);
};

/** Ammo/fire-rate/reload rules of one weapon, as plain data + logic (unit tested). Defaults = the pistol. */
struct ANDROIDGAME2_API FRifleState
{
	int32 MagazineSize = 12;
	int32 Ammo = 12;
	float FireInterval = 0.22f;
	float ReloadTime = 1.2f;
	float Cooldown = 0.f;
	float ReloadLeft = 0.f;

	static FRifleState FromSpec(const FWeaponSpec& Spec);

	bool IsMelee() const { return MagazineSize <= 0; }
	bool IsReloading() const { return ReloadLeft > 0.f; }
	/** Advance time; finishes a reload when its timer runs out. */
	void Tick(float DeltaSeconds);
	/** Try to fire one shot (or swing) now. Starts a reload automatically when the magazine runs dry. */
	bool TryFire();
	/** Start reloading (ignored when full, already reloading or melee). */
	bool StartReload();
};

/** The (up to 4) weapons the player carries, one per slot, and which slot is in hand. */
struct ANDROIDGAME2_API FArsenal
{
	static constexpr int32 MaxWeapons = 4;
	/** Seconds to bring a weapon up after switching (can't fire meanwhile). */
	static constexpr float SwitchTime = 0.3f;

	/** Starts with pistol, shock gun, shotgun and knife. */
	FArsenal();

	int32 GetSlot() const { return Slot; }
	EWeapon GetCurrent() const { return Slots[Slot]; }
	EWeapon GetWeaponInSlot(int32 Index) const { return Slots[FMath::Clamp(Index, 0, MaxWeapons - 1)]; }
	const FWeaponSpec& GetSpec() const { return FWeaponSpec::Get(GetCurrent()); }
	FRifleState& State() { return States[Slot]; }
	const FRifleState& State() const { return States[Slot]; }
	const FRifleState& StateOfSlot(int32 Index) const { return States[FMath::Clamp(Index, 0, MaxWeapons - 1)]; }
	bool Has(EWeapon Weapon) const;

	/** Next slot, wrapping round. */
	void SwitchNext();
	/** Take this slot's weapon in hand (no-op if already holding it). A reload in progress is cancelled. */
	void SelectSlot(int32 Index);
	/** Pick up a weapon: it replaces the one in hand (fully loaded, after the switch delay). Returns the weapon
	 *  that was dropped. */
	EWeapon TakeWeapon(EWeapon Weapon);
	void Tick(float DeltaSeconds) { State().Tick(DeltaSeconds); }

private:
	EWeapon Slots[MaxWeapons];
	FRifleState States[MaxWeapons];
	int32 Slot = 0;
};

/** Pick-up rules (plain C++, unit tested). */
namespace PickupRules
{
	/** How close (cm, 2D) the player must be for the TAKE button to appear. */
	constexpr float TakeRadius = 260.f;
	/** A pick-up shines a column of light (BeaconHeight tall, BeaconDiameter across) while the player is further away
	 *  than this (cm), so it can be found again. */
	constexpr float BeaconDistance = 1500.f;
	constexpr float BeaconHeight = 150.f;
	constexpr float BeaconDiameter = 100.f;
	inline bool ShowBeacon(const FVector& Player, const FVector& Pickup)
	{
		return FVector::DistSquared2D(Player, Pickup) > BeaconDistance * BeaconDistance;
	}
	inline bool InReach(const FVector& Player, const FVector& Pickup)
	{
		return FVector::DistSquared2D(Player, Pickup) <= TakeRadius * TakeRadius && FMath::Abs(Player.Z - Pickup.Z) < 250.f;
	}
}

/** Wall gun: where its brick wall goes (plain C++, unit tested). */
namespace WallRules
{
	constexpr float WidthCm = 550.f;
	constexpr float HeightCm = 300.f;
	constexpr float ThicknessCm = 40.f;
	/** Walls standing at once; the oldest crumbles when a new one goes up. */
	constexpr int32 MaxWalls = 10;
	/** Never closer than this to the shooter (2D, cm), so the wall can't box the player in. */
	constexpr float MinDistanceCm = 220.f;
	/** Seconds the wall takes to rise out of the ground. */
	constexpr float RiseTime = 0.3f;

	/** Where the wall stands (its bottom centre, Z = Target.Z) and its yaw (degrees): across the line from the shooter,
	 *  its face towards them. Target = where the shot landed. */
	ANDROIDGAME2_API FVector Placement(const FVector& Shooter, const FVector& Target, float& OutYawDegrees);
}
