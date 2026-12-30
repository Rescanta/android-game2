#include "Audio/MusicRules.h"

#include "Misc/Paths.h"

namespace
{
	uint16 ReadU16LE(const uint8* P)
	{
		return uint16(P[0]) | (uint16(P[1]) << 8);
	}

	uint32 ReadU32LE(const uint8* P)
	{
		return uint32(P[0]) | (uint32(P[1]) << 8) | (uint32(P[2]) << 16) | (uint32(P[3]) << 24);
	}
}

bool FWavInfo::IsValid() const
{
	return SampleRate >= 8000 && SampleRate <= 192000
		&& (NumChannels == 1 || NumChannels == 2)
		&& BitsPerSample == 16
		&& DataOffset >= 44
		&& DataSize >= int64(FrameBytes());
}

float FWavInfo::DurationSeconds() const
{
	if (!IsValid())
	{
		return 0.f;
	}
	return float(double(DataSize) / double(int64(SampleRate) * int64(FrameBytes())));
}

bool MusicRules::IsLowHealth(const FMusicStateInput& Input)
{
	if (Input.Mode != EMusicMode::Lake && Input.Mode != EMusicMode::Castle && Input.Mode != EMusicMode::Labyrinth)
	{
		return false;
	}
	if (!Input.bPlaying || !Input.bPlayerAlive)
	{
		return false;
	}
	if (Input.PlayerMaxHealth <= 0.f || Input.PlayerHealth <= 0.f)
	{
		return false;
	}
	return (Input.PlayerHealth / Input.PlayerMaxHealth) < IntenseHealthFraction;
}

bool MusicRules::IsIntense(const FMusicStateInput& Input)
{
	return Input.RemainingEnemies > 0 && IsLowHealth(Input);
}

EMusicTrack MusicRules::SelectTrack(const FMusicStateInput& Input)
{
	if (Input.bHasCustomMusic)
	{
		return EMusicTrack::Custom;
	}
	if (Input.bInMenu)
	{
		return EMusicTrack::Menu;
	}
	const bool bIntense = IsIntense(Input);
	switch (Input.Mode)
	{
	case EMusicMode::Castle:
		if (Input.bBossActive)
		{
			return EMusicTrack::BossCastle;
		}
		return bIntense ? EMusicTrack::CastleIntense : EMusicTrack::Castle;
	case EMusicMode::GrandCastle: return EMusicTrack::GrandCastle;
	case EMusicMode::Fog:         return EMusicTrack::Fog;
	case EMusicMode::Ruins:       return EMusicTrack::Ruins;
	case EMusicMode::Nothingness: return EMusicTrack::Nothingness;
	case EMusicMode::Labyrinth:   return Input.bBossActive ? EMusicTrack::BossCastle : EMusicTrack::Labyrinth; // (the brute with the axe)
	default:
		if (Input.bInBriefing)
		{
			return EMusicTrack::LakeBriefing;
		}
		if (Input.bBossActive)
		{
			return EMusicTrack::BossLake;
		}
		if (Input.Day >= LakeLateFromDay)
		{
			return EMusicTrack::LakeLate;
		}
		return bIntense ? EMusicTrack::LakeIntense : EMusicTrack::Lake;
	}
}

const TCHAR* MusicRules::AssetPath(EMusicTrack Track)
{
	switch (Track)
	{
	case EMusicTrack::Menu:          return TEXT("/Game/Audio/S_Music_Menu.S_Music_Menu");
	case EMusicTrack::Lake:          return TEXT("/Game/Audio/S_Music_Lake.S_Music_Lake");
	case EMusicTrack::LakeIntense:   return TEXT("/Game/Audio/S_Music_Lake_Intense.S_Music_Lake_Intense");
	case EMusicTrack::LakeBriefing:  return TEXT("/Game/Audio/S_Music_Lake_Briefing.S_Music_Lake_Briefing");
	case EMusicTrack::LakeLate:      return TEXT("/Game/Audio/S_Lake_Late.S_Lake_Late");
	case EMusicTrack::BossLake:      return TEXT("/Game/Audio/S_Boss_Lake.S_Boss_Lake");
	case EMusicTrack::Castle:        return TEXT("/Game/Audio/S_Music_Castle.S_Music_Castle");
	case EMusicTrack::CastleIntense: return TEXT("/Game/Audio/S_Music_Castle_Intense.S_Music_Castle_Intense");
	case EMusicTrack::BossCastle:    return TEXT("/Game/Audio/S_Boss_Castle.S_Boss_Castle");
	case EMusicTrack::GrandCastle:   return TEXT("/Game/Audio/S_Music_GrandCastle.S_Music_GrandCastle");
	case EMusicTrack::Fog:           return TEXT("/Game/Audio/S_Music_Fog.S_Music_Fog");
	case EMusicTrack::Ruins:         return TEXT("/Game/Audio/S_Music_Ruins.S_Music_Ruins");
	case EMusicTrack::Nothingness:   return TEXT("/Game/Audio/S_Music_Nothingness.S_Music_Nothingness");
	case EMusicTrack::Labyrinth:     return TEXT("/Game/Audio/S_Music_Labyrinth.S_Music_Labyrinth");
	default:                         return TEXT("");
	}
}

FString MusicRules::FormatDisplayName(const FString& RawName, int32 MaxChars)
{
	FString Clean = FPaths::GetCleanFilename(RawName).TrimStartAndEnd();
	if (Clean.IsEmpty())
	{
		return TEXT("Custom Music");
	}
	const int32 Limit = FMath::Max(6, MaxChars);
	if (Clean.Len() <= Limit)
	{
		return Clean;
	}
	return Clean.Left(Limit - 3) + TEXT("...");
}

bool MusicRules::ParseWavHeader(const uint8* Bytes, int64 BufferSize, FWavInfo& OutInfo, int64 TotalFileSize)
{
	OutInfo = FWavInfo();
	if (!Bytes || BufferSize < 44)
	{
		return false;
	}
	const int64 EffectiveTotal = TotalFileSize >= 0 ? TotalFileSize : BufferSize;
	if (FMemory::Memcmp(Bytes, "RIFF", 4) != 0 || FMemory::Memcmp(Bytes + 8, "WAVE", 4) != 0)
	{
		return false;
	}

	bool bFoundFmt = false;
	bool bFoundData = false;
	int64 Pos = 12;
	while (Pos + 8 <= BufferSize)
	{
		const uint8* ChunkId = Bytes + Pos;
		const uint32 ChunkSize = ReadU32LE(Bytes + Pos + 4);
		const int64 PayloadPos = Pos + 8;

		if (FMemory::Memcmp(ChunkId, "fmt ", 4) == 0)
		{
			if (ChunkSize < 16 || PayloadPos + 16 > BufferSize)
			{
				return false;
			}
			const uint16 AudioFormat = ReadU16LE(Bytes + PayloadPos);
			const uint16 Channels = ReadU16LE(Bytes + PayloadPos + 2);
			const uint32 SampleRate = ReadU32LE(Bytes + PayloadPos + 4);
			const uint16 BitsPerSample = ReadU16LE(Bytes + PayloadPos + 14);
			if (AudioFormat != 1)
			{
				return false;
			}
			OutInfo.NumChannels = int32(Channels);
			OutInfo.SampleRate = int32(SampleRate);
			OutInfo.BitsPerSample = int32(BitsPerSample);
			bFoundFmt = true;
		}
		else if (FMemory::Memcmp(ChunkId, "data", 4) == 0)
		{
			OutInfo.DataOffset = PayloadPos;
			const int64 Available = FMath::Max<int64>(0, EffectiveTotal - PayloadPos);
			OutInfo.DataSize = FMath::Min<int64>(int64(ChunkSize), Available);
			bFoundData = true;
			break;
		}

		// RIFF chunks are word-aligned (padded to even byte count).
		const int64 Advance = int64(ChunkSize) + (ChunkSize & 1u);
		if (Advance < 0 || PayloadPos + Advance > BufferSize)
		{
			break;
		}
		Pos = PayloadPos + Advance;
	}

	if (!bFoundFmt || !bFoundData)
	{
		return false;
	}
	// Align DataSize to complete sample frames.
	const int32 Frame = OutInfo.FrameBytes();
	OutInfo.DataSize -= (OutInfo.DataSize % Frame);
	return OutInfo.IsValid();
}

void MusicRules::ReadLoopingPcm(const uint8* Data, int64 DataSize, int64& InOutCursor, int64 WantBytes, TArray<uint8>& OutBytes)
{
	OutBytes.Reset();
	if (!Data || DataSize <= 0 || WantBytes <= 0)
	{
		return;
	}
	OutBytes.SetNumUninitialized(int32(WantBytes));
	int64 Cursor = ((InOutCursor % DataSize) + DataSize) % DataSize;
	int64 Written = 0;
	while (Written < WantBytes)
	{
		const int64 Chunk = FMath::Min(WantBytes - Written, DataSize - Cursor);
		FMemory::Memcpy(OutBytes.GetData() + Written, Data + Cursor, size_t(Chunk));
		Written += Chunk;
		Cursor += Chunk;
		if (Cursor >= DataSize)
		{
			Cursor = 0;
		}
	}
	InOutCursor = Cursor;
}
