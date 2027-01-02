#include "Game/Shop.h"
#include "Player/SpecialItems.h"

namespace
{
	int32 UpgradeCostFrom(int32 First, int32 CurrentLevel)
	{
		return FMath::RoundToInt(First * FMath::Pow(1.1f, float(FMath::Max(0, CurrentLevel))));
	}
}

int32 Shop::UpgradeCost(int32 CurrentLevel)
{
	return UpgradeCostFrom(FirstUpgradeCost, CurrentLevel);
}

int32 Shop::UpgradeCost(EWeapon Weapon, int32 CurrentLevel)
{
	switch (Weapon)
	{
	case EWeapon::Confusion: return ConfusionUpgradeCost;
	case EWeapon::MachineGun: return UpgradeCostFrom(MachineGunFirstUpgradeCost, CurrentLevel);
	default: return UpgradeCost(CurrentLevel);
	}
}

bool Shop::HasUpgrade(EWeapon Weapon, EUpgrade Upgrade)
{
	if (Weapon == NoWeapon)
	{
		return false;
	}
	const FWeaponSpec& S = FWeaponSpec::Get(Weapon);
	if (S.bBuildsWall)
	{
		return Upgrade == EUpgrade::Damage; // WALL LENGTH only
	}
	switch (Weapon)
	{
	case EWeapon::Confusion: return Upgrade == EUpgrade::MaxAmmo; // one more bullet a day only
	case EWeapon::Headhunter: case EWeapon::JumpBoots: case EWeapon::Dash: case EWeapon::Thighs:
	case EWeapon::Instinct: case EWeapon::Rage: case EWeapon::Landmines: return false;
	case EWeapon::WireGun: return Upgrade == EUpgrade::Damage; // WIRE LENGTH only
	case EWeapon::Barrels: return Upgrade == EUpgrade::Damage; // always 6
	case EWeapon::DeathKnife: return Upgrade == EUpgrade::FireRate; // it kills anything already
	default: break;
	}
	switch (Upgrade)
	{
	case EUpgrade::Damage: return S.Damage > 0.f || S.BlastDamage > 0.f;
	case EUpgrade::ReloadSpeed: return !S.IsMelee() && S.ReloadTime > 0.f;
	case EUpgrade::FireRate: return true;
	case EUpgrade::MaxAmmo: return !S.IsMelee() && !S.bEndlessMagazine && !S.bEndlessReserve;
	default: return false;
	}
}

bool Shop::HasUpgrade(const FArsenal& Arsenal, EWeapon Weapon, EUpgrade Upgrade)
{
	const bool bDamage = Upgrade == EUpgrade::Damage && Weapon != NoWeapon && !FWeaponSpec::Get(Weapon).bBuildsWall && Weapon != EWeapon::WireGun;
	return HasUpgrade(Weapon, Upgrade) && !(Arsenal.bNoDamageUpgrades && bDamage);
}

bool Shop::IsMaxed(EUpgrade Upgrade, int32 Level)
{
	const bool bCapped = Upgrade == EUpgrade::ReloadSpeed || Upgrade == EUpgrade::FireRate;
	return bCapped && Level >= MaxCappedLevel;
}

bool Shop::HasMaxLevel(EWeapon Weapon, EUpgrade Upgrade, bool bDamageCapped)
{
	return IsMaxed(Upgrade, MaxCappedLevel) || (bDamageCapped && Upgrade == EUpgrade::Damage && Weapon != EWeapon::WallGun);
}

const TCHAR* Shop::UpgradeName(EUpgrade Upgrade)
{
	switch (Upgrade)
	{
	case EUpgrade::Damage: return TEXT("DAMAGE");
	case EUpgrade::ReloadSpeed: return TEXT("RELOAD SPEED");
	case EUpgrade::FireRate: return TEXT("FIRING SPEED");
	case EUpgrade::MaxAmmo: return TEXT("TOTAL BULLETS");
	default: return TEXT("");
	}
}

const TCHAR* Shop::UpgradeName(EWeapon Weapon, EUpgrade Upgrade)
{
	if (Weapon != NoWeapon && FWeaponSpec::Get(Weapon).bBuildsWall && Upgrade == EUpgrade::Damage)
	{
		return TEXT("WALL LENGTH");
	}
	if (Weapon == EWeapon::WireGun && Upgrade == EUpgrade::Damage)
	{
		return TEXT("WIRE LENGTH");
	}
	return UpgradeName(Upgrade);
}

FString Shop::UpgradeValueText(EWeapon Weapon, EUpgrade Upgrade, const FWeaponUpgrades& Levels)
{
	const FWeaponSpec& S = FWeaponSpec::Get(Weapon);
	const float F = Levels.Factor(Upgrade);
	if (S.bBuildsWall && Upgrade == EUpgrade::Damage)
	{
		return FString::Printf(TEXT("%.1f m"), WallRules::WidthWith(Levels) / 100.f);
	}
	if (Weapon == EWeapon::WireGun && Upgrade == EUpgrade::Damage)
	{
		return FString::Printf(TEXT("%.0f m"), WireRules::RangeWith(Levels) / 100.f);
	}
	switch (Upgrade)
	{
	case EUpgrade::Damage: return FString::Printf(TEXT("%.0f"), (S.Damage > 0.f ? S.Damage : S.BlastDamage) * F);
	case EUpgrade::ReloadSpeed: return FString::Printf(TEXT("%.2f s"), S.ReloadTime / F);
	case EUpgrade::FireRate: return FString::Printf(TEXT("%.1f / s"), F / FMath::Max(S.FireInterval, 0.01f));
	case EUpgrade::MaxAmmo: return FString::Printf(TEXT("%d"), S.MaxAmmoWith(Levels));
	default: return FString();
	}
}

int32 Shop::BaseValue(EWeapon Weapon)
{
	return BuyPrice(Weapon);
}

int32 Shop::UpgradesCost(EWeapon Weapon, const FWeaponUpgrades& Levels)
{
	int32 Spent = 0;
	for (int32 U = 0; U < int32(EUpgrade::Count); ++U)
	{
		for (int32 L = 0; L < Levels.Level[U]; ++L)
		{
			Spent += UpgradeCost(Weapon, L);
		}
	}
	return Spent;
}

int32 Shop::SellPrice(EWeapon Weapon, const FWeaponUpgrades& Levels)
{
	return Weapon == NoWeapon ? 0 : BaseValue(Weapon) / 2 + UpgradesCost(Weapon, Levels) / 2;
}

int32 Shop::RefundUpgrades(FArsenal& Arsenal, int32& Money)
{
	int32 Back = 0;
	for (int32 W = 0; W < int32(EWeapon::Count); ++W)
	{
		Back += UpgradesCost(EWeapon(W), Arsenal.GetUpgrades(EWeapon(W)));
		Arsenal.SetUpgrades(EWeapon(W), FWeaponUpgrades());
	}
	Money += Back;
	return Back;
}

const TArray<EWeapon>& Shop::BuyList()
{
	static const TArray<EWeapon> List = { EWeapon::Pistol, EWeapon::Shotgun, EWeapon::Rifle, EWeapon::Sniper, EWeapon::MachineGun, EWeapon::Shock,
		EWeapon::Laser, EWeapon::Blaster, EWeapon::WallGun, EWeapon::Knife, EWeapon::C4, EWeapon::Grenade, EWeapon::LongGrenade,
		EWeapon::Rocket, EWeapon::Dynamite };
	return List;
}

int32 Shop::BuyPrice(EWeapon Weapon)
{
	if (IsSpecialItem(Weapon))
	{
		return 0; // never for sale (SpecialRules)
	}
	switch (Weapon)
	{
	case NoWeapon: return 0;
	case EWeapon::Pistol: return PistolPrice;
	case EWeapon::Laser: return LaserPrice;
	default: return WeaponPrice;
	}
}

int32 Shop::MagazinePrice(EWeapon Weapon)
{
	switch (Weapon)
	{
	case EWeapon::Pistol: return 25;
	case EWeapon::Headhunter: return 25;
	case EWeapon::Shotgun: return 100;
	case EWeapon::Sniper: return 100;
	case EWeapon::Rifle: return 50; // half the sniper's, for twice the bullets
	case EWeapon::MachineGun: return 150;
	case EWeapon::WallGun: return 2000; // one wall; it never holds more
	default: return 0;
	}
}

int32 Shop::RefillPrice(const FArsenal& Arsenal, int32 Slot)
{
	const EWeapon W = Arsenal.GetWeaponInSlot(Slot);
	if (W == NoWeapon)
	{
		return 0;
	}
	const FRifleState& S = Arsenal.StateOfSlot(Slot);
	const int32 Missing = S.MaxTotal - S.TotalAmmo();
	if (S.IsMelee() || Missing <= 0)
	{
		return 0;
	}
	const int32 Magazine = MagazinePrice(W);
	return Magazine > 0 ? FMath::DivideAndRoundUp(Missing * Magazine, S.MagazineSize)
		: FMath::DivideAndRoundUp(Missing * (BuyPrice(W) / 2), S.MaxTotal);
}

Shop::EResult Shop::BuyMagazine(FArsenal& Arsenal, int32 Slot, int32& Money)
{
	const int32 Price = MagazinePrice(Arsenal.GetWeaponInSlot(Slot));
	if (Price <= 0)
	{
		return EResult::NotAvailable;
	}
	const FRifleState& S = Arsenal.StateOfSlot(Slot);
	if (S.TotalAmmo() >= S.MaxTotal)
	{
		return EResult::Maxed;
	}
	if (Money < Price)
	{
		return EResult::NotEnoughMoney;
	}
	Money -= Price;
	Arsenal.AddMagazine(Slot);
	return EResult::Ok;
}

Shop::EResult Shop::BuyHeal(float& Health, float MaxHealth, int32& Money, bool& bUsed)
{
	if (bUsed)
	{
		return EResult::AlreadyUsed;
	}
	const float Amount = HealAmount(Health, MaxHealth);
	if (Amount <= 0.f)
	{
		return EResult::Maxed;
	}
	if (Money < HealPrice)
	{
		return EResult::NotEnoughMoney;
	}
	Money -= HealPrice;
	Health += Amount;
	bUsed = true;
	return EResult::Ok;
}

int32 Shop::MaxHealthCost(int32 CurrentLevel)
{
	// (Past any money there could be it stops growing: whole euros in 32 bits.)
	return int32(FMath::Min(2000000000.0, FMath::RoundToDouble(FirstMaxHealthCost * FMath::Pow(1.1, double(FMath::Max(0, CurrentLevel))))));
}

float Shop::MaxHealthWith(float Base, int32 Level)
{
	return float(FMath::RoundToDouble(Base * FMath::Pow(1.1, double(FMath::Max(0, Level)))));
}

Shop::EResult Shop::BuyMaxHealth(int32& Level, int32& Money)
{
	const int32 Cost = MaxHealthCost(Level);
	if (Money < Cost)
	{
		return EResult::NotEnoughMoney;
	}
	Money -= Cost;
	++Level;
	return EResult::Ok;
}

const TCHAR* Shop::ResultText(EResult Result)
{
	switch (Result)
	{
	case EResult::Ok: return TEXT("");
	case EResult::NotEnoughMoney: return TEXT("Not enough money");
	case EResult::Maxed: return TEXT("Already full");
	case EResult::NotAvailable: return TEXT("Not available");
	case EResult::NoFreeSlot: return TEXT("No free slot: sell a weapon first");
	case EResult::LastWeapon: return TEXT("Can't sell your last weapon");
	case EResult::AlreadyOwned: return TEXT("You already have one (max 1)");
	case EResult::AlreadyUsed: return TEXT("Only one heal per shop");
	case EResult::CantSell: return TEXT("This can't be sold");
	case EResult::NoUpgrades: return TEXT("You chose INSTINCT: no weapon upgrades");
	default: return TEXT("");
	}
}

Shop::EResult Shop::Upgrade(FArsenal& Arsenal, int32 Slot, EUpgrade Upgrade, int32& Money, bool bDamageCapped)
{
	if (!Arsenal.CanUpgrade())
	{
		return EResult::NoUpgrades;
	}
	const EWeapon W = Arsenal.GetWeaponInSlot(Slot);
	if (!HasUpgrade(Arsenal, W, Upgrade))
	{
		return EResult::NotAvailable;
	}
	FWeaponUpgrades Levels = Arsenal.GetUpgrades(W);
	const int32 Level = Levels.Get(Upgrade);
	if (HasMaxLevel(W, Upgrade, bDamageCapped) && Level >= MaxCappedLevel)
	{
		return EResult::Maxed;
	}
	const int32 Cost = UpgradeCost(W, Level);
	if (Money < Cost)
	{
		return EResult::NotEnoughMoney;
	}
	Money -= Cost;
	Levels.Level[int32(Upgrade)] = Level + 1;
	Arsenal.SetUpgrades(W, Levels);
	return EResult::Ok;
}

Shop::EResult Shop::Sell(FArsenal& Arsenal, int32 Slot, int32& Money)
{
	const EWeapon W = Arsenal.GetWeaponInSlot(Slot);
	if (W == NoWeapon)
	{
		return EResult::NotAvailable;
	}
	if (FArsenal::IsBoundItem(W))
	{
		return EResult::CantSell;
	}
	if (Arsenal.NumWeapons() <= 1)
	{
		return EResult::LastWeapon;
	}
	Money += SellPrice(W, Arsenal.GetUpgrades(W));
	Arsenal.ClearSlot(Slot);
	return EResult::Ok;
}

Shop::EResult Shop::Buy(FArsenal& Arsenal, EWeapon Weapon, int32& Money, int32& OutSlot)
{
	const int32 Price = BuyPrice(Weapon);
	OutSlot = INDEX_NONE;
	if (Price <= 0)
	{
		return EResult::NotAvailable;
	}
	int32 Slot = Arsenal.FindSlot(Weapon);
	if (Slot != INDEX_NONE && IsOneOnly(Weapon))
	{
		return EResult::AlreadyOwned;
	}
	if (Slot != INDEX_NONE)
	{
		const int32 Refill = RefillPrice(Arsenal, Slot);
		if (Refill <= 0)
		{
			return EResult::Maxed;
		}
		if (Money < Refill)
		{
			return EResult::NotEnoughMoney;
		}
		Money -= Refill;
		Arsenal.RefillSlot(Slot);
		OutSlot = Slot;
		return EResult::Ok;
	}
	Slot = Arsenal.FirstEmptySlot();
	if (Slot == INDEX_NONE)
	{
		return EResult::NoFreeSlot;
	}
	if (Money < Price)
	{
		return EResult::NotEnoughMoney;
	}
	Money -= Price;
	Arsenal.SetSlot(Slot, Weapon); // a fresh, full one
	OutSlot = Slot;
	return EResult::Ok;
}
