#pragma once

#include "CoreMinimal.h"

/**
 * Where things stand in the shop (AShopRoom) and on its screen (AFPSHUD::DrawShop). Plain C++, unit tested.
 * The BUY tab is laid out on the SCREEN first (cells in units of 1/1080 of the screen height, so thumbs fit on every
 * phone); the room then puts each weapon at the spot in front of the camera that is seen in its cell.
 * Room space: the camera at the origin looking along +X, Y right, Z up, cm.
 */
namespace ShopRoomRules
{
	constexpr float ScreenUnits = 1080.f;
	/** Vertical field of view: narrow, so the weapons at the sides aren't stretched. */
	constexpr float VerticalFov = 40.f;
	/** The plane the weapons turn in; the shelves' front boards are nearer, the wall is behind. */
	constexpr float WeaponDepth = 500.f;
	constexpr float FrontDepth = 455.f;
	constexpr float WallDepth = 570.f;

	constexpr int32 Rows = 2;
	/** Top of the first shelf (under the title and the tabs) and the height of one. */
	constexpr float GridTop = 160.f;
	constexpr float RowHeight = 300.f;
	/** Inside a cell, from its top: the weapon's middle, the shelf's top edge = where the text begins. */
	constexpr float WeaponY = 78.f;
	constexpr float ShelfY = 150.f;
	constexpr float PlateY = 222.f;
	constexpr float PlateHeight = 68.f;

	/** The weapons turn as fast as those on the ground (AWeaponPickup) but upright, seen from this far above. */
	constexpr float Tilt = 8.f;

	inline int32 Columns(int32 Count) { return FMath::Max(1, FMath::DivideAndRoundUp(Count, Rows)); }
	/** Width of the whole grid on a screen this wide (units). */
	inline float GridWidth(float ScreenWidth) { return FMath::Min(ScreenWidth - 60.f, 2200.f); }
	inline float CellWidth(float ScreenWidth, int32 Count) { return GridWidth(ScreenWidth) / Columns(Count); }
	/** The cell of item Index (units, the screen's top left corner = 0, 0); a shorter last row is centred. */
	inline FBox2D Cell(int32 Index, int32 Count, float ScreenWidth)
	{
		const int32 Cols = Columns(Count), Row = Index / Cols;
		const int32 InRow = FMath::Min(Cols, Count - Row * Cols);
		const float W = CellWidth(ScreenWidth, Count);
		const FVector2D Min(ScreenWidth * 0.5f + (Index % Cols - InRow * 0.5f) * W, GridTop + Row * RowHeight);
		return FBox2D(Min, Min + FVector2D(W, RowHeight));
	}
	/** Cm per screen unit at this depth. */
	inline float CmPerUnit(float Depth) { return 2.f * Depth * FMath::Tan(FMath::DegreesToRadians(VerticalFov * 0.5f)) / ScreenUnits; }
	/** The point at this depth that is seen at this place of the screen. */
	inline FVector At(const FVector2D& Screen, float ScreenWidth, float Depth)
	{
		const float K = CmPerUnit(Depth);
		return FVector(Depth, (Screen.X - ScreenWidth * 0.5f) * K, (ScreenUnits * 0.5f - Screen.Y) * K);
	}
	/** Horizontal field of view for a screen this wide. */
	inline float HorizontalFov(float ScreenWidth)
	{
		return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(VerticalFov * 0.5f)) * ScreenWidth / ScreenUnits));
	}
	/** How long (cm) a weapon may be to turn inside its cell. */
	inline float MaxWeaponLength(float ScreenWidth, int32 Count)
	{
		return FMath::Min(CellWidth(ScreenWidth, Count) * 0.92f * CmPerUnit(WeaponDepth), 88.f);
	}
	/** How much of the picture's height (cm) an upright weapon takes while it turns, seen from Tilt above. */
	inline float SeenHeight(float Length, float Height)
	{
		const float A = FMath::DegreesToRadians(Tilt);
		return Height * FMath::Cos(A) + Length * FMath::Sin(A);
	}
	/** The room for it over the shelf (cm). */
	inline float MaxSeenHeight() { return (ShelfY - 22.f) * CmPerUnit(WeaponDepth); }
	/** Shown length of a weapon this long: long ones fill the cell, small ones stay smaller but are never tiny. */
	inline float ShownLength(float Length, float Longest, float MaxLength)
	{
		return MaxLength * FMath::Lerp(0.6f, 1.f, FMath::Clamp(Length / FMath::Max(Longest, 1.f), 0.f, 1.f));
	}
	/** Scale of a weapon this long and tall (cm, as modelled): fits its cell both ways. */
	inline float ShownScale(float Length, float Height, float Longest, float MaxLength)
	{
		return FMath::Min(ShownLength(Length, Longest, MaxLength) / FMath::Max(Length, 1.f), MaxSeenHeight() / FMath::Max(SeenHeight(Length, Height), 1.f));
	}
	/** The grey (linear, never glowing) a colour turns into on a weapon that is too expensive. */
	inline FLinearColor Grey(const FLinearColor& C)
	{
		const float L = 0.015f + 0.5f * FMath::Clamp(C.GetLuminance(), 0.f, 1.f);
		return FLinearColor(L, L, L, 1.f);
	}
}
