#pragma once

#include "CoreMinimal.h"

/**
 * Drawn shadows: the sun casts no real shadows from the scenery (only from creatures and allies), so the shadows of
 * trees, the house, rocks and bushes are painted once per sun stage into a greyscale picture of the whole map
 * (255 = lit, darker = in shadow), which the ground, grass and water multiply by. At night the same picture holds the
 * shadows thrown by the two fires instead. Plain C++ (metres, lake-local coordinates, ground taken as flat under each
 * caster), unit tested; ALakeWorld turns the pixels into a texture.
 */
struct ANDROIDGAME2_API FShadowCaster
{
	enum class EKind : uint8
	{
		Blob,  // round crown / rock / bush: a ball of Radius whose bottom and top are Bottom..Top above the ground
		Trunk, // upright pole of Radius from the ground to Top
		Box,   // upright box (the house): HalfSize footprint turned by YawDegrees, from the ground to Top
	};
	EKind Kind = EKind::Blob;
	FVector2D XY = FVector2D::ZeroVector;
	float Radius = 1.f;
	float Bottom = 0.f;
	float Top = 1.f;
	FVector2D HalfSize = FVector2D(1.f, 1.f);
	float YawDegrees = 0.f;
	/** How dark its shadow is (0 none .. 1 black). Leafy crowns let some light through. */
	float Darkness = 0.5f;
	/** Struck down (a tree): throws no shadow for now. */
	bool bGone = false;

	static FShadowCaster MakeBlob(const FVector2D& XY, float Radius, float Bottom, float Top, float Darkness)
	{
		FShadowCaster C;
		C.Kind = EKind::Blob;
		C.XY = XY;
		C.Radius = Radius;
		C.Bottom = Bottom;
		C.Top = Top;
		C.Darkness = Darkness;
		return C;
	}
	static FShadowCaster MakeTrunk(const FVector2D& XY, float Radius, float Top, float Darkness)
	{
		FShadowCaster C;
		C.Kind = EKind::Trunk;
		C.XY = XY;
		C.Radius = Radius;
		C.Top = Top;
		C.Darkness = Darkness;
		return C;
	}
	static FShadowCaster MakeBox(const FVector2D& Center, const FVector2D& HalfSize, float YawDegrees, float Top, float Darkness)
	{
		FShadowCaster C;
		C.Kind = EKind::Box;
		C.XY = Center;
		C.HalfSize = HalfSize;
		C.YawDegrees = YawDegrees;
		C.Top = Top;
		C.Darkness = Darkness;
		return C;
	}
};

class ANDROIDGAME2_API FShadowPainter
{
public:
	/** A Size x Size picture covering Min..Max (metres). */
	FShadowPainter(const FVector2D& InMin, const FVector2D& InMax, int32 InSize);

	/** Longest a shadow is drawn (metres): a sun near the horizon would otherwise stretch them across the map. */
	static constexpr float MaxShadowLength = 45.f;

	/** Sun shadows. ElevationDeg above the horizon; LightYawDeg = compass direction the light travels in (shadows
	 *  point that way). */
	void PaintSun(const TArray<FShadowCaster>& Casters, float ElevationDeg, float LightYawDeg);
	/** Shadows thrown by a point light (a fire) at LightXY, LightHeight metres up, reaching Radius metres. */
	void PaintPoint(const TArray<FShadowCaster>& Casters, const FVector2D& LightXY, float LightHeight, float Radius);
	/** Soft edges: box blur of Radius pixels, run twice. */
	void Blur(int32 Radius);

	/** 255 = lit .. 0 = black, at a point (metres); outside the picture: lit. */
	uint8 At(const FVector2D& P) const;
	int32 GetSize() const { return Size; }
	const TArray<uint8>& GetPixels() const { return Pixels; }
	FVector2D GetMin() const { return Min; }
	FVector2D GetMax() const { return Max; }

	/** Where the sun shadow of a point H metres above the ground at XY lands. */
	static FVector2D SunShadowPoint(const FVector2D& XY, float H, float ElevationDeg, float LightYawDeg);

private:
	FVector2D ToPixel(const FVector2D& P) const;
	/** Darken the inside of a polygon (metres; any simple polygon). */
	void FillPolygon(const TArray<FVector2D>& Points, float Darkness);
	void FillEllipse(const FVector2D& Center, const FVector2D& AxisU, float SemiU, float SemiV, float Darkness);

	FVector2D Min;
	FVector2D Max;
	int32 Size = 0;
	TArray<uint8> Pixels;
};
