#include "Scape/AquariaScapePlacement.h"

#include "Data/AquariaScapeItemDefinition.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"
#include "UI/AquariaUIFormat.h"

#define LOCTEXT_NAMESPACE "AquariaScapePlacement"

namespace AquariaScapePlacementImpl
{
	/** Scales this close to a limit count as within it. */
	constexpr double ScaleTolerance = 1e-6;

	FVector UnitAxis(int32 Axis)
	{
		return Axis == 0 ? FVector::ForwardVector : (Axis == 1 ? FVector::RightVector : FVector::UpVector);
	}

	/** Axis indices (0 X, 1 Y, 2 Z) from the longest side to the shortest; ties keep X, Y, Z order. */
	void SortAxes(const FVector& Size, int32 (&OutAxes)[3])
	{
		OutAxes[0] = 0;
		OutAxes[1] = 1;
		OutAxes[2] = 2;
		auto Longer = [&Size](int32 A, int32 B) { return Size[A] > Size[B] || (Size[A] == Size[B] && A < B); };
		for (int32 I = 1; I < 3; ++I)
		{
			for (int32 J = I; J > 0 && Longer(OutAxes[J], OutAxes[J - 1]); --J)
			{
				Swap(OutAxes[J], OutAxes[J - 1]);
			}
		}
	}

	FQuat YawRotation(double YawDeg)
	{
		return FQuat(FVector::UpVector, FMath::DegreesToRadians(YawDeg));
	}

	/** Space between two capsules' surfaces, cm (negative when they intersect). */
	double CapsuleGapCm(const FAquariaSwimObstacle& A, const FAquariaSwimObstacle& B)
	{
		FVector OnA;
		FVector OnB;
		FMath::SegmentDistToSegmentSafe(A.PointA, A.PointB, B.PointA, B.PointB, OnA, OnB);
		return FVector::Dist(OnA, OnB) - A.RadiusCm - B.RadiusCm;
	}

	/** A size for the player, rounded up to 0.1 cm so moving by it is enough. */
	FText CmUp(double Cm)
	{
		return AquariaUIFormat::Compact(FMath::CeilToDouble(Cm * 10.0 - 1e-6) / 10.0, 1);
	}

	FVector2D RotateLocal(const FVector2D& V, double YawDeg)
	{
		const double Radians = FMath::DegreesToRadians(YawDeg);
		const double Cos = FMath::Cos(Radians);
		const double Sin = FMath::Sin(Radians);
		return FVector2D(V.X * Cos - V.Y * Sin, V.X * Sin + V.Y * Cos);
	}

	bool RoundOverlapsRect(const FAquariaScapeFootprint& Round, const FAquariaScapeFootprint& Rect)
	{
		const FVector2D Local = RotateLocal(Round.Center - Rect.Center, -Rect.YawDeg);
		const FVector2D Clamped(
			FMath::Clamp(Local.X, -Rect.HalfExtentsCm.X, Rect.HalfExtentsCm.X),
			FMath::Clamp(Local.Y, -Rect.HalfExtentsCm.Y, Rect.HalfExtentsCm.Y));
		return FVector2D::Distance(Local, Clamped) < Round.RadiusCm - AquariaTankFit::ToleranceCm;
	}

	/** Separating-axis test of two turned rectangles. */
	bool RectOverlapsRect(const FAquariaScapeFootprint& A, const FAquariaScapeFootprint& B)
	{
		const FVector2D AxesA[2] = { RotateLocal(FVector2D(1.0, 0.0), A.YawDeg), RotateLocal(FVector2D(0.0, 1.0), A.YawDeg) };
		const FVector2D AxesB[2] = { RotateLocal(FVector2D(1.0, 0.0), B.YawDeg), RotateLocal(FVector2D(0.0, 1.0), B.YawDeg) };
		const FVector2D Between = B.Center - A.Center;
		auto Reach = [](const FAquariaScapeFootprint& Rect, const FVector2D (&Axes)[2], const FVector2D& Axis)
		{
			return Rect.HalfExtentsCm.X * FMath::Abs(Axes[0] | Axis) + Rect.HalfExtentsCm.Y * FMath::Abs(Axes[1] | Axis);
		};
		for (const FVector2D& Axis : { AxesA[0], AxesA[1], AxesB[0], AxesB[1] })
		{
			if (FMath::Abs(Between | Axis) >= Reach(A, AxesA, Axis) + Reach(B, AxesB, Axis) - AquariaTankFit::ToleranceCm)
			{
				return false;
			}
		}
		return true;
	}
}

bool FAquariaScapeFootprint::Overlaps(const FAquariaScapeFootprint& Other) const
{
	using namespace AquariaScapePlacementImpl;
	if (bRound && Other.bRound)
	{
		return FVector2D::Distance(Center, Other.Center) < RadiusCm + Other.RadiusCm - AquariaTankFit::ToleranceCm;
	}
	if (bRound)
	{
		return RoundOverlapsRect(*this, Other);
	}
	if (Other.bRound)
	{
		return RoundOverlapsRect(Other, *this);
	}
	return RectOverlapsRect(*this, Other);
}

FBox2D FAquariaScapeFootprint::GetBounds() const
{
	FVector2D Reach(RadiusCm, RadiusCm);
	if (!bRound)
	{
		const double Radians = FMath::DegreesToRadians(YawDeg);
		const double Cos = FMath::Abs(FMath::Cos(Radians));
		const double Sin = FMath::Abs(FMath::Sin(Radians));
		Reach = FVector2D(HalfExtentsCm.X * Cos + HalfExtentsCm.Y * Sin, HalfExtentsCm.X * Sin + HalfExtentsCm.Y * Cos);
	}
	return FBox2D(Center - Reach, Center + Reach);
}

FVector AquariaScapePlacement::GetSizeCm(const UAquariaScapeItemDefinition& Definition, double Scale)
{
	return Definition.BaseSizeCm * Scale;
}

double AquariaScapePlacement::GetRestingZ(const FAquariaTankGeometry& Geometry, const UAquariaScapeItemDefinition& Definition, double Scale)
{
	return Geometry.SubstrateDepthCm - Definition.SinkFraction * GetSizeCm(Definition, Scale).Z;
}

FAquariaScapeFootprint AquariaScapePlacement::GetFootprint(const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item)
{
	const FVector Size = GetSizeCm(Definition, Item.Scale);
	FAquariaScapeFootprint Footprint;
	Footprint.Center = FVector2D(Item.PositionCm.X, Item.PositionCm.Y);
	Footprint.YawDeg = Item.YawDeg;
	switch (Definition.Shape)
	{
	case EAquariaScapeShape::Block:
	case EAquariaScapeShape::Lying:
		Footprint.bRound = false;
		Footprint.HalfExtentsCm = FVector2D(Size.X, Size.Y) * 0.5;
		break;
	default:
		Footprint.bRound = true;
		Footprint.RadiusCm = FMath::Max(Size.X, Size.Y) * 0.5;
		break;
	}
	return Footprint;
}

void AquariaScapePlacement::AppendObstacles(const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item, TArray<FAquariaSwimObstacle>& OutObstacles)
{
	using namespace AquariaScapePlacementImpl;

	const FVector Size = GetSizeCm(Definition, Item.Scale);
	int32 Axes[3];
	SortAxes(Size, Axes);
	const double Longest = Size[Axes[0]];
	const double Middle = Size[Axes[1]];
	const double Shortest = FMath::Max(Size[Axes[2]], UE_KINDA_SMALL_NUMBER);

	const FQuat Rotation = YawRotation(Item.YawDeg);
	const FVector Along = Rotation.RotateVector(UnitAxis(Axes[0]));
	const FVector Across = Rotation.RotateVector(UnitAxis(Axes[1]));
	const int32 Count = FMath::Clamp(FMath::RoundToInt32(Middle / Shortest), 1, MaxCapsulesPerItem);
	const double Radius = Count == 1 ? Middle * 0.5 : FMath::Max(Shortest * 0.5, Middle / (2.0 * Count));
	// A row of capsules thicker than a flat item (a wide carpet) would stand above it, in the
	// fish's way and the filter check's: lower them so their tops meet the item's top. The rest of
	// them is in the substrate, where nothing swims. (A single capsule stays centred, so a squat
	// stone's sides stay inside its sphere.)
	const double CenterZ = Count > 1 && Axes[2] == 2 && Radius > Size.Z * 0.5 ? Size.Z - Radius : Size.Z * 0.5;
	const FVector Center = Item.PositionCm + FVector(0.0, 0.0, CenterZ);
	const double HalfSegment = FMath::Max(0.0, Longest * 0.5 - Radius);
	const double Spread = FMath::Max(0.0, Middle * 0.5 - Radius);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Offset = Count == 1 ? 0.0 : FMath::Lerp(-Spread, Spread, double(Index) / double(Count - 1));
		const FVector Mid = Center + Across * Offset;
		FAquariaSwimObstacle Obstacle;
		Obstacle.PointA = Mid - Along * HalfSegment;
		Obstacle.PointB = Mid + Along * HalfSegment;
		Obstacle.RadiusCm = Radius;
		OutObstacles.Add(Obstacle);
	}
}

double AquariaScapePlacement::GetGrowthHeightFactor(const FAquariaTankGeometry& Geometry, const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item, double Fullness)
{
	constexpr double Smallest = 0.3;
	constexpr double Largest = 1.25;
	const double Grown = FMath::IsFinite(Fullness) ? FMath::Sqrt(FMath::Max(Fullness, 0.0)) : 1.0;
	double Factor = FMath::Clamp(FMath::RoundToDouble(Grown / GrowthHeightStep) * GrowthHeightStep, Smallest, Largest);
	// Never through the surface: at most the room above the item's base, in whole steps (an item
	// placed taller than that already, which placement refuses, keeps its placed height).
	const double HeightCm = GetSizeCm(Definition, Item.Scale).Z;
	const double RoomCm = Geometry.GetWaterBox().Max.Z - SurfaceClearanceCm - Item.PositionCm.Z;
	if (Factor > 1.0 && HeightCm > 0.0)
	{
		const double RoomFactor = FMath::FloorToDouble(RoomCm / HeightCm / GrowthHeightStep) * GrowthHeightStep;
		Factor = FMath::Max(FMath::Min(Factor, RoomFactor), 1.0);
	}
	return Factor;
}

FTransform AquariaScapePlacement::GetShapeTransform(const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item, double HeightFactor)
{
	using namespace AquariaScapePlacementImpl;

	FVector Size = GetSizeCm(Definition, Item.Scale);
	Size.Z *= FMath::IsFinite(HeightFactor) && HeightFactor > 0.0 ? HeightFactor : 1.0;
	const FVector Location = Item.PositionCm + FVector(0.0, 0.0, Size.Z * 0.5);
	const FQuat Yaw = YawRotation(Item.YawDeg);
	if (Definition.Shape == EAquariaScapeShape::Lying)
	{
		// The engine cylinder stands along Z: roll it onto the item's Y (Y goes up, Z along -Y).
		const FQuat Roll(FVector::ForwardVector, UE_DOUBLE_HALF_PI);
		return FTransform(Yaw * Roll, Location, FVector(Size.X, Size.Z, Size.Y) / 100.0);
	}
	return FTransform(Yaw, Location, Size / 100.0);
}

int32 AquariaScapePlacement::GetMeshVariant(const FGuid& ItemId, int32 Count)
{
	if (Count <= 1)
	{
		return 0;
	}
	uint32 Hash = 2166136261u;
	for (const uint32 Part : { ItemId.A, ItemId.B, ItemId.C, ItemId.D })
	{
		for (int32 Byte = 0; Byte < 4; ++Byte)
		{
			Hash = (Hash ^ ((Part >> (8 * Byte)) & 0xFFu)) * 16777619u;
		}
	}
	return static_cast<int32>(Hash % static_cast<uint32>(Count));
}

TArray<FAquariaSwimObstacle> AquariaScapePlacement::GetObstacles(const UAquariaScapeCatalog* Catalog, const TArray<FAquariaScapeItemState>& Items)
{
	TArray<FAquariaSwimObstacle> Obstacles;
	if (!Catalog)
	{
		return Obstacles;
	}
	for (const FAquariaScapeItemState& Item : Items)
	{
		if (const UAquariaScapeItemDefinition* Definition = Catalog->FindItem(Item.DefinitionId))
		{
			AppendObstacles(*Definition, Item, Obstacles);
		}
	}
	return Obstacles;
}

double AquariaScapePlacement::NormalizeYaw(double YawDeg)
{
	if (!FMath::IsFinite(YawDeg))
	{
		return 0.0;
	}
	double Yaw = FMath::Fmod(YawDeg, 360.0);
	if (Yaw < 0.0)
	{
		Yaw += 360.0;
	}
	return Yaw >= 360.0 ? 0.0 : Yaw;
}

FAquariaScapeCheck AquariaScapePlacement::Check(const FAquariaScapeContext& Context, const FAquariaScapeItemState& Candidate)
{
	using namespace AquariaScapePlacementImpl;

	FAquariaScapeCheck Result;
	Result.Placed = Candidate;
	Result.Placed.YawDeg = NormalizeYaw(Candidate.YawDeg);
	auto AddProblem = [&Result](EAquariaScapeProblem Problem, FText Reason)
	{
		Result.Problems.Add(Problem);
		Result.Reasons.Add(MoveTemp(Reason));
	};

	const UAquariaScapeItemDefinition* Definition = Context.Catalog ? Context.Catalog->FindItem(Candidate.DefinitionId) : nullptr;
	if (!Definition)
	{
		AddProblem(EAquariaScapeProblem::UnknownItem,
			FText::Format(LOCTEXT("UnknownItem", "\"{0}\" is not an aquascape item this tank offers."), FText::FromName(Candidate.DefinitionId)));
		return Result;
	}
	const FText Name = Definition->DisplayName;

	const bool bScaleUsable = FMath::IsFinite(Candidate.Scale) && Candidate.Scale > 0.0;
	if (!bScaleUsable || Candidate.Scale < Definition->MinScale - ScaleTolerance || Candidate.Scale > Definition->MaxScale + ScaleTolerance)
	{
		AddProblem(EAquariaScapeProblem::ScaleOutOfRange,
			FText::Format(LOCTEXT("ScaleOutOfRange", "{0} can be sized from {1}x to {2}x (this is {3}x)."), Name,
				AquariaUIFormat::Compact(Definition->MinScale, 2), AquariaUIFormat::Compact(Definition->MaxScale, 2), AquariaUIFormat::Compact(Candidate.Scale, 2)));
		if (!bScaleUsable)
		{
			return Result;
		}
	}
	if (!FMath::IsFinite(Candidate.PositionCm.X) || !FMath::IsFinite(Candidate.PositionCm.Y))
	{
		AddProblem(EAquariaScapeProblem::OutsideGlass, FText::Format(LOCTEXT("NoPosition", "{0} has no valid position."), Name));
		return Result;
	}
	Result.Placed.PositionCm.Z = GetRestingZ(Context.Geometry, *Definition, Candidate.Scale);

	const int32 Others = Context.Items.FilterByPredicate([&Candidate](const FAquariaScapeItemState& Item) { return Item.ItemId != Candidate.ItemId; }).Num();
	if (Others >= MaxItemsPerTank)
	{
		AddProblem(EAquariaScapeProblem::TooManyItems,
			FText::Format(LOCTEXT("TooManyItems", "A tank holds at most {0} aquascape items. Remove one to add another."), FText::AsNumber(MaxItemsPerTank)));
	}

	const FVector Size = GetSizeCm(*Definition, Candidate.Scale);
	const FAquariaScapeFootprint Footprint = GetFootprint(*Definition, Result.Placed);
	{
		const FBox2D Bounds = Footprint.GetBounds();
		const FBox Interior = Context.Geometry.GetInteriorBox();
		const double Overshoot = FMath::Max(
			FMath::Max((Interior.Min.X + GlassClearanceCm) - Bounds.Min.X, Bounds.Max.X - (Interior.Max.X - GlassClearanceCm)),
			FMath::Max((Interior.Min.Y + GlassClearanceCm) - Bounds.Min.Y, Bounds.Max.Y - (Interior.Max.Y - GlassClearanceCm)));
		if (Overshoot > AquariaTankFit::ToleranceCm)
		{
			const bool bTooBig = Bounds.GetSize().X > Interior.GetSize().X - 2.0 * GlassClearanceCm + AquariaTankFit::ToleranceCm
				|| Bounds.GetSize().Y > Interior.GetSize().Y - 2.0 * GlassClearanceCm + AquariaTankFit::ToleranceCm;
			AddProblem(EAquariaScapeProblem::OutsideGlass, bTooBig
				? FText::Format(LOCTEXT("TooBigForGlass", "{0} is too big for this tank at this size and angle. Make it smaller or turn it."), Name)
				: FText::Format(LOCTEXT("OutsideGlass", "{0} would poke through the glass. Move it at least {1} cm further in."), Name, CmUp(Overshoot)));
		}
	}

	const double TopLimit = Context.Geometry.WaterLevelCm - SurfaceClearanceCm;
	const double Top = Result.Placed.PositionCm.Z + Size.Z;
	if (Top > TopLimit + AquariaTankFit::ToleranceCm)
	{
		AddProblem(EAquariaScapeProblem::AboveWater,
			FText::Format(LOCTEXT("AboveWater", "{0} would reach the water's surface: it is {1} cm too tall here. Make it smaller."), Name, CmUp(Top - TopLimit)));
	}

	{
		TArray<FAquariaSwimObstacle> Capsules;
		AppendObstacles(*Definition, Result.Placed, Capsules);
		bool bIntake = false;
		bool bReturn = false;
		const FAquariaFilterLayout& Filter = Context.FilterLayout;
		for (int32 Index = 0; Index < Filter.Obstacles.Num(); ++Index)
		{
			const EAquariaFilterPartGroup Group = Filter.ObstacleGroups.IsValidIndex(Index) ? Filter.ObstacleGroups[Index] : EAquariaFilterPartGroup::Canister;
			if (Group != EAquariaFilterPartGroup::Intake && Group != EAquariaFilterPartGroup::Return)
			{
				continue;
			}
			bool& bBlocked = Group == EAquariaFilterPartGroup::Intake ? bIntake : bReturn;
			for (const FAquariaSwimObstacle& Capsule : Capsules)
			{
				if (CapsuleGapCm(Capsule, Filter.Obstacles[Index]) < FilterClearanceCm - AquariaTankFit::ToleranceCm)
				{
					bBlocked = true;
					break;
				}
			}
		}
		const FText Clearance = AquariaUIFormat::Compact(FilterClearanceCm, 1);
		// The layout names its runs (a canister's intake pipe, a sponge filter's lift tube, M14).
		if (bIntake)
		{
			AddProblem(EAquariaScapeProblem::BlocksIntake,
				FText::Format(LOCTEXT("BlocksIntake", "{0} would be in the way of {1} ({2}). Keep it {3} cm away for flow and cleaning."), Name,
					Filter.GetRunName(EAquariaFilterPartGroup::Intake), Filter.GetRunWhere(EAquariaFilterPartGroup::Intake), Clearance));
		}
		if (bReturn)
		{
			AddProblem(EAquariaScapeProblem::BlocksReturn,
				FText::Format(LOCTEXT("BlocksReturn", "{0} would be in the way of {1} ({2}). Keep it {3} cm away for flow and cleaning."), Name,
					Filter.GetRunName(EAquariaFilterPartGroup::Return), Filter.GetRunWhere(EAquariaFilterPartGroup::Return), Clearance));
		}
		if (!AquariaHeaterLayout::IsClearOf(Context.HeaterObstacles, Capsules))
		{
			AddProblem(EAquariaScapeProblem::BlocksHeater,
				FText::Format(LOCTEXT("BlocksHeater", "{0} would be in the way of the heater (left side glass, near the back). Keep it {1} cm away so its warmth spreads."),
					Name, AquariaUIFormat::Compact(AquariaHeaterLayout::ClearanceCm, 1)));
		}
		if (!AquariaAirPumpLayout::IsClearOf(Context.AirObstacles, Capsules))
		{
			AddProblem(EAquariaScapeProblem::BlocksAirStone,
				FText::Format(LOCTEXT("BlocksAirStone", "{0} would be in the way of the air stone or its airline (back glass, right of the middle). Keep it {1} cm away so the bubbles rise freely."),
					Name, AquariaUIFormat::Compact(AquariaAirPumpLayout::ClearanceCm, 1)));
		}
	}

	const FAquariaScapeItemState* Hardscape = nullptr;
	const FAquariaScapeItemState* Plant = nullptr;
	const UAquariaScapeItemDefinition* HardscapeDefinition = nullptr;
	const UAquariaScapeItemDefinition* PlantDefinition = nullptr;
	for (const FAquariaScapeItemState& Other : Context.Items)
	{
		if (Other.ItemId == Candidate.ItemId)
		{
			continue;
		}
		const UAquariaScapeItemDefinition* OtherDefinition = Context.Catalog->FindItem(Other.DefinitionId);
		if (!OtherDefinition || (Definition->IsPlant() && OtherDefinition->IsPlant()))
		{
			continue;
		}
		if (!Footprint.Overlaps(GetFootprint(*OtherDefinition, Other)))
		{
			continue;
		}
		if (OtherDefinition->IsHardscape() && !Hardscape)
		{
			Hardscape = &Other;
			HardscapeDefinition = OtherDefinition;
		}
		else if (OtherDefinition->IsPlant() && !Plant)
		{
			Plant = &Other;
			PlantDefinition = OtherDefinition;
		}
	}
	if (Hardscape)
	{
		Result.OtherItemId = Hardscape->ItemId;
		if (Definition->IsHardscape())
		{
			AddProblem(EAquariaScapeProblem::OverlapsHardscape,
				FText::Format(LOCTEXT("OverlapsHardscape", "{0} would overlap {1}. Rocks, wood and decorations stand side by side, not inside each other."), Name, HardscapeDefinition->DisplayName));
		}
		else
		{
			AddProblem(EAquariaScapeProblem::PlantOnHardscape,
				FText::Format(LOCTEXT("PlantOnHardscape", "{0} cannot root where {1} stands. Plant it in open substrate."), Name, HardscapeDefinition->DisplayName));
		}
	}
	if (Plant)
	{
		if (!Hardscape)
		{
			Result.OtherItemId = Plant->ItemId;
		}
		AddProblem(EAquariaScapeProblem::CoversPlant,
			FText::Format(LOCTEXT("CoversPlant", "{0} would cover {1}. Move it, or move the plant first."), Name, PlantDefinition->DisplayName));
	}
	return Result;
}

#undef LOCTEXT_NAMESPACE
