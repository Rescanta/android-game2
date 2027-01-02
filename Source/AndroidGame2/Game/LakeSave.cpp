#include "Game/LakeSave.h"
#include "Game/LabyrinthRules.h"
#include "Game/GameSettings.h"
#include "Game/SurvivalRules.h"
#include "Game/CastleSurvivalRules.h"

#include "Kismet/GameplayStatics.h"

void FLakeSaveEntry::StoreDifficulty(const FGameSettings& Settings)
{
	Difficulty = Settings.Difficulty;
	EnemyCount = Settings.EnemyCount;
	MoneyGain = Settings.MoneyGain;
}

void FLakeSaveEntry::RestoreDifficulty(FGameSettings& Settings) const
{
	if (Difficulty > NoDifficulty && EnemyCount > NoDifficulty)
	{
		Settings.Difficulty = Difficulty;
		Settings.EnemyCount = EnemyCount;
		Settings.MoneyGain = MoneyGain > NoDifficulty ? MoneyGain : 0.f;
		Settings.Clamp();
	}
}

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
	bJumpBoots = Arsenal.bJumpBoots;
	bDash = Arsenal.bDash;
	bInstinct = Arsenal.bInstinct;
	bRage = Arsenal.bRage;
	bLandmines = Arsenal.bLandmines;
	HeadhunterBonus = Arsenal.HeadhunterBonus;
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

void FLakeSaveEntry::StoreSpecialChoice(const SpecialRules::FChoice& Choice)
{
	SpecialPlan = uint8(Choice.Plan);
	SpecialItem = Choice.TookOne() ? uint8(Choice.Item) : EmptySlot;
	SpecialWay = Choice.Way;
}

SpecialRules::FChoice FLakeSaveEntry::GetSpecialChoice() const
{
	SpecialRules::FChoice Choice;
	Choice.Plan = SpecialPlan <= uint8(SpecialRules::EPlan::OwnDays) ? SpecialRules::EPlan(SpecialPlan) : SpecialRules::EPlan::NotChosen;
	Choice.Item = SpecialItem < uint8(EWeapon::Count) ? EWeapon(SpecialItem) : NoWeapon;
	Choice.Way = SpecialWay == 1 ? 1 : 0;
	return Choice;
}

TArray<FVector> FLakeSaveEntry::GetMinePlaces() const
{
	TArray<FVector> Places = MinePlaces;
	if (Places.Num() == 0)
	{
		for (const FVector2D& Spot : MineSpots)
		{
			Places.Add(FVector(Spot, MineRules::OnGround));
		}
	}
	return Places;
}

bool FLakeSaveEntry::IsSlotFilled(int32 Index) const
{
	// Saves from before a new weapon was added marked empty slots with that day's weapon count (12 when the laser
	// gun came): only weapons that existed when the game was saved count (one set of upgrades was saved per weapon).
	const int32 Known = Upgrades.Num() >= int32(EUpgrade::Count) ? Upgrades.Num() / int32(EUpgrade::Count) : int32(EWeapon::Count);
	return Slots.IsValidIndex(Index) && Slots[Index] < FMath::Min(Known, int32(EWeapon::Count));
}

int32 FLakeSaveEntry::GetStartGunsTaken() const
{
	if (StartGunsTaken >= 0)
	{
		return StartGunsTaken;
	}
	int32 Taken = 0;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (IsSlotFilled(i))
		{
			// (The rifle lay there in place of the sniper until January 2027.)
			const EWeapon Carried = EWeapon(Slots[i]);
			Taken |= PickupRules::StartGunBit(Carried == EWeapon::Rifle ? PickupRules::StartGuns[0] : Carried);
		}
	}
	return Taken;
}

void FLakeSaveEntry::RestoreArsenal(FArsenal& Arsenal) const
{
	Arsenal.bJumpBoots = bJumpBoots;
	Arsenal.bDash = bDash;
	Arsenal.bInstinct = bInstinct;
	Arsenal.bRage = bRage;
	Arsenal.bLandmines = bLandmines;
	Arsenal.HeadhunterBonus = FMath::Max(0, HeadhunterBonus);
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
		Arsenal.bJumpBoots = bJumpBoots;
		Arsenal.bDash = bDash;
		Arsenal.bInstinct = bInstinct;
		Arsenal.bRage = bRage;
		Arsenal.bLandmines = bLandmines;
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

FString FLakeSaveEntry::DayLabel() const
{
	const ESaveKind Kind = GetKind();
	if (bNothingness && Kind == ESaveKind::Survival)
	{
		return FString::Printf(TEXT("Nothingness wave %d"), Day);
	}
	return FString::Printf(TEXT("%s %d"), Kind == ESaveKind::Castle ? TEXT("Day") : Kind == ESaveKind::Survival ? TEXT("Wave") : TEXT("Mission"), Day);
}

FString FLakeSaveEntry::ShownName() const
{
	return GetKind() == ESaveKind::Lake && Name == FString::Printf(TEXT("Day %d"), Day) ? DayLabel() : Name;
}

FString FLakeSaveEntry::Describe() const
{
	return FString::Printf(TEXT("%s  -  %s  -  %d HP  -  %d \u20AC"), *ShownName(), *DayLabel(), FMath::CeilToInt(Health), Money);
}

namespace
{
ULakeSaveGame* LoadSaveFile(const TCHAR* Slot)
{
	return UGameplayStatics::DoesSaveGameExist(Slot, 0) ? Cast<ULakeSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0)) : nullptr;
}
}

ULakeSaveGame* ULakeSaveGame::LoadOrCreate()
{
	ULakeSaveGame* Saves = LoadSaveFile(SlotName());
	if (!Saves)
	{
		Saves = Cast<ULakeSaveGame>(UGameplayStatics::CreateSaveGameObject(ULakeSaveGame::StaticClass()));
	}
	if (const ULakeSaveGame* Castle = Saves ? LoadSaveFile(CastleSlotName()) : nullptr)
	{
		Saves->Entries = Merge(Saves->Entries, Castle->Entries);
	}
	if (Saves)
	{
		Saves->SortLabyrinth();
	}
	return Saves;
}

bool ULakeSaveGame::OfferMultiKills(MultiRules::EMap Map, int32 Kills)
{
	BestMultiKills = FMath::Max(BestMultiKills, Kills);
	const FString Key = MultiRules::Get(Map).Option;
	if (Kills <= MultiMapKills.FindRef(Key))
	{
		return false;
	}
	MultiMapKills.Add(Key, Kills);
	return true;
}

bool ULakeSaveGame::HasAnySaveOrRecord() const
{
	return Entries.Num() > 0 || BestLevel > 0 || BestKills > 0 || BestScore > 0 || BestScoreLevel > 0 || BestLakeLevelBeaten > 0
		|| BestSurvivalKills > 0 || BestMultiKills > 0 || BestNothingnessKills > 0 || BestMultiCastleDay > 0 || LabyrinthTimesForTwo.Num() > 0 || BestSurvival2Kills > 0 || BestBigCastleKills > 0 || BestGrandCastleScore > 0
		|| BestCastleKills > 0 || BestCastleWave > 0 || BestCastleDayBeaten > 0
		|| LabyrinthHighestReached > 1 || LabyrinthHighestBeaten > 0 || LabyrinthOpened.Num() > 0
		|| LabyrinthBestTimes.ContainsByPredicate([](double Seconds) { return Seconds > 0.0; });
}

void ULakeSaveGame::SortLabyrinth()
{
	if (bLabyrinthSorted)
	{
		if (LabyrinthLevelsThen > 0 && LabyrinthLevelsThen < LabyrinthRules::TotalLevels) // new mazes have come in between since
		{
			LabyrinthRules::SortProgress(LabyrinthHighestReached, LabyrinthHighestBeaten, LabyrinthBestTimes, LabyrinthOpened, LabyrinthLevelsThen);
			LabyrinthLevelsThen = LabyrinthRules::TotalLevels;
		}
		return;
	}
	bLabyrinthSorted = true; // (in the file from the next write on; until then every load does the same again)
	LabyrinthHighestReached = LabyrinthRules::ReachedAfterUpdate(LabyrinthHighestReached, LabyrinthHighestBeaten, LabyrinthLevelsThen);
	LabyrinthLevelsThen = LabyrinthRules::TotalLevels;
	LabyrinthRules::SortProgress(LabyrinthHighestReached, LabyrinthHighestBeaten, LabyrinthBestTimes, LabyrinthOpened);
}

int32 ULakeSaveGame::Newest(const TArray<FLakeSaveEntry>& All, ESaveKind Kind)
{
	return All.IndexOfByPredicate([Kind](const FLakeSaveEntry& E) { return E.GetKind() == Kind; }); // (newest first)
}

TArray<FLakeSaveEntry> ULakeSaveGame::Only(const TArray<FLakeSaveEntry>& All, bool bCastle)
{
	return All.FilterByPredicate([bCastle](const FLakeSaveEntry& E) { return E.bCastle == bCastle; });
}

TArray<FLakeSaveEntry> ULakeSaveGame::Merge(const TArray<FLakeSaveEntry>& LakeFile, const TArray<FLakeSaveEntry>& CastleFile)
{
	TArray<FLakeSaveEntry> All = Only(LakeFile, false);
	All.Append(Only(CastleFile, true));
	for (const FLakeSaveEntry& Old : Only(LakeFile, true))
	{
		if (!CastleFile.ContainsByPredicate([&](const FLakeSaveEntry& E) { return E.Name.Equals(Old.Name, ESearchCase::IgnoreCase); }))
		{
			All.Add(Old);
		}
	}
	return All;
}

bool ULakeSaveGame::Add(const FLakeSaveEntry& Entry)
{
	Entries.RemoveAll([&](const FLakeSaveEntry& E) { return E.GetKind() == Entry.GetKind() && E.bNothingness == Entry.bNothingness && E.Name.Equals(Entry.Name, ESearchCase::IgnoreCase); });
	Entries.Insert(Entry, 0);
	Trim(Entries);
	return Write();
}

void ULakeSaveGame::Trim(TArray<FLakeSaveEntry>& InOut)
{
	// Newest first: drop the oldest of each mode past its limit.
	int32 Count[int32(ESaveKind::Count)] = {};
	const int32 Limit[int32(ESaveKind::Count)] = { MaxEntries, CastleSurvivalRules::MaxSaves, SurvivalRules::MaxSaves };
	TArray<FLakeSaveEntry> Kept;
	for (const FLakeSaveEntry& E : InOut)
	{
		const int32 Mode = int32(E.GetKind());
		if (++Count[Mode] <= Limit[Mode])
		{
			Kept.Add(E);
		}
	}
	InOut = MoveTemp(Kept);
}

bool ULakeSaveGame::Write()
{
	// The castle file first: if that fails, its games are still in the lake file they may have come from.
	const TArray<FLakeSaveEntry> All = Entries;
	const TArray<FLakeSaveEntry> CastleGames = Only(All, true);
	if (CastleGames.Num() > 0 || UGameplayStatics::DoesSaveGameExist(CastleSlotName(), 0))
	{
		ULakeSaveGame* Castle = Cast<ULakeSaveGame>(UGameplayStatics::CreateSaveGameObject(ULakeSaveGame::StaticClass()));
		if (!Castle)
		{
			return false;
		}
		Castle->Entries = CastleGames;
		if (!UGameplayStatics::SaveGameToSlot(Castle, CastleSlotName(), 0))
		{
			return false;
		}
	}
	Entries = Only(All, false);
	const bool bOk = UGameplayStatics::SaveGameToSlot(this, SlotName(), 0);
	Entries = All;
	return bOk;
}
