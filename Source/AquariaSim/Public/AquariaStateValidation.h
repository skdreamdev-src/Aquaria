#pragma once

#include "CoreMinimal.h"

struct FAquariaScapeItemState;
struct FAquariaTankState;

/**
 * Checks a whole tank state against the invariants the simulation keeps, before state from
 * outside the simulation (a save file) is used. The steps clamp small numerical drift as they
 * run; this check is strict instead, so a damaged or hand-edited save is refused rather than
 * silently repaired.
 */
namespace AquariaStateValidation
{
	/** Highest water temperature accepted, degC. */
	inline constexpr double MaxTemperatureC = 50.0;

	/** Farthest an aquascape item may be from the tank's origin on any axis, cm (a bound for damaged files, not a placement rule). */
	inline constexpr double MaxScapeCoordinateCm = 1000.0;

	/** Largest scale an aquascape item's state may have (a bound for damaged files; definitions set the real range). */
	inline constexpr double MaxScapeScale = 100.0;

	/**
	 * Returns true when Tank is usable: its id and every child id are valid and unique (fish,
	 * filters, media slots across all its filters, and aquascape items), every filter is assigned
	 * to this tank, every number is finite and within its range (amounts and rates not negative,
	 * fractions within 0..1, volume positive, temperature 0..50 degC, pH 0..14), every content id
	 * is set, every aquascape item passes ValidateScapeItem, and a tank marked to take its
	 * aquascape from its setup holds no items. Otherwise appends one message per problem, each naming where it is.
	 */
	AQUARIASIM_API bool ValidateTank(const FAquariaTankState& Tank, TArray<FString>& OutErrors);

	/**
	 * Returns true when Item is a usable aquascape item state on its own: a valid id, a definition
	 * id, a position within MaxScapeCoordinateCm, a finite yaw, and a scale above 0 and at most
	 * MaxScapeScale. Where it may stand is a placement rule (AquariaScapePlacement), not checked here.
	 * Otherwise appends one message per problem, each starting with Where.
	 */
	AQUARIASIM_API bool ValidateScapeItem(const FAquariaScapeItemState& Item, const FString& Where, TArray<FString>& OutErrors);
}
