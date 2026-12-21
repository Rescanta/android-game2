#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Audio/SoundSynth.h"
#include "Player/Weapons.h"
#include "GameAudio.generated.h"

class UAudioComponent;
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
 * One per world: plays the synthesised sounds (SoundSynth, Footsteps) through a small pool of voices, each a
 * procedural sound wave fed with the samples. 2D for the player's own sounds, 3D (fading with distance) for creatures.
 */
UCLASS()
class ANDROIDGAME2_API AGameAudio : public AActor
{
	GENERATED_BODY()

public:
	AGameAudio();

	static AGameAudio* Get(UWorld* World);

	void PlayGunShot(EWeapon Weapon);
	/** Someone else's shot (the ally): at Where, quieter with distance. */
	void PlayGunShotAt(EWeapon Weapon, const FVector& Where);
	void PlayFootstep(int32 Surface);
	void PlayWallRise(const FVector& Where);
	void PlayDeathYell(EVoiceKind Kind, const FVector& Where);
	void PlayHurt(EVoiceKind Kind, const FVector& Where);
	void PlayHiss(const FVector& Where);
	void PlayImpact(SoundSynth::EImpactSound Sound, const FVector& Where);
	/** A giant's roar on first seeing the player: loud enough to carry across the whole map. */
	void PlayRoar(const FVector& Where, float Volume = 1.6f);
	void PlayExplosion(const FVector& Where, float RadiusCm);
	enum class EShopSound : uint8 { Sell, Buy, Upgrade };
	/** Shop sounds (play while the game is paused). */
	void PlayShop(EShopSound Sound);

	virtual void Tick(float DeltaSeconds) override;
	/** Music on/off and loudness from FGameSettings (call after the settings change). */
	void ApplyMusicVolume();

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComp;

	/** bSpatial: at Where, quieter far away (silent past FalloffCm); otherwise straight into both ears. bUi: plays
	 *  while the game is paused (menus). */
	void Play(const TArray<int16>& Pcm, float Volume, bool bSpatial, const FVector& Where = FVector::ZeroVector, float FalloffCm = 6000.f, bool bUi = false);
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
	TArray<TArray<TArray<int16>>> StepSounds;     // [surface][variant]
	TArray<TArray<TArray<int16>>> YellSounds;     // [EVoiceKind][variant]
	TArray<TArray<TArray<int16>>> HurtSounds;     // [EVoiceKind][variant]
	TArray<TArray<int16>> HissSounds;
	TArray<TArray<TArray<int16>>> ImpactSounds;   // [EImpactSound][variant]
	TArray<double> LastImpactTime;
	TArray<int16> WallRiseSound;
	TArray<TArray<int16>> RoarSounds;
	TArray<TArray<int16>> ExplosionSounds;
	TArray<TArray<int16>> ShopSounds;          // [EShopSound]
};
