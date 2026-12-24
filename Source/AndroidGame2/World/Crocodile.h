#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/LakeTerrain.h"
#include "Crocodile.generated.h"

class AFPSCharacter;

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

	/** Lake day 12's one ambush: at a random moment of the first 3 minutes, or at once when the giant with the bow is dead
	 *  before that. */
	struct FAmbush
	{
		static constexpr float WithinSeconds = 180.f;
		static constexpr float NotBefore = 8.f;
		bool bOn = false;
		float Wait = 0.f;
		void Start(bool bLastDay, float Random01)
		{
			bOn = bLastDay;
			Wait = FMath::Lerp(NotBefore, WithinSeconds, FMath::Clamp(Random01, 0.f, 1.f));
		}
		/** True on the frame it should come out (once). */
		bool Tick(float DeltaSeconds, bool bBowGiantDead)
		{
			Wait -= DeltaSeconds;
			if (!bOn || (Wait > 0.f && !bBowGiantDead))
			{
				return false;
			}
			bOn = false;
			return true;
		}
	};
	/** Beyond this angle from where the player looks a spot counts as beside or behind them (out of the picture). */
	constexpr float AmbushMinAngleDeg = 65.f;
	/** Where in the lake (map metres, just off the shore) it comes out: a random spot behind or beside the player, not far
	 *  away; the one furthest round when they look away from every bit of near shore. */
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
	/** Lake Day 12 ambush: emerges from the water behind or beside the player and chases on land; instant kill on catch. */
	static ACrocodileAttack* AmbushFromWater(AFPSCharacter* Victim, const FVector& SpawnLoc);
	bool IsLandAmbush() const { return bLandAmbush; }

private:
	void Build();
	UPROPERTY(Transient) TObjectPtr<AFPSCharacter> Victim;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Head;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LowerJaw;
	FVector Start = FVector::ZeroVector;  // under the water
	FVector End = FVector::ZeroVector;    // at the camera
	float Age = 0.f;
	bool bSnapped = false;
	bool bLandAmbush = false;
};
