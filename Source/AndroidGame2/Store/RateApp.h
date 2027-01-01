#pragma once

#include "CoreMinimal.h"

/**
 * Asking for a rating on Google Play (user's wish, and the closed test's testers asked for a rate button). The button opens the game's
 * page in the Google Play app, where the stars are. Google's in-app review window is no good for a button: it has a quota, may show
 * nothing, and Google's rules forbid calling it from one.
 */
namespace RateApp
{
	/** What the player said the last time; kept in the save by number. Later = ask again at the next such mission / day. */
	enum class EAnswer : uint8 { Later, Never, Done, Count };

	/** After beating Lake missions 8 and 12 and Castle Defence days 6 and 9 (user's list), each time, until Never or Done. */
	inline bool ShouldAsk(bool bCastle, int32 Day, EAnswer Last)
	{
		return Last == EAnswer::Later && (bCastle ? Day == 6 || Day == 9 : Day == 8 || Day == 12);
	}

	ANDROIDGAME2_API EAnswer GetAnswer();
	ANDROIDGAME2_API void SetAnswer(EAnswer Answer);
	/** Opens the game's page in Google Play. False where there is none (not on Android). */
	ANDROIDGAME2_API bool OpenStorePage();
}
