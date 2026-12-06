#include "Scape/AquariaConstruction.h"

#include "Data/AquariaScapeItemDefinition.h"
#include "Scape/AquariaScapePlacement.h"

namespace AquariaConstructionImpl
{
	/** Grid values within this many grid units of a line count as on it. */
	constexpr double GridTolerance = 1e-6;

	/**
	 * Clips a ray against an axis-aligned box (slab method). Returns false if the ray's line
	 * misses the box. OutExitAxis is the axis whose plane the ray leaves the box through.
	 */
	bool ClipRay(const FVector& Origin, const FVector& Direction, const FVector& Min, const FVector& Max, double& OutEnter, double& OutExit, int32& OutExitAxis)
	{
		OutEnter = -UE_DOUBLE_BIG_NUMBER;
		OutExit = UE_DOUBLE_BIG_NUMBER;
		OutExitAxis = INDEX_NONE;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Direction[Axis]) < UE_DOUBLE_SMALL_NUMBER)
			{
				if (Origin[Axis] < Min[Axis] || Origin[Axis] > Max[Axis])
				{
					return false;
				}
				continue;
			}
			const double T1 = (Min[Axis] - Origin[Axis]) / Direction[Axis];
			const double T2 = (Max[Axis] - Origin[Axis]) / Direction[Axis];
			OutEnter = FMath::Max(OutEnter, FMath::Min(T1, T2));
			const double Far = FMath::Max(T1, T2);
			if (Far < OutExit)
			{
				OutExit = Far;
				OutExitAxis = Axis;
			}
		}
		return OutEnter <= OutExit;
	}

	/** Value moved by Steps steps of Step; with snapping, first onto the grid in the direction of the move. */
	double StepOnGrid(double Value, int32 Steps, double Step)
	{
		const double Units = Value / Step;
		const double Base = Steps > 0 ? FMath::FloorToDouble(Units + GridTolerance) : FMath::CeilToDouble(Units - GridTolerance);
		return (Base + Steps) * Step;
	}
}

bool AquariaConstruction::RayToFloor(const FAquariaTankGeometry& Geometry, const FVector& Origin, const FVector& Direction, FVector2D& OutPoint)
{
	using namespace AquariaConstructionImpl;
	if (Origin.ContainsNaN() || Direction.ContainsNaN() || Direction.IsNearlyZero())
	{
		return false;
	}
	const FVector Half(Geometry.InteriorDepthCm * 0.5, Geometry.InteriorWidthCm * 0.5, 0.0);
	const FVector Min(-Half.X, -Half.Y, Geometry.SubstrateDepthCm);
	const FVector Max(Half.X, Half.Y, Geometry.WaterLevelCm);
	double Enter = 0.0;
	double Exit = 0.0;
	int32 ExitAxis = INDEX_NONE;
	if (!ClipRay(Origin, Direction, Min, Max, Enter, Exit, ExitAxis) || Exit < 0.0 || ExitAxis == INDEX_NONE)
	{
		return false;
	}
	if (ExitAxis == 2 && Direction.Z > 0.0)
	{
		// It leaves through the surface: it points over the tank, not at its floor.
		return false;
	}
	const FVector Point = Origin + Direction * Exit;
	OutPoint = FVector2D(FMath::Clamp(Point.X, Min.X, Max.X), FMath::Clamp(Point.Y, Min.Y, Max.Y));
	return true;
}

FGuid AquariaConstruction::FindItemAlongRay(const UAquariaScapeCatalog* Catalog, TConstArrayView<FAquariaScapeItemState> Items, const FVector& Origin, const FVector& Direction, double MaxDistance, double* OutDistance)
{
	using namespace AquariaConstructionImpl;
	FGuid Nearest;
	double NearestT = MaxDistance;
	if (!Catalog || Origin.ContainsNaN() || Direction.ContainsNaN() || Direction.IsNearlyZero())
	{
		return Nearest;
	}
	const FVector ShapeHalf(50.0);
	for (const FAquariaScapeItemState& Item : Items)
	{
		const UAquariaScapeItemDefinition* Definition = Catalog->FindItem(Item.DefinitionId);
		if (!Definition)
		{
			continue;
		}
		// The item's shape is the engine's 100 cm basic shape under this transform: in its space
		// the ray is still a line with the same parameter, and the shape's box is +-50 cm.
		const FTransform Shape = AquariaScapePlacement::GetShapeTransform(*Definition, Item);
		const FVector LocalOrigin = Shape.InverseTransformPosition(Origin);
		const FVector LocalDirection = Shape.InverseTransformVector(Direction);
		double Enter = 0.0;
		double Exit = 0.0;
		int32 ExitAxis = INDEX_NONE;
		if (!ClipRay(LocalOrigin, LocalDirection, -ShapeHalf, ShapeHalf, Enter, Exit, ExitAxis) || Exit < 0.0)
		{
			continue;
		}
		const double Hit = FMath::Max(Enter, 0.0);
		if (Hit <= NearestT)
		{
			NearestT = Hit;
			Nearest = Item.ItemId;
		}
	}
	if (OutDistance && Nearest.IsValid())
	{
		*OutDistance = NearestT;
	}
	return Nearest;
}

FVector2D AquariaConstruction::SnapPosition(const FVector2D& Position, bool bSnap)
{
	if (!bSnap)
	{
		return Position;
	}
	return FVector2D(FMath::RoundToDouble(Position.X / SnapGridCm) * SnapGridCm, FMath::RoundToDouble(Position.Y / SnapGridCm) * SnapGridCm);
}

FVector2D AquariaConstruction::KeepInsideGlass(const FAquariaTankGeometry& Geometry, const FBox2D& FootprintAtOrigin, const FVector2D& Position, bool bSnap)
{
	using namespace AquariaConstructionImpl;
	auto KeepOnAxis = [bSnap](double Value, double HalfInside, double FootMin, double FootMax)
	{
		const double Low = -HalfInside - FootMin;
		const double High = HalfInside - FootMax;
		if (Low > High)
		{
			return 0.5 * (Low + High);
		}
		if (Value > High)
		{
			const double OnGrid = FMath::FloorToDouble(High / SnapGridCm + GridTolerance) * SnapGridCm;
			return bSnap && OnGrid >= Low ? OnGrid : High;
		}
		if (Value < Low)
		{
			const double OnGrid = FMath::CeilToDouble(Low / SnapGridCm - GridTolerance) * SnapGridCm;
			return bSnap && OnGrid <= High ? OnGrid : Low;
		}
		return Value;
	};
	const double Clearance = AquariaScapePlacement::GlassClearanceCm;
	return FVector2D(
		KeepOnAxis(Position.X, 0.5 * Geometry.InteriorDepthCm - Clearance, FootprintAtOrigin.Min.X, FootprintAtOrigin.Max.X),
		KeepOnAxis(Position.Y, 0.5 * Geometry.InteriorWidthCm - Clearance, FootprintAtOrigin.Min.Y, FootprintAtOrigin.Max.Y));
}

double AquariaConstruction::TurnYaw(double YawDeg, int32 Steps, bool bSnap)
{
	const double Yaw = FMath::IsFinite(YawDeg) ? YawDeg : 0.0;
	if (Steps == 0)
	{
		return AquariaScapePlacement::NormalizeYaw(Yaw);
	}
	const double Turned = bSnap ? AquariaConstructionImpl::StepOnGrid(Yaw, Steps, SnapTurnStepDeg) : Yaw + Steps * FineTurnStepDeg;
	return AquariaScapePlacement::NormalizeYaw(Turned);
}

double AquariaConstruction::StepScale(const UAquariaScapeItemDefinition& Definition, double Scale, int32 Steps, bool bSnap)
{
	const double Low = FMath::Min(Definition.MinScale, Definition.MaxScale);
	const double High = FMath::Max(Definition.MinScale, Definition.MaxScale);
	const double Current = FMath::IsFinite(Scale) ? Scale : 1.0;
	if (Steps == 0)
	{
		return FMath::Clamp(Current, Low, High);
	}
	const double Stepped = bSnap ? AquariaConstructionImpl::StepOnGrid(Current, Steps, SnapScaleStep) : Current + Steps * FineScaleStep;
	return FMath::Clamp(Stepped, Low, High);
}
