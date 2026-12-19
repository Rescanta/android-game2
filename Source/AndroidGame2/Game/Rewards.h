#pragma once

#include "CoreMinimal.h"

/** Money the player earns, in euros (plain C++, unit tested). */
namespace Rewards
{
	constexpr int32 EurosPerKill = 100;

	inline int32 EurosForKills(int32 Kills) { return FMath::Max(0, Kills) * EurosPerKill; }
}
