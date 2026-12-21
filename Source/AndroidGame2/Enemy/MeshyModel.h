#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UCreatureAnimInstance;

/**
 * The user's static Meshy models rigged from code (tools/art/meshy_rig.py: Slime, Mosquito, Anaconda, Sentinel),
 * imported by tools/build-models.sh into /Game/Models/<Name>/SK_<Name> + MI_<Name>. Every rig has a Root bone and
 * a weightless Front bone in front of it: Root -> Front is the model's forward.
 */
namespace MeshyModel
{
	ANDROIDGAME2_API USkeletalMesh* Load(const TCHAR* Name);
	/** Bind-pose position of a bone in the mesh's component space (cm), zero if missing. */
	ANDROIDGAME2_API FVector BindLocation(const USkeletalMesh* Mesh, FName Bone);
	/** Mesh yaw (degrees) that turns the model's Root -> Front to the actor's +X, snapped to 90 degrees. */
	ANDROIDGAME2_API float ForwardYaw(const USkeletalMesh* Mesh);

	struct FSpawned
	{
		USkeletalMeshComponent* Mesh = nullptr;
		UCreatureAnimInstance* Anim = nullptr;
		float Yaw = 0.f;
		/** Imported size (cm, bind pose, unscaled): X = across, Y = front to back, Z = height (model frame). */
		FVector Size = FVector::OneVector;
	};
	/**
	 * A posable (UCreatureAnimInstance) component of the model attached to Parent, turned to face +X, its own material,
	 * no collision (the enemies keep their own invisible hitboxes), casting shadows. Mesh is null if not imported.
	 */
	ANDROIDGAME2_API FSpawned Spawn(AActor* Owner, USceneComponent* Parent, const TCHAR* Name);
}
