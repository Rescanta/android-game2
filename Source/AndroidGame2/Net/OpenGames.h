#pragma once

#include "CoreMinimal.h"
#include "Game/MultiRules.h"

/**
 * MULTIPLAYER, who can join: a game is OPEN TO ANYONE (it stands in the list of games on every phone that presses JOIN
 * GAME, one tap and you are in) or PRIVATE (only with its 6-digit code; never in a list). Both over the internet
 * (FInternetPlay) and on the same Wi-Fi (FWifiPlay). Here: what a phone tells others about its game. Plain C++ (tests).
 */
struct FOpenGame
{
	MultiRules::EMap Map = MultiRules::EMap::Nothingness;
	int32 Wave = 0;        // (Castle Defence: the day, Labyrinth: the level.) 0 = not begun yet: the host waits for somebody
	FString Version;       // FBuildInfo's short hash: another one may not fit
	FString Key;           // how to get there (internet: the room, Wi-Fi: "ip:port"); never sent

	/** "Ruins|3|8e5a6ff" */
	FString ToText() const;
	/** False if it isn't such a text (it comes from strangers: anything odd is refused). */
	static bool FromText(const FString& Text, FOpenGame& Out);
	/** What is going on there, for the list. */
	FString About() const;
	bool IsSameVersion() const { return Version == OwnVersion(); }
	static FString OwnVersion();
	bool operator==(const FOpenGame& O) const { return Map == O.Map && Wave == O.Wave && Version == O.Version && Key == O.Key; }
};

/** What phones on one Wi-Fi ask and answer each other before they connect. Plain C++ (tests). */
namespace WifiRules
{
	/** UDP port the host listens on for questions (the game itself has its own). */
	constexpr int32 AskPort = 7787;
	constexpr double AskEverySeconds = 1.5;
	/** A game that hasn't answered for so long is gone from the list. */
	constexpr double ForgetSeconds = 6.0;
	/** A code nobody answers to. */
	constexpr double FindSeconds = 8.0;

	struct FHost
	{
		FString Code;
		bool bPublic = false;
		bool bFree = true;      // room for one more?
		int32 GamePort = 0;
		FOpenGame Game;
	};
	struct FAnswer
	{
		int32 GamePort = 0;
		bool bFree = true;
		FOpenGame Game;
	};
	/** The question: which games are open to anyone (no code), or: who has this code? */
	FString Ask(const FString& Code = FString());
	/** The host's answer; empty = silence (a private game never answers the first question, nor to a wrong code). */
	FString Answer(const FString& Question, const FHost& Host);
	bool ReadAnswer(const FString& Text, FAnswer& Out);
	/** Every address of a home network this phone may be in, itself included (A.B.C.1 - 254); none outside home networks. */
	TArray<uint32> Neighbours(uint32 OwnIp);
}
