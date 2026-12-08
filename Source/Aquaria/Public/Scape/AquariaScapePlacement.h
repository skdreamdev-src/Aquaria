#pragma once

#include "CoreMinimal.h"
#include "AquariaScapeState.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankGeometry.h"

class UAquariaScapeCatalog;
class UAquariaScapeItemDefinition;

/** Why an aquascape item may not stand where it was put. */
enum class EAquariaScapeProblem : uint8
{
	/** Its definition is not in the tank's catalog. */
	UnknownItem,
	/** Its scale is outside the definition's range. */
	ScaleOutOfRange,
	/** The tank holds AquariaScapePlacement::MaxItemsPerTank items already. */
	TooManyItems,
	/** It pokes through the glass. */
	OutsideGlass,
	/** It sticks out of the water. */
	AboveWater,
	/** It is in the way of the filter's intake. */
	BlocksIntake,
	/** It is in the way of the filter's return pipe and nozzle. */
	BlocksReturn,
	/** It is in the way of the heater (M12). */
	BlocksHeater,
	/** It is in the way of the air stone or its airline (M13). */
	BlocksAirStone,
	/** Hardscape on hardscape: rocks, wood and decorations stand on the substrate, side by side. */
	OverlapsHardscape,
	/** A plant where hardscape stands. */
	PlantOnHardscape,
	/** Hardscape where a plant grows. */
	CoversPlant,
	/**
	 * Not a placement rule: the tank could not take the change (it isn't running, or the
	 * simulation refused the item). Only AAquariaTankActor::PlaceScapeItem reports it.
	 */
	NotApplied
};

/** The ground an item covers: a circle (round shapes) or a turned rectangle, tank-local cm. */
struct AQUARIA_API FAquariaScapeFootprint
{
	FVector2D Center = FVector2D::ZeroVector;
	bool bRound = true;
	/** Round footprints. */
	double RadiusCm = 0.0;
	/** Rectangles: half the size along their own axes (X depth, Y width before the turn). */
	FVector2D HalfExtentsCm = FVector2D::ZeroVector;
	double YawDeg = 0.0;

	/** True if the two footprints overlap by more than AquariaTankFit::ToleranceCm. */
	bool Overlaps(const FAquariaScapeFootprint& Other) const;

	/** The smallest axis-aligned box around the footprint. */
	FBox2D GetBounds() const;
};

/** What placement needs to know about one tank. */
struct AQUARIA_API FAquariaScapeContext
{
	FAquariaTankGeometry Geometry;
	FAquariaFilterLayout FilterLayout;
	/** The installed heater's obstacles (AquariaHeaterLayout), kept clear like the filter's pipes. */
	TArray<FAquariaSwimObstacle> HeaterObstacles;
	/** The installed air pump's stone and airline (AquariaAirPumpLayout), kept clear too. */
	TArray<FAquariaSwimObstacle> AirObstacles;
	const UAquariaScapeCatalog* Catalog = nullptr;
	/** The items already placed. */
	TArray<FAquariaScapeItemState> Items;
};

/** The outcome of checking where an item would stand. */
struct AQUARIA_API FAquariaScapeCheck
{
	/** The item as it would stand: resting on the substrate, its yaw within [0, 360). */
	FAquariaScapeItemState Placed;
	TArray<EAquariaScapeProblem> Problems;
	/** One sentence per problem, for the player, in the order of Problems. */
	TArray<FText> Reasons;
	/** The item it overlaps, when a problem is an overlap. */
	FGuid OtherItemId;

	bool IsValid() const { return Problems.IsEmpty(); }
	bool Has(EAquariaScapeProblem Problem) const { return Problems.Contains(Problem); }
};

/**
 * Where aquascape items may stand, and the shapes the rules use. Pure functions of tank-local
 * state, tested without a world; the setup's starting aquascape and the player's construction
 * both use them.
 *
 * Every item rests on the substrate: its pivot (the centre of the bottom of its shape) sits
 * SinkFraction of its height below the substrate's top. Simplified rules (no stacking yet):
 * - it stays inside the glass, GlassClearanceCm from it, and under the water, SurfaceClearanceCm
 *   below the surface;
 * - it keeps FilterClearanceCm from the filter's intake and return, for flow and servicing, and
 *   AquariaHeaterLayout::ClearanceCm from the heater, so the heater's warmth spreads;
 * - hardscape (rocks, driftwood, decorations) doesn't overlap other hardscape or plants, and a plant
 *   doesn't grow where hardscape stands; plants may overlap each other;
 * - a tank holds at most MaxItemsPerTank items.
 * Round shapes cover a circle as wide as their larger side; blocks and branches a turned rectangle.
 */
namespace AquariaScapePlacement
{
	inline constexpr int32 MaxItemsPerTank = 48;
	inline constexpr double GlassClearanceCm = 0.5;
	inline constexpr double SurfaceClearanceCm = 0.5;
	inline constexpr double FilterClearanceCm = 1.0;

	/** The item's size at Scale, cm (X depth, Y width, Z height). */
	AQUARIA_API FVector GetSizeCm(const UAquariaScapeItemDefinition& Definition, double Scale);

	/** Z of the item's pivot when it rests on the substrate. */
	AQUARIA_API double GetRestingZ(const FAquariaTankGeometry& Geometry, const UAquariaScapeItemDefinition& Definition, double Scale);

	AQUARIA_API FAquariaScapeFootprint GetFootprint(const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item);

	/** Most capsules one item's obstacle is made of. */
	inline constexpr int32 MaxCapsulesPerItem = 4;

	/**
	 * Appends the capsules fish swim around (and the filter check measures), centred halfway up
	 * the item's shape. Each lies along the item's longest side. An item about as thick as it is
	 * wide (a stone, a branch, a stem) is one capsule as thick as its second-longest side, so a
	 * round stone is a sphere. A flat item (a slab, a carpet) is a row of up to MaxCapsulesPerItem
	 * thinner capsules across its second-longest side, so fish may swim over it. A row thicker than
	 * a flat item is lowered so its tops meet the item's top (the rest is in the substrate).
	 * Approximate: the corners of a block poke out a little, a cone is covered as if it were a
	 * cylinder, and a thin upright item more than four times as wide as it is thick gets capsules
	 * thicker than itself.
	 */
	AQUARIA_API void AppendObstacles(const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item, TArray<FAquariaSwimObstacle>& OutObstacles);

	/**
	 * The tank-local transform of the engine's 100 cm basic shape that draws the item, with its
	 * height scaled by HeightFactor (a plant's growth, see GetGrowthHeightFactor); its base stays
	 * where it is.
	 */
	AQUARIA_API FTransform GetShapeTransform(const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item, double HeightFactor = 1.0);

	/**
	 * Which of Count art meshes an item shows (M37): the same for its id every time, on every
	 * machine (an FNV-1a hash of the id's four parts), so an item keeps its look through saves and
	 * the construction ghost shows the look the item will have. 0 when Count is 1 or less.
	 */
	AQUARIA_API int32 GetMeshVariant(const FGuid& ItemId, int32 Count);

	/** Steps a plant's drawn height changes by, so growth redraws the aquascape rarely. */
	inline constexpr double GrowthHeightStep = 0.02;

	/**
	 * How tall a plant is drawn for its growth, as a share of the height it was placed at:
	 * sqrt(Fullness) in steps of GrowthHeightStep, from 0.3 (a cutting) to 1.25 (overgrown), and
	 * never so tall that it reaches within SurfaceClearanceCm of the water surface (when it is
	 * placed lower than that). Presentation only: placement, picking and the fish's obstacles use
	 * the placed size.
	 */
	AQUARIA_API double GetGrowthHeightFactor(const FAquariaTankGeometry& Geometry, const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item, double Fullness);

	/** The obstacles of every item whose definition the catalog has. */
	AQUARIA_API TArray<FAquariaSwimObstacle> GetObstacles(const UAquariaScapeCatalog* Catalog, const TArray<FAquariaScapeItemState>& Items);

	/** YawDeg within [0, 360). */
	AQUARIA_API double NormalizeYaw(double YawDeg);

	/**
	 * Checks Candidate against the tank: settles it on the substrate, then applies every rule and
	 * gives a reason for each problem. An existing item with Candidate's id is ignored, so moving
	 * an item checks it against the others only.
	 */
	AQUARIA_API FAquariaScapeCheck Check(const FAquariaScapeContext& Context, const FAquariaScapeItemState& Candidate);
}
