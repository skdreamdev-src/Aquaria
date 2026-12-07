#pragma once

#include "CoreMinimal.h"
#include "Tank/AquariaTankGeometry.h"

/**
 * Where the room's tanks stand (M23). The room's own tank (placed in the map) stands in slot 0;
 * the tanks the player buys stand in slots 1..MaxBoughtTanks beside it, along its width (+Y),
 * turned like it, their backs in line with its back and their stands on the same floor. Pure, so
 * tests can check it.
 */
namespace AquariaRoom
{
	/** Most tanks the player can buy for the room, besides its own (a placeholder for the room's size). */
	inline constexpr int32 MaxBoughtTanks = 3;

	/** Floor left between neighbouring tanks at their widest, cm. */
	inline constexpr double TankGapCm = 80.0;

	/**
	 * Distance between neighbouring slots' centres, cm: the widest tank that can stand in one (the
	 * room's own, or WidestFormatOuterWidthCm, the widest format it sells) plus TankGapCm. Every
	 * tank fits its slot whatever stands beside it.
	 */
	AQUARIA_API double GetSlotSpacingCm(const FAquariaTankGeometry& RoomGeometry, double WidestFormatOuterWidthCm);

	/**
	 * Where a tank of Geometry stands in Slot: Slot spacings from the room's own tank (at RoomTank,
	 * of RoomGeometry) along its +Y, turned like it, its back glass in line with the room tank's and
	 * its stand on the same floor. Scale 1. Slot 0 is the room tank's own place.
	 */
	AQUARIA_API FTransform GetSlotTransform(const FTransform& RoomTank, const FAquariaTankGeometry& RoomGeometry, double SpacingCm, int32 Slot, const FAquariaTankGeometry& Geometry);
}
