#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Audio/SoundSynth.h"
#include "ShotEffects.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
struct FHitResult;

/** What a shot hit, which decides the splash it throws up. */
enum class EImpactKind : uint8
{
	None,   // flew off into the sky
	Dirt,   // the ground: brown clods and a dust puff
	Dust,   // walls, trees, rocks...: puffs and chips in the surface's own colour
	Water,  // a splash column and droplets
	Blood,  // a creature
	Sparks, // metal
	Glass,  // windows: pale glittering shards
};

struct FImpactInfo
{
	EImpactKind Kind = EImpactKind::None;
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	FLinearColor Color = FLinearColor::White;
	float Scale = 1.f; // bigger guns, bigger splashes
};

/** Pure rules behind the shot effects (unit tested). */
namespace ShotFx
{
	struct FSurfaceLook
	{
		EImpactKind Kind = EImpactKind::Dust;
		FLinearColor Color = FLinearColor(0.55f, 0.53f, 0.5f);
	};
	/** The splash a surface makes, from its material's name (MI_Brick, M_Terrain, MI_QT_Bark, ...). */
	ANDROIDGAME2_API FSurfaceLook SurfaceForMaterialName(const FString& Name);
	/** Where the segment Start->End goes down through the water surface (if it does). */
	ANDROIDGAME2_API bool WaterCrossing(const FVector& Start, const FVector& End, float WaterZ, FVector& OutPoint);
	/** The sound a bullet makes landing there: flesh, dirt, wall, water or glass. */
	ANDROIDGAME2_API SoundSynth::EImpactSound SoundFor(EImpactKind Kind);
	/** Seconds a tracer takes to fly Distance cm: fast, but never so fast the eye misses it. */
	ANDROIDGAME2_API float TracerFlightTime(float DistanceCm);
	/** How long a laser beam stays visible (it thins away). */
	constexpr float LaserBeamLife = 0.18f;
	/** Its thickness (cm) Age seconds after the shot: full at once, then shrinking to nothing. */
	inline float LaserBeamThickness(float Age, float Full = 7.f)
	{
		return Age < 0.f || Age >= LaserBeamLife ? 0.f : Full * (1.f - Age / LaserBeamLife);
	}
	/** Colour of the wall gun's white bricks and their mortar (the dust it throws up is this colour). */
	inline FLinearColor WhiteBrickColor() { return FLinearColor(0.93f, 0.92f, 0.9f); }
	/** A shrapnel piece's arc: thrown from the blast so it lands Distance cm away (same height) after Seconds. */
	inline FVector ShrapnelVelocity(const FVector& HorizontalDir, float Distance, float Seconds, float Gravity = 980.f)
	{
		const FVector H = FVector(HorizontalDir.X, HorizontalDir.Y, 0.f).GetSafeNormal();
		return H * (Distance / Seconds) + FVector(0, 0, 0.5f * Gravity * Seconds);
	}
	inline FVector ArcPoint(const FVector& Start, const FVector& Vel, float T, float Gravity = 980.f)
	{
		return Start + Vel * T - FVector(0, 0, 0.5f * Gravity * T * T);
	}
}

/**
 * One per world: everything a shot leaves in the air that is not the gun itself - glowing tracers flying from the
 * muzzle to where the bullet landed, then the splash there (dirt clods, water, blood, sparks, or dust in the colour of
 * the wall that was hit). Pools of primitives moved in C++ (no particle assets in this project).
 */
UCLASS()
class ANDROIDGAME2_API AShotEffects : public AActor
{
	GENERATED_BODY()

public:
	AShotEffects();

	/** The world's effects actor (spawned on first use). */
	static AShotEffects* Get(UWorld* World);

	/** Works out what the shot from TraceStart hit (Hit valid when bHit), including going into the lake on the way.
	 *  OutEnd = where the tracer should stop. */
	static FImpactInfo Classify(const UWorld* World, const FHitResult& Hit, bool bHit, const FVector& TraceStart, const FVector& TraceEnd, FVector& OutEnd);

	/** A tracer from From to To; the impact (if any) bursts when it arrives. bBrick: the wall gun's white brick. */
	void FireTracer(const FVector& From, const FVector& To, const FImpactInfo& Impact, bool bBrick = false);
	/** The swap gun: a big white ball flying from From to To. */
	void FireBall(const FVector& From, const FVector& To, const FImpactInfo& Impact);
	/** The laser gun: a straight glowing red beam from From to To at once, fading in ShotFx::LaserBeamLife s; the splash
	 *  bursts straight away. */
	void FireLaser(const FVector& From, const FVector& To, const FImpactInfo& Impact);
	/** A splash right now. */
	void SpawnImpact(const FImpactInfo& Impact);
	/** One enemy struck another: a spray of dark red drops (Scale 1 = from somebody as big as a man) and the sound of a hit. */
	void SpawnBloodSpray(const FVector& Point, const FVector& Normal, float Scale);
	/** A ball of fire the size of the blast, dirt and smoke flying, sparks. */
	void SpawnExplosion(const FVector& Center, float Radius);
	/** The landmine under the player's own feet: SpawnExplosion plus fire, smoke and debris all round them (LandmineRules::FireRings). */
	void SpawnLandmineBlast(const FVector& Center, float Radius);
	/** A red barrel: SpawnExplosion under a huge boiling dome of fire that rolls up into a black cloud. */
	void SpawnBarrelBlast(const FVector& Center, float BlastRadius);
	/** Burning shrapnel flung out in arcs to about the blast's edge, each leaving a "- - - -" line, then raining down. */
	void SpawnShrapnel(const FVector& Center, float Radius);
	/** One soft puff (smoke behind a rocket, sparks off a fuse). */
	void SpawnPuff(const FVector& Pos, const FLinearColor& Color, float Size, float Life);

	/** Box-mapped white brick material (texture made at run time), shared by all walls. */
	UMaterialInterface* GetWhiteBrickMaterial();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	struct FTracer
	{
		FVector From, To;
		float Age = 0.f, Duration = 0.f;
		bool bBrick = false;
		bool bBall = false;
		FImpactInfo Impact;
	};
	/** One dash of the "- - - - -" line a bullet leaves behind: appears as the bullet passes, lingers, thins away. */
	struct FDash
	{
		FVector A, B;
		float Appear = 0.f, Die = 0.f; // seconds (effect clock)
		bool bActive = false;
	};
	struct FFireball
	{
		FVector Pos;
		float Age = 0.f, Life = 0.f, Radius = 0.f; // Age < 0: not burst yet
		float Rise = 0.f; // cm/s upwards
		bool bCools = false; // turns from fire to black smoke (LandmineRules::FireColor)
		bool bActive = false;
	};
	struct FBit
	{
		FVector Pos, Vel;
		float Age = 0.f, Life = 0.f, Size = 1.f, Gravity = 980.f, Drag = 0.f;
		float Grow = 0.f;      // puffs swell as they fade
		float Stretch = 1.f;   // droplets/sparks drawn long along their velocity
		bool bActive = false;
	};

	void EnsurePools();
	void TickBits(TArray<FBit>& Pool, TArray<TObjectPtr<UStaticMeshComponent>>& Comps, float DeltaSeconds, const FVector& Cam);
	UStaticMeshComponent* MakePart(UStaticMesh* Mesh, UMaterialInterface* Mat);
	void Emit(const FVector& Pos, const FVector& Vel, const FLinearColor& Color, float Size, float Life, float Gravity, bool bCube,
		float Stretch = 1.f, float Grow = 0.f, float Drag = 0.f);
	FVector CameraLocation() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> TracerComps;
	/** The swap gun's white ball: its mesh and material (put on a tracer for that shot). */
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> BallMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> StreakMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BallMat;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> DashComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BeamComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> FireballComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FireballMats;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SphereComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> CubeComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SphereMats;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CubeMats;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> TracerMat;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BrickTracerMat;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WhiteBrickMat;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> WhiteBrickTex;

	struct FBeam
	{
		FVector From, To;
		float Age = 0.f;
		bool bActive = false;
	};
	TArray<FBeam> Beams;
	int32 NextBeam = 0;
	void TickBeams(float DeltaSeconds, const FVector& Cam);
	TArray<FTracer> Tracers;
	TArray<FDash> Dashes;
	TArray<FFireball> Fireballs;
	int32 NextDash = 0, NextFireball = 0;
	float Clock = 0.f;
	void AddTrail(const FVector& From, const FVector& To, float FlightTime, float Delay = 0.f);
	void TickDashes(const FVector& Cam);
	void TickFireballs(float DeltaSeconds);
	void AddFireball(const FVector& Pos, float Radius, float Life, const FLinearColor& Color, float Delay = 0.f, float Rise = 0.f, bool bCools = false);
	/** One bit per pooled component (same index). */
	TArray<FBit> SphereBits, CubeBits;
	int32 NextSphere = 0, NextCube = 0;
	int32 NextTracer = 0;
};
