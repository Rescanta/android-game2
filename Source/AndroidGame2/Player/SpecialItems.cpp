#include "Player/SpecialItems.h"

bool SpecialRules::FChoice::HasItemOn(int32 Day) const
{
	return TookOne() && (Plan == EPlan::OwnDays ? Day <= LastOwnDay(Item) : Plan == EPlan::FirstHalf ? Day <= HalfDays : Day > HalfDays);
}

bool SpecialRules::FChoice::Allows(EWeapon Weapon, int32 Day) const
{
	return !IsSpecialItem(Weapon) || (AllOnGroundOn(Day) && !HasOwnDays(Weapon)) || (HasItemOn(Day) && Weapon == Item);
}

const TCHAR* SpecialRules::ShortName(EWeapon Item)
{
	switch (Item)
	{
	case EWeapon::EndlessBlaster: return TEXT("BLASTER");
	case EWeapon::EndlessWallGun: return TEXT("WALLS");
	case EWeapon::EndlessSniper: return TEXT("SNIPER");
	case EWeapon::EndlessRifle: return TEXT("RIFLE");
	case EWeapon::Confusion: return TEXT("CONFUSION");
	case EWeapon::WireGun: return TEXT("WIRE");
	case EWeapon::DeathKnife: return TEXT("KNIFE");
	case EWeapon::SwapGun: return TEXT("SWAP");
	case EWeapon::DarkLaser: return TEXT("LASER");
	case EWeapon::Headhunter: return TEXT("HEADHUNTER");
	case EWeapon::JumpBoots: return TEXT("BOOTS");
	case EWeapon::Dash: return TEXT("DASH");
	case EWeapon::Thighs: return TEXT("CHICKEN");
	case EWeapon::Rage: return TEXT("RAGE");
	case EWeapon::Barrels: return TEXT("BARRELS");
	case EWeapon::Instinct: return TEXT("INSTINCT");
	case EWeapon::Landmines: return TEXT("LANDMINES");
	default: return TEXT("NONE");
	}
}

const TCHAR* SpecialRules::WayName(EWeapon Item, int32 Way)
{
	if (Item == EWeapon::Barrels)
	{
		return Way ? TEXT("2 A MISSION, THEY STAY") : TEXT("6 A MISSION, THEN GONE");
	}
	return Way ? TEXT("4 A MISSION, INVISIBLE") : TEXT("5 A MISSION, VISIBLE");
}

const TCHAR* SpecialRules::Describe(EWeapon Item, int32 Way)
{
	switch (Item)
	{
	case EWeapon::EndlessBlaster: return TEXT("Never overheats, never reloads, endless ammo. 1/4 of the damage, throws you back twice as far.");
	case EWeapon::EndlessWallGun: return TEXT("Endless walls, never reloads.");
	case EWeapon::EndlessSniper: return TEXT("Endless bullets, but it has to be reloaded.");
	case EWeapon::EndlessRifle: return TEXT("Endless bullets, but it has to be reloaded. Faster than the sniper, 40% less damage.");
	case EWeapon::Confusion: return TEXT("The enemy you hit fights the other enemies for you. 1 shot per mission, +1 with each upgrade.");
	case EWeapon::WireGun: return TEXT("Catches anything within 30 m and pulls you there. FIRE again lets go.");
	case EWeapon::DeathKnife: return TEXT("Kills any enemy with one stab.");
	case EWeapon::SwapGun: return TEXT("You and the enemy you hit change places and the way you face. 10 bullets per mission.");
	case EWeapon::DarkLaser: return TEXT("Endless laser, never reloads. You see only 10 m while holding it.");
	case EWeapon::Headhunter: return TEXT("Half a pistol's damage, but +1 for good with every kill by headshot. No upgrades.");
	case EWeapon::JumpBoots: return TEXT("Jump 3 times higher and once more in the air. Takes no weapon slot.");
	case EWeapon::Dash: return TEXT("A DASH button: shoots you 9 m forward, every 3 seconds. Takes no weapon slot.");
	case EWeapon::Thighs: return TEXT("5 per mission. Hold FIRE to eat one slowly: +50 health. Can't be sold or swapped.");
	case EWeapon::Rage: return TEXT("+5% damage to all enemies for every second an enemy is within 10 m of you. -20% a second while none is. Takes no weapon slot.");
	case EWeapon::Barrels: return Way
		? TEXT("2 new red barrels every mission. Those still standing stay there for all missions. Hit by anything, one blows up: 10000 damage right beside it, less up to 15 m away. Keep your distance!")
		: TEXT("6 red barrels every mission. Those still standing are gone after it. Hit by anything, one blows up: 10000 damage right beside it, less up to 15 m away. Keep your distance!");
	case EWeapon::Instinct: return TEXT("+6 health every second (only +1 while your health is below 30%), and a map that always shows every enemy. Takes no weapon slot.");
	case EWeapon::Landmines: return Way
		? TEXT("Before each mission you walk around and mark 4 places: landmines lie there from the NEXT mission on, until they blow up. Nobody sees them, not even you! Step on one: click... and with the next step it kills everyone within 8 m.")
		: TEXT("Before each mission you walk around and mark 5 places: landmines lie there in the NEXT mission, with a red light and on the map. Stepped on or shot, one kills everyone within 8 m, you too.");
	default: return TEXT("");
	}
}

TArray<EWeapon> SpecialRules::BeginDay(FArsenal& Arsenal, const FChoice& Choice, int32 Day)
{
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		if (!Choice.Allows(Arsenal.GetWeaponInSlot(i), Day))
		{
			Arsenal.ClearSlot(i);
		}
	}
	for (const EWeapon Perk : { EWeapon::JumpBoots, EWeapon::Dash, EWeapon::Rage, EWeapon::Instinct, EWeapon::Landmines })
	{
		if (!Choice.Allows(Perk, Day))
		{
			Arsenal.SetPerk(Perk, false);
		}
	}
	if (!Choice.Allows(EWeapon::Headhunter, Day))
	{
		Arsenal.HeadhunterBonus = 0;
	}
	if (Arsenal.NumWeapons() == 0)
	{
		if (const int32 Free = Arsenal.FirstEmptySlot(); Free != INDEX_NONE)
		{
			Arsenal.SetSlot(Free, EWeapon::Knife); // never left with bare hands
			Arsenal.SelectSlot(Free);
		}
	}
	TArray<EWeapon> OnGround;
	auto Missing = [&](EWeapon W) { return FArsenal::IsPerk(W) ? !Arsenal.HasPerk(W) : !Arsenal.Has(W); };
	if (Choice.HasItemOn(Day) && Missing(Choice.Item))
	{
		if (FArsenal::IsPerk(Choice.Item))
		{
			Arsenal.SetPerk(Choice.Item, true);
		}
		else if (const int32 Free = Arsenal.FirstEmptySlot(); Free != INDEX_NONE)
		{
			Arsenal.SetSlot(Free, Choice.Item);
		}
		else
		{
			OnGround.Add(Choice.Item);
		}
	}
	else if (Choice.AllOnGroundOn(Day))
	{
		for (int32 i = 0; i < NumGroundItems; ++i)
		{
			if (Missing(Item(i)))
			{
				OnGround.Add(Item(i));
			}
		}
	}
	return OnGround;
}

FVector2D SpecialRules::GroundSpot(int32 Index)
{
	// Chosen by hand round the yard's stones, boards and fire (ALakeWorld::BuildYard) and the sniper rifle / shotgun 3.8 m
	// ahead; none past 7.2 m, because the water with its crocodile begins 10 m ahead.
	static const FVector2D Spots[] = {
		{ 7.2f, -0.6f }, { 7.0f, 3.6f }, { 7.2f, -3.5f }, { 7.0f, 6.6f }, { 7.2f, -6.4f },
		{ 1.6f, 4.6f }, { 3.6f, -4.6f }, { 1.4f, 7.8f }, { 3.8f, -7.6f }, { 4.4f, 8.4f }, { 0.6f, -6.0f },
		{ 0.3f, -3.1f }, { 0.6f, -9.0f }, { 3.4f, -10.4f }, { 1.0f, 10.7f },
	};
	static_assert(UE_ARRAY_COUNT(Spots) == NumGroundItems);
	return Spots[FMath::Clamp(Index, 0, NumGroundItems - 1)];
}

FVector WireRules::PullVelocity(const FVector& From, const FVector& Hook, float DeltaSeconds)
{
	const FVector To = Hook - From;
	const float Left = To.Size() - HangCm;
	if (Left <= 1.f)
	{
		return FVector::ZeroVector;
	}
	// Never past the hook within one frame.
	return To.GetSafeNormal() * FMath::Min(SpeedCmS, Left / FMath::Max(DeltaSeconds, 0.001f));
}

ThighRules::FEating::FOutput ThighRules::FEating::Eat(float DeltaSeconds)
{
	FOutput Out;
	const float Before = Eaten;
	Eaten = FMath::Min(1.f, Eaten + FMath::Max(0.f, DeltaSeconds) / SecondsEach);
	Out.Heal = (Eaten - Before) * HealthEach;
	Out.bBite = Before <= 0.f || FMath::FloorToInt(Eaten * BitesEach) > FMath::FloorToInt(Before * BitesEach);
	if (Eaten >= 1.f)
	{
		Eaten = 0.f;
		Out.bFinished = true;
	}
	return Out;
}
