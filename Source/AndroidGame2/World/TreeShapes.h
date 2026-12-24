#pragma once

#include "CoreMinimal.h"

/**
 * Where the branches and leaves of each downloaded tree are (cells of the model's own space, UE axes, made by
 * tools/art/tree_shapes.py). The trees themselves are solid only as a 3 m trunk; the wire gun hooks onto all of them.
 */
struct ANDROIDGAME2_API FTreeShape
{
	const TCHAR* MeshName;
	float CellCm;
	const int8* Cells; // x, y, z of each
	int32 Num;

	/** The shape of this mesh ("SM_QT_Pine_1"), or null. */
	static const FTreeShape* Find(const FString& MeshName);

	/** A ray from Start along Dir (unit) against the tree standing at Tree. OutHook = a point inside the first branch or
	 *  bunch of leaves it meets between Near and Range; returns its distance, < 0 = none. */
	float Trace(const FTransform& Tree, const FVector& Start, const FVector& Dir, float Near, float Range, FVector& OutHook) const;
};
