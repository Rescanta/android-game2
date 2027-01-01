// The screen that asks for a rating after some missions (rules in Store/RateApp.h).
#include "UI/FPSHUD.h"

#include "Engine/Canvas.h"
#include "Store/RateApp.h"

void AFPSHUD::DrawRateApp()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	Text(TEXT("RATE GUNS & MONSTERS"), FVector2D(W * 0.5f, H * 0.14f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(TEXT("Your stars on Google Play help other players find the game."), FVector2D(W * 0.5f, H * 0.235f), 1.2f, FLinearColor::White);
	const FVector2D Size(760.f * UIScale, 110.f * UIScale);
	float Y = H * 0.32f;
	auto Row = [&](const TCHAR* Label, EMenuButton Which, int32 Index, bool bPrimary)
	{
		const FVector2D P(W * 0.5f - Size.X * 0.5f, Y);
		AddButton(FBox2D(P, P + Size), Label, Which, Index, bPrimary);
		Y += Size.Y + 18.f * UIScale;
	};
	NewGameRect = FBox2D(FVector2D(W * 0.5f - Size.X * 0.5f, Y), FVector2D(W * 0.5f + Size.X * 0.5f, Y + Size.Y));
	Row(TEXT("RATE ON GOOGLE PLAY"), EMenuButton::Rate, 1, true);
	Row(TEXT("REMIND ME LATER"), EMenuButton::RateAnswer, int32(RateApp::EAnswer::Later), false);
	Row(TEXT("I ALREADY RATED IT"), EMenuButton::RateAnswer, int32(RateApp::EAnswer::Done), false);
	Row(TEXT("DON'T REMIND ME AGAIN"), EMenuButton::RateAnswer, int32(RateApp::EAnswer::Never), false);
	DrawNotice(H * 0.93f);
}
