#include "Game/LabyrinthFoes.h"

#include "Game/SpawnRules.h"

namespace LabyrinthFoes
{
	int32 FStage::Total() const
	{
		int32 N = 0;
		for (const int32 G : Groups)
		{
			N += G;
		}
		return N;
	}

	const TArray<FStage>& Stages()
	{
		static const TArray<FStage> All = {
			{ EFoe::Spear, 25.f, 35.f, { 2, 3, 4 } },
			{ EFoe::Flyer, 180.f, 40.f, { 2, 3, 3 } },
			{ EFoe::Giant, 330.f, 55.f, { 1, 1, 2 } },
			{ EFoe::Fire, 510.f, 50.f, { 1, 2, 2 } },
			{ EFoe::Axe, 690.f, 0.f, { 1 } },
		};
		return All;
	}

	int32 TotalFoes()
	{
		int32 N = 0;
		for (const FStage& S : Stages())
		{
			N += S.Total();
		}
		return N;
	}

	const TCHAR* Name(EFoe Foe)
	{
		switch (Foe)
		{
		case EFoe::Spear: return TEXT("SPEAR ENEMIES");
		case EFoe::Flyer: return TEXT("FLYING ENEMIES");
		case EFoe::Giant: return TEXT("GIANTS");
		case EFoe::Fire:  return TEXT("FIRE BREATHERS");
		default:          return TEXT("THE RED BRUTE WITH THE AXE");
		}
	}

	FString ComingText(EFoe Foe)
	{
		return FString::Printf(TEXT("%s %s IN THE LABYRINTH!"), Name(Foe), Foe == EFoe::Axe ? TEXT("IS") : TEXT("ARE"));
	}

	FString BeatenText(EFoe Foe)
	{
		return FString::Printf(TEXT("%s DEFEATED  -  guns filled up, +%d%% health"), Name(Foe), FMath::RoundToInt(HealShare * 100.f));
	}

	float Health(EFoe Foe)
	{
		switch (Foe)
		{
		case EFoe::Spear: return 100.f;
		case EFoe::Flyer: return FlyerHealth;
		case EFoe::Giant: return SpawnRules::GiantHealth(GiantMetres);
		case EFoe::Fire:  return FireHealth;
		default:          return AxeHealth;
		}
	}

	FArsenal StartingArsenal()
	{
		FArsenal A = FArsenal::Empty();
		A.SetSlot(0, EWeapon::Pistol);
		A.SetSlot(1, EWeapon::Shotgun);
		A.SetSlot(2, EWeapon::Rifle);
		A.SetSlot(3, EWeapon::Knife);
		A.SelectSlot(0);
		return A;
	}

	bool FRun::Tick(float DeltaSeconds, int32 AfterPlayer, EFoe* OutNewKind)
	{
		Seconds += FMath::Max(0.f, DeltaSeconds);
		if (Stage >= Stages().Num() || Queue.Num() > 0 || AfterPlayer > MaxAliveForMore)
		{
			return false;
		}
		const FStage& S = Stages()[Stage];
		if (Seconds < S.FromSeconds + S.GroupSeconds * Group)
		{
			return false;
		}
		for (int32 i = 0; i < S.Groups[Group]; ++i)
		{
			Queue.Add(S.Foe);
		}
		const bool bNew = Group == 0;
		if (bNew && OutNewKind)
		{
			*OutNewKind = S.Foe;
		}
		if (++Group >= S.Groups.Num())
		{
			Group = 0;
			++Stage;
		}
		return bNew;
	}

	EFoe FRun::TakeBeaten(const int32 (&AliveOf)[NumFoes])
	{
		for (int32 i = 0; i < Stage && i < Stages().Num(); ++i)
		{
			const EFoe Foe = Stages()[i].Foe;
			if (!bBeaten[int32(Foe)] && AliveOf[int32(Foe)] <= 0 && !Queue.Contains(Foe))
			{
				bBeaten[int32(Foe)] = true;
				return Foe;
			}
		}
		return EFoe::Count;
	}

	bool FRun::IsAllBeaten() const
	{
		for (const bool b : bBeaten)
		{
			if (!b)
			{
				return false;
			}
		}
		return true;
	}

	int32 FRun::ToCome() const
	{
		int32 N = Queue.Num();
		for (int32 i = Stage; i < Stages().Num(); ++i)
		{
			for (int32 g = i == Stage ? Group : 0; g < Stages()[i].Groups.Num(); ++g)
			{
				N += Stages()[i].Groups[g];
			}
		}
		return N;
	}

	void FRun::Skip(float BySeconds)
	{
		Seconds += FMath::Max(0.f, BySeconds);
		while (Stage < Stages().Num() && Stages()[Stage].FromSeconds + Stages()[Stage].GroupSeconds * Group < Seconds)
		{
			if (++Group >= Stages()[Stage].Groups.Num())
			{
				if (Stage == Stages().Num() - 1)
				{
					Group = 0; // the last one can't be skipped: he comes now
					break;
				}
				bBeaten[int32(Stages()[Stage].Foe)] = true;
				Group = 0;
				++Stage;
			}
		}
	}

	float FRun::NextGroupIn() const
	{
		return Stage < Stages().Num() ? FMath::Max(0.f, Stages()[Stage].FromSeconds + Stages()[Stage].GroupSeconds * Group - Seconds) : -1.f;
	}

	float FRun::NextKindIn(EFoe& OutFoe) const
	{
		const int32 Next = Group > 0 ? Stage + 1 : Stage;
		if (Next >= Stages().Num())
		{
			return -1.f;
		}
		OutFoe = Stages()[Next].Foe;
		return FMath::Max(0.f, Stages()[Next].FromSeconds - Seconds);
	}
}
