#include "Game/GameInfo.h"
#include "Game/GameSettings.h"
#include "Game/SurvivalRules.h"

namespace GameInfoLocal
{
	void AddToRow(GameInfo::FWaveInfoRow& Row, EEnemyKind Kind, EEnemyVariant Variant, int32 Count)
	{
		if (Count <= 0)
		{
			return;
		}
		if (Kind == EEnemyKind::Spear)
		{
			if (Variant == EEnemyVariant::Brute)
			{
				Row.Brute += Count;
			}
			else if (Variant == EEnemyVariant::Runner)
			{
				Row.Runner += Count;
			}
			else
			{
				Row.Spear += Count;
			}
		}
		else
		{
			switch (Kind)
			{
			case EEnemyKind::Archer: Row.Archer += Count; break;
			case EEnemyKind::Flyer:  Row.Flyer += Count;  break;
			case EEnemyKind::Giant:  Row.Giant += Count;  break;
			case EEnemyKind::Snake:  Row.Snake += Count;  break;
			case EEnemyKind::Tree:   Row.Tree += Count;   break;
			default: break;
			}
		}
		Row.Total += Count;
	}
}

GameInfo::FLevelWaveTable GameInfo::WaveTableForLevel(int32 Level, float Scale)
{
	const int32 L = FMath::Max(1, Level);
	const FLevelPlan Plan = LevelPlans::Scaled(LevelPlans::Make(L), Scale);
	FLevelWaveTable Table;
	Table.Level = L;
	Table.Rows.Reserve(Plan.Waves.Num());

	for (int32 i = 0; i < Plan.Waves.Num(); ++i)
	{
		const FWave& W = Plan.Waves[i];
		FWaveInfoRow Row;
		Row.WaveNumber = i + 1;
		Row.bBig = W.bBig;
		for (const FSpawnUnit& U : W.Units)
		{
			GameInfoLocal::AddToRow(Row, U.Kind, U.Variant, U.Count);
			if (U.HasPassenger())
			{
				GameInfoLocal::AddToRow(Row, U.Passenger, EEnemyVariant::Normal, 1);
			}
		}
		Table.Totals.Spear += Row.Spear;
		Table.Totals.Archer += Row.Archer;
		Table.Totals.Flyer += Row.Flyer;
		Table.Totals.Giant += Row.Giant;
		Table.Totals.Snake += Row.Snake;
		Table.Totals.Brute += Row.Brute;
		Table.Totals.Runner += Row.Runner;
		Table.Totals.Tree += Row.Tree;
		Table.Totals.Total += Row.Total;
		Table.Rows.Add(Row);
	}

	Table.Totals.Archer += Plan.HutArchers;
	Table.Totals.Tree += Plan.NightWalkingTrees;
	Table.Totals.Total += Plan.HutArchers + Plan.NightExtras();
	if (L == 1)
	{
		Table.Note = TEXT("4 spear creatures already on the map (all must die first), then waves of 6, 10 and 10. Forest & lake snakes spawn separately.");
	}
	else if (L == LevelPlans::FighterLevel)
	{
		Table.Note = TEXT("Hard waves (20/wave). Ally fighter waits across the lake (this mission only).");
	}
	else if (L == LevelPlans::NoAllyLevel)
	{
		Table.Note = TEXT("Hard waves (20/wave). No allies in this mission (unless soldier bought in shop).");
	}
	else if (L == LevelPlans::GunnerLevel)
	{
		Table.Note = TEXT("Hard waves (20/wave) + 1 giant. Machine gunner covers your back the whole mission.");
	}
	else if (L == LevelPlans::GunnerCopyLevel)
	{
		Table.Note = TEXT("Night: mission 7's enemies + 20 spiders, 20 walking trees, 20 twisted trees (in the total). Machine gunner helps.");
	}
	else if (L == 8)
	{
		Table.Note = TEXT("Giants mission (flyers & giants). Forest & lake snakes spawn separately.");
	}
	else if (L >= NumDistinctLevels)
	{
		Table.Note = TEXT("Missions 9-11 (all enemy types); machine gunner in mission 9. Mission 12: 10 spears, then 2 giants + 8 spears, over and over until the main enemy is dead.");
	}
	else
	{
		Table.Note = TEXT("Every 3rd wave is a BIG wave. Forest & lake snakes spawn separately.");
	}
	if (Plan.HutArchers > 0)
	{
		Table.Note += FString::Printf(TEXT(" Total includes %d hut archers."), Plan.HutArchers);
	}
	return Table;
}

GameInfo::FSurvivalWaveRow GameInfo::SurvivalWave(int32 Wave, float Scale)
{
	const int32 W = FMath::Max(1, Wave);
	FSurvivalWaveRow Row;
	Row.Wave = W;
	Row.Enemies = FGameSettings::ScaledCount(SurvivalRules::GroupSize, Scale);
	Row.Health = SpawnRules::SpearCreatureHealth * SurvivalRules::HealthScale(W) * LevelPlans::EnemyHealthFactor;
	Row.StabDamage = SurvivalRules::Damage(SurvivalRules::BaseStabDamage, W);
	Row.BashDamage = SurvivalRules::Damage(SurvivalRules::BaseBashDamage, W);
	Row.bShopAfter = SurvivalRules::ShopAfter(W);
	return Row;
}

TArray<GameInfo::FSurvivalWaveRow> GameInfo::SurvivalTable(int32 StartWave, int32 Count, float Scale)
{
	TArray<FSurvivalWaveRow> Out;
	const int32 First = FMath::Max(1, StartWave);
	const int32 N = FMath::Max(0, Count);
	Out.Reserve(N);
	for (int32 i = 0; i < N; ++i)
	{
		Out.Add(SurvivalWave(First + i, Scale));
	}
	return Out;
}

float GameInfo::ShotDamageAtLevel(EWeapon Weapon, int32 DamageLevel)
{
	if (Weapon == NoWeapon)
	{
		return 0.f;
	}
	const FWeaponSpec& S = FWeaponSpec::Get(Weapon);
	if (S.bBuildsWall)
	{
		return 0.f;
	}
	FWeaponUpgrades Up;
	Up.Level[int32(EUpgrade::Damage)] = FMath::Max(0, DamageLevel);
	const float Factor = Up.Factor(EUpgrade::Damage);
	if (S.IsProjectile())
	{
		// Rockets and thrown explosives deal their blast damage on detonation.
		return S.BlastDamage * Factor;
	}
	// Hitscan/cone/melee: direct damage x pellets, plus blast damage for the Blaster (direct + explosion).
	return (S.Damage * S.Pellets + S.BlastDamage) * Factor;
}

float GameInfo::BaseCycleSeconds(EWeapon Weapon)
{
	if (Weapon == NoWeapon)
	{
		return 0.f;
	}
	const FWeaponSpec& S = FWeaponSpec::Get(Weapon);
	if (S.IsMelee())
	{
		return FMath::Max(S.FireInterval, 0.01f);
	}
	// Matches FRifleState::TryFire: shots 1..(Mag-1) wait FireInterval; the last shot starts both Cooldown and ReloadTime.
	const int32 Mag = FMath::Max(1, S.MagazineSize);
	return float(Mag - 1) * S.FireInterval + FMath::Max(S.FireInterval, S.ReloadTime);
}

float GameInfo::SustainedDps(EWeapon Weapon, int32 DamageLevel)
{
	const float Shot = ShotDamageAtLevel(Weapon, DamageLevel);
	if (Shot <= 0.f)
	{
		return 0.f;
	}
	const FWeaponSpec& S = FWeaponSpec::Get(Weapon);
	const float Cycle = BaseCycleSeconds(Weapon);
	if (Cycle <= 0.f)
	{
		return 0.f;
	}
	const int32 ShotsPerCycle = S.IsMelee() ? 1 : FMath::Max(1, S.MagazineSize);
	return (Shot * float(ShotsPerCycle)) / Cycle;
}

const TArray<EWeapon>& GameInfo::DpsWeapons()
{
	static const TArray<EWeapon> List = {
		EWeapon::Pistol,
		EWeapon::MachineGun,
		EWeapon::Shotgun,
		EWeapon::Rifle,
		EWeapon::Sniper,
		EWeapon::Shock,
		EWeapon::Blaster,
		EWeapon::Laser,
		EWeapon::Knife,
		EWeapon::Rocket,
		EWeapon::C4,
		EWeapon::Grenade,
		EWeapon::LongGrenade,
		EWeapon::Dynamite,
	};
	return List;
}
