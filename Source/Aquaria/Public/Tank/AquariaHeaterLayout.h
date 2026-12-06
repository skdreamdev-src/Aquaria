#pragma once

#include "CoreMinimal.h"
#include "Fish/AquariaFishSchoolSim.h"

class UAquariaHeaterDefinition;
struct FAquariaFilterLayout;
struct FAquariaTankGeometry;

/** What a cylinder of the heater's placeholder visual is. */
enum class EAquariaHeaterPart : uint8
{
	/** The glass tube with the heating element. */
	Tube,
	/** The thermostat head at the top, with the dial. */
	Head,
	/** The power cable, up over the rim and down behind the tank. */
	Cable
};

/** One cylinder of the heater's placeholder visual, between two points (tank-local cm). */
struct AQUARIA_API FAquariaHeaterPart
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	double RadiusCm = 1.0;
	EAquariaHeaterPart Kind = EAquariaHeaterPart::Tube;

	/** Instance transform for the engine cylinder (as FAquariaFilterPart::ToCylinderTransform). */
	FTransform ToCylinderTransform() const;
};

/** Where one heater's parts go in one tank. */
struct AQUARIA_API FAquariaHeaterLayout
{
	TArray<FAquariaHeaterPart> Parts;
	/** Parts in the water that fish swim around (and aquascape items keep clear of). */
	TArray<FAquariaSwimObstacle> Obstacles;
	/** Bottom of the tube and top of the head, tank-local cm. */
	FVector Bottom = FVector::ZeroVector;
	FVector Top = FVector::ZeroVector;

	bool IsEmpty() const { return Parts.IsEmpty(); }
};

/**
 * Where a submersible heater stands (M12): upright against the left side glass, near the back,
 * a little above the substrate, fully under the water with its cable running up over the rim
 * behind the filter's return pipe. Compact and secondary: it stands in the back corner the
 * filter's return already uses, where the current spreads its heat. Pure functions of the tank's
 * geometry and the heater's size, so tests can check them.
 */
namespace AquariaHeaterLayout
{
	/** The heater's centre stands this far in front of the back glass, cm. */
	inline constexpr double FromBackGlassCm = 12.0;
	/** Gap between the heater and the left side glass (its suction cups), cm. */
	inline constexpr double GapToSideGlassCm = 1.0;
	/** Gap between the heater's bottom and the substrate, cm. */
	inline constexpr double AboveSubstrateCm = 3.0;
	/** The head stays at least this far under the water surface, cm. */
	inline constexpr double MinCoverCm = 2.0;
	/** Length of the thermostat head (part of the heater's length), cm; at most a quarter of it. */
	inline constexpr double HeadLengthCm = 4.0;
	/** The head's radius as a share of the tube's. */
	inline constexpr double HeadRadiusShare = 1.2;
	inline constexpr double CableRadiusCm = 0.3;
	/** Space kept between the heater and the filter's pipes, and the aquascape, cm. */
	inline constexpr double ClearanceCm = 1.0;

	/** The layout for a heater of this model in a tank of this geometry; empty without a model. */
	AQUARIA_API FAquariaHeaterLayout Compute(const FAquariaTankGeometry& Geometry, const UAquariaHeaterDefinition* Model);

	/** Shallowest water above the substrate (cm) that covers the heater, MinCoverCm over its head. */
	AQUARIA_API double GetMinWaterDepthCm(const UAquariaHeaterDefinition& Model);

	/**
	 * Checks that the heater fits where Compute puts it: under the water with MinCoverCm over its
	 * head, inside the glass, and ClearanceCm from the filter's intake and return runs. Appends a
	 * message per problem naming the size needed; returns true if it fits.
	 */
	AQUARIA_API bool CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaHeaterDefinition& Model, const FAquariaFilterLayout& FilterLayout, TArray<FString>& OutErrors);

	/**
	 * True when every capsule of Others is at least ClearanceCm from every one of the heater's
	 * obstacles (the check the aquascape's placement and a heater swap use).
	 */
	AQUARIA_API bool IsClearOf(const TArray<FAquariaSwimObstacle>& HeaterObstacles, const TArray<FAquariaSwimObstacle>& Others);

	/** Space between two capsules' surfaces, cm (negative when they intersect). */
	AQUARIA_API double CapsuleGapCm(const FAquariaSwimObstacle& A, const FAquariaSwimObstacle& B);
}
