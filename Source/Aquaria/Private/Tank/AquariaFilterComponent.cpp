#include "Tank/AquariaFilterComponent.h"

#include "Data/AquariaFilterModelDefinition.h"
#include "Tank/AquariaTankGeometry.h"

#define LOCTEXT_NAMESPACE "AquariaFilterComponent"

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

	// Internal filter (M14).
	/** Gap between its body and the back glass (its suction cups), cm. */
	constexpr double SuctionGapCm = 0.5;
	/** Gap between an internal filter's or a sponge's body (or a hang-on-back's box) and the right side glass, cm. */
	constexpr double BodyFromSideCm = 2.0;
	/** Its body's top stands this far under the water surface, cm. */
	constexpr double InternalTopBelowSurfaceCm = 2.0;
	/** Its outlet leaves the body this far below the body's top, cm. */
	constexpr double InternalOutletBelowTopCm = 2.0;
	/** Least water between its body's bottom and the substrate, cm. */
	constexpr double BodyAboveSubstrateCm = 2.0;
	/** Its power cable, and how far behind the back glass it runs down, cm. */
	constexpr double CableRadiusCm = 0.3;
	constexpr double CableBehindGlassCm = 2.0;

	// Hang-on-back filter (M14).
	/** Its box's top stands this far above the rim, cm. */
	constexpr double HobAboveRimCm = 2.0;
	/** Its waterfall lip: this far above the rim, reaching this far into the tank over the back glass, its edge this share of the box's width, cm. */
	constexpr double LipAboveRimCm = 1.0;
	constexpr double LipReachCm = 4.0;
	constexpr double LipWidthShare = 0.4;
	constexpr double LipRadiusCm = 0.6;

	// Air-driven sponge filter (M14).
	/** The sponge stands this far in front of the back glass, cm. */
	constexpr double SpongeFromBackCm = 1.0;
	/** The lift tube's top (where the airline goes in) stands this far above the surface, cm. */
	constexpr double TubeAboveSurfaceCm = 1.5;
	/** The elbow sits this far under the surface and points forward this far, cm. */
	constexpr double ElbowBelowSurfaceCm = 1.5;
	constexpr double ElbowLengthCm = 4.0;
	/** Least lift tube between the sponge's top and the elbow, cm. */
	constexpr double MinTubeCm = 3.0;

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

FText FAquariaFilterLayout::GetRunName(EAquariaFilterPartGroup Group) const
{
	switch (Group)
	{
	case EAquariaFilterPartGroup::Intake: return IntakeName.IsEmpty() ? LOCTEXT("CanisterIntake", "the filter's intake pipe") : IntakeName;
	case EAquariaFilterPartGroup::Return: return ReturnName.IsEmpty() ? LOCTEXT("CanisterReturn", "the filter's return pipe and nozzle") : ReturnName;
	default: return LOCTEXT("TheFilter", "the filter");
	}
}

FText FAquariaFilterLayout::GetRunWhere(EAquariaFilterPartGroup Group) const
{
	switch (Group)
	{
	case EAquariaFilterPartGroup::Intake: return IntakeWhere.IsEmpty() ? LOCTEXT("BackRight", "back right") : IntakeWhere;
	case EAquariaFilterPartGroup::Return: return ReturnWhere.IsEmpty() ? LOCTEXT("BackLeft", "back left") : ReturnWhere;
	default: return FText::GetEmpty();
	}
}

namespace AquariaFilterComponentImpl
{
	void AddPart(FAquariaFilterLayout& Layout, EAquariaFilterPartGroup Group, const FVector& Start, const FVector& End, double Radius, EAquariaPartArt Art = EAquariaPartArt::None)
	{
		// Parts of zero length (a run that needs no turn) are left out.
		if (FVector::DistSquared(Start, End) > FMath::Square(1e-3))
		{
			Layout.Parts.Add({ Start, End, Radius, Group, Art });
		}
	}

	void AddObstacle(FAquariaFilterLayout& Layout, EAquariaFilterPartGroup Group, const FVector& Start, const FVector& End, double Radius)
	{
		Layout.Obstacles.Add({ Start, End, Radius });
		Layout.ObstacleGroups.Add(Group);
	}

	/** An internal filter's or a sponge's body: a cylinder inside the footprint, upright. */
	double UprightRadiusCm(const UAquariaFilterModelDefinition& Model)
	{
		return 0.5 * FMath::Min(Model.FootprintCm.X, Model.FootprintCm.Y);
	}

	/** A hang-on-back's box: a cylinder inside the footprint, lying along the back glass. */
	double LyingRadiusCm(const UAquariaFilterModelDefinition& Model)
	{
		return 0.5 * FMath::Min(Model.FootprintCm.X, Model.FootprintCm.Z);
	}

	void AddCanisterLayout(FAquariaFilterLayout& Layout, const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model)
	{
		using namespace AquariaStandLayout;
		const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
		const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
		const double Glass = Geometry.GlassThicknessCm;
		const double FloorZ = Geometry.GetFloorZ();
		const double CanisterRadius = CanisterRadiusCm(Model);
		const double CanisterHeight = Model.FootprintCm.Z;
		const double IntakeRadius = Model.IntakePipeRadiusCm;
		const double OutletRadius = Model.OutletPipeRadiusCm;

		// Canister on the bottom shelf, right side of the stand; a smaller pump head on top.
		// CheckFitsStand checks the same numbers.
		const double CanisterY = CanisterCenterYCm(Geometry, CanisterRadius);
		const double CanisterBottom = FloorZ + ShelfCm;
		const double CanisterTop = CanisterBottom + CanisterHeight;
		Layout.CanisterCenter = FVector(0.0, CanisterY, 0.5 * (CanisterBottom + CanisterTop));
		AddPart(Layout, EAquariaFilterPartGroup::Canister, FVector(0.0, CanisterY, CanisterBottom), FVector(0.0, CanisterY, CanisterTop), CanisterRadius, EAquariaPartArt::CanisterBody);
		AddPart(Layout, EAquariaFilterPartGroup::Canister, FVector(0.0, CanisterY, CanisterTop), FVector(0.0, CanisterY, CanisterTop + PumpHeadCm), PumpHeadRadiusShare * CanisterRadius, EAquariaPartArt::CanisterHead);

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
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, StrainerBottom), FVector(IntakeX, IntakeY, StrainerTop), IntakeRadius, EAquariaPartArt::Strainer);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, StrainerTop), FVector(IntakeX, IntakeY, RimZ), PipeRadiusShare * IntakeRadius);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, RimZ), FVector(BehindX, IntakeY, RimZ), HoseRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(BehindX, IntakeY, RimZ), FVector(BehindX, IntakeY, HoseZ), HoseRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(BehindX, IntakeY, HoseZ), FVector(BehindX, CanisterY, HoseZ), HoseRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(BehindX, CanisterY, HoseZ), FVector(0.0, CanisterY, HoseZ), HoseRadiusCm);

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
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(OutletX, OutletY, NozzleZ), FVector(OutletX - NozzleLengthCm, OutletY, NozzleZ), NozzleRadiusShare * OutletRadius);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(OutletX, OutletY, NozzleZ), FVector(OutletX, OutletY, RimZ), PipeRadiusShare * OutletRadius);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(OutletX, OutletY, RimZ), FVector(ReturnHoseX, OutletY, RimZ), HoseRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(ReturnHoseX, OutletY, RimZ), FVector(ReturnHoseX, OutletY, HoseZ), HoseRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(ReturnHoseX, OutletY, HoseZ), FVector(ReturnHoseX, ReturnHoseY, HoseZ), HoseRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(ReturnHoseX, ReturnHoseY, HoseZ), FVector(0.0, ReturnHoseY, HoseZ), HoseRadiusCm);

		// In-water obstacles use the full intake radius over the whole pipe (conservative).
		const double AboveSurface = Geometry.WaterLevelCm + 5.0;
		Layout.Obstacles.Add({ FVector(IntakeX, IntakeY, StrainerBottom), FVector(IntakeX, IntakeY, AboveSurface), IntakeRadius });
		Layout.Obstacles.Add({ FVector(OutletX, OutletY, NozzleZ), FVector(OutletX, OutletY, AboveSurface), OutletRadius });
		Layout.Obstacles.Add({ FVector(OutletX, OutletY, NozzleZ), FVector(OutletX - NozzleLengthCm, OutletY, NozzleZ), OutletRadius });
		Layout.ObstacleGroups = { EAquariaFilterPartGroup::Intake, EAquariaFilterPartGroup::Return, EAquariaFilterPartGroup::Return };
		Layout.IntakeName = LOCTEXT("CanisterIntake", "the filter's intake pipe");
		Layout.IntakeWhere = LOCTEXT("BackRight", "back right");
		Layout.ReturnName = LOCTEXT("CanisterReturn", "the filter's return pipe and nozzle");
		Layout.ReturnWhere = LOCTEXT("BackLeft", "back left");
	}

	/**
	 * Internal filter (M14): its body against the back glass at the back right, its top just under
	 * the surface; the outlet leaves the front of the body near its top and points forward; the
	 * power cable climbs the back glass, goes over the rim and down behind the tank.
	 */
	void AddInternalLayout(FAquariaFilterLayout& Layout, const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model)
	{
		const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
		const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
		const double Radius = UprightRadiusCm(Model);
		const double X = HalfDepth - SuctionGapCm - Radius;
		const double Y = HalfWidth - BodyFromSideCm - Radius;
		const double Top = Geometry.WaterLevelCm - InternalTopBelowSurfaceCm;
		const double Bottom = Top - Model.FootprintCm.Z;
		const double OutletZ = Top - InternalOutletBelowTopCm;
		const double OutletRadius = NozzleRadiusShare * Model.OutletPipeRadiusCm;
		const FVector OutletStart(X - Radius, Y, OutletZ);
		const FVector OutletEnd(X - Radius - NozzleLengthCm, Y, OutletZ);
		Layout.CanisterCenter = FVector(X, Y, 0.5 * (Top + Bottom));
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(X, Y, Bottom), FVector(X, Y, Top), Radius, EAquariaPartArt::InternalBody);
		AddPart(Layout, EAquariaFilterPartGroup::Return, OutletStart, OutletEnd, OutletRadius);

		const double CableX = HalfDepth - CableRadiusCm;
		const double RimZ = Geometry.InteriorHeightCm + PipeAboveRimCm;
		const double BehindX = HalfDepth + Geometry.GlassThicknessCm + CableBehindGlassCm;
		const double DownZ = Geometry.GetFloorZ() + AquariaStandLayout::ShelfCm;
		AddPart(Layout, EAquariaFilterPartGroup::Cable, FVector(X, Y, Top), FVector(CableX, Y, Top), CableRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Cable, FVector(CableX, Y, Top), FVector(CableX, Y, RimZ), CableRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Cable, FVector(CableX, Y, RimZ), FVector(BehindX, Y, RimZ), CableRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Cable, FVector(BehindX, Y, RimZ), FVector(BehindX, Y, DownZ), CableRadiusCm);

		// Fish swim around the body and the outlet (with the model's outlet radius, as the canister's nozzle).
		AddObstacle(Layout, EAquariaFilterPartGroup::Intake, FVector(X, Y, Bottom), FVector(X, Y, Top), Radius);
		AddObstacle(Layout, EAquariaFilterPartGroup::Return, OutletStart, OutletEnd, Model.OutletPipeRadiusCm);
		Layout.IntakeName = LOCTEXT("InternalIntake", "the internal filter");
		Layout.IntakeWhere = LOCTEXT("BackRight", "back right");
		Layout.ReturnName = LOCTEXT("InternalReturn", "the internal filter's outlet");
		Layout.ReturnWhere = LOCTEXT("BackRight", "back right");
	}

	/**
	 * Hang-on-back filter (M14): its box lies along the back glass behind the tank at the right,
	 * hanging on the rim with its top a little above it; its intake tube goes over the rim and down
	 * to a strainer near the substrate (as a canister's intake), and its waterfall lip reaches back
	 * over the rim above the water, at the box's left.
	 */
	void AddHangOnBackLayout(FAquariaFilterLayout& Layout, const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model)
	{
		const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
		const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
		const double Glass = Geometry.GlassThicknessCm;
		const double Radius = LyingRadiusCm(Model);
		const double BoxX = HalfDepth + Glass + Radius;
		const double BoxTop = Geometry.InteriorHeightCm + HobAboveRimCm;
		const double BoxZ = BoxTop - Radius;
		const double Right = HalfWidth - BodyFromSideCm;
		const double Left = Right - Model.FootprintCm.Y;
		Layout.CanisterCenter = FVector(BoxX, 0.5 * (Left + Right), BoxZ);
		AddPart(Layout, EAquariaFilterPartGroup::HangOnBody, FVector(BoxX, Left, BoxZ), FVector(BoxX, Right, BoxZ), Radius, EAquariaPartArt::HangOnBox);

		// Intake tube: strainer near the substrate, tube up and over the rim, down into the box.
		const double IntakeRadius = Model.IntakePipeRadiusCm;
		const double IntakeX = HalfDepth - 2.0 - IntakeRadius;
		const double IntakeY = Right - 0.25 * Model.FootprintCm.Y;
		const double StrainerBottom = Geometry.SubstrateDepthCm + IntakeAboveSubstrateCm;
		const double StrainerTop = StrainerBottom + StrainerLengthCm;
		const double RimZ = Geometry.InteriorHeightCm + PipeAboveRimCm;
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, StrainerBottom), FVector(IntakeX, IntakeY, StrainerTop), IntakeRadius, EAquariaPartArt::Strainer);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, StrainerTop), FVector(IntakeX, IntakeY, RimZ), PipeRadiusShare * IntakeRadius);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, RimZ), FVector(BoxX, IntakeY, RimZ), PipeRadiusShare * IntakeRadius);
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(BoxX, IntakeY, RimZ), FVector(BoxX, IntakeY, BoxTop), PipeRadiusShare * IntakeRadius);

		// Waterfall: a lip from the box over the back glass, its edge across the tank above the water.
		const double LipY = Left + 0.3 * Model.FootprintCm.Y;
		const double LipZ = Geometry.InteriorHeightCm + LipAboveRimCm;
		const double EdgeX = HalfDepth - LipReachCm;
		const double HalfEdge = 0.5 * LipWidthShare * Model.FootprintCm.Y;
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(BoxX, LipY, LipZ), FVector(EdgeX, LipY, LipZ), LipRadiusCm);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(EdgeX, LipY - HalfEdge, LipZ), FVector(EdgeX, LipY + HalfEdge, LipZ), LipRadiusCm);

		// In the water: only the intake tube (the lip is above it). The full intake radius over the whole tube (conservative).
		AddObstacle(Layout, EAquariaFilterPartGroup::Intake, FVector(IntakeX, IntakeY, StrainerBottom), FVector(IntakeX, IntakeY, Geometry.WaterLevelCm + 5.0), IntakeRadius);
		Layout.IntakeName = LOCTEXT("HangOnBackIntake", "the filter's intake tube");
		Layout.IntakeWhere = LOCTEXT("BackRight", "back right");
		Layout.ReturnName = LOCTEXT("HangOnBackReturn", "the filter's waterfall");
		Layout.ReturnWhere = LOCTEXT("BackRight", "back right");
	}

	/**
	 * Air-driven sponge filter (M14): the sponge stands on the substrate at the back right, its lift
	 * tube rising from its top to just above the surface, where the air pump's airline goes in; an
	 * elbow just under the surface points the lifted water forward.
	 */
	void AddSpongeLayout(FAquariaFilterLayout& Layout, const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model)
	{
		const double HalfDepth = 0.5 * Geometry.InteriorDepthCm;
		const double HalfWidth = 0.5 * Geometry.InteriorWidthCm;
		const double Radius = UprightRadiusCm(Model);
		const double X = HalfDepth - SpongeFromBackCm - Radius;
		const double Y = HalfWidth - BodyFromSideCm - Radius;
		const double Bottom = Geometry.SubstrateDepthCm;
		const double Top = Bottom + Model.FootprintCm.Z;
		const double TubeRadius = Model.OutletPipeRadiusCm;
		const double TubeTop = Geometry.WaterLevelCm + TubeAboveSurfaceCm;
		const double ElbowZ = Geometry.WaterLevelCm - ElbowBelowSurfaceCm;
		const FVector ElbowEnd(X - ElbowLengthCm, Y, ElbowZ);
		Layout.CanisterCenter = FVector(X, Y, 0.5 * (Top + Bottom));
		AddPart(Layout, EAquariaFilterPartGroup::Intake, FVector(X, Y, Bottom), FVector(X, Y, Top), Radius, EAquariaPartArt::Sponge);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(X, Y, Top), FVector(X, Y, TubeTop), TubeRadius);
		AddPart(Layout, EAquariaFilterPartGroup::Return, FVector(X, Y, ElbowZ), ElbowEnd, NozzleRadiusShare * TubeRadius);
		Layout.bTakesAir = true;
		Layout.AirInlet = FVector(X, Y, TubeTop);

		AddObstacle(Layout, EAquariaFilterPartGroup::Intake, FVector(X, Y, Bottom), FVector(X, Y, Top), Radius);
		AddObstacle(Layout, EAquariaFilterPartGroup::Return, FVector(X, Y, Top), FVector(X, Y, Geometry.WaterLevelCm + 5.0), TubeRadius);
		AddObstacle(Layout, EAquariaFilterPartGroup::Return, FVector(X, Y, ElbowZ), ElbowEnd, TubeRadius);
		Layout.IntakeName = LOCTEXT("SpongeIntake", "the sponge filter");
		Layout.IntakeWhere = LOCTEXT("BackRight", "back right");
		Layout.ReturnName = LOCTEXT("SpongeReturn", "the sponge filter's lift tube");
		Layout.ReturnWhere = LOCTEXT("BackRight", "back right");
	}

	/** Appends a message when the tank's inside size on one axis is short of Needed. */
	void CheckSize(const TCHAR* What, double Have, double Needed, const FString& Detail, const FString& Name, TArray<FString>& OutErrors)
	{
		using AquariaTankFit::FormatCm;
		using AquariaTankFit::RoundUpForMessage;
		if (!(Have >= Needed - AquariaTankFit::ToleranceCm))
		{
			OutErrors.Add(FString::Printf(TEXT("Filter %s %s needs a tank at least %s cm %s inside; the tank is %s cm %s."),
				*Name, *Detail, *FormatCm(RoundUpForMessage(Needed)), What, *FormatCm(Have), What));
		}
	}
}

bool UAquariaFilterComponent::HasLayout(const UAquariaFilterModelDefinition* Model)
{
	if (!Model)
	{
		return false;
	}
	switch (Model->FilterType)
	{
	case EAquariaFilterType::Canister:
	case EAquariaFilterType::HangOnBack:
	case EAquariaFilterType::Internal:
	case EAquariaFilterType::Sponge:
		return true;
	default:
		return false;
	}
}

bool UAquariaFilterComponent::IsCanister(const UAquariaFilterModelDefinition* Model)
{
	return Model && Model->FilterType == EAquariaFilterType::Canister;
}

FAquariaFilterLayout UAquariaFilterComponent::ComputeLayout(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition* Model)
{
	using namespace AquariaFilterComponentImpl;

	FAquariaFilterLayout Layout;
	if (!HasLayout(Model))
	{
		return Layout;
	}
	switch (Model->FilterType)
	{
	case EAquariaFilterType::HangOnBack: AddHangOnBackLayout(Layout, Geometry, *Model); break;
	case EAquariaFilterType::Internal:   AddInternalLayout(Layout, Geometry, *Model); break;
	case EAquariaFilterType::Sponge:     AddSpongeLayout(Layout, Geometry, *Model); break;
	default:                             AddCanisterLayout(Layout, Geometry, *Model); break;
	}
	return Layout;
}

double UAquariaFilterComponent::GetMinWaterDepthCm(const UAquariaFilterModelDefinition& Model)
{
	using namespace AquariaFilterComponentImpl;
	switch (Model.FilterType)
	{
	case EAquariaFilterType::Canister:
	case EAquariaFilterType::HangOnBack: return IntakeAboveSubstrateCm + StrainerLengthCm + StrainerCoverCm;
	case EAquariaFilterType::Internal:   return BodyAboveSubstrateCm + Model.FootprintCm.Z + InternalTopBelowSurfaceCm;
	case EAquariaFilterType::Sponge:     return Model.FootprintCm.Z + MinTubeCm + ElbowBelowSurfaceCm;
	default:                             return 0.0;
	}
}

bool UAquariaFilterComponent::CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors)
{
	using namespace AquariaFilterComponentImpl;
	using AquariaTankFit::FormatCm;
	using AquariaTankFit::RoundUpForMessage;

	const int32 ErrorsBefore = OutErrors.Num();
	if (IsCanister(&Model))
	{
		CheckCanisterSize(Model, OutErrors);
		CheckFitsStand(Geometry, Model, OutErrors);
		CheckPipesFit(Geometry, Model, OutErrors);
		return OutErrors.Num() == ErrorsBefore;
	}
	if (!HasLayout(&Model))
	{
		return true;
	}
	const FString Name = Model.GetName();
	const double MinDepth = GetMinWaterDepthCm(Model);
	const double WaterDepth = Geometry.WaterLevelCm - Geometry.SubstrateDepthCm;
	if (!(WaterDepth >= MinDepth - AquariaTankFit::ToleranceCm))
	{
		const TCHAR* Why = Model.FilterType == EAquariaFilterType::HangOnBack ? TEXT("to cover its intake strainer")
			: Model.FilterType == EAquariaFilterType::Internal ? TEXT("to stand under the surface clear of the substrate")
			: TEXT("for its sponge and a lift tube up to the surface");
		OutErrors.Add(FString::Printf(TEXT("Filter %s needs at least %s cm of water above the substrate %s; the tank has %s cm."),
			*Name, *FormatCm(RoundUpForMessage(MinDepth)), Why, *FormatCm(WaterDepth)));
	}
	switch (Model.FilterType)
	{
	case EAquariaFilterType::HangOnBack:
	{
		// The box hangs on the right half of the back rim (the heater's cable runs down the left).
		const double BoxWidth = Model.FootprintCm.Y;
		CheckSize(TEXT("wide"), Geometry.InteriorWidthCm, 2.0 * (BoxWidth + BodyFromSideCm),
			FString::Printf(TEXT("(a box %s cm wide on the right half of the back rim)"), *FormatCm(BoxWidth)), Name, OutErrors);
		CheckSize(TEXT("tall"), Geometry.InteriorHeightCm, 2.0 * LyingRadiusCm(Model) - HobAboveRimCm,
			FString::Printf(TEXT("(a box %s cm tall hanging on the rim)"), *FormatCm(2.0 * LyingRadiusCm(Model))), Name, OutErrors);
		break;
	}
	case EAquariaFilterType::Internal:
	{
		const double Across = 2.0 * UprightRadiusCm(Model);
		CheckSize(TEXT("wide"), Geometry.InteriorWidthCm, 2.0 * (Across + BodyFromSideCm),
			FString::Printf(TEXT("(%s cm across, at the back right)"), *FormatCm(Across)), Name, OutErrors);
		CheckSize(TEXT("deep"), Geometry.InteriorDepthCm, Across + SuctionGapCm + NozzleLengthCm + 1.0,
			FString::Printf(TEXT("(%s cm across, with its outlet pointing %s cm forward)"), *FormatCm(Across), *FormatCm(NozzleLengthCm)), Name, OutErrors);
		break;
	}
	case EAquariaFilterType::Sponge:
	{
		const double Across = 2.0 * UprightRadiusCm(Model);
		CheckSize(TEXT("wide"), Geometry.InteriorWidthCm, 2.0 * (Across + BodyFromSideCm),
			FString::Printf(TEXT("(a sponge %s cm across, at the back right)"), *FormatCm(Across)), Name, OutErrors);
		CheckSize(TEXT("deep"), Geometry.InteriorDepthCm, FMath::Max(Across, 0.5 * Across + ElbowLengthCm) + SpongeFromBackCm + 1.0,
			FString::Printf(TEXT("(a sponge %s cm across, with its elbow pointing %s cm forward)"), *FormatCm(Across), *FormatCm(ElbowLengthCm)), Name, OutErrors);
		break;
	}
	default:
		break;
	}
	return OutErrors.Num() == ErrorsBefore;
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

	if (!IsCanister(&Model))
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

	if (!IsCanister(&Model))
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

	if (!IsCanister(&Model))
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
	return IsCanister(&Model) ? IntakeAboveSubstrateCm + StrainerLengthCm + StrainerCoverCm : 0.0;
}

bool UAquariaFilterComponent::CheckPipesFit(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors)
{
	using namespace AquariaFilterComponentImpl;
	using AquariaTankFit::FormatCm;
	using AquariaTankFit::RoundUpForMessage;

	if (!IsCanister(&Model))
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

#undef LOCTEXT_NAMESPACE
