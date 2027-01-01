#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Net/LocalUdp.h"
#include "Net/OpenGames.h"

/**
 * MULTIPLAYER over the INTERNET, no server of ours: a tunnel between the two phones through Epic Online Services (EOS).
 * Unreal's normal networking stays exactly as on Wi-Fi; it only talks to a socket on its own phone (FLocalUdp), and this
 * class carries those packets to the other phone (EOS P2P: straight if their networks allow it, else over Epic's relay).
 *   Host: no account, a random id for the phone ("device id") -> a room at Epic named after a 6-digit CODE -> waits.
 *   Join: types the code -> finds the room -> its owner -> connects -> GetJoinAddress() is the address to open.
 * Nothing at all is sent to Epic before Host / Join. One for the whole game (it must outlive map loads); game thread only.
 * The five values from Epic's Developer Portal are compiled in from the git-ignored Net/InternetKeys.h (tools/stamp-build.sh);
 * without them IsAvailable() is false and the menu only offers Wi-Fi.
 */
class FInternetPlay
{
public:
	enum class EState : uint8 { Off, LoggingIn, OpeningRoom, Hosting, Browsing, Finding, Connecting, Joined, Failed };

	static FInternetPlay& Get();
	/** Does this build have Epic's values in it? */
	static bool IsAvailable();

	/** Opens a room (does nothing if this phone is hosting already: PLAY AGAIN keeps the code). */
	void Host(bool bPublic);
	/** Host: what is going on here; told to Epic when it changes, only if the game is open to anyone. */
	void SetGame(const FOpenGame& Game, bool bFree);
	void Join(const FString& Code);
	/** Looks for the games open to anyone, again and again until JoinGame / Join / Stop. */
	void Browse();
	/** One of GetGames. */
	void JoinGame(const FString& Key);
	const TArray<FOpenGame>& GetGames() const { return Games; }
	/** Browsing: has the first answer come? */
	bool HasSearched() const { return bSearched; }
	/** Ends it all: closes the room and the connections. */
	void Stop();

	EState GetState() const { return State; }
	bool IsHosting() const { return bHost && State != EState::Off && State != EState::Failed; }
	/** The host's code once the room is open. */
	FString GetCode() const { return State == EState::Hosting ? Code : FString(); }
	/** What is going on, for the player. */
	FString GetStatus() const;
	/** Why the last try failed or the connection ended (stays until the next Host / Join). */
	const FString& GetError() const { return Error; }

	/** Host: the port Unreal's server listens on. */
	void SetGamePort(int32 InPort) { GamePort = InPort; }
	/** Host: has the friend behind that local port gone for good? */
	bool IsClosedPort(int32 InPort) const { return ClosedPorts.Contains(InPort); }
	/** Joining phone: true once, when the address to open is there. */
	bool TakeJoinAddress(FString& OutAddress);
	/** Joining phone: true once, when the connection to the host is lost. */
	bool TakeLost();

private:
	struct FImpl; // the EOS handles and callbacks
	friend struct FImpl;

	FInternetPlay();
	~FInternetPlay();
	bool Tick(float);
	void Begin(bool bInHost);
	void SetState(EState NewState);
	void Fail(const FString& Why);

	TUniquePtr<FImpl> Impl;
	FTSTicker::FDelegateHandle Ticker;
	EState State = EState::Off;
	bool bHost = false;
	bool bPublic = false;    // host: open to anyone
	bool bFree = true;       // host: room for one more
	bool bSearched = false;
	bool bBrowse = false;    // logging in to look round, not to go to Code's room
	FOpenGame Game;          // host's own
	TArray<FOpenGame> Games;
	bool bAddressReady = false;
	bool bLost = false;
	FString Code;
	FString Error;
	FString PendingFail; // found out inside one of EOS's own calls: ended in the next Tick
	double StateSince = 0.0;
	int32 GamePort = 7777;
	TArray<int32> ClosedPorts;
};
