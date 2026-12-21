#include "Audio/GameAudio.h"

#include "Audio/SoundSynth.h"
#include "Game/GameSettings.h"
#include "Sound/SoundWave.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Player/Footsteps.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	constexpr int32 NumVoices = 20;
	constexpr int32 VoiceVariants = 4;
}

bool EnemySounds::ShouldGrunt(EVoiceKind Kind, float Damage, float HealthAfter, float MaxHealth)
{
	if (Damage <= 0.f || HealthAfter <= 0.f)
	{
		return false; // a dying one yells instead
	}
	if (Kind != EVoiceKind::Giant)
	{
		return true;
	}
	const float Max = FMath::Max(MaxHealth, 1.f);
	return HealthAfter < 0.4f * Max || Damage > 0.1f * Max;
}

AGameAudio::AGameAudio()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	PrimaryActorTick.bTickEvenWhenPaused = true; // menu sounds play while paused
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AGameAudio* AGameAudio::Get(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	if (TActorIterator<AGameAudio> It(World); It)
	{
		return *It;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AGameAudio>(AGameAudio::StaticClass(), FTransform::Identity, P);
}

void AGameAudio::EnsureSounds()
{
	if (bSoundsReady)
	{
		return;
	}
	bSoundsReady = true;
	// All synthesised once (a few hundred ms of samples each, ~2 MB in all).
	for (int32 W = 0; W < int32(EWeapon::Count); ++W)
	{
		GunSounds.Add(SoundSynth::GunShot(EWeapon(W)));
	}
	StepSounds.SetNum(int32(Footsteps::ESurface::Count));
	for (int32 S = 0; S < StepSounds.Num(); ++S)
	{
		for (int32 V = 0; V < Footsteps::Variants; ++V)
		{
			StepSounds[S].Add(Footsteps::Synthesize(Footsteps::ESurface(S), V));
		}
	}
	YellSounds.SetNum(3);
	HurtSounds.SetNum(3);
	for (int32 V = 0; V < VoiceVariants; ++V)
	{
		const SoundSynth::FVoice Kinds[3] = { SoundSynth::CreatureVoice(V), SoundSynth::GiantVoice(V), SoundSynth::SnakeVoice(V) };
		for (int32 K = 0; K < 3; ++K)
		{
			YellSounds[K].Add(SoundSynth::DeathYell(Kinds[K], V));
			HurtSounds[K].Add(SoundSynth::HurtGrunt(Kinds[K], V));
		}
		HissSounds.Add(SoundSynth::Hiss(V));
	}
	ImpactSounds.SetNum(int32(SoundSynth::EImpactSound::Count));
	for (int32 S = 0; S < ImpactSounds.Num(); ++S)
	{
		for (int32 V = 0; V < 3; ++V)
		{
			ImpactSounds[S].Add(SoundSynth::Impact(SoundSynth::EImpactSound(S), V));
		}
	}
	LastImpactTime.Init(-1.0, ImpactSounds.Num());
	WallRiseSound = SoundSynth::WallRise();
	for (int32 V = 0; V < 2; ++V)
	{
		RoarSounds.Add(SoundSynth::GiantRoar(V));
		ExplosionSounds.Add(SoundSynth::Explosion(V));
	}
	ShopSounds.Add(SoundSynth::CoinsSell());
	ShopSounds.Add(SoundSynth::CoinsPour());
	ShopSounds.Add(SoundSynth::UpgradeDone());
}

void AGameAudio::Play(const TArray<int16>& Pcm, float Volume, bool bSpatial, const FVector& Where, float FalloffCm, bool bUi)
{
	Volume *= FGameSettings::Get().EffectiveSoundVolume();
	if (Pcm.Num() == 0 || !GetWorld() || Volume <= 0.f)
	{
		return;
	}
	if (Voices.Num() == 0)
	{
		for (int32 i = 0; i < NumVoices; ++i)
		{
			UAudioComponent* C = NewObject<UAudioComponent>(this);
			C->SetupAttachment(GetRootComponent());
			C->bAutoActivate = false;
			C->SetUsingAbsoluteLocation(true);
			C->RegisterComponent();
			Voices.Add(C);
		}
		Slots.SetNum(NumVoices);
	}
	const double Now = GetWorld()->GetRealTimeSeconds();
	// A free voice, or else the one that started longest ago.
	int32 Index = NextVoice;
	for (int32 k = 0; k < Voices.Num(); ++k)
	{
		const int32 Try = (NextVoice + k) % Voices.Num();
		if (Slots[Try].EndTime <= Now)
		{
			Index = Try;
			break;
		}
	}
	NextVoice = (Index + 1) % Voices.Num();
	// A fresh procedural wave per sound: the samples are queued into it and it plays them once.
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(SoundSynth::SampleRate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));

	UAudioComponent* C = Voices[Index];
	C->Stop();
	C->bIsUISound = bUi;
	C->bAllowSpatialization = bSpatial;
	C->bOverrideAttenuation = bSpatial;
	if (bSpatial)
	{
		// Loud near by, fading out over ~60 m.
		FSoundAttenuationSettings& A = C->AttenuationOverrides;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(600.f, 0.f, 0.f);
		A.FalloffDistance = FalloffCm;
		C->SetWorldLocation(Where);
	}
	C->SetVolumeMultiplier(Volume);
	C->SetSound(Wave);
	C->Play();
	Slots[Index].EndTime = Now + Pcm.Num() / double(SoundSynth::SampleRate) + 0.05;
}

void AGameAudio::BeginPlay()
{
	Super::BeginPlay();
	// Background music (a public-domain recording, see CLAUDE.md), looping quietly under everything, menu included.
	if (USoundWave* Music = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/S_Lacrimosa_Karajan_1960.S_Lacrimosa_Karajan_1960")))
	{
		MusicComp = NewObject<UAudioComponent>(this);
		MusicComp->SetupAttachment(GetRootComponent());
		MusicComp->bAutoActivate = false;
		MusicComp->bAllowSpatialization = false;
		MusicComp->bIsUISound = true; // keeps playing while the game is paused
		MusicComp->SetSound(Music);
		MusicComp->RegisterComponent();
	}
	ApplyMusicVolume();
}

void AGameAudio::ApplyMusicVolume()
{
	if (!MusicComp)
	{
		return;
	}
	const float V = FGameSettings::Get().EffectiveMusicVolume() * 0.7f;
	if (V <= 0.f)
	{
		MusicComp->Stop();
		return;
	}
	MusicComp->SetVolumeMultiplier(V);
	if (!MusicComp->IsPlaying())
	{
		MusicComp->Play();
	}
}

void AGameAudio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Procedural waves would play silence for ever: stop each voice once its sound is over.
	const double Now = GetWorld()->GetRealTimeSeconds();
	for (int32 i = 0; i < Voices.Num(); ++i)
	{
		if (Slots[i].EndTime > 0.0 && Slots[i].EndTime <= Now)
		{
			Slots[i].EndTime = 0.0;
			Voices[i]->Stop();
		}
	}
}

void AGameAudio::PlayGunShot(EWeapon Weapon)
{
	EnsureSounds();
	if (GunSounds.IsValidIndex(int32(Weapon)))
	{
		Play(GunSounds[int32(Weapon)], 0.85f, false);
	}
}

void AGameAudio::PlayGunShotAt(EWeapon Weapon, const FVector& Where)
{
	EnsureSounds();
	if (GunSounds.IsValidIndex(int32(Weapon)))
	{
		Play(GunSounds[int32(Weapon)], 0.55f, true, Where, 8000.f);
	}
}

void AGameAudio::PlayFootstep(int32 Surface)
{
	EnsureSounds();
	if (StepSounds.IsValidIndex(Surface))
	{
		Play(StepSounds[Surface][FMath::RandRange(0, Footsteps::Variants - 1)], 0.7f, false);
	}
}

void AGameAudio::PlayImpact(SoundSynth::EImpactSound Sound, const FVector& Where)
{
	EnsureSounds();
	const int32 S = int32(Sound);
	if (!ImpactSounds.IsValidIndex(S))
	{
		return;
	}
	// A shotgun blast lands 9 pellets at once: one sound per kind is enough.
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastImpactTime[S] < 0.06)
	{
		return;
	}
	LastImpactTime[S] = Now;
	Play(ImpactSounds[S][FMath::RandRange(0, ImpactSounds[S].Num() - 1)], 1.f, true, Where);
}

void AGameAudio::PlayWallRise(const FVector& Where)
{
	EnsureSounds();
	Play(WallRiseSound, 1.f, true, Where);
}

void AGameAudio::PlayDeathYell(EVoiceKind Kind, const FVector& Where)
{
	EnsureSounds();
	const TArray<TArray<int16>>& Set = YellSounds[int32(Kind)];
	Play(Set[FMath::RandRange(0, Set.Num() - 1)], Kind == EVoiceKind::Giant ? 1.f : 0.9f, true, Where);
	if (Kind == EVoiceKind::Snake)
	{
		PlayHiss(Where);
	}
}

void AGameAudio::PlayHurt(EVoiceKind Kind, const FVector& Where)
{
	EnsureSounds();
	const TArray<TArray<int16>>& Set = HurtSounds[int32(Kind)];
	Play(Set[FMath::RandRange(0, Set.Num() - 1)], 0.8f, true, Where);
}

void AGameAudio::PlayHiss(const FVector& Where)
{
	EnsureSounds();
	Play(HissSounds[FMath::RandRange(0, HissSounds.Num() - 1)], 0.8f, true, Where);
}

void AGameAudio::PlayRoar(const FVector& Where, float Volume)
{
	EnsureSounds();
	// Falls off over 700 m: the map is ~600 m across, so it is heard everywhere, louder near the giant.
	Play(RoarSounds[FMath::RandRange(0, RoarSounds.Num() - 1)], Volume, true, Where, 70000.f);
}

void AGameAudio::PlayExplosion(const FVector& Where, float RadiusCm)
{
	EnsureSounds();
	Play(ExplosionSounds[FMath::RandRange(0, ExplosionSounds.Num() - 1)], FMath::Clamp(RadiusCm / 500.f, 0.8f, 1.5f), true, Where, 25000.f);
}

void AGameAudio::PlayShop(EShopSound Sound)
{
	EnsureSounds();
	if (ShopSounds.IsValidIndex(int32(Sound)))
	{
		Play(ShopSounds[int32(Sound)], 0.9f, false, FVector::ZeroVector, 6000.f, true);
	}
}
