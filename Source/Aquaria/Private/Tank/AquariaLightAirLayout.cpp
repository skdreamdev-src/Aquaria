#include "Tank/AquariaLightAirLayout.h"

#include "Data/AquariaEquipmentDefinition.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaTankGeometry.h"

FTransform FAquariaLightAirPart::ToCylinderTransform() const
{
	FAquariaFilterPart Part;
	Part.Start = Start;
	Part.End = End;
	Part.RadiusCm = RadiusCm;
	return Part.ToCylinderTransform();
}

FAquariaLightLayout AquariaLightLayout::Compute(const FAquariaTankGeometry& Geometry, const UAquariaLightDefinition* Model)
{
	FAquariaLightLayout Layout;
	if (!Model)
	{
		return Layout;
	}
	const double HalfLength = 0.5 * FMath::Max(Model->LengthCm, 0.0);
	const double X = BackShare * 0.5 * Geometry.InteriorDepthCm;
	const double Z = Geometry.InteriorHeightCm + BarRadiusCm;
	Layout.LengthCm = 2.0 * HalfLength;
	Layout.Emitter = FVector(X, 0.0, Geometry.InteriorHeightCm);
	Layout.Parts.Add({ FVector(X, -HalfLength, Z), FVector(X, HalfLength, Z), BarRadiusCm, EAquariaLightAirPart::LightBar });
	// The arms it rests on, where it ends short of the middle of the side glass's top: along the rim
	// from under each end of the bar (inside its bracket) to there.
	const double GlassY = 0.5 * Geometry.InteriorWidthCm + 0.5 * Geometry.GlassThicknessCm;
	const double ArmZ = Geometry.InteriorHeightCm + ArmRadiusCm;
	if (HalfLength > 0.0 && HalfLength < GlassY)
	{
		const double ArmStart = FMath::Max(HalfLength - ArmUnderBarCm, 0.0);
		for (const double Side : { -1.0, 1.0 })
		{
			Layout.Parts.Add({ FVector(X, Side * ArmStart, ArmZ), FVector(X, Side * GlassY, ArmZ), ArmRadiusCm, EAquariaLightAirPart::LightArm });
		}
	}
	return Layout;
}

bool AquariaLightLayout::CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaLightDefinition& Model, TArray<FString>& OutErrors)
{
	using AquariaTankFit::FormatCm;

	const double OuterWidth = Geometry.InteriorWidthCm + 2.0 * Geometry.GlassThicknessCm;
	if (!(Model.LengthCm <= OuterWidth + AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Light %s is %s cm long; the tank is %s cm wide, so it would overhang the glass."),
			*Model.GetName(), *FormatCm(Model.LengthCm), *FormatCm(OuterWidth)));
		return false;
	}
	return true;
}

FAquariaAirPumpLayout AquariaAirPumpLayout::Compute(const FAquariaTankGeometry& Geometry, const UAquariaAirPumpDefinition* Model, const FAquariaFilterLayout* FilterLayout)
{
	FAquariaAirPumpLayout Layout;
	if (!Model)
	{
		return Layout;
	}
	const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	const double HalfStone = 0.5 * FMath::Max(Model->StoneLengthCm, 0.0);
	const double X = HalfDepth - FromBackGlassCm;
	const double Y = RightShare * HalfWidth;
	const double StoneZ = Geometry.SubstrateDepthCm + StoneRadiusCm;
	const double LineX = HalfDepth - 0.5;
	const double RimZ = Geometry.InteriorHeightCm + 2.0;
	const double BehindX = HalfDepth + Geometry.GlassThicknessCm + 2.5;
	const double PumpZ = Geometry.GetFloorZ() + AquariaStandLayout::ShelfCm + PumpRadiusCm;
	const double PumpY = -PumpLeftShare * HalfWidth;
	auto AddRuns = [&Layout](std::initializer_list<FVector> Points)
	{
		const FVector* Previous = nullptr;
		for (const FVector& Point : Points)
		{
			if (Previous && FVector::DistSquared(*Previous, Point) > FMath::Square(1e-3))
			{
				Layout.Parts.Add({ *Previous, Point, AirLineRadiusCm, EAquariaLightAirPart::AirLine });
			}
			Previous = &Point;
		}
	};

	if (FilterLayout && FilterLayout->bTakesAir)
	{
		// The pump drives the sponge filter (M14): from the top of its lift tube (above the water)
		// up over the rim, down behind the tank to the shelf, along to the pump. Nothing in the water.
		const FVector Inlet = FilterLayout->AirInlet;
		Layout.bDrivesFilter = true;
		Layout.Stone = FVector(Inlet.X, Inlet.Y, Geometry.SubstrateDepthCm);
		AddRuns({ Inlet, FVector(Inlet.X, Inlet.Y, RimZ), FVector(BehindX, Inlet.Y, RimZ), FVector(BehindX, Inlet.Y, PumpZ),
			FVector(BehindX, PumpY, PumpZ), FVector(0.0, PumpY, PumpZ) });
		Layout.Parts.Add({ FVector(0.0, PumpY - 0.5 * PumpLengthCm, PumpZ), FVector(0.0, PumpY + 0.5 * PumpLengthCm, PumpZ), PumpRadiusCm, EAquariaLightAirPart::PumpBody });
		return Layout;
	}

	Layout.Stone = FVector(X, Y, StoneZ);
	Layout.Parts.Add({ FVector(X, Y - HalfStone, StoneZ), FVector(X, Y + HalfStone, StoneZ), StoneRadiusCm, EAquariaLightAirPart::AirStone });
	// The airline: from the stone's end to the back glass, up it and over the rim, down behind
	// the tank to the shelf, along to the pump.
	const FVector StoneEnd(X, Y - HalfStone, StoneZ);
	const FVector AtGlass(LineX, Y - HalfStone, StoneZ);
	const FVector AtRim(LineX, Y - HalfStone, RimZ);
	const FVector Behind(BehindX, Y - HalfStone, RimZ);
	const FVector Down(BehindX, Y - HalfStone, PumpZ);
	const FVector AtPump(BehindX, PumpY, PumpZ);
	const FVector IntoPump(0.0, PumpY, PumpZ);
	AddRuns({ StoneEnd, AtGlass, AtRim, Behind, Down, AtPump, IntoPump });
	Layout.Parts.Add({ FVector(0.0, PumpY - 0.5 * PumpLengthCm, PumpZ), FVector(0.0, PumpY + 0.5 * PumpLengthCm, PumpZ), PumpRadiusCm, EAquariaLightAirPart::PumpBody });

	// In the water: the stone, and the airline up the back glass through the surface.
	Layout.Obstacles.Add({ FVector(X, Y - HalfStone, StoneZ), FVector(X, Y + HalfStone, StoneZ), StoneRadiusCm });
	Layout.Obstacles.Add({ AtGlass, FVector(LineX, Y - HalfStone, Geometry.WaterLevelCm + 5.0), AirLineRadiusCm });
	return Layout;
}

TArray<EAquariaAirPumpFitProblem> AquariaAirPumpLayout::GetFitProblems(const FAquariaTankGeometry& Geometry, const UAquariaAirPumpDefinition& Model,
	const FAquariaFilterLayout& FilterLayout, const TArray<FAquariaSwimObstacle>& HeaterObstacles)
{
	TArray<EAquariaAirPumpFitProblem> Problems;
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	const double StoneRight = RightShare * HalfWidth + 0.5 * Model.StoneLengthCm;
	const bool bHasStone = !FilterLayout.bTakesAir;
	if (bHasStone && (!(StoneRight <= HalfWidth - ClearanceCm + AquariaTankFit::ToleranceCm) || !(Geometry.InteriorDepthCm >= FromBackGlassCm + StoneRadiusCm + ClearanceCm)))
	{
		Problems.Add(EAquariaAirPumpFitProblem::Glass);
	}
	const FAquariaAirPumpLayout Layout = Compute(Geometry, &Model, &FilterLayout);
	if (!IsClearOf(Layout.Obstacles, FilterLayout.Obstacles))
	{
		Problems.Add(EAquariaAirPumpFitProblem::FilterPipes);
	}
	if (!IsClearOf(Layout.Obstacles, HeaterObstacles))
	{
		Problems.Add(EAquariaAirPumpFitProblem::Heater);
	}
	// The pump's body on the shelf, beside the filter's canister and its pump head; the airline
	// behind the tank, beside a hang-on-back filter's box (M14).
	TArray<FAquariaSwimObstacle> Body;
	TArray<FAquariaSwimObstacle> Line;
	TArray<FAquariaSwimObstacle> Canister;
	TArray<FAquariaSwimObstacle> HangOn;
	for (const FAquariaLightAirPart& Part : Layout.Parts)
	{
		if (Part.Kind == EAquariaLightAirPart::PumpBody || Part.Kind == EAquariaLightAirPart::AirLine)
		{
			(Part.Kind == EAquariaLightAirPart::PumpBody ? Body : Line).Add({ Part.Start, Part.End, Part.RadiusCm });
		}
	}
	for (const FAquariaFilterPart& Part : FilterLayout.Parts)
	{
		if (Part.Group == EAquariaFilterPartGroup::Canister || Part.Group == EAquariaFilterPartGroup::HangOnBody)
		{
			(Part.Group == EAquariaFilterPartGroup::Canister ? Canister : HangOn).Add({ Part.Start, Part.End, Part.RadiusCm });
		}
	}
	if (!IsClearOf(Body, Canister))
	{
		Problems.Add(EAquariaAirPumpFitProblem::Canister);
	}
	// The box is drawn with flat ends: the airline may pass close beside an end.
	const bool bClearOfBox = !Line.ContainsByPredicate([&HangOn](const FAquariaSwimObstacle& Run)
	{
		return HangOn.ContainsByPredicate([&Run](const FAquariaSwimObstacle& Box) { return CylinderGapCm(Run, Box) < ClearanceCm - AquariaTankFit::ToleranceCm; });
	});
	if (!bClearOfBox)
	{
		Problems.Add(EAquariaAirPumpFitProblem::FilterBody);
	}
	return Problems;
}

bool AquariaAirPumpLayout::CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaAirPumpDefinition& Model, const FAquariaFilterLayout& FilterLayout,
	const TArray<FAquariaSwimObstacle>& HeaterObstacles, TArray<FString>& OutErrors)
{
	using AquariaTankFit::FormatCm;

	const FString Name = Model.GetName();
	const TArray<EAquariaAirPumpFitProblem> Problems = GetFitProblems(Geometry, Model, FilterLayout, HeaterObstacles);
	for (const EAquariaAirPumpFitProblem Problem : Problems)
	{
		switch (Problem)
		{
		case EAquariaAirPumpFitProblem::Glass:
			OutErrors.Add(FString::Printf(TEXT("Air pump %s's stone (%s cm long) does not fit inside the glass of a tank %s cm wide and %s cm deep."),
				*Name, *FormatCm(Model.StoneLengthCm), *FormatCm(Geometry.InteriorWidthCm), *FormatCm(Geometry.InteriorDepthCm)));
			break;
		case EAquariaAirPumpFitProblem::FilterPipes:
			OutErrors.Add(FString::Printf(TEXT("Air pump %s's stone or airline would stand within %s cm of the filter's pipes."), *Name, *FormatCm(ClearanceCm)));
			break;
		case EAquariaAirPumpFitProblem::Heater:
			OutErrors.Add(FString::Printf(TEXT("Air pump %s's stone or airline would stand within %s cm of the heater."), *Name, *FormatCm(ClearanceCm)));
			break;
		case EAquariaAirPumpFitProblem::Canister:
			OutErrors.Add(FString::Printf(TEXT("Air pump %s would stand within %s cm of the filter's canister on the stand's shelf; the tank is too narrow for both."),
				*Name, *FormatCm(ClearanceCm)));
			break;
		case EAquariaAirPumpFitProblem::FilterBody:
			OutErrors.Add(FString::Printf(TEXT("Air pump %s's airline would run within %s cm of the hang-on-back filter's box behind the tank; the tank is too narrow for both."),
				*Name, *FormatCm(ClearanceCm)));
			break;
		}
	}
	return Problems.IsEmpty();
}

double AquariaAirPumpLayout::CylinderGapCm(const FAquariaSwimObstacle& Capsule, const FAquariaSwimObstacle& Cylinder)
{
	const FVector Axis = Cylinder.PointB - Cylinder.PointA;
	const double Length = Axis.Size();
	const FVector Run = Capsule.PointB - Capsule.PointA;
	if (!(Length > UE_KINDA_SMALL_NUMBER) || FMath::Abs(FVector::DotProduct(Run, Axis)) > 1e-6 * Length * FMath::Max(Run.Size(), 1.0))
	{
		return AquariaHeaterLayout::CapsuleGapCm(Capsule, Cylinder);
	}
	// The capsule's segment lies in one plane square to the axis, this far along it.
	const FVector Unit = Axis / Length;
	const double Along = FVector::DotProduct(Capsule.PointA - Cylinder.PointA, Unit);
	const double Radial = FMath::PointDistToSegment(Cylinder.PointA + Along * Unit, Capsule.PointA, Capsule.PointB);
	const double Beyond = Along < 0.0 ? -Along : Along > Length ? Along - Length : 0.0;
	const double Distance = Beyond > 0.0
		? FMath::Sqrt(FMath::Square(Beyond) + FMath::Square(FMath::Max(Radial - Cylinder.RadiusCm, 0.0)))
		: Radial - Cylinder.RadiusCm;
	return Distance - Capsule.RadiusCm;
}

bool AquariaAirPumpLayout::IsClearOf(const TArray<FAquariaSwimObstacle>& AirObstacles, const TArray<FAquariaSwimObstacle>& Others)
{
	for (const FAquariaSwimObstacle& Air : AirObstacles)
	{
		for (const FAquariaSwimObstacle& Other : Others)
		{
			if (AquariaHeaterLayout::CapsuleGapCm(Air, Other) < ClearanceCm - AquariaTankFit::ToleranceCm)
			{
				return false;
			}
		}
	}
	return true;
}
