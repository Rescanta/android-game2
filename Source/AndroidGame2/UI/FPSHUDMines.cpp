// Marking places for landmines (special item LANDMINES): what the player reads while walking about before a mission (AFPSHUD::DrawPlanting).
#include "UI/FPSHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Game/LakeGameMode.h"
#include "Player/FPSCharacter.h"
#include "Player/FPSPlayerController.h"

void AFPSHUD::DrawPlanting(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FLinearColor Gold(1.f, 0.88f, 0.35f, 1.f), Dark(0.f, 0.f, 0.f, 0.88f), Green(0.4f, 1.f, 0.4f, 1.f);
	const bool bHidden = GM->GetSpecialChoice().MinesHidden();
	const int32 N = GM->GetMineMarks().Num(), Max = GM->GetMaxMarks();
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
	const bool bTouch = PC && PC->UsesTouchUI();
	// (Dark behind it: the sky and the trees are bright.)
	const FVector2D Panel(620.f * UIScale, (bHidden ? 282.f : 234.f) * UIScale);
	FCanvasTileItem Back(FVector2D(W * 0.5f - 265.f * UIScale, 8.f * UIScale), Panel - FVector2D(60.f * UIScale, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.45f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	OutlinedText(FString::Printf(TEXT("LANDMINES FOR MISSION %d"), GM->GetDayClock().Day + 1), FVector2D(W * 0.5f, 44.f * UIScale), 1.6f, Gold, Dark);
	OutlinedText(FString::Printf(TEXT("%d / %d marked"), N, Max), FVector2D(W * 0.5f, 100.f * UIScale), 1.3f, N >= Max ? Green : FLinearColor::White, Dark);
	const float X = W * 0.5f + 20.f * UIScale;
	OutlinedText(TEXT("FIRE: mark a place, or take a mark back"), FVector2D(X, 158.f * UIScale), 1.f, FLinearColor::White, Dark);
	OutlinedText(bTouch ? TEXT("DONE: start the mission") : TEXT("F (DONE): start the mission"), FVector2D(X, 206.f * UIScale), 1.f, FLinearColor::White, Dark);
	if (bHidden)
	{
		OutlinedText(TEXT("Remember them: they will be invisible!"), FVector2D(X, 254.f * UIScale), 1.f, FLinearColor(1.f, 0.5f, 0.35f, 1.f), Dark);
	}
	if (const FString Message = C->GetMarkMessage(); !Message.IsEmpty())
	{
		OutlinedText(Message, FVector2D(W * 0.5f, H * 0.6f), 1.6f, FLinearColor::White, Dark);
	}
}
