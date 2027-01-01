#include "Net/LocalUdp.h"

#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

namespace LocalUdpLocal
{
	constexpr uint32 Loopback = 0x7F000001; // 127.0.0.1
}

bool FLocalUdp::Open()
{
	Close();
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!Sockets)
	{
		return false;
	}
	const TSharedRef<FInternetAddr> Addr = Sockets->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	Addr->SetIp(LocalUdpLocal::Loopback);
	Addr->SetPort(0);
	Socket = Sockets->CreateSocket(NAME_DGram, TEXT("InternetPlay"), Addr->GetProtocolType());
	if (!Socket)
	{
		return false;
	}
	int32 Got = 0;
	Socket->SetReceiveBufferSize(256 * 1024, Got);
	Socket->SetSendBufferSize(256 * 1024, Got);
	if (!Socket->SetNonBlocking(true) || !Socket->Bind(*Addr))
	{
		Close();
		return false;
	}
	Port = Socket->GetPortNo();
	return Port > 0;
}

void FLocalUdp::Close()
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
	Port = 0;
}

bool FLocalUdp::Send(int32 ToPort, const uint8* Data, int32 Size)
{
	if (!Socket || ToPort <= 0 || Size <= 0)
	{
		return false;
	}
	const TSharedRef<FInternetAddr> To = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	To->SetIp(LocalUdpLocal::Loopback);
	To->SetPort(ToPort);
	int32 Sent = 0;
	return Socket->SendTo(Data, Size, Sent, *To) && Sent == Size;
}

int32 FLocalUdp::Receive(uint8* Data, int32 MaxSize, int32& OutFromPort)
{
	uint32 Pending = 0;
	if (!Socket || !Socket->HasPendingData(Pending))
	{
		return 0;
	}
	const TSharedRef<FInternetAddr> From = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	int32 Size = 0;
	if (!Socket->RecvFrom(Data, MaxSize, Size, *From))
	{
		return 0;
	}
	OutFromPort = From->GetPort();
	return Size;
}
