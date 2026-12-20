#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Fireplace.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** The night fires (FLakeTerrain::FirePlaces): plain numbers, unit tested. */
namespace FireRules
{
	/** The light sits this high over the logs (its drawn shadows, ShadowPainter::PaintPoint). */
	constexpr float LightHeightM = 0.9f;
	/** How far it lights (metres). */
	constexpr float LightRadiusM = 14.f;
	/** Light brightness (candela) and how much it flickers (+- fraction). */
	constexpr float IntensityCd = 45.f;
	constexpr float Flicker = 0.18f;
	/** Flicker 0..1 from time and a per-fire seed: a few uneven waves, never still. */
	inline float FlickerAt(float Time, float Seed)
	{
		const float W = FMath::Sin(Time * 7.3f + Seed) * 0.5f + FMath::Sin(Time * 12.9f + Seed * 2.1f) * 0.3f + FMath::Sin(Time * 3.1f + Seed * 0.7f) * 0.2f;
		return 0.5f + 0.5f * W;
	}
}

/**
 * A campfire, lit at night only (spawned by ALakeWorld::SetSunStage): a ring of stones, crossed logs, flickering
 * flame cones and glowing embers, with an orange point light (no real shadows on the phone: its tree / house / rock
 * shadows are drawn on the ground). It also tells the grass material where it is and how bright (MPC_Lake FireA /
 * FireB), since the grass is unlit and would not catch the light otherwise.
 */
UCLASS()
class ANDROIDGAME2_API AFireplace : public AActor
{
	GENERATED_BODY()

public:
	AFireplace();
	virtual void Tick(float DeltaSeconds) override;
	/** Which fire (0 = A, 1 = B) in the shared material parameters. */
	void SetIndex(int32 InIndex);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Build();
	void PublishToMaterials(float Power);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Flames;
	TArray<FVector> FlameScales;
	int32 Index = 0;
	float Time = 0.f;
	float Seed = 0.f;
};
