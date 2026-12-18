#pragma once

#include "CoreMinimal.h"

/** Money the player earns (plain C++, unit tested). */
namespace Rewards
{
	constexpr int32 DollarsPerKill = 100;

	inline int32 DollarsForKills(int32 Kills) { return FMath::Max(0, Kills) * DollarsPerKill; }
}
