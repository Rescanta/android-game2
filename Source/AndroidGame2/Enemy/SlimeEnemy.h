#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "SlimeEnemy.generated.h"

class USkeletalMeshComponent;
class UCreatureAnimInstance;

/**
 * Slime rules (plain C++, unit tested). A slime hops at the player: it squashes down, springs up and flies forward,
 * lands with a splat (biting whoever it lands next to), and so on. A big slime that is killed splits into SplitCount
 * small slimes that burst out round where it died; a small one just dies (they don't split again).
 */
namespace SlimeRules
{
	/** 0 = big (the one that is spawned), 1 = small (from a split). */
	constexpr int32 MaxGeneration = 1;
	constexpr int32 SplitCount = 3;
	inline bool Splits(int32 Generation) { return Generation < MaxGeneration; }
	/** Width of the blob (cm). The model is ~1.9 m wide and 1.15 m tall. */
	inline float WidthCm(int32 Generation) { return Generation <= 0 ? 170.f : 85.f; }
	inline float Health(int32 Generation) { return Generation <= 0 ? 200.f : 50.f; }
	inline float BiteDamage(int32 Generation) { return Generation <= 0 ? 20.f : 8.f; }
	/** Ground speed while in the air (cm/s): half as wide, so slower (the square root of its size). */
	inline float HopSpeed(int32 Generation) { return Generation <= 0 ? 700.f : 495.f; }

	/** One hop: squash, then in the air (moving), then the landing splat (bites here). Seconds. */
	constexpr float SquashS = 0.28f;
	constexpr float AirS = 0.5f;
	constexpr float LandS = 0.16f;
	constexpr float CycleS = SquashS + AirS + LandS;
	enum class EPhase : uint8 { Squash, Air, Land };
	inline EPhase PhaseAt(float T)
	{
		T = FMath::Fmod(FMath::Max(T, 0.f), CycleS);
		return T < SquashS ? EPhase::Squash : T < SquashS + AirS ? EPhase::Air : EPhase::Land;
	}
	/** Height of the hop (0..1 of the peak) at T seconds into the cycle: a parabola while in the air. */
	inline float HopHeight(float T)
	{
		T = FMath::Fmod(FMath::Max(T, 0.f), CycleS);
		if (T < SquashS || T >= SquashS + AirS)
		{
			return 0.f;
		}
		const float A = (T - SquashS) / AirS;
		return 4.f * A * (1.f - A);
	}
	/** Squash / stretch: the blob's height x this (its width x 1 / sqrt of it, so it keeps its volume). */
	inline float Stretch(float T)
	{
		T = FMath::Fmod(FMath::Max(T, 0.f), CycleS);
		if (T < SquashS)
		{
			return 1.f - 0.3f * FMath::Sin(PI * T / SquashS);                  // crouch before the jump
		}
		if (T < SquashS + AirS)
		{
			const float A = (T - SquashS) / AirS;
			return 1.f + 0.25f * FMath::Sin(PI * FMath::Min(A * 1.6f, 1.f));  // long on take-off, round at the top
		}
		return 1.f - 0.35f * FMath::Sin(PI * (T - SquashS - AirS) / LandS);   // splat
	}
	/** Where (relative to the dead big slime, cm) and which way (unit) the small ones burst out: 120 degrees apart. */
	inline FVector2D SplitDir(int32 Index, float FacingYawDeg)
	{
		const float A = FMath::DegreesToRadians(FacingYawDeg + 360.f * Index / SplitCount);
		return FVector2D(FMath::Cos(A), FMath::Sin(A));
	}
	inline float SplitOffsetCm(int32 Generation) { return WidthCm(Generation) * 0.3f; }
}

/**
 * The user's Meshy slime (/Game/Models/Slime, rigged by tools/art/meshy_rig.py: Root + Top). Hops at the player
 * (SlimeRules), bites when it lands next to them; shots to its face (eyes, front top) are headshots. Killed, a big
 * one splits into 3 small slimes (ALakeGameMode::RegisterEnemy).
 */
UCLASS()
class ANDROIDGAME2_API ASlimeEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	ASlimeEnemy();

	/** 0 = big, 1 = small. Call before FinishSpawning (sizes the capsule, sets health). */
	void SetGeneration(int32 InGeneration);
	int32 GetGeneration() const { return Generation; }
	bool UsesModel() const { return Model != nullptr; }

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnDeath() override;

private:
	void BuildBody();
	void Animate(float DeltaSeconds);
	/** The small slimes bursting out of a killed big one. */
	void Split();

	int32 Generation = 0;
	float HopTime = 0.f;
	float WobbleTime = 0.f;
	/** Set by a hit: the blob quivers. */
	float Quiver = 0.f;
	bool bBitThisHop = false;
	float ModelScale = 1.f;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;

	virtual void OnHurt(float Amount) override { Quiver = 1.f; }
};
