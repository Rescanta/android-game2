#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UObject;
class UWorld;

/**
 * How the Meshy allies (fighter, machine gunner) are shaded: they hardly take the sun's light (no shine, no hot
 * highlights), their colour comes from a steady self-light instead (dimmed with the stage like the unlit grass);
 * they still cast real sun shadows (CinematicShadows). Numbers are plain C++ (unit tested).
 */
namespace AllyLook
{
	/** Share of the skin colour still lit by the sun / torch (M_SkinTex "Tint"). */
	constexpr float LitShare = 0.15f;
	/** Brightness of the self-lit colour at full day (emissive = colour x this x stage brightness). */
	constexpr float SelfLight = 0.8f;
	/** M_SkinTex "Roughness": fully rough, no shiny highlight. */
	constexpr float Roughness = 1.f;

	/** M_SkinTex "Glow" giving SelfLight x DayBrightness on top of a LitShare-tinted colour. */
	inline float GlowFor(float DayBrightness) { return SelfLight * FMath::Clamp(DayBrightness, 0.f, 1.f) / LitShare; }

	/** A copy of the ally's skin (MI_Shadow / MI_Gunner) shaded as above for this world's sun stage. */
	ANDROIDGAME2_API UMaterialInstanceDynamic* SunProofSkin(UObject* Outer, UMaterialInterface* Base, const UWorld* World);
}
