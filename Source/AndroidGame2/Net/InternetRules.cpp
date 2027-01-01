#include "Net/InternetRules.h"

FString InternetRules::MakeCode(FRandomStream& Rng)
{
	FString Code;
	for (int32 i = 0; i < CodeDigits; ++i)
	{
		Code.AppendChar(TCHAR(TEXT('0') + Rng.RandRange(0, 9)));
	}
	return Code;
}

FString InternetRules::Normalise(const FString& Typed)
{
	FString Code;
	for (const TCHAR Ch : Typed)
	{
		if (FChar::IsDigit(Ch))
		{
			Code.AppendChar(Ch);
		}
		else if (!FChar::IsWhitespace(Ch) && Ch != TEXT('-'))
		{
			return FString();
		}
	}
	return Code.Len() == CodeDigits ? Code : FString();
}

FString InternetRules::Shown(const FString& Code)
{
	return Code.Len() == CodeDigits ? Code.Left(CodeDigits / 2) + TEXT(" ") + Code.Mid(CodeDigits / 2) : Code;
}

FString InternetRules::RoomId(const FString& Code)
{
	return FString::Printf(TEXT("GUNS%d-%s"), Protocol, *Code);
}
