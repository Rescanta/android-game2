#include "Player/Weapons.h"
#include "Player/SpecialItems.h"

const FWeaponSpec& FWeaponSpec::Get(EWeapon Weapon)
{
	static const FWeaponSpec Specs[int32(EWeapon::Count)] = {
		// Name        Mag  Interval Reload Damage Pellets Spread Range    Cone  AimFov Scope Blast r/dmg Kick Wall Total Speed Fuse
		{ TEXT("PISTOL"),  12, 0.22f, 1.2f,  40.f, 1, 0.f,  15000.f, 0.f,  60.f, false },
		{ TEXT("SHOCK"),  600, 0.1f,  1.8f,   7.f, 1, 0.f,   2600.f, 17.f, 65.f, false, 0.f, 0.f, 0.f, false, 600 },
		{ TEXT("SHOTGUN"),  6, 0.85f, 2.2f,  16.f, 9, 6.5f,  4000.f, 0.f,  65.f, false, 0.f, 0.f, 0.f, false, 120 },
		{ TEXT("KNIFE"),    0, 0.45f, 0.f,   75.f, 1, 0.f,    230.f, 0.f,   0.f, false },
		{ TEXT("SNIPER"),   5, 1.2f,  2.6f, 160.f, 1, 0.f,  40000.f, 0.f,  16.f, true, 0.f, 0.f, 0.f, false, 120 },
		// Blaster: 60 shots in all, 3x the old 150 / 90 damage; overheats (FBlasterHeat).
		{ TEXT("BLASTER"),  3, 0.9f,  2.0f, 450.f, 1, 0.f,  20000.f, 0.f,  55.f, false, 380.f, 270.f, 1000.f, false, 60 },
		{ TEXT("WALL GUN"), 1, 0.8f,  2.4f,   0.f, 1, 0.f,   6000.f, 0.f,  60.f, false, 0.f, 0.f, 0.f, true, 1 },
		{ TEXT("ROCKET"),   1, 0.5f,  2.2f, 8000.f, 1, 0.f, 30000.f, 0.f,  50.f, false, 420.f, 8000.f, 0.f, false, 6, 5200.f, 0.f },
		{ TEXT("C4"),       1, 0.45f, 0.4f,   0.f, 1, 0.f,      0.f, 0.f,   0.f, false, 1400.f, 3000.f, 0.f, false, 10, 1100.f, -1.f },
		{ TEXT("GRENADE"),  1, 0.6f,  0.45f,  0.f, 1, 0.f,      0.f, 0.f,   0.f, false, 500.f, 1500.f, 0.f, false, 10, 1800.f, 2.5f },
		{ TEXT("LONG GRENADE"), 1, 0.6f, 0.5f, 0.f, 1, 0.f,     0.f, 0.f,   0.f, false, 560.f, 1800.f, 0.f, false, 10, 2300.f, 3.f },
		{ TEXT("DYNAMITE"), 1, 0.6f,  0.5f,   0.f, 1, 0.f,      0.f, 0.f,   0.f, false, 750.f, 2500.f, 0.f, false, 8, 1500.f, 3.f },
		{ TEXT("LASER"),   10, 0.3f,  1.6f, 240.f, 1, 0.f,  30000.f, 0.f,  50.f, false },
		{ TEXT("MACHINE GUN"), 60, 0.09f, 2.8f, 72.f, 1, 1.8f, 15000.f, 0.f, 55.f, false, 0.f, 0.f, 0.f, false, 360 },
		// The special items (SpecialRules). Speed Fuse, then: endless magazine, endless reserve, no auto fire.
		// Endless blaster: a quarter of the blaster's damage; the distance flown goes with the speed squared, so twice
		// the distance = sqrt(2) x its kick.
		{ TEXT("ENDLESS BLASTER"), 1, 0.9f, 0.f, 112.5f, 1, 0.f, 20000.f, 0.f, 55.f, false, 380.f, 67.5f, 1414.2f, false, 1, 0.f, 0.f, true },
		{ TEXT("ENDLESS WALL GUN"), 1, 0.8f, 0.f, 0.f, 1, 0.f, 6000.f, 0.f, 60.f, false, 0.f, 0.f, 0.f, true, 1, 0.f, 0.f, true },
		{ TEXT("ENDLESS SNIPER"), 5, 1.2f, 2.6f, 160.f, 1, 0.f, 40000.f, 0.f, 16.f, true, 0.f, 0.f, 0.f, false, 5, 0.f, 0.f, false, true },
		{ TEXT("CONFUSION GUN"), 1, 0.8f, 0.f, 0.f, 1, 0.f, 15000.f, 0.f, 50.f, false, 0.f, 0.f, 0.f, false, 1, 0.f, 0.f, false, false, true, 1 },
		{ TEXT("WIRE GUN"), 1, 0.12f, 0.f, 0.f, 1, 0.f, WireRules::RangeCm, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 1, 0.f, 0.f, true, false, true },
		{ TEXT("DEATH KNIFE"), 0, 0.45f, 0.f, SpecialRules::InstantKillDamage, 1, 0.f, 230.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 0 },
		{ TEXT("SWAP GUN"), 10, 0.6f, 0.f, 0.f, 1, 0.f, 15000.f, 0.f, 50.f, false, 0.f, 0.f, 0.f, false, 10, 0.f, 0.f, false, false, true },
		{ TEXT("DARK LASER"), 1, 0.3f, 0.f, 240.f, 1, 0.f, 30000.f, 0.f, 50.f, false, 0.f, 0.f, 0.f, false, 1, 0.f, 0.f, true },
		{ TEXT("HEADHUNTER"), 12, 0.22f, 1.2f, 20.f, 1, 0.f, 15000.f, 0.f, 60.f, false },
		{ TEXT("JUMP BOOTS"), 0, 0.3f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 0, 0.f, 0.f, false, false, true },
		{ TEXT("CHICKEN THIGHS"), ThighRules::PerDay, 0.2f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, ThighRules::PerDay, 0.f, 0.f, false, false, true },
		// The rifle: 40% less damage than the sniper, twice its magazine, faster, zooms without a scope.
		{ TEXT("RIFLE"), 10, 0.4f, 1.8f, 96.f, 1, 0.f, 30000.f, 0.f, 35.f, false, 0.f, 0.f, 0.f, false, 200 },
		{ TEXT("ENDLESS RIFLE"), 10, 0.4f, 1.8f, 96.f, 1, 0.f, 30000.f, 0.f, 35.f, false, 0.f, 0.f, 0.f, false, 10, 0.f, 0.f, false, true },
		{ TEXT("DASH"), 0, 0.3f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 0, 0.f, 0.f, false, false, true },
		{ TEXT("INSTINCT"), 0, 0.3f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 0, 0.f, 0.f, false, false, true },
		{ TEXT("RAGE"), 0, 0.3f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 0, 0.f, 0.f, false, false, true },
		{ TEXT("LANDMINES"), 0, 0.3f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 0, 0.f, 0.f, false, false, true },
		{ TEXT("BARRELS"), BarrelRules::PerDay, 0.5f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, BarrelRules::BlastRadiusCm, BarrelRules::BlastDamage, 0.f, false, BarrelRules::PerDay, 0.f, 0.f, false, false, true },
	};
	static const FWeaponSpec Empty = { TEXT("-"), 0, 0.3f, 0.f, 0.f, 1, 0.f, 0.f, 0.f, 0.f, false, 0.f, 0.f, 0.f, false, 0 };
	if (Weapon == NoWeapon)
	{
		return Empty;
	}
	return Specs[FMath::Clamp(int32(Weapon), 0, int32(EWeapon::Count) - 1)];
}

FVector FWeaponSpec::KnockbackVelocity(const FVector& AimDir) const
{
	if (KnockbackSpeed <= 0.f)
	{
		return FVector::ZeroVector;
	}
	// ~1000 cm/s: straight up that's v^2 / 2g = ~5 m high; backwards with the lift it flies ~5 m.
	FVector V = -AimDir.GetSafeNormal() * KnockbackSpeed;
	V.Z = FMath::Max(V.Z, KnockbackSpeed * 0.3f);
	return V;
}

bool FWeaponUpgrades::IsZero() const
{
	for (const int32 L : Level)
	{
		if (L != 0)
		{
			return false;
		}
	}
	return true;
}

int32 FWeaponSpec::MaxAmmoWith(const FWeaponUpgrades& Upgrades) const
{
	if (IsMelee())
	{
		return 0;
	}
	const int32 Total = BulletsPerUpgrade > 0 ? TotalAmmo + BulletsPerUpgrade * Upgrades.Get(EUpgrade::MaxAmmo)
		: FMath::RoundToInt(TotalAmmo * Upgrades.Factor(EUpgrade::MaxAmmo));
	return FMath::Max(MagazineSize, Total);
}

FRifleState FRifleState::FromSpec(const FWeaponSpec& Spec, const FWeaponUpgrades& Upgrades)
{
	FRifleState S;
	S.MagazineSize = Spec.MagazineSize;
	S.bEndlessMagazine = Spec.bEndlessMagazine;
	S.bEndlessReserve = Spec.bEndlessReserve;
	S.ApplyUpgrades(Spec, Upgrades);
	S.Refill();
	return S;
}

void FRifleState::ApplyUpgrades(const FWeaponSpec& Spec, const FWeaponUpgrades& Upgrades)
{
	FireInterval = Spec.FireInterval / Upgrades.Factor(EUpgrade::FireRate);
	ReloadTime = Spec.ReloadTime / Upgrades.Factor(EUpgrade::ReloadSpeed);
	const int32 NewMax = Spec.MaxAmmoWith(Upgrades);
	if (NewMax > MaxTotal)
	{
		Reserve += NewMax - MaxTotal; // the extra room comes filled
	}
	MaxTotal = NewMax;
	Reserve = FMath::Clamp(Reserve, 0, FMath::Max(0, MaxTotal - Ammo));
	if (Spec.MagazineSize > 0 && Spec.ReloadTime <= 0.f && !bEndlessMagazine)
	{
		// Never reloaded (the swap gun, the confusion gun): everything it carries sits in one magazine.
		MagazineSize = MaxTotal;
		Ammo = FMath::Min(Ammo + Reserve, MagazineSize);
		Reserve = 0;
	}
}

void FRifleState::Refill()
{
	if (IsMelee())
	{
		Ammo = Reserve = MaxTotal = 0;
		return;
	}
	Ammo = FMath::Min(MagazineSize, MaxTotal);
	Reserve = MaxTotal - Ammo;
	ReloadLeft = 0.f;
}

void FRifleState::Tick(float DeltaSeconds)
{
	Cooldown = FMath::Max(0.f, Cooldown - DeltaSeconds);
	if (ReloadLeft > 0.f)
	{
		ReloadLeft -= DeltaSeconds;
		if (ReloadLeft <= 0.f)
		{
			ReloadLeft = 0.f;
			const int32 Take = bEndlessReserve ? MagazineSize - Ammo : FMath::Min(MagazineSize - Ammo, Reserve);
			Ammo += Take;
			Reserve = FMath::Max(0, Reserve - Take);
		}
	}
}

bool FRifleState::TryFire()
{
	if (IsReloading() || Cooldown > 0.f)
	{
		return false;
	}
	if (IsMelee())
	{
		Cooldown = FireInterval;
		return true;
	}
	if (bEndlessMagazine)
	{
		Cooldown = FireInterval;
		return true;
	}
	if (Ammo <= 0)
	{
		StartReload();
		return false;
	}
	--Ammo;
	Cooldown = FireInterval;
	if (Ammo == 0)
	{
		StartReload();
	}
	return true;
}

bool FRifleState::StartReload()
{
	if (IsMelee() || bEndlessMagazine || IsReloading() || Ammo >= MagazineSize || (Reserve <= 0 && !bEndlessReserve))
	{
		return false;
	}
	ReloadLeft = ReloadTime;
	return true;
}

FArsenal::FArsenal()
{
	const EWeapon Start[MaxWeapons] = { EWeapon::Pistol, EWeapon::Shock, EWeapon::Shotgun, EWeapon::Knife };
	for (int32 i = 0; i < MaxWeapons; ++i)
	{
		Slots[i] = Start[i];
		States[i] = FRifleState::FromSpec(FWeaponSpec::Get(Start[i]));
	}
}

FArsenal FArsenal::Empty()
{
	FArsenal A;
	for (int32 i = 0; i < MaxWeapons; ++i)
	{
		A.Slots[i] = NoWeapon;
		A.States[i] = FRifleState::FromSpec(FWeaponSpec::Get(NoWeapon));
	}
	A.Slot = 0;
	return A;
}

FArsenal FArsenal::Starting()
{
	FArsenal A = Empty();
	A.SetSlot(0, EWeapon::Knife);
	return A;
}

void FArsenal::LoadOneMagazine(int32 Index)
{
	if (Index < 0 || Index >= MaxWeapons || States[Index].IsMelee())
	{
		return;
	}
	FRifleState& S = States[Index];
	S.Ammo = FMath::Min(S.MagazineSize, S.MaxTotal);
	S.Reserve = 0;
}

void FArsenal::LoadBullets(int32 Index, int32 Bullets)
{
	LoadOneMagazine(Index);
	if (Index >= 0 && Index < MaxWeapons && !States[Index].IsMelee())
	{
		FRifleState& S = States[Index];
		const int32 Total = FMath::Clamp(Bullets, 0, S.MaxTotal);
		S.Ammo = FMath::Min(S.MagazineSize, Total);
		S.Reserve = Total - S.Ammo;
	}
}

void FArsenal::AddBullets(int32 Index, int32 Bullets)
{
	if (Index >= 0 && Index < MaxWeapons && Slots[Index] != NoWeapon && !States[Index].IsMelee())
	{
		FRifleState& S = States[Index];
		S.Reserve += FMath::Clamp(Bullets, 0, FMath::Max(0, S.MaxTotal - S.TotalAmmo()));
	}
}

bool FArsenal::AddMagazine(int32 Index)
{
	if (Index < 0 || Index >= MaxWeapons || Slots[Index] == NoWeapon || States[Index].IsMelee())
	{
		return false;
	}
	FRifleState& S = States[Index];
	const int32 Room = S.MaxTotal - S.TotalAmmo();
	if (Room <= 0)
	{
		return false;
	}
	const int32 Bought = FMath::Min(S.MagazineSize, Room);
	if (S.MagazineSize == 1 && S.Ammo == 0)
	{
		S.Ammo = Bought; // the wall gun's single shot goes straight in: nothing to reload it with
		return true;
	}
	S.Reserve += Bought;
	return true;
}

void FArsenal::RefillSlot(int32 Index)
{
	if (Index >= 0 && Index < MaxWeapons)
	{
		States[Index].Refill();
	}
}

int32 FArsenal::NumCarried() const
{
	int32 N = 0;
	for (const EWeapon W : Slots)
	{
		N += W != NoWeapon;
	}
	return N;
}

int32 FArsenal::NumWeapons() const
{
	int32 N = 0;
	for (const EWeapon W : Slots)
	{
		N += W != NoWeapon && !IsBoundItem(W) && W != EWeapon::Barrels;
	}
	return N;
}

int32 FArsenal::FirstEmptySlot() const
{
	return FindSlot(NoWeapon);
}

int32 FArsenal::FindSlot(EWeapon Weapon) const
{
	for (int32 i = 0; i < MaxWeapons; ++i)
	{
		if (Slots[i] == Weapon)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

void FArsenal::SetSlot(int32 Index, EWeapon Weapon)
{
	if (Index < 0 || Index >= MaxWeapons)
	{
		return;
	}
	Slots[Index] = Weapon;
	States[Index] = FRifleState::FromSpec(FWeaponSpec::Get(Weapon), GetUpgrades(Weapon));
	if (Slots[Slot] == NoWeapon && Weapon != NoWeapon)
	{
		Slot = Index; // nothing in hand: hold the new one
	}
	if (Index == Slot)
	{
		States[Index].Cooldown = SwitchTime;
	}
}

EWeapon FArsenal::ClearSlot(int32 Index)
{
	if (Index < 0 || Index >= MaxWeapons)
	{
		return NoWeapon;
	}
	const EWeapon Old = Slots[Index];
	Slots[Index] = NoWeapon;
	States[Index] = FRifleState::FromSpec(FWeaponSpec::Get(NoWeapon));
	if (Old != NoWeapon)
	{
		Upgrades[int32(Old)] = FWeaponUpgrades();
	}
	if (Index == Slot)
	{
		// Hold something that is still carried.
		for (int32 k = 1; k < MaxWeapons; ++k)
		{
			const int32 Try = (Slot + k) % MaxWeapons;
			if (Slots[Try] != NoWeapon)
			{
				Slot = Try;
				State().Cooldown = FMath::Max(State().Cooldown, SwitchTime);
				break;
			}
		}
	}
	return Old;
}

bool FArsenal::RefillsDaily(EWeapon Weapon)
{
	return Weapon != NoWeapon && !FWeaponSpec::Get(Weapon).IsProjectile() && !PickupRules::GivesOneMagazine(Weapon) && Weapon != EWeapon::Pistol
		&& Weapon != EWeapon::Headhunter && Weapon != EWeapon::WallGun; // (the wall gun's shot is bought in the shop)
}

void FArsenal::RefillGuns()
{
	for (int32 i = 0; i < MaxWeapons; ++i)
	{
		if (RefillsDaily(Slots[i]))
		{
			States[i].Refill();
		}
	}
}

const FWeaponUpgrades& FArsenal::GetUpgrades(EWeapon Weapon) const
{
	static const FWeaponUpgrades None;
	return Weapon == NoWeapon ? None : Upgrades[int32(Weapon)];
}

void FArsenal::SetUpgrades(EWeapon Weapon, const FWeaponUpgrades& InUpgrades)
{
	if (Weapon == NoWeapon)
	{
		return;
	}
	Upgrades[int32(Weapon)] = InUpgrades;
	for (int32 i = 0; i < MaxWeapons; ++i)
	{
		if (Slots[i] == Weapon)
		{
			States[i].ApplyUpgrades(FWeaponSpec::Get(Weapon), InUpgrades);
		}
	}
}

float FArsenal::Damage() const
{
	const float Bonus = GetCurrent() == EWeapon::Headhunter ? float(HeadhunterBonus) : 0.f;
	return (GetSpec().Damage + Bonus) * GetUpgrades(GetCurrent()).Factor(EUpgrade::Damage);
}

float FArsenal::BlastDamage() const
{
	return GetSpec().BlastDamage * GetUpgrades(GetCurrent()).Factor(EUpgrade::Damage);
}

bool FArsenal::Has(EWeapon Weapon) const
{
	for (const EWeapon W : Slots)
	{
		if (W == Weapon)
		{
			return true;
		}
	}
	return false;
}

int32 FArsenal::NextCarriedSlot() const
{
	for (int32 k = 1; k < MaxWeapons; ++k)
	{
		const int32 Try = (Slot + k) % MaxWeapons;
		if (Slots[Try] != NoWeapon)
		{
			return Try;
		}
	}
	return Slot;
}

void FArsenal::SwitchNext()
{
	SelectSlot(NextCarriedSlot());
}

void FArsenal::SelectSlot(int32 Index)
{
	if (Index == Slot || Index < 0 || Index >= MaxWeapons || Slots[Index] == NoWeapon)
	{
		return;
	}
	State().ReloadLeft = 0.f; // switching away cancels a reload
	Slot = Index;
	State().Cooldown = FMath::Max(State().Cooldown, SwitchTime);
}

EWeapon FArsenal::TakeWeapon(EWeapon Weapon)
{
	const EWeapon Dropped = Slots[Slot];
	Slots[Slot] = Weapon;
	States[Slot] = FRifleState::FromSpec(FWeaponSpec::Get(Weapon), GetUpgrades(Weapon));
	States[Slot].Cooldown = SwitchTime;
	return Dropped;
}

FVector WallRules::Placement(const FVector& Shooter, const FVector& Target, float& OutYawDegrees)
{
	FVector2D Away = FVector2D(Target - Shooter);
	float Dist = Away.Size();
	Away = Dist > 1.f ? Away / Dist : FVector2D(1.f, 0.f);
	Dist = FMath::Max(Dist, MinDistanceCm);
	// The wall's local X runs along its width; its face (local Y) looks back at the shooter.
	OutYawDegrees = FMath::RadiansToDegrees(FMath::Atan2(Away.Y, Away.X)) + 90.f;
	const FVector2D P = FVector2D(Shooter) + Away * Dist;
	return FVector(P.X, P.Y, Target.Z);
}
