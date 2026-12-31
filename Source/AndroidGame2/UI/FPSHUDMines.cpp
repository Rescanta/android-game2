#include "UI/FPSHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Game/LakeGameMode.h"
#include "Player/SpecialItems.h"
#include "TextureResource.h"
#include "UI/LakePlan.h"
#include "World/ChickenHut.h"
#include "World/LakeCastleRules.h"
#include "World/LakeWorld.h"

// The special item LANDMINES: the map on which the player chooses, before each mission, where the mines lie.

namespace MineMap
{
	/** How much bigger the part round the first tap is shown. */
	constexpr float Zoom = 4.f;
	/** A tap this close to a mine (pixels at 1080p) takes it away. */
	constexpr float FingerPixels = 38.f;
}

void AFPSHUD::OpenMines()
{
	bMineZoom = false;
	SetScreen(EMenuScreen::Mines);
}

bool AFPSHUD::TapMineMap(const FVector2D& ScreenPos)
{
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (!GM || !MineMapRect.bIsValid || MinePixels <= 0.f)
	{
		return false;
	}
	const FVector2D D = (ScreenPos - MineMapRect.GetCenter()) / MinePixels;
	const FVector2D Metres = MineView + FVector2D(-D.Y, D.X);
	if (!bMineZoom)
	{
		bMineZoom = true;
		MineCentre = Metres;
		return false;
	}
	switch (GM->TapMine(Metres, MineMap::FingerPixels * UIScale / MinePixels))
	{
	case MineRules::ETap::Placed:
		bMineZoom = false; // on to the next one
		SetNotice(FString::Printf(TEXT("Landmine %d of %d"), GM->GetMineSpots().Num(), MineRules::PerMission), true);
		return true;
	case MineRules::ETap::Removed:
		SetNotice(TEXT("Taken away"), true);
		return true;
	case MineRules::ETap::AllPlaced:
		SetNotice(FString::Printf(TEXT("All %d are placed: tap one to take it away"), MineRules::PerMission), false);
		return false;
	default:
		SetNotice(TEXT("Not there: only on dry ground, not where you start"), false);
		return false;
	}
}

void AFPSHUD::DrawMines()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY, S = UIScale;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!GM || !Lake)
	{
		return;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	const FLinearColor Back(0.012f, 0.016f, 0.014f, 1.f), Gold(1.f, 0.85f, 0.35f), Soft(0.88f, 0.88f, 0.88f, 0.95f);
	auto Fill = [&](const FVector2D& Min, const FVector2D& Max, const FLinearColor& Color)
	{
		FCanvasTileItem Tile(Min, Max - Min, Color);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	};
	Fill(FVector2D::ZeroVector, FVector2D(W, H), Back);

	// ---- the map: all of it, or the part round the first tap, bigger
	const FBox2D Extent = LakePlan::Extent(T);
	const FVector2D Metres = Extent.GetSize();
	const float Margin = 24.f * S;
	const float MapH = H - 2.f * Margin;
	const float MapW = FMath::Min(MapH * Metres.Y / Metres.X, W * 0.62f);
	const FVector2D MapMin(SafeLeft + Margin, Margin);
	MineMapRect = FBox2D(MapMin, MapMin + FVector2D(MapW, MapH));
	MinePixels = FMath::Min(MapH / Metres.X, MapW / Metres.Y) * (bMineZoom ? MineMap::Zoom : 1.f);
	MineView = Extent.GetCenter();
	if (bMineZoom)
	{
		// (Never past the edge of the map.)
		const FVector2D Half = FVector2D(MapH, MapW) * 0.5f / MinePixels;
		MineView.X = FMath::Clamp(MineCentre.X, Extent.Min.X + Half.X, Extent.Max.X - Half.X);
		MineView.Y = FMath::Clamp(MineCentre.Y, Extent.Min.Y + Half.Y, Extent.Max.Y - Half.Y);
	}
	auto At = [&](const FVector2D& M) { return MinePointOnScreen(M); };
	if (!LakePlanTex)
	{
		const double Start = FPlatformTime::Seconds();
		FIntPoint Size;
		const TArray<FColor> Pixels = LakePlan::Paint(T, Size);
		LakePlanTex = UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8, TEXT("T_LakePlan"));
		if (LakePlanTex)
		{
			LakePlanTex->SRGB = true;
			LakePlanTex->Filter = TF_Bilinear;
			LakePlanTex->AddressX = LakePlanTex->AddressY = TA_Clamp;
			LakePlanTex->NeverStream = true;
			FTexture2DMipMap& Mip = LakePlanTex->GetPlatformData()->Mips[0];
			FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Pixels.GetData(), Pixels.Num() * sizeof(FColor));
			Mip.BulkData.Unlock();
			LakePlanTex->UpdateResource();
		}
		UE_LOG(LogTemp, Log, TEXT("Map for the landmines: %d x %d, %.0f ms"), Size.X, Size.Y, (FPlatformTime::Seconds() - Start) * 1000.0);
	}
	if (LakePlanTex && LakePlanTex->GetResource())
	{
		const FVector2D A = At(FVector2D(Extent.Max.X, Extent.Min.Y)), B = At(FVector2D(Extent.Min.X, Extent.Max.Y));
		FCanvasTileItem Ground(A, LakePlanTex->GetResource(), B - A, FLinearColor::White);
		Ground.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Ground);
	}
	const FBox2D Near = MineMapRect.ExpandBy(40.f * S);

	// Trees and stones, all in one go.
	TArray<FCanvasUVTri> Tris;
	auto Disc = [&](const FVector2D& M, float Radius, const FLinearColor& Color)
	{
		const FVector2D C = At(M);
		if (!Near.IsInside(C))
		{
			return;
		}
		constexpr int32 Sides = 9;
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A0 = UE_TWO_PI * i / Sides, A1 = UE_TWO_PI * (i + 1) / Sides;
			FCanvasUVTri Tri;
			Tri.V0_Pos = C;
			Tri.V1_Pos = C + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * Radius * MinePixels;
			Tri.V2_Pos = C + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * Radius * MinePixels;
			Tri.V0_Color = Tri.V1_Color = Tri.V2_Color = Color;
			Tris.Add(Tri);
		}
	};
	for (const FVector2D& Stone : T.BigStones())
	{
		Disc(Stone, 1.f, FLinearColor(0.35f, 0.35f, 0.33f, 1.f));
	}
	for (const ALakeWorld::FFellableTree& Tree : Lake->GetFellableTrees())
	{
		const FVector M = Lake->ToMetres(Tree.TrunkT.GetLocation());
		Disc(FVector2D(M), 1.7f, FLinearColor(0.03f, 0.1f, 0.02f, 0.75f));
		Disc(FVector2D(M), 0.5f, FLinearColor(0.12f, 0.06f, 0.02f, 1.f));
	}
	if (Tris.Num() > 0)
	{
		FCanvasTriangleItem Item(Tris, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}

	// Buildings.
	auto Box = [&](const FLakeTerrain::FFrame& F, float U0, float V0, float U1, float V1, const FLinearColor& Color)
	{
		const FVector2D A = At(F.ToWorld(U0, V0)), B = At(F.ToWorld(U1, V0)), C = At(F.ToWorld(U1, V1)), D = At(F.ToWorld(U0, V1));
		Triangle(A, B, C, Color);
		Triangle(A, C, D, Color);
	};
	auto Label = [&](const TCHAR* Name, const FVector2D& M)
	{
		if (MineMapRect.IsInside(At(M)))
		{
			OutlinedText(Name, At(M), 0.75f, FLinearColor::White, FLinearColor(0.f, 0.f, 0.f, 0.9f));
		}
	};
	{
		const FVector2D Shore = T.ShorePoint(T.YardAngle + FLakeTerrain::PierAngleOffset);
		FLakeTerrain::FFrame Pier;
		Pier.Origin = Shore;
		Pier.AxisY = -T.InlandNormal(Shore.X, Shore.Y);
		Pier.AxisX = FVector2D(Pier.AxisY.Y, -Pier.AxisY.X);
		Box(Pier, -FLakeTerrain::PierHalfWidthMetres, -FLakeTerrain::PierInlandMetres, FLakeTerrain::PierHalfWidthMetres, FLakeTerrain::PierLengthMetres - FLakeTerrain::PierInlandMetres, FLinearColor(0.3f, 0.17f, 0.07f, 1.f));
	}
	const FLakeTerrain::FFrame Yard = T.YardFrame(), Castle = T.LakeCastleFrame();
	const FVector2D House = FLakeTerrain::HouseLocal();
	{
		// (Rooms one can go into: a wall round a lighter floor.)
		const float HW = FLakeTerrain::HouseWidth * 0.5f;
		Box(Yard, House.X - HW, House.Y, House.X + HW, House.Y + FLakeTerrain::HouseDepth, FLinearColor(0.32f, 0.06f, 0.03f, 1.f));
		Box(Yard, House.X - HW + 0.6f, House.Y + 0.6f, House.X + HW - 0.6f, House.Y + FLakeTerrain::HouseDepth - 0.6f, FLinearColor(0.45f, 0.2f, 0.12f, 1.f));
		using namespace LakeCastleRules;
		const FLinearColor Wall(0.13f, 0.14f, 0.12f, 1.f);
		Box(Castle, -HalfW, -HalfD, HalfW, HalfD, Wall);
		Box(Castle, -GateHalfW, HalfD, GateHalfW, GateFrontY, Wall);
		Box(Castle, -InnerHalfW, -InnerHalfD, InnerHalfW, InnerHalfD, FLinearColor(0.27f, 0.27f, 0.24f, 1.f));
		Box(Castle, -GateOpenHalfW, InnerHalfD, GateOpenHalfW, GateFrontY, FLinearColor(0.27f, 0.27f, 0.24f, 1.f));
		for (const float U : { -TowerOffsetX, TowerOffsetX })
		{
			for (const float V : { -TowerOffsetY, TowerOffsetY })
			{
				Circle(At(Castle.ToWorld(U, V)), TowerRadius * MinePixels, Wall, 16);
			}
		}
	}
	if (const AChickenHut* Hut = Lake->GetChickenHut(); Hut && Hut->IsPresent())
	{
		const FVector2D M(Lake->ToMetres(Hut->GetActorLocation()));
		Circle(At(M), 4.f * MinePixels, FLinearColor(0.25f, 0.13f, 0.04f, 1.f), 4);
		Label(TEXT("HUT ON LEGS (walks)"), M + FVector2D(9.f / (bMineZoom ? 1.5f : 0.7f), 0.f));
	}
	Label(TEXT("HOUSE"), Yard.ToWorld(House.X, House.Y + FLakeTerrain::HouseDepth * 0.5f));
	Label(TEXT("CASTLE"), Castle.Origin);
	{
		const float Yaw = FMath::DegreesToRadians(T.PlayerSpawnYawDegrees());
		const FVector2D Me = At(T.PlayerSpawnXY());
		if (MineMapRect.IsInside(Me))
		{
			DrawPlayerOnMap(Me, FVector2D(FMath::Sin(Yaw), -FMath::Cos(Yaw)), 10.f);
			Label(TEXT("YOU START HERE"), T.PlayerSpawnXY() - FVector2D(34.f * S / MinePixels, 0.f));
		}
	}

	// ---- the mines: how far each kills
	const TArray<FVector2D>& Spots = GM->GetMineSpots();
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		const FVector2D P = At(Spots[i]);
		const float R = MineRules::KillCm / 100.f * MinePixels;
		if (!MineMapRect.ExpandBy(R).IsInside(P))
		{
			continue;
		}
		Circle(P, R, FLinearColor(1.f, 0.05f, 0.02f, 0.38f), 40);
		Ring(P, R, FLinearColor(1.f, 0.15f, 0.08f, 0.95f), 3.f * S, 40);
		if (MineMapRect.IsInside(P))
		{
			Circle(P, 19.f * S, FLinearColor(0.f, 0.f, 0.f, 0.95f), 20);
			Circle(P, 16.f * S, FLinearColor(1.f, 0.85f, 0.05f, 1.f), 20);
			Text(FString::FromInt(i + 1), P, 0.8f, FLinearColor(0.f, 0.f, 0.f, 1.f));
		}
	}

	// What stuck out over the map's frame.
	Fill(FVector2D::ZeroVector, FVector2D(W, MineMapRect.Min.Y), Back);
	Fill(FVector2D(0.f, MineMapRect.Max.Y), FVector2D(W, H), Back);
	Fill(FVector2D(0.f, MineMapRect.Min.Y), FVector2D(MineMapRect.Min.X, MineMapRect.Max.Y), Back);
	Fill(FVector2D(MineMapRect.Max.X, MineMapRect.Min.Y), FVector2D(W, MineMapRect.Max.Y), Back);
	FCanvasBoxItem Frame(MineMapRect.Min, MineMapRect.GetSize());
	Frame.SetColor(FLinearColor(1.f, 1.f, 1.f, 0.8f));
	Frame.LineThickness = 3.f;
	Canvas->DrawItem(Frame);
	MenuButtons.Add({ MineMapRect, EMenuButton::MineMap, 0 });

	// ---- beside it: what to do, the buttons
	const float X0 = MineMapRect.Max.X + 36.f * S, X1 = W - SafeRight - 30.f * S, CX = (X0 + X1) * 0.5f, Wide = X1 - X0;
	const int32 Day = GM->GetDayClock().Day;
	Text(TEXT("LANDMINES"), FVector2D(CX, H * 0.075f), 2.1f, Gold);
	Text(FString::Printf(TEXT("for mission %d"), Day), FVector2D(CX, H * 0.14f), 1.1f, Soft);
	Text(FString::Printf(TEXT("%d / %d"), Spots.Num(), MineRules::PerMission), FVector2D(CX, H * 0.225f), 2.6f, Spots.Num() == MineRules::PerMission ? FLinearColor(0.4f, 1.f, 0.35f) : FLinearColor::White);
	const bool bAll = Spots.Num() == MineRules::PerMission;
	float Y = WrappedText(bMineZoom ? (bAll ? TEXT("All placed. Tap a mine to take it away.") : TEXT("Now tap the exact place. Tap a mine to take it away."))
		: bAll ? TEXT("All placed. To move one, tap near it.") : TEXT("Tap where you want a landmine: the map zooms in there."),
		FVector2D(CX, H * 0.3f), 1.15f, FLinearColor::White, Wide);
	WrappedText(FString::Printf(TEXT("A mine blows up when anyone steps on it or shoots it. Everyone in the red circle (%.0f m) dies, you and your allies too. A red light blinks over it; the small map shows it yellow."), MineRules::KillCm / 100.f),
		FVector2D(CX, Y + 34.f * S), 0.95f, Soft, Wide);
	const float BigH = 140.f * S, SmallH = 105.f * S, Gap = 18.f * S, Bottom = H - Margin;
	auto Row = [&](float Top, float High, float From, float To) { return FBox2D(FVector2D(X0 + Wide * From, Top), FVector2D(X0 + Wide * To, Top + High)); };
	if (bMineZoom)
	{
		NewGameRect = Row(Bottom - BigH, BigH, 0.f, 1.f);
		AddButton(NewGameRect, TEXT("WHOLE MAP"), EMenuButton::MineWhole, 0, false, true, 1.6f);
	}
	else
	{
		const float HalfGap = Gap * 0.5f / Wide;
		AddButton(Row(Bottom - BigH - Gap - SmallH, SmallH, 0.f, 0.5f - HalfGap), TEXT("BACK"), EMenuButton::Back, 0, false, true, 1.2f);
		AddButton(Row(Bottom - BigH - Gap - SmallH, SmallH, 0.5f + HalfGap, 1.f), TEXT("CLEAR ALL"), EMenuButton::MineClear, 0, false, Spots.Num() > 0, 1.2f);
		NewGameRect = Row(Bottom - BigH, BigH, 0.f, 1.f);
		AddButton(NewGameRect, Spots.Num() == MineRules::PerMission ? FString(TEXT("START")) : Spots.Num() == 0 ? FString(TEXT("START WITHOUT MINES")) : FString::Printf(TEXT("START WITH %d"), Spots.Num()),
			EMenuButton::MineStart, 0, Spots.Num() == MineRules::PerMission, true, Spots.Num() == 0 ? 1.2f : 1.6f);
	}
	DrawNotice(H * 0.62f, CX);
}
