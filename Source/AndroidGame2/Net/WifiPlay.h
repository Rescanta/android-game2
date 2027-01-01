#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Net/OpenGames.h"

class FSocket;

/**
 * MULTIPLAYER on the SAME WI-FI: finds the host's phone, so that nobody has to type an IP address. The host answers
 * questions on a UDP port of its own (WifiRules); the other phone asks every address of its home network one by one
 * (phones often don't get broadcasts) and then Unreal connects as always. Nothing leaves the home network.
 * One for the whole game; game thread only.
 */
class FWifiPlay
{
public:
	enum class EState : uint8 { Off, Hosting, Browsing, Finding, Found, Failed };

	static FWifiPlay& Get();
	~FWifiPlay() = default;

	/** Answers others (does nothing but note who may join if it is hosting already: PLAY AGAIN keeps the code). */
	void Host(bool bPublic);
	/** Host: what is going on here (every frame). */
	void SetGame(const FOpenGame& Game, bool bFree, int32 GamePort);
	/** Looks for the games open to anyone, until Stop. */
	void Browse();
	/** Looks for the game with that code. */
	void Join(const FString& Code);
	/** One of GetGames. */
	void JoinGame(const FString& Key);
	void Stop();

	EState GetState() const { return State; }
	const FString& GetCode() const { return Host_.Code; }
	const TArray<FOpenGame>& GetGames() const { return Games; }
	FString GetStatus() const;
	/** True once, when the host is found: its address and the code to show at its door. */
	bool TakeJoinAddress(FString& OutAddress, FString& OutCode);

private:
	FWifiPlay() = default;
	bool Open(int32 Port);
	void Close();
	void Begin(EState NewState);
	void Fail(const FString& Why);
	bool Tick(float);
	void AskAll();
	void Send(const FString& Text, uint32 Ip, int32 Port);

	EState State = EState::Off;
	FSocket* Socket = nullptr;
	FTSTicker::FDelegateHandle Ticker;
	WifiRules::FHost Host_;
	FString Code;      // looked for
	FString Address;   // found
	FString Error;
	TArray<FOpenGame> Games;
	TArray<double> SeenAt; // as Games
	double Since = 0.0;
	double AskedAt = 0.0;
};
