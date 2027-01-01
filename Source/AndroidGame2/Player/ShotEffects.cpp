#include "Player/ShotEffects.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Enemy/EnemyBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Audio/GameAudio.h"
#include "Player/Barrel.h"
#include "Player/WallBlock.h"
#include "World/LakeWorld.h"
#include "World/LandmineRules.h"

namespace
{
	constexpr int32 NumTracers = 28;
	constexpr int32 NumBeams = 8;
	constexpr int32 NumSpheres = 110;
	constexpr int32 NumCubes = 60;
	constexpr int32 NumDashes = 420; // bullets + blast shrapnel
	constexpr int32 NumFireballs = 6 + LandmineRules::TotalBalls(); // (6 red barrels in a row: 20 + 5 x 10)
	/** How long the dashed bullet line stays after the bullet has landed (seconds). */
	constexpr float TrailLinger = 0.7f;
	FLinearColor FireColor() { return FLinearColor(2.2f, 0.55f, 0.06f); } // orange, not blinding white
}

// ------------------------------------------------------------------ rules

ShotFx::FSurfaceLook ShotFx::SurfaceForMaterialName(const FString& Name)
{
	FSurfaceLook L;
	auto Has = [&Name](const TCHAR* Word) { return Name.Contains(Word, ESearchCase::IgnoreCase); };
	if (Has(TEXT("Terrain")) || Has(TEXT("Dirt")) || Has(TEXT("Grass")))
	{
		L.Kind = EImpactKind::Dirt;
		L.Color = FLinearColor(0.32f, 0.21f, 0.11f);
	}
	else if (Has(TEXT("WhiteBrick")) || Has(TEXT("Plaster")) || Has(TEXT("WhitePaint")) || Has(TEXT("Plastic")))
	{
		L.Color = ShotFx::WhiteBrickColor();
	}
	else if (Has(TEXT("Brick")))
	{
		L.Color = FLinearColor(0.55f, 0.17f, 0.12f); // the house's dark red brick
	}
	else if (Has(TEXT("Roof")))
	{
		L.Color = FLinearColor(0.3f, 0.12f, 0.1f);
	}
	else if (Has(TEXT("Leaves")) || Has(TEXT("Pine")) || Has(TEXT("Foliage")) || Has(TEXT("Hydrangea")) || Has(TEXT("Tree")))
	{
		L.Color = FLinearColor(0.2f, 0.38f, 0.1f);
	}
	else if (Has(TEXT("Blossom")))
	{
		L.Color = FLinearColor(0.95f, 0.5f, 0.68f);
	}
	else if (Has(TEXT("Wood")) || Has(TEXT("Bark")))
	{
		L.Color = FLinearColor(0.42f, 0.27f, 0.14f);
	}
	else if (Has(TEXT("Metal")))
	{
		L.Kind = EImpactKind::Sparks;
		L.Color = FLinearColor(9.f, 4.5f, 1.f);
	}
	else if (Has(TEXT("Rock")) || Has(TEXT("Concrete")) || Has(TEXT("Stone")))
	{
		L.Color = FLinearColor(0.6f, 0.58f, 0.55f);
	}
	else if (Has(TEXT("Glass")))
	{
		L.Kind = EImpactKind::Glass;
		L.Color = FLinearColor(0.75f, 0.9f, 1.f);
	}
	return L;
}

bool ShotFx::WaterCrossing(const FVector& Start, const FVector& End, float WaterZ, FVector& OutPoint)
{
	if (Start.Z <= WaterZ || End.Z >= WaterZ)
	{
		return false;
	}
	const float T = (Start.Z - WaterZ) / (Start.Z - End.Z);
	OutPoint = FMath::Lerp(Start, End, T);
	OutPoint.Z = WaterZ;
	return true;
}

SoundSynth::EImpactSound ShotFx::SoundFor(EImpactKind Kind)
{
	switch (Kind)
	{
	case EImpactKind::Blood: return SoundSynth::EImpactSound::Flesh;
	case EImpactKind::Dirt: return SoundSynth::EImpactSound::Dirt;
	case EImpactKind::Water: return SoundSynth::EImpactSound::Water;
	case EImpactKind::Glass: return SoundSynth::EImpactSound::Glass;
	default: return SoundSynth::EImpactSound::Wall; // walls, wood, rock, metal
	}
}

float ShotFx::TracerFlightTime(float DistanceCm)
{
	// ~250 m/s, but at least 0.12 s (4 frames at 30 fps) and at most 0.3 s.
	return FMath::Clamp(DistanceCm / 25000.f, 0.12f, 0.3f);
}

// ------------------------------------------------------------------ actor

AShotEffects::AShotEffects()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AShotEffects* AShotEffects::Get(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	if (TActorIterator<AShotEffects> It(World); It)
	{
		return *It;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AShotEffects>(AShotEffects::StaticClass(), FTransform::Identity, P);
}

void AShotEffects::BeginPlay()
{
	Super::BeginPlay();
	EnsurePools();
}

UStaticMeshComponent* AShotEffects::MakePart(UStaticMesh* Mesh, UMaterialInterface* Mat)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(GetRootComponent());
	C->SetStaticMesh(Mesh);
	C->SetMaterial(0, Mat);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetVisibility(false);
	C->RegisterComponent();
	return C;
}

void AShotEffects::EnsurePools()
{
	if (TracerComps.Num() > 0)
	{
		return;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"));
	if (!Cube || !Sphere || !Emissive)
	{
		return;
	}
	auto Make = [&](const FLinearColor& Color)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Emissive, this);
		MID->SetVectorParameterValue(TEXT("Color"), Color);
		return MID;
	};
	TracerMat = Make(FLinearColor(14.f, 9.f, 2.5f)); // hot yellow-white
	BrickTracerMat = GetWhiteBrickMaterial();
	if (!BrickTracerMat)
	{
		BrickTracerMat = Make(FLinearColor(2.f, 2.f, 1.9f));
	}
	StreakMesh = Cube;
	BallMesh = Sphere;
	BallMat = Make(FLinearColor(2.4f, 2.4f, 2.5f));
	for (int32 i = 0; i < NumTracers; ++i)
	{
		TracerComps.Add(MakePart(Cube, TracerMat));
	}
	Tracers.SetNum(NumTracers);
	UMaterialInterface* BeamMat = Make(FLinearColor(30.f, 1.2f, 1.f)); // blazing red
	for (int32 i = 0; i < NumBeams; ++i)
	{
		BeamComps.Add(MakePart(Cube, BeamMat));
	}
	Beams.SetNum(NumBeams);
	UMaterialInterface* DashMat = Make(FLinearColor(6.f, 5.f, 3.f)); // pale warm white, a little dimmer than the tracer
	for (int32 i = 0; i < NumDashes; ++i)
	{
		DashComps.Add(MakePart(Cube, DashMat));
	}
	Dashes.SetNum(NumDashes);
	for (int32 i = 0; i < NumFireballs; ++i)
	{
		FireballMats.Add(Make(FireColor()));
		FireballComps.Add(MakePart(Sphere, FireballMats.Last()));
	}
	Fireballs.SetNum(NumFireballs);
	// Splash bits: each has its own colour (dirt, blood, the wall's colour...).
	for (int32 i = 0; i < NumSpheres; ++i)
	{
		UMaterialInstanceDynamic* MID = Make(FLinearColor::White);
		SphereMats.Add(MID);
		SphereComps.Add(MakePart(Sphere, MID));
	}
	for (int32 i = 0; i < NumCubes; ++i)
	{
		UMaterialInstanceDynamic* MID = Make(FLinearColor::White);
		CubeMats.Add(MID);
		CubeComps.Add(MakePart(Cube, MID));
	}
	SphereBits.SetNum(NumSpheres);
	CubeBits.SetNum(NumCubes);
}

UMaterialInterface* AShotEffects::GetWhiteBrickMaterial()
{
	if (WhiteBrickMat)
	{
		return WhiteBrickMat;
	}
	UMaterialInterface* WorldTex = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_WorldTex.M_WorldTex"));
	if (!WorldTex)
	{
		return nullptr;
	}
	// White bricks (50 x 25 cm, every other row shifted half a brick) with light grey mortar, drawn here so no new
	// texture asset is needed. Full mip chain so it doesn't shimmer far away.
	constexpr int32 N = 256;
	const FLinearColor Brick = ShotFx::WhiteBrickColor();
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(N * N);
	FRandomStream Rng(77);
	TArray<float> Shade; // per brick
	for (int32 i = 0; i < 64; ++i)
	{
		Shade.Add(Rng.FRandRange(0.9f, 1.03f));
	}
	for (int32 Y = 0; Y < N; ++Y)
	{
		const int32 Row = Y / 32; // 8 rows of 25 cm in a 2 m tile... (tile = TileSize, see below)
		const int32 RowY = Y % 32;
		for (int32 X = 0; X < N; ++X)
		{
			const int32 Sx = (X + (Row % 2) * 32) % N;
			const int32 Col = Sx / 64;
			const int32 ColX = Sx % 64;
			const bool bMortar = RowY < 3 || ColX < 3;
			const float Grain = Rng.FRandRange(0.96f, 1.02f);
			FLinearColor C = bMortar ? FLinearColor(0.62f, 0.62f, 0.6f) : Brick * Shade[(Row * 4 + Col) % Shade.Num()] * Grain;
			C.A = 1.f;
			Pixels[Y * N + X] = C.ToFColor(true);
		}
	}
	UTexture2D* Tex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
	if (!Tex || !Tex->GetPlatformData())
	{
		return nullptr;
	}
	Tex->SRGB = true;
	Tex->Filter = TF_Trilinear;
	Tex->AddressX = Tex->AddressY = TA_Wrap;
	FTexturePlatformData* PD = Tex->GetPlatformData();
	auto Fill = [](FTexture2DMipMap& Mip, const TArray<FColor>& Src)
	{
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		Data = Mip.BulkData.Realloc(Src.Num() * sizeof(FColor));
		FMemory::Memcpy(Data, Src.GetData(), Src.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
	};
	Fill(PD->Mips[0], Pixels);
	int32 Size = N;
	TArray<FColor> Prev = Pixels;
	while (Size > 1)
	{
		const int32 Half = Size / 2;
		TArray<FColor> Next;
		Next.SetNumUninitialized(Half * Half);
		for (int32 Y = 0; Y < Half; ++Y)
		{
			for (int32 X = 0; X < Half; ++X)
			{
				const FColor& A = Prev[(2 * Y) * Size + 2 * X];
				const FColor& B = Prev[(2 * Y) * Size + 2 * X + 1];
				const FColor& C = Prev[(2 * Y + 1) * Size + 2 * X];
				const FColor& D = Prev[(2 * Y + 1) * Size + 2 * X + 1];
				Next[Y * Half + X] = FColor((A.R + B.R + C.R + D.R) / 4, (A.G + B.G + C.G + D.G) / 4, (A.B + B.B + C.B + D.B) / 4, 255);
			}
		}
		FTexture2DMipMap* Mip = new FTexture2DMipMap(Half, Half);
		PD->Mips.Add(Mip);
		Fill(*Mip, Next);
		Prev = MoveTemp(Next);
		Size = Half;
	}
	Tex->UpdateResource();
	WhiteBrickTex = Tex;

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(WorldTex, this);
	MID->SetTextureParameterValue(TEXT("Tex"), Tex);
	MID->SetScalarParameterValue(TEXT("TileSize"), 200.f); // 256 px = 2 m: bricks 50 x 25 cm
	MID->SetScalarParameterValue(TEXT("Roughness"), 0.9f);
	MID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
	MID->SetVectorParameterValue(TEXT("TintA"), FLinearColor(1.f, 1.f, 1.f));
	MID->SetVectorParameterValue(TEXT("TintB"), FLinearColor(1.f, 1.f, 1.f));
	WhiteBrickMat = MID;
	return WhiteBrickMat;
}

FImpactInfo AShotEffects::Classify(const UWorld* World, const FHitResult& Hit, bool bHit, const FVector& TraceStart, const FVector& TraceEnd, FVector& OutEnd)
{
	FImpactInfo I;
	OutEnd = bHit ? FVector(Hit.ImpactPoint) : TraceEnd;
	// Into the lake on the way? Then it splashes where it goes in.
	if (const ALakeWorld* Lake = ALakeWorld::Find(World))
	{
		FVector P;
		if (ShotFx::WaterCrossing(TraceStart, OutEnd, Lake->GetWaterZ(), P) && Lake->IsOverWater(FVector2D(P)))
		{
			OutEnd = P;
			I.Kind = EImpactKind::Water;
			I.Point = P;
			I.Normal = FVector::UpVector;
			I.Color = FLinearColor(0.85f, 0.93f, 1.f);
			return I;
		}
	}
	if (!bHit)
	{
		return I;
	}
	I.Point = Hit.ImpactPoint;
	I.Normal = Hit.ImpactNormal.IsNearlyZero() ? FVector::UpVector : FVector(Hit.ImpactNormal);
	const AActor* Actor = Hit.GetActor();
	if (const AEnemyBase* Enemy = Cast<AEnemyBase>(Actor))
	{
		if (Enemy->IsWooden())
		{
			I.Kind = EImpactKind::Dust;
			I.Color = FLinearColor(0.75f, 0.5f, 0.24f);
			return I;
		}
		I.Kind = EImpactKind::Blood;
		I.Color = FLinearColor(0.45f, 0.01f, 0.01f);
		return I;
	}
	if (Cast<ABarrel>(Actor))
	{
		I.Kind = EImpactKind::Sparks;
		I.Color = FLinearColor(9.f, 4.5f, 1.f);
		return I;
	}
	if (Cast<AWallBlock>(Actor))
	{
		I.Kind = EImpactKind::Dust;
		I.Color = ShotFx::WhiteBrickColor();
		return I;
	}
	// Anything else: go by the surface's material (and its parents: MI_Brick -> M_WorldTex...).
	FString Names;
	if (const UPrimitiveComponent* Comp = Hit.GetComponent())
	{
		const UMaterialInterface* Mat = Comp->GetMaterial(0);
		for (int32 Depth = 0; Mat && Depth < 4; ++Depth)
		{
			Names += Mat->GetName() + TEXT(" ");
			const UMaterialInstance* Inst = Cast<UMaterialInstance>(Mat);
			Mat = Inst ? Inst->Parent.Get() : nullptr;
		}
	}
	// The ground (terrain chunks) has no name worth a look but always uses M_Terrain.
	const ShotFx::FSurfaceLook Look = ShotFx::SurfaceForMaterialName(Names);
	I.Kind = Look.Kind;
	I.Color = Look.Color;
	return I;
}

FVector AShotEffects::CameraLocation() const
{
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	return Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
}

void AShotEffects::FireTracer(const FVector& From, const FVector& To, const FImpactInfo& Impact, bool bBrick)
{
	EnsurePools();
	if (TracerComps.Num() == 0)
	{
		SpawnImpact(Impact);
		return;
	}
	const int32 Index = NextTracer;
	NextTracer = (NextTracer + 1) % TracerComps.Num();
	FTracer& T = Tracers[Index];
	if (T.Age < T.Duration)
	{
		SpawnImpact(T.Impact); // pool full: finish the old one at once
	}
	T.From = From;
	T.To = To;
	T.Age = 0.f;
	T.Duration = ShotFx::TracerFlightTime(FVector::Dist(From, To)) * (bBrick ? 1.6f : 1.f);
	T.bBrick = bBrick;
	T.bBall = false;
	T.Impact = Impact;
	TracerComps[Index]->SetStaticMesh(StreakMesh);
	TracerComps[Index]->SetMaterial(0, bBrick ? BrickTracerMat.Get() : TracerMat.Get());
	if (!bBrick)
	{
		AddTrail(From, To, T.Duration);
	}
}

void AShotEffects::FireBall(const FVector& From, const FVector& To, const FImpactInfo& Impact)
{
	const int32 Before = NextTracer;
	FireTracer(From, To, Impact, true); // (no line of dashes)
	if (TracerComps.IsValidIndex(Before))
	{
		Tracers[Before].bBall = true;
		TracerComps[Before]->SetStaticMesh(BallMesh);
		TracerComps[Before]->SetMaterial(0, BallMat);
	}
}

void AShotEffects::FireLaser(const FVector& From, const FVector& To, const FImpactInfo& Impact)
{
	EnsurePools();
	SpawnImpact(Impact);
	if (BeamComps.Num() == 0)
	{
		return;
	}
	FBeam& B = Beams[NextBeam];
	NextBeam = (NextBeam + 1) % Beams.Num();
	B.From = From;
	B.To = To;
	B.Age = 0.f;
	B.bActive = true;
}

void AShotEffects::TickBeams(float DeltaSeconds, const FVector& Cam)
{
	for (int32 i = 0; i < Beams.Num(); ++i)
	{
		FBeam& B = Beams[i];
		UStaticMeshComponent* C = BeamComps[i];
		if (!B.bActive)
		{
			continue;
		}
		B.Age += DeltaSeconds;
		// Thicker the further the camera is from the beam's middle, so a far beam still shows.
		const float Thick = ShotFx::LaserBeamThickness(B.Age) * FMath::Clamp(FVector::Dist(Cam, (B.From + B.To) * 0.5f) / 1500.f, 1.f, 4.f);
		if (Thick <= 0.f)
		{
			B.bActive = false;
			C->SetVisibility(false);
			continue;
		}
		const FVector Span = B.To - B.From;
		C->SetWorldLocationAndRotation(B.From + Span * 0.5f, Span.Rotation());
		C->SetWorldScale3D(FVector(Span.Size(), Thick, Thick) / 100.f);
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}
}

void AShotEffects::AddTrail(const FVector& From, const FVector& To, float FlightTime, float Delay)
{
	if (Dashes.Num() == 0)
	{
		return;
	}
	// "- - - - - -" along the bullet's path, starting a little way out of the muzzle.
	const FVector Span = To - From;
	const float Dist = Span.Size();
	const float Start = Delay > 0.f ? 0.f : FMath::Min(150.f, Dist * 0.3f);
	if (Dist - Start < (Delay > 0.f ? 20.f : 60.f))
	{
		return;
	}
	const int32 N = FMath::Clamp(FMath::RoundToInt((Dist - Start) / 140.f), Delay > 0.f ? 1 : 3, 26);
	const float Step = (Dist - Start) / N;
	const FVector Dir = Span / Dist;
	for (int32 k = 0; k < N; ++k)
	{
		const float D0 = Start + Step * k;
		FDash& D = Dashes[NextDash];
		DashComps[NextDash]->SetVisibility(false);
		NextDash = (NextDash + 1) % Dashes.Num();
		D.A = From + Dir * D0;
		D.B = From + Dir * (D0 + Step * 0.55f);
		D.Appear = Clock + Delay + FlightTime * (D0 + Step * 0.55f) / Dist;
		D.Die = Clock + Delay + FlightTime + TrailLinger + 0.15f * float(k) / N;
		D.bActive = true;
	}
}

void AShotEffects::TickDashes(const FVector& Cam)
{
	for (int32 i = 0; i < Dashes.Num(); ++i)
	{
		FDash& D = Dashes[i];
		if (!D.bActive)
		{
			continue;
		}
		UStaticMeshComponent* C = DashComps[i];
		if (Clock >= D.Die)
		{
			D.bActive = false;
			C->SetVisibility(false);
			continue;
		}
		if (Clock < D.Appear)
		{
			continue; // the bullet hasn't got here yet
		}
		// Thins away over its last part (opaque unlit: shrinking is the fade).
		const float Left = FMath::Clamp((D.Die - Clock) / TrailLinger, 0.f, 1.f);
		const FVector Mid = (D.A + D.B) * 0.5f;
		const float Thick = FMath::Clamp(FVector::Dist(Cam, Mid) * 0.006f, 2.5f, 30.f) * FMath::Sqrt(Left);
		const FVector Seg = D.B - D.A;
		C->SetWorldLocationAndRotation(Mid, Seg.Rotation());
		C->SetWorldScale3D(FVector(Seg.Size(), Thick, Thick) / 100.f);
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}
}

void AShotEffects::SpawnPuff(const FVector& Pos, const FLinearColor& Color, float Size, float Life)
{
	EnsurePools();
	Emit(Pos, FMath::VRand() * 30.f + FVector(0, 0, 40.f), Color, Size, Life, -30.f, false, 1.f, 1.8f, 2.f);
}

void AShotEffects::AddFireball(const FVector& Pos, float Radius, float Life, const FLinearColor& Color, float Delay, float Rise, bool bCools)
{
	if (Fireballs.Num() == 0)
	{
		return;
	}
	FFireball& F = Fireballs[NextFireball];
	FireballComps[NextFireball]->SetVisibility(false);
	FireballMats[NextFireball]->SetVectorParameterValue(TEXT("Color"), Color);
	NextFireball = (NextFireball + 1) % Fireballs.Num();
	F.Pos = Pos;
	F.Age = -Delay;
	F.Life = Life;
	F.Radius = Radius;
	F.Rise = Rise;
	F.bCools = bCools;
	F.bActive = true;
}

void AShotEffects::SpawnLandmineBlast(const FVector& Center, float Radius)
{
	// (Not SpawnExplosion: its smoke hangs right in front of the eyes and hides the fire.)
	SpawnShrapnel(Center, Radius);
	auto Rand = [](float A, float B) { return FMath::FRandRange(A, B); };
	for (const LandmineRules::FFireRing& Ring : LandmineRules::FireRings)
	{
		const float Turn = Rand(0.f, UE_TWO_PI);
		for (int32 i = 0; i < Ring.Count; ++i)
		{
			const float A = Turn + UE_TWO_PI * i / Ring.Count;
			const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.f);
			const FVector At = Center + Out * Ring.DistanceCm;
			// A clump of balls of fire, each cooling at its own pace, so it boils instead of being one smooth ball.
			for (int32 k = 0; k < LandmineRules::BallsPerFire; ++k)
			{
				const FVector Off = FMath::VRand() * Ring.RadiusCm * 0.7f;
				const float R = Ring.RadiusCm * Rand(0.3f, 0.6f);
				AddFireball(At + FVector(Off.X, Off.Y, Off.Z * 0.8f + Ring.RadiusCm * 0.35f), R, Rand(0.9f, 2.4f), FireColor(), Ring.DelaySeconds + Rand(0.f, 0.14f), Rand(30.f, 190.f), true);
			}
			// Sparks.
			for (int32 k = 0; k < 2; ++k)
			{
				Emit(Center + Out * 120.f, Out.RotateAngleAxis(Rand(-25.f, 25.f), FVector::UpVector) * Rand(700.f, 1500.f) + FVector(0, 0, Rand(200.f, 900.f)), FLinearColor(14.f, 5.f, 0.8f),
					Rand(5.f, 9.f), Rand(0.6f, 1.3f), 980.f, false, 4.f);
			}
			// Broken planks and stones flying outwards.
			Emit(Center + Out * 150.f, Out * Rand(350.f, 900.f) + FVector(0, 0, Rand(600.f, 1200.f)), FLinearColor(0.12f, 0.07f, 0.035f) * Rand(0.6f, 1.3f),
				Rand(12.f, 26.f), Rand(1.4f, 2.2f), 980.f, true, 3.f);
		}
	}
}

void AShotEffects::SpawnBarrelBlast(const FVector& Center, float BlastRadius)
{
	int32 Burning = 0;
	for (const FFireball& F : Fireballs)
	{
		Burning += F.bActive;
	}
	// The next ones of a row bring less of everything: the sky is full of fire already (and the phone has to draw it).
	const bool bRow = Burning > 12;
	SpawnExplosion(Center, 1000.f);
	if (!bRow)
	{
		SpawnShrapnel(Center, BlastRadius);
	}
	auto Rand = [](float A, float B) { return FMath::FRandRange(A, B); };
	const int32 Dome = bRow ? 6 : 12, Cloud = bRow ? 3 : 7;
	for (int32 i = 0; i < Dome; ++i)
	{
		// The dome: clumps bulging out of the middle, each cooling at its own pace.
		const float A = UE_TWO_PI * (i + Rand(-0.3f, 0.3f)) / Dome, Out = i % 3 == 0 ? Rand(60.f, 180.f) : Rand(280.f, 430.f);
		AddFireball(Center + FVector(FMath::Cos(A) * Out, FMath::Sin(A) * Out, Rand(60.f, 260.f)), Rand(210.f, 330.f), Rand(0.8f, 1.5f), FireColor(), Rand(0.f, 0.1f), Rand(80.f, 260.f), true);
	}
	for (int32 i = 0; i < Cloud; ++i)
	{
		// The cloud rolling up out of it.
		const FVector Off = FMath::VRand() * 170.f;
		AddFireball(Center + FVector(Off.X, Off.Y, 380.f + i * 595.f / Cloud), Rand(170.f, 280.f), Rand(1.5f, 2.4f), FireColor(), 0.08f + i * 0.035f, Rand(260.f, 420.f), true);
	}
	for (int32 i = 0; i < 6; ++i)
	{
		// Torn red sheet metal flying off.
		Emit(Center, FVector(Rand(-900.f, 900.f), Rand(-900.f, 900.f), Rand(600.f, 1500.f)), FLinearColor(0.5f, 0.03f, 0.02f) * Rand(0.7f, 1.2f), Rand(14.f, 30.f), Rand(1.3f, 2.1f), 980.f, true, 3.f);
	}
}

void AShotEffects::SpawnExplosion(const FVector& Center, float Radius)
{
	EnsurePools();
	AddFireball(Center, Radius * 0.55f, 0.5f, FireColor());
	auto Rand = [](float A, float B) { return FMath::FRandRange(A, B); };
	const float S = FMath::Clamp(Radius / 400.f, 0.6f, 2.5f);
	for (int32 i = 0; i < 16; ++i)
	{
		// Dirt clods thrown high.
		Emit(Center + FVector(0, 0, 20.f), FVector(Rand(-500, 500), Rand(-500, 500), Rand(500, 1100)) * S, FLinearColor(0.3f, 0.22f, 0.13f) * Rand(0.7f, 1.2f),
			Rand(10.f, 22.f) * S, Rand(0.9f, 1.5f), 980.f, true);
	}
	for (int32 i = 0; i < 10; ++i)
	{
		// Sparks / burning bits.
		Emit(Center, FMath::VRand() * Rand(600.f, 1200.f) * S + FVector(0, 0, 300.f), FLinearColor(14.f, 5.f, 0.8f), Rand(3.f, 6.f) * S, Rand(0.3f, 0.7f), 980.f, false, 4.f);
	}
	for (int32 i = 0; i < 8; ++i)
	{
		// Dark smoke rolling up.
		Emit(Center + FMath::VRand() * Radius * 0.3f, FVector(Rand(-60, 60), Rand(-60, 60), Rand(80, 220)), FLinearColor(0.12f, 0.11f, 0.1f) * Rand(0.8f, 1.5f),
			Rand(70.f, 120.f) * S, Rand(1.4f, 2.2f), -40.f, false, 1.f, 1.5f, 0.8f);
	}
}

void AShotEffects::SpawnShrapnel(const FVector& Center, float Radius)
{
	EnsurePools();
	auto Rand = [](float A, float B) { return FMath::FRandRange(A, B); };
	const int32 Pieces = FMath::Clamp(FMath::RoundToInt(Radius / 90.f), 6, 16);
	const FVector Start = Center + FVector(0, 0, 30.f);
	for (int32 i = 0; i < Pieces; ++i)
	{
		const float Yaw = (float(i) + Rand(-0.35f, 0.35f)) / Pieces * 2.f * UE_PI;
		const FVector Dir(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f);
		const float Distance = Radius * Rand(0.85f, 1.25f);
		const float Seconds = Rand(0.8f, 1.3f);
		const FVector Vel = ShotFx::ShrapnelVelocity(Dir, Distance, Seconds);
		// A glowing hot fragment flying the arc (same gravity as the bits) ...
		Emit(Start, Vel, FLinearColor(12.f, 4.5f, 0.7f), Rand(4.f, 7.f), Seconds, 980.f, false, 3.f);
		// ... with a dashed line drawn behind it along the arc, a few straight pieces.
		constexpr int32 Segments = 5;
		for (int32 k = 0; k < Segments; ++k)
		{
			const float T0 = Seconds * k / Segments, T1 = Seconds * (k + 1) / Segments;
			AddTrail(ShotFx::ArcPoint(Start, Vel, T0), ShotFx::ArcPoint(Start, Vel, T1), T1 - T0, FMath::Max(T0, 0.001f));
		}
	}
}

void AShotEffects::TickFireballs(float DeltaSeconds)
{
	for (int32 i = 0; i < Fireballs.Num(); ++i)
	{
		FFireball& F = Fireballs[i];
		UStaticMeshComponent* C = FireballComps[i];
		if (!F.bActive)
		{
			continue;
		}
		F.Age += DeltaSeconds;
		if (F.Age < 0.f)
		{
			continue; // bursts a moment later
		}
		if (F.Age >= F.Life)
		{
			F.bActive = false;
			C->SetVisibility(false);
			continue;
		}
		// Bursts out to full size fast, then collapses.
		const float T = F.Age / F.Life;
		float Size = F.Radius * 2.f * FMath::Sin(UE_PI * FMath::Pow(T, 0.45f)) + 30.f;
		if (F.bCools)
		{
			Size = F.Radius * 2.f * LandmineRules::FireSize(T);
			FireballMats[i]->SetVectorParameterValue(TEXT("Color"), LandmineRules::FireColor(T));
		}
		C->SetWorldLocationAndRotation(F.Pos + FVector(0, 0, Size * 0.25f + F.Rise * F.Age), FRotator(0.f, F.Age * 200.f, 0.f));
		C->SetWorldScale3D(FVector(Size / 100.f));
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}
}

void AShotEffects::Emit(const FVector& Pos, const FVector& Vel, const FLinearColor& Color, float Size, float Life, float Gravity, bool bCube,
	float Stretch, float Grow, float Drag)
{
	TArray<FBit>& Pool = bCube ? CubeBits : SphereBits;
	int32& Next = bCube ? NextCube : NextSphere;
	if (Pool.Num() == 0)
	{
		return;
	}
	// Prefer a free slot; when all are busy, the oldest-placed one is recycled.
	int32 Index = Next;
	for (int32 k = 0; k < Pool.Num(); ++k)
	{
		const int32 Try = (Next + k) % Pool.Num();
		if (!Pool[Try].bActive)
		{
			Index = Try;
			break;
		}
	}
	Next = (Index + 1) % Pool.Num();
	FBit& B = Pool[Index];
	B.bActive = true;
	B.Pos = Pos;
	B.Vel = Vel;
	B.Age = 0.f;
	B.Life = Life;
	B.Size = Size;
	B.Gravity = Gravity;
	B.Stretch = Stretch;
	B.Grow = Grow;
	B.Drag = Drag;
	(bCube ? CubeMats : SphereMats)[Index]->SetVectorParameterValue(TEXT("Color"), Color);
}

void AShotEffects::SpawnBloodSpray(const FVector& Point, const FVector& Normal, float Scale)
{
	EnsurePools();
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Flesh, Point);
	}
	// Many small drops, no puff: on a giant that was one big pink ball. Far away a little bigger, so that they can be seen.
	const float Far = FMath::Clamp(FVector::Dist(CameraLocation(), Point) / 2000.f, 1.f, 3.f);
	const FVector N = Normal.GetSafeNormal();
	const float Speed = FMath::Sqrt(Scale);
	for (int32 i = 0; i < 26; ++i)
	{
		const float Dark = FMath::FRandRange(0.5f, 1.3f);
		Emit(Point + FMath::VRand() * 14.f * Scale, (N * FMath::FRandRange(60.f, 420.f) + FMath::VRand() * FMath::FRandRange(100.f, 330.f) + FVector(0, 0, 120.f)) * Speed,
			FLinearColor(0.16f * Dark, 0.002f, 0.002f), FMath::FRandRange(5.f, 12.f) * Speed * Far, FMath::FRandRange(0.5f, 1.f), 980.f, false, 1.7f);
	}
}

void AShotEffects::SpawnImpact(const FImpactInfo& I)
{
	if (I.Kind == EImpactKind::None)
	{
		return;
	}
	EnsurePools();
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayImpact(ShotFx::SoundFor(I.Kind), I.Point);
	}
	const FVector N = I.Normal.GetSafeNormal();
	const float S = I.Scale * 1.5f; // big and clear on a small phone screen
	// Far away splashes are drawn bigger still so they keep reading.
	const float Far = FMath::Clamp(FVector::Dist(CameraLocation(), I.Point) / 800.f, 1.f, 5.f);
	auto Rand = [](float A, float B) { return FMath::FRandRange(A, B); };
	auto Spray = [&](float Up, float Side) { return N * Up + FMath::VRand() * Side; };
	auto Tint = [](const FLinearColor& C, float K) { FLinearColor R = C * K; R.A = 1.f; return R; };
	switch (I.Kind)
	{
	case EImpactKind::Water:
		// A white column shooting up, droplets falling round it, a low ring of spray.
		Emit(I.Point, FVector(0, 0, 520.f * S), FLinearColor(0.9f, 0.96f, 1.f), 14.f * S * Far, 0.55f, 980.f, false, 4.f);
		for (int32 i = 0; i < 12; ++i)
		{
			Emit(I.Point + FMath::VRand() * 5.f, FVector(Rand(-170, 170), Rand(-170, 170), Rand(380, 760)) * S,
				Tint(I.Color, Rand(0.85f, 1.1f)), Rand(4.f, 8.f) * S * Far, Rand(0.6f, 0.95f), 980.f, false, 1.8f);
		}
		for (int32 i = 0; i < 5; ++i)
		{
			const FVector Out = FVector(FMath::Cos(i * 1.26f), FMath::Sin(i * 1.26f), 0.f);
			Emit(I.Point, Out * 160.f * S + FVector(0, 0, 60.f), FLinearColor(0.8f, 0.88f, 0.95f), 12.f * S * Far, 0.45f, 300.f, false, 1.f, 1.2f, 2.f);
		}
		break;
	case EImpactKind::Blood:
		for (int32 i = 0; i < 11; ++i)
		{
			Emit(I.Point, Spray(Rand(120, 380), Rand(120, 300)) * S, Tint(I.Color, Rand(0.7f, 1.3f)), Rand(3.f, 7.f) * S * Far,
				Rand(0.45f, 0.8f), 980.f, false, 1.6f);
		}
		for (int32 i = 0; i < 2; ++i)
		{
			Emit(I.Point + N * 6.f, Spray(40.f, 30.f), FLinearColor(0.6f, 0.03f, 0.03f), Rand(10.f, 16.f) * S * Far, 0.35f, 0.f, false, 1.f, 1.5f, 3.f);
		}
		break;
	case EImpactKind::Glass:
		// Glittering shards tumbling down.
		for (int32 i = 0; i < 10; ++i)
		{
			Emit(I.Point + N * 2.f, Spray(Rand(80, 260), Rand(100, 240)) * S, Tint(I.Color, Rand(0.9f, 1.6f)), Rand(2.5f, 6.f) * S * Far,
				Rand(0.5f, 0.9f), 980.f, true);
		}
		break;
	case EImpactKind::Sparks:
		for (int32 i = 0; i < 10; ++i)
		{
			Emit(I.Point, Spray(Rand(250, 600), Rand(250, 500)) * S, I.Color, Rand(1.5f, 3.f) * S * Far, Rand(0.15f, 0.35f), 980.f, false, 5.f);
		}
		break;
	case EImpactKind::Dirt:
	case EImpactKind::Dust:
	default:
	{
		// Chips/clods flying out, plus puffs of dust in the surface's colour that swell and drift.
		const bool bDirt = I.Kind == EImpactKind::Dirt;
		// Dirt is thrown higher, so it shows above the grass.
		for (int32 i = 0; i < (bDirt ? 10 : 7); ++i)
		{
			Emit(I.Point + N * 3.f, Spray(Rand(bDirt ? 350.f : 200.f, bDirt ? 650.f : 480.f), Rand(120, 280)) * S, Tint(I.Color, Rand(0.6f, 1.15f)),
				Rand(5.f, 9.f) * S * Far, Rand(0.55f, 0.9f), 980.f, true);
		}
		const FLinearColor Puff = bDirt ? FLinearColor(0.48f, 0.38f, 0.25f) : I.Color;
		for (int32 i = 0; i < 4; ++i)
		{
			Emit(I.Point + N * (bDirt ? 25.f : 8.f), Spray(Rand(60, 160), 50.f) * S, Tint(Puff, Rand(0.85f, 1.1f)), Rand(16.f, 28.f) * S * Far,
				Rand(0.55f, 0.85f), -20.f, false, 1.f, 1.6f, 2.5f);
		}
		break;
	}
	}
}

void AShotEffects::TickBits(TArray<FBit>& Pool, TArray<TObjectPtr<UStaticMeshComponent>>& Comps, float DeltaSeconds, const FVector& Cam)
{
	for (int32 i = 0; i < Pool.Num(); ++i)
	{
		FBit& B = Pool[i];
		UStaticMeshComponent* C = Comps[i];
		if (!B.bActive)
		{
			continue;
		}
		B.Age += DeltaSeconds;
		if (B.Age >= B.Life)
		{
			B.bActive = false;
			C->SetVisibility(false);
			continue;
		}
		B.Vel.Z -= B.Gravity * DeltaSeconds;
		B.Vel *= FMath::Max(0.f, 1.f - B.Drag * DeltaSeconds);
		B.Pos += B.Vel * DeltaSeconds;
		const float T = B.Age / B.Life;
		// Shrink away at the end (opaque unlit bits can't fade); puffs swell first.
		const float Size = B.Size * (1.f + B.Grow * T) * (T < 0.6f ? 1.f : 1.f - (T - 0.6f) / 0.4f);
		const float Len = Size * FMath::Max(1.f, B.Stretch * FMath::Min(B.Vel.Size() / 400.f, 1.f));
		const FRotator Rot = B.Stretch > 1.f ? B.Vel.Rotation() : FRotator(B.Age * 400.f, B.Age * 300.f, 0.f);
		C->SetWorldLocationAndRotation(B.Pos, Rot);
		C->SetWorldScale3D(FVector(Len, Size, Size) / 100.f);
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}
}

void AShotEffects::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FVector Cam = CameraLocation();
	for (int32 i = 0; i < Tracers.Num(); ++i)
	{
		FTracer& T = Tracers[i];
		UStaticMeshComponent* C = TracerComps[i];
		if (T.Duration <= 0.f)
		{
			continue;
		}
		T.Age += DeltaSeconds;
		if (T.Age >= T.Duration)
		{
			T.Duration = 0.f;
			C->SetVisibility(false);
			SpawnImpact(T.Impact);
			continue;
		}
		// A glowing streak (or the wall gun's spinning white brick) running from the muzzle to the target.
		const FVector Span = T.To - T.From;
		const float Dist = Span.Size();
		const FVector Dir = Span / FMath::Max(Dist, 1.f);
		const float A = T.Age / T.Duration;
		const FVector Head = T.From + Span * A;
		const float CamDist = FVector::Dist(Cam, Head);
		if (T.bBall)
		{
			C->SetWorldLocation(Head);
			C->SetWorldScale3D(FVector(0.34f) * FMath::Max(1.f, CamDist / 1800.f));
		}
		else if (T.bBrick)
		{
			C->SetWorldLocationAndRotation(Head, FRotator(T.Age * -900.f, Dir.Rotation().Yaw, 0.f));
			C->SetWorldScale3D(FVector(50.f, 25.f, 25.f) / 100.f * FMath::Max(1.f, CamDist / 2500.f));
		}
		else
		{
			// Thicker further away so it stays a few pixels wide; never longer than the way flown so far.
			const float Thick = FMath::Clamp(CamDist * 0.004f, 2.5f, 25.f);
			const float Len = FMath::Min(FMath::Max(180.f, CamDist * 0.08f), Dist * A + 30.f);
			C->SetWorldLocationAndRotation(Head - Dir * Len * 0.5f, Dir.Rotation());
			C->SetWorldScale3D(FVector(Len, Thick, Thick) / 100.f);
		}
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}
	TickBits(SphereBits, SphereComps, DeltaSeconds, Cam);
	TickBits(CubeBits, CubeComps, DeltaSeconds, Cam);
	Clock += DeltaSeconds;
	TickDashes(Cam);
	TickFireballs(DeltaSeconds);
	TickBeams(DeltaSeconds, Cam);
}
