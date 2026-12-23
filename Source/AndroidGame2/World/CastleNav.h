#pragma once

#include "CoreMinimal.h"

/**
 * Finding the way between the castle's storeys (CASTLE DEFENCE; plain C++, metres, castle frame, unit tested).
 * The castle is cut into zones (rooms, wings, roofs: inside one of them you go straight) joined by links (stairs, doors,
 * arcade bays: a line of points to pass through). Walkers (the allies, a giant) use stairs and doors; flyers cross the
 * open sky, dive into the closed yard and come in through its arcades. Heights are floor heights for walkers; a flyer
 * is told the height to fly at.
 */
namespace CastleNav
{
	enum class EZone : uint8
	{
		Court,                               // the top storey: courtyard, terrace, cloisters (and what stands on it)
		Hall,                                // the Great Hall
		RampW, RampE, RampSW, RampSE,        // ramparts: West, East, and the south wings beside the keep
		RoofN, RoofW, RoofE, RoofS,          // the ward's roof terrace, round the yard
		Mid, MidN, MidGW, MidGE, MidW, MidE, MidS, // mid storey: hall, north wing, galleries, wings
		Low, LowN, LowW, LowE, LowS, Yard,   // yard storey: cellar, wings, the closed yard
		Count,
		SkyN, SkyS,                          // flyers only: the air over the courtyard / over the ward (and its roofs)
		None
	};
	enum class EStorey : uint8 { Top, Mid, Low };

	/** The zone a point (metres; Z = feet) is in. */
	ANDROIDGAME2_API EZone ZoneAt(const FVector& FeetM);
	/** The same for a flyer or its target: everything under the open sky of the top storey is SkyN / SkyS. */
	ANDROIDGAME2_API EZone FlyZoneAt(const FVector& FeetM);
	ANDROIDGAME2_API EStorey StoreyOf(EZone Zone);
	ANDROIDGAME2_API float FloorOf(EZone Zone);
	/** On the ward's roof terrace: outside the Great Hall's back gate. */
	inline bool IsRoof(EZone Z) { return Z >= EZone::RoofN && Z <= EZone::RoofS; }
	/** One of the rooms of the lower storeys (no open sky over it; the yard has). */
	inline bool IsIndoorsBelow(EZone Z) { return Z >= EZone::Mid && Z < EZone::Yard; }
	/** Nearest spot to XY where a walker can stand in that zone. */
	ANDROIDGAME2_API FVector2D ClampToZone(EZone Zone, const FVector2D& XY);

	/** Where a walker at From (feet) goes next on its way to To (feet): To itself when nothing is in between.
	 *  bGateOpen: the Great Hall's back gate is broken. OutLengthM: length of the whole way. */
	ANDROIDGAME2_API FVector NextWalkPoint(const FVector& From, const FVector& To, bool bGateOpen, float* OutLengthM = nullptr);
	/** Where a flyer at From goes next; false = straight at its target as always (both under the same open sky, or in the
	 *  same room). */
	ANDROIDGAME2_API bool NextFlyPoint(const FVector& From, const FVector& To, FVector& OutPoint);
}
