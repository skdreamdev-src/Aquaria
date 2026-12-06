#pragma once

#include "CoreMinimal.h"
#include "Fish/AquariaFishSchoolSim.h"

class UAquariaFeederDefinition;
struct FAquariaAirPumpLayout;
struct FAquariaFilterLayout;
struct FAquariaHeaterLayout;
struct FAquariaLightLayout;
struct FAquariaTankGeometry;

/** What a cylinder of a feeder's placeholder visual is. */
enum class EAquariaFeederPart : uint8
{
	/** The drum holding the food, lying along the tank's width above the water. */
	Drum,
	/** The clamp: an arm from the drum over the back glass and a leg down behind it. */
	Clamp
};

/** One cylinder of a feeder's placeholder visual, between two points (tank-local cm). */
struct AQUARIA_API FAquariaFeederPart
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	double RadiusCm = 1.0;
	EAquariaFeederPart Kind = EAquariaFeederPart::Drum;

	/** Instance transform for the engine cylinder (as FAquariaFilterPart::ToCylinderTransform). */
	FTransform ToCylinderTransform() const;
};

/** Where one automatic feeder goes on one tank. Out of the water: fish and aquascape items ignore it. */
struct AQUARIA_API FAquariaFeederLayout
{
	TArray<FAquariaFeederPart> Parts;
	/** Where its food meets the water: on the surface under the drum's opening, tank-local cm. */
	FVector DropPoint = FVector::ZeroVector;
	/** Centre of the drum, tank-local cm. */
	FVector DrumCenter = FVector::ZeroVector;

	bool IsEmpty() const { return Parts.IsEmpty(); }

	/** Every part as a capsule (Start, End, Radius), for the clearance checks. */
	TArray<FAquariaSwimObstacle> GetCapsules() const;
};

/** Why a feeder does not fit a tank (AquariaFeederLayout::GetFitProblems). */
enum class EAquariaFeederFitProblem : uint8
{
	/** The drum is longer than the room at its place, or reaches past the tank's middle. */
	Rim,
	/** It would be within ClearanceCm of the light bar. */
	Light,
	/** ...of the filter's pipes, cable or box. */
	Filter,
	/** ...of the heater's cable. */
	Heater,
	/** ...of the air pump's airline. */
	AirPump
};

/**
 * Where an automatic feeder goes (M15): its drum lies along the tank's width on the back rim, left
 * of the middle (the filter's pipes and the air pump's airline use the right), half over the
 * water, so its opening drops food just in front of the back glass; an arm from the drum goes over
 * the back glass and a leg clamps down behind it. Compact and secondary, out of the water.
 */
namespace AquariaFeederLayout
{
	/** The drum's centre stands this share of the half width left of the middle. */
	inline constexpr double LeftShare = 0.25;
	/** The drum's axis stands this share of its radius in front of the back glass's inner face (its back half over the glass). */
	inline constexpr double OverGlassShare = 0.5;
	/** The opening is this share of the radius in front of the drum's axis. */
	inline constexpr double OpeningShare = 0.7;
	inline constexpr double ClampRadiusCm = 0.4;
	/** The clamp's leg stands this far behind the back glass's outer face (clear of the tank's rim frame), cm. */
	inline constexpr double LegBehindGlassCm = 0.8;
	/** How far the clamp's leg reaches down behind the back glass, cm. */
	inline constexpr double ClampDropCm = 5.0;
	/** Space kept between the feeder and the other equipment, cm. */
	inline constexpr double ClearanceCm = 1.0;

	/** The layout for a feeder of this model on a tank of this geometry; empty without a model. */
	AQUARIA_API FAquariaFeederLayout Compute(const FAquariaTankGeometry& Geometry, const UAquariaFeederDefinition* Model);

	/**
	 * The checks that fail, in order (empty when it fits): the drum within the tank's width at its
	 * place and no further forward than the tank's middle; ClearanceCm from each of the given
	 * layouts (null for equipment the tank does not have).
	 */
	AQUARIA_API TArray<EAquariaFeederFitProblem> GetFitProblems(const FAquariaTankGeometry& Geometry, const UAquariaFeederDefinition& Model,
		const FAquariaLightLayout* Light, const FAquariaFilterLayout* Filter, const FAquariaHeaterLayout* Heater, const FAquariaAirPumpLayout* AirPump);

	/** As GetFitProblems, appending a message per problem. True if it fits. */
	AQUARIA_API bool CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaFeederDefinition& Model,
		const FAquariaLightLayout* Light, const FAquariaFilterLayout* Filter, const FAquariaHeaterLayout* Heater, const FAquariaAirPumpLayout* AirPump, TArray<FString>& OutErrors);

	/**
	 * True when every cylinder of Others is at least ClearanceCm from the feeder's parts. Both are
	 * drawn with flat ends: beside the drum's end a part is measured to that end, not to a rounded
	 * cap (AquariaAirPumpLayout::CylinderGapCm, each way round; never more than the true gap).
	 */
	AQUARIA_API bool IsClearOf(const FAquariaFeederLayout& Feeder, const TArray<FAquariaSwimObstacle>& Others);
}
