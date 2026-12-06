#pragma once

#include "CoreMinimal.h"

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

	/**
	 * Returns true when Tank is usable: its id and every child id are valid and unique (fish,
	 * filters, and media slots across all its filters), every filter is assigned to this tank,
	 * every number is finite and within its range (amounts and rates not negative, fractions
	 * within 0..1, volume positive, temperature 0..50 degC, pH 0..14), and every content id is
	 * set. Otherwise appends one message per problem, each naming where it is.
	 */
	AQUARIASIM_API bool ValidateTank(const FAquariaTankState& Tank, TArray<FString>& OutErrors);
}
