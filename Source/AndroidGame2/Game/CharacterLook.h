#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

/** Tabs on the Create a Character page (multiplayer only). */
enum class ECharacterTab : uint8
{
	Outfit = 0,
	Skin = 1,
	Face = 2,
	Mask = 3,
	Helmet = 4,
	Weapon = 5,
	Count
};

/**
 * Multiplayer character appearance rules: outfit, top & trousers palettes, skin tone palette,
 * faces, masks, helmets + helmet palette, weapon colour palette (ORIGINAL first).
 * Plain C++ (unit tested); packed into 64 bits for replication and saved to GameUserSettings.ini.
 */
struct ANDROIDGAME2_API FCharacterLook
{
	static constexpr int32 NumOutfits = 5;
	static constexpr int32 NumClothColors = 12;
	static constexpr int32 NumSkinColors = 12;
	static constexpr int32 NumFaces = 8;
	static constexpr int32 NumMasks = 8;          // 0 = NONE, 1..7 = masks (incl. Welding Mask)
	static constexpr int32 NumHelmets = 5;        // always worn (no "none")
	static constexpr int32 NumHelmetColors = 12;
	static constexpr int32 NumWeaponColors = 12;  // 0 = ORIGINAL, 1..11 = recolours

	uint8 Outfit = 0;         // 0..NumOutfits-1
	uint8 TopColor = 0;       // 0..NumClothColors-1
	uint8 TrousersColor = 1;  // 0..NumClothColors-1
	uint8 SkinColor = 2;      // 0..NumSkinColors-1
	uint8 Face = 0;           // 0..NumFaces-1
	uint8 Mask = 0;           // 0 = None, 1..NumMasks-1
	uint8 Helmet = 0;         // 0..NumHelmets-1 (always worn)
	uint8 HelmetColor = 0;    // 0..NumHelmetColors-1
	uint8 WeaponColor = 0;    // 0 = Original, 1..NumWeaponColors-1

	struct FPaletteColor
	{
		const TCHAR* Name;
		FColor Swatch;        // sRGB display swatch
		FLinearColor Linear;  // calibrated linear RGB for mobile materials
	};

	struct FWeaponPaletteEntry
	{
		const TCHAR* Name;
		FColor Swatch;
		FLinearColor BodyLinear;
		FLinearColor TrimLinear;
		float Metallic;
		float Roughness;
	};

	static FCharacterLook Default();
	static FCharacterLook Random(FRandomStream& Rng);

	/** Replaces any out-of-range field with its safe default. */
	void Sanitize();
	bool IsValid() const;

	/** Compact 64-bit wire format for network replication (host always unpacks & sanitizes). */
	uint64 Pack() const;
	static FCharacterLook Unpack(uint64 Packed);

	/** Comma-separated indices "o,t,p,s,f,m,h,hc,wc" (e.g. -charlook=...) for tests and screenshots. */
	static bool ParseString(const FString& Text, FCharacterLook& Out);
	FString ToCompactString() const;
	FString Describe() const;

	bool operator==(const FCharacterLook& O) const
	{
		return Outfit == O.Outfit && TopColor == O.TopColor && TrousersColor == O.TrousersColor
			&& SkinColor == O.SkinColor && Face == O.Face && Mask == O.Mask
			&& Helmet == O.Helmet && HelmetColor == O.HelmetColor && WeaponColor == O.WeaponColor;
	}
	bool operator!=(const FCharacterLook& O) const { return !(*this == O); }

	/** Display names & calibrated palettes. */
	static const TCHAR* OutfitName(int32 Index);
	static const TCHAR* FaceName(int32 Index);
	static const TCHAR* MaskName(int32 Index);
	static const TCHAR* HelmetName(int32 Index);
	static const TCHAR* TabName(ECharacterTab Tab);

	static const FPaletteColor& ClothColor(int32 Index);
	static const FPaletteColor& SkinPalette(int32 Index);
	static const FPaletteColor& HelmetPalette(int32 Index);
	static const FWeaponPaletteEntry& WeaponPalette(int32 Index);

	/** The 4 multiplayer weapons shown as preview options on the WEAPON tab. */
	static constexpr int32 NumPreviewWeapons = 4;
	static EWeapon PreviewWeapon(int32 Index);

	/** Canvas UI swatch colour from an sRGB FColor. */
	static FLinearColor SwatchUI(const FColor& C);

	/** Persistent player choice (GameUserSettings.ini); auto-saved on every change. */
	static FCharacterLook& Get();
	void Save() const;
	static FCharacterLook LoadFromConfig(const FString& IniFilename);
	void SaveToConfig(const FString& IniFilename) const;

	/** What multiplayer play uses: -charlook=... if passed on the command line, else Get(). */
	static FCharacterLook LoadForPlay();

	/** Config section name (exposed for tests). */
	static const TCHAR* ConfigSection();
};

/**
 * Responsive landscape layout for the Create a Character screen (plain C++, unit tested).
 * All touch targets are >= 96 px at 1080 px height, clear of SafeLeft / SafeRight camera cutouts,
 * and verified non-overlapping at 1600x720, 2400x1080, 1920x1080 and 1280x720.
 */
struct ANDROIDGAME2_API FCharacterPageLayout
{
	float W = 1920.f;
	float H = 1080.f;
	float SafeLeft = 0.f;
	float SafeRight = 0.f;
	float Scale = 1.f; // H / 1080.f

	FBox2D StageRect = FBox2D(ForceInit);   // left 3D character drag-to-turn region
	FBox2D PanelRect = FBox2D(ForceInit);   // right controls panel
	FBox2D ZoomButton = FBox2D(ForceInit);  // bottom-left CLOSE UP / FULL BODY toggle
	FBox2D RandomButton = FBox2D(ForceInit);
	FBox2D BackButton = FBox2D(ForceInit);

	static FCharacterPageLayout Compute(float ViewportW, float ViewportH, float InSafeLeft = 0.f, float InSafeRight = 0.f);

	/** Normalized 1080p-height coordinates of the character stage center (for 3D camera framing). */
	float StageCenterXUnits() const;
	float ScreenWidthUnits() const { return Scale > 0.f ? W / Scale : 1920.f; }

	FBox2D TabRect(int32 TabIndex) const;

	// Per-tab button / swatch rectangles (in screen pixels):
	FBox2D OutfitButton(int32 Index) const;
	FBox2D TopColorSwatch(int32 Index) const;
	FBox2D TrousersColorSwatch(int32 Index) const;
	FBox2D SkinColorSwatch(int32 Index) const;
	FBox2D FaceButton(int32 Index) const;
	FBox2D MaskButton(int32 Index) const;
	FBox2D HelmetButton(int32 Index) const;
	FBox2D HelmetColorSwatch(int32 Index) const;
	FBox2D WeaponColorSwatch(int32 Index) const;
	FBox2D WeaponPreviewButton(int32 Index) const;

	/** Section label Y positions (in screen pixels) for each tab. */
	float LabelY(float UnitsFromTop) const { return UnitsFromTop * Scale; }

	/** Every tappable button rectangle present on Tab (for overlap & bounds tests). */
	TArray<FBox2D> AllButtonsOnTab(ECharacterTab Tab) const;

private:
	FBox2D GridCell(float TopUnits, int32 Cols, int32 Row, int32 Col, int32 ItemsInRow, float CellHUnits, float GapXUnits, float GapYUnits) const;
};
