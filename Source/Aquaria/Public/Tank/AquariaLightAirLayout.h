#pragma once

#include "CoreMinimal.h"
#include "Fish/AquariaFishSchoolSim.h"

class UAquariaAirPumpDefinition;
class UAquariaLightDefinition;
struct FAquariaFilterLayout;
struct FAquariaTankGeometry;

/** What a cylinder of a light's or an air pump's placeholder visual is. */
enum class EAquariaLightAirPart : uint8
{
	/** The light bar lying across the top of the tank. */
	LightBar,
	/** The air stone on the substrate. */
	AirStone,
	/** The airline from the stone, over the rim, down to the pump. */
	AirLine,
	/** The air pump's body, on the stand's shelf. */
	PumpBody,
	/** One of the light's two arms: from under an end of the bar along the rim to the top of the side glass, on which the light rests. */
	LightArm
};

/** One cylinder of a light's or an air pump's placeholder visual, between two points (tank-local cm). */
struct AQUARIA_API FAquariaLightAirPart
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	double RadiusCm = 1.0;
	EAquariaLightAirPart Kind = EAquariaLightAirPart::LightBar;

	/** Instance transform for the engine cylinder (as FAquariaFilterPart::ToCylinderTransform). */
	FTransform ToCylinderTransform() const;
};

/** Where one light goes on one tank. */
struct AQUARIA_API FAquariaLightLayout
{
	TArray<FAquariaLightAirPart> Parts;
	/** Centre of the bar's underside, where its light leaves, tank-local cm. */
	FVector Emitter = FVector::ZeroVector;
	/** Length of the bar, cm. */
	double LengthCm = 0.0;

	bool IsEmpty() const { return Parts.IsEmpty(); }
};

/**
 * Where a light bar lies (M13): across the top of the tank, centred, a little behind the middle so
 * it lights the planted back, along the tank's width. Out of the water, so nothing keeps clear of it.
 * It rests on the side glass: an arm from each end of the bar runs along the rim to the middle of
 * the glass's top edge, unless the bar reaches that far itself (its end brackets then stand on the
 * glass: Scripts/Art/Blender/MakeEquipment.py, light_bar, draws a bracket under the bar's last 6%).
 */
namespace AquariaLightLayout
{
	/** Radius of the drawn bar, cm. */
	inline constexpr double BarRadiusCm = 1.5;
	/** Radius of its arms, which lie on the rim, cm. */
	inline constexpr double ArmRadiusCm = 0.4;
	/** An arm starts this far in from the bar's end, inside the bracket under it, cm. */
	inline constexpr double ArmUnderBarCm = 1.0;
	/** The bar's centre stands this share of the half depth behind the tank's middle. */
	inline constexpr double BackShare = 0.2;

	/** The layout for a light of this model on a tank of this geometry; empty without a model. */
	AQUARIA_API FAquariaLightLayout Compute(const FAquariaTankGeometry& Geometry, const UAquariaLightDefinition* Model);

	/** Checks the bar is no longer than the tank is wide outside. Appends a message per problem; true if it fits. */
	AQUARIA_API bool CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaLightDefinition& Model, TArray<FString>& OutErrors);
}

/** Why an air pump does not fit a tank (AquariaAirPumpLayout::GetFitProblems). */
enum class EAquariaAirPumpFitProblem : uint8
{
	/** The stone does not fit inside the glass. */
	Glass,
	/** The stone or airline is within ClearanceCm of the filter's pipes. */
	FilterPipes,
	/** The stone or airline is within ClearanceCm of the heater. */
	Heater,
	/** The pump's body is within ClearanceCm of the filter's canister on the stand's shelf. */
	Canister,
	/** The airline behind the tank is within ClearanceCm of a hang-on-back filter's box (M14). */
	FilterBody
};

/** Where one air pump, its airline and its air stone go in one tank. */
struct AQUARIA_API FAquariaAirPumpLayout
{
	TArray<FAquariaLightAirPart> Parts;
	/** The stone and the airline in the water: fish swim around them, aquascape items keep clear. */
	TArray<FAquariaSwimObstacle> Obstacles;
	/**
	 * Centre of the air stone, tank-local cm (where the bubbles rise from); with a sponge filter,
	 * the foot of its lift tube on the substrate, inside the sponge (the bubbles rise inside the tube).
	 */
	FVector Stone = FVector::ZeroVector;
	/** The pump drives an air-driven filter (M14): its airline goes into the filter's lift tube, and there is no air stone. */
	bool bDrivesFilter = false;

	bool IsEmpty() const { return Parts.IsEmpty(); }
};

/**
 * Where an air pump's parts go (M13): the air stone lies on the substrate near the back glass,
 * right of the tank's middle (between the planted back and the filter's intake in the corner);
 * its airline climbs the back glass and goes over the rim, down behind the tank to the pump, which
 * stands on the stand's shelf, left of the filter's canister. Compact and secondary. With an
 * air-driven sponge filter (M14) the pump drives the filter instead: its airline goes from the top
 * of the filter's lift tube over the rim to the pump, and there is no air stone.
 */
namespace AquariaAirPumpLayout
{
	/** The stone's centre lies this far in front of the back glass, cm. */
	inline constexpr double FromBackGlassCm = 3.0;
	/** The stone's centre lies this share of the half width right of the middle. */
	inline constexpr double RightShare = 0.25;
	inline constexpr double StoneRadiusCm = 1.2;
	inline constexpr double AirLineRadiusCm = 0.25;
	/** The pump's drawn body: a short cylinder lying across the shelf. */
	inline constexpr double PumpRadiusCm = 3.0;
	inline constexpr double PumpLengthCm = 9.0;
	/** The pump's centre stands this share of the half width left of the middle (the canister stands at the right). */
	inline constexpr double PumpLeftShare = 0.25;
	/** Space kept between the stone (and airline) and the filter's pipes, the heater and the aquascape, cm. */
	inline constexpr double ClearanceCm = 1.0;

	/**
	 * The layout for an air pump of this model in a tank of this geometry; empty without a model.
	 * With a FilterLayout that takes air (a sponge filter), the airline goes into the filter.
	 */
	AQUARIA_API FAquariaAirPumpLayout Compute(const FAquariaTankGeometry& Geometry, const UAquariaAirPumpDefinition* Model, const FAquariaFilterLayout* FilterLayout = nullptr);

	/**
	 * Checks that the stone and airline fit where Compute puts them (with this filter): inside the
	 * glass and ClearanceCm from the filter's parts in the water and the heater; that the pump's
	 * body stands on the shelf ClearanceCm from the filter's canister; and that the airline behind
	 * the tank keeps ClearanceCm from a hang-on-back filter's box. With a sponge filter there is no
	 * stone to check. Appends a message per problem; true if it fits.
	 */
	AQUARIA_API bool CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaAirPumpDefinition& Model, const FAquariaFilterLayout& FilterLayout,
		const TArray<FAquariaSwimObstacle>& HeaterObstacles, TArray<FString>& OutErrors);

	/** The checks of CheckFits that fail, in its order (empty when it fits), for player-facing texts. */
	AQUARIA_API TArray<EAquariaAirPumpFitProblem> GetFitProblems(const FAquariaTankGeometry& Geometry, const UAquariaAirPumpDefinition& Model,
		const FAquariaFilterLayout& FilterLayout, const TArray<FAquariaSwimObstacle>& HeaterObstacles);

	/** True when every capsule of Others is at least ClearanceCm from the stone and its airline. */
	AQUARIA_API bool IsClearOf(const TArray<FAquariaSwimObstacle>& AirObstacles, const TArray<FAquariaSwimObstacle>& Others);

	/**
	 * Gap (cm) between a capsule and a cylinder drawn with flat ends between Cylinder's points
	 * (a hang-on-back filter's box, M14): beside an end it is measured to the flat end, not to a
	 * rounded cap the cylinder's radius further out. Exact for a capsule square to the cylinder's
	 * axis (the airline's runs past the box); otherwise the capsule gap, which is never larger.
	 * Negative when they overlap.
	 */
	AQUARIA_API double CylinderGapCm(const FAquariaSwimObstacle& Capsule, const FAquariaSwimObstacle& Cylinder);
}
