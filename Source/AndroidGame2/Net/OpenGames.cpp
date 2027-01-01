#include "Net/OpenGames.h"

#include "Game/BuildInfo.h"
#include "Net/InternetRules.h"

FString FOpenGame::OwnVersion()
{
	FString Tag = FBuildInfo::VersionTag(), Hash;
	return Tag.Split(TEXT(" "), &Hash, nullptr) ? Hash : Tag;
}

FString FOpenGame::ToText() const
{
	return FString::Printf(TEXT("%s|%d|%s"), MultiRules::Get(Map).Option, Wave, *Version);
}

bool FOpenGame::FromText(const FString& Text, FOpenGame& Out)
{
	TArray<FString> Parts;
	if (Text.Len() > 80 || Text.ParseIntoArray(Parts, TEXT("|"), false) != 3)
	{
		return false;
	}
	FOpenGame G;
	G.Map = MultiRules::FromOption(Parts[0]);
	if (!Parts[0].Equals(MultiRules::Get(G.Map).Option) || Parts[1].IsEmpty() || Parts[1].Len() > 5 || Parts[2].Len() > 16)
	{
		return false; // (a map this version doesn't have)
	}
	for (const TCHAR Ch : Parts[1])
	{
		if (!FChar::IsDigit(Ch))
		{
			return false;
		}
	}
	G.Wave = FCString::Atoi(*Parts[1]);
	G.Version = Parts[2];
	Out = G;
	return true;
}

FString FOpenGame::About() const
{
	return Wave <= 0 ? FString(TEXT("waiting for a player")) : Map == MultiRules::EMap::CastleDefence ? FString::Printf(TEXT("fighting alone, day %d"), Wave)
		: Map == MultiRules::EMap::Labyrinth ? FString::Printf(TEXT("alone in labyrinth %d"), Wave) : FString::Printf(TEXT("fighting alone, wave %d"), Wave);
}

namespace WifiRulesLocal
{
	FString Head(const TCHAR* Kind)
	{
		return FString::Printf(TEXT("GUNS%d%s"), InternetRules::Protocol, Kind);
	}
}

FString WifiRules::Ask(const FString& Code)
{
	return WifiRulesLocal::Head(TEXT("?")) + Code;
}

FString WifiRules::Answer(const FString& Question, const FHost& Host)
{
	const FString Head = WifiRulesLocal::Head(TEXT("?"));
	if (!Question.StartsWith(Head, ESearchCase::CaseSensitive) || Host.GamePort <= 0)
	{
		return FString();
	}
	const FString Code = Question.Mid(Head.Len());
	const bool bAnswer = Code.IsEmpty() ? Host.bPublic && Host.bFree : Code == Host.Code;
	return bAnswer ? FString::Printf(TEXT("%s%d|%d|%s"), *WifiRulesLocal::Head(TEXT("!")), Host.GamePort, Host.bFree ? 1 : 0, *Host.Game.ToText()) : FString();
}

bool WifiRules::ReadAnswer(const FString& Text, FAnswer& Out)
{
	const FString Head = WifiRulesLocal::Head(TEXT("!"));
	FString Port, Rest, Free, Game;
	if (!Text.StartsWith(Head, ESearchCase::CaseSensitive) || !Text.Mid(Head.Len()).Split(TEXT("|"), &Port, &Rest) || !Rest.Split(TEXT("|"), &Free, &Game))
	{
		return false;
	}
	FAnswer A;
	A.GamePort = Port.IsNumeric() ? FCString::Atoi(*Port) : 0;
	A.bFree = Free == TEXT("1");
	if (A.GamePort <= 0 || A.GamePort > 65535 || !FOpenGame::FromText(Game, A.Game))
	{
		return false;
	}
	Out = A;
	return true;
}

TArray<uint32> WifiRules::Neighbours(uint32 OwnIp)
{
	TArray<uint32> Out;
	const uint32 A = OwnIp >> 24, B = (OwnIp >> 16) & 255;
	if ((A == 192 && B == 168) || A == 10 || (A == 172 && B >= 16 && B < 32))
	{
		for (uint32 i = 1; i < 255; ++i)
		{
			Out.Add((OwnIp & 0xFFFFFF00u) | i);
		}
	}
	return Out;
}
