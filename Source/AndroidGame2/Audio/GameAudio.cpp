#include "Audio/GameAudio.h"

#include "Audio/CustomMusicPicker.h"
#include "Audio/SoundSynth.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "World/LakeWorld.h"
#include "Enemy/EnemyBase.h"
#include "Game/LakeGameState.h"
#include "Player/FPSCharacter.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Footsteps.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"
#include "UI/FPSHUD.h"

namespace
{
	constexpr int32 NumVoices = 20;
	constexpr int32 VoiceVariants = 4;
	constexpr float MusicBaseGain = 0.7f;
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
	// Menu & music go on while paused. No TickInterval: the engine never wakes an interval tick up again while the world is
	// paused (it reschedules them only in unpaused frames), so the music couldn't change in the shop or the briefing.
	PrimaryActorTick.bTickEvenWhenPaused = true;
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
	MineClickSound = SoundSynth::MineClick();
	BowShotSound = SoundSynth::BowShot();
	FireBreathSound = SoundSynth::FireBreath();
	for (int32 V = 0; V < 2; ++V)
	{
		RoarSounds.Add(SoundSynth::GiantRoar(V));
		AnacondaRoarSounds.Add(SoundSynth::AnacondaRoar(V));
		ExplosionSounds.Add(SoundSynth::Explosion(V));
	}
	ShopSounds.Add(SoundSynth::CoinsSell());
	ShopSounds.Add(SoundSynth::CoinsPour());
	ShopSounds.Add(SoundSynth::UpgradeDone());
	VictorySound = SoundSynth::VictoryFanfare();
	KillConfirmSound = SoundSynth::KillConfirm(false);
	AssistConfirmSound = SoundSynth::KillConfirm(true);
}

const TArray<int16>& AGameAudio::GetMosquitoBuzz()
{
	if (MosquitoBuzzSound.Num() == 0)
	{
		MosquitoBuzzSound = SoundSynth::MosquitoBuzz();
	}
	return MosquitoBuzzSound;
}

float AGameAudio::EffectVolume(float Volume)
{
	return Volume * FGameSettings::Get().EffectiveSoundVolume();
}

UAudioComponent* AGameAudio::Play(const TArray<int16>& Pcm, float Volume, bool bSpatial, const FVector& Where, float FalloffCm, bool bUi)
{
	Volume *= FGameSettings::Get().EffectiveSoundVolume();
	if (Pcm.Num() == 0 || !GetWorld() || Volume <= 0.f)
	{
		return nullptr;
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
	return C;
}

void AGameAudio::EnsureMusicComponents()
{
	auto MakeComp = [this]() -> UAudioComponent*
	{
		UAudioComponent* C = NewObject<UAudioComponent>(this);
		C->SetupAttachment(GetRootComponent());
		C->bAutoActivate = false;
		C->bAllowSpatialization = false;
		C->bIsUISound = true; // keeps playing while the game is paused
		C->RegisterComponent();
		return C;
	};
	if (!MusicA)
	{
		MusicA = MakeComp();
	}
	if (!MusicB)
	{
		MusicB = MakeComp();
	}
}

USoundWave* AGameAudio::GetBuiltInWave(EMusicTrack Track)
{
	if (const TObjectPtr<USoundWave>* Found = MusicWaves.Find(uint8(Track)))
	{
		return Found->Get();
	}
	const TCHAR* Path = MusicRules::AssetPath(Track);
	if (!Path || !Path[0])
	{
		return nullptr;
	}
	USoundWave* Wave = LoadObject<USoundWave>(nullptr, Path);
	if (Wave)
	{
		Wave->bLooping = true;
		MusicWaves.Add(uint8(Track), Wave);
	}
	return Wave;
}

void AGameAudio::CloseCustomMusic()
{
	CustomFile.Reset();
	CustomMusicWave = nullptr;
	CustomWavInfo = FWavInfo();
	CustomCursor = 0;
}

bool AGameAudio::OpenCustomMusic(const FString& WavPath)
{
	CloseCustomMusic();
	if (WavPath.IsEmpty())
	{
		return false;
	}
	TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*WavPath));
	if (!Reader)
	{
		return false;
	}
	const int64 FileSize = Reader->TotalSize();
	if (FileSize < 44)
	{
		return false;
	}
	const int64 ProbeLen = FMath::Min<int64>(FileSize, 4096);
	TArray<uint8> Probe;
	Probe.SetNumUninitialized(int32(ProbeLen));
	Reader->Serialize(Probe.GetData(), ProbeLen);

	FWavInfo Info;
	if (!MusicRules::ParseWavHeader(Probe.GetData(), Probe.Num(), Info, FileSize))
	{
		return false;
	}

	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(Info.SampleRate);
	Wave->NumChannels = Info.NumChannels;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Music;
	Wave->bLooping = false; // we feed seamless wrapping chunks in PumpCustomMusic()

	CustomFile = MoveTemp(Reader);
	CustomWavInfo = Info;
	CustomCursor = 0;
	CustomMusicWave = Wave;
	PumpCustomMusic();
	return true;
}

void AGameAudio::PumpCustomMusic()
{
	if (!CustomFile || !CustomMusicWave || !CustomWavInfo.IsValid())
	{
		return;
	}
	const int32 FrameBytes = CustomWavInfo.FrameBytes();
	const int32 BytesPerSec = CustomWavInfo.SampleRate * FrameBytes;
	const int32 LowWaterBytes = BytesPerSec;          // keep >= 1.0 s buffered
	const int32 ChunkBytes = FMath::Max(FrameBytes * 1024, (BytesPerSec / 2) - ((BytesPerSec / 2) % FrameBytes));

	TArray<uint8> Buf;
	int32 Safety = 4;
	while (CustomMusicWave->GetAvailableAudioByteCount() < LowWaterBytes && Safety-- > 0)
	{
		Buf.SetNumUninitialized(ChunkBytes);
		int64 Written = 0;
		while (Written < ChunkBytes)
		{
			const int64 LeftInFile = CustomWavInfo.DataSize - CustomCursor;
			if (LeftInFile <= 0)
			{
				CustomCursor = 0;
				continue;
			}
			const int64 ToRead = FMath::Min<int64>(ChunkBytes - Written, LeftInFile);
			CustomFile->Seek(CustomWavInfo.DataOffset + CustomCursor);
			CustomFile->Serialize(Buf.GetData() + Written, ToRead);
			Written += ToRead;
			CustomCursor += ToRead;
			if (CustomCursor >= CustomWavInfo.DataSize)
			{
				CustomCursor = 0;
			}
		}
		CustomMusicWave->QueueAudio(Buf.GetData(), Buf.Num());
	}
}

void AGameAudio::SwitchToTrack(EMusicTrack Desired, const FString& CustomPath)
{
	EnsureMusicComponents();
	USoundBase* NewSound = nullptr;
	if (Desired == EMusicTrack::Custom)
	{
		if (OpenCustomMusic(CustomPath))
		{
			NewSound = CustomMusicWave;
			ActiveCustomPath = CustomPath;
		}
		else
		{
			bCustomLoadFailed = true;
			ActiveCustomPath.Reset();
			return;
		}
	}
	else
	{
		CloseCustomMusic();
		ActiveCustomPath.Reset();
		NewSound = GetBuiltInWave(Desired);
	}

	const bool bFirstTrack = (ActiveTrack == EMusicTrack::None);
	ActiveTrack = Desired;

	// Swap active/fading slots so the previous track fades out smoothly while the new one fades in.
	if (!bFirstTrack)
	{
		bMusicAIsActive = !bMusicAIsActive;
		MusicFadeAlpha = 0.f;
	}
	else
	{
		MusicFadeAlpha = 1.f;
	}

	UAudioComponent* Active = ActiveMusicComp();
	if (Active)
	{
		Active->Stop();
		Active->SetSound(NewSound);
		const float V = FGameSettings::Get().EffectiveMusicVolume() * MusicBaseGain;
		if (NewSound && V > 0.f)
		{
			Active->SetVolumeMultiplier(FMath::Max(0.001f, V * MusicFadeAlpha));
			Active->Play();
		}
	}
}

void AGameAudio::PollCustomMusicPicker()
{
	FCustomMusicPickResult Res;
	if (!CustomMusicPicker::ConsumeResult(Res))
	{
		return;
	}
	AFPSHUD* HUD = nullptr;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		HUD = PC->GetHUD<AFPSHUD>();
	}
	if (Res.bSuccess)
	{
		FGameSettings& Settings = FGameSettings::Get();
		const FString OldPath = Settings.CustomMusicPath;
		CloseCustomMusic();
		Settings.SetCustomMusic(Res.WavPath, Res.DisplayName);
		Settings.Save();
		if (!OldPath.IsEmpty() && OldPath != Res.WavPath)
		{
			CustomMusicPicker::DeleteCustomMusicFile(OldPath);
		}
		bCustomLoadFailed = false;
		RefreshMusic();
		if (HUD)
		{
			HUD->SetNotice(FString::Printf(TEXT("Custom music set: %s"), *MusicRules::FormatDisplayName(Res.DisplayName, 24)), true);
		}
	}
	else if (!Res.bCancelled && HUD)
	{
		HUD->SetNotice(Res.Error.IsEmpty() ? TEXT("Could not load audio file") : Res.Error, false);
	}
}

void AGameAudio::UpdateMusic(float DeltaSeconds)
{
	PollCustomMusicPicker();

	FMusicStateInput State;
	if (const ALakeGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ALakeGameMode>() : nullptr)
	{
		State = GM->GetMusicState();
	}
	else
	{
		// No game mode here: the phone that joined a MULTIPLAYER game.
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		State.Mode = Lake ? ALakeGameMode::MusicModeOf(Lake->GetMultiMap()) : EMusicMode::Nothingness;
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const AFPSCharacter* Player = PC ? Cast<AFPSCharacter>(PC->GetPawn()) : nullptr;
		if (const ALakeGameState* GS = ALakeGameState::Get(GetWorld()); GS && Player)
		{
			State.bPlaying = !GS->bWaiting && !GS->bGameOver && !GS->bVictory;
			State.Day = GS->Level;
			State.bBossActive = GS->Boss != nullptr;
			State.bPlayerAlive = !Player->IsDead();
			State.PlayerHealth = Player->GetHealth();
			State.PlayerMaxHealth = Player->GetMaxHealth();
			for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
			{
				State.RemainingEnemies += It->IsDead() ? 0 : 1;
			}
		}
	}

	const FGameSettings& Settings = FGameSettings::Get();
	if (Settings.CustomMusicPath != ActiveCustomPath)
	{
		bCustomLoadFailed = false;
	}
	State.bHasCustomMusic = Settings.HasCustomMusic() && !bCustomLoadFailed;

	EMusicTrack Desired = MusicRules::SelectTrack(State);
	if (Desired != ActiveTrack || (Desired == EMusicTrack::Custom && Settings.CustomMusicPath != ActiveCustomPath))
	{
		SwitchToTrack(Desired, Settings.CustomMusicPath);
		if (Desired == EMusicTrack::Custom && bCustomLoadFailed)
		{
			// Custom WAV was missing/invalid: fall back gracefully to the appropriate built-in track.
			State.bHasCustomMusic = false;
			Desired = MusicRules::SelectTrack(State);
			if (Desired != ActiveTrack)
			{
				SwitchToTrack(Desired, FString());
			}
		}
	}

	if (ActiveTrack == EMusicTrack::Custom && CustomMusicWave && CustomFile)
	{
		PumpCustomMusic();
	}

	if (MusicFadeAlpha < 1.f)
	{
		MusicFadeAlpha = FMath::Min(1.f, MusicFadeAlpha + DeltaSeconds / FMath::Max(0.05f, MusicRules::CrossfadeSeconds));
	}
	ApplyMusicVolume();
}

void AGameAudio::BeginPlay()
{
	Super::BeginPlay();
	EnsureMusicComponents();
	RefreshMusic();
}

void AGameAudio::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseCustomMusic();
	Super::EndPlay(EndPlayReason);
}

void AGameAudio::RefreshMusic()
{
	bCustomLoadFailed = false;
	UpdateMusic(0.f);
}

void AGameAudio::RemoveCustomMusic()
{
	FGameSettings& Settings = FGameSettings::Get();
	const FString OldPath = Settings.CustomMusicPath;
	if (UAudioComponent* Active = ActiveMusicComp(); Active && ActiveTrack == EMusicTrack::Custom)
	{
		Active->Stop();
		Active->SetSound(nullptr);
	}
	CloseCustomMusic();
	Settings.ClearCustomMusic();
	Settings.Save();
	CustomMusicPicker::DeleteCustomMusicFile(OldPath);
	bCustomLoadFailed = false;
	ActiveCustomPath.Reset();
	if (ActiveTrack == EMusicTrack::Custom)
	{
		ActiveTrack = EMusicTrack::None;
	}
	RefreshMusic();
}

void AGameAudio::ApplyMusicVolume()
{
	UAudioComponent* Active = ActiveMusicComp();
	UAudioComponent* Fading = FadingMusicComp();
	const float V = FGameSettings::Get().EffectiveMusicVolume() * MusicBaseGain;
	if (V <= 0.f)
	{
		if (Active && Active->IsPlaying())
		{
			Active->Stop();
		}
		if (Fading && Fading->IsPlaying())
		{
			Fading->Stop();
		}
		return;
	}
	if (Active && Active->Sound)
	{
		Active->SetVolumeMultiplier(FMath::Max(0.001f, V * MusicFadeAlpha));
		if (!Active->IsPlaying())
		{
			Active->Play();
		}
	}
	if (Fading)
	{
		if (MusicFadeAlpha >= 1.f)
		{
			if (Fading->IsPlaying())
			{
				Fading->Stop();
			}
		}
		else if (Fading->IsPlaying())
		{
			Fading->SetVolumeMultiplier(FMath::Max(0.001f, V * (1.f - MusicFadeAlpha)));
		}
	}
}

void AGameAudio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	MusicWait += DeltaSeconds;
	if (MusicWait < 0.05f)
	{
		return;
	}
	UpdateMusic(MusicWait);
	MusicWait = 0.f;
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

void AGameAudio::PlayReload(EWeapon Weapon, float Seconds)
{
	StopReload();
	const TPair<uint8, int32> Key(uint8(LooksLike(Weapon)), FMath::RoundToInt(Seconds * 1000.f));
	TArray<int16>* Pcm = ReloadSounds.Find(Key);
	if (!Pcm)
	{
		Pcm = &ReloadSounds.Add(Key, SoundSynth::Reload(Weapon, Seconds));
	}
	UAudioComponent* C = Play(*Pcm, 0.8f, false);
	ReloadVoice = C;
	ReloadWave = C ? C->Sound.Get() : nullptr;
}

void AGameAudio::StopReload()
{
	if (ReloadVoice.IsValid() && ReloadWave.IsValid() && ReloadVoice->Sound == ReloadWave.Get())
	{
		ReloadVoice->Stop();
	}
	ReloadVoice = nullptr;
	ReloadWave = nullptr;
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

void AGameAudio::PlayFireBreath(const FVector& Where)
{
	Play(FireBreathSound, 1.8f, true, Where, 9000.f);
}

void AGameAudio::PlayBowShot(const FVector& Where)
{
	EnsureSounds();
	Play(BowShotSound, 2.f, true, Where, 30000.f);
}

void AGameAudio::PlayMineClick(const FVector& Where)
{
	EnsureSounds();
	Play(MineClickSound, 1.6f, true, Where);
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

void AGameAudio::PlayAnacondaRoar(const FVector& Where, float Volume)
{
	EnsureSounds();
	Play(AnacondaRoarSounds[FMath::RandRange(0, AnacondaRoarSounds.Num() - 1)], Volume, true, Where, 70000.f);
}

void AGameAudio::PlayExplosion(const FVector& Where, float RadiusCm)
{
	EnsureSounds();
	Play(ExplosionSounds[FMath::RandRange(0, ExplosionSounds.Num() - 1)], FMath::Clamp(RadiusCm / 500.f, 0.8f, 1.5f), true, Where, 25000.f);
}

void AGameAudio::PrepareGateSounds()
{
	if (GateBurstSound.Num() > 0)
	{
		return;
	}
	for (int32 V = 0; V < 3; ++V)
	{
		GateSlamSounds.Add(SoundSynth::GateSlam(V));
	}
	for (int32 V = 0; V < 2; ++V)
	{
		GateRoarSounds.Add(SoundSynth::GateRoar(V));
	}
	GateBurstSound = SoundSynth::GateBurst();
}

void AGameAudio::PlayGateSlam(const FVector& Where)
{
	PrepareGateSounds();
	Play(GateSlamSounds[FMath::RandRange(0, GateSlamSounds.Num() - 1)], 2.6f, true, Where, 40000.f);
}

void AGameAudio::PlayGateRoar(const FVector& Where, float Volume)
{
	PrepareGateSounds();
	Play(GateRoarSounds[FMath::RandRange(0, GateRoarSounds.Num() - 1)], Volume, true, Where, 40000.f);
}

void AGameAudio::PlayGateBurst(const FVector& Where)
{
	PrepareGateSounds();
	Play(GateBurstSound, 3.6f, true, Where, 40000.f);
}

void AGameAudio::PlayShop(EShopSound Sound)
{
	EnsureSounds();
	if (ShopSounds.IsValidIndex(int32(Sound)))
	{
		Play(ShopSounds[int32(Sound)], 0.9f, false, FVector::ZeroVector, 6000.f, true);
	}
}

void AGameAudio::PlayVictory()
{
	EnsureSounds();
	Play(VictorySound, 1.f, false, FVector::ZeroVector, 0.f, true);
}

void AGameAudio::PlayKillConfirm(bool bAssist)
{
	EnsureSounds();
	Play(bAssist ? AssistConfirmSound : KillConfirmSound, bAssist ? 0.55f : 0.72f, false, FVector::ZeroVector, 0.f, false);
}
