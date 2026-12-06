#include "Tank/AquariaFilterComponent.h"

#include "Data/AquariaFilterModelDefinition.h"
#include "Tank/AquariaTankGeometry.h"

namespace AquariaFilterComponentImpl
{
	constexpr double MeshSizeCm = 100.0;
	constexpr double HoseRadiusCm = 0.8;
	/** Hoses run this far behind the back glass, cm. */
	constexpr double HoseBehindGlassCm = 3.0;
	/** Pipes rise this far above the tank's rim before bending over it, cm. */
	constexpr double PipeAboveRimCm = 3.0;
	/** Gap between the intake strainer and the substrate, cm. */
	constexpr double IntakeAboveSubstrateCm = 6.0;
	constexpr double StrainerLengthCm = 12.0;
	/** The strainer stays at least this far under the water surface, cm (see CheckPipesFit). */
	constexpr double StrainerCoverCm = 2.0;
	/** The return nozzle sits this far below the water surface and points forward this far, cm. */
	constexpr double OutletBelowSurfaceCm = 8.0;
	constexpr double NozzleLengthCm = 6.0;
	/** Distance of the pipes from the side glass, cm. */
	constexpr double PipeFromSideCm = 8.0;
	/** Drawn radii as shares of the model's pipe radius: the pipe above the strainer or nozzle, the nozzle. */
	constexpr double PipeRadiusShare = 0.6;
	constexpr double NozzleRadiusShare = 0.8;
	constexpr double PumpHeadRadiusShare = 0.75;
	/** Smallest gap kept between the intake and the return runs, cm. */
	constexpr double RunGapCm = 0.5;
	/** The return hose enters the pump head at most this far beside the intake hose, cm. */
	constexpr double MaxReturnHoseOffsetCm = 4.0;

	/** The canister is drawn as a cylinder inside the footprint. */
	double CanisterRadiusCm(const UAquariaFilterModelDefinition& Model)
	{
		return 0.5 * FMath::Min(Model.FootprintCm.X, Model.FootprintCm.Y);
	}

	/** Centre of the canister across the tank (local Y): right side of the stand. */
	double CanisterCenterYCm(const FAquariaTankGeometry& Geometry, double CanisterRadius)
	{
		return 0.5 * Geometry.InteriorWidthCm - CanisterRadius - AquariaStandLayout::CanisterInsetFromRightCm;
	}

	/**
	 * How far across the tank the return hose enters the pump head beside the intake hose (which
	 * enters at its centre): as far out as the head allows, at most MaxReturnHoseOffsetCm, and
	 * never closer than a hose's width and a gap. Every canister CheckCanisterSize accepts has room
	 * for that inside its head; a narrower one (which validation rejects) is drawn with the return
	 * hose sticking out of the head.
	 */
	double ReturnHoseOffsetCm(double CanisterRadius)
	{
		return FMath::Clamp(PumpHeadRadiusShare * CanisterRadius - HoseRadiusCm, 2.0 * HoseRadiusCm + RunGapCm, MaxReturnHoseOffsetCm);
	}

	// The canister stands CanisterInsetFromRightCm in from the tank's right side, which is further
	// in than the cabinet's right panel reaches, so only its left edge can hit a panel.
	static_assert(AquariaStandLayout::CanisterInsetFromRightCm >= AquariaStandLayout::SidePanelCm, "CheckFitsStand checks only the canister's left edge");
}

FTransform FAquariaFilterPart::ToCylinderTransform() const
{
	using namespace AquariaFilterComponentImpl;
	const FVector Axis = End - Start;
	const double Length = Axis.Size();
	const FQuat Rotation = Length > UE_KINDA_SMALL_NUMBER ? FQuat::FindBetweenNormals(FVector::UpVector, Axis / Length) : FQuat::Identity;
	return FTransform(Rotation, 0.5 * (Start + End), FVector(2.0 * RadiusCm, 2.0 * RadiusCm, FMath::Max(Length, 0.01)) / MeshSizeCm);
}

bool UAquariaFilterComponent::HasLayout(const UAquariaFilterModelDefinition* Model)
{
	return Model && Model->FilterType == EAquariaFilterType::Canister;
}

FAquariaFilterLayout UAquariaFilterComponent::ComputeLayout(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition* Model)
{
	using namespace AquariaFilterComponentImpl;
	using namespace AquariaStandLayout;

	FAquariaFilterLayout Layout;
	if (!HasLayout(Model))
	{
		return Layout;
	}

	const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
	const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
	const double Glass = Geometry.GlassThicknessCm;
	const double FloorZ = Geometry.GetFloorZ();
	const double CanisterRadius = CanisterRadiusCm(*Model);
	const double CanisterHeight = Model->FootprintCm.Z;
	const double IntakeRadius = Model->IntakePipeRadiusCm;
	const double OutletRadius = Model->OutletPipeRadiusCm;

	// Parts of zero length (a run that needs no turn) are left out.
	auto AddPart = [&Layout](EAquariaFilterPartGroup Group, const FVector& Start, const FVector& End, double Radius)
	{
		if (FVector::DistSquared(Start, End) > FMath::Square(1e-3))
		{
			Layout.Parts.Add({ Start, End, Radius, Group });
		}
	};

	// Canister on the bottom shelf, right side of the stand; a smaller pump head on top.
	// CheckFitsStand checks the same numbers.
	const double CanisterY = CanisterCenterYCm(Geometry, CanisterRadius);
	const double CanisterBottom = FloorZ + ShelfCm;
	const double CanisterTop = CanisterBottom + CanisterHeight;
	Layout.CanisterCenter = FVector(0.0, CanisterY, 0.5 * (CanisterBottom + CanisterTop));
	AddPart(EAquariaFilterPartGroup::Canister, FVector(0.0, CanisterY, CanisterBottom), FVector(0.0, CanisterY, CanisterTop), CanisterRadius);
	AddPart(EAquariaFilterPartGroup::Canister, FVector(0.0, CanisterY, CanisterTop), FVector(0.0, CanisterY, CanisterTop + PumpHeadCm), PumpHeadRadiusShare * CanisterRadius);

	const double HoseZ = CanisterTop + HoseAboveCanisterCm;
	const double BehindX = HalfDepth + Glass + HoseBehindGlassCm;
	const double RimZ = Geometry.InteriorHeightCm + PipeAboveRimCm;

	// Intake: strainer near the substrate at the back right, pipe up and over the rim, hose down
	// behind the tank, along it to the canister and forward into the pump head (at its centre).
	// The pipes stand a fixed distance from the side glass whatever the canister's size, so the
	// intake and return runs stay apart (CheckPipesFit checks the tank is wide enough, and the water
	// deep enough to cover the strainer).
	const double IntakeX = HalfDepth - 2.0 - IntakeRadius;
	const double IntakeY = HalfWidth - PipeFromSideCm;
	const double StrainerBottom = Geometry.SubstrateDepthCm + IntakeAboveSubstrateCm;
	const double StrainerTop = StrainerBottom + StrainerLengthCm;
	AddPart(EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, StrainerBottom), FVector(IntakeX, IntakeY, StrainerTop), IntakeRadius);
	AddPart(EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, StrainerTop), FVector(IntakeX, IntakeY, RimZ), PipeRadiusShare * IntakeRadius);
	AddPart(EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, RimZ), FVector(BehindX, IntakeY, RimZ), HoseRadiusCm);
	AddPart(EAquariaFilterPartGroup::Intake, FVector(BehindX, IntakeY, RimZ), FVector(BehindX, IntakeY, HoseZ), HoseRadiusCm);
	AddPart(EAquariaFilterPartGroup::Intake, FVector(BehindX, IntakeY, HoseZ), FVector(BehindX, CanisterY, HoseZ), HoseRadiusCm);
	AddPart(EAquariaFilterPartGroup::Intake, FVector(BehindX, CanisterY, HoseZ), FVector(0.0, CanisterY, HoseZ), HoseRadiusCm);

	// Return: nozzle below the surface at the back left pointing forward, pipe up and over the
	// rim, hose down behind the tank (further back than the intake hose), along it to the
	// canister and forward into the pump head beside the intake hose, on the side away from the
	// intake hose's run along the back (so the two never cross). The intake pipe stands
	// R - 2 cm right of the canister's centre (R: the canister's radius), so for every canister
	// CheckCanisterSize accepts the intake hose comes in from the right and the return hose
	// enters on the left.
	const double OutletX = HalfDepth - 2.0 - OutletRadius;
	const double OutletY = -HalfWidth + PipeFromSideCm;
	const double NozzleZ = Geometry.WaterLevelCm - OutletBelowSurfaceCm;
	const double ReturnHoseX = BehindX + 2.0 * HoseRadiusCm + 1.0;
	const double ReturnHoseY = CanisterY - ReturnHoseOffsetCm(CanisterRadius);
	AddPart(EAquariaFilterPartGroup::Return, FVector(OutletX, OutletY, NozzleZ), FVector(OutletX - NozzleLengthCm, OutletY, NozzleZ), NozzleRadiusShare * OutletRadius);
	AddPart(EAquariaFilterPartGroup::Return, FVector(OutletX, OutletY, NozzleZ), FVector(OutletX, OutletY, RimZ), PipeRadiusShare * OutletRadius);
	AddPart(EAquariaFilterPartGroup::Return, FVector(OutletX, OutletY, RimZ), FVector(ReturnHoseX, OutletY, RimZ), HoseRadiusCm);
	AddPart(EAquariaFilterPartGroup::Return, FVector(ReturnHoseX, OutletY, RimZ), FVector(ReturnHoseX, OutletY, HoseZ), HoseRadiusCm);
	AddPart(EAquariaFilterPartGroup::Return, FVector(ReturnHoseX, OutletY, HoseZ), FVector(ReturnHoseX, ReturnHoseY, HoseZ), HoseRadiusCm);
	AddPart(EAquariaFilterPartGroup::Return, FVector(ReturnHoseX, ReturnHoseY, HoseZ), FVector(0.0, ReturnHoseY, HoseZ), HoseRadiusCm);

	// In-water obstacles use the full intake radius over the whole pipe (conservative).
	const double AboveSurface = Geometry.WaterLevelCm + 5.0;
	Layout.Obstacles.Add({ FVector(IntakeX, IntakeY, StrainerBottom), FVector(IntakeX, IntakeY, AboveSurface), IntakeRadius });
	Layout.Obstacles.Add({ FVector(OutletX, OutletY, NozzleZ), FVector(OutletX, OutletY, AboveSurface), OutletRadius });
	Layout.Obstacles.Add({ FVector(OutletX, OutletY, NozzleZ), FVector(OutletX - NozzleLengthCm, OutletY, NozzleZ), OutletRadius });
	Layout.ObstacleGroups = { EAquariaFilterPartGroup::Intake, EAquariaFilterPartGroup::Return, EAquariaFilterPartGroup::Return };
	return Layout;
}

double UAquariaFilterComponent::GetMinCanisterAcrossCm()
{
	using namespace AquariaFilterComponentImpl;
	// The return hose's centre must stand a hose's width and a gap from the intake hose's centre
	// (2 * HoseRadiusCm + RunGapCm), and its outer edge (one more hose radius) inside the pump head.
	return 2.0 * (3.0 * HoseRadiusCm + RunGapCm) / PumpHeadRadiusShare;
}

bool UAquariaFilterComponent::CheckCanisterSize(const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors)
{
	using namespace AquariaFilterComponentImpl;
	using AquariaTankFit::FormatCm;
	using AquariaTankFit::RoundUpForMessage;

	if (!HasLayout(&Model))
	{
		return true;
	}
	const double Across = 2.0 * CanisterRadiusCm(Model);
	const double MinAcross = GetMinCanisterAcrossCm();
	if (!(Across >= MinAcross - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Filter %s's canister is %s cm across; it needs to be at least %s cm across for its pump head to take the intake and return hoses side by side."),
			*Model.GetName(), *FormatCm(Across), *FormatCm(RoundUpForMessage(MinAcross))));
		return false;
	}
	return true;
}

bool UAquariaFilterComponent::CheckFitsStand(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors)
{
	using namespace AquariaFilterComponentImpl;
	using namespace AquariaStandLayout;
	using AquariaTankFit::FormatCm;
	using AquariaTankFit::RoundUpForMessage;

	if (!HasLayout(&Model))
	{
		return true;
	}
	const int32 ErrorsBefore = OutErrors.Num();
	const FString Name = Model.GetName();
	const double Radius = CanisterRadiusCm(Model);

	// Shelf, canister body and pump head stack up under the top board.
	const double NeededHeight = ShelfCm + Model.FootprintCm.Z + PumpHeadCm + TopBoardCm;
	if (!(Geometry.StandHeightCm >= NeededHeight - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Filter %s needs a stand at least %s cm tall (shelf %s + canister %s + pump head %s + top board %s cm); the stand is %s cm."),
			*Name, *FormatCm(RoundUpForMessage(NeededHeight)), *FormatCm(ShelfCm), *FormatCm(Model.FootprintCm.Z), *FormatCm(PumpHeadCm), *FormatCm(TopBoardCm), *FormatCm(Geometry.StandHeightCm)));
	}

	// The canister stands at X = 0; the back panel is the tighter side (the front is open). The
	// cabinet reaches from the centre to the back panel: D / 2 + G - BackPanelCm, which must be at
	// least the canister's radius.
	const double NeededDepth = 2.0 * Radius - 2.0 * Geometry.GlassThicknessCm + 2.0 * BackPanelCm;
	if (!(Geometry.InteriorDepthCm >= NeededDepth - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Filter %s's canister (%s cm across) needs a tank at least %s cm deep inside to fit in front of the stand's back panel; the tank is %s cm deep."),
			*Name, *FormatCm(2.0 * Radius), *FormatCm(RoundUpForMessage(NeededDepth)), *FormatCm(Geometry.InteriorDepthCm)));
	}

	// Across the tank it stands CanisterInsetFromRightCm in from the right side, so its left edge
	// (W / 2 - CanisterInsetFromRightCm - 2R) must clear the left panel (-(W / 2 + G - SidePanelCm)).
	const double NeededWidth = 2.0 * Radius + CanisterInsetFromRightCm + SidePanelCm - Geometry.GlassThicknessCm;
	if (!(Geometry.InteriorWidthCm >= NeededWidth - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Filter %s's canister (%s cm across) needs a tank at least %s cm wide inside to fit between the stand's side panels (it stands %s cm in from the tank's right side); the tank is %s cm wide."),
			*Name, *FormatCm(2.0 * Radius), *FormatCm(RoundUpForMessage(NeededWidth)), *FormatCm(CanisterInsetFromRightCm), *FormatCm(Geometry.InteriorWidthCm)));
	}
	return OutErrors.Num() == ErrorsBefore;
}

double UAquariaFilterComponent::GetMinTankWidthForPipesCm(const UAquariaFilterModelDefinition& Model)
{
	using namespace AquariaFilterComponentImpl;

	if (!HasLayout(&Model))
	{
		return 0.0;
	}
	// The intake run stands PipeFromSideCm from the right glass and the return run as far from the
	// left one. Across the gap, the closest pairs are the strainer and the return nozzle (taken as
	// level with each other, which is conservative), and each pipe or hose where they bend over
	// the rim. The strainer stays under water (GetMinWaterDepthForPipesCm), at least 5 cm below the
	// hoses over the rim. The hoses behind the tank and into the pump head never cross (see
	// ComputeLayout).
	const double IntakeRadius = FMath::Max(Model.IntakePipeRadiusCm, 0.0);
	const double OutletRadius = FMath::Max(Model.OutletPipeRadiusCm, 0.0);
	const double InWater = IntakeRadius + NozzleRadiusShare * OutletRadius;
	const double OverRim = FMath::Max(PipeRadiusShare * FMath::Max(IntakeRadius, OutletRadius) + HoseRadiusCm, 2.0 * HoseRadiusCm);
	return 2.0 * PipeFromSideCm + FMath::Max(InWater, OverRim) + RunGapCm;
}

double UAquariaFilterComponent::GetMinWaterDepthForPipesCm(const UAquariaFilterModelDefinition& Model)
{
	using namespace AquariaFilterComponentImpl;
	return HasLayout(&Model) ? IntakeAboveSubstrateCm + StrainerLengthCm + StrainerCoverCm : 0.0;
}

bool UAquariaFilterComponent::CheckPipesFit(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors)
{
	using namespace AquariaFilterComponentImpl;
	using AquariaTankFit::FormatCm;
	using AquariaTankFit::RoundUpForMessage;

	if (!HasLayout(&Model))
	{
		return true;
	}
	const int32 ErrorsBefore = OutErrors.Num();
	const double MinWidth = GetMinTankWidthForPipesCm(Model);
	if (!(Geometry.InteriorWidthCm >= MinWidth - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Filter %s needs a tank at least %s cm wide inside for its intake and return pipes (radius %s and %s cm; a simple rule that keeps them at least %s cm apart at any water level); the tank is %s cm wide."),
			*Model.GetName(), *FormatCm(RoundUpForMessage(MinWidth)), *FormatCm(Model.IntakePipeRadiusCm), *FormatCm(Model.OutletPipeRadiusCm), *FormatCm(RunGapCm), *FormatCm(Geometry.InteriorWidthCm)));
	}
	const double MinDepth = GetMinWaterDepthForPipesCm(Model);
	const double WaterDepth = Geometry.WaterLevelCm - Geometry.SubstrateDepthCm;
	if (!(WaterDepth >= MinDepth - AquariaTankFit::ToleranceCm))
	{
		OutErrors.Add(FString::Printf(TEXT("Filter %s's intake strainer (%s cm above the substrate, %s cm long) needs at least %s cm of water above the substrate; the tank has %s cm."),
			*Model.GetName(), *FormatCm(IntakeAboveSubstrateCm), *FormatCm(StrainerLengthCm), *FormatCm(RoundUpForMessage(MinDepth)), *FormatCm(WaterDepth)));
	}
	return OutErrors.Num() == ErrorsBefore;
}
