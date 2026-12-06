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

/**
 * Kind of filter, for display and placement (each type has its own layout and fit checks). The
 * simulation behaviour comes from the model's values: its media, flow, surface agitation and, for
 * an air-driven filter, the water it lifts per litre of air (M14).
 */
UENUM(BlueprintType)
enum class EAquariaFilterType : uint8
{
	/** External canister, usually in the cabinet, with intake and return pipes in the tank. */
	Canister,
	/** Hangs on the back rim of the tank: an intake tube into the water, a waterfall back in. */
	HangOnBack,
	/** Sits inside the tank against the back glass, with its own small pump. */
	Internal,
	/** An air-driven sponge on the substrate (M14): the air pump's air lifts water through it. */
	Sponge
};
