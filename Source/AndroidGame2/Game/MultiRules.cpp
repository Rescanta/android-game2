#include "Game/MultiRules.h"

#include "Game/SurvivalMaps.h"

const MultiRules::FMapInfo& MultiRules::Get(EMap Map)
{
	static const FMapInfo Maps[NumMaps] = {
		{ SurvivalMaps::Get(SurvivalMaps::EMap::Fog).Name, TEXT("thick fog"), SurvivalMaps::Get(SurvivalMaps::EMap::Fog).Texture, TEXT("Fog") },
		{ SurvivalMaps::Get(SurvivalMaps::EMap::Ruins).Name, TEXT("broken arena"), SurvivalMaps::Get(SurvivalMaps::EMap::Ruins).Texture, TEXT("Ruins") },
		{ SurvivalMaps::Get(SurvivalMaps::EMap::GrandCastle).Name, TEXT("36 dark halls"), SurvivalMaps::Get(SurvivalMaps::EMap::GrandCastle).Texture, TEXT("GrandCastle") },
		{ SurvivalMaps::Get(SurvivalMaps::EMap::BigCastle).Name, TEXT("ancient fortress"), SurvivalMaps::Get(SurvivalMaps::EMap::BigCastle).Texture, TEXT("BigCastle") },
		{ TEXT("NOTHINGNESS"), TEXT("plain empty square"), TEXT("/Game/UI/T_MapNothingness.T_MapNothingness"), TEXT("Nothingness") },
		{ TEXT("CASTLE DEFENCE"), TEXT("9 days of siege"), TEXT("/Game/UI/T_MapCastle.T_MapCastle"), TEXT("CastleDefence") },
		{ TEXT("LABYRINTH"), TEXT("find the way out"), TEXT("/Game/UI/T_MapLabyrinth.T_MapLabyrinth"), TEXT("Labyrinth") },
	};
	return Maps[FMath::Clamp(int32(Map), 0, NumMaps - 1)];
}

MultiRules::EMap MultiRules::FromIndex(int32 Index)
{
	return Index >= 0 && Index < NumMaps ? EMap(Index) : EMap::Nothingness;
}

MultiRules::EMap MultiRules::FromOption(const FString& Option)
{
	if (Option.StartsWith(Get(EMap::Labyrinth).Option)) // (+ the maze's number)
	{
		return EMap::Labyrinth;
	}
	for (int32 i = 0; i < NumMaps; ++i)
	{
		if (Option.Equals(Get(EMap(i)).Option, ESearchCase::IgnoreCase))
		{
			return EMap(i);
		}
	}
	return EMap::Nothingness;
}

int32 MultiRules::MazeFromOption(const FString& Option)
{
	return FMath::Max(1, FCString::Atoi(*Option.RightChop(FCString::Strlen(Get(EMap::Labyrinth).Option))));
}

FString MultiRules::OptionOf(EMap Map, int32 Maze)
{
	return Map == EMap::Labyrinth ? FString::Printf(TEXT("%s%d"), Get(Map).Option, FMath::Max(1, Maze)) : FString(Get(Map).Option);
}

FString MultiRules::HostOptions(EMap Map, bool bInternet, bool bPublic, int32 Maze)
{
	return FString::Printf(TEXT("listen?NewGame?Survival?Multi%s%s?MultiMap=%s"), bInternet ? TEXT("?Internet") : TEXT(""), bPublic ? TEXT("?Public") : TEXT("?Private"), *OptionOf(Map, Maze));
}

FArsenal MultiRules::ArsenalOf(EMap Map)
{
	return Map == EMap::CastleDefence ? CastleArsenal() : Map == EMap::Labyrinth ? LabyrinthArsenal() : StartingArsenal();
}

FArsenal MultiRules::CastleArsenal()
{
	FArsenal A = FArsenal::Empty();
	A.SetSlot(0, EWeapon::Pistol);
	A.SetSlot(1, EWeapon::Knife);
	A.SelectSlot(0);
	return A;
}

FArsenal MultiRules::LabyrinthArsenal()
{
	FArsenal A = FArsenal::Empty();
	A.SetSlot(0, EWeapon::Pistol);
	A.SetSlot(1, EWeapon::Shotgun);
	A.SetSlot(2, EWeapon::Rifle);
	A.SetSlot(3, EWeapon::Knife);
	A.SelectSlot(0);
	return A;
}

bool MultiRules::InFogBand(const FVector2D& XY)
{
	const float Edge = FMath::Max(FMath::Abs(XY.X), FMath::Abs(XY.Y));
	return Edge >= WalkHalfMetres + FogLayerDistance[0];
}

FArsenal MultiRules::StartingArsenal()
{
	FArsenal A = FArsenal::Empty();
	A.SetSlot(0, EWeapon::Pistol);
	A.SetSlot(1, EWeapon::Knife);
	A.SetSlot(2, EWeapon::Shotgun);
	A.SetSlot(3, EWeapon::WallGun);
	A.SelectSlot(0);
	return A;
}

void MultiRules::KeepUnlimitedFull(FArsenal& Arsenal, bool bShotgunToo)
{
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const EWeapon W = Arsenal.GetWeaponInSlot(i);
		if (W == NoWeapon || !IsUnlimited(W, bShotgunToo))
		{
			continue;
		}
		FRifleState S = Arsenal.StateOfSlot(i);
		const int32 Full = FMath::Max(S.MaxTotal - S.Ammo, S.MagazineSize);
		if (S.Reserve != Full)
		{
			S.Reserve = Full;
			Arsenal.SetSlotState(i, S);
		}
	}
}

FString MultiRules::AmmoText(const FRifleState& State, bool bUnlimited)
{
	if (State.IsMelee())
	{
		return FString();
	}
	return bUnlimited ? FString::Printf(TEXT("%d"), State.Ammo) : FString::Printf(TEXT("%d / %d"), State.Ammo, State.Reserve);
}

FVector2D MultiRules::SpawnXY(int32 PlayerIndex)
{
	return FVector2D(0.f, PlayerIndex <= 0 ? -1.5f : 1.5f);
}

float MultiRules::NearestPlayerMetres(const FVector2D& P, const TArray<FVector2D>& Players)
{
	float Best = TNumericLimits<float>::Max();
	for (const FVector2D& Player : Players)
	{
		Best = FMath::Min(Best, FVector2D::Distance(P, Player));
	}
	return Best;
}

void MultiRules::KeepAwayFromPlayers(TArray<FVector2D>& Spawns, const TArray<FVector2D>& Players, float Limit)
{
	constexpr int32 Directions = 32;
	for (FVector2D& Spawn : Spawns)
	{
		const FVector2D From(FMath::Clamp(Spawn.X, -Limit, Limit), FMath::Clamp(Spawn.Y, -Limit, Limit));
		FVector2D Best = From;
		float BestAway = NearestPlayerMetres(From, Players);
		// Rings 1 m apart round the first place; on each, the first direction tried points away from the nearest player.
		FVector2D Away = FVector2D(1.f, 0.f);
		float Nearest = TNumericLimits<float>::Max();
		for (const FVector2D& Player : Players)
		{
			if (FVector2D::Distance(From, Player) < Nearest)
			{
				Nearest = FVector2D::Distance(From, Player);
				Away = (From - Player).GetSafeNormal();
			}
		}
		if (Away.IsNearlyZero())
		{
			Away = FVector2D(1.f, 0.f);
		}
		const float Base = FMath::Atan2(Away.Y, Away.X);
		for (float R = 1.f; BestAway < MinEnemySpawnMetres && R <= 4.f * Limit; R += 1.f)
		{
			for (int32 i = 0; i < Directions; ++i)
			{
				// 0, +1, -1, +2, -2 ... steps round from the "away" direction.
				const int32 Step = (i + 1) / 2 * (i % 2 ? 1 : -1);
				const float A = Base + Step * UE_TWO_PI / Directions;
				FVector2D Q = From + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
				Q = FVector2D(FMath::Clamp(Q.X, -Limit, Limit), FMath::Clamp(Q.Y, -Limit, Limit));
				const float D = NearestPlayerMetres(Q, Players);
				if (D > BestAway)
				{
					BestAway = D;
					Best = Q;
					if (D >= MinEnemySpawnMetres)
					{
						break;
					}
				}
			}
		}
		Spawn = Best;
	}
}

bool MultiRules::IsValidIPv4(const FString& Text)
{
	TArray<FString> Parts;
	Text.TrimStartAndEnd().ParseIntoArray(Parts, TEXT("."), false);
	if (Parts.Num() != 4)
	{
		return false;
	}
	for (const FString& P : Parts)
	{
		if (P.IsEmpty() || P.Len() > 3 || !P.IsNumeric() || P.Contains(TEXT("-")) || P.Contains(TEXT("+")) || P.Contains(TEXT(".")))
		{
			return false;
		}
		if (FCString::Atoi(*P) > 255)
		{
			return false;
		}
	}
	return true;
}
