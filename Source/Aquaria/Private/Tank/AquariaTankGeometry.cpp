#include "Tank/AquariaTankGeometry.h"

#include "AquariaSimUnits.h"

namespace AquariaTankGeometryImpl
{
	/** Smallest water column above the substrate the fish movement is designed for, cm. */
	constexpr double MinSwimHeightCm = 10.0;

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}
}

bool FAquariaTankGeometry::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaTankGeometryImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	if (!IsWithin(InteriorWidthCm, 20.0, 400.0))
	{
		OutErrors.Add(FString::Printf(TEXT("InteriorWidthCm must be within 20..400 (is %g)."), InteriorWidthCm));
	}
	if (!IsWithin(InteriorDepthCm, 20.0, 200.0))
	{
		OutErrors.Add(FString::Printf(TEXT("InteriorDepthCm must be within 20..200 (is %g)."), InteriorDepthCm));
	}
	if (!IsWithin(InteriorHeightCm, 20.0, 200.0))
	{
		OutErrors.Add(FString::Printf(TEXT("InteriorHeightCm must be within 20..200 (is %g)."), InteriorHeightCm));
	}
	if (!IsWithin(SubstrateDepthCm, 0.0, 30.0))
	{
		OutErrors.Add(FString::Printf(TEXT("SubstrateDepthCm must be within 0..30 (is %g)."), SubstrateDepthCm));
	}
	if (!IsWithin(WaterLevelCm, 0.0, InteriorHeightCm))
	{
		OutErrors.Add(FString::Printf(TEXT("WaterLevelCm must be within 0..InteriorHeightCm (is %g)."), WaterLevelCm));
	}
	else if (WaterLevelCm - SubstrateDepthCm < MinSwimHeightCm - AquariaTankFit::ToleranceCm)
	{
		OutErrors.Add(FString::Printf(TEXT("The water above the substrate must be at least %s cm deep (is %s)."),
			*AquariaTankFit::FormatCm(MinSwimHeightCm), *AquariaTankFit::FormatCm(WaterLevelCm - SubstrateDepthCm)));
	}
	if (!IsWithin(GlassThicknessCm, 0.4, 3.0))
	{
		OutErrors.Add(FString::Printf(TEXT("GlassThicknessCm must be within 0.4..3 (is %g)."), GlassThicknessCm));
	}
	if (!IsWithin(StandHeightCm, 0.0, 150.0))
	{
		OutErrors.Add(FString::Printf(TEXT("StandHeightCm must be within 0..150 (is %g)."), StandHeightCm));
	}
	return OutErrors.Num() == ErrorsBefore;
}

double FAquariaTankGeometry::GetWaterVolumeL() const
{
	const double WaterHeight = FMath::Max(WaterLevelCm - SubstrateDepthCm, 0.0);
	return InteriorWidthCm * InteriorDepthCm * WaterHeight / AquariaUnits::CubicCentimetresPerLitre;
}

double FAquariaTankGeometry::GetGrossVolumeL() const
{
	return InteriorWidthCm * InteriorDepthCm * InteriorHeightCm / AquariaUnits::CubicCentimetresPerLitre;
}

FBox FAquariaTankGeometry::GetWaterBox() const
{
	const double HalfDepth = 0.5 * InteriorDepthCm;
	const double HalfWidth = 0.5 * InteriorWidthCm;
	const double Top = FMath::Max(FMath::Min(WaterLevelCm, InteriorHeightCm), SubstrateDepthCm);
	return FBox(FVector(-HalfDepth, -HalfWidth, SubstrateDepthCm), FVector(HalfDepth, HalfWidth, Top));
}

FBox FAquariaTankGeometry::GetInteriorBox() const
{
	const double HalfDepth = 0.5 * InteriorDepthCm;
	const double HalfWidth = 0.5 * InteriorWidthCm;
	return FBox(FVector(-HalfDepth, -HalfWidth, 0.0), FVector(HalfDepth, HalfWidth, InteriorHeightCm));
}

FBox FAquariaTankGeometry::GetOuterBox() const
{
	const double HalfDepth = 0.5 * InteriorDepthCm + GlassThicknessCm;
	const double HalfWidth = 0.5 * InteriorWidthCm + GlassThicknessCm;
	return FBox(FVector(-HalfDepth, -HalfWidth, -GlassThicknessCm), FVector(HalfDepth, HalfWidth, InteriorHeightCm));
}

FBox FAquariaTankGeometry::GetSubstrateBox() const
{
	const double HalfDepth = 0.5 * InteriorDepthCm;
	const double HalfWidth = 0.5 * InteriorWidthCm;
	return FBox(FVector(-HalfDepth, -HalfWidth, 0.0), FVector(HalfDepth, HalfWidth, SubstrateDepthCm));
}

double FAquariaTankGeometry::GetFloorZ() const
{
	return -(GlassThicknessCm + StandHeightCm);
}
