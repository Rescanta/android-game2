#include "Player/WeaponPictogram.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/WeaponModels.h"

TArray<FVector2D> FWeaponPictogram::Hull(TArray<FVector2D> Points)
{
	Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	TArray<FVector2D> Out;
	// Lower side left to right, then the upper side back.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const int32 Start = Out.Num();
		for (int32 i = 0; i < Points.Num(); ++i)
		{
			const FVector2D& P = Points[Pass == 0 ? i : Points.Num() - 1 - i];
			while (Out.Num() >= Start + 2 && FVector2D::CrossProduct(Out.Last() - Out.Last(1), P - Out.Last()) <= 1.e-6)
			{
				Out.Pop();
			}
			Out.Add(P);
		}
		Out.Pop(); // the other pass starts with it
	}
	return Out;
}

FWeaponPictogram FWeaponPictogram::Make(AActor* Owner, EWeapon Weapon)
{
	FWeaponPictogram Out;
	FWeaponModelKit Kit = FWeaponModelKit::Load(Owner);
	Kit.Barrel = nullptr; // (only basic shapes can be drawn here)
	if (!Owner || !Kit.IsValid())
	{
		return Out;
	}
	USceneComponent* Model = NewObject<USceneComponent>(Owner);
	Model->RegisterComponent();
	WeaponModels::Build(Owner, Model, Weapon, Kit);
	TArray<USceneComponent*> Parts;
	Model->GetChildrenComponents(true, Parts);
	FBox2D Bounds(ForceInit);
	for (USceneComponent* C : Parts)
	{
		const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(C);
		if (!Part)
		{
			continue;
		}
		// Points on the engine's basic shapes (100 cm, centred).
		TArray<FVector> Points;
		const UStaticMesh* Mesh = Part->GetStaticMesh();
		if (Mesh == Kit.Cube)
		{
			for (int32 i = 0; i < 8; ++i)
			{
				Points.Add(FVector(i & 1 ? 50.f : -50.f, i & 2 ? 50.f : -50.f, i & 4 ? 50.f : -50.f));
			}
		}
		else
		{
			constexpr int32 Sides = 20;
			const int32 Rings = Mesh == Kit.Sphere ? 9 : 2;
			for (int32 r = 0; r < Rings; ++r)
			{
				const float Up = -1.f + 2.f * r / (Rings - 1);
				const float Radius = Mesh == Kit.Sphere ? FMath::Cos(Up * UE_HALF_PI) : Mesh == Kit.Cone && r == 1 ? 0.f : 1.f;
				const float Z = Mesh == Kit.Sphere ? FMath::Sin(Up * UE_HALF_PI) : Up;
				for (int32 s = 0; s < Sides; ++s)
				{
					const float A = UE_TWO_PI * s / Sides;
					Points.Add(FVector(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius, Z) * 50.f);
				}
			}
		}
		const FTransform Xf = Part->GetComponentTransform().GetRelativeTransform(Model->GetComponentTransform());
		TArray<FVector2D> Flat;
		for (const FVector& P : Points)
		{
			const FVector At = Xf.TransformPosition(P);
			Flat.Add(FVector2D(At.X, -At.Z));
			Bounds += Flat.Last();
		}
		Out.Shapes.Add(Hull(MoveTemp(Flat)));
	}
	for (USceneComponent* C : Parts)
	{
		C->DestroyComponent();
	}
	Model->DestroyComponent();
	if (Bounds.bIsValid)
	{
		const FVector2D Centre = Bounds.GetCenter();
		const double Scale = 1.0 / FMath::Max(Bounds.GetSize().GetMax(), 1.0);
		Out.Size = Bounds.GetSize() * Scale;
		for (TArray<FVector2D>& Shape : Out.Shapes)
		{
			for (FVector2D& P : Shape)
			{
				P = (P - Centre) * Scale;
			}
		}
	}
	return Out;
}
