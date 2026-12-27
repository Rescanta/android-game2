#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

/**
 * The LABYRINTH's enemies (user's wish): the longer a maze takes, the stronger those who come. Five kinds, one after the
 * other by the clock: spear creatures, flyers, giants, flying fire breathers, and last the red brute with the axe. Each
 * comes in a few groups; once all of them are dead nobody comes any more and the player can find the way out in peace.
 * Getting out before the strong ones come is just as good. The same in every level. Plain C++ (tests: Labyrinth.Foes);
 * ALakeGameMode places them (out of sight; they stand there until they see the player) and FLabyrinthNav shows them the way.
 */
namespace LabyrinthFoes
{
	enum class EFoe : uint8 { Spear, Flyer, Giant, Fire, Axe, Count };
	inline constexpr int32 NumFoes = int32(EFoe::Count);

	struct FStage
	{
		EFoe Foe = EFoe::Spear;
		/** On the maze's clock: when its first group comes, and the time from group to group. */
		float FromSeconds = 0.f;
		float GroupSeconds = 0.f;
		TArray<int32> Groups;

		int32 Total() const;
	};
	/** In the order they come. */
	ANDROIDGAME2_API const TArray<FStage>& Stages();
	/** All enemies of a maze. */
	ANDROIDGAME2_API int32 TotalFoes();

	/** "SPEAR ENEMIES", "THE RED BRUTE WITH THE AXE". */
	ANDROIDGAME2_API const TCHAR* Name(EFoe Foe);
	/** What is written big as the first of a kind comes, and once all of a kind are dead. */
	ANDROIDGAME2_API FString ComingText(EFoe Foe);
	ANDROIDGAME2_API FString BeatenText(EFoe Foe);
	inline constexpr const TCHAR* AllBeatenText = TEXT("ALL ENEMIES DEFEATED  -  now find the way out in peace");

	/** A group waits while more than this many are after the player (so that a slow start doesn't end in a crowd). */
	inline constexpr int32 MaxAliveForMore = 4;
	/** Of one group, one after the other. */
	inline constexpr float BetweenSeconds = 0.7f;

	// How strong they are. All of it can be shot dead with the bullets the player starts with (test), and every kind that is
	// beaten fills the guns up again.
	inline constexpr float FlyerHealth = 160.f;
	/** Fits the passages (4.2 m wide, 4.3 m high); walks, so that one can get away from him. */
	inline constexpr float GiantMetres = 4.f;
	inline constexpr float FireHealth = 450.f;
	/** (150000 in Castle Defence and on the Lake, where the player has the shop's guns and allies.) */
	inline constexpr float AxeHealth = 9000.f;
	ANDROIDGAME2_API float Health(EFoe Foe);
	/** Wings this much of the flyers' normal ones: the passages are narrow. */
	inline constexpr float WingScale = 0.7f;

	/** Every kind beaten: the guns are filled up and this share of the full health comes back. */
	inline constexpr float HealShare = 0.4f;

	/** Pistol (in hand), shotgun, rifle and the knife. */
	ANDROIDGAME2_API FArsenal StartingArsenal();
	/** 4-8 grenades, at random each time (they have their own button; never filled up again). */
	inline constexpr int32 MinGrenades = 4;
	inline constexpr int32 MaxGrenades = 8;
	inline int32 RollGrenades(FRandomStream& Rng) { return Rng.RandRange(MinGrenades, MaxGrenades); }

	// Where they appear: anywhere this many cells (5 m each) from the player on foot, out of sight. There they stand until they see
	// the player (user's wish; AEnemyBase::WaitToSee), and only then go after them.
	inline constexpr int32 SpawnMinSteps = 5;
	inline constexpr int32 SpawnMaxSteps = 30;
	/** Straight through the walls no nearer than this (metres). */
	inline constexpr float SpawnMinMetres = 9.f;
	/** Left behind (further away than this on foot, no way at all, or stuck) for this long: it gives up and stands there until it sees the player again. */
	inline constexpr int32 LostSteps = 18;
	inline constexpr float LostSeconds = 7.f;
	inline constexpr float StuckSeconds = 9.f;

	/** The clock of one play. */
	struct ANDROIDGAME2_API FRun
	{
		float Seconds = 0.f;
		int32 Stage = 0;       // the next group to come
		int32 Group = 0;
		TArray<EFoe> Queue;    // sent, not in the maze yet
		bool bBeaten[NumFoes] = {};

		/** AfterPlayer: the enemies that have seen the player. True: the next kind has just started to come (Queue has its first group). */
		bool Tick(float DeltaSeconds, int32 AfterPlayer, EFoe* OutNewKind = nullptr);
		/** AliveOf[kind] = in the maze. The kind all of whom have just been beaten (once each), or Count. */
		EFoe TakeBeaten(const int32 (&AliveOf)[NumFoes]);
		bool IsAllSent() const { return Stage >= Stages().Num() && Queue.Num() == 0; }
		bool IsAllBeaten() const;
		/** Not sent yet, and those waiting in the queue. */
		int32 ToCome() const;
		/** The clock jumps on (a cheat code, tests): the groups that would have come by then never do. */
		void Skip(float BySeconds);
		/** Seconds until the next group (0 = it is due), < 0 = none is left to come. */
		float NextGroupIn() const;
		/** Seconds until the first of the next kind; < 0 = no kind is left to come. */
		float NextKindIn(EFoe& OutFoe) const;
	};
}
