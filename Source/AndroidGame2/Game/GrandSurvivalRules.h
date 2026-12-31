#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"
#include "World/GrandCastleLayout.h"

/**
 * SURVIVAL in the GRAND CASTLE: enemies come without end, there is no shop, and the only thing that counts is the SCORE.
 *  - DANGER is one number: it grows with the time played, and every storey up adds to it and lets it grow faster. All that
 *    makes the game harder hangs on it: how much comes, which kinds, how many at once, their health and their blows.
 *  - SCORE: points per kill x the storey (floor 4 = x4), more for headshots and for kills in quick succession (the CHAIN),
 *    every minute survived, the first time on a new floor, gold from the treasuries and from the GOLDEN THIEF.
 *  - A kill by HEADSHOT gives a little health back.
 *  - WHAT LIES THERE is in the same halls every time (and on every storey), and comes back some time after it was taken: ammo
 *    boxes (bullets for EVERY gun carried), food, grenades, gold, FURY, and guns the game already has.
 * Meant to be: 5 minutes on floor 1 easy, 10 normal, 15 hard, 25 very hard (test GrandSurvival.Balance); shorter, but worth
 * more, further up. On the open roof the walkers come up its four stairs and the flyers over the battlements.
 * Plain C++ (tests: GrandSurvival.*); ALakeGameMode (LakeGameModeGrandCastle.cpp) puts it into the castle.
 */
namespace GrandSurvival
{
	// ----- The storeys -----

	/** The five and the open roof. */
	inline constexpr int32 MaxFloors = GrandCastleLayout::NumStoreys;

	enum class EFoe : uint8
	{
		Spear,   // the spear creature
		Spider,
		Archer,
		Bomber,  // a spear creature with a powder keg on its back: runs up and blows itself up (or whoever stands round it when it is shot)
		Flyer,
		Runner,
		Brute,
		Giant,
		Fire,    // the black flyer with the burning head
		Axe,     // the red brute with the axe
		Thief,   // a golden one with a sack: harmless, runs away, worth a lot
		Count
	};
	inline constexpr int32 NumFoes = int32(EFoe::Count);

	struct FFloor
	{
		const TCHAR* Name;       // "FLOOR 2"
		int32 Multiplier;        // of all points
		float StartDanger;
		float DangerPerMinute;
		int32 FirstVisitPoints;  // (not multiplied)
		EFoe Home[3];            // the kinds that come twice as often there
	};
	ANDROIDGAME2_API const FFloor& Floor(int32 Index);

	/** How dangerous it is on that floor after Seconds: 0 at the start on floor 1, +1 a minute there; past SlowsAfterSeconds it goes on
	 *  growing, but only at SlowerFactor of that (at full speed even the best were dead at 15 minutes; 25 are meant to be possible). */
	inline constexpr float SlowsAfterSeconds = 600.f;
	inline constexpr float SlowerFactor = 0.5f;
	ANDROIDGAME2_API float Danger(float Seconds, int32 FloorIndex);

	// ----- The enemies -----

	struct FFoe
	{
		const TCHAR* Name;       // "SPIDERS"
		const TCHAR* Coming;     // what is said when the first of them comes
		float FromDanger;        // from then on they come
		float Weight;            // how often, against the others
		int32 GroupSize;         // so many come out of one hall together
		float Cost;              // of one, from the budget (Inflow): about its health, more for dangerous ones
		float Health;            // at danger 0 (x LevelPlans::EnemyHealthFactor like in every mode)
		int32 Points;
		/** At most this many alive: MostAtFirst, one more for every danger MoreEvery. */
		int32 MostAtFirst;
		float MoreEvery;
		/** The halls they come from, if there is one near enough. */
		TArray<GrandCastleLayout::ERoomKind> Lairs;
	};
	ANDROIDGAME2_API const FFoe& Foe(EFoe Kind);
	ANDROIDGAME2_API int32 MostAlive(EFoe Kind, float Danger);

	/** Health and damage against danger 0. */
	inline float HealthScale(float Danger) { return 1.f + 0.025f * FMath::Max(0.f, Danger); }
	inline float DamageScale(float Danger) { return FMath::Min(3.f, 0.65f + 0.024f * FMath::Max(0.f, Danger)); }
	/** Enemy "cost" (about: health) that comes per second. */
	inline float Inflow(float Danger) { const float D = FMath::Max(0.f, Danger); return 20.f + 4.f * D + 0.08f * D * D; }
	/** So much of it can be saved up: always enough for the dearest kind (or nobody would ever come again). */
	inline float MostBudget(float Danger) { return 2000.f * HealthScale(Danger); }
	/** Enemies alive at once. */
	inline constexpr int32 MostOfAll = 20;
	inline int32 MaxAlive(float Danger) { return FMath::Min(MostOfAll, 4 + int32(0.6f * FMath::Max(0.f, Danger))); }

	/** They come in surges: AttackSeconds of many, then fewer for CalmSeconds (time to fetch things). */
	inline constexpr float AttackSeconds = 32.f;
	inline constexpr float CalmSeconds = 14.f;
	inline constexpr float AttackFactor = 1.3f;
	inline constexpr float CalmFactor = 0.3f;
	inline bool IsCalm(float Seconds) { return FMath::Fmod(Seconds, AttackSeconds + CalmSeconds) >= AttackSeconds; }
	/** Nobody left to shoot at: the next ones come this much faster (so good players aren't kept waiting for points). */
	inline constexpr float HungryFactor = 3.f;
	/** The first ones. */
	inline constexpr float FirstAfterSeconds = 5.f;

	/** Heights and sizes that fit through the doors (4.6 m and higher). */
	inline constexpr float GiantMetres = 4.f;
	inline constexpr float WingScale = 0.8f;
	/** The flyers' middle this high above the floor (metres). */
	inline constexpr float FlyHeightM = 2.4f;
	/** Blows of the big ones against the player (240 health; x DamageScale): one of them isn't the end of a long game yet. */
	inline constexpr float GiantBlow = 95.f;
	inline constexpr float AxeBlow = 160.f;
	/** A spider's bite (18 everywhere else): they come three at a time and bite fast. */
	inline constexpr float SpiderBite = 11.f;
	/** The axe goes up and comes down (s): time enough to see it and get out from under it. */
	inline constexpr float AxeWindupSeconds = 0.75f;
	/** The big ones run in the halls, a little slower than the player walks (770) at first, faster later on, and go slower round corners and over
	 *  stairs, out of the player's sight (cm/s). */
	inline float BigRunCmS(float Danger) { return FMath::Min(900.f, 680.f + 9.f * FMath::Max(0.f, Danger)); }
	inline constexpr float BigCornerCmS = 520.f;
	/** A giant starts running once he sees his victim this near. */
	inline constexpr float GiantRunsWithinCm = 2200.f;

	/** The axe brute: one at a time, this long after the last one has died. */
	inline constexpr float AxeEverySeconds = 150.f;
	/** So long where he comes at all before the first time: who has just run up to floor 5 may look round first. */
	inline constexpr float AxeFirstSeconds = 90.f;

	namespace Bomber
	{
		inline constexpr float SpeedFactor = 1.2f;     // of the spear creature's run (6.5 m/s): the player walks away from it just so
		inline constexpr float LightAtMetres = 3.2f;   // so close to its target it stops running and the keg hisses
		inline constexpr float FuseSeconds = 0.65f;    // (a human needs ~0.25 s to see it and 0.4 s to get out of it at a run)
		inline constexpr float RadiusMetres = 5.f;
		inline constexpr float PlayerDamage = 75.f;    // right beside it (x DamageScale), a third of that at the edge
		inline constexpr float EnemyDamage = 420.f;
	}
	namespace Thief
	{
		inline constexpr float FirstAfterSeconds = 80.f;
		inline constexpr float EverySeconds = 95.f;
		inline constexpr float StaysSeconds = 28.f;
		inline constexpr float SpeedFactor = 1.12f;    // 7.3 m/s: a little slower than the player walks
	}

	// ----- The score -----

	inline constexpr float HeadshotFactor = 1.5f;
	/** A kill by headshot gives the player this much health back: who aims well lives longer. */
	inline constexpr float HeadshotHealth = 10.f;
	/** The chain: every kill within ChainSeconds of the last one is worth ChainStep more, up to ChainMost. */
	inline constexpr float ChainSeconds = 6.f;
	inline constexpr float ChainStep = 0.1f;
	inline constexpr float ChainMost = 1.f;
	/** The 1st kill of a chain x1, the 2nd x1.1 ... from the 11th on x2. */
	inline float ChainFactor(int32 Kills) { return 1.f + FMath::Min(ChainMost, ChainStep * FMath::Max(0, Kills - 1)); }
	/** Every full minute: 100 x how many they are now (x the floor's multiplier). */
	inline constexpr int32 MinutePoints = 100;
	inline constexpr int32 GoldPoints = 400;
	/** Kills count at the lower of the player's and the victim's floor (no shooting down the stairs for the upper floor's points). */
	ANDROIDGAME2_API int32 KillPoints(EFoe Kind, bool bHeadshot, int32 ChainKills, int32 PlayerFloor, int32 FoeFloor);

	// ----- What lies there -----

	enum class ESupply : uint8 { Ammo, Food, Grenades, Gold, Fury, Weapon, Count };

	struct FSupply
	{
		ESupply Kind = ESupply::Ammo;
		EWeapon Weapon = EWeapon::Pistol;  // (Weapon only)
		int32 Floor = 0;
		int32 Room = INDEX_NONE;           // GrandCastleLayout room id (none on the roof)
		FVector2D At = FVector2D::ZeroVector; // about there (metres): the nearest free place
	};
	/** Everything on every storey there is. */
	ANDROIDGAME2_API TArray<FSupply> Supplies();
	/** The guns of a storey (up to 3). */
	ANDROIDGAME2_API TArray<EWeapon> Guns(int32 FloorIndex);
	/** Seconds until it is there again. */
	ANDROIDGAME2_API float ReturnSeconds(ESupply Kind);
	ANDROIDGAME2_API const TCHAR* Name(ESupply Kind);

	/** Bullets one AMMO BOX has for each kind of gun carried (0 = none: knife, pistol (endless), special ones). */
	ANDROIDGAME2_API int32 BoxBullets(EWeapon Weapon);
	/** Bullets a gun lying there comes with. */
	ANDROIDGAME2_API int32 GunBullets(EWeapon Weapon);
	inline constexpr float FoodHealth = 80.f;
	inline constexpr int32 GrenadesEach = 2;
	inline constexpr int32 MostGrenades = 8;
	inline constexpr float FurySeconds = 20.f;
	inline constexpr float FuryFactor = 2.f;
	/** Walked over this close (cm), it is taken. */
	inline constexpr float TakeWithinCm = 130.f;

	/** Pistol (its bullets never run out) and knife; the other two hands are for what is found. */
	ANDROIDGAME2_API FArsenal StartingArsenal();
	inline constexpr int32 StartingGrenades = 3;

	/** What a dead enemy leaves behind (Count = nothing): the big ones always something, the small ones now and then, food sooner to somebody badly hurt. */
	ANDROIDGAME2_API ESupply Drop(EFoe Kind, float HealthShare, FRandomStream& Rng);
	inline constexpr float DropStaysSeconds = 25.f;

	// ----- Where they appear -----

	/** On foot from the player (metres); straight through the walls no nearer than MinStraight; never in sight. */
	inline constexpr float SpawnMinWalk = 20.f;
	inline constexpr float SpawnMaxWalk = 55.f;
	inline constexpr float SpawnMinStraight = 12.f;
	/** On the roof they come up the stairs (the player may stand far from them), flyers from under the battlements, this far outside. */
	inline constexpr float RoofMaxWalk = 150.f;
	inline constexpr float SkyOutside = 8.f;
	inline constexpr float SkyBelow = 9.f;
	/** Further away than this on foot (or stuck) for LostSeconds, out of sight: taken away, and as much comes again near the player. */
	inline constexpr float LostWalk = 75.f;
	inline constexpr float RoofLostWalk = 170.f;
	inline constexpr float LostSeconds = 6.f;
	inline constexpr float StuckSeconds = 10.f;

	/** One game: the clock, who comes next, the score. */
	struct ANDROIDGAME2_API FRun
	{
		float Seconds = 0.f;
		int32 FloorIndex = 0;
		int32 HighestFloor = 0;
		int32 Score = 0;
		int32 Kills = 0;
		int32 Headshots = 0;
		int32 Chain = 0;
		int32 BestChain = 0;
		float ChainLeft = 0.f;

		struct FGroup
		{
			EFoe Kind = EFoe::Count;
			int32 Count = 0;
			bool bFirst = false; // of its kind in this game
		};
		/** Something to tell the player. */
		struct FEvents
		{
			FGroup Group;               // comes now (Kind Count = nobody)
			int32 Minute = 0;           // that many full minutes just survived...
			int32 MinutePoints = 0;     // ...worth this
			int32 NewFloor = INDEX_NONE; // up here for the first time...
			int32 NewFloorPoints = 0;
		};
		/** AliveOf: per kind, those in the castle and those waiting to appear. */
		FEvents Tick(float DeltaSeconds, int32 PlayerFloor, const int32 (&AliveOf)[NumFoes], FRandomStream& Rng);
		/** The points it was worth (added already). */
		int32 OnKill(EFoe Kind, bool bHeadshot, int32 FoeFloor);
		int32 OnGold();
		/** A lost one was taken away: as much may come again. */
		void GiveBack(EFoe Kind);
		float Danger() const { return GrandSurvival::Danger(Seconds, FloorIndex); }

		float Budget = 0.f;
		bool bSeen[NumFoes] = {};
		EFoe Next = EFoe::Count;       // saved up for
		float ThiefIn = Thief::FirstAfterSeconds;
		float AxeIn = AxeFirstSeconds;

	private:
		EFoe PickNext(const int32 (&AliveOf)[NumFoes], int32 Alive, FRandomStream& Rng) const;
	};

	// ----- The record -----

	struct FRecord
	{
		int32 Score = 0;
		int32 Seconds = 0;
		int32 Floor = 0; // 1-based, the highest reached
	};
	/** "7:05". */
	ANDROIDGAME2_API FString Clock(int32 Seconds);
	/** "12 450". */
	ANDROIDGAME2_API FString Points(int32 Score);
	/** On the map's card: "RECORD: 12 450 points" or "RECORD: -". */
	ANDROIDGAME2_API FString RecordLine(const FRecord& Record);
}
