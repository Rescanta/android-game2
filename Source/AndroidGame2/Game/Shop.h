#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

/** Shop rules between days: prices, upgrades, selling (plain C++, unit tested). Money is in euros. */
namespace Shop
{
	/** The first level of any upgrade costs this; each further level 10% more (400, 440, 484, ...). */
	constexpr int32 FirstUpgradeCost = 400;
	/** Reload speed and fire rate stop at this level; damage and max ammo go on for ever. */
	constexpr int32 MaxCappedLevel = 5;

	/** The machine gun's first upgrade costs this (then 10% more each, like the others). */
	constexpr int32 MachineGunFirstUpgradeCost = 800;
	/** Every upgrade of the confusion gun (one more bullet a day) costs this, whatever its level. */
	constexpr int32 ConfusionUpgradeCost = 30000;

	ANDROIDGAME2_API int32 UpgradeCost(int32 CurrentLevel);
	/** The price for this weapon (the confusion gun and the machine gun have their own). */
	ANDROIDGAME2_API int32 UpgradeCost(EWeapon Weapon, int32 CurrentLevel);
	/** False when the upgrade does not apply to the weapon (the knife has no ammo...). The wall gun has only one:
	 *  WALL LENGTH, kept in the Damage slot (WallRules::WidthWith). */
	ANDROIDGAME2_API bool HasUpgrade(EWeapon Weapon, EUpgrade Upgrade);
	/** The same for a weapon of this arsenal: no more damage for any of them in the BIG CASTLE (a longer wall or wire isn't damage). */
	ANDROIDGAME2_API bool HasUpgrade(const FArsenal& Arsenal, EWeapon Weapon, EUpgrade Upgrade);
	ANDROIDGAME2_API bool IsMaxed(EUpgrade Upgrade, int32 Level);
	/** ... with bDamageCapped (SURVIVAL's FOG, user's wish) DAMAGE ends at MaxCappedLevel too (not the wall gun's WALL LENGTH). */
	ANDROIDGAME2_API bool HasMaxLevel(EWeapon Weapon, EUpgrade Upgrade, bool bDamageCapped);
	ANDROIDGAME2_API const TCHAR* UpgradeName(EUpgrade Upgrade);
	/** The name shown for this weapon (the wall gun's Damage slot is "WALL LENGTH"). */
	ANDROIDGAME2_API const TCHAR* UpgradeName(EWeapon Weapon, EUpgrade Upgrade);
	/** The stat as shown in the shop, upgrades included ("44", "1.09 s", "264"). */
	ANDROIDGAME2_API FString UpgradeValueText(EWeapon Weapon, EUpgrade Upgrade, const FWeaponUpgrades& Levels);

	/** What a weapon is worth new (euros). */
	ANDROIDGAME2_API int32 BaseValue(EWeapon Weapon);
	/** Selling gives half its value back, plus half of what its upgrades cost. */
	ANDROIDGAME2_API int32 SellPrice(EWeapon Weapon, const FWeaponUpgrades& Levels);

	/** A new game opens the shop first with this much money. */
	constexpr int32 StartingEuros = 5000;
	/** Every weapon costs this, except the pistol (PistolPrice) and the laser gun (LaserPrice). */
	constexpr int32 WeaponPrice = 12000;
	constexpr int32 PistolPrice = 4000;
	constexpr int32 LaserPrice = 40000;

	/** HEAL (every mode's shop): 40% of the max health back for 200, once each time the shop comes up. */
	constexpr int32 HealPrice = 200;
	constexpr float HealFraction = 0.4f;
	/** How much a HEAL gives (never past the max); 0 = already full. */
	inline float HealAmount(float Health, float MaxHealth) { return FMath::Clamp(MaxHealth - Health, 0.f, MaxHealth * HealFraction); }
	/** MAX HEALTH (every mode's shop, no limit): +10% of the max health now; the first costs this, each further one 10% more than the last. */
	constexpr int32 FirstMaxHealthCost = 4000;
	ANDROIDGAME2_API int32 MaxHealthCost(int32 CurrentLevel);
	/** The max health with Level such upgrades, in whole points (240, 264, 290, 319...). */
	ANDROIDGAME2_API float MaxHealthWith(float Base, int32 Level);
	/** CASTLE DEFENCE: the minimap of the castle, for the rest of the game. */
	constexpr int32 CastleMapPrice = 20000;

	/** What can be bought, in shop order (every weapon; the knife is carried from the start). */
	ANDROIDGAME2_API const TArray<EWeapon>& BuyList();
	/** 0 = not for sale. */
	ANDROIDGAME2_API int32 BuyPrice(EWeapon Weapon);

	/** One magazine of bullets (pistol 25, rifle 50, shotgun / sniper rifle 100, machine gun 150, wall gun 2000); 0 = its ammo is not sold. */
	ANDROIDGAME2_API int32 MagazinePrice(EWeapon Weapon);

	/** Filling up the weapon in Slot: only the missing ammo is paid for, at the price of its magazines, or, when it has
	 *  none for sale (rockets, grenades, laser...), the missing share of half its price. 0 = full, or it has no ammo. */
	ANDROIDGAME2_API int32 RefillPrice(const FArsenal& Arsenal, int32 Slot);

	enum class EResult : uint8 { Ok, NotEnoughMoney, Maxed, NotAvailable, NoFreeSlot, LastWeapon, AlreadyOwned, AlreadyUsed, CantSell, NoUpgrades };
	/** Can't be bought again to refill it: the wall gun (its shot is sold as a magazine), the knife (no ammo). */
	inline bool IsOneOnly(EWeapon Weapon) { return Weapon == EWeapon::WallGun || Weapon == EWeapon::Knife; }
	ANDROIDGAME2_API const TCHAR* ResultText(EResult Result);

	/** Raise one stat of the weapon in Slot one level, paying from Money. */
	ANDROIDGAME2_API EResult Upgrade(FArsenal& Arsenal, int32 Slot, EUpgrade Upgrade, int32& Money, bool bDamageCapped = false);
	/** Takes every upgrade off and pays back all they cost (instinct chosen for a new round with the gear kept). Returns the euros. */
	ANDROIDGAME2_API int32 RefundUpgrades(FArsenal& Arsenal, int32& Money);
	/** What these upgrade levels cost. */
	ANDROIDGAME2_API int32 UpgradesCost(EWeapon Weapon, const FWeaponUpgrades& Levels);
	/** Sell the weapon in Slot (never the last one carried). */
	ANDROIDGAME2_API EResult Sell(FArsenal& Arsenal, int32 Slot, int32& Money);
	/** Buy a weapon: it goes into the first free slot; buying one already carried fills its ammo up again instead,
	 *  for RefillPrice (Maxed when full; the wall gun and the knife: AlreadyOwned).
	 *  OutSlot = where it went. */
	ANDROIDGAME2_API EResult Buy(FArsenal& Arsenal, EWeapon Weapon, int32& Money, int32& OutSlot);
	/** One magazine for the gun in Slot (Maxed when it can't carry more). */
	ANDROIDGAME2_API EResult BuyMagazine(FArsenal& Arsenal, int32 Slot, int32& Money);
	/** HEAL: Health goes up by HealAmount (Maxed when already full). bUsed = already bought in this shop
	 *  (AlreadyUsed then); set by a heal that goes through. */
	ANDROIDGAME2_API EResult BuyHeal(float& Health, float MaxHealth, int32& Money, bool& bUsed);
	/** MAX HEALTH: Level goes up by one, paid from Money. */
	ANDROIDGAME2_API EResult BuyMaxHealth(int32& Level, int32& Money);
}
