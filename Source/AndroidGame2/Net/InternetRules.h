#pragma once

#include "CoreMinimal.h"

/**
 * MULTIPLAYER over the INTERNET: the host's phone is the server, as on Wi-Fi; Epic Online Services only brings the two
 * phones together. The host gets a CODE to tell the friend, who types it in instead of an IP (FInternetPlay).
 * Plain C++ (tests).
 */
namespace InternetRules
{
	/** Digits only: typed on a big keypad, easy to say on the phone. */
	constexpr int32 CodeDigits = 6;
	/** Goes into the room's name: raise it when old and new versions can't play together any more. */
	constexpr int32 Protocol = 1;
	/** A new random code ("042917"). */
	FString MakeCode(FRandomStream& Rng);
	/** What was typed without spaces and dashes; empty if it can't be a code. */
	FString Normalise(const FString& Typed);
	/** As it is shown: "042 917". */
	FString Shown(const FString& Code);
	/** The name of the room at Epic. */
	FString RoomId(const FString& Code);
	/** Seconds each step may take before it is given up. */
	constexpr double StepSeconds = 25.0;
	/** Reaching the host's phone: longer than the 30 s Epic holds on to a friend's dead connection (game killed, phone restarted), knocking again meanwhile. */
	constexpr double ConnectSeconds = 45.0;
	constexpr double KnockSeconds = 8.0;
	/** How many codes to try if a room with that code exists already. */
	constexpr int32 CodeTries = 3;
	/** Games open to anyone: how often the list is asked for and a room's news are told (Epic allows 30 a minute), and how many at most. */
	constexpr double SearchEverySeconds = 5.0;
	constexpr double TellEverySeconds = 4.0;
	constexpr int32 MaxFound = 30;
	/** Unreal's own packets are at most 1024 bytes, Epic's at most 1170: each fits into one. */
	constexpr int32 MaxPacket = 1170;
}
