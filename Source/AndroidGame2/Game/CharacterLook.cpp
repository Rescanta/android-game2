#include "Game/CharacterLook.h"

#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* CharacterSection = TEXT("/Script/AndroidGame2.CharacterLook");
	constexpr uint64 PackValidBit = 1ULL << 60;

	uint8 SanitizeField(int32 Value, int32 Count, uint8 Fallback)
	{
		return Value >= 0 && Value < Count ? uint8(Value) : Fallback;
	}

	/** Convert an sRGB FColor into a calibrated linear material colour (slightly lifted darks so mobile shades stay crisp). */
	FLinearColor ToMatLinear(uint8 R, uint8 G, uint8 B)
	{
		return FLinearColor(FColor(R, G, B, 255));
	}

	FCharacterLook::FPaletteColor MakeColor(const TCHAR* Name, uint8 R, uint8 G, uint8 B)
	{
		return { Name, FColor(R, G, B, 255), ToMatLinear(R, G, B) };
	}

	FCharacterLook::FWeaponPaletteEntry MakeWeaponColor(const TCHAR* Name, uint8 R, uint8 G, uint8 B,
		uint8 TR, uint8 TG, uint8 TB, float Metallic, float Roughness)
	{
		return { Name, FColor(R, G, B, 255), ToMatLinear(R, G, B), ToMatLinear(TR, TG, TB), Metallic, Roughness };
	}
}

const TCHAR* FCharacterLook::ConfigSection()
{
	return CharacterSection;
}

FCharacterLook FCharacterLook::Default()
{
	FCharacterLook L;
	L.Outfit = 0;         // T-Shirt & Jeans
	L.TopColor = 0;       // Orange (classic partner visibility)
	L.TrousersColor = 1;  // Navy
	L.SkinColor = 2;      // Peach
	L.Face = 0;           // Classic
	L.Mask = 0;           // None
	L.Helmet = 0;         // Combat
	L.HelmetColor = 0;    // Olive
	L.WeaponColor = 0;    // Original
	return L;
}

FCharacterLook FCharacterLook::Random(FRandomStream& Rng)
{
	FCharacterLook L;
	L.Outfit = uint8(Rng.RandRange(0, NumOutfits - 1));
	L.TopColor = uint8(Rng.RandRange(0, NumClothColors - 1));
	L.TrousersColor = uint8(Rng.RandRange(0, NumClothColors - 1));
	L.SkinColor = uint8(Rng.RandRange(0, NumSkinColors - 1));
	L.Face = uint8(Rng.RandRange(0, NumFaces - 1));
	L.Mask = uint8(Rng.RandRange(0, NumMasks - 1));
	L.Helmet = uint8(Rng.RandRange(0, NumHelmets - 1));
	L.HelmetColor = uint8(Rng.RandRange(0, NumHelmetColors - 1));
	L.WeaponColor = uint8(Rng.RandRange(0, NumWeaponColors - 1));
	return L;
}

void FCharacterLook::Sanitize()
{
	const FCharacterLook Def = Default();
	Outfit = SanitizeField(Outfit, NumOutfits, Def.Outfit);
	TopColor = SanitizeField(TopColor, NumClothColors, Def.TopColor);
	TrousersColor = SanitizeField(TrousersColor, NumClothColors, Def.TrousersColor);
	SkinColor = SanitizeField(SkinColor, NumSkinColors, Def.SkinColor);
	Face = SanitizeField(Face, NumFaces, Def.Face);
	Mask = SanitizeField(Mask, NumMasks, Def.Mask);
	Helmet = SanitizeField(Helmet, NumHelmets, Def.Helmet);
	HelmetColor = SanitizeField(HelmetColor, NumHelmetColors, Def.HelmetColor);
	WeaponColor = SanitizeField(WeaponColor, NumWeaponColors, Def.WeaponColor);
}

bool FCharacterLook::IsValid() const
{
	return Outfit < NumOutfits && TopColor < NumClothColors && TrousersColor < NumClothColors
		&& SkinColor < NumSkinColors && Face < NumFaces && Mask < NumMasks
		&& Helmet < NumHelmets && HelmetColor < NumHelmetColors && WeaponColor < NumWeaponColors;
}

uint64 FCharacterLook::Pack() const
{
	FCharacterLook C = *this;
	C.Sanitize();
	uint64 Bits = PackValidBit;
	Bits |= uint64(C.Outfit & 0x0F) << 0;
	Bits |= uint64(C.TopColor & 0x1F) << 4;
	Bits |= uint64(C.TrousersColor & 0x1F) << 9;
	Bits |= uint64(C.SkinColor & 0x1F) << 14;
	Bits |= uint64(C.Face & 0x0F) << 19;
	Bits |= uint64(C.Mask & 0x0F) << 23;
	Bits |= uint64(C.Helmet & 0x0F) << 27;
	Bits |= uint64(C.HelmetColor & 0x1F) << 31;
	Bits |= uint64(C.WeaponColor & 0x1F) << 36;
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
	L.TopColor = uint8((Packed >> 4) & 0x1F);
	L.TrousersColor = uint8((Packed >> 9) & 0x1F);
	L.SkinColor = uint8((Packed >> 14) & 0x1F);
	L.Face = uint8((Packed >> 19) & 0x0F);
	L.Mask = uint8((Packed >> 23) & 0x0F);
	L.Helmet = uint8((Packed >> 27) & 0x0F);
	L.HelmetColor = uint8((Packed >> 31) & 0x1F);
	L.WeaponColor = uint8((Packed >> 36) & 0x1F);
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
	Out.TopColor = SanitizeField(Vals[1], NumClothColors, Def.TopColor);
	Out.TrousersColor = SanitizeField(Vals[2], NumClothColors, Def.TrousersColor);
	Out.SkinColor = SanitizeField(Vals[3], NumSkinColors, Def.SkinColor);
	Out.Face = SanitizeField(Vals[4], NumFaces, Def.Face);
	Out.Mask = SanitizeField(Vals[5], NumMasks, Def.Mask);
	Out.Helmet = SanitizeField(Vals[6], NumHelmets, Def.Helmet);
	Out.HelmetColor = SanitizeField(Vals[7], NumHelmetColors, Def.HelmetColor);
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
		OutfitName(C.Outfit), ClothColor(C.TopColor).Name, ClothColor(C.TrousersColor).Name,
		SkinPalette(C.SkinColor).Name, FaceName(C.Face), MaskName(C.Mask),
		HelmetName(C.Helmet), HelmetPalette(C.HelmetColor).Name, WeaponPalette(C.WeaponColor).Name);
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
		TEXT("SMIRK"),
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

const FCharacterLook::FPaletteColor& FCharacterLook::ClothColor(int32 Index)
{
	static const FPaletteColor Palette[NumClothColors] = {
		MakeColor(TEXT("ORANGE"),   232, 108,  24),
		MakeColor(TEXT("NAVY"),      46,  66, 118),
		MakeColor(TEXT("CRIMSON"),  196,  38,  42),
		MakeColor(TEXT("FOREST"),    48, 122,  64),
		MakeColor(TEXT("CHARCOAL"),  54,  58,  64),
		MakeColor(TEXT("SAND"),     196, 170, 126),
		MakeColor(TEXT("COBALT"),    42, 112, 214),
		MakeColor(TEXT("WHITE"),    228, 230, 232),
		MakeColor(TEXT("GOLD"),     226, 178,  34),
		MakeColor(TEXT("PURPLE"),   122,  58, 168),
		MakeColor(TEXT("TEAL"),      36, 152, 156),
		MakeColor(TEXT("MAROON"),   124,  34,  48),
	};
	return Palette[Index >= 0 && Index < NumClothColors ? Index : 0];
}

const FCharacterLook::FPaletteColor& FCharacterLook::SkinPalette(int32 Index)
{
	static const FPaletteColor Palette[NumSkinColors] = {
		// 9 natural skin tones from very light to very dark
		MakeColor(TEXT("PORCELAIN"), 246, 218, 198),
		MakeColor(TEXT("IVORY"),     238, 198, 168),
		MakeColor(TEXT("PEACH"),     226, 174, 138),
		MakeColor(TEXT("SAND"),      210, 156, 114),
		MakeColor(TEXT("OLIVE"),     188, 136,  94),
		MakeColor(TEXT("CARAMEL"),   166, 110,  72),
		MakeColor(TEXT("BRONZE"),    138,  86,  54),
		MakeColor(TEXT("CHESTNUT"),  106,  64,  40),
		MakeColor(TEXT("ESPRESSO"),   74,  44,  28),
		// 3 fantasy extras
		MakeColor(TEXT("ZOMBIE"),    114, 162,  82),
		MakeColor(TEXT("FROST"),     132, 188, 224),
		MakeColor(TEXT("DEMON"),     186,  54,  46),
	};
	return Palette[Index >= 0 && Index < NumSkinColors ? Index : 2];
}

const FCharacterLook::FPaletteColor& FCharacterLook::HelmetPalette(int32 Index)
{
	static const FPaletteColor Palette[NumHelmetColors] = {
		MakeColor(TEXT("OLIVE"),     86, 108,  62),
		MakeColor(TEXT("CHARCOAL"),  48,  52,  58),
		MakeColor(TEXT("TAN"),      194, 168, 122),
		MakeColor(TEXT("NAVY"),      44,  74, 132),
		MakeColor(TEXT("CRIMSON"),  194,  38,  38),
		MakeColor(TEXT("YELLOW"),   234, 194,  28),
		MakeColor(TEXT("WHITE"),    232, 234, 236),
		MakeColor(TEXT("STEEL"),    164, 172, 184),
		MakeColor(TEXT("ORANGE"),   232, 112,  24),
		MakeColor(TEXT("FOREST"),    44, 118,  62),
		MakeColor(TEXT("PURPLE"),   122,  58, 172),
		MakeColor(TEXT("GOLD"),     218, 172,  52),
	};
	return Palette[Index >= 0 && Index < NumHelmetColors ? Index : 0];
}

const FCharacterLook::FWeaponPaletteEntry& FCharacterLook::WeaponPalette(int32 Index)
{
	static const FWeaponPaletteEntry Palette[NumWeaponColors] = {
		// 0: ORIGINAL (sentinel — weapons keep their untouched original materials)
		MakeWeaponColor(TEXT("ORIGINAL"),  120, 124, 130, 138,  92,  52, 0.80f, 0.35f),
		MakeWeaponColor(TEXT("BLACK"),      42,  44,  48,  72,  76,  82, 0.55f, 0.38f),
		MakeWeaponColor(TEXT("WHITE"),     234, 236, 240,  76,  80,  86, 0.25f, 0.40f),
		MakeWeaponColor(TEXT("OLIVE"),      92, 118,  66,  54,  58,  46, 0.25f, 0.52f),
		MakeWeaponColor(TEXT("TAN"),       202, 172, 118,  96,  78,  52, 0.25f, 0.50f),
		MakeWeaponColor(TEXT("RED"),       208,  38,  36,  52,  50,  54, 0.40f, 0.36f),
		MakeWeaponColor(TEXT("BLUE"),       42, 118, 224,  62,  72,  88, 0.48f, 0.34f),
		MakeWeaponColor(TEXT("GOLD"),      238, 186,  46,  84,  56,  32, 0.72f, 0.26f),
		MakeWeaponColor(TEXT("GREEN"),      62, 206,  72,  46,  56,  48, 0.32f, 0.40f),
		MakeWeaponColor(TEXT("ORANGE"),    238, 114,  24,  52,  54,  58, 0.35f, 0.38f),
		MakeWeaponColor(TEXT("PURPLE"),    142,  62, 198,  78,  78,  88, 0.48f, 0.34f),
		MakeWeaponColor(TEXT("PINK"),      232,  72, 154,  58,  52,  60, 0.32f, 0.38f),
	};
	return Palette[Index >= 0 && Index < NumWeaponColors ? Index : 0];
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
	const FCharacterLook Def = Default();
	if (IniFilename == GGameUserSettingsIni)
	{
		if (!GConfig)
		{
			return L;
		}
		auto ReadField = [&](const TCHAR* Key, uint8& Dst, int32 Count, uint8 Fallback)
		{
			int32 Val = int32(Fallback);
			if (GConfig->GetInt(CharacterSection, Key, Val, GGameUserSettingsIni))
			{
				Dst = SanitizeField(Val, Count, Fallback);
			}
		};
		ReadField(TEXT("Outfit"), L.Outfit, NumOutfits, Def.Outfit);
		ReadField(TEXT("TopColor"), L.TopColor, NumClothColors, Def.TopColor);
		ReadField(TEXT("TrousersColor"), L.TrousersColor, NumClothColors, Def.TrousersColor);
		ReadField(TEXT("SkinColor"), L.SkinColor, NumSkinColors, Def.SkinColor);
		ReadField(TEXT("Face"), L.Face, NumFaces, Def.Face);
		ReadField(TEXT("Mask"), L.Mask, NumMasks, Def.Mask);
		ReadField(TEXT("Helmet"), L.Helmet, NumHelmets, Def.Helmet);
		ReadField(TEXT("HelmetColor"), L.HelmetColor, NumHelmetColors, Def.HelmetColor);
		ReadField(TEXT("WeaponColor"), L.WeaponColor, NumWeaponColors, Def.WeaponColor);
		return L;
	}
	FConfigFile File;
	File.Read(IniFilename);
	auto ReadFileField = [&](const TCHAR* Key, uint8& Dst, int32 Count, uint8 Fallback)
	{
		FString Str;
		if (File.GetString(CharacterSection, Key, Str))
		{
			const FString Trimmed = Str.TrimStartAndEnd();
			if (!Trimmed.IsEmpty() && Trimmed.IsNumeric())
			{
				Dst = SanitizeField(FCString::Atoi(*Trimmed), Count, Fallback);
			}
			else
			{
				Dst = Fallback;
			}
		}
	};
	ReadFileField(TEXT("Outfit"), L.Outfit, NumOutfits, Def.Outfit);
	ReadFileField(TEXT("TopColor"), L.TopColor, NumClothColors, Def.TopColor);
	ReadFileField(TEXT("TrousersColor"), L.TrousersColor, NumClothColors, Def.TrousersColor);
	ReadFileField(TEXT("SkinColor"), L.SkinColor, NumSkinColors, Def.SkinColor);
	ReadFileField(TEXT("Face"), L.Face, NumFaces, Def.Face);
	ReadFileField(TEXT("Mask"), L.Mask, NumMasks, Def.Mask);
	ReadFileField(TEXT("Helmet"), L.Helmet, NumHelmets, Def.Helmet);
	ReadFileField(TEXT("HelmetColor"), L.HelmetColor, NumHelmetColors, Def.HelmetColor);
	ReadFileField(TEXT("WeaponColor"), L.WeaponColor, NumWeaponColors, Def.WeaponColor);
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
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumOutfits - 1);
	const int32 Row = I / 3;
	const int32 Col = I % 3;
	const int32 InRow = Row == 0 ? 3 : 2;
	return GridCell(174.f, 3, Row, Col, InRow, 96.f, 14.f, 12.f);
}

FBox2D FCharacterPageLayout::TopColorSwatch(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumClothColors - 1);
	return GridCell(430.f, 6, I / 6, I % 6, 6, 96.f, 12.f, 12.f);
}

FBox2D FCharacterPageLayout::TrousersColorSwatch(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumClothColors - 1);
	return GridCell(686.f, 6, I / 6, I % 6, 6, 96.f, 12.f, 12.f);
}

FBox2D FCharacterPageLayout::SkinColorSwatch(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumSkinColors - 1);
	return GridCell(210.f, 4, I / 4, I % 4, 4, 126.f, 16.f, 18.f);
}

FBox2D FCharacterPageLayout::FaceButton(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumFaces - 1);
	return GridCell(220.f, 4, I / 4, I % 4, 4, 130.f, 14.f, 18.f);
}

FBox2D FCharacterPageLayout::MaskButton(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumMasks - 1);
	return GridCell(220.f, 4, I / 4, I % 4, 4, 130.f, 14.f, 18.f);
}

FBox2D FCharacterPageLayout::HelmetButton(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumHelmets - 1);
	const int32 Row = I / 3;
	const int32 Col = I % 3;
	const int32 InRow = Row == 0 ? 3 : 2;
	return GridCell(174.f, 3, Row, Col, InRow, 96.f, 14.f, 12.f);
}

FBox2D FCharacterPageLayout::HelmetColorSwatch(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumHelmetColors - 1);
	return GridCell(446.f, 6, I / 6, I % 6, 6, 100.f, 12.f, 14.f);
}

FBox2D FCharacterPageLayout::WeaponColorSwatch(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumWeaponColors - 1);
	return GridCell(180.f, 6, I / 6, I % 6, 6, 102.f, 12.f, 14.f);
}

FBox2D FCharacterPageLayout::WeaponPreviewButton(int32 Index) const
{
	const int32 I = FMath::Clamp(Index, 0, FCharacterLook::NumPreviewWeapons - 1);
	return GridCell(496.f, 4, 0, I, 4, 100.f, 14.f, 0.f);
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
	switch (Tab)
	{
	case ECharacterTab::Outfit:
		for (int32 i = 0; i < FCharacterLook::NumOutfits; ++i) Out.Add(OutfitButton(i));
		for (int32 i = 0; i < FCharacterLook::NumClothColors; ++i) Out.Add(TopColorSwatch(i));
		for (int32 i = 0; i < FCharacterLook::NumClothColors; ++i) Out.Add(TrousersColorSwatch(i));
		break;
	case ECharacterTab::Skin:
		for (int32 i = 0; i < FCharacterLook::NumSkinColors; ++i) Out.Add(SkinColorSwatch(i));
		break;
	case ECharacterTab::Face:
		for (int32 i = 0; i < FCharacterLook::NumFaces; ++i) Out.Add(FaceButton(i));
		break;
	case ECharacterTab::Mask:
		for (int32 i = 0; i < FCharacterLook::NumMasks; ++i) Out.Add(MaskButton(i));
		break;
	case ECharacterTab::Helmet:
		for (int32 i = 0; i < FCharacterLook::NumHelmets; ++i) Out.Add(HelmetButton(i));
		for (int32 i = 0; i < FCharacterLook::NumHelmetColors; ++i) Out.Add(HelmetColorSwatch(i));
		break;
	case ECharacterTab::Weapon:
		for (int32 i = 0; i < FCharacterLook::NumWeaponColors; ++i) Out.Add(WeaponColorSwatch(i));
		for (int32 i = 0; i < FCharacterLook::NumPreviewWeapons; ++i) Out.Add(WeaponPreviewButton(i));
		break;
	default:
		break;
	}
	return Out;
}
