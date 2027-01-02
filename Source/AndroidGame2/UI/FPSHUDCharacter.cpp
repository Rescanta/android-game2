// Create a Character page for multiplayer (rules & layout: Game/CharacterLook.h, 3D preview: World/CharacterPreviewRoom.h).
#include "UI/FPSHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Game/CharacterLook.h"
#include "World/CharacterPreviewRoom.h"

void AFPSHUD::OpenCharacterCreator()
{
	CharacterTab = ECharacterTab::Outfit;
	CharacterPreviewWeaponIdx = 0;
	bCharacterCloseUp = false;
	bCharacterTrousers = false;
	CharacterPaletteRect = FBox2D(ForceInit);
	SetScreen(EMenuScreen::CharacterCreator);
	if (ACharacterPreviewRoom* Room = ACharacterPreviewRoom::FindOrMake(GetWorld()))
	{
		Room->SetLook(FCharacterLook::Get());
		Room->SetPreviewWeapon(FCharacterLook::PreviewWeapon(CharacterPreviewWeaponIdx));
		Room->SetTurnYaw(162.f);
		Room->SetCloseUp(false, true);
	}
}

bool AFPSHUD::IsCharacterSpinAt(const FVector2D& ScreenPos) const
{
	return bMenuVisible && Screen == EMenuScreen::CharacterCreator && CharacterStageRect.bIsValid
		&& CharacterStageRect.IsInsideOrOn(ScreenPos);
}

void AFPSHUD::DragCharacterSpin(float DeltaX)
{
	if (!bMenuVisible || Screen != EMenuScreen::CharacterCreator)
	{
		return;
	}
	if (ACharacterPreviewRoom* Room = ACharacterPreviewRoom::Find(GetWorld()))
	{
		const float DegPerPx = 0.45f / FMath::Max(UIScale, 0.35f);
		Room->AddTurnYaw(-DeltaX * DegPerPx);
	}
}

bool AFPSHUD::HandleCharacterButton(EMenuButton Button, int32 Index)
{
	FCharacterLook& Look = FCharacterLook::Get();
	ACharacterPreviewRoom* Room = ACharacterPreviewRoom::Find(GetWorld());
	bool bLookChanged = false;

	switch (Button)
	{
	case EMenuButton::CharTab:
	{
		const ECharacterTab NewTab = ECharacterTab(FMath::Clamp(Index, 0, int32(ECharacterTab::Count) - 1));
		CharacterTab = NewTab;
		// Frame head/shoulders up close on Face/Mask/Helmet tabs, full body on Outfit/Skin/Weapon.
		bCharacterCloseUp = (NewTab == ECharacterTab::Face || NewTab == ECharacterTab::Mask || NewTab == ECharacterTab::Helmet);
		if (Room)
		{
			Room->SetCloseUp(bCharacterCloseUp, false);
		}
		return true;
	}
	case EMenuButton::CharZoomToggle:
		bCharacterCloseUp = !bCharacterCloseUp;
		if (Room)
		{
			Room->SetCloseUp(bCharacterCloseUp, false);
		}
		return true;
	case EMenuButton::CharOutfit:
		Look.Outfit = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumOutfits - 1));
		bLookChanged = true;
		break;
	case EMenuButton::CharTopColor:
	case EMenuButton::CharTrousersColor:
		bCharacterTrousers = Button == EMenuButton::CharTrousersColor;
		return true;
	case EMenuButton::CharFace:
		Look.Face = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumFaces - 1));
		bLookChanged = true;
		break;
	case EMenuButton::CharMask:
		Look.Mask = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumMasks - 1));
		bLookChanged = true;
		break;
	case EMenuButton::CharHelmet:
		Look.Helmet = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumHelmets - 1));
		bLookChanged = true;
		break;
	case EMenuButton::CharWeaponColor:
		Look.WeaponColor = 0;
		bLookChanged = true;
		break;
	case EMenuButton::CharPreviewWeapon:
		CharacterPreviewWeaponIdx = FMath::Clamp(Index, 0, FCharacterLook::NumPreviewWeapons - 1);
		if (Room)
		{
			Room->SetPreviewWeapon(FCharacterLook::PreviewWeapon(CharacterPreviewWeaponIdx));
		}
		return true;
	case EMenuButton::CharRandom:
	{
		FRandomStream Rng(int32(FPlatformTime::Cycles() ^ uint32(GFrameCounter * 2654435761u)));
		FCharacterLook Next = FCharacterLook::Random(Rng);
		if (Next == Look)
		{
			Next.Outfit = uint8((Next.Outfit + 1) % FCharacterLook::NumOutfits);
		}
		Look = Next;
		bLookChanged = true;
		break;
	}
	default:
		return false;
	}

	if (bLookChanged)
	{
		Look.Sanitize();
		Look.Save();
		if (Room)
		{
			Room->SetLook(Look);
		}
		return true;
	}
	return false;
}

bool AFPSHUD::PickCharacterColor(const FVector2D& ScreenPos)
{
	const int32 Index = Screen == EMenuScreen::CharacterCreator ? FCharacterPageLayout::PaletteIndexAt(CharacterPaletteRect, ScreenPos) : INDEX_NONE;
	if (Index == INDEX_NONE)
	{
		return false;
	}
	FCharacterLook& Look = FCharacterLook::Get();
	const FCharacterLook Before = Look;
	switch (CharacterTab)
	{
	case ECharacterTab::Outfit: (bCharacterTrousers ? Look.TrousersColor : Look.TopColor) = uint16(Index); break;
	case ECharacterTab::Skin: Look.SkinColor = uint16(Index); break;
	case ECharacterTab::Helmet: Look.HelmetColor = uint16(Index); break;
	case ECharacterTab::Weapon: Look.WeaponColor = uint16(Index + 1); break;
	default: return false;
	}
	if (Look != Before)
	{
		Look.Save();
		if (ACharacterPreviewRoom* Room = ACharacterPreviewRoom::Find(GetWorld()))
		{
			Room->SetLook(Look);
		}
	}
	return true;
}

void AFPSHUD::DrawPalette(const FBox2D& Rect, int32 Selected)
{
	CharacterPaletteRect = Rect;
	auto Whole = [](const FVector2D& P) { return FVector2D(FMath::RoundToDouble(P.X), FMath::RoundToDouble(P.Y)); }; // (no gaps between the colours)
	for (int32 i = 0; i < FCharacterLook::NumColors; ++i)
	{
		const FBox2D Cell = FCharacterPageLayout::PaletteCell(Rect, i);
		const FVector2D Min = Whole(Cell.Min);
		FCanvasTileItem Fill(Min, Whole(Cell.Max) - Min, FCharacterLook::SwatchUI(FCharacterLook::PaletteColor(i)));
		Fill.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Fill);
	}
	if (Selected >= 0 && Selected < FCharacterLook::NumColors)
	{
		// The chosen one: bigger than the others, in a black and a white frame, so it shows on every colour.
		const float S = UIScale;
		const FBox2D Cell = FCharacterPageLayout::PaletteCell(Rect, Selected);
		auto Plate = [&](float Out, const FLinearColor& Color)
		{
			FCanvasTileItem T(Cell.Min - FVector2D(Out * S), Cell.GetSize() + FVector2D(2.f * Out * S), Color);
			T.BlendMode = SE_BLEND_Opaque;
			Canvas->DrawItem(T);
		};
		Plate(12.f, FLinearColor::Black);
		Plate(9.f, FLinearColor::White);
		Plate(4.f, FCharacterLook::SwatchUI(FCharacterLook::PaletteColor(Selected)));
	}
}

void AFPSHUD::DrawCharacterCreator()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const FCharacterPageLayout Layout = FCharacterPageLayout::Compute(W, H, SafeLeft, SafeRight);
	CharacterStageRect = Layout.StageRect;
	CharacterPaletteRect = FBox2D(ForceInit);

	ACharacterPreviewRoom* Room = ACharacterPreviewRoom::Find(GetWorld());
	if (!Room || !Room->IsDrawable())
	{
		// Cover the map with a clean dark slate backdrop until the 3D studio proxies are live.
		FCanvasTileItem Back(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.032f, 0.048f, 0.072f, 1.f));
		Back.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Back);
	}

	const FCharacterLook& Look = FCharacterLook::Get();
	const FLinearColor Gold(1.f, 0.85f, 0.35f, 1.f);

	// Left side header: title & drag hint cleanly above the 3D character (never overlapping the figure!).
	OutlinedText(TEXT("CREATE CHARACTER"), FVector2D(Layout.StageRect.GetCenter().X, 40.f * S), 1.60f, Gold, FLinearColor(0.f, 0.f, 0.f, 0.85f));
	OutlinedText(TEXT("DRAG TO TURN"), FVector2D(Layout.StageRect.GetCenter().X, 82.f * S), 0.78f, FLinearColor(0.84f, 0.90f, 0.96f, 0.86f), FLinearColor(0.f, 0.f, 0.f, 0.8f));

	// Right side: semi-translucent panel backing behind controls.
	const FBox2D ContentPanel(FVector2D(Layout.PanelRect.Min.X - 10.f * S, 132.f * S), FVector2D(Layout.PanelRect.Max.X + 10.f * S, 940.f * S));
	FCanvasTileItem PanelBg(ContentPanel.Min, ContentPanel.GetSize(), FLinearColor(0.04f, 0.055f, 0.08f, 0.84f));
	PanelBg.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(PanelBg);
	FCanvasBoxItem PanelBorder(ContentPanel.Min, ContentPanel.GetSize());
	PanelBorder.SetColor(FLinearColor(1.f, 1.f, 1.f, 0.22f));
	PanelBorder.LineThickness = 2.f * S;
	Canvas->DrawItem(PanelBorder);

	// Top row: 6 category tabs (OUTFIT, SKIN, FACE, MASK, HELMET, WEAPON).
	for (int32 t = 0; t < int32(ECharacterTab::Count); ++t)
	{
		const ECharacterTab Tab = ECharacterTab(t);
		AddButton(Layout.TabRect(t), FCharacterLook::TabName(Tab), EMenuButton::CharTab, t, CharacterTab == Tab, true, 0.98f);
	}

	const float PanelMidX = Layout.PanelRect.GetCenter().X;
	switch (CharacterTab)
	{
	case ECharacterTab::Outfit:
		Text(FString::Printf(TEXT("OUTFIT STYLE:  %s"), FCharacterLook::OutfitName(Look.Outfit)), FVector2D(PanelMidX, Layout.LabelY(154.f)), 0.95f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumOutfits; ++i)
		{
			AddButton(Layout.OutfitButton(i), FCharacterLook::OutfitName(i), EMenuButton::CharOutfit, i, Look.Outfit == i, true, 0.9f);
		}
		// What the palette colours: each button wears its colour.
		for (int32 i = 0; i < 2; ++i)
		{
			const FBox2D R = Layout.ClothButton(i);
			AddButton(R, i == 0 ? TEXT("TOP") : TEXT("TROUSERS"), i == 0 ? EMenuButton::CharTopColor : EMenuButton::CharTrousersColor, 0, bCharacterTrousers == (i == 1), true, 1.15f);
			FCanvasTileItem Chip(R.Min + FVector2D(14.f, 18.f) * S, FVector2D(60.f, 60.f) * S, FCharacterLook::SwatchUI(FCharacterLook::PaletteColor(i == 0 ? Look.TopColor : Look.TrousersColor)));
			Chip.BlendMode = SE_BLEND_Opaque;
			Canvas->DrawItem(Chip);
		}
		DrawPalette(Layout.PaletteRect(CharacterTab), bCharacterTrousers ? Look.TrousersColor : Look.TopColor);
		break;

	case ECharacterTab::Skin:
		Text(TEXT("SKIN COLOUR"), FVector2D(PanelMidX, Layout.LabelY(166.f)), 1.05f, Gold);
		DrawPalette(Layout.PaletteRect(CharacterTab), Look.SkinColor);
		break;

	case ECharacterTab::Face:
		Text(FString::Printf(TEXT("FACE:  %s"), FCharacterLook::FaceName(Look.Face)), FVector2D(PanelMidX, Layout.LabelY(172.f)), 1.05f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumFaces; ++i)
		{
			AddButton(Layout.FaceButton(i), FCharacterLook::FaceName(i), EMenuButton::CharFace, i, Look.Face == i, true, 1.15f);
		}
		if (Look.Mask == 2 || Look.Mask == 3 || Look.Mask == 6 || Look.Mask == 7)
		{
			Text(TEXT("Remove mask (MASK > NONE) to view your face."), FVector2D(PanelMidX, Layout.LabelY(558.f)), 0.88f, Gold);
		}
		break;

	case ECharacterTab::Mask:
		Text(FString::Printf(TEXT("MASK:  %s"), FCharacterLook::MaskName(Look.Mask)), FVector2D(PanelMidX, Layout.LabelY(172.f)), 1.05f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumMasks; ++i)
		{
			AddButton(Layout.MaskButton(i), FCharacterLook::MaskName(i), EMenuButton::CharMask, i, Look.Mask == i, true, 0.98f);
		}
		break;

	case ECharacterTab::Helmet:
		Text(FString::Printf(TEXT("HELMET STYLE:  %s"), FCharacterLook::HelmetName(Look.Helmet)), FVector2D(PanelMidX, Layout.LabelY(154.f)), 0.95f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumHelmets; ++i)
		{
			AddButton(Layout.HelmetButton(i), FCharacterLook::HelmetName(i), EMenuButton::CharHelmet, i, Look.Helmet == i, true, 0.9f);
		}
		Text(TEXT("HELMET COLOUR"), FVector2D(PanelMidX, Layout.LabelY(298.f)), 0.95f, Gold);
		DrawPalette(Layout.PaletteRect(CharacterTab), Look.HelmetColor);
		break;

	case ECharacterTab::Weapon:
		Text(TEXT("WEAPON COLOUR"), FVector2D(PanelMidX, Layout.LabelY(154.f)), 0.95f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumPreviewWeapons; ++i)
		{
			const EWeapon Wp = FCharacterLook::PreviewWeapon(i);
			AddButton(Layout.WeaponPreviewButton(i), FWeaponSpec::Get(Wp).Name, EMenuButton::CharPreviewWeapon, i, CharacterPreviewWeaponIdx == i, true, 1.05f);
		}
		AddButton(Layout.WeaponOriginalButton(), TEXT("ORIGINAL"), EMenuButton::CharWeaponColor, 0, Look.WeaponColor == 0, true, 1.15f);
		DrawPalette(Layout.PaletteRect(CharacterTab), int32(Look.WeaponColor) - 1);
		break;

	default:
		break;
	}

	// Bottom bar inside the right panel: CLOSE UP / FULL BODY + RANDOM + BACK (never covers the 3D figure).
	AddButton(Layout.ZoomButton, bCharacterCloseUp ? TEXT("FULL BODY") : TEXT("CLOSE UP"), EMenuButton::CharZoomToggle, 0, false, true, 1.25f);
	AddButton(Layout.RandomButton, TEXT("RANDOM"), EMenuButton::CharRandom, 0, false, true, 1.35f);
	AddButton(Layout.BackButton, TEXT("BACK"), EMenuButton::Back, 0, true, true, 1.35f);
	NewGameRect = Layout.BackButton;
}
