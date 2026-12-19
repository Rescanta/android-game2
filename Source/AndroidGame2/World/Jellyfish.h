#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Jellyfish.generated.h"

class UStaticMeshComponent;

/**
 * The lake is full of jellyfish: stepping in deeper than knee-high gets the player stung to death in about 5 seconds
 * (whatever their max health). Plain C++, unit tested. Deliberately simple for now (the user may change it later).
 */
namespace JellyfishRules
{
	/** Feet this deep (cm) under the water surface, over the lake: they sting. */
	constexpr float StingDepthCm = 40.f;
	constexpr float SecondsToKill = 5.f;
	/** Stings come in small bites this often (seconds), not every frame. */
	constexpr float StingInterval = 0.25f;
	inline float DamagePerSting(float MaxHealth) { return MaxHealth * StingInterval / SecondsToKill; }
	/** How many float in the lake. */
	constexpr int32 Count = 40;
	/** The nearest few drift towards a player in the water. */
	constexpr int32 Hunters = 5;
	constexpr float HuntSpeedCmS = 150.f;

	/** Stinging clock: Tick returns the damage to deal now (0 most frames). Leaving the water resets it. */
	struct FSting
	{
		float Time = 0.f;
		float Tick(float DeltaSeconds, bool bInWater, float MaxHealth)
		{
			if (!bInWater)
			{
				Time = 0.f;
				return 0.f;
			}
			Time += DeltaSeconds;
			float Damage = 0.f;
			while (Time >= StingInterval)
			{
				Time -= StingInterval;
				Damage += DamagePerSting(MaxHealth);
			}
			return Damage;
		}
	};
}

/**
 * The jellyfish themselves (one actor, spawned with the map): JellyfishRules::Count pink glowing domes with a few
 * dangling tentacles, floating just under the lake surface, bobbing and pulsing; the nearest ones drift towards the
 * player while they are in the water. Pure decoration: the stings are JellyfishRules::FSting in the player.
 */
UCLASS()
class ANDROIDGAME2_API AJellyfishSwarm : public AActor
{
	GENERATED_BODY()

public:
	AJellyfishSwarm();
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	struct FJelly
	{
		FVector Home;  // where it floats when nobody is in the water
		FVector Pos;
		float Phase = 0.f;
	};
	TArray<FJelly> Jellies;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Bodies;
};
