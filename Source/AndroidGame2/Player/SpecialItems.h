#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

/**
 * The special items of the Lake days (plain C++, unit tested): 10 weapons, the jump boots, the dash, the chicken thighs, rage,
 * the red barrels and instinct. When a Lake game starts the player either takes NONE of them and finds them lying near the spawn on the
 * last day, or picks ONE and has it on the first 7 days or on the last 7. Instinct is different: it is for all 14 days,
 * costs all weapon upgrades, and so never lies on the ground.
 */
namespace SpecialRules
{
	/** In the order of the choice screen (and of the spots on the ground). */
	constexpr EWeapon Items[] = { EWeapon::EndlessBlaster, EWeapon::EndlessWallGun, EWeapon::EndlessSniper, EWeapon::EndlessRifle,
		EWeapon::Confusion, EWeapon::WireGun, EWeapon::DeathKnife, EWeapon::SwapGun, EWeapon::DarkLaser, EWeapon::Headhunter,
		EWeapon::JumpBoots, EWeapon::Dash, EWeapon::Thighs, EWeapon::Rage, EWeapon::Barrels, EWeapon::Instinct };
	constexpr int32 NumItems = UE_ARRAY_COUNT(Items);
	static_assert(NumItems == int32(EWeapon::Count) - NumNormalWeapons);
	/** Chosen for the whole game, never for half of it, and never found on the ground. */
	constexpr bool IsForWholeGame(EWeapon Item) { return Item == EWeapon::Instinct; }
	/** How many lie on the ground on the last day if none was chosen (the first ones of Items). */
	constexpr int32 NumGroundItems = NumItems - 1;
	static_assert(IsForWholeGame(Items[NumItems - 1]));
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
		WholeGame  // the item on all days (IsForWholeGame)
	};

	struct ANDROIDGAME2_API FChoice
	{
		EPlan Plan = EPlan::NotChosen;
		EWeapon Item = NoWeapon;

		bool TookOne() const { return Plan >= EPlan::FirstHalf && IsSpecialItem(Item); }
		/** The chosen item is the player's on this day. */
		bool HasItemOn(int32 Day) const;
		/** Every special item (but the one for the whole game) lies near the spawn on this day. */
		bool AllOnGroundOn(int32 Day) const { return !TookOne() && Day >= LastDay; }
		/** This special item may be in the player's hands on this day (anything else is taken away). */
		bool Allows(EWeapon Weapon, int32 Day) const;
	};

	/** The Index-th special item (0..NumItems - 1). */
	inline EWeapon Item(int32 Index) { return Items[FMath::Clamp(Index, 0, NumItems - 1)]; }
	/** Its name in one word, under its sign on the choice screen (NONE for no item). */
	ANDROIDGAME2_API const TCHAR* ShortName(EWeapon Item);
	/** What it does, for the choice screen: one or two short lines. */
	ANDROIDGAME2_API const TCHAR* Describe(EWeapon Item);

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
	constexpr int32 PerDay = 6;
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
	/** A 200 l drum (SM_Barrel). */
	constexpr float RadiusCm = 30.f;
	constexpr float HeightCm = 90.f;
	inline const TCHAR* const MeshPath = TEXT("/Game/Barrel/SM_Barrel.SM_Barrel");
	/** How far from the player's middle one can be put down. */
	constexpr float NearCm = 100.f;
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
}
