#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Audio/MusicRules.h"
#include "Audio/SoundSynth.h"
#include "Player/Weapons.h"
#include "GameAudio.generated.h"

class UAudioComponent;
class USoundWave;
class USoundWaveProcedural;
class AEnemyBase;

/** Which creature is making a noise (picks the voice). */
enum class EVoiceKind : uint8 { Creature, Giant, Snake };

/** When a creature cries out on being hit (plain C++, tested). */
namespace EnemySounds
{
	/** Giants are tough: they only grunt when hurt badly (below 40% health) or hit hard (over 10% of it in one go).
	 *  The others grunt on every hit. HealthAfter = health left after the hit. */
	ANDROIDGAME2_API bool ShouldGrunt(EVoiceKind Kind, float Damage, float HealthAfter, float MaxHealth);
	/** Seconds before the same creature may grunt again (a shotgun blast is 9 hits at once). */
	constexpr float GruntCooldown = 0.35f;
}

/**
 * One per world: plays the synthesised sounds (SoundSynth, Footsteps) through a small pool of voices, and
 * manages looping 16-bit-style background music (Lake / Castle Defence + Intense variants when <30% HP with
 * remaining enemies) as well as optional user-added custom WAV music from Settings.
 */
UCLASS()
class ANDROIDGAME2_API AGameAudio : public AActor
{
	GENERATED_BODY()

public:
	AGameAudio();

	static AGameAudio* Get(UWorld* World);

	void PlayGunShot(EWeapon Weapon);
	/** The gun in hand is being reloaded (takes Seconds); StopReload: it was put away before that was done. */
	void PlayReload(EWeapon Weapon, float Seconds);
	void StopReload();
	/** Someone else's shot (the ally): at Where, quieter with distance. */
	void PlayGunShotAt(EWeapon Weapon, const FVector& Where);
	void PlayFootstep(int32 Surface);
	void PlayWallRise(const FVector& Where);
	/** Somebody has stepped on an invisible landmine. */
	void PlayMineClick(const FVector& Where);
	/** The giant's bow: heard right across the lake. */
	void PlayBowShot(const FVector& Where);
	void PlayFireBreath(const FVector& Where);
	void PlayDeathYell(EVoiceKind Kind, const FVector& Where);
	void PlayHurt(EVoiceKind Kind, const FVector& Where);
	void PlayHiss(const FVector& Where);
	void PlayImpact(SoundSynth::EImpactSound Sound, const FVector& Where);
	/** A giant's roar on first seeing the player: loud enough to carry across the whole map. */
	void PlayRoar(const FVector& Where, float Volume = 1.6f);
	/** The golden anaconda's roar: deep reptilian bellow + hiss, carries across the map. */
	void PlayAnacondaRoar(const FVector& Where, float Volume = 1.6f);
	void PlayExplosion(const FVector& Where, float RadiusCm);
	/** CASTLE DEFENCE, a giant breaking in: his blows on the gate, his roars behind it, the gate bursting. Heard loudly all
	 *  over the castle. PrepareGateSounds makes them beforehand (they are only synthesised in that mode). */
	void PrepareGateSounds();
	void PlayGateSlam(const FVector& Where);
	void PlayGateRoar(const FVector& Where, float Volume);
	void PlayGateBurst(const FVector& Where);
	/** The giant mosquito's seamless buzz loop (SoundSynth::MosquitoBuzz, made once). */
	const TArray<int16>& GetMosquitoBuzz();
	/** Loudness for a looping effect the caller plays itself (the sound settings x Volume). */
	static float EffectVolume(float Volume);
	enum class EShopSound : uint8 { Sell, Buy, Upgrade };
	/** Shop sounds (play while the game is paused). */
	void PlayShop(EShopSound Sound);
	/** ~5 s victory fanfare (plays even while paused). */
	void PlayVictory();
	/** Crisp kill / assist confirmation sound. */
	void PlayKillConfirm(bool bAssist);

	virtual void Tick(float DeltaSeconds) override;
	/** Music on/off and loudness from FGameSettings (call after the settings change). */
	void ApplyMusicVolume();
	/** Re-evaluate active music track immediately (e.g. after adding or removing custom music). */
	void RefreshMusic();
	/** Stops and closes any active custom music file handle, deletes the file, and switches back to built-in music. */
	void RemoveCustomMusic();
	/** Currently active music track (for diagnostics & tests). */
	EMusicTrack GetActiveMusicTrack() const { return ActiveTrack; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Two alternating 2D UI audio components for smooth crossfades between tracks. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicA;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicB;
	UPROPERTY(Transient)
	TMap<uint8, TObjectPtr<USoundWave>> MusicWaves;
	UPROPERTY(Transient)
	TObjectPtr<USoundWaveProcedural> CustomMusicWave;

	bool bMusicAIsActive = true;
	float MusicFadeAlpha = 1.f;
	/** Seconds since the music was last looked after (20 times a second is enough). */
	float MusicWait = 0.f;
	EMusicTrack ActiveTrack = EMusicTrack::None;
	FString ActiveCustomPath;
	bool bCustomLoadFailed = false;
	TUniquePtr<FArchive> CustomFile;
	FWavInfo CustomWavInfo;
	int64 CustomCursor = 0;

	UAudioComponent* ActiveMusicComp() const { return bMusicAIsActive ? MusicA : MusicB; }
	UAudioComponent* FadingMusicComp() const { return bMusicAIsActive ? MusicB : MusicA; }
	void EnsureMusicComponents();
	USoundWave* GetBuiltInWave(EMusicTrack Track);
	bool OpenCustomMusic(const FString& WavPath);
	void CloseCustomMusic();
	void PumpCustomMusic();
	void PollCustomMusicPicker();
	void UpdateMusic(float DeltaSeconds);
	void SwitchToTrack(EMusicTrack Desired, const FString& CustomPath);

	/** bSpatial: at Where, quieter far away (silent past FalloffCm); otherwise straight into both ears. bUi: plays
	 *  while the game is paused (menus). */
	UAudioComponent* Play(const TArray<int16>& Pcm, float Volume, bool bSpatial, const FVector& Where = FVector::ZeroVector, float FalloffCm = 6000.f, bool bUi = false);
	void EnsureSounds();

	struct FVoiceSlot
	{
		double EndTime = 0.0;
	};

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Voices;
	TArray<FVoiceSlot> Slots;
	int32 NextVoice = 0;

	bool bSoundsReady = false;
	TArray<TArray<int16>> GunSounds;              // [EWeapon]
	TMap<TPair<uint8, int32>, TArray<int16>> ReloadSounds; // (weapon, milliseconds), made when first needed
	TWeakObjectPtr<UAudioComponent> ReloadVoice;
	TWeakObjectPtr<USoundBase> ReloadWave; // the voice may be playing something else by now
	TArray<TArray<TArray<int16>>> StepSounds;     // [surface][variant]
	TArray<TArray<TArray<int16>>> YellSounds;     // [EVoiceKind][variant]
	TArray<TArray<TArray<int16>>> HurtSounds;     // [EVoiceKind][variant]
	TArray<TArray<int16>> HissSounds;
	TArray<TArray<TArray<int16>>> ImpactSounds;   // [EImpactSound][variant]
	TArray<double> LastImpactTime;
	TArray<int16> WallRiseSound;
	TArray<int16> MineClickSound;
	TArray<int16> BowShotSound;
	TArray<int16> FireBreathSound;
	TArray<TArray<int16>> RoarSounds;
	TArray<TArray<int16>> AnacondaRoarSounds;
	TArray<TArray<int16>> ExplosionSounds;
	TArray<TArray<int16>> GateSlamSounds;
	TArray<TArray<int16>> GateRoarSounds;
	TArray<int16> GateBurstSound;
	TArray<TArray<int16>> ShopSounds;          // [EShopSound]
	TArray<int16> MosquitoBuzzSound;
	TArray<int16> VictorySound;
	TArray<int16> KillConfirmSound;
	TArray<int16> AssistConfirmSound;
};
