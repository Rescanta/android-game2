#include "Game/GrandSurvivalRules.h"

namespace GrandSurvival
{
	using GrandCastleLayout::ERoomKind;

	const FFloor& Floor(int32 Index)
	{
		static const FFloor Floors[MaxFloors] = {
			//  name         points  danger: at once, a minute  first visit   at home there
			{ TEXT("FLOOR 1"), 1,  0.f, 1.f,       0, { EFoe::Spear, EFoe::Spider, EFoe::Count } },
			{ TEXT("FLOOR 2"), 2,  3.f, 1.25f,   250, { EFoe::Archer, EFoe::Bomber, EFoe::Count } },
			{ TEXT("FLOOR 3"), 3, 6.5f, 1.5f,    500, { EFoe::Flyer, EFoe::Runner, EFoe::Fire } },
			{ TEXT("FLOOR 4"), 4, 10.f, 1.75f,  1000, { EFoe::Brute, EFoe::Giant, EFoe::Bomber } },
			{ TEXT("FLOOR 5"), 5, 12.5f, 2.f,    1500, { EFoe::Runner, EFoe::Fire, EFoe::Giant } },
			{ TEXT("THE ROOF"), 6, 15.5f, 2.25f,  2500, { EFoe::Flyer, EFoe::Fire, EFoe::Archer } },
		};
		return Floors[FMath::Clamp(Index, 0, MaxFloors - 1)];
	}

	float Danger(float Seconds, int32 FloorIndex)
	{
		const FFloor& F = Floor(FloorIndex);
		const float T = FMath::Max(0.f, Seconds);
		return F.StartDanger + F.DangerPerMinute * (T <= SlowsAfterSeconds ? T : SlowsAfterSeconds + SlowerFactor * (T - SlowsAfterSeconds)) / 60.f;
	}

	const FFoe& Foe(EFoe Kind)
	{
		static const TArray<FFoe> Foes = {
			//  name, said when the first comes,                                                 from, weight, group, cost, health, points, most, +1 every
			{ TEXT("SPEAR ENEMIES"), TEXT("THEY ARE COMING!"),                                   0.f,  10.f, 2, 150.f,  100.f,  100, 20, 100.f,
				{ ERoomKind::Gatehouse, ERoomKind::GreatHall, ERoomKind::Colonnade } },
			{ TEXT("SPIDERS"), TEXT("SPIDERS!  -  fast, but weak"),                              1.f,   6.f, 3,  90.f,   50.f,   60, 6, 5.f,
				{ ERoomKind::GrandKitchen, ERoomKind::BanquetHall, ERoomKind::Cloister } },
			{ TEXT("ARCHERS"), TEXT("ARCHERS!  -  don't stand still"),                           2.5f,  6.f, 2, 190.f,  100.f,  130, 2, 4.f,
				{ ERoomKind::RoyalLibrary, ERoomKind::Bastion, ERoomKind::Colonnade } },
			{ TEXT("BOMBERS"), TEXT("BOMBERS!  -  shoot the powder keg while it is far away"),   4.f,   5.f, 1, 190.f,   80.f,  120, 1, 4.f,
				{ ERoomKind::ForgeVault, ERoomKind::Armory, ERoomKind::GrandKitchen } },
			{ TEXT("FLYERS"), TEXT("FLYERS!  -  look up"),                                       5.f,   6.f, 2, 230.f,  130.f,  150, 3, 4.f,
				{ ERoomKind::Rotunda, ERoomKind::Chapel, ERoomKind::GreatHall } },
			{ TEXT("RUNNERS"), TEXT("RUNNERS!  -  faster than you"),                             6.f,   5.f, 1, 230.f,   75.f,  150, 1, 4.f,
				{ ERoomKind::Colonnade, ERoomKind::Cloister, ERoomKind::Gatehouse } },
			{ TEXT("BRUTES"), TEXT("A BRUTE!  -  strong, hits hard"),                            7.5f,  4.f, 1, 800.f,  600.f,  300, 1, 5.f,
				{ ERoomKind::BanquetHall, ERoomKind::GreatHall, ERoomKind::Bastion } },
			{ TEXT("GIANTS"), TEXT("A GIANT!  -  keep away from his club"),                     10.5f,  3.f, 1, 1400.f, 1000.f, 600, 1, 9.f,
				{ ERoomKind::ImperialHall, ERoomKind::ThroneHall, ERoomKind::GreatHall } },
			{ TEXT("FIRE BREATHERS"), TEXT("A FIRE BREATHER!  -  get out of its flames"),       12.5f,  3.f, 1, 1000.f, 500.f,  600, 1, 8.f,
				{ ERoomKind::ForgeVault, ERoomKind::Chapel, ERoomKind::Rotunda } },
			{ TEXT("THE RED BRUTE WITH THE AXE"), TEXT("THE RED BRUTE WITH THE AXE IS COMING!"), 16.f,  0.f, 1, 0.f,    3500.f, 3000, 1, 100.f,
				{ ERoomKind::ThroneHall, ERoomKind::ImperialHall, ERoomKind::GreatHall } },
			{ TEXT("GOLDEN THIEF"), TEXT("A GOLDEN THIEF!  -  catch him before he is gone"),      0.f,  0.f, 1, 0.f,     160.f, 1000, 1, 100.f,
				{ ERoomKind::TreasuryVault, ERoomKind::ThroneHall, ERoomKind::RoyalLibrary } },
		};
		return Foes[FMath::Clamp(int32(Kind), 0, NumFoes - 1)];
	}

	int32 MostAlive(EFoe Kind, float Danger)
	{
		const FFoe& F = Foe(Kind);
		return F.MostAtFirst + FMath::Max(0, FMath::FloorToInt((Danger - F.FromDanger) / F.MoreEvery));
	}

	int32 KillPoints(EFoe Kind, bool bHeadshot, int32 ChainKills, int32 PlayerFloor, int32 FoeFloor)
	{
		const float P = Foe(Kind).Points * (bHeadshot ? HeadshotFactor : 1.f) * ChainFactor(ChainKills);
		return FMath::RoundToInt(P / 5.f) * 5 * Floor(FMath::Min(PlayerFloor, FoeFloor)).Multiplier;
	}

	// ----- What lies there -----

	TArray<EWeapon> Guns(int32 FloorIndex)
	{
		switch (FloorIndex)
		{
		case 0: return { EWeapon::Shotgun, EWeapon::Rifle };
		case 1: return { EWeapon::Sniper, EWeapon::MachineGun, EWeapon::Shock };
		case 2: return { EWeapon::Blaster, EWeapon::Laser, EWeapon::MachineGun };
		case 3: return { EWeapon::Rocket, EWeapon::Laser, EWeapon::MachineGun };
		default: return { EWeapon::Rocket, EWeapon::Laser, EWeapon::Blaster };
		}
	}

	TArray<FSupply> Supplies()
	{
		// The same halls on every storey (GX south -> north, GY west -> east), so that a player who has learnt one storey knows
		// them all. The four corners and two halls near the middle have ammo; food lies where people eat and pray, grenades in the
		// forges, gold in the treasury, fury in the round hall in the middle, where every way crosses.
		struct FPlace { ESupply Kind; int32 GX, GY; FVector2D Off; };
		static const FPlace Places[] = {
			{ ESupply::Ammo, 0, 0, { 4.f, 4.f } }, { ESupply::Ammo, 0, 5, { 4.f, -4.f } }, { ESupply::Ammo, 5, 0, { -4.f, 4.f } }, { ESupply::Ammo, 5, 5, { -4.f, -4.f } },
			{ ESupply::Ammo, 2, 1, { 0.f, 0.f } }, { ESupply::Ammo, 3, 4, { 0.f, 0.f } },
			{ ESupply::Food, 1, 3, { 0.f, 0.f } }, { ESupply::Food, 4, 2, { 0.f, 0.f } }, { ESupply::Food, 1, 0, { 0.f, 0.f } }, { ESupply::Food, 4, 5, { 0.f, 0.f } },
			{ ESupply::Grenades, 3, 0, { 0.f, 0.f } }, { ESupply::Grenades, 3, 5, { 0.f, 0.f } },
			{ ESupply::Gold, 2, 5, { 0.f, 0.f } }, { ESupply::Gold, 2, 0, { 0.f, 0.f } },
			{ ESupply::Fury, 3, 3, { -6.f, -6.f } },
		};
		static const FIntPoint GunHalls[] = { { 1, 1 }, { 4, 4 }, { 4, 1 } };
		// The roof has no halls: the watch-bastions in its corners have the ammo, fury lies in the sanctuary in the middle.
		struct FRoofPlace { ESupply Kind; FVector2D At; };
		static const FRoofPlace RoofPlaces[] = {
			{ ESupply::Ammo, { -60.f, -60.f } }, { ESupply::Ammo, { -60.f, 60.f } }, { ESupply::Ammo, { 60.f, -60.f } }, { ESupply::Ammo, { 60.f, 60.f } },
			{ ESupply::Ammo, { 0.f, -36.f } }, { ESupply::Ammo, { 0.f, 36.f } },
			{ ESupply::Food, { -57.f, 0.f } }, { ESupply::Food, { 57.f, 0.f } }, { ESupply::Food, { 0.f, -57.f } }, { ESupply::Food, { 0.f, 57.f } },
			{ ESupply::Grenades, { 30.f, -30.f } }, { ESupply::Grenades, { -30.f, 30.f } },
			{ ESupply::Gold, { -30.f, -30.f } }, { ESupply::Gold, { 30.f, 30.f } },
			{ ESupply::Fury, { -4.5f, 0.f } },
		};
		static const FVector2D RoofGuns[] = { { -19.f, 0.f }, { 11.f, 16.f }, { 11.f, -16.f } };
		TArray<FSupply> All;
		for (int32 F = 0; F < GrandCastleLayout::NumFloors; ++F)
		{
			auto Add = [&All, F](ESupply Kind, EWeapon Weapon, int32 GX, int32 GY, const FVector2D& Off)
			{
				for (const GrandCastleLayout::FRoomSpec& R : GrandCastleLayout::Rooms())
				{
					if (R.Floor == F && R.GX == GX && R.GY == GY)
					{
						All.Add({ Kind, Weapon, F, R.Id, R.Center() + Off });
						return;
					}
				}
			};
			for (const FPlace& P : Places)
			{
				Add(P.Kind, EWeapon::Pistol, P.GX, P.GY, P.Off);
			}
			const TArray<EWeapon> Here = Guns(F);
			for (int32 i = 0; i < Here.Num() && i < UE_ARRAY_COUNT(GunHalls); ++i)
			{
				Add(ESupply::Weapon, Here[i], GunHalls[i].X, GunHalls[i].Y, FVector2D::ZeroVector);
			}
		}
		constexpr int32 Roof = GrandCastleLayout::RoofFloorIndex;
		for (const FRoofPlace& P : RoofPlaces)
		{
			All.Add({ P.Kind, EWeapon::Pistol, Roof, INDEX_NONE, P.At });
		}
		const TArray<EWeapon> Up = Guns(Roof);
		for (int32 i = 0; i < Up.Num() && i < UE_ARRAY_COUNT(RoofGuns); ++i)
		{
			All.Add({ ESupply::Weapon, Up[i], Roof, INDEX_NONE, RoofGuns[i] });
		}
		return All;
	}

	float ReturnSeconds(ESupply Kind)
	{
		switch (Kind)
		{
		case ESupply::Ammo: return 50.f;
		case ESupply::Food: return 70.f;
		case ESupply::Grenades: return 75.f;
		case ESupply::Gold: return 120.f;
		case ESupply::Fury: return 150.f;
		default: return 120.f; // guns
		}
	}

	const TCHAR* Name(ESupply Kind)
	{
		static const TCHAR* Names[] = { TEXT("AMMO"), TEXT("FOOD"), TEXT("GRENADES"), TEXT("GOLD"), TEXT("FURY"), TEXT("WEAPON") };
		return Names[FMath::Clamp(int32(Kind), 0, int32(ESupply::Count) - 1)];
	}

	int32 BoxBullets(EWeapon Weapon)
	{
		switch (Weapon)
		{
		case EWeapon::Shotgun: return 12;
		case EWeapon::Rifle: return 20;
		case EWeapon::Sniper: return 10;
		case EWeapon::MachineGun: return 45;
		case EWeapon::Shock: return 150;
		case EWeapon::Laser: return 10;
		case EWeapon::Blaster: return 4;
		case EWeapon::Rocket: return 1;
		default: return 0;
		}
	}

	int32 GunBullets(EWeapon Weapon)
	{
		switch (Weapon)
		{
		case EWeapon::Shotgun: return 24;
		case EWeapon::Rifle: return 40;
		case EWeapon::Sniper: return 20;
		case EWeapon::MachineGun: return 120;
		case EWeapon::Shock: return 400;
		case EWeapon::Laser: return 30;
		case EWeapon::Blaster: return 12;
		case EWeapon::Rocket: return 3;
		default: return 0;
		}
	}

	FArsenal StartingArsenal()
	{
		FArsenal A = FArsenal::Empty();
		A.SetSlot(0, EWeapon::Pistol);
		A.SetSlot(1, EWeapon::Knife);
		FRifleState Pistol = A.StateOfSlot(0);
		Pistol.bEndlessReserve = true;
		A.SetSlotState(0, Pistol);
		A.SelectSlot(0);
		return A;
	}

	ESupply Drop(EFoe Kind, float HealthShare, FRandomStream& Rng)
	{
		switch (Kind)
		{
		case EFoe::Brute: return ESupply::Ammo;
		case EFoe::Giant: return ESupply::Food;
		case EFoe::Fire: return ESupply::Grenades;
		case EFoe::Axe: return ESupply::Fury;
		case EFoe::Thief: return ESupply::Ammo;
		case EFoe::Bomber: return ESupply::Count; // (blown up)
		default: break;
		}
		const float Food = HealthShare < 0.35f ? 0.16f : HealthShare < 0.7f ? 0.06f : 0.f;
		const float Roll = Rng.FRand() * (Kind == EFoe::Spider ? 2.f : 1.f);
		return Roll < Food ? ESupply::Food : Roll < Food + 0.09f ? ESupply::Ammo : ESupply::Count;
	}

	// ----- One game -----

	EFoe FRun::PickNext(const int32 (&AliveOf)[NumFoes], int32 Alive, FRandomStream& Rng) const
	{
		const float D = Danger();
		const FFloor& F = Floor(FloorIndex);
		float Weights[NumFoes] = {}, Sum = 0.f;
		for (int32 k = 0; k < NumFoes; ++k)
		{
			const FFoe& Spec = Foe(EFoe(k));
			if (Spec.Weight <= 0.f || D < Spec.FromDanger || AliveOf[k] >= MostAlive(EFoe(k), D))
			{
				continue;
			}
			float W = Spec.Weight;
			if (!bSeen[k])
			{
				W *= 6.f; // something new soon
			}
			if (EFoe(k) == EFoe::Spear)
			{
				W *= FMath::Max(0.25f, 1.f - D * 0.04f); // the plain ones make room for the rest
			}
			for (const EFoe Home : F.Home)
			{
				W *= Home == EFoe(k) ? 2.f : 1.f;
			}
			Weights[k] = W;
			Sum += W;
		}
		float Roll = Rng.FRand() * Sum;
		for (int32 k = 0; k < NumFoes; ++k)
		{
			if (Weights[k] > 0.f && (Roll -= Weights[k]) <= 0.f)
			{
				return EFoe(k);
			}
		}
		return EFoe::Spear;
	}

	FRun::FEvents FRun::Tick(float DeltaSeconds, int32 PlayerFloor, const int32 (&AliveOf)[NumFoes], FRandomStream& Rng)
	{
		FEvents Out;
		const int32 MinuteBefore = int32(Seconds / 60.f);
		Seconds += DeltaSeconds;
		if (const int32 Minute = int32(Seconds / 60.f); Minute > MinuteBefore)
		{
			Out.Minute = Minute;
			Out.MinutePoints = MinutePoints * Minute * Floor(PlayerFloor).Multiplier;
			Score += Out.MinutePoints;
		}
		if (PlayerFloor != FloorIndex)
		{
			FloorIndex = PlayerFloor;
			Next = EFoe::Count;
		}
		if (FloorIndex > HighestFloor)
		{
			HighestFloor = FloorIndex;
			Out.NewFloor = FloorIndex;
			Out.NewFloorPoints = Floor(FloorIndex).FirstVisitPoints;
			Score += Out.NewFloorPoints;
		}
		if (Chain > 0 && (ChainLeft -= DeltaSeconds) <= 0.f)
		{
			Chain = 0;
			ChainLeft = 0.f;
		}

		int32 Alive = 0;
		for (int32 k = 0; k < NumFoes; ++k)
		{
			Alive += EFoe(k) == EFoe::Thief ? 0 : AliveOf[k];
		}
		const float D = Danger();
		if (Seconds < FirstAfterSeconds)
		{
			return Out;
		}
		// Those with a clock of their own.
		if (AliveOf[int32(EFoe::Thief)] == 0 && (ThiefIn -= DeltaSeconds) <= 0.f)
		{
			ThiefIn = Thief::EverySeconds;
			Out.Group = { EFoe::Thief, 1, !bSeen[int32(EFoe::Thief)] };
			bSeen[int32(EFoe::Thief)] = true;
			return Out;
		}
		if (D >= Foe(EFoe::Axe).FromDanger && AliveOf[int32(EFoe::Axe)] == 0 && (AxeIn -= DeltaSeconds) <= 0.f)
		{
			AxeIn = AxeEverySeconds;
			Out.Group = { EFoe::Axe, 1, !bSeen[int32(EFoe::Axe)] };
			bSeen[int32(EFoe::Axe)] = true;
			return Out;
		}

		const int32 Most = MaxAlive(D);
		const float Rate = Inflow(D) * (IsCalm(Seconds) ? CalmFactor : AttackFactor) * (Alive <= 1 ? HungryFactor : 1.f);
		// (No more is saved up than one of the big ones costs, and nothing while as many are there as there may be: whoever
		// clears the hall isn't buried at once.)
		if (Alive < Most)
		{
			Budget = FMath::Min(Budget + Rate * DeltaSeconds, MostBudget(D));
		}
		if (Next == EFoe::Count)
		{
			Next = PickNext(AliveOf, Alive, Rng);
		}
		const FFoe& Spec = Foe(Next);
		const int32 Size = FMath::Min3(Spec.GroupSize + (D > 15.f && Spec.GroupSize > 1 ? 1 : 0), Most - Alive, FMath::Max(1, MostAlive(Next, D) - AliveOf[int32(Next)]));
		const float Price = Spec.Cost * HealthScale(D) * FMath::Max(1, Size);
		if (Size > 0 && Budget >= Price)
		{
			Budget -= Price;
			Out.Group = { Next, Size, !bSeen[int32(Next)] };
			bSeen[int32(Next)] = true;
			Next = EFoe::Count;
		}
		return Out;
	}

	int32 FRun::OnKill(EFoe Kind, bool bHeadshot, int32 FoeFloor)
	{
		++Kills;
		Headshots += bHeadshot;
		Chain = ChainLeft > 0.f ? Chain + 1 : 1;
		BestChain = FMath::Max(BestChain, Chain);
		ChainLeft = ChainSeconds;
		const int32 P = KillPoints(Kind, bHeadshot, Chain, FloorIndex, FoeFloor);
		Score += P;
		return P;
	}

	int32 FRun::OnGold()
	{
		const int32 P = GoldPoints * Floor(FloorIndex).Multiplier;
		Score += P;
		return P;
	}

	void FRun::GiveBack(EFoe Kind)
	{
		if (Kind == EFoe::Axe)
		{
			AxeIn = FMath::Min(AxeIn, 10.f);
		}
		else if (Kind != EFoe::Thief)
		{
			Budget = FMath::Min(Budget + Foe(Kind).Cost * HealthScale(Danger()) * 0.8f, MostBudget(Danger()));
		}
	}

	// ----- The record -----

	FString Clock(int32 Seconds)
	{
		return FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60);
	}

	FString Points(int32 Score)
	{
		FString S = FString::FromInt(FMath::Abs(Score));
		for (int32 i = S.Len() - 3; i > 0; i -= 3)
		{
			S.InsertAt(i, TEXT(" "));
		}
		return Score < 0 ? TEXT("-") + S : S;
	}

	FString RecordLine(const FRecord& Record)
	{
		return Record.Score > 0 ? FString::Printf(TEXT("RECORD: %s points"), *Points(Record.Score)) : FString(TEXT("RECORD: -"));
	}
}
