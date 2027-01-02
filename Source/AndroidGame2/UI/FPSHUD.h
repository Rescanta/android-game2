#pragma once

#include "CoreMinimal.h"
#include "Game/CharacterLook.h"
#include "Game/LabyrinthRules.h"
#include "GameFramework/HUD.h"
#include "Game/TestRules.h"
#include "Game/TutorialRules.h"
#include "Player/Weapons.h"
#include "UI/FpsCounter.h"
#include "Player/WeaponPictogram.h"
#include "FPSHUD.generated.h"

enum class EMenuButton : uint8
{
	None,
	NewGame,
	Quit,
	Settings,     // opens the SETTINGS screen
	Back,         // closes a sub-screen
	Continue,     // pause menu
	Save,         // opens SAVE (name entry)
	Load,         // opens LOAD (list of saves)
	Exit,         // back to the main menu
	SoundToggle,  // settings: sounds on/off
	MusicToggle,  // settings: music on/off
	AddCustomMusic,    // settings: pick custom music file to replace built-in music
	RemoveCustomMusic, // settings: click X to remove custom music and restore built-in music
	DifficultyDefault, // difficulty screen: health and damage back to the default (the middle of its slider is hard to hit)
	RelayToggle,    // settings: internet games open to anyone over the relay / straight
	AutoFireToggle, // settings: auto fire on the aim / only with the FIRE button
	GrassQuality, // settings: Index = EGrassQuality (High / Medium / Low / Lowest)
	EnemyQuality, // settings: Index = EGraphicsQuality (Low / Medium / Highest)
	TreeQuality,  // settings: Index = EGraphicsQuality (Low / Medium / Higher / Highest)
	Resolution,   // settings: Index = EResolution (360p / 504p / 720p / 1080p / the screen's own)
	AdaptiveToggle, // settings: fewer lines while the phone can't keep up
	SettingsTab,  // settings: Index = ESettingsTab
	ShadowQuality,// settings: Index = EShadowQuality (Off / Low / High)
	PostQuality,  // settings: Index = EPostQuality (Fast / High)
	NextDay,      // end of day: next day
	Shop,         // end of day: the shop
	Codes,        // opens CODES (code entry)
	ShopTab,      // Index = EShopTab
	ShopSlot,     // Index = carry slot
	ShopUpgrade,  // Index = EUpgrade
	ShopSell,
	ShopBuy,      // Index = position in Shop::BuyList()
	LoadEntry,    // Index = save
	LoadTab,      // Index = ESaveKind
	Key,          // on-screen keyboard: Index = the character
	KeyBackspace,
	KeyShift,
	KeyOk,
	BriefingContinue, // before a level: CONTINUE starts it
	HireAlly,     // shop: the soldier for the next level
	ShopMagazine, // shop: one magazine for the selected gun
	Survival,     // survival map screen: Index = SurvivalMaps::EMap (FOG field / RUINS arena)
	SurvivalMaps, // extras: SURVIVAL opens the map choice (and MULTIPLAYER)
	ContinueLake, // main menu: CONTINUE, the newest Lake save
	Extras,       // main menu: opens EXTRAS (SURVIVAL, CASTLE DEFENCE)
	CastleSurvival, // extras: 3D castle defence map
	TestMode,     // main menu / pause / end: open Test enemy setup
	TestMinus10,  // Test setup: Index = enemy option (-10)
	TestMinus,    // Test setup: Index = enemy option (-1)
	TestPlus,     // Test setup: Index = enemy option (+1)
	TestPlus10,   // Test setup: Index = enemy option (+10)
	TestEditCount,// Test setup: Index = enemy option (type exact count)
	TestClear,    // Test setup: reset all counts to 0
	TestStart,    // Test setup: launch Test mode
	Info,         // main menu / pause: open Info tables
	InfoTab,      // Info: Index = EInfoTab
	InfoLevel,    // Info Waves tab: Index = level
	InfoPrev,     // Info: previous page / level range
	InfoNext,     // Info: next page / level range
	Multi,        // survival screen: SURVIVAL MULTIPLAYER (host / join)
	MultiHost,    // multiplayer screen: host a game on this phone
	MultiJoin,    // multiplayer screen: Index 0 = type the host's IP (Wi-Fi), 1 = the code (internet)
	ShopHeal,     // shop: +40% health
	ShopMaxHealth,// shop: +10% max health
	ShopCastleMap,// Castle Defence shop: the minimap
	BuyFullGame,  // store version, locked EXTRAS: pay once, open for good
	Privacy,      // store version, main menu: the privacy policy (Google Play wants it inside the app too)
	SpecialItem,  // start of a Lake game: Index = special item (SpecialRules::Item), NumItems = NONE
	SpecialPlan,  // then: Index = SpecialRules::EPlan
	SpecialWay,   // barrels, landmines: Index = which of the two ways (SpecialRules::FChoice::Way)
	PhoneKeyboard, // code / save name: type it with the phone's own keyboard
	ReplayDay1,   // Lake victory screen: play from day 1 keeping all weapons & money
	DifficultyStart, // difficulty screen: the new game that asked for it begins
	MultiMaps,    // multiplayer screen, HOST GAME: Index 0 = Wi-Fi, 1 = internet; then choose the map (MultiHost: Index = MultiRules::EMap)
	MultiPublic,  // map choice of HOST GAME: Index 1 = anyone can join, 0 = private (code)
	JoinOpen,     // list of games: Index = into FInternetPlay / FWifiPlay GetGames()
	JoinByCode,   // list of games: type the code of a private one
	Labyrinth,       // extras / pause / victory: open the Labyrinth level grid
	LabyrinthLevel,  // Labyrinth level grid / restart / play again: Index = level (1..TotalLevels)
	Rate,            // settings / after some missions (Index 1): the game's page in Google Play
	RateAnswer,      // after some missions: Index = RateApp::EAnswer
	LabyrinthPage,   // Labyrinth level grid: Index = page to turn to
	TutorialStart,   // the question before the first game, INFO, its end screen: play the tutorial
	TutorialNo,      // the question: no, on with the new game
	TutorialPlay,    // tutorial: START GAME (also leaves it before its end)
	MultiCharacter,  // multiplayer screen: open Create a Character page
	CharTab,         // Create a Character: Index = ECharacterTab
	CharOutfit,      // Create a Character: Index = outfit
	CharTopColor,    // Create a Character: the palette colours the top
	CharTrousersColor,// Create a Character: the palette colours the trousers
	CharFace,        // Create a Character: Index = face
	CharMask,        // Create a Character: Index = mask (0 = none)
	CharHelmet,      // Create a Character: Index = helmet style
	CharWeaponColor, // Create a Character: the weapon as it is (ORIGINAL)
	CharPreviewWeapon,// Create a Character: Index = preview weapon (0..3)
	CharRandom,      // Create a Character: randomize look
	CharZoomToggle,  // Create a Character: toggle Full Body / Close Up
};

/** Screens drawn over the base menu (main / pause / end of day / death). */
enum class EMenuScreen : uint8 { None, Settings, Shop, Save, Load, Codes, TestSetup, TestCount, Info, SurvivalMaps, Multi, OpenGames, ExtrasLocked, Privacy, Extras, SpecialChoice, HowToPlay, Difficulty, LabyrinthLevels, MultiMaps, LabyrinthCode, TutorialAsk, RateApp,
	JoinCode, CharacterCreator };
enum class EShopTab : uint8 { Upgrade, Sell, Buy };
enum class EInfoTab : uint8 { Waves, Survival, GunDps };
enum class ESettingsTab : uint8 { General, Graphics, Multiplayer };

/** Everything on screen, drawn with Canvas (no widget assets): game HUD, touch controls and the menus. */
UCLASS()
class ANDROIDGAME2_API AFPSHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Which menu button is at a screen position (None when the menu is hidden); OutIndex = its item. */
	EMenuButton MenuButtonAt(const FVector2D& ScreenPos, int32* OutIndex = nullptr) const;
	FVector2D GetPrimaryButtonCenter() const;
	/** Settings sliders: set the one under ScreenPos (tap or drag). Returns true if one was hit. */
	bool DragSlider(const FVector2D& ScreenPos);
	/** A finger put down here takes hold of a slider (one that opened the screen by a button doesn't). */
	bool IsSliderAt(const FVector2D& ScreenPos) const;
	/** Create a Character page (UI/FPSHUDCharacter.cpp): open, button handling and drag-to-turn on the 3D figure. */
	void OpenCharacterCreator();
	bool HandleCharacterButton(EMenuButton Button, int32 Index);
	bool IsCharacterSpinAt(const FVector2D& ScreenPos) const;
	void DragCharacterSpin(float DeltaX);
	ECharacterTab CharacterTab = ECharacterTab::Outfit;
	int32 CharacterPreviewWeaponIdx = 0;
	bool bCharacterCloseUp = false;
	/** OUTFIT: the palette colours the trousers, else the top. */
	bool bCharacterTrousers = false;
	/** Does this button begin a new game of the Lake or Castle Defence? Then the DIFFICULTY screen comes first. Other modes are always
	 *  at the default (user's wish); bModeHasDifficulty = ALakeGameMode::HasDifficulty (PLAY AGAIN starts the mode being played). */
	static bool AsksDifficulty(EMenuButton Button, bool bModeHasDifficulty);
	/** TUTORIAL, in its shop: the button to tap now for that step (None: not in the shop). Slot = the one chosen. */
	static EMenuButton TutorialShopButton(TutorialRules::EStep Step, EShopTab Tab, int32 Slot, const FArsenal& Arsenal, int32& OutIndex);
	/** May this be tapped now in the tutorial's shop? The tabs and the slots always, else only what the step is about. */
	static bool TutorialAllows(EMenuButton Tapped, int32 Index, TutorialRules::EStep Step, EShopTab Tab, int32 Slot, const FArsenal& Arsenal);
	/** Opens the DIFFICULTY screen; its START does what Start / Index would have done. */
	void AskDifficulty(EMenuButton Start, int32 Index);
	/** The DIFFICULTY screen's START and BACK: closes it. */
	EMenuButton TakeDifficultyStart(int32& OutIndex);
	/** BACK: as if nothing had been moved (a game may be going on behind it). */
	void LeaveDifficulty();
	/** The || button in the top-left corner while playing. */
	bool IsPauseButtonAt(const FVector2D& ScreenPos) const;
	/** Pixels at the left / right edge that a camera cutout covers (0 on most screens). */
	float GetSafeLeft() const { return SafeLeft; }
	float GetSafeRight() const { return SafeRight; }

	void SetScreen(EMenuScreen InScreen);
	EMenuScreen GetScreen() const { return Screen; }
	bool IsSettingsOpen() const { return Screen == EMenuScreen::Settings; }
	/** Typing a save name, a code or a Test enemy count (taps and the real keyboard go to the text). */
	bool IsTyping() const { return Screen == EMenuScreen::Save || Screen == EMenuScreen::Codes || Screen == EMenuScreen::TestCount || Screen == EMenuScreen::JoinCode || Screen == EMenuScreen::LabyrinthCode; }
	FString& GetTyped() { return Typed; }
	/** HOST GAME was tapped under INTERNET, not under SAME WI-FI (the map screen comes next). */
	bool bHostInternet = false;
	/** HOST GAME: anyone can join (true) or only with the code. */
	bool bHostPublic = true;
	/** MULTIPLAYER screen: why this phone is out of the game it joined. */
	FString JoinError;
	bool bShotGames = false; // screenshots: made-up games in the list
	/** The longest name / code that can be typed. */
	static constexpr int32 MaxTyped = 24;
	/** LABYRINTH grid: refused taps on locked levels in a row (any change of screen starts them over). */
	LabyrinthRules::FSecretTapCounter LabyrinthTaps;
	/** Page of the level grid turned to (-1 = the one the game mode suggests; so again whenever the grid is opened). */
	int32 LabyrinthPage = -1;
	/** The level grid is open to HOST one of them for two. */
	bool bLabyrinthForTwo = false;
	/** A key of the on-screen keyboard (SHIFT decides the case). */
	void TypeChar(TCHAR Ch);
	/** A character exactly as given (the real keyboard). */
	void TypeRaw(TCHAR Ch);
	void Backspace();
	void ToggleShift() { bShift = !bShift; }
	bool IsShift() const { return bShift; }

	/** SURVIVAL MULTIPLAYER, the joined phone: its pause menu is open (the game goes on). */
	bool bClientMenu = false;
	EShopTab ShopTab = EShopTab::Upgrade;
	ESettingsTab SettingsTab = ESettingsTab::General;
	/** SPECIAL ITEM screen: the item picked (its days are asked next), or NONE about to be confirmed; neither = the list. */
	EWeapon SpecialPicked = NoWeapon;
	bool bSpecialNone = false;
	int32 SpecialWay = 0;
	/** LOAD screen: whose saved games are listed (ESaveKind). */
	int32 LoadTab = 0;
	int32 ShopSlot = 0;
	TestRules::FTestConfig TestConfig;
	int32 TestEditIndex = 0;
	EInfoTab InfoTab = EInfoTab::Waves;
	int32 InfoLevel = 1;
	int32 InfoWavesPage = 0;
	int32 InfoSurvivalStart = 1;
	int32 InfoDpsStartLevel = 0;
	/** A line of feedback under the menu ("Saved", "Not enough money", "Invincibility ON"...). */
	void SetNotice(const FString& Text, bool bGood = true);

private:
	void DrawGame();
	void DrawTouchControls();
	void DrawMenu();
	void DrawSettings();
	/** Before every new game: ENEMY COUNT and the enemies' health and damage, not to be changed later. */
	void DrawDifficulty();
	/** A price: green outline = the player has the money, red = too expensive (it can still be tapped: that says why it
	 *  isn't sold). Hit = the area that reacts, when larger than the plate. */
	void PriceButton(const FBox2D& Rect, const FString& Label, EMenuButton Which, int32 Index, bool bAffordable, float TextScale, const FBox2D* Hit = nullptr);
	void DrawShop();
	void DrawTextEntry(const FString& Title, const FString& Hint);
	void DrawTestSetup();
	void DrawTestCount();
	void DrawInfo();
	void DrawLoad();
	/** EXTRAS: the modes besides the Lake (the main one): SURVIVAL and CASTLE DEFENCE. */
	void DrawExtras();
	/** LABYRINTH: level selection grid (any level ever reached before is playable). */
	void DrawLabyrinthLevels();
	void DrawSpecialChoice();
	/** LANDMINES: the texts while the player walks about marking places (UI/FPSHUDMines.cpp). */
	void DrawPlanting(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** TUTORIAL (UI/FPSHUDTutorial.cpp): the question before the first game; the step's text with a ring round the button to press; the same in
	 *  the shop; its pause menu; its end. */
	void DrawTutorialAsk();
	/** The screen asking for a rating after some missions (UI/FPSHUDRateApp.cpp). */
	void DrawRateApp();
	void DrawTutorial(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	void DrawTutorialShop(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	void DrawTutorialPause();
	void DrawTutorialEnd();
	/** Buttons under each other in the middle, the first one gold. */
	void TutorialButtons(float Top, std::initializer_list<TPair<EMenuButton, const TCHAR*>> Items);
	/** A big arrow on a dark edge, its middle at Mid, pointing Dir (a unit vector). */
	void BigArrow(const FVector2D& Mid, const FVector2D& Dir, const FLinearColor& Color, float Size = 1.f);
	/** Before mission 1 of a new game: thumbs and a bullet showing how to walk, look and shoot, and the AUTO FIRE button. */
	void DrawHowToPlay();
	/** A thumb whose tip is at Tip, coming from the direction Along (away from the tip). */
	void DrawThumb(const FVector2D& Tip, const FVector2D& Along, float Radius);
	/** A cartridge pointing up. */
	void DrawBullet(const FVector2D& Centre, float Height);
	/** Round white sign with the special item's black pictogram, like over the items on the ground, plus a mark that tells
	 *  it from the normal weapon that looks the same; Index = NumItems = NONE. */
	void DrawSpecialSign(int32 Index, const FVector2D& Centre, float Radius);
	/** Pictograms of SpecialRules::Items, made when first shown. */
	TArray<FWeaponPictogram> SpecialPictograms;
	/** Text in as many centred lines as it needs to fit MaxWidth; returns the Y after the last one. */
	float WrappedText(const FString& S, const FVector2D& TopCentre, float Scale, const FLinearColor& Color, float MaxWidth);
	/** SURVIVAL: choose the map (picture + record per map) or MULTIPLAYER. */
	void DrawSurvivalMaps();
	/** MULTIPLAYER -> HOST GAME: the map to play on. */
	void DrawMultiMaps();
	void DrawOpenGames();
	/** One map to choose: a picture with a line of text on it and its name under it (a tap = Which / Index). */
	void DrawMapCard(const FBox2D& Card, const TCHAR* Texture, const FString& Name, const FString& Line, bool bOpen, EMenuButton Which, int32 Index, float NameScale, float LineScale, const FString& Line2 = FString());
	/** Store version: LOCKED (last days + EXTRAS), the countdown and the payment button (DayLock). */
	void DrawExtrasLocked();
	/** Store version: the privacy policy in short (store/privacy-policy.html is the full one). */
	void DrawPrivacy();
	void DrawNotice(float Y, float X = -1.f); // X < 0: the middle of the screen
	void DrawDayInfo(const class ALakeGameMode* GM);
	/** Lake day 14: "Giant with bow", his health and the drumsticks he has left (top middle). */
	void DrawBowGiantBar(const ALakeGameMode* GM);
	/** SURVIVAL MULTIPLAYER: level / kills on the joined phone, waiting for player 2, the partner's health bar. */
	void DrawMultiInfo(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** CASTLE DEFENCE / LABYRINTH for two: what the host's game mode has written on the board (FMultiBoard), the same on both phones. */
	void DrawMultiBoard(const class ALakeGameState& GS);
	void DrawPauseButton();
	void DrawBossBar(const class AEnemyBase& Boss, const FString& Name, float Top, int32 Drumsticks = 0);
	void DrawLabyrinthKeys(int32 Level, uint32 Held);
	/** The HOST / JOIN screen (this phone's IP on it). */
	void DrawMultiScreen();
	/** Multiplayer Create a Character screen (UI/FPSHUDCharacter.cpp). */
	void DrawCharacterCreator();
	/** This phone's address on the Wi-Fi (looked up once a few seconds). */
	/** SURVIVAL: the square field instead of the lake map, the player's dot and the creatures blinking on it. */
	void DrawSurvivalMap(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** SURVIVAL 2: circular shattered ruined-arena minimap (pit, cover slabs, player & spear enemies). */
	void DrawSurvival2Map(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** GRAND CASTLE: architectural floor-plan minimap of Floor 1 (4/4 quarters, 128 x 128 m). */
	/** GRAND CASTLE survival: score, floor, time, chain, news. */
	void DrawGrandInfo(const class ALakeGameMode* GM);
	void DrawGrandCastleMap(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** SURVIVAL -> BIG CASTLE: architectural 2D floorplan minimap for Floor 1 (4/4 quarters, 120 x 120 m). */
	void DrawBigCastleMap(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** CASTLE DEFENCE: architectural castle minimap (shown once bought in the shop, Shop::CastleMapPrice). */
	void DrawCastleMap(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	void DrawDamageArrows(const class AFPSCharacter* C, const FVector2D& Mid);
	/** The player on any map: a blue dot drawn out into a beak, and a small see-through cone, the way they look (Fwd = that way on the map, DotSize in pixels at 1080p). */
	void DrawPlayerOnMap(const FVector2D& Me, const FVector2D& Fwd, float DotSize);
	void DrawMinimap(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** Multiplayer (both phones): the minimap of the map being played. */
	void DrawMultiMinimap(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	/** Mission 1 until the player's first kill: a red arrow turning towards the closest enemy + how far away it is. */
	void DrawEnemyPointer(const class ALakeGameMode* GM, const class AFPSCharacter* C);
	void DrawBriefing(const class ALakeGameMode* GM);
	void DrawAllyBar(const FVector& Head, float Health, float MaxHealth, const FString& Label, const FLinearColor& Color);
	void Triangle(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color);
	void Slider(const FBox2D& Track, float Value, bool bEnabled);
	void DrawBuildInfo(bool bInMenu);
	void AddButton(const FBox2D& Rect, const FString& Label, EMenuButton Button, int32 Index = 0, bool bPrimary = false, bool bEnabled = true, float TextScale = 1.6f);

	void Circle(const FVector2D& Center, float Radius, const FLinearColor& Color, int32 Sides = 32);
	void Ring(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness = 3.f, int32 Sides = 24);
	void Text(const FString& S, const FVector2D& Pos, float Scale, const FLinearColor& Color, bool bCentered = true);
	/** Text without the drop shadow, with a thin light outline (the big black "Mission 1"). */
	void OutlinedText(const FString& S, const FVector2D& Pos, float Scale, const FLinearColor& Color, const FLinearColor& Outline);
	void Button(const FBox2D& Rect, const FString& Label, bool bPrimary, bool bEnabled = true, float TextScale = 1.6f);
	void Line(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness);

	struct FMenuHit
	{
		FBox2D Rect;
		EMenuButton Button = EMenuButton::None;
		int32 Index = 0;
	};

	bool bMenuVisible = false;
	FBox2D NewGameRect = FBox2D(ForceInit);
	/** Every menu button drawn this frame (tap targets). */
	TArray<FMenuHit> MenuButtons;
	enum class ESlider : uint8 { Sound, Music, Sensitivity, Difficulty, EnemyCount, MoneyGain, Count };
	/** Where the sliders on screen now are (not valid = not on this screen, can't be dragged). */
	FBox2D SliderTracks[int32(ESlider::Count)];
	/** The area round slider i that reacts to a finger. */
	FBox2D SliderGrab(int32 i) const;
	EMenuButton DifficultyFor = EMenuButton::None;
	int32 DifficultyForIndex = 0;
	EMenuScreen DifficultyFrom = EMenuScreen::None;
	float DifficultyBefore = 0.f, EnemyCountBefore = 0.f, MoneyBefore = 0.f;
	FBox2D PauseRect = FBox2D(ForceInit);
	FBox2D CharacterStageRect = FBox2D(ForceInit);
	/** The 20 x 20 colours as drawn last (invalid: not on the screen). */
	FBox2D CharacterPaletteRect = FBox2D(ForceInit);
	bool PickCharacterColor(const FVector2D& ScreenPos);
	void DrawPalette(const FBox2D& Rect, int32 Selected);
	EMenuScreen Screen = EMenuScreen::None;
	FString Typed;
	bool bShift = true;
	FString Notice;
	bool bNoticeGood = true;
	double NoticeTime = -100.0;
	float UIScale = 1.f;
	float SafeLeft = 0.f, SafeRight = 0.f;
	FFpsCounter FpsCounter;
	/** The survival map pictures (loaded on first use; null if missing = a plain dark card). */
	UPROPERTY(Transient) TMap<FName, TObjectPtr<class UTexture2D>> MapPictures;
	/** Guns & Monsters main menu logo (/Game/UI/T_GameLogo). */
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> GameLogoTex;
	bool bTriedLoadGameLogo = false;
};
