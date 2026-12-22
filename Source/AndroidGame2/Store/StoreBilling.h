#pragma once

#include "CoreMinimal.h"

/** Google Play payments for the store version (Android/BillingHelper.java). Does nothing in every other build. */
namespace StoreBilling
{
	/** News from Google Play since the last look. */
	struct FNews
	{
		/** Google Play said whether the full game is owned (it can turn false again after a refund). */
		bool bOwnershipKnown = false;
		bool bOwned = false;
		/** The price in the player's currency (empty = not known). */
		FString Price;
		/** A line for the player (empty = none). */
		FString Message;
	};

	/** Connects to Google Play and asks for the price and what the player owns. */
	void Start();
	/** Opens Google's payment window. False when payments aren't available here. */
	bool Buy();
	/** True (once) when there is news. Game thread. */
	bool Consume(FNews& OutNews);
}
