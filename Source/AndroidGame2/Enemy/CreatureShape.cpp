#include "Enemy/CreatureShape.h"

#include "Components/SkeletalMeshComponent.h"

#include "Enemy/CreatureShapes.inl"

const FCreatureShape* FCreatureShape::Find(const FString& InModel)
{
	for (const FCreatureShape& S : CreatureShapes::All())
	{
		if (InModel == S.Model)
		{
			return &S;
		}
	}
	return nullptr;
}

bool FCreatureShape::IsCrossedBy(const USkeletalMeshComponent& Mesh, const FVector& From, const FVector& To, float Factor, float ExtraCm, FVector* OutAt) const
{
	const float Scale = Mesh.GetComponentScale().GetAbsMax();
	TArray<FTransform, TInlineAllocator<64>> At;
	TArray<double, TInlineAllocator<64>> Radius; // (with the bone: a flyer's bigger wings, an archer's shorter claws)
	for (const TCHAR* Name : Bones)
	{
		const FTransform T = Mesh.GetSocketTransform(Name);
		At.Add(T);
		const double Size = T.GetScale3D().GetAbsMax() / BoneScale;
		Radius.Add(Size > 0.2 * Scale ? RadiusCm * Size * Factor + ExtraCm : 0.0); // (0: folded away, the wings of those that don't fly)
	}
	const double Length = FVector::Dist(From, To);
	const FVector Dir = (To - From) / FMath::Max(Length, 1.0);
	double First = MAX_dbl;
	for (int32 i = 0; i < Points.Num(); i += 4)
	{
		const int32 Bone = Points[i];
		const double R = Radius[Bone];
		if (R <= 0.0)
		{
			continue;
		}
		const FVector P = At[Bone].TransformPosition(FVector(Points[i + 1], Points[i + 2], Points[i + 3]) * 0.1) - From;
		const double Along = P | Dir;
		const double Off2 = P.SizeSquared() - Along * Along;
		if (Along > 0.0 && Along < Length + R && Off2 < R * R)
		{
			First = FMath::Min(First, Along);
			if (!OutAt)
			{
				return true;
			}
		}
	}
	if (First == MAX_dbl)
	{
		return false;
	}
	if (OutAt)
	{
		*OutAt = From + Dir * FMath::Min(First, Length);
	}
	return true;
}
