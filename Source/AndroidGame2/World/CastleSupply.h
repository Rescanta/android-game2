#pragma once

#include "CoreMinimal.h"
#include "Game/GrandSurvivalRules.h"
#include "GameFramework/Actor.h"
#include "CastleSupply.generated.h"

/**
 * Something lying in the Grand Castle that is taken by walking over it (GrandSurvival::ESupply): an ammo box, food, grenades,
 * gold, fury. On a flat stone with a coloured rim and a thin beam of light, turning slowly. Taken, only the stone stays (its
 * rim dark) until it is back; one an enemy left behind (bDropped) has no stone and is gone for good. ALakeGameMode decides
 * who takes what (LakeGameModeGrandCastle.cpp); guns are AWeaponPickups. Primitives only.
 */
UCLASS()
class ANDROIDGAME2_API ACastleSupply : public AActor
{
	GENERATED_BODY()

public:
	ACastleSupply();
	/** Right after spawning. */
	void Setup(GrandSurvival::ESupply InKind, bool bInDropped = false);
	GrandSurvival::ESupply GetKind() const { return Kind; }
	/** It lies there (not taken). */
	bool IsThere() const { return bThere; }
	void SetThere(bool bNow);
	/** Dropped: seconds until it is gone (it blinks towards the end). */
	void SetTimeLeft(float Seconds) { TimeLeft = Seconds; }
	/** Shown at all: near enough to the player and on their storey. */
	void SetShown(bool bNow);

	static FLinearColor Colour(GrandSurvival::ESupply Kind);

	virtual void Tick(float DeltaSeconds) override;

private:
	void Build();

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Contents;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Rim;
	GrandSurvival::ESupply Kind = GrandSurvival::ESupply::Ammo;
	bool bDropped = false;
	bool bThere = true;
	float Age = 0.f;
	float TimeLeft = -1.f;
};
