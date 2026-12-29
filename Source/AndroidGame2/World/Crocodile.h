#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/LakeTerrain.h"
#include "Crocodile.generated.h"

class AFPSCharacter;
class UMaterialInterface;

/**
 * The lake hides a crocodile: the moment the player's feet are CrocodileRules::AttackDepthCm or deeper in the lake,
 * it bursts out of the water right in front of them and snaps: dead at once. Nothing warns of it, it can't be seen
 * before, outrun or dodged (the player is frozen the instant it strikes). Plain C++ rules, unit tested.
 */
namespace CrocodileRules
{
	/** Feet this deep (cm) under the water surface, over the lake: the crocodile strikes. */
	constexpr float AttackDepthCm = 35.f;
	/** From bursting out of the water to the jaws shutting on the player (the kill). */
	constexpr float SnapSeconds = 0.35f;
	/** The whole show: burst, snap, then it drags itself back under. */
	constexpr float LifeSeconds = 1.6f;
	/** After a strike (only survivable with invincibility) it waits this long before striking again. */
	constexpr float RearmSeconds = 2.f;

	inline bool InReach(bool bOverLake, float FeetDepthCm)
	{
		return bOverLake && FeetDepthCm >= AttackDepthCm;
	}

	/** Watches the player's depth: Tick returns true on the frame the crocodile strikes. */
	struct FWatch
	{
		float Cooldown = 0.f;
		bool Tick(float DeltaSeconds, bool bInReach)
		{
			Cooldown = FMath::Max(0.f, Cooldown - DeltaSeconds);
			if (!bInReach || Cooldown > 0.f)
			{
				return false;
			}
			Cooldown = RearmSeconds;
			return true;
		}
	};

	// The one that comes out of the lake on Lake day 14, once the brute with the axe is dead (FLakeFinale, ACrocodileEnemy).
	constexpr float LandHealth = 5000.f;       // x1.5 on the Lake like everybody's
	constexpr float LandSpeedCmS = 710.f;      // a little slower than the player walks
	constexpr float SwimSpeedCmS = 450.f;      // half as fast again as the player swims
	constexpr float SwimDepthCm = 165.f;       // its feet this far under the surface: nothing of it shows (where the lake is deep enough)
	constexpr float SwimFromCm = 90.f;         // swims in water deeper than this, walks out again below SwimUntilCm
	constexpr float SwimUntilCm = 70.f;
	constexpr float RiseWithinCm = 450.f;      // this near it comes up at its victim
	constexpr float BiteReachCm = 185.f;       // from its middle to the player's: one bite kills
	constexpr float BiteHeightCm = 190.f;
	/** Beyond this angle from where the player looks a spot counts as beside or behind them (out of the picture). */
	constexpr float AmbushMinAngleDeg = 65.f;
	/** This far round from where the player looks (or further) is behind them. */
	constexpr float BehindAngleDeg = 125.f;
	/** Where in the lake (map metres, just off the shore) it comes out, not far away: a random spot behind the player; if there
	 *  is none beside them; else the one furthest round. */
	ANDROIDGAME2_API FVector2D ChooseAmbush(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, const FVector2D& Look, FRandomStream& Rng);

	/** 0..1: how far the head has come out of the water / towards the camera (eases out, then sinks back). */
	inline float Rise(float T)
	{
		if (T < SnapSeconds)
		{
			const float A = T / SnapSeconds;
			return 1.f - (1.f - A) * (1.f - A);
		}
		const float Sink = (T - SnapSeconds - 0.4f) / (LifeSeconds - SnapSeconds - 0.4f);
		return 1.f - FMath::Clamp(Sink, 0.f, 1.f);
	}
	/** Jaw gape in degrees: wide open while it bursts out, slammed shut at SnapSeconds. */
	inline float JawDeg(float T)
	{
		return T < SnapSeconds * 0.8f ? 38.f : FMath::Max(0.f, 38.f * (1.f - (T - SnapSeconds * 0.8f) / (SnapSeconds * 0.2f)));
	}
}

/** The primitive crocodile's looks, shared by the one that strikes in the water and the one that comes on land. */
namespace CrocodileModel
{
	struct FMaterials
	{
		UMaterialInterface* Scales = nullptr;
		UMaterialInterface* Belly = nullptr;
		UMaterialInterface* Mouth = nullptr;
		UMaterialInterface* Teeth = nullptr;
		UMaterialInterface* Eyes = nullptr;
	};
	FMaterials MakeMaterials(UObject* Outer);
	/** Adds one part; bSolid: a big one (a hitbox where it can be shot). */
	using FAddPart = TFunctionRef<void(USceneComponent* Parent, const TCHAR* Shape, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot, bool bSolid)>;
	/** Skull, eyes and both jaws with their teeth, +X = forwards; LowerJaw hinges open by a negative pitch. */
	void BuildHead(USceneComponent* Head, USceneComponent* LowerJaw, const FMaterials& Mats, FAddPart Part);
	/** Where the lower jaw's hinge is on the head. */
	inline const FVector JawHinge(-10.f, 0.f, -14.f);
}

/** One strike: a primitive crocodile (dark scaly body, long snout, white teeth, yellow eyes) spawned under the water
 *  in front of the player, lunging up at the camera; kills the player at CrocodileRules::SnapSeconds. */
UCLASS()
class ANDROIDGAME2_API ACrocodileAttack : public AActor
{
	GENERATED_BODY()

public:
	ACrocodileAttack();
	virtual void Tick(float DeltaSeconds) override;
	/** Starts a strike on Victim (freezes them, the kill follows at SnapSeconds). */
	static ACrocodileAttack* Strike(AFPSCharacter* Victim, float WaterZ);

private:
	void Build();
	UPROPERTY(Transient) TObjectPtr<AFPSCharacter> Victim;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Head;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LowerJaw;
	FVector Start = FVector::ZeroVector;  // under the water
	FVector End = FVector::ZeroVector;    // at the camera
	float Age = 0.f;
	bool bSnapped = false;
};
