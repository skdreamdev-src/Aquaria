#pragma once

#include "CoreMinimal.h"
#include "AquariaScapeState.h"
#include "Tank/AquariaTankGeometry.h"

class UAquariaScapeCatalog;
class UAquariaScapeItemDefinition;

/** What construction mode has in hand. */
enum class EAquariaBuildTool : uint8
{
	/** Nothing: a click selects the item under the cursor. */
	Select,
	/** A new item follows the cursor; a click places it and takes the next one in hand. */
	Place,
	/** The selected item follows the cursor; a click puts it down. */
	Move
};

/** Construction mode's commands, from its keys and the HUD's buttons. */
enum class EAquariaBuildCommand : uint8
{
	TurnLeft,
	TurnRight,
	Smaller,
	Larger,
	/** Move the item in hand, or the selected one, one step along the tank's width or depth. */
	NudgeLeft,
	NudgeRight,
	NudgeBack,
	NudgeFront,
	/** Take the selected item in hand. */
	Move,
	Delete,
	Undo,
	Redo,
	/** Put down what is in hand without placing it, else clear the selection, else leave construction mode. */
	Cancel,
	ToggleSnap,
	Count
};

/**
 * Construction mode's pure helpers, tested without a world: where the cursor's ray meets the
 * tank's floor, which aquascape item it points at, and the steps of turning, sizing and snapping.
 * Everything is tank-local cm (see FAquariaTankGeometry).
 */
namespace AquariaConstruction
{
	/** The position grid with snapping on, cm. */
	inline constexpr double SnapGridCm = 1.0;
	/** One turn step with snapping on and off, degrees. */
	inline constexpr double SnapTurnStepDeg = 15.0;
	inline constexpr double FineTurnStepDeg = 1.0;
	/** One size step with snapping on and off (of the definition's base size). */
	inline constexpr double SnapScaleStep = 0.1;
	inline constexpr double FineScaleStep = 0.02;
	/** One nudge with snapping on and off, cm. */
	inline constexpr double SnapNudgeCm = 1.0;
	inline constexpr double FineNudgeCm = 0.2;

	/**
	 * Where a ray points on the tank's floor: the point where it leaves the water volume (the box
	 * from the substrate's top to the surface, inside the glass) through the substrate, the back
	 * glass or a side glass. A ray that leaves through the surface, or misses the volume, points at
	 * no floor point (false). Pointing at the back glass puts the point at the foot of it, so
	 * items can be placed along the back from a front view (KeepInsideGlass then moves the item in
	 * far enough to stand there). The ray's length does not limit how far the floor may be.
	 */
	AQUARIA_API bool RayToFloor(const FAquariaTankGeometry& Geometry, const FVector& Origin, const FVector& Direction, FVector2D& OutPoint);

	/**
	 * The nearest item a ray hits within MaxDistance, each tested as the box its shape is drawn in
	 * (AquariaScapePlacement::GetShapeTransform), or an invalid id. Items whose definition the
	 * catalog lacks are skipped. OutDistance is in units of Direction's length.
	 */
	AQUARIA_API FGuid FindItemAlongRay(const UAquariaScapeCatalog* Catalog, TConstArrayView<FAquariaScapeItemState> Items, const FVector& Origin, const FVector& Direction, double MaxDistance, double* OutDistance = nullptr);

	/** Position on the SnapGridCm grid with snapping on; unchanged with it off. */
	AQUARIA_API FVector2D SnapPosition(const FVector2D& Position, bool bSnap);

	/**
	 * Position moved, if it must be, so that an item whose footprint has these bounds when it
	 * stands at the origin stays AquariaScapePlacement::GlassClearanceCm inside the glass: items
	 * stop at the glass instead of poking through it. With snapping on, a moved position goes to
	 * the nearest grid line inside. An item too large for the tank along an axis is centred on it
	 * (the placement rules then refuse it).
	 */
	AQUARIA_API FVector2D KeepInsideGlass(const FAquariaTankGeometry& Geometry, const FBox2D& FootprintAtOrigin, const FVector2D& Position, bool bSnap);

	/**
	 * YawDeg turned by Steps steps, within [0, 360). With snapping on, a yaw between grid lines
	 * first moves to the next line in the direction of the turn.
	 */
	AQUARIA_API double TurnYaw(double YawDeg, int32 Steps, bool bSnap);

	/**
	 * Scale changed by Steps steps, kept within the definition's range. With snapping on, a scale
	 * between grid lines first moves to the next line in the direction of the change.
	 */
	AQUARIA_API double StepScale(const UAquariaScapeItemDefinition& Definition, double Scale, int32 Steps, bool bSnap);
}
