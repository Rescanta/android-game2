#include "World/TreeShapes.h"

namespace TreeShapesData
{
#include "World/TreeShapes.inl"
}

const FTreeShape* FTreeShape::Find(const FString& MeshName)
{
	for (const FTreeShape& S : TreeShapesData::Shapes)
	{
		if (MeshName == S.MeshName)
		{
			return &S;
		}
	}
	return nullptr;
}

float FTreeShape::Trace(const FTransform& Tree, const FVector& Start, const FVector& Dir, float Near, float Range, FVector& OutHook) const
{
	const float Scale = Tree.GetScale3D().Z;
	if (Scale <= 0.f)
	{
		return -1.f;
	}
	// In the model's space (the scale is the same all ways), each cell a ball a little bigger than itself: aiming between
	// two leaves counts too.
	const FVector From = Tree.InverseTransformPosition(Start);
	const FVector Along = Tree.InverseTransformVectorNoScale(Dir);
	const float RadiusSq = FMath::Square(CellCm * 0.62f), Far = Range / Scale, Close = FMath::Max(0.f, Near) / Scale;
	float Best = Far;
	bool bHit = false;
	for (int32 i = 0; i < Num; ++i)
	{
		const FVector C = (FVector(Cells[i * 3], Cells[i * 3 + 1], Cells[i * 3 + 2]) + 0.5) * CellCm;
		const float T = FVector::DotProduct(C - From, Along);
		if (T > Close && T < Best && FVector::DistSquared(From + Along * T, C) < RadiusSq)
		{
			Best = T;
			bHit = true;
		}
	}
	if (!bHit)
	{
		return -1.f;
	}
	OutHook = Start + Dir * Best * Scale;
	return Best * Scale;
}
