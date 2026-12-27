#include "Player/WallBlock.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Audio/GameAudio.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "Player/Weapons.h"

AWallBlock::AWallBlock()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
	}
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // until it rises
	Mesh->SetVisibility(false);
}

AWallBlock* AWallBlock::Raise(UWorld* World, const FVector& BaseLocation, float YawDegrees, float Delay, float WidthCm, int32 MaxWalls, AActor* Builder)
{
	if (!World)
	{
		return nullptr;
	}
	// Too many walls: the oldest crumbles.
	TArray<AWallBlock*> Standing;
	for (TActorIterator<AWallBlock> It(World); It; ++It)
	{
		if (!It->bCrumbling && It->GetOwner() == Builder)
		{
			Standing.Add(*It);
		}
	}
	Standing.Sort([](const AWallBlock& A, const AWallBlock& B) { return A.BornTime < B.BornTime; });
	for (int32 i = 0; i <= Standing.Num() - MaxWalls; ++i)
	{
		Standing[i]->Crumble();
	}
	FActorSpawnParameters P;
	P.Owner = Builder;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWallBlock* Wall = World->SpawnActor<AWallBlock>(AWallBlock::StaticClass(), BaseLocation, FRotator(0.f, YawDegrees, 0.f), P);
	if (Wall)
	{
		Wall->Base = BaseLocation;
		Wall->Width = WidthCm;
		Wall->Delay = FMath::Max(Delay, 0.001f); // (it turns solid as the delay runs out)
		Wall->BornTime = World->GetTimeSeconds();
		if (AShotEffects* Fx = AShotEffects::Get(World))
		{
			Wall->Mesh->SetMaterial(0, Fx->GetWhiteBrickMaterial());
		}
		Wall->ApplyRise(0.f);
	}
	return Wall;
}

void AWallBlock::ApplyRise(float Fraction)
{
	// The cube is 1 m, centred: grow it upwards from the ground (a little sunk in, so slopes leave no gap).
	constexpr float Sink = 25.f;
	const float H = FMath::Max(WallRules::HeightCm * Fraction, 1.f) + Sink;
	SetActorLocation(Base + FVector(0, 0, H * 0.5f - Sink));
	SetActorScale3D(FVector(Width, WallRules::ThicknessCm, H) / 100.f);
}

bool AWallBlock::Strike(const FVector& Where, bool bAtOnce)
{
	if (bCrumbling)
	{
		return false;
	}
	++Strikes;
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Wall, Where);
		Audio->PlayWallRise(Where); // a low stone rumble
	}
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		FImpactInfo I;
		I.Kind = EImpactKind::Dust;
		I.Color = ShotFx::WhiteBrickColor();
		I.Point = Where;
		I.Scale = 1.5f + 0.5f * Strikes;
		Fx->SpawnImpact(I);
	}
	if (bAtOnce || Strikes >= WallRules::GiantStrikes)
	{
		Crumble();
		if (AFPSCharacter* Builder = Cast<AFPSCharacter>(GetOwner()); Builder && Builder->HasAuthority() && GetNetMode() != NM_Standalone)
		{
			Builder->MulticastWallDown(); // the other phone has its own copy
		}
		return true;
	}
	return false;
}

void AWallBlock::CrumbleOf(UWorld* World, const AActor* Builder)
{
	for (TActorIterator<AWallBlock> It(World); It; ++It)
	{
		if (!It->bCrumbling && It->GetOwner() == Builder)
		{
			It->Crumble();
		}
	}
}

int32 AWallBlock::BlastNear(UWorld* World, const FVector& Where, float ReachCm)
{
	int32 N = 0;
	for (TActorIterator<AWallBlock> It(World); It; ++It)
	{
		if (It->bCrumbling || It->Delay > 0.f)
		{
			continue;
		}
		const FVector Local = It->GetActorRotation().UnrotateVector(Where - It->GetActorLocation());
		const FVector Half = It->GetActorScale3D() * 50.f;
		if (FBox(-Half, Half).ComputeSquaredDistanceToPoint(Local) <= FMath::Square(ReachCm))
		{
			It->Crumble();
			++N;
		}
	}
	return N;
}

void AWallBlock::Crumble()
{
	bCrumbling = true;
	SetActorTickEnabled(true);
	Age = 0.f;
	Delay = 0.f;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		const FVector Right = GetActorForwardVector();
		for (int32 i = -2; i <= 2; ++i)
		{
			FImpactInfo I;
			I.Kind = EImpactKind::Dust;
			I.Color = ShotFx::WhiteBrickColor();
			I.Point = Base + Right * (i * Width * 0.2f) + FVector(0, 0, 60.f);
			I.Scale = 1.8f;
			Fx->SpawnImpact(I);
		}
	}
}

void AWallBlock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bCrumbling)
	{
		// Sinks back into the ground and is gone.
		Rise = FMath::Max(0.f, Rise - DeltaSeconds / 0.4f);
		ApplyRise(Rise);
		if (Rise <= 0.f)
		{
			Destroy();
		}
		return;
	}
	if (Delay > 0.f)
	{
		Delay -= DeltaSeconds;
		if (Delay > 0.f)
		{
			return;
		}
		// The brick has landed: up it comes, in a burst of dust.
		Mesh->SetVisibility(true);
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayWallRise(Base);
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
		{
			const FVector Right = GetActorForwardVector();
			for (int32 i = -1; i <= 1; ++i)
			{
				FImpactInfo I;
				I.Kind = EImpactKind::Dirt;
				I.Color = FLinearColor(0.32f, 0.21f, 0.11f);
				I.Point = Base + Right * (i * Width * 0.35f);
				I.Scale = 1.6f;
				Fx->SpawnImpact(I);
			}
		}
	}
	if (Rise < 1.f)
	{
		Rise = FMath::Min(1.f, Rise + DeltaSeconds / WallRules::RiseTime);
		const float Ease = 1.f - FMath::Square(1.f - Rise);
		ApplyRise(Ease);
	}
	else
	{
		SetActorTickEnabled(false);
	}
}
