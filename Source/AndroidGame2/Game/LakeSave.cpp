#include "Game/LakeSave.h"
#include "Game/SurvivalRules.h"
#include "Game/CastleSurvivalRules.h"

#include "Kismet/GameplayStatics.h"

void FLakeSaveEntry::StoreArsenal(const FArsenal& Arsenal)
{
	Slots.Reset();
	Ammo.Reset();
	Reserve.Reset();
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		Slots.Add(Arsenal.IsSlotEmpty(i) ? EmptySlot : uint8(Arsenal.GetWeaponInSlot(i)));
		Ammo.Add(Arsenal.StateOfSlot(i).Ammo);
		Reserve.Add(Arsenal.StateOfSlot(i).Reserve);
	}
	HandSlot = Arsenal.GetSlot();
	Upgrades.Reset();
	for (int32 W = 0; W < int32(EWeapon::Count); ++W)
	{
		const FWeaponUpgrades& U = Arsenal.GetUpgrades(EWeapon(W));
		for (int32 k = 0; k < int32(EUpgrade::Count); ++k)
		{
			Upgrades.Add(U.Level[k]);
		}
	}
}

bool FLakeSaveEntry::IsSlotFilled(int32 Index) const
{
	// Saves from before a new weapon was added marked empty slots with that day's weapon count (12 when the laser
	// gun came): only weapons that existed when the game was saved count (one set of upgrades was saved per weapon).
	const int32 Known = Upgrades.Num() >= int32(EUpgrade::Count) ? Upgrades.Num() / int32(EUpgrade::Count) : int32(EWeapon::Count);
	return Slots.IsValidIndex(Index) && Slots[Index] < FMath::Min(Known, int32(EWeapon::Count));
}

void FLakeSaveEntry::RestoreArsenal(FArsenal& Arsenal) const
{
	// Upgrades first: the weapons are then set up with them.
	const int32 PerWeapon = int32(EUpgrade::Count);
	for (int32 W = 0; W < int32(EWeapon::Count); ++W)
	{
		FWeaponUpgrades U;
		for (int32 k = 0; k < PerWeapon; ++k)
		{
			const int32 Index = W * PerWeapon + k;
			U.Level[k] = Upgrades.IsValidIndex(Index) ? FMath::Max(0, Upgrades[Index]) : 0;
		}
		Arsenal.SetUpgrades(EWeapon(W), U);
	}
	if (Slots.Num() != FArsenal::MaxWeapons)
	{
		return;
	}
	int32 Carried = 0;
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		Carried += IsSlotFilled(i);
	}
	if (Carried == 0)
	{
		Arsenal = FArsenal::Empty(); // saved before buying / picking anything up
		return;
	}
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const EWeapon W = IsSlotFilled(i) ? EWeapon(Slots[i]) : NoWeapon;
		if (W == NoWeapon)
		{
			// Never empty the slot in hand first (the hand would move); empty slots are set at the end.
			continue;
		}
		Arsenal.SetSlot(i, W);
		FRifleState S = FRifleState::FromSpec(FWeaponSpec::Get(W), Arsenal.GetUpgrades(W));
		if (!S.IsMelee() && Ammo.IsValidIndex(i) && Reserve.IsValidIndex(i))
		{
			S.Ammo = FMath::Clamp(Ammo[i], 0, S.MagazineSize);
			S.Reserve = FMath::Clamp(Reserve[i], 0, FMath::Max(0, S.MaxTotal - S.Ammo));
		}
		Arsenal.SetSlotState(i, S);
	}
	const int32 Hand = FMath::Clamp(HandSlot, 0, FArsenal::MaxWeapons - 1);
	if (IsSlotFilled(Hand))
	{
		Arsenal.SelectSlot(Hand);
	}
	else
	{
		for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
		{
			if (IsSlotFilled(i))
			{
				Arsenal.SelectSlot(i);
				break;
			}
		}
	}
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		if (!IsSlotFilled(i) && Arsenal.GetWeaponInSlot(i) != NoWeapon)
		{
			const FWeaponUpgrades Keep = Arsenal.GetUpgrades(Arsenal.GetWeaponInSlot(i));
			const EWeapon Old = Arsenal.ClearSlot(i);
			if (Arsenal.FindSlot(Old) != INDEX_NONE)
			{
				Arsenal.SetUpgrades(Old, Keep); // still carried elsewhere: keep its upgrades
			}
		}
	}
}

FString FLakeSaveEntry::Describe() const
{
	return FString::Printf(TEXT("%s%s  -  %s %d  -  %d HP  -  %d \u20AC"), bCastle ? TEXT("CASTLE: ") : bSurvival ? TEXT("SURVIVAL: ") : TEXT(""), *Name,
		bSurvival && !bCastle ? TEXT("Wave") : TEXT("Day"), Day, FMath::CeilToInt(Health), Money);
}

ULakeSaveGame* ULakeSaveGame::LoadOrCreate()
{
	if (UGameplayStatics::DoesSaveGameExist(SlotName(), 0))
	{
		if (ULakeSaveGame* Loaded = Cast<ULakeSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName(), 0)))
		{
			return Loaded;
		}
	}
	return Cast<ULakeSaveGame>(UGameplayStatics::CreateSaveGameObject(ULakeSaveGame::StaticClass()));
}

bool ULakeSaveGame::Add(const FLakeSaveEntry& Entry)
{
	Entries.RemoveAll([&](const FLakeSaveEntry& E) { return E.bSurvival == Entry.bSurvival && E.bCastle == Entry.bCastle && E.Name.Equals(Entry.Name, ESearchCase::IgnoreCase); });
	Entries.Insert(Entry, 0);
	Trim(Entries);
	return Write();
}

void ULakeSaveGame::Trim(TArray<FLakeSaveEntry>& InOut)
{
	// Newest first: drop the oldest of each mode past its limit.
	int32 Count[3] = { 0, 0, 0 };
	const int32 Limit[3] = { MaxEntries, SurvivalRules::MaxSaves, CastleSurvivalRules::MaxSaves };
	TArray<FLakeSaveEntry> Kept;
	for (const FLakeSaveEntry& E : InOut)
	{
		const int32 Mode = E.bCastle ? 2 : E.bSurvival ? 1 : 0;
		if (++Count[Mode] <= Limit[Mode])
		{
			Kept.Add(E);
		}
	}
	InOut = MoveTemp(Kept);
}

bool ULakeSaveGame::Write()
{
	return UGameplayStatics::SaveGameToSlot(this, SlotName(), 0);
}
