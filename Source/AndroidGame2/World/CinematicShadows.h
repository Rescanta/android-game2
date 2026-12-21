#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Game/GameSettings.h"

/**
 * The sun casts real shadows only from creatures and allies (its light has bCastShadowsFromCinematicObjectsOnly;
 * ALakeWorld): their parts are flagged bCastCinematicShadow here. Called from their Tick; it only looks every 30th
 * frame (spread over actors), which also catches parts added later (spears drawn, bodies swapped).
 * SETTINGS -> ENEMIES on LOW: no real shadows from them (the flag is cleared again), applied within 30 frames.
 */
namespace CinematicShadows
{
	inline void Mark(AActor* Actor)
	{
		if (!Actor || (GFrameCounter + Actor->GetUniqueID()) % 30 != 0)
		{
			return;
		}
		const bool bOn = FGameSettings::EnemyShadows(FGameSettings::Get().Enemies);
		TInlineComponentArray<UPrimitiveComponent*> Parts(Actor);
		for (UPrimitiveComponent* P : Parts)
		{
			if (P && P->CastShadow && P->bCastCinematicShadow != bOn)
			{
				P->bCastCinematicShadow = bOn;
				P->MarkRenderStateDirty();
			}
		}
	}
}
