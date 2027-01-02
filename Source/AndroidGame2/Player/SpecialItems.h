#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

/**
 * The special items of the Lake days (plain C++, unit tested): 10 weapons, the jump boots, the dash, the chicken thighs, rage,
 * the red barrels, instinct and the landmines. When a Lake game starts the player either takes NONE of them and finds them lying near the spawn on the
 * last day, or picks ONE and has it on the first 7 days or on the last 7. Two are different, they have days of their own and never
 * lie on the ground: instinct is for all 14 days and costs all weapon upgrades, the landmines are for days 1-11.
 */
namespace SpecialRules
{
	/** In the order of the choice screen (and of the spots on the ground). */
	constexpr EWeapon Items[] = { EWeapon::EndlessBlaster, EWeapon::EndlessWallGun, EWeapon::EndlessSniper, EWeapon::EndlessRifle,
		EWeapon::Confusion, EWeapon::WireGun, EWeapon::DeathKnife, EWeapon::SwapGun, EWeapon::DarkLaser, EWeapon::Headhunter,
		EWeapon::JumpBoots, EWeapon::Dash, EWeapon::Thighs, EWeapon::Rage, EWeapon::Barrels, EWeapon::Instinct, EWeapon::Landmines };
	constexpr int32 NumItems = UE_ARRAY_COUNT(Items);
	static_assert(NumItems == int32(EWeapon::Count) - NumNormalWeapons);
	/** The items that are had from day 1 to a day of their own (0 = the others): never for one half, and never found on the ground. */
	constexpr int32 LastOwnDay(EWeapon Item) { return Item == EWeapon::Instinct ? 14 : Item == EWeapon::Landmines ? 11 : 0; }
	constexpr bool HasOwnDays(EWeapon Item) { return LastOwnDay(Item) > 0; }
	/** How many lie on the ground on the last day if none was chosen (the first ones of Items). */
	constexpr int32 NumGroundItems = NumItems - 2;
	static_assert(HasOwnDays(Items[NumItems - 1]) && HasOwnDays(Items[NumItems - 2]) && !HasOwnDays(Items[NumItems - 3]));
	/** The Lake has 14 days: the first half is days 1-7. */
	constexpr int32 HalfDays = 7;
	constexpr int32 LastDay = 14;

	/** The death knife: more than the biggest boss has. */
	constexpr float InstantKillDamage = 1.0e7f;
	/** Headhunter pistol: gained for good by each kill by headshot. */
	constexpr int32 HeadhunterGain = 1;
	/** Dark laser: how far the player sees while holding it. */
	constexpr float DarkVisionCm = 1000.f;

	/** What was chosen at the start of the game (kept in the save). */
	enum class EPlan : uint8
	{
		NotChosen, // an old save from before there was a choice: like None
		None,      // nothing until the last day, then everything
		FirstHalf, // the item on days 1-7
		LastHalf,  // the item on days 8-14
		OwnDays    // the item from day 1 to its LastOwnDay (HasOwnDays)
	};

	struct ANDROIDGAME2_API FChoice
	{
		EPlan Plan = EPlan::NotChosen;
		EWeapon Item = NoWeapon;
		/** The barrels and the landmines come in two ways (HasWays), chosen with the item: 0 or 1. */
		uint8 Way = 0;

		bool TookOne() const { return Plan >= EPlan::FirstHalf && IsSpecialItem(Item); }
		/** The chosen item is the player's on this day. */
		bool HasItemOn(int32 Day) const;
		/** Every special item (but those with days of their own) lies near the spawn on this day. */
		bool AllOnGroundOn(int32 Day) const { return !TookOne() && Day >= LastDay; }
		/** This special item may be in the player's hands on this day (anything else is taken away). */
		bool Allows(EWeapon Weapon, int32 Day) const;
		/** Fewer barrels, but those left standing stay for all missions. */
		bool BarrelsStay() const { return TookOne() && Item == EWeapon::Barrels && Way == 1; }
		/** Fewer landmines, which nobody can see, and those that didn't go off stay. */
		bool MinesHidden() const { return TookOne() && Item == EWeapon::Landmines && Way == 1; }
		/** The player marks places for landmines before this mission: they lie there in the next one. */
		bool PlantsOn(int32 Day) const { return Item == EWeapon::Landmines && HasItemOn(Day) && Day < LastOwnDay(Item); }
	};
	constexpr bool HasWays(EWeapon Item) { return Item == EWeapon::Barrels || Item == EWeapon::Landmines; }
	/** What the two buttons say. */
	ANDROIDGAME2_API const TCHAR* WayName(EWeapon Item, int32 Way);

	/** The Index-th special item (0..NumItems - 1). */
	inline EWeapon Item(int32 Index) { return Items[FMath::Clamp(Index, 0, NumItems - 1)]; }
	/** Its name in one word, under its sign on the choice screen (NONE for no item). */
	ANDROIDGAME2_API const TCHAR* ShortName(EWeapon Item);
	/** What it does, for the choice screen: one or two short lines. */
	ANDROIDGAME2_API const TCHAR* Describe(EWeapon Item, int32 Way = 0);

	/** The start of Day: takes away the special items that are over (the knife comes back if no weapon is left) and hands
	 *  over the chosen one if it is due and there is room. Returns the items to lay on the ground near the spawn. */
	ANDROIDGAME2_API TArray<EWeapon> BeginDay(FArsenal& Arsenal, const FChoice& Choice, int32 Day);

	/** Where the Index-th item lies, in metres from the spawn: X ahead, Y to the right. */
	ANDROIDGAME2_API FVector2D GroundSpot(int32 Index);
}

/** The wire gun's pull. */
namespace WireRules
{
	constexpr float RangeCm = 3000.f;
	constexpr float SpeedCmS = 2400.f;
	/** Hangs this far from the hook once there. */
	constexpr float HangCm = 130.f;
	/** Branches and leaves nearer than this are shot past: hanging in a tree, the next shot must not catch on the twigs
	 *  right in front of the eyes. */
	constexpr float LeavesFromCm = 400.f;
	/** Shop upgrade (in the Damage slot, like the wall gun's WALL LENGTH). */
	inline float RangeWith(const FWeaponUpgrades& Upgrades) { return RangeCm * Upgrades.Factor(EUpgrade::Damage); }
	/** Velocity towards the hook: straight at it, slowing to a stop HangCm short of it. */
	ANDROIDGAME2_API FVector PullVelocity(const FVector& From, const FVector& Hook, float DeltaSeconds);
}

/** The jump boots. */
namespace JumpRules
{
	constexpr float HeightFactor = 3.f;
	constexpr int32 Jumps = 2;
	/** Height goes with the speed squared. */
	inline float SpeedFactor() { return FMath::Sqrt(HeightFactor); }
}

/** Instinct: health comes back all the time and the map always shows every enemy; the price: no weapon upgrades at all. */
namespace InstinctRules
{
	constexpr float HealthPerSecond = 6.f;
	/** Below the intense music's limit (MusicRules::IsLowHealth) only as fast as everybody's (FLowHealthRegen). */
	constexpr float LowHealthPerSecond = 1.f;
	inline float PerSecond(bool bLowHealth) { return bLowHealth ? LowHealthPerSecond : HealthPerSecond; }
}

/** Rage: the longer an enemy is close, the more damage the player does, to every enemy. */
namespace RageRules
{
	constexpr float RangeCm = 1000.f;
	/** Of the normal damage, per second with an enemy in range / with none. */
	constexpr float GainPerSecond = 0.05f;
	constexpr float LossPerSecond = 0.20f;

	/** How far an upright capsule (an enemy: big ones reach further) is from a point. */
	inline float Distance(const FVector& From, const FVector& Centre, float Radius, float HalfHeight)
	{
		const FVector Nearest(Centre.X, Centre.Y, FMath::Clamp(From.Z, Centre.Z - HalfHeight, Centre.Z + HalfHeight));
		return FMath::Max(0.f, float(FVector::Dist(From, Nearest)) - Radius);
	}

	struct FRage
	{
		/** 0.35 = 35% more damage than normal; no upper limit, never below 0. */
		float Bonus = 0.f;

		float Factor() const { return 1.f + Bonus; }
		int32 Percent() const { return FMath::FloorToInt(Bonus * 100.f + 0.01f); }
		void Tick(float DeltaSeconds, bool bEnemyInRange)
		{
			Bonus = FMath::Max(0.f, Bonus + DeltaSeconds * (bEnemyInRange ? GainPerSecond : -LossPerSecond));
		}
	};
}

/** The landmines: before each mission the player walks about and marks where they lie in the NEXT one (ALandmine, ALakeGameMode::BeginPlanting).
 *  Two ways (user's wish): visible ones, new places for all of them each mission, or fewer invisible ones that stay until they go off. */
namespace MineRules
{
	constexpr int32 PerMission = 5;
	constexpr int32 HiddenPerMission = 4;
	constexpr int32 PerMissionOf(bool bHidden) { return bHidden ? HiddenPerMission : PerMission; }
	/** An invisible one clicks when stepped on, and goes off with the next step: this far from where it clicked (or a jump), but never
	 *  before the click could be heard. */
	constexpr float NextStepCm = 60.f;
	constexpr float ClickSeconds = 0.25f;
	/** The player marks places this close, and takes a mark away by marking this close to it again (metres). */
	constexpr float MarkReachCm = 700.f;
	constexpr float UnmarkMetres = 1.f;
	/** A place's height when it isn't known (saves from before it was kept): on the ground. */
	constexpr float OnGround = -1000.f;
	/** Everybody whose body is this close dies: enemies, allies, the player (solid things are cover). */
	constexpr float KillCm = 800.f;
	/** Stepped on: feet this close to its middle (past the body's own radius), and no higher or lower than this. */
	constexpr float StepCm = 40.f;
	constexpr float StepHeightCm = 60.f;
	/** Its light stands this high (over the grass, whose tall stalks reach about as far); a shot that passes this close to mine or light sets it off. */
	constexpr float LightCm = 95.f;
	constexpr float ShotCm = 35.f;
	/** Another blast (a rocket, a bomb, a mine next to it) sets it off within this share of its radius, this much later. */
	constexpr float BlastShare = 0.5f;
	constexpr float ChainSeconds = 0.15f;
	/** Not right where the player starts, and not in the lake (metres). */
	constexpr float FromStartMetres = 4.f;
	constexpr float FromWaterMetres = 1.f;
	/** A place that is taken by a stone, a tree or water: the mine goes to a free one this close to it, if there is one (metres). */
	constexpr float NudgeMetres = 4.f;

	/** Somebody with these feet and this body radius stands on the mine. */
	inline bool IsSteppedOn(const FVector& Mine, const FVector& Feet, float Radius)
	{
		return FMath::Abs(Feet.Z - Mine.Z) <= StepHeightCm && FVector::DistSquared2D(Mine, Feet) <= FMath::Square(Radius + StepCm);
	}
	/** A shot (or whatever flies, this thick) on its way From -> To hits the mine. */
	inline bool IsShot(const FVector& Mine, const FVector& From, const FVector& To, float ExtraCm = 0.f, float TallCm = LightCm)
	{
		FVector OnShot, OnMine;
		FMath::SegmentDistToSegmentSafe(From, To, Mine, Mine + FVector(0, 0, TallCm), OnShot, OnMine);
		return FVector::DistSquared(OnShot, OnMine) <= FMath::Square(ShotCm + ExtraCm);
	}
	/** The light grows with the distance, or it couldn't be seen (and shot at) from far away. */
	inline float LightScale(float DistanceCm) { return FMath::Clamp(DistanceCm / 1200.f, 1.f, 7.f); }

	/** What marking a place did. */
	enum class ETap : uint8 { Placed, Removed, AllPlaced, NoRoom };
}

/** The dash: a burst straight ahead (where the player looks, level), on the ground or in the air. */
namespace DashRules
{
	constexpr float DistanceCm = 900.f;
	constexpr float Seconds = 0.22f;
	/** From the start of one dash to the next. */
	constexpr float CooldownSeconds = 3.f;
	constexpr float SpeedCmS = DistanceCm / Seconds;

	struct FDash
	{
		float Left = 0.f;     // seconds of the burst still to go
		float Cooldown = 0.f; // seconds until the next one

		bool IsDashing() const { return Left > 0.f; }
		bool CanStart() const { return Cooldown <= 0.f; }
		bool TryStart()
		{
			if (!CanStart())
			{
				return false;
			}
			Left = Seconds;
			Cooldown = CooldownSeconds;
			return true;
		}
		void Tick(float DeltaSeconds)
		{
			Left = FMath::Max(0.f, Left - DeltaSeconds);
			Cooldown = FMath::Max(0.f, Cooldown - DeltaSeconds);
		}
	};
}

/** The chicken thighs: FIRE is held to eat, bite by bite. */
namespace ThighRules
{
	constexpr int32 PerDay = 5;
	constexpr float HealthEach = 50.f;
	constexpr float SecondsEach = 4.f;
	constexpr int32 BitesEach = 5;

	/** One thigh being eaten; what is left of it stays when the player stops. */
	struct ANDROIDGAME2_API FEating
	{
		/** 0 = whole, 1 = only the bone. */
		float Eaten = 0.f;

		struct FOutput
		{
			float Heal = 0.f;
			bool bBite = false;    // a crunch now
			bool bFinished = false; // the bone: one thigh fewer
		};
		/** Eats for DeltaSeconds (only called while there is a thigh and health is missing). */
		FOutput Eat(float DeltaSeconds);
	};
}

/** The red barrels: put down one by one, and blown up by whatever hits them (ABarrel). */
namespace BarrelRules
{
	/** All of them back at the start of every mission; those still standing from the last one are taken away. */
	constexpr int32 PerDay = 2;
	/** The other way (user's wish): fewer, but they stand until something blows them up, in every mission that follows. */
	constexpr int32 PerDayStaying = 1;
	constexpr int32 PerDayOf(bool bStay) { return bStay ? PerDayStaying : PerDay; }
	/** Those that stay can't be put this close to where the player starts each mission (cm). */
	constexpr float FromStartCm = 200.f;
	/** The biggest bang there is (user's wish): 10000 to whoever is right beside it, less and less further away. */
	constexpr float BlastRadiusCm = 1500.f;
	constexpr float BlastDamage = 10000.f;
	/** "Right beside it": up to here all of it; at the edge of the blast this share is left. */
	constexpr float FullDamageCm = 150.f;
	constexpr float EdgeShare = 0.08f;
	/** Damage at Distance from the barrel (to the nearest part of the body): 2 m 9300, 5 m 5800, 10 m 2100, 15 m 800. */
	inline float DamageAt(float Damage, float Radius, float Distance)
	{
		const float T = FMath::Clamp((Distance - FullDamageCm) / FMath::Max(Radius - FullDamageCm, 1.f), 0.f, 1.f);
		return Distance > Radius ? 0.f : Damage * FMath::Lerp(EdgeShare, 1.f, FMath::Square(1.f - T));
	}
	/** Another barrel within this share of a blast's radius, but no more than ChainMaxCm away, goes off too... */
	constexpr float ChainShare = 0.5f;
	constexpr float ChainMaxCm = 500.f;
	/** ...this much later, the next one again so much later. */
	constexpr float ChainSeconds = 0.12f;
	/** A 200 l drum (SM_Barrel: 60 x 90 cm), half as big again (user's wish). */
	constexpr float Size = 1.5f;
	constexpr float MeshHeightCm = 90.f;
	constexpr float RadiusCm = 30.f * Size;
	constexpr float HeightCm = MeshHeightCm * Size;
	inline const TCHAR* const MeshPath = TEXT("/Game/Barrel/SM_Barrel.SM_Barrel");
	/** How far from the player's middle one can be put down. */
	constexpr float NearCm = 120.f;
	constexpr float FarCm = 350.f;
	/** On a floor this much higher / lower than the player's feet, this flat, and with no more than this much water on it. */
	constexpr float StepUpCm = 150.f;
	constexpr float StepDownCm = 250.f;
	constexpr float MinFloorNormalZ = 0.7f;
	constexpr float MaxWaterCm = 25.f;
	/** Set down from this high. */
	constexpr float DropCm = 25.f;
}

/** An enemy hit by the confusion gun. */
namespace ConfusionRules
{
	/** Its blows against the other enemies: they have far more health than the player. */
	constexpr float DamageFactor = 4.f;
	/** Prefers enemies on its own level to ones high in the air: a metre up counts as this many along the ground. */
	constexpr float HeightWeight = 3.f;
	inline float Score(const FVector& From, const FVector& Enemy)
	{
		return FVector::Dist2D(From, Enemy) + HeightWeight * FMath::Abs(From.Z - Enemy.Z);
	}
}

/** The swap gun. */
namespace SwapRules
{
	/** Both stand with their feet where the other's were (they are of different sizes). */
	inline void NewCentres(const FVector& A, float HalfA, const FVector& B, float HalfB, FVector& OutA, FVector& OutB)
	{
		OutA = FVector(B.X, B.Y, B.Z - HalfB + HalfA);
		OutB = FVector(A.X, A.Y, A.Z - HalfA + HalfB);
	}

	/** The player's view afterwards: the way the enemy faced (who faced each other still do). An enemy has no up and down of
	 *  its own: if it is then in front of the player (within 60 deg), the view is on it, up or down; else level. */
	inline FRotator NewView(float EnemyYaw, const FVector& Eye, const FVector& EnemyAim)
	{
		const FRotator To = (EnemyAim - Eye).Rotation();
		const bool bInFront = FMath::Abs(FRotator::NormalizeAxis(To.Yaw - EnemyYaw)) <= 60.f;
		return FRotator(bInFront ? FMath::Clamp(FRotator::NormalizeAxis(To.Pitch), -85.f, 85.f) : 0.f, EnemyYaw, 0.f);
	}
}
