#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

/**
 * Every sound in the game is synthesised in code (no sound assets): cartoonish gun shots, the creatures' dying yells,
 * the snake's hiss. 16-bit mono PCM at SoundSynth::SampleRate. Plain C++, unit tested. Footsteps: Player/Footsteps.h.
 */
namespace SoundSynth
{
	constexpr int32 SampleRate = 22050;

	/** A goofy cartoon shot: "pew" (pistol), "ka-bloof" (shotgun), "pt-cheww" (sniper), "bwaamp" (blaster),
	 *  "bzzzt" (shock gun), "whoosh" (knife), "bloop-thunk" (wall gun). */
	ANDROIDGAME2_API TArray<int16> GunShot(EWeapon Weapon);
	/** Reloading, made to last Seconds (the gun's own reload time): magazine and slide, shells and pump, bolt, belt, power
	 *  cell... different for every kind of gun; for thrown things the next one being made ready (pin, match, beeps). */
	ANDROIDGAME2_API TArray<int16> Reload(EWeapon Weapon, float Seconds);
	/** What a bullet sounds like where it lands. */
	enum class EImpactSound : uint8 { Flesh, Dirt, Wall, Water, Glass, Count };
	/** "Thwap-squish", "thup", "tchak", "plip-bloop", "tink-tinkle". */
	ANDROIDGAME2_API TArray<int16> Impact(EImpactSound Sound, int32 Variant);

	/** Deep thud + rumble of a brick wall rising. */
	ANDROIDGAME2_API TArray<int16> WallRise();
	/** An invisible landmine under somebody's foot: a small dry metal "click-clack". */
	ANDROIDGAME2_API TArray<int16> MineClick();
	/** The giant's bow: a deep plucked string and the whoosh of the huge arrow. */
	ANDROIDGAME2_API TArray<int16> BowShot();
	/** The fire flyer blows: a "whoomp" as it catches, then a roaring, crackling jet for as long as FFireBreath blows. */
	ANDROIDGAME2_API TArray<int16> FireBreath();

	/** Voice of a dying creature. Giants: far deeper (lower pitch and a bigger "throat"). */
	struct FVoice
	{
		float PitchHz = 230.f;    // where the yell starts
		float ThroatScale = 1.f;  // formant frequencies x this (lower = bigger creature)
		float Seconds = 0.85f;
		float Rasp = 0.25f;       // breathy noise mixed in (snakes: lots)
	};
	ANDROIDGAME2_API FVoice CreatureVoice(int32 Variant);
	ANDROIDGAME2_API FVoice GiantVoice(int32 Variant);
	ANDROIDGAME2_API FVoice SnakeVoice(int32 Variant);
	/** "Aaaahgh": an open "aa" that chokes off into a raspy "gh", the pitch cracking up then falling. */
	ANDROIDGAME2_API TArray<int16> DeathYell(const FVoice& Voice, int32 Variant);

	/** A short pained "Ugh!" when hit. */
	ANDROIDGAME2_API TArray<int16> HurtGrunt(const FVoice& Voice, int32 Variant);

	/** A snake's "ssssss". */
	ANDROIDGAME2_API TArray<int16> Hiss(int32 Variant);
	/** The golden anaconda's roar: a deep, guttural reptilian bellow fused with a ferocious hissing snarl. */
	ANDROIDGAME2_API TArray<int16> AnacondaRoar(int32 Variant);

	/** A giant mosquito's whining "nnnzzzz", exactly MosquitoBuzzSeconds long and SEAMLESS: played on a loop (every
	 *  partial and wobble fits a whole number of cycles in it, so the end joins the start without a click). */
	constexpr float MosquitoBuzzSeconds = 1.f;
	constexpr float MosquitoBuzzHz = 440.f;
	ANDROIDGAME2_API TArray<int16> MosquitoBuzz();

	/** A giant spotting the player: a long, very deep "AAAAAGGHHAA" roar, heard across the map. */
	ANDROIDGAME2_API TArray<int16> GiantRoar(int32 Variant);
	/** CASTLE DEFENCE, a giant breaking in. All three are pushed hard (dense, saturated) with plenty of middle, so they
	 *  stay loud and frightening on a phone's small speaker.
	 *  Slam: a club the size of a tree on an oak gate - a chest-hitting boom, wood cracking, iron bars rattling, the
	 *  stone hall ringing after it. Roar: right behind the door - a tearing, two-voiced howl that breaks into a scream
	 *  and sinks to a growl. Burst: the gate explodes into splinters, timbers and bars crashing down. */
	ANDROIDGAME2_API TArray<int16> GateSlam(int32 Variant);
	ANDROIDGAME2_API TArray<int16> GateRoar(int32 Variant);
	ANDROIDGAME2_API TArray<int16> GateBurst();
	/** A big cartoon "KA-BOOM" (rocket, grenades, dynamite, C4). */
	ANDROIDGAME2_API TArray<int16> Explosion(int32 Variant);

	/** Shop: selling - a few gold coins dropped one by one, "ching ching ching". */
	ANDROIDGAME2_API TArray<int16> CoinsSell();
	/** Shop: buying - a bag of gold emptied out, a rush of coins pouring and settling. */
	ANDROIDGAME2_API TArray<int16> CoinsPour();
	/** Shop: upgrading - a hammer "clank" on metal and a rising sparkle. */
	ANDROIDGAME2_API TArray<int16> UpgradeDone();

	/** ~5-second heroic victory fanfare (brass + timpani + shimmering bells). */
	ANDROIDGAME2_API TArray<int16> VictoryFanfare();
	/** Crisp kill / assist confirmation chime (played when an enemy dies by or with the assist of the player). */
	ANDROIDGAME2_API TArray<int16> KillConfirm(bool bAssist);

	/** Loudest sample (0..32767), for tests. */
	ANDROIDGAME2_API int32 Peak(const TArray<int16>& Pcm);
	/** Average loudness (root mean square, 0..32767), for tests. */
	ANDROIDGAME2_API float Loudness(const TArray<int16>& Pcm);
	/** Rough pitch from zero crossings per second (tests compare voices). */
	ANDROIDGAME2_API float ZeroCrossingRate(const TArray<int16>& Pcm);
}
