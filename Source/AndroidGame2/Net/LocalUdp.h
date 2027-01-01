#pragma once

#include "CoreMinimal.h"

class FSocket;

/**
 * A UDP socket only this phone can reach (127.0.0.1): one end of the tunnel between Unreal's own networking and
 * FInternetPlay. Unreal thinks it plays with somebody on the same phone.
 */
class FLocalUdp
{
public:
	~FLocalUdp() { Close(); }
	bool Open();
	void Close();
	/** Its port (0 = not open). */
	int32 GetPort() const { return Port; }
	bool Send(int32 ToPort, const uint8* Data, int32 Size);
	/** The next waiting packet: its size (0 = none) and who sent it. */
	int32 Receive(uint8* Data, int32 MaxSize, int32& OutFromPort);

private:
	FSocket* Socket = nullptr;
	int32 Port = 0;
};
