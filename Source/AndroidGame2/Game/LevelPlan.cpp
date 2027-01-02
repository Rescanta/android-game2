#include "Game/LevelPlan.h"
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
		{ EEnemyKind::Sentinel, EEnemyVariant::Normal },
		{ EEnemyKind::Spider, EEnemyVariant::Normal },
		{ EEnemyKind::Anaconda, EEnemyVariant::Normal },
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
	int32 N = HutArchers;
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
	return Out;
}

FString FLevelPlan::ObjectiveText() const
{
	const TArray<FString> Lines = ObjectiveLines();
	return Lines.Num() == 0 ? FString(TEXT("Nothing to kill")) : TEXT("Kill ") + FString::Join(Lines, TEXT(", "));
}

FString FLevelPlan::NextWaveText() const
{
	int32 At = 0, AllDeadFrom = INDEX_NONE;
	const int32 Last = Waves.Num() - 1; // (nothing comes after it)
	for (int32 i = Intro; i < Last; ++i)
	{
		At = FMath::Max(At, Waves[i].NextAt);
	}
	if (At == 0)
	{
		return TEXT("the next comes when all are dead");
	}
	for (int32 i = Last - 1; i > Intro && Waves[i].NextAt == 0; --i)
	{
		AllDeadFrom = i + 1 - Intro;
	}
	FString Out = FString::Printf(TEXT("the next comes when %d or fewer are left"), At);
	if (Waves[Intro].NextAt == 0)
	{
		Out += TEXT(" (after the first: when all are dead)");
	}
	if (AllDeadFrom != INDEX_NONE)
	{
		Out += FString::Printf(TEXT(", from wave %d on only when all are dead"), AllDeadFrom);
	}
	return Out;
}

// ------------------------------------------------------------------ FLakeAllies

FLakeAllies FLakeAllies::Draw(FRandomStream& Rng)
{
	FLakeAllies A;
	A.FighterMission = Rng.RandRange(First, Last);
	A.GunnerMission = Rng.RandRange(First, Last - 1);
	A.GunnerMission += A.GunnerMission >= A.FighterMission ? 1 : 0; // never the same one
	return A;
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

namespace LevelPlanLocal
{
	/** Mixes groups evenly: each kind spread over the whole length (ties: the group listed first). */
	TArray<FSpawnUnit> Mix(const TArray<TArray<FSpawnUnit>>& Kinds)
	{
		struct FKeyed
		{
			float Key;
			int32 Order;
			FSpawnUnit Unit;
		};
		TArray<FKeyed> Keyed;
		for (int32 k = 0; k < Kinds.Num(); ++k)
		{
			for (int32 i = 0; i < Kinds[k].Num(); ++i)
			{
				Keyed.Add({ (i + 0.5f) / Kinds[k].Num(), k, Kinds[k][i] });
			}
		}
		Keyed.StableSort([](const FKeyed& A, const FKeyed& B) { return A.Key != B.Key ? A.Key < B.Key : A.Order < B.Order; });
		TArray<FSpawnUnit> Out;
		for (const FKeyed& K : Keyed)
		{
			Out.Add(K.Unit);
		}
		return Out;
	}

	/** The user's missions (FWave::NextAt, FWave::MaxAlive, FSpawnUnit::From for all of a mission's waves; the exceptions are in Make). */
	struct FListed
	{
		const TCHAR* Waves;
		int32 NextAt = 0;
		int32 MaxAlive = 0;
		ESpawnFrom From = ESpawnFrom::Start;
	};
	const FListed Missions[] = {
		{ TEXT("4, 6, 10, 8 2x"), 4, 10 },
		{ TEXT("6 3x, 8 2x, 5 5x, 3 7x"), 6, 14 },
		{ TEXT("8 3y, 4 6y, 5 6y, 3 9y, 9y"), 6, 14 },
		{ TEXT("1z 8, 9y, 9y, 2z 9y"), 3, 0 },
		{ TEXT("1z 9y, 1z 9y, 1z 9y, 1z 9y, 1z 9y"), 6, 12 },
		{ TEXT("8 3y, 5 6y, 8 6x, 1z, 20t1, 20t2 1a"), 6, 11 },
		{ TEXT("3e 8x, 6e 4x, 10e, 10x 1z"), 6, 12 },
		{ TEXT("18, 12, 10 2z, 10, 3z 10"), 10, 18 },
		{ TEXT("1f, 3f, 7e 3x, 7e 3x, 7e 3x, 4e 7x"), 5, 12, ESpawnFrom::Player }, // (the runners come before wave 1)
		{ TEXT("30, 30, 30, 30, 30"), 29, 30, ESpawnFrom::AcrossFive }, // (five at a time)
		{ TEXT("4z, 4z, 4z, 4z, 4z"), 3, 4 },
		{ TEXT("1f, 10e 6x, 10e 1a 6x, 10e 6x, 10e 6x 1a, 10e 6x"), 0, 0, ESpawnFrom::Player },
		{ TEXT("2f, 10e 6y, 1z 10e 6y, 10e 6y, 10e 6y 1z, 10e 6y"), 0, 0, ESpawnFrom::Player },
		// The last: over and over until the main enemy is dead. (The archers in the hut, the two bosses and the crocodile after them are extra.)
		{ TEXT("10, 2z 8") },
	};
	static_assert(UE_ARRAY_COUNT(Missions) == LevelPlans::MaxLakeDays);
}

TArray<FWave> LevelPlans::Parse(const TCHAR* List)
{
	using namespace LevelPlanLocal;
	TArray<FWave> Out;
	TArray<FString> Parts;
	FString(List).ParseIntoArray(Parts, TEXT(","));
	for (const FString& Part : Parts)
	{
		TArray<TArray<FSpawnUnit>> Kinds;
		for (int32 i = 0; i < Part.Len();)
		{
			if (!FChar::IsDigit(Part[i]))
			{
				++i;
				continue;
			}
			int32 N = 0;
			for (; i < Part.Len() && FChar::IsDigit(Part[i]); ++i)
			{
				N = N * 10 + (Part[i] - TEXT('0'));
			}
			FSpawnUnit U = Unit(EEnemyKind::Spear);
			const TCHAR Sign = i < Part.Len() ? Part[i] : TEXT(' ');
			switch (Sign)
			{
			case TEXT('x'): U.Kind = EEnemyKind::Archer; break;
			case TEXT('y'): U.Kind = EEnemyKind::Flyer; break;
			case TEXT('z'): U.Kind = EEnemyKind::Giant; break;
			case TEXT('a'): U.Kind = EEnemyKind::Anaconda; break;
			case TEXT('e'): U.Variant = EEnemyVariant::Brute; break;
			case TEXT('f'): U.Variant = EEnemyVariant::Runner; break;
			case TEXT('s'): U.Kind = EEnemyKind::Spider; break;
			case TEXT('t'):
				++i;
				U.Kind = i < Part.Len() && Part[i] == TEXT('2') ? EEnemyKind::Sentinel : EEnemyKind::Tree;
				break;
			default: break;
			}
			i += Sign == TEXT(' ') ? 0 : 1;
			// Flyers in threes, everything else one by one.
			TArray<FSpawnUnit>& Units = Kinds.AddDefaulted_GetRef();
			const int32 Step = U.Kind == EEnemyKind::Flyer ? 3 : 1;
			for (; N > 0; N -= Step)
			{
				U.Count = FMath::Min(Step, N);
				Units.Add(U);
			}
		}
		Out.AddDefaulted_GetRef().Units = Mix(Kinds);
	}
	return Out;
}

void LevelPlans::AddPassengers(FWave& Wave, int32& Group)
{
	for (int32 i = 0; i < Wave.Units.Num(); ++i)
	{
		if (Wave.Units[i].Kind != EEnemyKind::Flyer)
		{
			continue;
		}
		Wave.Units[i].Passenger = EEnemyKind::Snake;
		const int32 Spear = Group++ % 2 ? int32(INDEX_NONE) : Wave.Units.FindLastByPredicate([](const FSpawnUnit& U) { return U.Kind == EEnemyKind::Spear && U.Variant == EEnemyVariant::Normal; });
		if (Spear != INDEX_NONE)
		{
			Wave.Units[i].Passenger = EEnemyKind::Spear;
			Wave.Units.RemoveAt(Spear);
			i -= Spear < i ? 1 : 0;
		}
	}
}

FLevelPlan LevelPlans::Make(int32 InLevel)
{
	using namespace LevelPlanLocal;
	const int32 Level = FMath::Clamp(InLevel, 1, MaxLakeDays);
	const FListed& M = Missions[Level - 1];
	FLevelPlan Out;
	Out.Level = Level;
	Out.HutArchers = HutArcherRules::CountOnDay(Level);
	Out.bEndless = Level == MaxLakeDays;
	Out.Waves = Parse(M.Waves);
	int32 Group = 0;
	for (FWave& W : Out.Waves)
	{
		AddPassengers(W, Group);
		W.NextAt = M.NextAt;
		W.MaxAlive = M.MaxAlive;
		for (FSpawnUnit& U : W.Units)
		{
			U.From = M.From;
		}
	}
	auto From = [&Out](int32 Wave, EEnemyKind Kind, ESpawnFrom Where)
	{
		for (FSpawnUnit& U : Out.Waves[Wave].Units)
		{
			U.From = U.Kind == Kind ? Where : U.From;
		}
	};
	switch (Level)
	{
	case 1:
		Out.Waves[0].bOpening = true;
		Out.Waves[0].NextAt = 0; // all of the first wave must die
		break;
	case 4:
		Out.Waves[0].NextAt = 0;
		break;
	case 6:
		// From wave 4 on all must be dead before the next comes; from wave 5 on they come from all round the lake.
		for (int32 i = 3; i < Out.Waves.Num(); ++i)
		{
			Out.Waves[i].NextAt = 0;
			Out.Waves[i].MaxAlive = 21;
			for (FSpawnUnit& U : Out.Waves[i].Units)
			{
				U.From = i >= 4 ? ESpawnFrom::AllRound : U.From;
			}
		}
		break;
	case 9:
		// Before wave 1: calm, one runner out of the nearest fog; calm, three more; calm.
		Out.Intro = 2;
		Out.Waves[0].Delay = 15.f;
		Out.Waves[1].Delay = Out.Waves[2].Delay = 10.f;
		for (int32 i = 0; i < Out.Intro; ++i)
		{
			Out.Waves[i].NextAt = 0;
			From(i, EEnemyKind::Spear, ESpawnFrom::PlayerNearest);
		}
		break;
	case 13:
		From(2, EEnemyKind::Giant, ESpawnFrom::PlayerAcross);
		From(4, EEnemyKind::Giant, ESpawnFrom::PlayerClose);
		[[fallthrough]];
	case 12:
		Out.Waves[0].Delay = Out.Waves[1].Delay = 10.f; // calm before and after the first
		break;
	default:
		break;
	}
	return Out;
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
		Out.Waves[w].NextAt = FMath::RoundToInt(Plan.Waves[w].NextAt * Scale);
		Out.Waves[w].MaxAlive = FGameSettings::ScaledCount(Plan.Waves[w].MaxAlive, Scale);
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
	Calm = 0.f;
}

bool FWaveRun::IsQuiet() const
{
	for (int32 i = Wave + 1; i < Plan.Waves.Num(); ++i)
	{
		if (Plan.Waves[i].Delay > 0.f)
		{
			return true;
		}
	}
	return false;
}

bool FWaveRun::Advance(int32 AliveCounted, int32 Queued)
{
	if (Plan.Waves.Num() == 0 || (!Plan.bEndless && Wave + 1 >= Plan.Waves.Num()))
	{
		return false;
	}
	if (Wave >= 0 && AliveCounted + Queued > Current()->NextAt)
	{
		Calm = 0.f;
		return false;
	}
	if (Calm < Plan.Waves[(Wave + 1) % Plan.Waves.Num()].Delay)
	{
		return false;
	}
	++Wave;
	KilledInWave = 0;
	WaveElapsed = 0.f;
	Calm = 0.f;
	return true;
}

bool FWaveRun::CanPlace(const FSpawnUnit& Unit, int32 AliveCounted) const
{
	const int32 Max = Current() ? Current()->MaxAlive : 0;
	return Max <= 0 || AliveCounted <= 0 || AliveCounted + Unit.Enemies() <= Max;
}

bool FWaveRun::IsComplete(int32 AliveCounted, bool bQueueEmpty) const
{
	if (Plan.Waves.Num() == 0)
	{
		return true;
	}
	return !Plan.bEndless && Wave >= Plan.Waves.Num() - 1 && AliveCounted <= 0 && bQueueEmpty;
}
