#include "UI/LakePlan.h"

#include "Async/ParallelFor.h"
#include "World/LakeTerrain.h"

FBox2D LakePlan::Extent(const FLakeTerrain& Terrain)
{
	FBox2D Box(ForceInit);
	constexpr int32 Steps = 180;
	for (int32 i = 0; i < Steps; ++i)
	{
		const float Theta = UE_TWO_PI * i / Steps;
		Box += Terrain.PointAt(Theta, Terrain.BoundaryDistance(Theta));
	}
	return Box.ExpandBy(6.f);
}

TArray<FColor> LakePlan::Paint(const FLakeTerrain& Terrain, FIntPoint& OutSize)
{
	const FBox2D Box = Extent(Terrain);
	const FVector2D Metres = Box.GetSize();
	OutSize = FIntPoint(FMath::CeilToInt(Metres.Y * PixelsPerMetre), FMath::CeilToInt(Metres.X * PixelsPerMetre));
	TArray<FColor> Out;
	Out.SetNumUninitialized(OutSize.X * OutSize.Y);
	const FIntPoint Size = OutSize;
	ParallelFor(Size.Y, [&](int32 Row)
	{
		// (As shown on screen, 0..255.)
		const FVector3f Deep(35, 82, 128), Shallow(88, 150, 175), Sand(168, 156, 122), Grass(84, 122, 52), Path(150, 128, 96), Fog(128, 134, 140);
		for (int32 Col = 0; Col < Size.X; ++Col)
		{
			const float X = Box.Max.X - (Row + 0.5f) * Metres.X / Size.Y, Y = Box.Min.Y + (Col + 0.5f) * Metres.Y / Size.X;
			float Theta = 0.f;
			const float S = Terrain.ShoreDistance(X, Y, &Theta);
			FVector3f C;
			if (S < 0.f)
			{
				C = FMath::Lerp(Shallow, Deep, FMath::Clamp(-S / FLakeTerrain::ShoreBandMetres, 0.f, 1.f));
			}
			else
			{
				// Grass, a little uneven; sand along the water, the footpaths over it.
				const float Uneven = FMath::PerlinNoise2D(FVector2D(X, Y) * 0.13f) * 9.f + FMath::PerlinNoise2D(FVector2D(X, Y) * 0.9f) * 6.f;
				C = FMath::Lerp(Sand, Grass + FVector3f(Uneven), FMath::Clamp(S - 0.8f, 0.f, 1.f));
				C = FMath::Lerp(C, Path, FMath::Clamp(Terrain.PathEdgeMetres(X, Y) * 2.f + 0.5f, 0.f, 1.f));
				C = FMath::Lerp(C, Fog, FMath::Clamp((S - Terrain.BoundaryDistance(Theta)) / 2.f + 1.f, 0.f, 1.f));
			}
			auto Byte = [](float V) { return uint8(FMath::Clamp(FMath::RoundToInt(V), 0, 255)); };
			Out[Row * Size.X + Col] = FColor(Byte(C.X), Byte(C.Y), Byte(C.Z), 255);
		}
	});
	return Out;
}
