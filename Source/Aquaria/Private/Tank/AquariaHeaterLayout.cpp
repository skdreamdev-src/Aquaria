#include "Tank/AquariaHeaterLayout.h"

#include "Data/AquariaEquipmentDefinition.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankGeometry.h"

namespace AquariaHeaterLayoutImpl
{
	double TubeRadiusCm(const UAquariaHeaterDefinition& Model)
	{
		return 0.5 * FMath::Max(Model.DiameterCm, 0.0);
	}

	double HeadLength(const UAquariaHeaterDefinition& Model)
	{
		return FMath::Min(AquariaHeaterLayout::HeadLengthCm, 0.25 * FMath::Max(Model.LengthCm, 0.0));
	}

	/** The heater's widest radius (its head), which its obstacle and the checks use. */
	double OuterRadiusCm(const UAquariaHeaterDefinition& Model)
	{
		return AquariaHeaterLayout::HeadRadiusShare * TubeRadiusCm(Model);
	}

	const TCHAR* RunName(EAquariaFilterPartGroup Group)
	{
		switch (Group)
		{
		case EAquariaFilterPartGroup::Intake: return TEXT("intake pipe");
		case EAquariaFilterPartGroup::Return: return TEXT("return pipe and nozzle");
		default: return TEXT("canister");
		}
	}
}

FTransform FAquariaHeaterPart::ToCylinderTransform() const
{
	FAquariaFilterPart Part;
	Part.Start = Start;
	Part.End = End;
	Part.RadiusCm = RadiusCm;
	return Part.ToCylinderTransform();
}

double AquariaHeaterLayout::CapsuleGapCm(const FAquariaSwimObstacle& A, const FAquariaSwimObstacle& B)
{
	FVector OnA;
	FVector OnB;
	FMath::SegmentDistToSegmentSafe(A.PointA, A.PointB, B.PointA, B.PointB, OnA, OnB);
	return FVector::Dist(OnA, OnB) - A.RadiusCm - B.RadiusCm;
}

FAquariaHeaterLayout AquariaHeaterLayout::Compute(const FAquariaTankGeometry& Geometry, const UAquariaHeaterDefinition* Model)
{
	using namespace AquariaHeaterLayoutImpl;

	FAquariaHeaterLayout Layout;
	if (!Model)
	{
		return Layout;
	}
	const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	const double Radius = TubeRadiusCm(*Model);
	const double Outer = OuterRadiusCm(*Model);
	const double X = HalfDepth - FromBackGlassCm;
	const double Y = -HalfWidth + GapToSideGlassCm + Outer;
	const double BottomZ = Geometry.SubstrateDepthCm + AboveSubstrateCm;
	const double TopZ = BottomZ + FMath::Max(Model->LengthCm, 0.0);
	const double HeadBottomZ = TopZ - HeadLength(*Model);
	const double RimZ = Geometry.InteriorHeightCm + 2.0;
	const double BehindX = HalfDepth + Geometry.GlassThicknessCm + 1.5;

	Layout.Bottom = FVector(X, Y, BottomZ);
	Layout.Top = FVector(X, Y, TopZ);
	Layout.Parts.Add({ FVector(X, Y, BottomZ), FVector(X, Y, HeadBottomZ), Radius, EAquariaHeaterPart::Tube });
	Layout.Parts.Add({ FVector(X, Y, HeadBottomZ), FVector(X, Y, TopZ), Outer, EAquariaHeaterPart::Head });
	// The cable: up from the head and over the rim, then down behind the tank to the stand.
	Layout.Parts.Add({ FVector(X, Y, TopZ), FVector(X, Y, RimZ), CableRadiusCm, EAquariaHeaterPart::Cable });
	Layout.Parts.Add({ FVector(X, Y, RimZ), FVector(BehindX, Y, RimZ), CableRadiusCm, EAquariaHeaterPart::Cable });
	Layout.Parts.Add({ FVector(BehindX, Y, RimZ), FVector(BehindX, Y, -Geometry.GlassThicknessCm), CableRadiusCm, EAquariaHeaterPart::Cable });

	// The whole heater at its head's radius (conservative), and the cable up through the surface.
	Layout.Obstacles.Add({ FVector(X, Y, BottomZ), FVector(X, Y, TopZ), Outer });
	Layout.Obstacles.Add({ FVector(X, Y, TopZ), FVector(X, Y, Geometry.WaterLevelCm + 5.0), CableRadiusCm });
	return Layout;
}

double AquariaHeaterLayout::GetMinWaterDepthCm(const UAquariaHeaterDefinition& Model)
{
	return AboveSubstrateCm + FMath::Max(Model.LengthCm, 0.0) + MinCoverCm;
}

bool AquariaHeaterLayout::CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaHeaterDefinition& Model, const FAquariaFilterLayout& FilterLayout, TArray<FString>& OutErrors)
{
	using namespace AquariaHeaterLayoutImpl;
	using AquariaTankFit::FormatCm;
	using AquariaTankFit::RoundUpForMessage;

	const int32 ErrorsBefore = OutErrors.Num();
	const FString Name = Model.GetName();

	const double MinDepth = GetMinWaterDepthCm(Model);
	const double WaterDepth = Geometry.WaterLevelCm - Geometry.SubstrateDepthCm;
	if (!(WaterDepth >= MinDepth - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Heater %s (%s cm long, standing %s cm above the substrate) needs at least %s cm of water above the substrate to stay %s cm under the surface; the tank has %s cm."),
			*Name, *FormatCm(Model.LengthCm), *FormatCm(AboveSubstrateCm), *FormatCm(RoundUpForMessage(MinDepth)), *FormatCm(MinCoverCm), *FormatCm(WaterDepth)));
	}

	// It stands FromBackGlassCm in front of the back glass, so the tank must reach its front edge.
	const double Outer = OuterRadiusCm(Model);
	const double MinTankDepth = FromBackGlassCm + Outer;
	if (!(Geometry.InteriorDepthCm >= MinTankDepth - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Heater %s needs a tank at least %s cm deep inside (it stands %s cm in front of the back glass); the tank is %s cm deep."),
			*Name, *FormatCm(RoundUpForMessage(MinTankDepth)), *FormatCm(FromBackGlassCm), *FormatCm(Geometry.InteriorDepthCm)));
	}

	const FAquariaHeaterLayout Layout = Compute(Geometry, &Model);
	for (int32 Index = 0; Index < FilterLayout.Obstacles.Num(); ++Index)
	{
		double Gap = TNumericLimits<double>::Max();
		for (const FAquariaSwimObstacle& Obstacle : Layout.Obstacles)
		{
			Gap = FMath::Min(Gap, CapsuleGapCm(Obstacle, FilterLayout.Obstacles[Index]));
		}
		if (Gap < ClearanceCm - AquariaTankFit::ToleranceCm)
		{
			const EAquariaFilterPartGroup Group = FilterLayout.ObstacleGroups.IsValidIndex(Index) ? FilterLayout.ObstacleGroups[Index] : EAquariaFilterPartGroup::Canister;
			OutErrors.Add(FString::Printf(TEXT("Heater %s would stand %s cm from the filter's %s; it needs %s cm (a wider tank or thinner pipes)."),
				*Name, *FormatCm(FMath::Max(FMath::RoundToDouble(Gap * 100.0) / 100.0, 0.0)), RunName(Group), *FormatCm(ClearanceCm)));
			break;
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AquariaHeaterLayout::IsClearOf(const TArray<FAquariaSwimObstacle>& HeaterObstacles, const TArray<FAquariaSwimObstacle>& Others)
{
	for (const FAquariaSwimObstacle& Heater : HeaterObstacles)
	{
		for (const FAquariaSwimObstacle& Other : Others)
		{
			if (CapsuleGapCm(Heater, Other) < ClearanceCm - AquariaTankFit::ToleranceCm)
			{
				return false;
			}
		}
	}
	return true;
}
