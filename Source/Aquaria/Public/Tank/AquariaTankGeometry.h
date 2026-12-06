#pragma once

#include "CoreMinimal.h"
#include "AquariaTankGeometry.generated.h"

/**
 * Dimensions of one aquarium: the single source for water volume, swim bounds, visuals and
 * camera framing.
 *
 * Tank-local frame, cm: origin at the centre of the inside floor (top of the bottom glass);
 * X = depth with the front glass at -X (the viewer looks along +X); Y = width, left to right as
 * seen from the front; Z = up.
 */
USTRUCT(BlueprintType)
struct AQUARIA_API FAquariaTankGeometry
{
	GENERATED_BODY()

	/** Inside width (local Y), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geometry", meta = (ClampMin = "20", ClampMax = "400"))
	double InteriorWidthCm = 120.0;

	/** Inside depth, front to back (local X), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geometry", meta = (ClampMin = "20", ClampMax = "200"))
	double InteriorDepthCm = 45.0;

	/** Inside height (local Z), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geometry", meta = (ClampMin = "20", ClampMax = "200"))
	double InteriorHeightCm = 50.0;

	/** Water surface height above the inside floor, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geometry", meta = (ClampMin = "10", ClampMax = "200"))
	double WaterLevelCm = 47.0;

	/** Substrate (sand) depth on the inside floor, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geometry", meta = (ClampMin = "0", ClampMax = "30"))
	double SubstrateDepthCm = 5.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geometry", meta = (ClampMin = "0.4", ClampMax = "3"))
	double GlassThicknessCm = 1.0;

	/** Height of the cabinet the tank stands on, cm. The room floor is this far below the bottom glass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geometry", meta = (ClampMin = "0", ClampMax = "150"))
	double StandHeightCm = 80.0;

	/** Appends a readable message for every invalid value. Returns true if the geometry is valid. */
	bool Validate(TArray<FString>& OutErrors) const;

	/**
	 * Water volume used by the simulation, L: inside footprint x (water level - substrate depth).
	 * Simplification: water in the substrate's pores and rock displacement are ignored.
	 */
	double GetWaterVolumeL() const;

	/** Inside volume of the glass box, L (the size a shop would quote). */
	double GetGrossVolumeL() const;

	/** Water above the substrate, tank-local cm: where fish swim and food sinks. */
	FBox GetWaterBox() const;

	/** Inside of the glass box, tank-local cm. */
	FBox GetInteriorBox() const;

	/** Outer box of the glass (without the stand), tank-local cm. */
	FBox GetOuterBox() const;

	/** Substrate layer, tank-local cm. */
	FBox GetSubstrateBox() const;

	/** Z of the room floor, tank-local cm. */
	double GetFloorZ() const;
};

namespace AquariaTankFit
{
	/**
	 * Sizes within this of a limit count as meeting it, in the geometry and filter fit checks, cm.
	 * Sums and differences of decimal sizes carry floating-point error (32.3 - 12.3 is
	 * 19.999999999999996), and a size that a message names as enough must pass. Far below anything
	 * visible.
	 */
	inline constexpr double ToleranceCm = 1e-6;

	/**
	 * A needed size as a message names it: rounded up to 0.01 cm, so the size named, set as it
	 * reads, passes. 0.4 of the tolerance comes off first, so float error in a sum (23.7 + 8.5 - 1
	 * is 31.200000000000003) does not round 31.2 up to 31.21. The rest is a margin: a size the
	 * checks reject is more than ToleranceCm short of the need, so at least 0.6 of it below the
	 * size named, more than FormatCm's rounding of half a millionth, and never reads as the size
	 * named. The cost: a need 0.4 to 1 millionth above a hundredth is named as the next hundredth,
	 * although that one would pass too. Parts of the need that a message lists are printed by
	 * FormatCm, so for a part 0.4 to 0.5 millionth above a hundredth (the canister height in the
	 * stand message) the parts listed add up to the hundredth below the one named.
	 */
	inline double RoundUpForMessage(double NeededCm)
	{
		return FMath::CeilToDouble((NeededCm - 0.4 * ToleranceCm) * 100.0) / 100.0;
	}

	/**
	 * A size as a message gives it: to the nearest 0.000001 cm, without trailing zeros. A size the
	 * fit checks reject never reads as the size its message names (see RoundUpForMessage).
	 */
	inline FString FormatCm(double Cm)
	{
		return FString::SanitizeFloat(Cm, 0);
	}
}

/**
 * Sizes of the placeholder stand (an open-front cabinet under the tank) and of the canister in
 * it, cm. The tank's visuals, the filter layout and setup validation all use these, so the fit
 * check cannot drift from what is drawn.
 */
namespace AquariaStandLayout
{
	/** Top board, directly under the bottom glass. */
	inline constexpr double TopBoardCm = 3.0;
	/** Left and right side panels. */
	inline constexpr double SidePanelCm = 2.5;
	/** Back panel; the front is open. */
	inline constexpr double BackPanelCm = 1.5;
	/** Bottom shelf (plinth) the canister stands on. */
	inline constexpr double ShelfCm = 6.0;
	/** Pump head on top of the canister body. */
	inline constexpr double PumpHeadCm = 4.0;
	/** Hoses leave the canister this far above its body. Below the pump head top. */
	inline constexpr double HoseAboveCanisterCm = 2.0;
	/** Gap between the canister and the tank's right inner side (Y = InteriorWidthCm / 2). */
	inline constexpr double CanisterInsetFromRightCm = 6.0;
}
