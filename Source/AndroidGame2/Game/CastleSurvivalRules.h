#pragma once

#include "CoreMinimal.h"
#include "World/LakeTerrain.h"
#include "Enemy/EnemyBrains.h"
#include "Player/Weapons.h"
#include "World/CastleLayout.h"

/**
 * Pure-C++ gameplay rules for CASTLE DEFENCE (the code keeps the old CastleSurvival name;
 * no engine objects, unit tested):
 *  - Only flying creatures approach over the North 3D mountains, spread randomly from left to right.
 *  - 9 DAYS of 6 waves (54 waves): every day starts with the same 45 s calm before its first wave; the last wave of a
 *    day must be cleared before the day ends. Wave sizes (counted over the whole game): 3, 5, 6, 7, 8, and then 8.
 *  - Inside a day: the next wave comes at once on clear, or after 40 s if <= 3 enemies remain.
 *  - Once waves are 8 (wave 5 base, scaling from wave 6 onward): +10% HP and +1% damage (min +1) each wave.
 *  - Two flyer sizes mixed randomly: small-winged (weaker/less durable) and big-winged (2x wings, ~20% more damage,
 *    stronger/more durable, improved multi-bone wingbeat animation).
 *  - SWIFT wave: each day one random wave of its first 4 has only weak fast flyers (half the small-winged health and
 *    damage, 1.5x speed).
 *  - Day 4: a giant comes to the Great Hall's back gate when its 4th wave starts, beats on the gate and roars; in its
 *    6th wave, once the first flyer of that wave is down, he breaks the gate with a louder roar and attacks.
 *    The gate stays broken for the rest of the 9 days (loaded saves too), and every later day more giants come in
 *    through it when that day's 4th wave starts: 1 on day 5, 2 on days 6-8, 3 on day 9 (GiantCountOnDay).
 *  - Day 9: the boss brute with the axe comes in through the broken gate in the 6th wave, once its first flyer is down.
 *  - All 14 weapons laid out on the courtyard floor (each pickup grants full level-0 ammo). The SHOP opens after
 *    day 3 and after day 5. Clearing day 9 = VICTORY.
 *  - Records: BestCastleKills (player kills only), BestCastleWave (= the day reached; "beaten" once all days are).
 */
namespace CastleSurvivalRules
{
	/** Seconds of calm before the first wave of every day (pick up weapons, take position). */
	constexpr float FirstWaveDelay = 45.f;
	constexpr float DayPrepSeconds = FirstWaveDelay;
	constexpr int32 WavesPerDay = 6;
	constexpr int32 Days = 9;
	constexpr int32 TotalWaves = WavesPerDay * Days; // 54

	/** Day (1..9) of a wave (1..54), and its place inside that day (1..6). */
	inline int32 DayOfWave(int32 Wave) { return (FMath::Max(1, Wave) - 1) / WavesPerDay + 1; }
	inline int32 WaveInDay(int32 Wave) { return (FMath::Max(1, Wave) - 1) % WavesPerDay + 1; }
	/** The first wave (1, 7, 13...) of a day. */
	inline int32 FirstWaveOfDay(int32 Day) { return (FMath::Max(1, Day) - 1) * WavesPerDay + 1; }
	/** The shop opens once this day is cleared (after day 3 and after day 5). */
	inline bool ShopAfterDay(int32 Day) { return Day == 3 || Day == 5; }
	/** The day clearing which wins the game. */
	inline bool IsLastDay(int32 Day) { return Day >= Days; }
	/** The record: the day reached, or that all days were beaten (no best time: the user doesn't want one). */
	inline FString RecordLine(int32 BestWave, int32 DaysBeaten)
	{
		if (DaysBeaten >= Days)
		{
			return FString(TEXT("RECORD: beaten"));
		}
		const int32 Reached = FMath::Min(Days, FMath::Max(BestWave > 0 ? DayOfWave(BestWave) : 0, DaysBeaten > 0 ? DaysBeaten + 1 : 0));
		return Reached > 0 ? FString::Printf(TEXT("RECORD: day %d reached"), Reached) : FString(TEXT("RECORD: -"));
	}

	/**
	 * Day-9 Boss Brute (plain C++, unit tested):
	 *  - 2x bigger than a normal Brute (2.90x scale)
	 *  - 100x a Brute's health (150,000 HP); being hit never slows, stops or pushes him
	 *  - Strides 15% faster than a Brute runs (885.5 cm/s): for one as tall as him that is a walk
	 *  - Jumps 3 m high and up to 5 m forward (LeapDistance) when close to catch the player
	 *  - Can only run 60 m straight before getting tired -> walks and recovers fully in 12 s, then runs/jumps again
	 *  - Kills the player or an ally in 1 hit (axe, or landing on them from a jump); whoever stands too close for the
	 *    axe is shoved out to where it comes down
	 *  - When killed: all remaining enemies flee/fly away and VICTORY is declared.
	 */
	namespace BossBrute
	{
		constexpr float Scale = 1.45f * 2.f;                // 2x normal Brute (2.90x)
		constexpr float Health = 100.f * 15.f * 100.f;      // 100x Brute health (150,000 HP)
		constexpr float RunSpeedCmS = 770.f * 1.15f;        // 15% faster than a brute (VariantRules::BruteRunSpeed)
		constexpr float WalkSpeedCmS = 500.f;               // tired: slow steps while recovering
		constexpr float MaxRunDistanceCm = 6000.f;          // 60 m straight run limit
		constexpr float RecoverSeconds = 12.f;              // full recovery time while walking
		constexpr float JumpHeightCm = 300.f;               // 3 m jump height
		constexpr float JumpDistanceCm = 500.f;             // 5 m horizontal jump distance
		constexpr float GravityCmS2 = 980.f;
		constexpr float JumpMinDistCm = 240.f;              // uses jump when close to player
		constexpr float JumpMaxDistCm = 750.f;
		constexpr float JumpCooldownSeconds = 1.8f;
		constexpr float LandKillRadiusCm = 240.f;           // kills player if landing on them
		constexpr float OneHitDamage = 10000.f;             // 1-hit kill on the player and the allies

		// His weapon is a big axe (the user's two attack clips, FActionClip::AxeChop / AxeLeap): a chop from overhead, for
		// which he stops, and the same blow out of the pounce as he lands.
		constexpr float ChopWindupSeconds = 0.45f;          // the axe goes up and comes down: time to get out from under it
		constexpr float ChopLandSeconds = 0.1f;
		constexpr float ChopRecoverSeconds = 0.6f;
		constexpr float AxeReachCm = 300.f;                 // from him to where the axe lands
		constexpr float AxeKillRadiusCm = 170.f;            // round that point, landing from a leap
		constexpr float ChopShake = 0.35f;
		constexpr float LandShake = 0.7f;

		// Somebody closer than the axe comes down is shoved away from him in the last moment of the wind-up, so that they
		// are under it when it lands (before that they can still run).
		constexpr float ShoveSeconds = 0.2f;
		constexpr float TooCloseCm = 250.f;
		constexpr float ChopHalfWidthCm = 140.f;            // to each side of the line from him to where the axe lands
		constexpr float ChopBeyondCm = 100.f;               // and past its end

		/** The chop: is a victim at Offset (cm, from him) anywhere under the axe's way down? */
		inline bool ChopHits(const FVector2D& Offset, const FVector2D& Forward)
		{
			const FVector2D F = Forward.GetSafeNormal();
			const float Ahead = FVector2D::DotProduct(Offset, F), Aside = FMath::Abs(FVector2D::CrossProduct(F, Offset));
			return Ahead > -40.f && Ahead <= AxeReachCm + ChopBeyondCm && Aside <= ChopHalfWidthCm;
		}
		/** His feet this much (cm) above a victim's: still within the axe's height? (Up to standing on their head.) */
		inline bool SameHeight(float FeetAboveCm) { return FeetAboveCm > -280.f && FeetAboveCm < 215.f; }

		/** Landing from a leap: is a victim at Offset (cm, from him) under him or under the axe? */
		inline bool LeapHits(const FVector2D& Offset, const FVector2D& Forward)
		{
			return Offset.Size() <= LandKillRadiusCm || (Offset - Forward.GetSafeNormal() * AxeReachCm).Size() <= AxeKillRadiusCm;
		}
		/** 0..1 through a leap: AirTime so far, falling with Vz (cm/s, up +) from DropCm above the ground. */
		inline float LeapProgress(float AirTime, float Vz, float DropCm)
		{
			const float Left = (Vz + FMath::Sqrt(FMath::Max(0.f, Vz * Vz + 2.f * GravityCmS2 * FMath::Max(DropCm, 0.f)))) / GravityCmS2;
			return AirTime / FMath::Max(AirTime + FMath::Max(Left, 0.f), 0.01f);
		}

		/** Castle: he comes in through the Great Hall's broken back gate like the giants, bent low under its arch; so he
		 *  walks through the cloisters and the rooms and arcades of the storeys below, too. P: his feet, metres. */
		inline bool StoopsAt(const FVector& P)
		{
			if (P.Z < CastleLayout::GroundZ - 0.9f)
			{
				return !CastleLayout::InYard(P.X, P.Y, 3.5f);
			}
			return P.X > -60.f && P.X < CastleLayout::KeepFrontX + 5.2f ? FMath::Abs(P.Y) < CastleLayout::KeepHalfY + 0.5f
				: P.X > CastleLayout::KeepFrontX && P.X < CastleLayout::TerraceInnerX && FMath::Abs(P.Y) > 22.f && P.Z < CastleLayout::RampartZ - 1.5f;
		}

		/** How far to leap at a victim DistanceCm away: down right in front of them, never clean over their head. */
		inline float LeapDistance(float DistanceCm) { return FMath::Clamp(DistanceCm - 150.f, 0.f, JumpDistanceCm); }
		/** Ballistic launch velocity for a 3 m high, up to 5 m long pounce along Dir2D. */
		inline FVector JumpVelocity(const FVector2D& Dir2D, float DistanceCm = JumpDistanceCm)
		{
			const float Vz = FMath::Sqrt(2.f * GravityCmS2 * JumpHeightCm); // ~766.8 cm/s
			const float AirTime = 2.f * Vz / GravityCmS2;                   // ~1.565 s
			const float Vh = DistanceCm / AirTime;                          // ~319.5 cm/s for 5 m
			const FVector2D D = Dir2D.GetSafeNormal();
			return FVector(D.X * Vh, D.Y * Vh, Vz);
		}

		struct FStamina
		{
			float RunDistCm = 0.f;
			float RecoverLeft = 0.f;
			bool bTired = false;

			bool CanRunAndJump() const { return !bTired; }
			void Tick(float DeltaSeconds, bool bMovingFast, float DistMovedCm)
			{
				if (bTired)
				{
					RecoverLeft -= DeltaSeconds;
					if (RecoverLeft <= 0.f)
					{
						bTired = false;
						RecoverLeft = 0.f;
						RunDistCm = 0.f;
					}
					return;
				}
				if (bMovingFast && DistMovedCm > 0.f)
				{
					RunDistCm += DistMovedCm;
					if (RunDistCm >= MaxRunDistanceCm)
					{
						bTired = true;
						RecoverLeft = RecoverSeconds;
					}
				}
			}
		};
	}

	/** SWIFT wave: each day one random wave (1..4 of that day) has only weak, fast flyers. */
	constexpr int32 SwiftWaveMaxInDay = 4;
	constexpr float SwiftHealthFactor = 0.5f;  // of a small-winged flyer's health at that wave
	constexpr float SwiftDamageFactor = 0.5f;  // of a small-winged flyer's damage at that wave
	constexpr float SwiftSpeedFactor = 1.5f;
	/** Which wave of the day (1..4) is swift, from a random number 0..1. */
	inline int32 RollSwiftWaveInDay(float Random01) { return FMath::Clamp(1 + int32(Random01 * SwiftWaveMaxInDay), 1, SwiftWaveMaxInDay); }

	/** The gate giant: from this day on one comes every day when this wave of the day starts. The first one finds the gate
	 *  shut and breaks in during GiantBreaksWaveInDay; the later ones walk in through the broken gate at once. */
	constexpr int32 GiantDay = 4;
	constexpr int32 GiantArrivesWaveInDay = 4;
	constexpr int32 GiantBreaksWaveInDay = 6;
	/** 4.2 m tall: fits under the Great Hall's 4.4 m gate arch and its ceiling beams. */
	constexpr float GiantHeightMetres = 4.2f;
	/** The castle's giants have this many times the health of any other giant of their height. */
	constexpr float GiantHealthFactor = 3.f;
	/** How many come on Day; one after the other, this far apart, so that they don't jam in the gateway. */
	inline int32 GiantCountOnDay(int32 Day) { return Day < GiantDay ? 0 : IsLastDay(Day) ? 3 : Day >= 6 ? 2 : 1; }
	constexpr float GiantGapSeconds = 2.5f;
	/** Seconds between his blows on the gate. */
	constexpr float GiantGateBlowSeconds = 2.4f;
	inline bool GiantArrives(int32 Wave) { return DayOfWave(Wave) >= GiantDay && WaveInDay(Wave) == GiantArrivesWaveInDay; }
	/** Is the gate already broken when Day starts? (Every day after the first giant's.) */
	inline bool GateBrokenAtDayStart(int32 Day) { return Day > GiantDay; }
	/** The gate gives way: day 4's 6th wave, as soon as one of its flyers is down (Remaining = its living + still to
	 *  come flyers, WaveSize = how many it brought). */
	inline bool GiantBreaksIn(int32 Wave, int32 RemainingFlyers, int32 WaveSize)
	{
		return DayOfWave(Wave) == GiantDay && WaveInDay(Wave) == GiantBreaksWaveInDay && RemainingFlyers <= WaveSize - 1;
	}
	/** The last day's boss brute with the axe comes now: its last wave has started and one of its flyers is down. */
	inline bool BossBruteComes(int32 Wave, int32 RemainingFlyers, int32 WaveSize)
	{
		return IsLastDay(DayOfWave(Wave)) && WaveInDay(Wave) == WavesPerDay && RemainingFlyers <= WaveSize - 1;
	}
	/** Just outside the gate (metres, castle frame), facing it (+X). */
	inline FVector2D GiantGateSpotXY() { return FVector2D(-44.6f, 0.f); }
	/** Where the giants of the later days appear: outside, beside the gateway, hidden from the hall by its back wall. */
	inline FVector2D GiantBrokenGateSpotXY() { return FVector2D(-45.6f, 4.7f); }
	/** ... or, with the player out on the roof terrace, in the cellar under the keep, to come up the stairs. */
	inline FVector2D GiantCellarSpotXY() { return FVector2D(-36.f, 0.f); }
	/** The next point (metres, castle frame) a giant at Pos walks to on his way to Goal: from outside through the
	 *  middle of the gateway, then through the Great Hall and out of one of its side portals (the balcony's corbels hang
	 *  too low for him over the middle one). In the courtyard, or with Goal in the hall too: straight to Goal. */
	ANDROIDGAME2_API FVector2D GiantWaypoint(const FVector2D& Pos, const FVector2D& Goal);

	/** How hard the player's view shakes (0..1) from something of Strength this far away (metres): full close by, still
	 *  a third of it at the far end of the castle. */
	inline float GateShake(float Strength, float DistanceM)
	{
		return Strength * FMath::GetMappedRangeValueClamped(FVector2D(18.f, 80.f), FVector2D(1.f, 0.35f), DistanceM);
	}
	constexpr float GateBlowShake = 0.45f;  // each blow on the gate
	constexpr float GateRoarShake = 0.2f;   // his roars out there
	constexpr float GateBurstShake = 1.f;   // the gate gives way
	/** If a wave is not cleared within this many seconds AND <= EarlyNextWaveMaxRemaining remain, start next wave. */
	constexpr float EarlyNextWaveSeconds = 40.f;
	constexpr int32 EarlyNextWaveMaxRemaining = 3;

	/** Wing scale multiplier for normal vs big-winged flyers. */
	constexpr float SmallWingScale = 1.0f;
	constexpr float BigWingScale = 2.0f;

	/** Base stats (waves 1..5): 2.5x normal health so wave scaling ramps hard early; big-winged flyers deal +20% damage (18 vs 15). */
	constexpr float BaseHealthMultiplier = 2.5f;
	constexpr float SmallBaseHealth = 80.f * BaseHealthMultiplier;  // 200 HP
	constexpr float BigBaseHealth = 150.f * BaseHealthMultiplier;   // 375 HP
	constexpr float SmallBaseDamage = 15.f;
	constexpr float BigBaseDamage = 18.f; // exact +20% over SmallBaseDamage
	/** Permanent Castle allies share the player's base max health (240 HP). */
	constexpr float AllyHealth = 240.f;

	/** Independent per-flyer chance to spawn as a big-winged variant (50% mix so waves naturally vary in difficulty). */
	constexpr float BigWingChance = 0.50f;

	/** Faster cruise speed while crossing the wide valley from the North mountains (cm/s); normal FlySpeed near castle. */
	constexpr float FarApproachSpeedCmS = 1350.f;
	constexpr float FarApproachThresholdM = 65.f;

	/** Enemies per wave: 3, 5, 6, 7, 8, 8, 8... */
	ANDROIDGAME2_API int32 WaveCount(int32 Wave, float Scale = 1.f); // Scale = FGameSettings::EnemyCountScale

	/**
	 * Scaling step passed into SurvivalRules::HealthScale / Damage:
	 * Waves 1..4 (3,5,6,7) and Wave 5 (first 8-flyer wave) = step 1 (base stats);
	 * Wave 6 = step 2 (+10% HP, +1% min +1 dmg), Wave 7 = step 3, etc.
	 */
	inline int32 ScaleLevel(int32 Wave) { return FMath::Max(1, Wave - 4); }

	/** Health of a Castle Defence flyer (small-winged or big-winged) at Wave. */
	ANDROIDGAME2_API float WaveHealth(bool bBigWings, int32 Wave);
	/** Claw damage of a Castle Defence flyer (small-winged or big-winged) at Wave. */
	ANDROIDGAME2_API float WaveDamage(bool bBigWings, int32 Wave);

	/** The fire-breathing flyers: out of the castle itself (the closed yard), day 7 one, day 8 three, on no other day. */
	namespace FireFlyer
	{
		constexpr float FlyHeightM = 4.5f;
		constexpr int32 MaxCount = 3;
		inline float Health(int32 Wave) { return WaveHealth(true, Wave) * 1.5f; }
		inline int32 CountOnDay(int32 Day) { return Day == 7 ? 1 : Day == 8 ? 3 : 0; }
		/** How many come now: the day's last wave has started and one of its flyers is down (as GiantBreaksIn). */
		inline int32 Coming(int32 Wave, int32 RemainingFlyers, int32 WaveSize)
		{
			return WaveInDay(Wave) == WavesPerDay && RemainingFlyers <= WaveSize - 1 ? CountOnDay(DayOfWave(Wave)) : 0;
		}
		/** LAKE day 14: how many come between the giant with the bow and the brute with the axe, who waits until they are dead (user's wish, 31 Dec 2026),
		 *  as strong as day 7's (about the giant with the bow's health; day 8's are nearly twice that). */
		constexpr int32 LakeCount = 2;
		constexpr int32 LakeWave = 7 * WavesPerDay;
		constexpr float LakeBesideM = 6.f; // to either side of where they come out
		/**
		 * They come over the tops of the trees in the fog (user's wish), not out from under them: up behind the fog where nobody sees them,
		 * across at OverTreesM (their feet above the ground), then down along a slope to their own height as they get near.
		 */
		constexpr float OverTreesM = FLakeTerrain::FogTreeTopMetres + 2.f;
		constexpr float GlideSlope = 0.2f;
		constexpr float GlideEndsM = 20.f;
		inline float GlideHeightM(float DistanceM) { return FMath::Clamp(FlyHeightM + GlideSlope * (DistanceM - GlideEndsM), FlyHeightM, OverTreesM); }
		/** Where they take off: corners of the yard (metres, castle frame), the ones furthest from the player first. */
		ANDROIDGAME2_API TArray<FVector> TakeOffPoints(const FVector& PlayerM);
	}

	/**
	 * True when the next wave should start right now:
	 *  - CurrentWave == 0: after FirstWaveDelay (45 s).
	 *  - CurrentWave >= 1: immediately when Remaining == 0, OR when WaveElapsed >= 40 s and Remaining <= 3.
	 * (The last wave of a day never hands over early: see DayCleared.)
	 */
	ANDROIDGAME2_API bool ShouldStartNextWave(int32 CurrentWave, float PrepElapsed, float WaveElapsed, int32 Remaining);
	/** The current day is over: its 6th wave has come and every enemy (the gate giant too) is dead. */
	inline bool DayCleared(int32 CurrentWave, int32 RemainingEnemies)
	{
		return CurrentWave >= 1 && WaveInDay(CurrentWave) == WavesPerDay && RemainingEnemies <= 0;
	}

	/**
	 * Minimum flight floor Z (metres) as a function of North coordinate X (metres):
	 * keeps incoming flyers soaring OVER the North 3D mountain peaks (X >= 225 m -> 36 m),
	 * gliding smoothly across the alpine valley down toward the castle Sky-Terrace (TerraceZ = 2 m).
	 */
	ANDROIDGAME2_API float MountainApproachFloorZ(float XMetres);

	/** One flying creature scheduled to arrive over the North mountains. */
	struct ANDROIDGAME2_API FCastleFlyerSpawn
	{
		FVector PositionM = FVector::ZeroVector; // start position behind/over the North 3D mountains (metres)
		bool bBigWings = false;
		float FlyHeightM = 9.f;
		bool bClimbsBack = true;
		float ApproachOffsetY = 0.f;             // lateral lane bias while crossing the valley (metres)
		bool bSwift = false;                     // SWIFT wave: half health / damage, 1.5x speed (looks big-winged, bBigWings false)
	};

	/** Health / damage of a SWIFT-wave flyer at Wave. */
	ANDROIDGAME2_API float SwiftHealth(int32 Wave);
	ANDROIDGAME2_API float SwiftDamage(int32 Wave);

	/** Generates a full wave of flyers spread randomly left-to-right across the North mountain range (bSwift: all
	 *  of them weak and fast, small-winged). */
	ANDROIDGAME2_API TArray<FCastleFlyerSpawn> RollWave(int32 Wave, FRandomStream& Rng, bool bSwift = false, float Scale = 1.f);

	/** One weapon lying on the castle courtyard floor. */
	struct ANDROIDGAME2_API FWeaponPedestal
	{
		EWeapon Weapon = EWeapon::Pistol;
		FVector2D XYMetres = FVector2D::ZeroVector;
	};

	/** All 15 normal weapons (NumNormalWeapons) neatly laid out in two sunlit courtyard rows (the rifle between their south ends), clear of spawn/fountain/gardens. */
	ANDROIDGAME2_API TArray<FWeaponPedestal> WeaponPedestals();

	/**
	 * GRAB AND THROW: a big-winged flyer with 400+ max health and 85%+ of it left whose claws would land on the
	 * player or an ally grabs them instead, lifts them over the walls and throws them off the castle (dead). Hurt
	 * below 65% while carrying, it lets go at once (the victim drops where it is) and fights on. All in METRES,
	 * castle frame; the positions are the victim's capsule centre.
	 */
	namespace Grab
	{
		constexpr float MinMaxHealth = 400.f;
		constexpr float MinHealthFraction = 0.85f;
		constexpr float LetGoHealthFraction = 0.65f;
		/** Victim's centre height while carried over the castle: above the ramparts and towers (13.8 m). */
		constexpr float CarryZ = CastleLayout::GroundZ + 17.f;
		/** Climb / cruise speeds (m/s); low over the walls it only drifts until it has climbed above the ramparts. */
		constexpr float LiftSpeed = 5.f;
		constexpr float LowCruiseSpeed = 1.5f;
		constexpr float HighCruiseSpeed = 7.f;
		/** How far past the outer castle edge it carries the victim before throwing. */
		constexpr float ThrowOutsideM = 10.f;
		/** Throw: outward and a little up (cm/s). */
		constexpr float ThrowSpeedCmS = 800.f;
		constexpr float ThrowUpCmS = 250.f;
		/** A thrown victim falls all the way down to the valley (~60 m) and is dead when its feet are this close to the
		 *  ground (or the lake) down there, or this long after the throw whatever happens. */
		constexpr float LandedM = 1.2f;
		constexpr float DeadAfterSeconds = 7.f;

		inline bool CanGrab(bool bCastleFlyer, bool bBigWings, float MaxHealth, float Health)
		{
			return bCastleFlyer && bBigWings && MaxHealth >= MinMaxHealth && Health > 0.f && Health >= MinHealthFraction * MaxHealth;
		}
		inline bool LetsGo(float MaxHealth, float Health) { return Health < LetGoHealthFraction * MaxHealth; }
		/** Which way it carries the victim: out over the nearest of the North, East and West edges (never over the tall
		 *  keep, nor the ward's South edge: the road up to the main gate is not far below that one). Unit vector. */
		ANDROIDGAME2_API FVector2D ThrowDir(const FVector2D& PosM);
		/** One carry step: climbs to CarryZ, drifting outward slowly until above the ramparts, then fast (straight up
		 *  out of the closed yard). */
		ANDROIDGAME2_API FVector Step(const FVector& PosM, const FVector2D& Dir, float DeltaSeconds);
		/** Far enough outside the castle (and high enough) to let go. */
		ANDROIDGAME2_API bool ReadyToThrow(const FVector& PosM);
		/** A thrown victim has hit the ground (FeetAboveGroundM: over the valley there, or its lake). */
		inline bool FellOff(float FeetAboveGroundM, float SecondsSinceThrow) { return FeetAboveGroundM < LandedM || SecondsSinceThrow >= DeadAfterSeconds; }
	}

	/** Castle saves kept (newest first; SAVE on the DAY N SURVIVED screen, LOAD restarts that day). */
	constexpr int32 MaxSaves = 6;
	/** Health of each of the castle's giants (by their height, x GiantHealthFactor). */
	ANDROIDGAME2_API float GiantHealth();

	/** One line of a day's BRIEFING (shown before every day, CONTINUE starts its calm). */
	struct ANDROIDGAME2_API FBriefingLine
	{
		FString Text;
		bool bWarning = false; // red: the swift wave, the giant, grabbing flyers
	};
	/** What comes on Day: one line per wave (flyers, their health and claw damage), the giants from day 4 on, and a
	 *  warning once big-winged flyers can grab. SwiftWaveInDay = the day's swift wave (RollSwiftWaveInDay). */
	ANDROIDGAME2_API TArray<FBriefingLine> DayBriefing(int32 Day, int32 SwiftWaveInDay, float Scale = 1.f);

	/** Starting courtyard positions (metres) for the two permanent allies (Shotgun Fighter & Machine Gunner). */
	inline FVector2D FighterSpawnXY() { return FVector2D(-11.5f, -2.8f); }
	inline FVector2D GunnerSpawnXY() { return FVector2D(-11.5f,  2.8f); }

	/**
	 * Improved multi-bone flight pose for the big-winged flying creature (plain C++, unit tested):
	 *  - Asymmetric wingbeat: slower sweeping recovery upstroke where elbows & wrists fold cleanly back,
	 *    followed by a powerful, crisp downstroke at full 2x wingspan extension.
	 *  - Phase-lagged wave propagation from shoulder -> elbow -> wrist -> outer wing fingers.
	 *  - Vertical lift heave coupled to the downstroke, aerodynamic pitch & turn banking roll.
	 */
	struct ANDROIDGAME2_API FBigWingFlightPose
	{
		float ShoulderFlapDeg = 0.f;  // + raises wing tips, - drives them down
		float ShoulderSweepDeg = 0.f; // + sweeps wings back, - sweeps forward
		float ShoulderTwistDeg = 0.f; // pronation/supination pitch twist along the wing span
		float ElbowFoldDeg = 0.f;     // phase-lagged mid-wing fold (Bone_025 / Bone_028)
		float WristFlexDeg = 0.f;     // phase-lagged outer-wing flex (Bone_024 / Bone_027)
		float FingerWhipDeg = 0.f;    // trailing wingtip whip (Bone_061/065/069 & Bone_073/077/081)
		float BodyHeaveCm = 0.f;      // vertical lift oscillation synced to the power stroke
		float SpinePitchDeg = -22.f;  // aerodynamic body pitch
		float BodyRollDeg = 0.f;      // banking roll into turns
		float HipPitchDeg = -28.f;    // tucked trailing legs
		float KneePitchDeg = -46.f;
		float FlapRate = 5.6f;        // radians/s for this state (deep majestic beats for huge 2x wings)

		/** Evaluates the articulated pose at cyclic phase PhaseRad (radians). */
		static FBigWingFlightPose Evaluate(float PhaseRad, FFlyerBrain::EState State, float StateProgress, float BankDeg);
	};
}
