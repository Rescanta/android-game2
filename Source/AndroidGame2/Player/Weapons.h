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
	Rocket,  // rocket launcher (shop only): a slow rocket that explodes for 8000
	C4,      // sticky charges (on the ground near the spawn): thrown, then all set off with DETONATE
	Grenade, // round hand grenade (on the ground): bounces, goes off after a fuse
	LongGrenade, // stick grenade (on the ground): thrown further, a bigger bang
	Dynamite,    // bundle of sticks with a burning fuse (shop only)
	Laser,       // laser gun (shop): a straight red beam that hits at once, very powerful
	MachineGun,  // machine gun (shop): fires as long as FIRE is held (like the gunner ally's)
	// The SPECIAL ITEMS (SpecialRules): only in the Lake days, never sold in the shop.
	EndlessBlaster, // no heat, never runs out or reloads; a quarter of the damage, twice the kick distance
	EndlessWallGun, // never runs out or reloads
	EndlessSniper,  // endless bullets, but the magazine has to be reloaded
	Confusion,      // the enemy hit fights the other enemies from then on; one shot a day (+1 per upgrade)
	WireGun,        // a wire that catches anything within 30 m and pulls the player there; FIRE lets go
	DeathKnife,     // kills any enemy with one stab
	SwapGun,        // big white bullets: the player and the enemy hit change places
	DarkLaser,      // endless laser, but the player sees only 10 m while holding it
	Headhunter,     // a pistol of half the damage, +1 for good with every kill by headshot
	JumpBoots,      // never in a slot: 3x higher jumps and a double jump
	Thighs,         // 5 chicken thighs a day, 50 health each when slowly eaten; can't be sold or swapped away
	// Added later, at the END: saved games keep weapons by number, so nothing may ever move.
	Rifle,          // an ordinary weapon (IsSpecialItem): the game's very first gun, brought back
	EndlessRifle,   // special: a rifle with endless bullets, but the magazine has to be reloaded
	Dash,           // special, never in a slot: a button that shoots the player forward (DashRules)
	Instinct,       // special, never in a slot, all 14 days: health comes back, the map shows every enemy; no upgrades (InstinctRules)
	Rage,           // special, never in a slot: enemies close by raise the player's damage (RageRules)
	Landmines,      // special, never in a slot, missions 1-11: places marked on foot before each mission, mines there in the next one (MineRules, ALandmine)
	Barrels,        // special: 2 red barrels a day to put down; one blows up when anything hits it (BarrelRules)
	Count
};

/** The ordinary weapons (shop, castle floor): all before the first special item, and the rifle. */
constexpr int32 NumNormalWeapons = int32(EWeapon::EndlessBlaster) + 1;

/** An empty carry slot (after selling its weapon). */
constexpr EWeapon NoWeapon = EWeapon::Count;

constexpr bool IsSpecialItem(EWeapon Weapon) { return Weapon >= EWeapon::EndlessBlaster && Weapon != EWeapon::Rifle && Weapon != NoWeapon; }
/** The ordinary weapon this one looks, sounds and handles like (itself if it is one of a kind). */
constexpr EWeapon LooksLike(EWeapon Weapon)
{
	switch (Weapon)
	{
	case EWeapon::EndlessBlaster: return EWeapon::Blaster;
	case EWeapon::EndlessWallGun: return EWeapon::WallGun;
	case EWeapon::EndlessSniper: return EWeapon::Sniper;
	case EWeapon::EndlessRifle: return EWeapon::Rifle;
	case EWeapon::DeathKnife: return EWeapon::Knife;
	case EWeapon::DarkLaser: return EWeapon::Laser;
	case EWeapon::Headhunter: return EWeapon::Pistol;
	default: return Weapon;
	}
}

/** What the shop can raise on each weapon (Shop.h has the prices). */
enum class EUpgrade : uint8 { Damage, ReloadSpeed, FireRate, MaxAmmo, Count };

/** Upgrade levels of one kind of weapon. Each level adds 10% of the current value (so x1.1 per level). */
struct ANDROIDGAME2_API FWeaponUpgrades
{
	int32 Level[int32(EUpgrade::Count)] = {};

	int32 Get(EUpgrade U) const { return Level[int32(U)]; }
	/** x1.1 per level: damage and max ammo multiply by it, reload time and time between shots divide by it. */
	float Factor(EUpgrade U) const { return FMath::Pow(1.1f, float(Get(U))); }
	bool IsZero() const;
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
	int32 TotalAmmo = 240;      // bullets carried in all (magazine included); 0 for melee
	float ProjectileSpeed = 0.f; // rocket / thrown explosives: launch speed (cm/s); 0 = hitscan
	float FuseSeconds = 0.f;    // thrown: seconds to the bang; 0 = on impact; < 0 = waits for DETONATE (C4)
	bool bEndlessMagazine = false; // never runs out, never reloads
	bool bEndlessReserve = false;  // reloads as usual, but the bullets for it never run out
	bool bNoAutoFire = false;   // tools (wire gun, swap gun, confusion gun, food): only the FIRE button uses them
	int32 BulletsPerUpgrade = 0; // TOTAL BULLETS adds this many per level instead of 10% (confusion gun: 10% of 1 is nothing)

	/** Launch velocity that pushes the shooter away from where they aim (straight up when aiming down). Horizontal
	 *  shots get a little lift so the player leaves the ground and actually flies back. */
	FVector KnockbackVelocity(const FVector& AimDir) const;

	/** Most bullets carried with these upgrades (magazine included); 0 for melee. */
	int32 MaxAmmoWith(const FWeaponUpgrades& Upgrades) const;

	bool IsMelee() const { return MagazineSize <= 0; }
	bool IsCone() const { return ConeHalfAngleDegrees > 0.f; }
	/** Continuous beam/stream weapon (drains ammo & deals damage smoothly every frame while held). */
	bool IsContinuous() const { return IsCone(); }
	bool CanAim() const { return AimFov > 0.f; }
	bool IsProjectile() const { return ProjectileSpeed > 0.f; }
	/** Thrown by hand (grenades, C4, dynamite): falls under gravity, no gun model recoil. */
	bool IsThrown() const { return IsProjectile() && FuseSeconds != 0.f; }
	/** AUTO FIRE (settings) may pull the trigger: hitscan guns and the knife, not explosives / blaster / wall gun. */
	bool CanAutoFire() const { return !IsProjectile() && BlastRadiusCm <= 0.f && !bBuildsWall && !bNoAutoFire; }
	/** How far ahead AUTO FIRE looks for an enemy under the crosshair (cm). */
	float AutoFireRangeCm() const { return FMath::Min(RangeCm, 15000.f); }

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
	/** Bullets carried besides the magazine; reloading takes from here. */
	int32 Reserve = 228;
	/** Most bullets that can be carried (magazine + reserve). */
	int32 MaxTotal = 240;
	/** FWeaponSpec::bEndlessMagazine / bEndlessReserve. */
	bool bEndlessMagazine = false;
	bool bEndlessReserve = false;

	static FRifleState FromSpec(const FWeaponSpec& Spec, const FWeaponUpgrades& Upgrades = FWeaponUpgrades());

	int32 TotalAmmo() const { return Ammo + Reserve; }
	bool IsEmpty() const { return !IsMelee() && !bEndlessMagazine && !bEndlessReserve && Ammo + Reserve <= 0; }
	/** Full magazine and full reserve. */
	void Refill();
	/** New upgrade levels: faster shots / reloads now; a bigger max ammo comes filled up. */
	void ApplyUpgrades(const FWeaponSpec& Spec, const FWeaponUpgrades& Upgrades);

	bool IsMelee() const { return MagazineSize <= 0; }
	bool IsReloading() const { return ReloadLeft > 0.f; }
	/** While reloading the gun is taken down out of sight, stays there and comes up again: 0 = up, 1 = out of sight. */
	float Lowered() const
	{
		if (!IsReloading())
		{
			return 0.f;
		}
		const float Move = FMath::Max(0.01f, FMath::Min(0.3f, ReloadTime * 0.3f)); // seconds down, and up
		return FMath::SmoothStep(0.f, 1.f, FMath::Min(ReloadTime - ReloadLeft, ReloadLeft) / Move);
	}
	/** How much of the reload is done, 0..1 (the green bar on screen); 0 = not reloading. */
	float ReloadShare() const { return IsReloading() ? FMath::Clamp(1.f - ReloadLeft / FMath::Max(ReloadTime, 0.01f), 0.f, 1.f) : 0.f; }
	/** Advance time; finishes a reload when its timer runs out. */
	void Tick(float DeltaSeconds);
	/** Try to fire one shot (or swing) now. Starts a reload automatically when the magazine runs dry. */
	bool TryFire();
	/** TryFire would fire now (no reload / cooldown, ammo in the magazine). */
	bool CanFireNow() const { return !IsReloading() && Cooldown <= 0.f && (IsMelee() || Ammo > 0); }
	/** Start reloading (ignored when full, already reloading, melee or out of reserve bullets). */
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
	/** No weapons at all (every slot empty). */
	static FArsenal Empty();
	/** A new game: only the knife (more is bought in the start shop or picked up). */
	static FArsenal Starting();

	int32 GetSlot() const { return Slot; }
	EWeapon GetCurrent() const { return Slots[Slot]; }
	EWeapon GetWeaponInSlot(int32 Index) const { return Slots[FMath::Clamp(Index, 0, MaxWeapons - 1)]; }
	bool IsSlotEmpty(int32 Index) const { return GetWeaponInSlot(Index) == NoWeapon; }
	int32 NumCarried() const;
	/** Carried things that can hurt an enemy (not the food, nor the barrels, which something has to hit): the last one can't be sold. */
	int32 NumWeapons() const;
	/** The special item in this slot can't be sold or swapped for another one (the chicken thighs). */
	static bool IsBoundItem(EWeapon Weapon) { return Weapon == EWeapon::Thighs; }
	/** First empty slot, or INDEX_NONE. */
	int32 FirstEmptySlot() const;
	int32 FindSlot(EWeapon Weapon) const;
	const FWeaponSpec& GetSpec() const { return FWeaponSpec::Get(GetCurrent()); }
	FRifleState& State() { return States[Slot]; }
	const FRifleState& State() const { return States[Slot]; }
	const FRifleState& StateOfSlot(int32 Index) const { return States[FMath::Clamp(Index, 0, MaxWeapons - 1)]; }
	bool Has(EWeapon Weapon) const;

	/** Next slot, wrapping round, skipping empty slots. */
	void SwitchNext();
	/** The slot SwitchNext would go to (the current one when nothing else is carried). */
	int32 NextCarriedSlot() const;
	/** Take this slot's weapon in hand (no-op if already holding it). A reload in progress is cancelled. */
	void SelectSlot(int32 Index);
	/** Pick up a weapon: it replaces the one in hand (fully loaded, after the switch delay). Returns the weapon
	 *  that was dropped. */
	EWeapon TakeWeapon(EWeapon Weapon);
	/** Put a weapon (fully loaded) into a given slot, e.g. one bought in the shop. An empty hand takes it. */
	void SetSlot(int32 Index, EWeapon Weapon);
	/** Empty a slot (weapon sold). Returns what was there. The hand moves to a carried weapon. */
	EWeapon ClearSlot(int32 Index);
	void SetSlotState(int32 Index, const FRifleState& State) { States[FMath::Clamp(Index, 0, MaxWeapons - 1)] = State; }
	/** Guns get full ammo again (a new day); rockets, explosives and the guns whose magazines are bought
	 *  (Shop::MagazinePrice) only get more by buying or picking them up. */
	void RefillGuns();
	/** Picked up from the ground: only what fits in one magazine (PickupRules::GivesOneMagazine). */
	void LoadOneMagazine(int32 Index);
	/** Picked up from the ground with this many bullets in all: a full magazine, the rest besides it. */
	void LoadBullets(int32 Index, int32 Bullets);
	/** More bullets for a carried gun, up to its max. */
	void AddBullets(int32 Index, int32 Bullets);
	/** One more magazine of bullets into the reserve of this slot (up to its max). False if full / no gun. */
	bool AddMagazine(int32 Index);
	/** The weapon in that slot has all its ammo again (paid for in the shop: Shop::RefillPrice). */
	void RefillSlot(int32 Index);
	void Tick(float DeltaSeconds) { State().Tick(DeltaSeconds); }

	/** Upgrades per kind of weapon (kept while it is carried; selling it resets them). */
	const FWeaponUpgrades& GetUpgrades(EWeapon Weapon) const;
	void SetUpgrades(EWeapon Weapon, const FWeaponUpgrades& Upgrades);

	/** The jump boots are on (they take no slot). */
	bool bJumpBoots = false;
	/** The player can dash (takes no slot either). */
	bool bDash = false;
	/** Health always comes back and the map shows every enemy, but no weapon can be upgraded (InstinctRules). */
	bool bInstinct = false;
	/** Enemies close by raise the damage (RageRules). */
	bool bRage = false;
	/** Before every mission the player marks places for landmines (MineRules). */
	bool bLandmines = false;
	/** Special items that are never in a slot, just had or not. */
	static bool IsPerk(EWeapon Weapon) { return Weapon == EWeapon::JumpBoots || Weapon == EWeapon::Dash || Weapon == EWeapon::Instinct || Weapon == EWeapon::Rage || Weapon == EWeapon::Landmines; }
	bool HasPerk(EWeapon Weapon) const
	{
		switch (Weapon)
		{
		case EWeapon::JumpBoots: return bJumpBoots;
		case EWeapon::Dash: return bDash;
		case EWeapon::Instinct: return bInstinct;
		case EWeapon::Rage: return bRage;
		case EWeapon::Landmines: return bLandmines;
		default: return false;
		}
	}
	void SetPerk(EWeapon Weapon, bool bHave)
	{
		switch (Weapon)
		{
		case EWeapon::JumpBoots: bJumpBoots = bHave; break;
		case EWeapon::Dash: bDash = bHave; break;
		case EWeapon::Instinct: bInstinct = bHave; break;
		case EWeapon::Rage: bRage = bHave; break;
		case EWeapon::Landmines: bLandmines = bHave; break;
		default: break;
		}
	}
	/** The shop may upgrade weapons. */
	bool CanUpgrade() const { return !bInstinct; }
	/** BIG CASTLE (user's wish): the shop sells no more damage for any weapon; everything else can be upgraded. */
	bool bNoDamageUpgrades = false;
	/** Headhunter pistol: damage gained so far, 1 per enemy killed with it by headshot. */
	int32 HeadhunterBonus = 0;
	/** Damage of the weapon in hand (per pellet / per hit), upgrades included. */
	float Damage() const;
	float BlastDamage() const;
	/** Damage of one trigger pull of the weapon in hand: all pellets together, or its blast if bigger (upgrades included). */
	float ShotDamage() const { return FMath::Max(Damage() * GetSpec().Pellets, BlastDamage()); }

	/** Weapons that refill every day (not rockets / explosives, not the guns whose magazines are bought). */
	static bool RefillsDaily(EWeapon Weapon);

private:
	EWeapon Slots[MaxWeapons];
	FRifleState States[MaxWeapons];
	FWeaponUpgrades Upgrades[int32(EWeapon::Count)];
	int32 Slot = 0;
};

/**
 * The blaster overheats (plain C++, unit tested):
 *  - Each shot adds HeatPerShot; heat ALWAYS drains slowly at CoolPerSecond even while shooting / reloading.
 *  - At level-0 speeds (0.9 s fire, 2.0 s reload, 3-shot mag), ~20 non-stop shots fill the bar and trigger
 *    SmokeSeconds of lockout while smoke puffs from the muzzle.
 *  - Upgrading fire rate or reload speed leaves less time to cool between shots, so it overheats in FEWER
 *    non-stop shots.
 */
struct ANDROIDGAME2_API FBlasterHeat
{
	static constexpr int32 ShotsToSmoke = 20;      // approximate non-stop shots at level-0 blaster speeds
	static constexpr float HeatPerShot = 0.0975f;  // heat added per shot
	static constexpr float CoolPerSecond = 0.04f;  // passive cooling per second (even while shooting non-stop)
	static constexpr float SmokeSeconds = 6.f;

	float Heat = 0.f;        // 0..1 (the HUD bar)
	float SmokeLeft = 0.f;

	bool IsSmoking() const { return SmokeLeft > 0.f; }
	bool CanFire() const { return !IsSmoking(); }
	void OnShot()
	{
		Heat = FMath::Min(1.f, Heat + HeatPerShot);
		if (Heat >= 1.f - KINDA_SMALL_NUMBER)
		{
			Heat = 1.f;
			SmokeLeft = SmokeSeconds;
		}
	}
	void Tick(float DeltaSeconds, bool /*bReloading*/ = false)
	{
		if (IsSmoking())
		{
			SmokeLeft = FMath::Max(0.f, SmokeLeft - DeltaSeconds);
			Heat = SmokeLeft / SmokeSeconds; // the bar empties as it cools down
			return;
		}
		Heat = FMath::Max(0.f, Heat - CoolPerSecond * DeltaSeconds);
	}
};

/** Pick-up rules (plain C++, unit tested). */
namespace PickupRules
{
	/** How close (cm, 2D) the player must be for the TAKE button to appear. */
	constexpr float TakeRadius = 260.f;
	/** A pick-up always shines a column of light (BeaconHeight tall, BeaconDiameter across), near or far, topped by a
	 *  round sign with a coloured picture of the item that turns to face the player. */
	constexpr float BeaconHeight = 150.f;
	constexpr float BeaconDiameter = 100.f;
	/** Sign plate diameter (cm) up close, gap between the beam top and the sign. */
	constexpr float SignDiameter = 60.f;
	constexpr float SignGap = 10.f;
	/** The sign keeps its size up to SignGrowFrom (cm away), then grows with distance (up to MaxSignScale) so the
	 *  pictogram stays readable from across the map. */
	constexpr float SignGrowFrom = 1500.f;
	constexpr float MaxSignScale = 8.f;
	inline float SignScale(const FVector& Viewer, const FVector& Pickup)
	{
		return FMath::Clamp(FVector::Dist(Viewer, Pickup) / SignGrowFrom, 1.f, MaxSignScale);
	}
	/** These come with only one magazine when picked up (the rest is bought in the shop, Shop::MagazinePrice). */
	inline bool GivesOneMagazine(EWeapon Weapon) { return Weapon == EWeapon::Sniper || Weapon == EWeapon::Rifle || Weapon == EWeapon::Shotgun; }
	/** The two free guns lying near the Lake's spawn until they are taken (user's wish), and the bullets in all with each. */
	constexpr EWeapon StartGuns[] = { EWeapon::Sniper, EWeapon::Shotgun };
	constexpr int32 StartGunBullets = 40;
	/** The bit of a start gun in ALakeGameMode's / a save's StartGunsTaken (0 = not one of them). */
	inline int32 StartGunBit(EWeapon Weapon) { return Weapon == StartGuns[0] ? 1 : Weapon == StartGuns[1] ? 2 : 0; }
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
	/** Walls standing at once (the gun holds one wall: one shot, the next one is bought: Shop::MagazinePrice); a new one
	 *  makes the old one crumble. */
	constexpr int32 MaxWalls = 1;
	/** Blows of a giant's club (or the boss brute's axe) that bring a wall down; one arrow of the bow giant does. */
	constexpr int32 GiantStrikes = 3;
	/** The ENDLESS wall gun: this many stand at once (each is an actor with a moving mesh: not without end). */
	constexpr int32 MaxWallsEndless = 12;
	/** Wall width with the shop's WALL LENGTH upgrade (stored in the Damage upgrade slot: the wall gun has no damage). */
	inline float WidthWith(const FWeaponUpgrades& Upgrades) { return WidthCm * Upgrades.Factor(EUpgrade::Damage); }
	/** Never closer than this to the shooter (2D, cm), so the wall can't box the player in. */
	constexpr float MinDistanceCm = 220.f;
	/** Seconds the wall takes to rise out of the ground. */
	constexpr float RiseTime = 0.3f;

	/** Where the wall stands (its bottom centre, Z = Target.Z) and its yaw (degrees): across the line from the shooter,
	 *  its face towards them. Target = where the shot landed. */
	ANDROIDGAME2_API FVector Placement(const FVector& Shooter, const FVector& Target, float& OutYawDegrees);
}
