#include "Room/AquariaRoomLayout.h"

double AquariaRoom::GetSlotSpacingCm(const FAquariaTankGeometry& RoomGeometry, double WidestFormatOuterWidthCm)
{
	const FBox RoomOuter = RoomGeometry.GetOuterBox();
	const double Widest = FMath::Max(RoomOuter.Max.Y - RoomOuter.Min.Y, FMath::IsFinite(WidestFormatOuterWidthCm) ? WidestFormatOuterWidthCm : 0.0);
	return Widest + TankGapCm;
}

FTransform AquariaRoom::GetSlotTransform(const FTransform& RoomTank, const FAquariaTankGeometry& RoomGeometry, double SpacingCm, int32 Slot, const FAquariaTankGeometry& Geometry)
{
	// Tank-local frame: origin at the centre of the inside floor, X depth (back glass at +X), Y width, Z up.
	const FBox RoomOuter = RoomGeometry.GetOuterBox();
	const FBox Outer = Geometry.GetOuterBox();
	const FVector Offset(RoomOuter.Max.X - Outer.Max.X, Slot * SpacingCm, RoomGeometry.GetFloorZ() - Geometry.GetFloorZ());
	return FTransform(RoomTank.GetRotation(), RoomTank.TransformPositionNoScale(Offset), FVector::OneVector);
}
