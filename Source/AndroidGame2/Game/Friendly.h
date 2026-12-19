#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

/** Creatures that are not enemies (none yet): an actor with this tag turns the crosshair green ("friendly fire"). */
namespace Friendly
{
	inline const FName Tag(TEXT("Friendly"));

	inline bool IsFriendly(const AActor* Actor)
	{
		return Actor && Actor->ActorHasTag(Tag);
	}
}
