#include "Game/LevelPlan.h"
#include "Game/NightSpiderRules.h"
#include "World/HutArchers.h"

#include "Game/GameSettings.h"

namespace LevelPlanLocal
{
	struct FKindVariant
	{
		EEnemyKind Kind;
		EEnemyVariant Variant;
	};
	/** Every kind a level can hold, in the order they are listed when counts tie. */
	const FKindVariant Listed[] = {
		{ EEnemyKind::Spear, EEnemyVariant::Normal },
		{ EEnemyKind::Archer, EEnemyVariant::Normal },
		{ EEnemyKind::Flyer, EEnemyVariant::Normal },
		{ EEnemyKind::Giant, EEnemyVariant::Normal },
		{ EEnemyKind::Snake, EEnemyVariant::Normal },
		{ EEnemyKind::Spear, EEnemyVariant::Brute },
		{ EEnemyKind::Spear, EEnemyVariant::Runner },
		{ EEnemyKind::Tree, EEnemyVariant::Normal },
	};

	FSpawnUnit Unit(EEnemyKind Kind, int32 Count = 1, EEnemyVariant Variant = EEnemyVariant::Normal, EEnemyKind Passenger = EEnemyKind::Count)
	{
		FSpawnUnit U;
		U.Kind = Kind;
		U.Count = Count;
		U.Variant = Variant;
		U.Passenger = Passenger;
		return U;
	}
}

// ------------------------------------------------------------------ FLevelPlan

int32 FLevelPlan::Total() const
{
	int32 N = HutArchers + NightExtras();
	for (const FWave& W : Waves)
	{
		N += W.Enemies();
	}
	return N;
}

int32 FLevelPlan::CountOf(EEnemyKind Kind, EEnemyVariant Variant) const
{
	int32 N = 0;
	for (const FWave& W : Waves)
	{
		for (const FSpawnUnit& U : W.Units)
		{
			if (U.Kind == Kind && U.Variant == Variant)
			{
				N += U.Count;
			}
			if (U.HasPassenger() && U.Passenger == Kind && Variant == EEnemyVariant::Normal)
			{
				++N;
			}
		}
	}
	return N;
}

int32 FLevelPlan::NumBigWaves() const
{
	int32 N = 0;
	for (const FWave& W : Waves)
	{
		N += W.bBig ? 1 : 0;
	}
	return N;
}

TArray<FString> FLevelPlan::ObjectiveLines() const
{
	struct FLine
	{
		int32 Count;
		int32 Order;
		FString Text;
	};
	TArray<FLine> Lines;
	for (int32 i = 0; i < UE_ARRAY_COUNT(LevelPlanLocal::Listed); ++i)
	{
		const LevelPlanLocal::FKindVariant& KV = LevelPlanLocal::Listed[i];
		const int32 N = CountOf(KV.Kind, KV.Variant);
		if (N > 0)
		{
			Lines.Add({ N, i, FString::Printf(TEXT("%d %s"), N, *LevelPlans::Name(KV.Kind, KV.Variant, N)) });
		}
	}
	Lines.Sort([](const FLine& A, const FLine& B) { return A.Count != B.Count ? A.Count > B.Count : A.Order < B.Order; });
	TArray<FString> Out;
	for (const FLine& L : Lines)
	{
		Out.Add(L.Text);
	}
	if (HutArchers > 0)
	{
		Out.Add(FString::Printf(TEXT("all %d archers in the hut on chicken legs"), HutArchers));
	}
	if (NightSpiders > 0)
	{
		// One line, in the order they come.
		FString Night = FString::Printf(TEXT("%d %s"), NightSpiders, *LevelPlans::Name(EEnemyKind::Spider, EEnemyVariant::Normal, NightSpiders));
		if (NightWalkingTrees > 0)
		{
			Night += FString::Printf(TEXT(", then %d %s"), NightWalkingTrees, *LevelPlans::Name(EEnemyKind::Tree, EEnemyVariant::Normal, NightWalkingTrees));
		}
		if (NightTwistedTrees > 0)
		{
			Night += FString::Printf(TEXT(", then %d %s"), NightTwistedTrees, *LevelPlans::Name(EEnemyKind::Sentinel, EEnemyVariant::Normal, NightTwistedTrees));
		}
		Out.Add(Night);
	}
	return Out;
}

FString FLevelPlan::ObjectiveText() const
{
	const TArray<FString> Lines = ObjectiveLines();
	return Lines.Num() == 0 ? FString(TEXT("Nothing to kill")) : TEXT("Kill ") + FString::Join(Lines, TEXT(", "));
}

// ------------------------------------------------------------------ LevelPlans

FString LevelPlans::Name(EEnemyKind Kind, EEnemyVariant Variant, int32 Count)
{
	const bool bOne = Count == 1;
	if (Kind == EEnemyKind::Spear)
	{
		switch (Variant)
		{
		case EEnemyVariant::Brute: return bOne ? TEXT("brute (very strong)") : TEXT("brutes (very strong)");
		case EEnemyVariant::Runner: return bOne ? TEXT("runner (very fast)") : TEXT("runners (very fast)");
		default: return bOne ? TEXT("enemy with a spear") : TEXT("enemies with spears");
		}
	}
	switch (Kind)
	{
	case EEnemyKind::Archer: return bOne ? TEXT("archer") : TEXT("archers");
	case EEnemyKind::Snake: return bOne ? TEXT("snake") : TEXT("snakes");
	case EEnemyKind::Giant: return bOne ? TEXT("giant") : TEXT("giants");
	case EEnemyKind::Flyer: return bOne ? TEXT("flying enemy") : TEXT("flying enemies");
	case EEnemyKind::Tree: return bOne ? TEXT("walking tree") : TEXT("walking trees");
	case EEnemyKind::Slime: return bOne ? TEXT("slime") : TEXT("slimes");
	case EEnemyKind::Anaconda: return bOne ? TEXT("anaconda") : TEXT("anacondas");
	case EEnemyKind::Mosquito: return bOne ? TEXT("giant mosquito") : TEXT("giant mosquitoes");
	case EEnemyKind::Sentinel: return bOne ? TEXT("twisted tree") : TEXT("twisted trees");
	case EEnemyKind::Crocodile: return bOne ? TEXT("crocodile") : TEXT("crocodiles");
	case EEnemyKind::Spider: return bOne ? TEXT("spider") : TEXT("spiders");
	default: return bOne ? TEXT("enemy") : TEXT("enemies");
	}
}

int32 LevelPlans::SevenMinuteCount(EEnemyKind Kind, int32 OldDay)
{
	using namespace SpawnRules;
	if (Kind == EEnemyKind::Snake || Kind == EEnemyKind::Tree || Kind >= EEnemyKind::Slime || !AppearsOn(Kind, OldDay))
	{
		return 0;
	}
	const FKindSpec S = DaySpec(Kind, OldDay);
	int32 N = S.Initial;
	if (UsesNormalClock(Kind, OldDay))
	{
		N += FMath::FloorToInt(SpawnWindowSeconds / S.Interval) * S.GroupSize;
	}
	else
	{
		// Timed groups (a giant every 5 minutes) inside the window, not the one at its very end.
		N += ScheduledGroups(Kind, OldDay, -1.f, SpawnWindowSeconds - 0.01f) * S.GroupSize;
	}
	return N;
}

FWave LevelPlans::BigWave()
{
	using namespace LevelPlanLocal;
	FWave W;
	W.bBig = true;
	// Spread out so each kind keeps coming: flyers (the lowest of each three carrying a spear creature or a snake),
	// brutes, runners and walking trees.
	W.Units = {
		Unit(EEnemyKind::Flyer, 3, EEnemyVariant::Normal, EEnemyKind::Spear),
		Unit(EEnemyKind::Spear, 1, EEnemyVariant::Runner),
		Unit(EEnemyKind::Spear, 1, EEnemyVariant::Runner),
		Unit(EEnemyKind::Spear, 1, EEnemyVariant::Brute),
		Unit(EEnemyKind::Tree),
		Unit(EEnemyKind::Flyer, 3, EEnemyVariant::Normal, EEnemyKind::Snake),
		Unit(EEnemyKind::Spear, 1, EEnemyVariant::Runner),
		Unit(EEnemyKind::Spear, 1, EEnemyVariant::Runner),
		Unit(EEnemyKind::Spear, 1, EEnemyVariant::Brute),
		Unit(EEnemyKind::Tree),
		Unit(EEnemyKind::Flyer, 3, EEnemyVariant::Normal, EEnemyKind::Spear),
	};
	return W;
}

TArray<FWave> LevelPlans::InOrder(const TArray<FSpawnUnit>& Groups, int32 Size)
{
	// Flyers in threes, everything else one by one, in the order given.
	TArray<FSpawnUnit> Units;
	for (const FSpawnUnit& G : Groups)
	{
		const int32 Step = G.Kind == EEnemyKind::Flyer ? 3 : 1;
		for (int32 Left = G.Count; Left > 0; Left -= Step)
		{
			FSpawnUnit U = G;
			U.Count = FMath::Min(Step, Left);
			if (G.Kind != EEnemyKind::Flyer)
			{
				U.Passenger = EEnemyKind::Count;
			}
			Units.Add(U);
		}
	}
	TArray<FWave> Waves;
	int32 InWave = 0;
	for (const FSpawnUnit& U : Units)
	{
		if (Waves.Num() == 0 || (InWave > 0 && InWave + U.Count > FMath::Max(Size, 1)))
		{
			Waves.AddDefaulted();
			InWave = 0;
		}
		Waves.Last().Units.Add(U);
		InWave += U.Count;
	}
	return Waves;
}

bool LevelPlans::Custom(int32 Level, FLevelPlan& Out)
{
	using namespace LevelPlanLocal;
	TArray<FSpawnUnit> Groups;
	switch (Level)
	{
	case 1:
		// Day 1: two full waves with spears (after the 4 of the opening wave and the small second wave, below).
		Groups = { Unit(EEnemyKind::Spear, WaveSize * 2) };
		break;
	case MaxLakeDays:
		// The last day: 10 with spears, 2 giants + 8 with spears, 10 with spears... until the main enemy is dead.
		// (The archers in the hut, the two bosses and the crocodile after them are extra.)
		Groups = { Unit(EEnemyKind::Spear, WaveSize), Unit(EEnemyKind::Giant, 2), Unit(EEnemyKind::Spear, WaveSize - 2) };
		break;
	default:
		return false;
	}
	Out = FLevelPlan();
	Out.Level = Level;
	Out.bCustom = true;
	Out.bEndless = Level == MaxLakeDays;
	Out.bFighter = Level == FighterLevel;
	Out.Waves = InOrder(Groups);
	if (Level == 1)
	{
		FWave Opening;
		Opening.bOpening = true;
		Opening.Units.Init(Unit(EEnemyKind::Spear), OpeningEnemies);
		Out.Waves.Insert(InOrder({ Unit(EEnemyKind::Spear, SecondWaveEnemies) }), 0);
		Out.Waves.Insert(Opening, 0);
	}
	return true;
}

FLevelPlan LevelPlans::Make(int32 Level)
{
	using namespace LevelPlanLocal;
	FLevelPlan Plan;
	if (Custom(Level, Plan))
	{
		return Plan;
	}
	Plan.Level = Level;
	Plan.HutArchers = HutArcherRules::CountOnDay(Level);
	Plan.NightSpiders = NightSpiderRules::CountOnDay(Level);
	Plan.NightWalkingTrees = NightSpiderRules::WalkingTreesOnDay(Level);
	Plan.NightTwistedTrees = NightSpiderRules::TwistedTreesOnDay(Level);
	Plan.bFighter = Level == FighterLevel;
	const int32 Day = OldDay(Level);
	int32 Spears = SevenMinuteCount(EEnemyKind::Spear, Day);
	const int32 Archers = SevenMinuteCount(EEnemyKind::Archer, Day);
	const int32 Flyers = SevenMinuteCount(EEnemyKind::Flyer, Day);
	const int32 Giants = SevenMinuteCount(EEnemyKind::Giant, Day) + (IsHard(Level) ? 1 : 0);

	// Each three flyers carry one: every other group a snake (an extra enemy), the rest a spear creature (one of the
	// level's own, while there are any).
	struct FKeyed
	{
		float Key;
		int32 Order;
		FSpawnUnit Unit;
	};
	TArray<FKeyed> Keyed;
	auto AddSpread = [&Keyed](const TArray<FSpawnUnit>& Units, int32 Order)
	{
		for (int32 i = 0; i < Units.Num(); ++i)
		{
			Keyed.Add({ (i + 0.5f) / Units.Num(), Order, Units[i] });
		}
	};
	TArray<FSpawnUnit> FlyerUnits;
	for (int32 Left = Flyers, i = 0; Left > 0; Left -= 3, ++i)
	{
		EEnemyKind Passenger = EEnemyKind::Snake;
		if (i % 2 == 0 && Spears > 0)
		{
			Passenger = EEnemyKind::Spear;
			--Spears;
		}
		FlyerUnits.Add(Unit(EEnemyKind::Flyer, FMath::Min(3, Left), EEnemyVariant::Normal, Passenger));
	}
	TArray<FSpawnUnit> SpearUnits, ArcherUnits, GiantUnits;
	SpearUnits.Init(Unit(EEnemyKind::Spear), Spears);
	ArcherUnits.Init(Unit(EEnemyKind::Archer), Archers);
	GiantUnits.Init(Unit(EEnemyKind::Giant), Giants);
	AddSpread(SpearUnits, 0);
	AddSpread(ArcherUnits, 1);
	AddSpread(FlyerUnits, 2);
	AddSpread(GiantUnits, 3);
	Keyed.StableSort([](const FKeyed& A, const FKeyed& B) { return A.Key != B.Key ? A.Key < B.Key : A.Order < B.Order; });
	TArray<FSpawnUnit> Ordered;
	for (const FKeyed& K : Keyed)
	{
		Ordered.Add(K.Unit);
	}
	const TArray<FWave> Normal = InOrder(Ordered, WaveSizeFor(Level));
	// Every 3rd wave is a big one.
	for (int32 i = 0; i < Normal.Num(); ++i)
	{
		Plan.Waves.Add(Normal[i]);
		if ((i + 1) % (BigWaveEvery - 1) == 0)
		{
			Plan.Waves.Add(BigWave());
		}
	}
	if (Plan.Waves.Num() > MaxWaves)
	{
		// Whatever would have come later never comes, but one of the giants lost that way comes in wave 1.
		Plan.Waves.SetNum(MaxWaves);
		if (Plan.CountOf(EEnemyKind::Giant) < Giants)
		{
			Plan.Waves[0].Units.Add(Unit(EEnemyKind::Giant));
		}
	}
	if (!HasBigWaves(Level))
	{
		Plan.Waves.RemoveAll([](const FWave& W) { return W.bBig; });
	}
	if (IsHard(Level))
	{
		for (FWave& W : Plan.Waves)
		{
			// The carried ones stay (every flyer trio carries somebody), the last of the others go.
			int32 InWave = 0;
			for (const FSpawnUnit& U : W.Units)
			{
				InWave += U.Kind == EEnemyKind::Spear ? U.Count : U.HasPassenger() && U.Passenger == EEnemyKind::Spear ? 1 : 0;
			}
			for (int32 i = W.Units.Num() - 1; i >= 0 && InWave > MaxSpearsInHardWave; --i)
			{
				if (W.Units[i].Kind == EEnemyKind::Spear)
				{
					InWave -= W.Units[i].Count;
					W.Units.RemoveAt(i);
				}
			}
		}
	}
	if (Level == FirstGiantLevel)
	{
		Plan.Waves.Last().Units.Add(Unit(EEnemyKind::Giant)); // the very last enemy of the day
	}
	return Plan;
}

FLevelPlan LevelPlans::Scaled(const FLevelPlan& Plan, float Scale)
{
	if (FMath::IsNearlyEqual(Scale, 1.f))
	{
		return Plan;
	}
	FLevelPlan Out = Plan;
	for (int32 w = 0; w < Plan.Waves.Num(); ++w)
	{
		const int32 From = Plan.Waves[w].Enemies();
		const int32 To = FGameSettings::ScaledCount(From, Scale);
		TArray<FSpawnUnit>& Units = Out.Waves[w].Units;
		Units.Reset();
		// Each enemy in order gets its even share of the new total, so the mix stays the same.
		int32 Seen = 0;
		auto Share = [&](int32 N)
		{
			auto Upto = [&](int32 I) { return (2 * I * To + From) / (2 * From); };
			const int32 Before = Upto(Seen);
			Seen += N;
			return Upto(Seen) - Before;
		};
		for (const FSpawnUnit& U : Plan.Waves[w].Units)
		{
			int32 Flyers = Share(U.Count);
			int32 Passengers = U.HasPassenger() ? Share(1) : 0;
			if (U.Kind != EEnemyKind::Flyer)
			{
				FSpawnUnit One = U;
				One.Count = 1;
				for (int32 i = 0; i < Flyers; ++i)
				{
					Units.Add(One);
				}
				continue;
			}
			// Flyers in threes again, the first ones carrying the passengers (each needs a flyer under which to hang).
			while (Passengers > (Flyers + 2) / 3)
			{
				--Passengers;
				++Flyers;
			}
			for (; Flyers > 0; Flyers -= 3)
			{
				FSpawnUnit Group = U;
				Group.Count = FMath::Min(3, Flyers);
				Group.Passenger = Passengers > 0 ? U.Passenger : EEnemyKind::Count;
				--Passengers;
				Units.Add(Group);
			}
		}
	}
	return Out;
}

// ------------------------------------------------------------------ FWaveRun

void FWaveRun::Start(const FLevelPlan& InPlan)
{
	Plan = InPlan;
	Wave = -1;
	Killed = 0;
	KilledInWave = 0;
	WaveElapsed = 0.f;
	OpeningClearedAt = -1.f;
}

bool FWaveRun::Advance(int32 AliveCounted, bool bQueueEmpty)
{
	if (Plan.Waves.Num() == 0 || (!Plan.bEndless && Wave + 1 >= Plan.Waves.Num()))
	{
		return false;
	}
	const bool bOpening = Current() && Current()->bOpening;
	if (bOpening && AliveCounted <= 0 && bQueueEmpty)
	{
		if (OpeningClearedAt < 0.f)
		{
			OpeningClearedAt = WaveElapsed;
		}
		if (WaveElapsed - OpeningClearedAt < AfterOpeningSeconds)
		{
			return false;
		}
	}
	if (Wave < 0 || (AliveCounted <= 0 && bQueueEmpty))
	{
		++Wave;
		KilledInWave = 0;
		WaveElapsed = 0.f;
		OpeningClearedAt = -1.f;
		return true;
	}
	return false;
}

bool FWaveRun::IsComplete(int32 AliveCounted, bool bQueueEmpty) const
{
	if (Plan.Waves.Num() == 0)
	{
		return true;
	}
	return !Plan.bEndless && Wave >= Plan.Waves.Num() - 1 && AliveCounted <= 0 && bQueueEmpty;
}
