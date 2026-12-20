#include "Game/MultiRules.h"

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
	A.SelectSlot(0);
	return A;
}

void MultiRules::KeepUnlimitedFull(FArsenal& Arsenal)
{
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const EWeapon W = Arsenal.GetWeaponInSlot(i);
		if (W == NoWeapon || !IsUnlimited(W))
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
