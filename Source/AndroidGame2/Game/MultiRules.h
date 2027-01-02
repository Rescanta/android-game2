#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

/**
 * SURVIVAL MULTIPLAYER (main menu "MULTIPLAYER"): two phones on the same Wi-Fi, or over the internet (Net/InternetPlay). One HOSTs (a listen server, "?listen")
 * and chooses the map, open to ANYONE or PRIVATE; the other JOINs by tapping it in the list or by typing its code (Net/OpenGames) and gets that map by itself. The same survival waves on
 * every map (SurvivalRules: groups of 6 melee spear creatures, +10% health / +1% damage per level): the three SURVIVAL
 * maps, or NOTHINGNESS, a plain grey square with no grass and no fog except a band at the very edges, past an invisible
 * wall. Both players only have the PISTOL (unlimited bullets: only the magazine is shown),
 * the KNIFE, the SHOTGUN, a WALL GUN with one wall and 5 GRENADES (thrown with their own button: the four weapon slots
 * are full), all filled up again every wave; no shop, no saves. A dead player comes back at the next level; both dead = game over.
 * CASTLE DEFENCE and the LABYRINTH can be played by two as well, each by its own rules (ALakeGameMode, LakeGameModeMulti.cpp).
 * Plain C++ (tests).
 */
namespace MultiRules
{
	/** The game's UDP port (UE's default). */
	constexpr int32 Port = 7777;
	constexpr int32 MaxPlayers = 2;

	/** The maps to host on: the SURVIVAL ones (same order as SurvivalMaps::EMap), then the plain square; then the two modes
	 *  with rules of their own. */
	enum class EMap : uint8 { Fog, Ruins, GrandCastle, BigCastle, Nothingness, CastleDefence, Labyrinth, Count };
	constexpr int32 NumMaps = int32(EMap::Count);
	struct FMapInfo
	{
		const TCHAR* Name;     // on its card
		const TCHAR* About;    // on its picture
		const TCHAR* Texture;  // object path of the picture
		const TCHAR* Option;   // "?MultiMap=<this>" on the map URL
	};
	const FMapInfo& Get(EMap Map);
	/** A card's tap index -> its map (anything out of range: the plain square). */
	EMap FromIndex(int32 Index);
	/** The other way round of FMapInfo::Option; anything unknown or empty: the plain square. */
	EMap FromOption(const FString& Option);
	/** "Labyrinth12": which maze (1 if none is told). */
	int32 MazeFromOption(const FString& Option);
	/** The option for that map (and maze): what the joining phone is told. */
	FString OptionOf(EMap Map, int32 Maze = 1);
	/** Not the survival waves but days of siege / a way out to be found. */
	inline bool HasOwnRules(EMap Map) { return Map == EMap::CastleDefence || Map == EMap::Labyrinth; }
	/** The SURVIVAL maps as soon as they are open for one player (UnlockRules); the others always (the labyrinth: the levels that are open). */
	inline bool IsOpen(EMap Map, bool bSurvivalUnlocked) { return Map == EMap::Nothingness || HasOwnRules(Map) || bSurvivalUnlocked; }
	/** The URL options of the host's game on that map. bPublic = anybody may join (Net/OpenGames), else only with its code. */
	FString HostOptions(EMap Map, bool bInternet = false, bool bPublic = false, int32 Maze = 1);
	/** The joining phone's: the map isn't in them, the host tells it (ALakeGameMode::GameWelcomePlayer). */
	inline const TCHAR* JoinOptions() { return TEXT("Survival?Multi"); }

	/** Seconds after both players are in before the first group comes. */
	constexpr float FirstWaveDelay = 3.f;

	/** Half the side of the walkable square (metres); the invisible wall stands there. */
	constexpr float WalkHalfMetres = 60.f;
	/**
	 * The fog band at the edges: see-through sheets at these distances (metres) from the wall (negative = inside the
	 * walkable square, so it thickens before the wall) and how much each hides; the last one is solid.
	 */
	constexpr int32 NumFogLayers = 4;
	constexpr float FogLayerDistance[NumFogLayers] = { -4.f, 0.f, 4.f, 8.f };
	constexpr float FogLayerOpacity[NumFogLayers] = { 0.1f, 0.32f, 0.6f, 1.f };
	/** The floor reaches past the solid sheet. */
	constexpr float FloorHalfMetres = WalkHalfMetres + 10.f;
	/** True if a point (metres from the middle) is in the fog band (the middle of the square is clear). */
	bool InFogBand(const FVector2D& XY);

	/** Grenades of each player per wave, and the shortest time between two throws. */
	constexpr int32 Grenades = 5;
	constexpr float GrenadeSeconds = 0.6f;

	/** CASTLE DEFENCE: pistol (endless) and knife; everything else lies on the courtyard floor. */
	FArsenal CastleArsenal();
	/** The labyrinth: pistol (endless), shotgun, rifle, knife. */
	FArsenal LabyrinthArsenal();
	/** What one has on that map, and how many grenades for the GRENADE button (castle: none, they lie on the floor). */
	FArsenal ArsenalOf(EMap Map);
	inline int32 GrenadesOf(EMap Map) { return Map == EMap::CastleDefence ? 0 : Grenades; }
	/** A fallen player is back beside the other one after so long in the labyrinth (there are no waves to wait for). */
	constexpr float LabyrinthReturnSeconds = 30.f;
	/** CASTLE DEFENCE: the share of the full health that comes back with every new day. */
	constexpr float DayHealShare = 0.4f;
	/** The weapons both players have: pistol, knife, shotgun, wall gun (pistol in hand). */
	FArsenal StartingArsenal();
	/** The pistol never runs out: its reserve is kept full. */
	inline bool IsUnlimited(EWeapon Weapon, bool bShotgunToo = false) { return Weapon == EWeapon::Pistol || (bShotgunToo && Weapon == EWeapon::Shotgun); }
	/** On NOTHINGNESS, alone or by two, the shotgun never runs out either (user's wish). */
	inline bool IsShotgunUnlimited(EMap Map) { return Map == EMap::Nothingness; }
	/** Tops the pistol's reserve back up (called every frame). */
	void KeepUnlimitedFull(FArsenal& Arsenal, bool bShotgunToo = false);
	/** The ammo text of the HUD: an unlimited gun shows only its magazine ("12"), the rest "12 / 228". */
	FString AmmoText(const FRifleState& State, bool bUnlimited);

	/** Where player N (0 = host) starts: side by side in the middle, 3 m apart. */
	FVector2D SpawnXY(int32 PlayerIndex);

	/** No creature of a wave appears closer than this (metres) to any living player. */
	constexpr float MinEnemySpawnMetres = 20.f;
	/** Distance (metres) from P to the nearest of Players (a huge number if there are none). */
	float NearestPlayerMetres(const FVector2D& P, const TArray<FVector2D>& Players);
	/**
	 * Moves each spawn point (metres from the middle) closer than MinEnemySpawnMetres to a living player to the nearest
	 * spot that is far enough (searched on rings round where it was), kept within Limit of the middle. The wave is
	 * placed round the middle of the players, so with them apart it could land right next to one of them.
	 */
	void KeepAwayFromPlayers(TArray<FVector2D>& Spawns, const TArray<FVector2D>& Players, float Limit);

	/** A dotted IPv4 address ("192.168.1.23"): what JOIN accepts. */
	bool IsValidIPv4(const FString& Text);
	/** The address to connect to (the default port is implied). */
	inline FString ConnectAddress(const FString& Ip) { return Ip.TrimStartAndEnd(); }

	/** What happens when a player dies: nothing while the other one lives (back at the next level); both dead = over. */
	inline bool IsGameOver(int32 Alive, int32 Players) { return Players > 0 && Alive <= 0; }
	/** The first group waits for player 2. */
	inline bool CanStart(int32 Players) { return Players >= MaxPlayers; }
}
