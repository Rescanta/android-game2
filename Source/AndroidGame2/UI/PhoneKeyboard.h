#pragma once

#include "CoreMinimal.h"

class AFPSPlayerController;

/** The phone's own keyboard, as another way to type codes and save names than the keys the HUD draws: the engine's text
 *  box over the game (paste works in it too). Its OK submits the text like the HUD's own OK button. */
namespace PhoneKeyboard
{
	/** There is one here (Android; its button is also shown in the offscreen shots, where it does nothing). */
	bool IsShown();
	void Open(AFPSPlayerController* Player, const FString& Title, const FString& Text);
}
