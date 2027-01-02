#include "Game/CharacterLook.h"

#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* CharacterSection = TEXT("/Script/AndroidGame2.CharacterLook");
	/** 2 = colours are numbers in the palette of 20 x 20 (before: 12 named ones). */
	constexpr int32 SaveFormat = 2;
	constexpr uint64 PackValidBit = 1ULL << 63;

	template <typename T>
	T SanitizeField(int32 Value, int32 Count, T Fallback)
	{
		return Value >= 0 && Value < Count ? T(Value) : Fallback;
	}

	// The first version's colours, only to carry its saves over.
	const FColor OldCloth[] = { { 232, 108, 24 }, { 46, 66, 118 }, { 196, 38, 42 }, { 48, 122, 64 }, { 54, 58, 64 }, { 196, 170, 126 },
		{ 42, 112, 214 }, { 228, 230, 232 }, { 226, 178, 34 }, { 122, 58, 168 }, { 36, 152, 156 }, { 124, 34, 48 } };
	/** Nine natural skin tones (the palette's second row runs through them), three made-up ones. */
	const FColor OldSkin[] = { { 246, 218, 198 }, { 238, 198, 168 }, { 226, 174, 138 }, { 210, 156, 114 }, { 188, 136, 94 }, { 166, 110, 72 },
		{ 138, 86, 54 }, { 106, 64, 40 }, { 74, 44, 28 }, { 114, 162, 82 }, { 132, 188, 224 }, { 186, 54, 46 } };
	const FColor OldHelmet[] = { { 86, 108, 62 }, { 48, 52, 58 }, { 194, 168, 122 }, { 44, 74, 132 }, { 194, 38, 38 }, { 234, 194, 28 },
		{ 232, 234, 236 }, { 164, 172, 184 }, { 232, 112, 24 }, { 44, 118, 62 }, { 122, 58, 172 }, { 218, 172, 52 } };
	const FColor OldWeapon[] = { { 0, 0, 0 }, { 42, 44, 48 }, { 234, 236, 240 }, { 92, 118, 66 }, { 202, 172, 118 }, { 208, 38, 36 },
		{ 42, 118, 224 }, { 238, 186, 46 }, { 62, 206, 72 }, { 238, 114, 24 }, { 142, 62, 198 }, { 232, 72, 154 } };
	constexpr int32 NumNaturalSkins = 9;
	constexpr int32 SkinRow = 1;
}

const TCHAR* FCharacterLook::ConfigSection()
{
	return CharacterSection;
}

FCharacterLook FCharacterLook::Default()
{
	// T-shirt in orange (the partner is easy to see), navy trousers, peach skin, olive combat helmet, no mask, weapon as it is.
	static const FCharacterLook Look = FromFirstVersion(0, 0, 1, 2, 0, 0, 0, 0, 0);
	return Look;
}

FCharacterLook FCharacterLook::FromFirstVersion(int32 InOutfit, int32 Top, int32 Trousers, int32 Skin, int32 InFace, int32 InMask, int32 InHelmet, int32 InHelmetColor, int32 InWeaponColor)
{
	auto Number = [](int32 Value, int32 Count, int32 Fallback) { return Value >= 0 && Value < Count ? Value : Fallback; };
	FCharacterLook L;
	L.Outfit = uint8(Number(InOutfit, NumOutfits, 0));
	L.TopColor = uint16(NearestColor(OldCloth[Number(Top, UE_ARRAY_COUNT(OldCloth), 0)]));
	L.TrousersColor = uint16(NearestColor(OldCloth[Number(Trousers, UE_ARRAY_COUNT(OldCloth), 1)]));
	L.SkinColor = uint16(NearestColor(OldSkin[Number(Skin, UE_ARRAY_COUNT(OldSkin), 2)]));
	const int32 OldFace = Number(InFace, NumFaces + 1, 0);
	L.Face = uint8(OldFace == 3 ? 0 : OldFace > 3 ? OldFace - 1 : OldFace);
	L.Mask = uint8(Number(InMask, NumMasks, 0));
	L.Helmet = uint8(Number(InHelmet, NumHelmets, 0));
	L.HelmetColor = uint16(NearestColor(OldHelmet[Number(InHelmetColor, UE_ARRAY_COUNT(OldHelmet), 0)]));
	const int32 Weapon = Number(InWeaponColor, UE_ARRAY_COUNT(OldWeapon), 0);
	L.WeaponColor = uint16(Weapon == 0 ? 0 : NearestColor(OldWeapon[Weapon]) + 1);
	return L;
}

FCharacterLook FCharacterLook::Random(FRandomStream& Rng)
{
	FCharacterLook L;
	L.Outfit = uint8(Rng.RandRange(0, NumOutfits - 1));
	L.TopColor = uint16(Rng.RandRange(0, NumColors - 1));
	L.TrousersColor = uint16(Rng.RandRange(0, NumColors - 1));
	// Mostly a natural skin, now and then any colour at all.
	L.SkinColor = uint16(Rng.FRand() < 0.75f ? SkinRow * PaletteCols + Rng.RandRange(0, PaletteCols - 1) : Rng.RandRange(0, NumColors - 1));
	L.Face = uint8(Rng.RandRange(0, NumFaces - 1));
	L.Mask = uint8(Rng.RandRange(0, NumMasks - 1));
	L.Helmet = uint8(Rng.RandRange(0, NumHelmets - 1));
	L.HelmetColor = uint16(Rng.RandRange(0, NumColors - 1));
	L.WeaponColor = uint16(Rng.FRand() < 0.1f ? 0 : Rng.RandRange(1, NumWeaponColors - 1));
	return L;
}

void FCharacterLook::Sanitize()
{
	const FCharacterLook Def = Default();
	Outfit = SanitizeField(Outfit, NumOutfits, Def.Outfit);
	TopColor = SanitizeField(TopColor, NumColors, Def.TopColor);
	TrousersColor = SanitizeField(TrousersColor, NumColors, Def.TrousersColor);
	SkinColor = SanitizeField(SkinColor, NumColors, Def.SkinColor);
	Face = SanitizeField(Face, NumFaces, Def.Face);
	Mask = SanitizeField(Mask, NumMasks, Def.Mask);
	Helmet = SanitizeField(Helmet, NumHelmets, Def.Helmet);
	HelmetColor = SanitizeField(HelmetColor, NumColors, Def.HelmetColor);
	WeaponColor = SanitizeField(WeaponColor, NumWeaponColors, Def.WeaponColor);
}

bool FCharacterLook::IsValid() const
{
	return Outfit < NumOutfits && TopColor < NumColors && TrousersColor < NumColors
		&& SkinColor < NumColors && Face < NumFaces && Mask < NumMasks
		&& Helmet < NumHelmets && HelmetColor < NumColors && WeaponColor < NumWeaponColors;
}

uint64 FCharacterLook::Pack() const
{
	FCharacterLook C = *this;
	C.Sanitize();
	uint64 Bits = PackValidBit;
	Bits |= uint64(C.Outfit & 0x0F) << 0;
	Bits |= uint64(C.TopColor & 0x1FF) << 4;
	Bits |= uint64(C.TrousersColor & 0x1FF) << 13;
	Bits |= uint64(C.SkinColor & 0x1FF) << 22;
	Bits |= uint64(C.Face & 0x0F) << 31;
	Bits |= uint64(C.Mask & 0x0F) << 35;
	Bits |= uint64(C.Helmet & 0x0F) << 39;
	Bits |= uint64(C.HelmetColor & 0x1FF) << 43;
	Bits |= uint64(C.WeaponColor & 0x1FF) << 52;
	return Bits;
}

FCharacterLook FCharacterLook::Unpack(uint64 Packed)
{
	if ((Packed & PackValidBit) == 0)
	{
		return Default();
	}
	FCharacterLook L;
	L.Outfit = uint8((Packed >> 0) & 0x0F);
	L.TopColor = uint16((Packed >> 4) & 0x1FF);
	L.TrousersColor = uint16((Packed >> 13) & 0x1FF);
	L.SkinColor = uint16((Packed >> 22) & 0x1FF);
	L.Face = uint8((Packed >> 31) & 0x0F);
	L.Mask = uint8((Packed >> 35) & 0x0F);
	L.Helmet = uint8((Packed >> 39) & 0x0F);
	L.HelmetColor = uint16((Packed >> 43) & 0x1FF);
	L.WeaponColor = uint16((Packed >> 52) & 0x1FF);
	L.Sanitize();
	return L;
}

bool FCharacterLook::ParseString(const FString& Text, FCharacterLook& Out)
{
	TArray<FString> Parts;
	Text.TrimStartAndEnd().ParseIntoArray(Parts, TEXT(","), false);
	if (Parts.Num() != 9)
	{
		return false;
	}
	int32 Vals[9];
	for (int32 i = 0; i < 9; ++i)
	{
		const FString P = Parts[i].TrimStartAndEnd();
		if (P.IsEmpty() || !P.IsNumeric())
		{
			return false;
		}
		Vals[i] = FCString::Atoi(*P);
	}
	const FCharacterLook Def = Default();
	Out.Outfit = SanitizeField(Vals[0], NumOutfits, Def.Outfit);
	Out.TopColor = SanitizeField(Vals[1], NumColors, Def.TopColor);
	Out.TrousersColor = SanitizeField(Vals[2], NumColors, Def.TrousersColor);
	Out.SkinColor = SanitizeField(Vals[3], NumColors, Def.SkinColor);
	Out.Face = SanitizeField(Vals[4], NumFaces, Def.Face);
	Out.Mask = SanitizeField(Vals[5], NumMasks, Def.Mask);
	Out.Helmet = SanitizeField(Vals[6], NumHelmets, Def.Helmet);
	Out.HelmetColor = SanitizeField(Vals[7], NumColors, Def.HelmetColor);
	Out.WeaponColor = SanitizeField(Vals[8], NumWeaponColors, Def.WeaponColor);
	return true;
}

FString FCharacterLook::ToCompactString() const
{
	return FString::Printf(TEXT("%u,%u,%u,%u,%u,%u,%u,%u,%u"),
		Outfit, TopColor, TrousersColor, SkinColor, Face, Mask, Helmet, HelmetColor, WeaponColor);
}

FString FCharacterLook::Describe() const
{
	FCharacterLook C = *this;
	C.Sanitize();
	return FString::Printf(TEXT("%s [top=%s, trousers=%s] skin=%s face=%s mask=%s helmet=%s(%s) weapon=%s"),
		OutfitName(C.Outfit), *PaletteColor(C.TopColor).ToHex().Left(6), *PaletteColor(C.TrousersColor).ToHex().Left(6),
		*PaletteColor(C.SkinColor).ToHex().Left(6), FaceName(C.Face), MaskName(C.Mask),
		HelmetName(C.Helmet), *PaletteColor(C.HelmetColor).ToHex().Left(6), C.WeaponColor == 0 ? TEXT("original") : *PaletteColor(C.WeaponColor - 1).ToHex().Left(6));
}

const TCHAR* FCharacterLook::OutfitName(int32 Index)
{
	static const TCHAR* const Names[NumOutfits] = {
		TEXT("T-SHIRT"),
		TEXT("HOODIE"),
		TEXT("ARMY VEST"),
		TEXT("TRACKSUIT"),
		TEXT("OVERALLS"),
	};
	return Names[Index >= 0 && Index < NumOutfits ? Index : 0];
}

const TCHAR* FCharacterLook::FaceName(int32 Index)
{
	static const TCHAR* const Names[NumFaces] = {
		TEXT("CLASSIC"),
		TEXT("BEARDED"),
		TEXT("SCARRED"),
		TEXT("WARPAINT"),
		TEXT("MOUSTACHE"),
		TEXT("FRECKLES"),
		TEXT("FIERCE"),
	};
	return Names[Index >= 0 && Index < NumFaces ? Index : 0];
}

const TCHAR* FCharacterLook::MaskName(int32 Index)
{
	static const TCHAR* const Names[NumMasks] = {
		TEXT("NONE"),
		TEXT("BALACLAVA"),
		TEXT("GAS MASK"),
		TEXT("HOCKEY"),
		TEXT("BANDANA"),
		TEXT("SKI GOGGLES"),
		TEXT("CYBER VISOR"),
		TEXT("WELDING MASK"),
	};
	return Names[Index >= 0 && Index < NumMasks ? Index : 0];
}

const TCHAR* FCharacterLook::HelmetName(int32 Index)
{
	static const TCHAR* const Names[NumHelmets] = {
		TEXT("COMBAT"),
		TEXT("TACTICAL"),
		TEXT("MOTORCYCLE"),
		TEXT("HARD HAT"),
		TEXT("KNIGHT"),
	};
	return Names[Index >= 0 && Index < NumHelmets ? Index : 0];
}

const TCHAR* FCharacterLook::TabName(ECharacterTab Tab)
{
	static const TCHAR* const Names[int32(ECharacterTab::Count)] = {
		TEXT("OUTFIT"),
		TEXT("SKIN"),
		TEXT("FACE"),
		TEXT("MASK"),
		TEXT("HELMET"),
		TEXT("WEAPON"),
	};
	const int32 I = int32(Tab);
	return Names[I >= 0 && I < int32(ECharacterTab::Count) ? I : 0];
}

FColor FCharacterLook::PaletteColor(int32 Index)
{
	static const TArray<FColor> Palette = []
	{
		TArray<FColor> P;
		P.Reserve(NumColors);
		auto Hue = [](int32 Col, float Saturation, float Value)
		{
			return FLinearColor(Col * 360.f / PaletteCols, Saturation, Value).HSVToLinearRGB().ToFColor(false);
		};
		for (int32 Row = 0; Row < PaletteRows; ++Row)
		{
			for (int32 Col = 0; Col < PaletteCols; ++Col)
			{
				const float Along = float(Col) / (PaletteCols - 1);
				if (Row == 0)
				{
					const uint8 Grey = uint8(FMath::RoundToInt(FMath::Lerp(14.f, 250.f, Along)));
					P.Add(FColor(Grey, Grey, Grey));
				}
				else if (Row == SkinRow)
				{
					const float At = Along * (NumNaturalSkins - 1);
					const int32 i = FMath::Min(int32(At), NumNaturalSkins - 2);
					auto Mix = [&](uint8 A, uint8 B) { return uint8(FMath::RoundToInt(FMath::Lerp(float(A), float(B), At - i))); };
					const FColor& A = OldSkin[i];
					const FColor& B = OldSkin[i + 1];
					P.Add(FColor(Mix(A.R, B.R), Mix(A.G, B.G), Mix(A.B, B.B)));
				}
				else if (Row <= 7)
				{
					P.Add(Hue(Col, FMath::Lerp(0.2f, 1.f, (Row - 2) / 5.f), 1.f)); // pale .. full
				}
				else if (Row <= 13)
				{
					P.Add(Hue(Col, 1.f, FMath::Lerp(0.86f, 0.22f, (Row - 8) / 5.f))); // .. dark
				}
				else
				{
					P.Add(Hue(Col, 0.5f, FMath::Lerp(0.88f, 0.24f, (Row - 14) / 5.f))); // muted
				}
			}
		}
		return P;
	}();
	return Palette[Palette.IsValidIndex(Index) ? Index : 0];
}

int32 FCharacterLook::NearestColor(const FColor& To)
{
	int32 Best = 0, BestOff = MAX_int32;
	for (int32 i = 0; i < NumColors; ++i)
	{
		const FColor C = PaletteColor(i);
		const int32 Off = FMath::Square(int32(C.R) - To.R) + FMath::Square(int32(C.G) - To.G) + FMath::Square(int32(C.B) - To.B);
		if (Off < BestOff)
		{
			BestOff = Off;
			Best = i;
		}
	}
	return Best;
}

FCharacterLook::FWeaponPaletteEntry FCharacterLook::WeaponPalette(int32 Index)
{
	// (0 = ORIGINAL never comes here: those weapons keep their own materials.) Grip and stock: dark, with a touch of the colour.
	const FLinearColor Body = PaletteLinear(FMath::Max(Index, 1) - 1);
	return { Body, FMath::Lerp(FLinearColor(0.045f, 0.045f, 0.052f), Body, 0.08f), 0.4f, 0.38f };
}

EWeapon FCharacterLook::PreviewWeapon(int32 Index)
{
	static const EWeapon Weapons[NumPreviewWeapons] = {
		EWeapon::Pistol,
		EWeapon::Shotgun,
		EWeapon::WallGun,
		EWeapon::Knife,
	};
	return Weapons[Index >= 0 && Index < NumPreviewWeapons ? Index : 0];
}

FLinearColor FCharacterLook::SwatchUI(const FColor& C)
{
	// Convert sRGB FColor -> linear so UE Canvas gamma-encodes it back to the EXACT same colour as the 3D clothes!
	return FLinearColor(C);
}

FCharacterLook FCharacterLook::LoadFromConfig(const FString& IniFilename)
{
	FCharacterLook L = Default();
	if (IniFilename.IsEmpty())
	{
		return L;
	}
	const bool bGame = IniFilename == GGameUserSettingsIni;
	if (bGame && !GConfig)
	{
		return L;
	}
	FConfigFile File;
	if (!bGame)
	{
		File.Read(IniFilename);
	}
	// The number under Key; -1 if there is none (or something else).
	auto Number = [&](const TCHAR* Key)
	{
		FString Str;
		const bool bThere = bGame ? GConfig->GetString(CharacterSection, Key, Str, GGameUserSettingsIni) : File.GetString(CharacterSection, Key, Str);
		Str.TrimStartAndEndInline();
		return bThere && !Str.IsEmpty() && Str.IsNumeric() ? FCString::Atoi(*Str) : -1;
	};
	if (Number(TEXT("Format")) < SaveFormat)
	{
		return FromFirstVersion(Number(TEXT("Outfit")), Number(TEXT("TopColor")), Number(TEXT("TrousersColor")), Number(TEXT("SkinColor")), Number(TEXT("Face")),
			Number(TEXT("Mask")), Number(TEXT("Helmet")), Number(TEXT("HelmetColor")), Number(TEXT("WeaponColor")));
	}
	L.Outfit = SanitizeField(Number(TEXT("Outfit")), NumOutfits, L.Outfit);
	L.TopColor = SanitizeField(Number(TEXT("TopColor")), NumColors, L.TopColor);
	L.TrousersColor = SanitizeField(Number(TEXT("TrousersColor")), NumColors, L.TrousersColor);
	L.SkinColor = SanitizeField(Number(TEXT("SkinColor")), NumColors, L.SkinColor);
	L.Face = SanitizeField(Number(TEXT("Face")), NumFaces, L.Face);
	L.Mask = SanitizeField(Number(TEXT("Mask")), NumMasks, L.Mask);
	L.Helmet = SanitizeField(Number(TEXT("Helmet")), NumHelmets, L.Helmet);
	L.HelmetColor = SanitizeField(Number(TEXT("HelmetColor")), NumColors, L.HelmetColor);
	L.WeaponColor = SanitizeField(Number(TEXT("WeaponColor")), NumWeaponColors, L.WeaponColor);
	return L;
}

void FCharacterLook::SaveToConfig(const FString& IniFilename) const
{
	if (IniFilename.IsEmpty())
	{
		return;
	}
	FCharacterLook C = *this;
	C.Sanitize();
	if (IniFilename == GGameUserSettingsIni)
	{
		if (!GConfig)
		{
			return;
		}
		GConfig->SetInt(CharacterSection, TEXT("Format"), SaveFormat, GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("Outfit"), int32(C.Outfit), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("TopColor"), int32(C.TopColor), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("TrousersColor"), int32(C.TrousersColor), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("SkinColor"), int32(C.SkinColor), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("Face"), int32(C.Face), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("Mask"), int32(C.Mask), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("Helmet"), int32(C.Helmet), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("HelmetColor"), int32(C.HelmetColor), GGameUserSettingsIni);
		GConfig->SetInt(CharacterSection, TEXT("WeaponColor"), int32(C.WeaponColor), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
		return;
	}
	FConfigFile File;
	File.Read(IniFilename);
	File.SetString(CharacterSection, TEXT("Format"), *FString::FromInt(SaveFormat));
	File.SetString(CharacterSection, TEXT("Outfit"), *FString::FromInt(C.Outfit));
	File.SetString(CharacterSection, TEXT("TopColor"), *FString::FromInt(C.TopColor));
	File.SetString(CharacterSection, TEXT("TrousersColor"), *FString::FromInt(C.TrousersColor));
	File.SetString(CharacterSection, TEXT("SkinColor"), *FString::FromInt(C.SkinColor));
	File.SetString(CharacterSection, TEXT("Face"), *FString::FromInt(C.Face));
	File.SetString(CharacterSection, TEXT("Mask"), *FString::FromInt(C.Mask));
	File.SetString(CharacterSection, TEXT("Helmet"), *FString::FromInt(C.Helmet));
	File.SetString(CharacterSection, TEXT("HelmetColor"), *FString::FromInt(C.HelmetColor));
	File.SetString(CharacterSection, TEXT("WeaponColor"), *FString::FromInt(C.WeaponColor));
	File.Write(IniFilename);
}

FCharacterLook& FCharacterLook::Get()
{
	static FCharacterLook Cached;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		Cached = LoadFromConfig(GGameUserSettingsIni);
	}
	return Cached;
}

void FCharacterLook::Save() const
{
	SaveToConfig(GGameUserSettingsIni);
}

FCharacterLook FCharacterLook::LoadForPlay()
{
	if (FString Arg; FParse::Value(FCommandLine::Get(), TEXT("charlook="), Arg, /*bShouldStopOnSeparator=*/false))
	{
		FCharacterLook Parsed;
		if (ParseString(Arg, Parsed))
		{
			return Parsed;
		}
	}
	return Get();
}

// ------------------------------------------------------------------ Page Layout (plain C++, unit tested)

FCharacterPageLayout FCharacterPageLayout::Compute(float ViewportW, float ViewportH, float InSafeLeft, float InSafeRight)
{
	FCharacterPageLayout L;
	L.W = FMath::Max(ViewportW, 320.f);
	L.H = FMath::Max(ViewportH, 240.f);
	L.SafeLeft = FMath::Max(0.f, InSafeLeft);
	L.SafeRight = FMath::Max(0.f, InSafeRight);
	L.Scale = L.H / 1080.f;
	const float S = L.Scale;

	const float Pad = 24.f * S;
	const float LeftEdge = L.SafeLeft + Pad;
	const float RightEdge = L.W - L.SafeRight - Pad;
	const float UsableW = FMath::Max(RightEdge - LeftEdge, 600.f * S);

	// Left ~35% = big unobstructed 3D character drag-to-turn stage (title + drag hint sit cleanly above it);
	// right ~65% = customization controls panel + bottom bar [CLOSE UP / FULL BODY] [RANDOM] [BACK].
	const float Gap = 24.f * S;
	const float StageW = FMath::Clamp(UsableW * 0.35f, 460.f * S, 800.f * S);
	L.StageRect = FBox2D(FVector2D(LeftEdge, 108.f * S), FVector2D(LeftEdge + StageW, 1052.f * S));

	const float PanelX0 = LeftEdge + StageW + Gap;
	L.PanelRect = FBox2D(FVector2D(PanelX0, 24.f * S), FVector2D(RightEdge, 1052.f * S));

	// Bottom bar inside PanelRect: [CLOSE UP / FULL BODY] [RANDOM] [BACK] — never overlaps the 3D figure!
	const float BotGap = 14.f * S;
	const float PanelW = L.PanelRect.GetSize().X;
	const float ZoomW = (PanelW - 2.f * BotGap) * 0.31f;
	const float RandW = (PanelW - 2.f * BotGap) * 0.31f;
	L.ZoomButton = FBox2D(FVector2D(PanelX0, 956.f * S), FVector2D(PanelX0 + ZoomW, 1052.f * S));
	L.RandomButton = FBox2D(FVector2D(PanelX0 + ZoomW + BotGap, 956.f * S), FVector2D(PanelX0 + ZoomW + BotGap + RandW, 1052.f * S));
	L.BackButton = FBox2D(FVector2D(PanelX0 + ZoomW + RandW + 2.f * BotGap, 956.f * S), FVector2D(RightEdge, 1052.f * S));
	return L;
}

float FCharacterPageLayout::StageCenterXUnits() const
{
	return Scale > 0.f ? StageRect.GetCenter().X / Scale : 400.f;
}

FBox2D FCharacterPageLayout::GridCell(float TopUnits, int32 Cols, int32 Row, int32 Col, int32 ItemsInRow, float CellHUnits, float GapXUnits, float GapYUnits) const
{
	const float S = Scale;
	const float X0 = PanelRect.Min.X;
	const float TotalW = PanelRect.GetSize().X;
	const float GX = GapXUnits * S;
	const float GY = GapYUnits * S;
	const float CellW = (TotalW - (Cols - 1) * GX) / float(FMath::Max(Cols, 1));
	const float RowW = ItemsInRow * CellW + FMath::Max(0, ItemsInRow - 1) * GX;
	const float RowX0 = X0 + (TotalW - RowW) * 0.5f;
	const float X = RowX0 + Col * (CellW + GX);
	const float Y = TopUnits * S + Row * (CellHUnits * S + GY);
	return FBox2D(FVector2D(X, Y), FVector2D(X + CellW, Y + CellHUnits * S));
}

FBox2D FCharacterPageLayout::TabRect(int32 TabIndex) const
{
	const int32 Count = int32(ECharacterTab::Count);
	const int32 C = FMath::Clamp(TabIndex, 0, Count - 1);
	return GridCell(24.f, Count, 0, C, Count, 96.f, 10.f, 0.f);
}

FBox2D FCharacterPageLayout::OutfitButton(int32 Index) const
{
	const int32 N = FCharacterLook::NumOutfits;
	return GridCell(174.f, N, 0, FMath::Clamp(Index, 0, N - 1), N, 96.f, 10.f, 0.f);
}

FBox2D FCharacterPageLayout::ClothButton(int32 Index) const
{
	return GridCell(286.f, 2, 0, FMath::Clamp(Index, 0, 1), 2, 96.f, 14.f, 0.f);
}

FBox2D FCharacterPageLayout::PaletteRect(ECharacterTab Tab) const
{
	float Top = 0.f;
	switch (Tab)
	{
	case ECharacterTab::Outfit: Top = 398.f; break;
	case ECharacterTab::Skin: Top = 196.f; break;
	case ECharacterTab::Helmet: Top = 324.f; break;
	case ECharacterTab::Weapon: Top = 398.f; break;
	default: return FBox2D(ForceInit);
	}
	return FBox2D(FVector2D(PanelRect.Min.X, Top * Scale), FVector2D(PanelRect.Max.X, 928.f * Scale));
}

FBox2D FCharacterPageLayout::PaletteCell(const FBox2D& Palette, int32 Index)
{
	const FVector2D Cell = Palette.GetSize() / FVector2D(FCharacterLook::PaletteCols, FCharacterLook::PaletteRows);
	const FVector2D Min = Palette.Min + Cell * FVector2D(Index % FCharacterLook::PaletteCols, Index / FCharacterLook::PaletteCols);
	return FBox2D(Min, Min + Cell);
}

int32 FCharacterPageLayout::PaletteIndexAt(const FBox2D& Palette, const FVector2D& Pos)
{
	if (!Palette.bIsValid || !Palette.IsInsideOrOn(Pos))
	{
		return INDEX_NONE;
	}
	const FVector2D At = (Pos - Palette.Min) / Palette.GetSize();
	const int32 Col = FMath::Min(int32(At.X * FCharacterLook::PaletteCols), FCharacterLook::PaletteCols - 1);
	const int32 Row = FMath::Min(int32(At.Y * FCharacterLook::PaletteRows), FCharacterLook::PaletteRows - 1);
	return Row * FCharacterLook::PaletteCols + Col;
}

FBox2D FCharacterPageLayout::FaceButton(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumFaces - 1);
	return GridCell(220.f, 4, I / 4, I % 4, FMath::Min(4, FCharacterLook::NumFaces - I / 4 * 4), 130.f, 14.f, 18.f);
}

FBox2D FCharacterPageLayout::MaskButton(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumMasks - 1);
	return GridCell(220.f, 4, I / 4, I % 4, 4, 130.f, 14.f, 18.f);
}

FBox2D FCharacterPageLayout::HelmetButton(int32 Index) const
{
	const int32 N = FCharacterLook::NumHelmets;
	return GridCell(174.f, N, 0, FMath::Clamp(Index, 0, N - 1), N, 96.f, 10.f, 0.f);
}

FBox2D FCharacterPageLayout::WeaponPreviewButton(int32 Index) const
{
	const int32 N = FCharacterLook::NumPreviewWeapons;
	return GridCell(174.f, N, 0, FMath::Clamp(Index, 0, N - 1), N, 96.f, 14.f, 0.f);
}

FBox2D FCharacterPageLayout::WeaponOriginalButton() const
{
	return GridCell(286.f, 2, 0, 0, 1, 96.f, 14.f, 0.f);
}

TArray<FBox2D> FCharacterPageLayout::AllButtonsOnTab(ECharacterTab Tab) const
{
	TArray<FBox2D> Out;
	Out.Add(ZoomButton);
	Out.Add(RandomButton);
	Out.Add(BackButton);
	for (int32 t = 0; t < int32(ECharacterTab::Count); ++t)
	{
		Out.Add(TabRect(t));
	}
	if (const FBox2D Palette = PaletteRect(Tab); Palette.bIsValid)
	{
		Out.Add(Palette);
	}
	switch (Tab)
	{
	case ECharacterTab::Outfit:
		for (int32 i = 0; i < FCharacterLook::NumOutfits; ++i) Out.Add(OutfitButton(i));
		for (int32 i = 0; i < 2; ++i) Out.Add(ClothButton(i));
		break;
	case ECharacterTab::Skin:
		break;
	case ECharacterTab::Face:
		for (int32 i = 0; i < FCharacterLook::NumFaces; ++i) Out.Add(FaceButton(i));
		break;
	case ECharacterTab::Mask:
		for (int32 i = 0; i < FCharacterLook::NumMasks; ++i) Out.Add(MaskButton(i));
		break;
	case ECharacterTab::Helmet:
		for (int32 i = 0; i < FCharacterLook::NumHelmets; ++i) Out.Add(HelmetButton(i));
		break;
	case ECharacterTab::Weapon:
		Out.Add(WeaponOriginalButton());
		for (int32 i = 0; i < FCharacterLook::NumPreviewWeapons; ++i) Out.Add(WeaponPreviewButton(i));
		break;
	default:
		break;
	}
	return Out;
}
