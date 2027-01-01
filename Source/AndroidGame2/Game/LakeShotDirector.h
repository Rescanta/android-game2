#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LakeShotDirector.generated.h"

class ACameraActor;
class AEnemyCreature;

/**
 * Development aid: with -lakeshots on the command line the game takes a fixed set of screenshots
 * (yard view, house, overview, far shore, the creature normal + surprised) into Saved/Screenshots/ and quits.
 * Lets the map and characters be checked offscreen without a window or a phone.
 */
UCLASS(NotPlaceable)
class ANDROIDGAME2_API ALakeShotDirector : public AActor
{
	GENERATED_BODY()

public:
	ALakeShotDirector();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static bool IsRequested();
	/** Shot 19y (NEW GAME after a death) reloads the map, which ends the director: these take its pictures and quit. */
	static void ShootAfterReload(class ALakeGameMode* GM);
	/** The HUD stays hidden during the world shots; the last shots show the menu and the in-game HUD. */
	static bool IsHudHidden() { return IsRequested() && bHideHud; }
	static void ShowHud() { bHideHud = false; }

private:
	struct FShot
	{
		FString Name;
		FTransform View;
		bool bCreature = false;
		bool bSurprised = false;
		int32 Extra = -1; // index into Extras: another enemy kind shown in this shot
		int32 HudMode = 0; // 0 = none, 1 = menu, 2 = playing (touch HUD)
		int32 FireWeapon = -1; // playing: the player takes this weapon (EWeapon) and fires it once
		float Pitch = 0.f;     // ... looking this far up (+) / down (-)
		float Delay = 1.2f;    // seconds from the shot's set-up to the screenshot
		bool bKillExtra = false; // the Extra dies as the shot is set up (death fall)
		// playing: 1 = pause menu, 2 = settings, 3 = codes, 4 = save, 5 = end of day, 6 = shop (upgrade), 7 = shop (buy), 8 = load
		int32 MenuScreen = 0;
		float HutSeconds = -1.f; // >= 0: the hut on chicken legs is shown frozen this far into its walk (AChickenHut::ShowAt)
		int32 Special = 0;     // playing: 1 = get hit by two creatures (damage arrows), 2 = skip to the last 2 minutes; 5 = Castle Defence gate giant (camera), 6 = the broken gate a day later, 8 = strike a tree down, 9-11 = Lake day 14: briefing, bow giant, brute; 12 = the castle's boss brute at the gate, 13-15 = Lake day 14's ending, 16 = a giant's arrow, 17 = the player at View with the castle map, 18-19 = day 14's archers in the hut, 20 = castle day 8's fire breathers, 21-22 = the dash button, ready and used, 50-51 = day 14's crocodile looked at / killed, 53 = its fire breathers looked at, 31 = the archers in the hut (days 5-9), 32-33 = LakeDay's briefing / that day being played, 60-64 = one of the labyrinth's enemies, 66 = its enemies in real play, 67 = the player dies there, 80-81 = one of the player's landmines, lying there / blowing up, 70-74 = two big ones fighting (-shots=fight; bCreature = go on with the same two)
		int32 LakeDay = 0;     // Special 32, 33
		float Fov = 80.f;
		int32 CloseHand = 0; // the camera goes to the Extra's hand: 1 = right, 2 = left; View = where it looks from, relative to that hand
		int32 HouseRuined = -1; // -1 = unchanged, 0 = intact 2-storey brick house, 1 = day-3+ giant-destroyed ruins
	};
	void Setup();
	/** LANDMINES: the map to choose their places on (menu shots 39-41, one after the other). */
	/** LANDMINES: the walk before the mission, its places marked by pressing FIRE. */
	void SetUpPlantingForShots(class APlayerController* PC, class ALakeGameMode* GM, int32 Way);
	void ApplyShot(const FShot& Shot);
	void AimAtHand(const FShot& Shot);
	/** Shots grip_* (only when named: -shots=grip): everybody who carries a weapon, close up from the front and both sides. */
	void AddGripShots(const FVector& Feet, const FVector& Front);

	static bool bHideHud;
	int32 TreeToFell = -1;
	TArray<FShot> Shots;
	int32 Index = -1;
	float Timer = 0.f;
	bool bCaptured = false;

	/** -hutvideo: frames of the hut on chicken legs walking off its stair, 1/30 s of its walk apart (tools/hut-video.sh). */
	void TickHutVideo(float DeltaSeconds);
	bool bHutVideo = false;
	float VideoStart = 0.f;  // hut walk seconds at frame 0
	int32 VideoFrames = 0;
	int32 VideoFrame = 0;
	float VideoSettle = 0.f;
	bool bVideoPending = false;
	FVector VideoCamera = FVector::ZeroVector;
	float VideoLookZ = 0.f;

	/** Special 70+: the confused one of the two fighting (the pictures are taken as its blows land). */
	TWeakObjectPtr<AEnemyCreature> Fighter;

	UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
	UPROPERTY(Transient) TObjectPtr<AEnemyCreature> Model;
	/** Archer, giant, flyer, snake: one shot each. */
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> Extras;
};
