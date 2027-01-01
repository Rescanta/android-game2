#include "Net/WifiPlay.h"

#include "IPAddress.h"
#include "Net/InternetRules.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

DEFINE_LOG_CATEGORY_STATIC(LogWifiPlay, Log, All);

FWifiPlay& FWifiPlay::Get()
{
	static FWifiPlay* Play = new FWifiPlay(); // (never deleted: the sockets may already be gone when the game quits)
	return *Play;
}

bool FWifiPlay::Open(int32 Port)
{
	Close();
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!Sockets)
	{
		return false;
	}
	const TSharedRef<FInternetAddr> Addr = Sockets->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	Addr->SetAnyAddress();
	Addr->SetPort(Port);
	Socket = Sockets->CreateSocket(NAME_DGram, TEXT("WifiPlay"), Addr->GetProtocolType());
	if (!Socket)
	{
		return false;
	}
	int32 Got = 0;
	Socket->SetReuseAddr(true);
	Socket->SetBroadcast(true);
	Socket->SetSendBufferSize(128 * 1024, Got); // (254 questions at once)
	if (!Socket->SetNonBlocking(true) || !Socket->Bind(*Addr))
	{
		Close();
		return false;
	}
	return true;
}

void FWifiPlay::Close()
{
	if (Socket)
	{
		Socket->Close();
		if (ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
		{
			Sockets->DestroySocket(Socket);
		}
		Socket = nullptr;
	}
}

void FWifiPlay::Begin(EState NewState)
{
	State = NewState;
	Since = FPlatformTime::Seconds();
	AskedAt = 0.0;
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FWifiPlay::Tick));
}

void FWifiPlay::Stop()
{
	FTSTicker::RemoveTicker(Ticker);
	Ticker.Reset();
	Close();
	State = EState::Off;
	Host_ = WifiRules::FHost();
	Code.Reset();
	Address.Reset();
	Error.Reset();
	Games.Reset();
	SeenAt.Reset();
}

void FWifiPlay::Fail(const FString& Why)
{
	UE_LOG(LogWifiPlay, Warning, TEXT("%s"), *Why);
	Stop();
	Error = Why;
	State = EState::Failed;
}

void FWifiPlay::Host(bool bPublic)
{
	if (State != EState::Hosting)
	{
		Stop();
		FRandomStream Rng(int32(FPlatformTime::Cycles64() ^ uint64(GetTypeHash(FGuid::NewGuid()))));
		Host_.Code = InternetRules::MakeCode(Rng);
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("wificode="), Host_.Code);
#endif
		if (!Open(WifiRules::AskPort))
		{
			Fail(TEXT("Other phones can't find this one: start the game again"));
			return;
		}
		Begin(EState::Hosting);
		UE_LOG(LogWifiPlay, Display, TEXT("Hosting on the Wi-Fi, %s, code %s"), bPublic ? TEXT("open to anyone") : TEXT("private"), *Host_.Code);
	}
	Host_.bPublic = bPublic;
}

void FWifiPlay::SetGame(const FOpenGame& Game, bool bFree, int32 GamePort)
{
	Host_.Game = Game;
	Host_.bFree = bFree;
	Host_.GamePort = GamePort;
}

void FWifiPlay::Browse()
{
	Stop();
	if (!Open(0))
	{
		Fail(TEXT("No Wi-Fi?"));
		return;
	}
	Begin(EState::Browsing);
}

void FWifiPlay::Join(const FString& InCode)
{
	Stop();
	const FString Wanted = InternetRules::Normalise(InCode);
	if (Wanted.IsEmpty())
	{
		Fail(FString::Printf(TEXT("The code has %d digits"), InternetRules::CodeDigits));
		return;
	}
	if (!Open(0))
	{
		Fail(TEXT("No Wi-Fi?"));
		return;
	}
	Code = Wanted;
	Begin(EState::Finding);
}

void FWifiPlay::JoinGame(const FString& Key)
{
	if (State == EState::Browsing && Games.ContainsByPredicate([&Key](const FOpenGame& G) { return G.Key == Key; }))
	{
		Address = Key;
		State = EState::Found;
	}
}

bool FWifiPlay::TakeJoinAddress(FString& OutAddress, FString& OutCode)
{
	if (State != EState::Found)
	{
		return false;
	}
	OutAddress = Address;
	OutCode = Code;
	Stop();
	return true;
}

FString FWifiPlay::GetStatus() const
{
	switch (State)
	{
	case EState::Hosting:  return TEXT("Code: ") + InternetRules::Shown(Host_.Code);
	case EState::Finding:  return TEXT("Looking for the game on this Wi-Fi...");
	case EState::Found:    return TEXT("Found! Connecting...");
	case EState::Failed:   return Error;
	default:               return FString();
	}
}

void FWifiPlay::Send(const FString& Text, uint32 Ip, int32 Port)
{
	const TSharedRef<FInternetAddr> To = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	To->SetIp(Ip);
	To->SetPort(Port);
	const FTCHARToUTF8 Bytes(*Text);
	int32 Sent = 0;
	Socket->SendTo(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length(), Sent, *To);
}

void FWifiPlay::AskAll()
{
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	TSet<uint32> Own;
	TArray<TSharedPtr<FInternetAddr>> Adapters;
	bool bAll = false;
	Adapters.Add(Sockets->GetLocalHostAddr(*GLog, bAll));
	TArray<TSharedPtr<FInternetAddr>> More;
	if (Sockets->GetLocalAdapterAddresses(More)) // (a phone that is the hotspot itself has two)
	{
		Adapters.Append(More);
	}
	for (const TSharedPtr<FInternetAddr>& Addr : Adapters)
	{
		if (Addr && Addr->IsValid() && Addr->GetProtocolType() == FNetworkProtocolTypes::IPv4 && Own.Num() < 4)
		{
			uint32 Ip = 0;
			Addr->GetIp(Ip);
			Own.Add(Ip);
		}
	}
	const FString Question = WifiRules::Ask(Code);
	TSet<uint32> Asked;
	for (const uint32 Ip : Own)
	{
		for (const uint32 To : WifiRules::Neighbours(Ip))
		{
			bool bAlready = false;
			Asked.Add(To, &bAlready);
			if (!bAlready)
			{
				Send(Question, To, WifiRules::AskPort);
			}
		}
	}
	Send(Question, 0xFFFFFFFFu, WifiRules::AskPort); // (and the whole network at once, for bigger ones)
}

bool FWifiPlay::Tick(float)
{
	const double Now = FPlatformTime::Seconds();
	const bool bAsking = State == EState::Browsing || State == EState::Finding;
	if (bAsking && Now - AskedAt > WifiRules::AskEverySeconds)
	{
		AskedAt = Now;
		AskAll();
	}
	const TSharedRef<FInternetAddr> From = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	uint8 Data[256];
	uint32 Pending = 0;
	for (int32 i = 0; i < 64 && Socket && Socket->HasPendingData(Pending); ++i)
	{
		int32 Size = 0;
		if (!Socket->RecvFrom(Data, sizeof(Data), Size, *From) || Size <= 0)
		{
			continue;
		}
		const FUTF8ToTCHAR Chars(reinterpret_cast<const ANSICHAR*>(Data), Size);
		const FString Text(Chars.Length(), Chars.Get());
		uint32 Ip = 0;
		From->GetIp(Ip);
		if (State == EState::Hosting)
		{
			if (const FString Reply = WifiRules::Answer(Text, Host_); !Reply.IsEmpty())
			{
				Send(Reply, Ip, From->GetPort());
			}
			continue;
		}
		WifiRules::FAnswer A;
		if (!bAsking || !WifiRules::ReadAnswer(Text, A))
		{
			continue;
		}
		A.Game.Key = FString::Printf(TEXT("%s:%d"), *From->ToString(false), A.GamePort);
		if (State == EState::Finding)
		{
			if (!A.bFree)
			{
				Fail(TEXT("Two are playing there already"));
				return false;
			}
			Address = A.Game.Key;
			State = EState::Found;
			return true;
		}
		const int32 Old = Games.IndexOfByPredicate([&A](const FOpenGame& G) { return G.Key == A.Game.Key; });
		if (Old != INDEX_NONE)
		{
			Games[Old] = A.Game;
			SeenAt[Old] = Now;
		}
		else if (Games.Num() < 50)
		{
			Games.Add(A.Game);
			SeenAt.Add(Now);
		}
	}
	for (int32 i = Games.Num() - 1; i >= 0 && State == EState::Browsing; --i)
	{
		if (Now - SeenAt[i] > WifiRules::ForgetSeconds)
		{
			Games.RemoveAt(i);
			SeenAt.RemoveAt(i);
		}
	}
	if (State == EState::Finding && Now - Since > WifiRules::FindSeconds)
	{
		Fail(TEXT("There is no game with that code on this Wi-Fi"));
		return false;
	}
	return true;
}
