#pragma once

#include "CoreMinimal.h"
#include "AquariaDataTypes.generated.h"

/** Whether content values have been checked against husbandry or product sources. */
UENUM(BlueprintType)
enum class EAquariaDataStatus : uint8
{
	/** Approximate values for development. Must be researched before release. */
	Placeholder,
	/** Values checked against the sources listed in the asset's SourceNotes. */
	Researched
};

UENUM(BlueprintType)
enum class EAquariaWaterType : uint8
{
	Freshwater,
	Brackish,
	Marine
};

UENUM(BlueprintType)
enum class EAquariaTemperament : uint8
{
	Peaceful,
	SemiAggressive,
	Aggressive
};

UENUM(BlueprintType)
enum class EAquariaDiet : uint8
{
	Omnivore,
	Carnivore,
	Herbivore
};

UENUM(BlueprintType)
enum class EAquariaCareDifficulty : uint8
{
	Beginner,
	Intermediate,
	Advanced
};

/** Kind of filter, for display and placement. Simulation behaviour comes from the media slots. */
UENUM(BlueprintType)
enum class EAquariaFilterType : uint8
{
	/** External canister, usually in the cabinet, with intake and return pipes in the tank. */
	Canister,
	/** Hangs on the back rim of the tank. */
	HangOnBack,
	/** Sits inside the tank. */
	Internal
};
