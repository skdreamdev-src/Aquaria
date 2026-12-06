#include "Tank/AquariaFeederLayout.h"

#include "Data/AquariaEquipmentDefinition.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"
#include "Tank/AquariaTankGeometry.h"

namespace AquariaFeederLayoutImpl
{
	template <typename PartType>
	TArray<FAquariaSwimObstacle> ToCapsules(const TArray<PartType>& Parts)
	{
		TArray<FAquariaSwimObstacle> Capsules;
		for (const PartType& Part : Parts)
		{
			Capsules.Add({ Part.Start, Part.End, Part.RadiusCm });
		}
		return Capsules;
	}
}

FTransform FAquariaFeederPart::ToCylinderTransform() const
{
	FAquariaFilterPart Part;
	Part.Start = Start;
	Part.End = End;
	Part.RadiusCm = RadiusCm;
	return Part.ToCylinderTransform();
}

TArray<FAquariaSwimObstacle> FAquariaFeederLayout::GetCapsules() const
{
	return AquariaFeederLayoutImpl::ToCapsules(Parts);
}

FAquariaFeederLayout AquariaFeederLayout::Compute(const FAquariaTankGeometry& Geometry, const UAquariaFeederDefinition* Model)
{
	FAquariaFeederLayout Layout;
	if (!Model)
	{
		return Layout;
	}
	const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	const double Radius = 0.5 * FMath::Max(Model->DrumDiameterCm, 0.0);
	const double HalfLength = 0.5 * FMath::Max(Model->DrumLengthCm, 0.0);
	const double X = HalfDepth - OverGlassShare * Radius;
	const double Y = -LeftShare * HalfWidth;
	// Resting on its clamp's arm, just above the rim.
	const double Z = Geometry.InteriorHeightCm + ClampRadiusCm + Radius;
	const double LegX = HalfDepth + Geometry.GlassThicknessCm + LegBehindGlassCm;
	const double ArmZ = Geometry.InteriorHeightCm + ClampRadiusCm;
	Layout.DrumCenter = FVector(X, Y, Z);
	Layout.DropPoint = FVector(X - OpeningShare * Radius, Y, Geometry.WaterLevelCm);
	Layout.Parts.Add({ FVector(X, Y - HalfLength, Z), FVector(X, Y + HalfLength, Z), Radius, EAquariaFeederPart::Drum });
	Layout.Parts.Add({ FVector(X, Y, ArmZ), FVector(LegX, Y, ArmZ), ClampRadiusCm, EAquariaFeederPart::Clamp });
	Layout.Parts.Add({ FVector(LegX, Y, ArmZ), FVector(LegX, Y, Geometry.InteriorHeightCm - ClampDropCm), ClampRadiusCm, EAquariaFeederPart::Clamp });
	return Layout;
}

bool AquariaFeederLayout::IsClearOf(const FAquariaFeederLayout& Feeder, const TArray<FAquariaSwimObstacle>& Others)
{
	const TArray<FAquariaSwimObstacle> Own = Feeder.GetCapsules();
	return !Own.ContainsByPredicate([&Others](const FAquariaSwimObstacle& Part)
	{
		return Others.ContainsByPredicate([&Part](const FAquariaSwimObstacle& Other)
		{
			// Both are drawn with flat ends. Each one-sided gap rounds one of them into a capsule
			// (which holds it), so each is at most the true gap: the larger is the closer bound.
			const double Gap = FMath::Max(AquariaAirPumpLayout::CylinderGapCm(Part, Other), AquariaAirPumpLayout::CylinderGapCm(Other, Part));
			return Gap < ClearanceCm - AquariaTankFit::ToleranceCm;
		});
	});
}

TArray<EAquariaFeederFitProblem> AquariaFeederLayout::GetFitProblems(const FAquariaTankGeometry& Geometry, const UAquariaFeederDefinition& Model,
	const FAquariaLightLayout* Light, const FAquariaFilterLayout* Filter, const FAquariaHeaterLayout* Heater, const FAquariaAirPumpLayout* AirPump)
{
	using namespace AquariaFeederLayoutImpl;

	TArray<EAquariaFeederFitProblem> Problems;
	const FAquariaFeederLayout Layout = Compute(Geometry, &Model);
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	const double Radius = 0.5 * Model.DrumDiameterCm;
	const double Left = Layout.DrumCenter.Y - 0.5 * Model.DrumLengthCm;
	const double Right = Layout.DrumCenter.Y + 0.5 * Model.DrumLengthCm;
	if (!(Left >= -HalfWidth - AquariaTankFit::ToleranceCm && Right <= HalfWidth + AquariaTankFit::ToleranceCm && Layout.DrumCenter.X - Radius >= -AquariaTankFit::ToleranceCm))
	{
		Problems.Add(EAquariaFeederFitProblem::Rim);
	}
	if (Light && !IsClearOf(Layout, ToCapsules(Light->Parts)))
	{
		Problems.Add(EAquariaFeederFitProblem::Light);
	}
	if (Filter && !IsClearOf(Layout, ToCapsules(Filter->Parts)))
	{
		Problems.Add(EAquariaFeederFitProblem::Filter);
	}
	if (Heater && !IsClearOf(Layout, ToCapsules(Heater->Parts)))
	{
		Problems.Add(EAquariaFeederFitProblem::Heater);
	}
	if (AirPump && !IsClearOf(Layout, ToCapsules(AirPump->Parts)))
	{
		Problems.Add(EAquariaFeederFitProblem::AirPump);
	}
	return Problems;
}

bool AquariaFeederLayout::CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaFeederDefinition& Model,
	const FAquariaLightLayout* Light, const FAquariaFilterLayout* Filter, const FAquariaHeaterLayout* Heater, const FAquariaAirPumpLayout* AirPump, TArray<FString>& OutErrors)
{
	using AquariaTankFit::FormatCm;

	const TArray<EAquariaFeederFitProblem> Problems = GetFitProblems(Geometry, Model, Light, Filter, Heater, AirPump);
	for (const EAquariaFeederFitProblem Problem : Problems)
	{
		switch (Problem)
		{
		case EAquariaFeederFitProblem::Rim:
			OutErrors.Add(FString::Printf(TEXT("Feeder %s's drum (%s cm long, %s cm across) does not fit on the back rim of a tank %s cm wide and %s cm deep, left of the middle."),
				*Model.GetName(), *FormatCm(Model.DrumLengthCm), *FormatCm(Model.DrumDiameterCm), *FormatCm(Geometry.InteriorWidthCm), *FormatCm(Geometry.InteriorDepthCm)));
			break;
		case EAquariaFeederFitProblem::Light:
			OutErrors.Add(FString::Printf(TEXT("Feeder %s would be within %s cm of the light bar."), *Model.GetName(), *FormatCm(ClearanceCm)));
			break;
		case EAquariaFeederFitProblem::Filter:
			OutErrors.Add(FString::Printf(TEXT("Feeder %s would be within %s cm of the filter's parts."), *Model.GetName(), *FormatCm(ClearanceCm)));
			break;
		case EAquariaFeederFitProblem::Heater:
			OutErrors.Add(FString::Printf(TEXT("Feeder %s would be within %s cm of the heater's cable."), *Model.GetName(), *FormatCm(ClearanceCm)));
			break;
		case EAquariaFeederFitProblem::AirPump:
			OutErrors.Add(FString::Printf(TEXT("Feeder %s would be within %s cm of the air pump's airline."), *Model.GetName(), *FormatCm(ClearanceCm)));
			break;
		}
	}
	return Problems.IsEmpty();
}
