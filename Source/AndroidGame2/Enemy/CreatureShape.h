#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;

/**
 * Where a 3D model's body really is, for bullets: points all over its skin (as modelled), each carried by the bone that moves it most,
 * a ball of RadiusCm round each. The models' physics assets are a few big shapes that reach up to half a metre past the
 * visible body, so shots into the air beside a creature hit it (user: blood though I missed). They still find the creature; then a
 * shot counts only if its line passes through one of these balls. Written by the test Enemy.HitShape (-writehitshapes) into
 * CreatureShapes.inl; a model imported anew needs that again (the test says so).
 */
struct ANDROIDGAME2_API FCreatureShape
{
	/** The points are this share of the model's height apart, and the balls as big: no gaps between them. */
	static constexpr float PointShare = 0.04f;
	/** Far away the creature is a flat picture, its hidden model stands still in some other pose: more room. */
	static constexpr float FlatFactor = 3.f;

	const TCHAR* Model = nullptr;
	float RadiusCm = 0.f;  // model's own size
	float BoneScale = 1.f; // of its bones as modelled (the exporter leaves them 100 times as big or so)
	TConstArrayView<const TCHAR*> Bones;
	/** Bone (index into Bones), then the place in that bone's own space (0.1 cm). */
	TConstArrayView<int16> Points;
	int32 Num() const { return Points.Num() / 4; }

	/** nullptr = unknown model. */
	static const FCreatureShape* Find(const FString& Model);
	/**
	 * Does the line From -> To (world) pass through the body of Mesh as it is posed now (its balls Factor times as big, ExtraCm bigger)?
	 * OutAt: where it goes in.
	 */
	bool IsCrossedBy(const USkeletalMeshComponent& Mesh, const FVector& From, const FVector& To, float Factor = 1.f, float ExtraCm = 0.f, FVector* OutAt = nullptr) const;
};
