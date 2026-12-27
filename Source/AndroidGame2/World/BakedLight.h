#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInstanceDynamic;
class UVolumeTexture;
class UWorld;

/**
 * Torch light worked out beforehand (tools/bake-light.sh, on the PC): a box of cells over the rooms, each with how much light
 * arrives there and mostly from where, bounces off the walls included. The rooms' materials ("_Baked" versions, build_content.py
 * `add_baked_light`) look it up with ONE texture read per pixel, however many torches there are; no torch is a real light.
 * Files: Content/BakedLight/<Name>.bakedlight. Whoever moves a wall or a torch must bake again (test `World.BakedLight`).
 */
class ANDROIDGAME2_API FBakedLight
{
public:
	/** One torch / fire: where its light starts (world cm) and how strong it is (light on a surface 1 m away, facing it). */
	struct FEmitter
	{
		FVector Pos = FVector::ZeroVector;
		float Power = 10.f;
		float RadiusCm = 1400.f;
	};

	/** The box of cells: its lowest corner (world cm), turned by YawDegrees about it. */
	struct FGrid
	{
		FVector Corner = FVector::ZeroVector;
		float YawDegrees = 0.f;
		FVector CellCm = FVector(50.f);
		FIntVector Cells = FIntVector::ZeroValue;

		int32 Num() const { return Cells.X * Cells.Y * Cells.Z; }
		int32 Index(int32 X, int32 Y, int32 Z) const { return (Z * Cells.Y + Y) * Cells.X + X; }
		FVector SizeCm() const { return FVector(Cells) * CellCm; }
		FVector CellCenter(int32 X, int32 Y, int32 Z) const { return ToWorld((FVector(X, Y, Z) + 0.5) * CellCm); }
		FVector ToWorld(const FVector& Local) const { return Corner + Local.RotateAngleAxis(YawDegrees, FVector::UpVector); }
		FVector ToLocal(const FVector& World) const { return (World - Corner).RotateAngleAxis(-YawDegrees, FVector::UpVector); }
		bool Contains(const FVector& World, float MarginCm = 0.f) const;
	};

	/** The light in one place: All = what arrives on average, From = the direction most of it comes from x how one-sided it is (0..2). */
	struct FSample
	{
		float All = 0.f;
		FVector3f From = FVector3f::ZeroVector;
		/** On a surface facing Normal (the same sum as in the materials). */
		float On(const FVector3f& Normal) const { return All * FMath::Max(0.f, 1.f + FVector3f::DotProduct(From, Normal)); }
	};

	/** How far off the surface the light is looked up: never from a cell inside the wall. */
	static constexpr float OffSurfaceCm = 32.f;
	static constexpr float MaxOneSided = 2.f;

	FString Name;
	FGrid Grid;
	TArray<FEmitter> Emitters;
	/** How bright the map shows it (no new baking needed when changed). */
	float Gain = 1.f;

	bool IsUsed() const { return !Name.IsEmpty(); }
	bool IsLoaded() const { return Texels.Num() > 0 && Texels.Num() == Grid.Num(); }
	static FString FilePath(const FString& Name);
	/** Reads Name's file; false (and dark) if there is none or it was made for another box. */
	bool Load();
	bool Save(uint32 InKey);
	uint32 GetKey() const { return Key; }
	float GetBrightest() const { return Brightest; }
	/** The torches and the solid things of Owner inside the box as one number: differs from GetKey() = the light must be baked again. */
	uint32 MakeKey(const AActor& Owner) const;

	/** The light at a place (between the cells' centres like the graphics chip does it). */
	FSample At(const FVector& World) const;
	/** Made once, then the pixels are only kept if bKeep (At needs them). */
	UVolumeTexture* MakeTexture(bool bKeep);
	void Apply(UMaterialInstanceDynamic& Mat, UVolumeTexture* Texture) const;

	/** Follows the light of every torch and its bounces through the built map. Takes a minute; PC only. */
	void Bake(UWorld& World);

private:
	void Encode(const TArray<FVector4f>& Light);

	TArray<FColor> Texels; // RGB = From, A = sqrt(All / Brightest)
	float Brightest = 1.f;
	uint32 Key = 0;
};
