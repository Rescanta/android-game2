#include "Game/TestRules.h"

namespace TestRulesLocal
{
	const TestRules::FEnemyOption Options[TestRules::NumOptions] = {
		{ TEXT("Spear"),  TEXT("Spear creature"), EEnemyKind::Spear,  EEnemyVariant::Normal },
		{ TEXT("Archer"), TEXT("Archer"),         EEnemyKind::Archer, EEnemyVariant::Normal },
		{ TEXT("Flyer"),  TEXT("Flying enemy"),   EEnemyKind::Flyer,  EEnemyVariant::Normal },
		{ TEXT("Giant"),  TEXT("Giant"),          EEnemyKind::Giant,  EEnemyVariant::Normal },
		{ TEXT("Snake"),  TEXT("Snake"),          EEnemyKind::Snake,  EEnemyVariant::Normal },
		{ TEXT("Brute"),  TEXT("Brute"),          EEnemyKind::Spear,  EEnemyVariant::Brute  },
		{ TEXT("Runner"), TEXT("Runner"),         EEnemyKind::Spear,  EEnemyVariant::Runner },
		{ TEXT("Tree"),   TEXT("Walking tree"),   EEnemyKind::Tree,   EEnemyVariant::Normal },
		{ TEXT("Slime"),    TEXT("Slime (splits in 3)"), EEnemyKind::Slime,    EEnemyVariant::Normal },
		{ TEXT("Anaconda"), TEXT("Golden anaconda"),     EEnemyKind::Anaconda, EEnemyVariant::Normal },
		{ TEXT("Mosquito"), TEXT("Giant mosquito"),      EEnemyKind::Mosquito, EEnemyVariant::Normal },
		{ TEXT("Sentinel"), TEXT("Twisted tree"),        EEnemyKind::Sentinel, EEnemyVariant::Normal },
		{ TEXT("Spider"),   TEXT("Spider"),              EEnemyKind::Spider,   EEnemyVariant::Normal },
	};
}

const TestRules::FEnemyOption& TestRules::Option(int32 Index)
{
	return TestRulesLocal::Options[FMath::Clamp(Index, 0, NumOptions - 1)];
}

void TestRules::FTestConfig::Set(int32 Index, int32 Value)
{
	if (Index >= 0 && Index < NumOptions)
	{
		Counts[Index] = FMath::Clamp(Value, 0, MaxCount);
	}
}

void TestRules::FTestConfig::Clear()
{
	for (int32& C : Counts)
	{
		C = 0;
	}
}

int32 TestRules::FTestConfig::Total() const
{
	int32 Sum = 0;
	for (const int32 C : Counts)
	{
		Sum += C;
	}
	return Sum;
}

FString TestRules::FTestConfig::ToOptionString() const
{
	TArray<FString> Parts;
	Parts.Reserve(NumOptions);
	for (int32 i = 0; i < NumOptions; ++i)
	{
		Parts.Add(FString::FromInt(Counts[i]));
	}
	return FString::Join(Parts, TEXT(","));
}

TestRules::FTestConfig TestRules::FTestConfig::FromOptionString(const FString& Str)
{
	FTestConfig Out;
	if (Str.IsEmpty())
	{
		return Out;
	}
	TArray<FString> Parts;
	Str.ParseIntoArray(Parts, TEXT(","), false);
	for (int32 i = 0; i < Parts.Num() && i < NumOptions; ++i)
	{
		Out.Set(i, FCString::Atoi(*Parts[i]));
	}
	return Out;
}

TArray<FVector2D> TestRules::SpawnPositions(int32 Count, const FVector2D& PlayerXY, float FacingYawDeg, FRandomStream& Rng)
{
	TArray<FVector2D> Out;
	if (Count <= 0)
	{
		return Out;
	}
	Out.Reserve(Count);
	const float Limit = ArenaHalfMetres - 4.f;
	const float BaseAngle = FMath::DegreesToRadians(FacingYawDeg);
	const float GoldenAngle = 2.39996323f; // spreads arbitrary counts evenly without clumping

	for (int32 i = 0; i < Count; ++i)
	{
		float Angle = BaseAngle;
		float Dist = 28.f;
		if (Count == 1)
		{
			Angle = BaseAngle;
			Dist = 28.f;
		}
		else if (Count <= 6)
		{
			// Line up in an arc in front of the player so small tests are immediately visible.
			const float T = float(i) / float(Count - 1) - 0.5f;
			Angle = BaseAngle + T * FMath::DegreesToRadians(90.f);
			Dist = 26.f + (i % 2) * 5.f;
		}
		else
		{
			const float Frac = float(i + 0.5f) / float(Count);
			Angle = BaseAngle + i * GoldenAngle;
			Dist = FMath::Lerp(22.f, Limit - 2.f, FMath::Sqrt(Frac));
		}
		FVector2D P = PlayerXY + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Dist;
		// Tiny jitter for large groups so identical positions never stack.
		if (Count > 6)
		{
			P += FVector2D(Rng.FRandRange(-1.2f, 1.2f), Rng.FRandRange(-1.2f, 1.2f));
		}
		P.X = FMath::Clamp(P.X, -Limit, Limit);
		P.Y = FMath::Clamp(P.Y, -Limit, Limit);
		// Ensure it stays comfortably away from the player even if PlayerXY was near a corner.
		if (FVector2D::Distance(P, PlayerXY) < 18.f)
		{
			const FVector2D Away = (-PlayerXY).GetSafeNormal();
			const FVector2D Dir = Away.IsNearlyZero() ? FVector2D(FMath::Cos(BaseAngle), FMath::Sin(BaseAngle)) : Away;
			P = PlayerXY + Dir * 24.f;
			P.X = FMath::Clamp(P.X, -Limit, Limit);
			P.Y = FMath::Clamp(P.Y, -Limit, Limit);
		}
		Out.Add(P);
	}
	return Out;
}

TArray<TestRules::FTestSpawn> TestRules::BuildSpawns(const FTestConfig& Config, const FVector2D& PlayerXY, float FacingYawDeg, FRandomStream& Rng)
{
	const int32 Total = Config.Total();
	TArray<FTestSpawn> Out;
	if (Total <= 0)
	{
		return Out;
	}
	const TArray<FVector2D> Spots = SpawnPositions(Total, PlayerXY, FacingYawDeg, Rng);
	Out.Reserve(Total);
	int32 SpotIdx = 0;

	for (int32 Opt = 0; Opt < NumOptions; ++Opt)
	{
		const int32 N = Config.Get(Opt);
		if (N <= 0)
		{
			continue;
		}
		const FEnemyOption& Spec = Option(Opt);
		if (Spec.Kind == EEnemyKind::Flyer)
		{
			TArray<float> Heights;
			Heights.Reserve(N);
			for (int32 i = 0; i < N; ++i)
			{
				Heights.Add(SpawnRules::RandomFlyHeight(Rng));
			}
			// Assign climb-back style in groups of 3 (same feel as normal flyers, with no passengers).
			TArray<bool> Climbs;
			Climbs.Init(true, N);
			for (int32 Start = 0; Start < N; Start += 3)
			{
				const int32 Len = FMath::Min(3, N - Start);
				TArray<float> Chunk;
				for (int32 k = 0; k < Len; ++k)
				{
					Chunk.Add(Heights[Start + k]);
				}
				const TArray<bool> C = SpawnRules::FlyersClimbBack(Chunk);
				for (int32 k = 0; k < Len; ++k)
				{
					Climbs[Start + k] = C[k];
				}
			}
			for (int32 i = 0; i < N; ++i)
			{
				FTestSpawn S;
				S.Kind = Spec.Kind;
				S.Variant = Spec.Variant;
				S.XY = Spots[SpotIdx++];
				S.FlyHeightMetres = Heights[i];
				S.bFlyerClimbsBack = Climbs[i];
				Out.Add(S);
			}
		}
		else
		{
			for (int32 i = 0; i < N; ++i)
			{
				FTestSpawn S;
				S.Kind = Spec.Kind;
				S.Variant = Spec.Variant;
				S.XY = Spots[SpotIdx++];
				Out.Add(S);
			}
		}
	}
	return Out;
}
