#include "Player/Weapons.h"

const FWeaponSpec& FWeaponSpec::Get(EWeapon Weapon)
{
	static const FWeaponSpec Specs[int32(EWeapon::Count)] = {
		// Name        Mag  Interval Reload Damage Pellets Spread Range    Cone  AimFov Scope
		{ TEXT("PISTOL"),  12, 0.22f, 1.2f,  40.f, 1, 0.f,  15000.f, 0.f,  60.f, false },
		{ TEXT("SHOCK"),    8, 0.55f, 1.8f,  34.f, 1, 0.f,   2600.f, 17.f, 65.f, false },
		{ TEXT("SHOTGUN"),  6, 0.85f, 2.2f,  16.f, 9, 6.5f,  4000.f, 0.f,  65.f, false },
		{ TEXT("KNIFE"),    0, 0.45f, 0.f,   75.f, 1, 0.f,    230.f, 0.f,   0.f, false },
		{ TEXT("SNIPER"),   5, 1.2f,  2.6f, 160.f, 1, 0.f,  40000.f, 0.f,  16.f, true },
		{ TEXT("BLASTER"),  3, 0.9f,  2.0f, 150.f, 1, 0.f,  20000.f, 0.f,  55.f, false, 380.f, 90.f, 1000.f },
		{ TEXT("WALL GUN"), 4, 0.8f,  2.4f,   0.f, 1, 0.f,   6000.f, 0.f,  60.f, false, 0.f, 0.f, 0.f, true },
	};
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

FRifleState FRifleState::FromSpec(const FWeaponSpec& Spec)
{
	FRifleState S;
	S.MagazineSize = Spec.MagazineSize;
	S.Ammo = Spec.MagazineSize;
	S.FireInterval = Spec.FireInterval;
	S.ReloadTime = Spec.ReloadTime;
	return S;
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
			Ammo = MagazineSize;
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
	if (IsMelee() || IsReloading() || Ammo >= MagazineSize)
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

void FArsenal::SwitchNext()
{
	SelectSlot((Slot + 1) % MaxWeapons);
}

void FArsenal::SelectSlot(int32 Index)
{
	if (Index == Slot || Index < 0 || Index >= MaxWeapons)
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
	States[Slot] = FRifleState::FromSpec(FWeaponSpec::Get(Weapon));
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
