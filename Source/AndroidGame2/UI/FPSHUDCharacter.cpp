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
		Look.TopColor = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumClothColors - 1));
		bLookChanged = true;
		break;
	case EMenuButton::CharTrousersColor:
		Look.TrousersColor = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumClothColors - 1));
		bLookChanged = true;
		break;
	case EMenuButton::CharSkinColor:
		Look.SkinColor = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumSkinColors - 1));
		bLookChanged = true;
		break;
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
	case EMenuButton::CharHelmetColor:
		Look.HelmetColor = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumHelmetColors - 1));
		bLookChanged = true;
		break;
	case EMenuButton::CharWeaponColor:
		Look.WeaponColor = uint8(FMath::Clamp(Index, 0, FCharacterLook::NumWeaponColors - 1));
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

void AFPSHUD::DrawColorSwatch(const FBox2D& Rect, const FColor& SwatchColor, EMenuButton Which, int32 Index, bool bSelected, const TCHAR* Label, bool bOriginalSplit)
{
	const float S = UIScale;
	const FVector2D Size = Rect.GetSize();

	if (bOriginalSplit)
	{
		// Split steel + warm gun wood background (sRGB -> linear so it renders rich, never washed out).
		FCanvasTileItem Top(Rect.Min, FVector2D(Size.X, Size.Y * 0.5f), FCharacterLook::SwatchUI(FColor(74, 80, 92, 255)));
		Top.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Top);
		FCanvasTileItem Bot(Rect.Min + FVector2D(0.f, Size.Y * 0.5f), FVector2D(Size.X, Size.Y * 0.5f), FCharacterLook::SwatchUI(FColor(126, 78, 42, 255)));
		Bot.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Bot);
	}
	else
	{
		FCanvasTileItem Fill(Rect.Min, Size, FCharacterLook::SwatchUI(SwatchColor));
		Fill.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Fill);
		// Subtle glossy top highlight strip so swatches look tactile.
		FCanvasTileItem Gloss(Rect.Min, FVector2D(Size.X, Size.Y * 0.18f), FLinearColor(1.f, 1.f, 1.f, 0.14f));
		Gloss.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Gloss);
	}

	if (bSelected)
	{
		// Bold double frame (dark contrast + glowing gold + inner white) + checkmark in top-right corner!
		FCanvasBoxItem Outer(Rect.Min - FVector2D(3.f, 3.f) * S, Size + FVector2D(6.f, 6.f) * S);
		Outer.SetColor(FLinearColor(1.f, 0.84f, 0.15f, 1.f));
		Outer.LineThickness = 6.f * S;
		Canvas->DrawItem(Outer);

		FCanvasBoxItem Inner(Rect.Min + FVector2D(4.f, 4.f) * S, Size - FVector2D(8.f, 8.f) * S);
		Inner.SetColor(FLinearColor(1.f, 1.f, 1.f, 0.95f));
		Inner.LineThickness = 3.f * S;
		Canvas->DrawItem(Inner);

		// Crisp dark circular badge + bright gold checkmark at top-right corner
		const float BadgeR = 17.f * S;
		const FVector2D Center(Rect.Max.X - BadgeR - 6.f * S, Rect.Min.Y + BadgeR + 6.f * S);
		Circle(Center, BadgeR, FLinearColor(0.05f, 0.06f, 0.08f, 0.92f), 16);
		const FLinearColor CheckCol(1.f, 0.88f, 0.2f, 1.f);
		Line(Center + FVector2D(-8.f, 0.f) * S, Center + FVector2D(-2.f, 7.f) * S, CheckCol, 4.f * S);
		Line(Center + FVector2D(-2.f, 7.f) * S, Center + FVector2D(9.f, -7.f) * S, CheckCol, 4.f * S);
	}
	else
	{
		FCanvasBoxItem Border(Rect.Min, Size);
		Border.SetColor(FLinearColor(1.f, 1.f, 1.f, 0.45f));
		Border.LineThickness = 2.5f * S;
		Canvas->DrawItem(Border);
	}

	if (Label && Label[0] != TEXT('\0'))
	{
		OutlinedText(Label, Rect.GetCenter(), bOriginalSplit ? 0.95f : 0.82f, FLinearColor::White, FLinearColor(0.f, 0.f, 0.f, 0.92f));
	}
	MenuButtons.Add({ Rect, Which, Index });
}

void AFPSHUD::DrawCharacterCreator()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const FCharacterPageLayout Layout = FCharacterPageLayout::Compute(W, H, SafeLeft, SafeRight);
	CharacterStageRect = Layout.StageRect;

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
			AddButton(Layout.OutfitButton(i), FCharacterLook::OutfitName(i), EMenuButton::CharOutfit, i, Look.Outfit == i, true, 1.15f);
		}
		Text(FString::Printf(TEXT("TOP COLOUR:  %s"), FCharacterLook::ClothColor(Look.TopColor).Name), FVector2D(PanelMidX, Layout.LabelY(406.f)), 0.95f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumClothColors; ++i)
		{
			DrawColorSwatch(Layout.TopColorSwatch(i), FCharacterLook::ClothColor(i).Swatch, EMenuButton::CharTopColor, i, Look.TopColor == i);
		}
		Text(FString::Printf(TEXT("TROUSERS COLOUR:  %s"), FCharacterLook::ClothColor(Look.TrousersColor).Name), FVector2D(PanelMidX, Layout.LabelY(662.f)), 0.95f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumClothColors; ++i)
		{
			DrawColorSwatch(Layout.TrousersColorSwatch(i), FCharacterLook::ClothColor(i).Swatch, EMenuButton::CharTrousersColor, i, Look.TrousersColor == i);
		}
		break;

	case ECharacterTab::Skin:
		Text(FString::Printf(TEXT("SKIN COLOUR:  %s"), FCharacterLook::SkinPalette(Look.SkinColor).Name), FVector2D(PanelMidX, Layout.LabelY(172.f)), 1.05f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumSkinColors; ++i)
		{
			const auto& Entry = FCharacterLook::SkinPalette(i);
			DrawColorSwatch(Layout.SkinColorSwatch(i), Entry.Swatch, EMenuButton::CharSkinColor, i, Look.SkinColor == i, Entry.Name);
		}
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
			AddButton(Layout.HelmetButton(i), FCharacterLook::HelmetName(i), EMenuButton::CharHelmet, i, Look.Helmet == i, true, 1.12f);
		}
		Text(FString::Printf(TEXT("HELMET COLOUR:  %s"), FCharacterLook::HelmetPalette(Look.HelmetColor).Name), FVector2D(PanelMidX, Layout.LabelY(418.f)), 0.95f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumHelmetColors; ++i)
		{
			DrawColorSwatch(Layout.HelmetColorSwatch(i), FCharacterLook::HelmetPalette(i).Swatch, EMenuButton::CharHelmetColor, i, Look.HelmetColor == i);
		}
		break;

	case ECharacterTab::Weapon:
		Text(FString::Printf(TEXT("WEAPON COLOUR:  %s"), FCharacterLook::WeaponPalette(Look.WeaponColor).Name), FVector2D(PanelMidX, Layout.LabelY(156.f)), 0.98f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumWeaponColors; ++i)
		{
			const auto& Entry = FCharacterLook::WeaponPalette(i);
			DrawColorSwatch(Layout.WeaponColorSwatch(i), Entry.Swatch, EMenuButton::CharWeaponColor, i, Look.WeaponColor == i,
				i == 0 ? TEXT("ORIGINAL") : nullptr, i == 0);
		}
		Text(TEXT("PREVIEW WEAPON IN HAND"), FVector2D(PanelMidX, Layout.LabelY(464.f)), 0.92f, Gold);
		for (int32 i = 0; i < FCharacterLook::NumPreviewWeapons; ++i)
		{
			const EWeapon Wp = FCharacterLook::PreviewWeapon(i);
			AddButton(Layout.WeaponPreviewButton(i), FWeaponSpec::Get(Wp).Name, EMenuButton::CharPreviewWeapon, i, CharacterPreviewWeaponIdx == i, true, 1.05f);
		}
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
