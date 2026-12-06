#pragma once

#include "CoreMinimal.h"
#include "AquariaScapeState.generated.h"

/**
 * One placed aquascape item of a tank (a rock, driftwood, a plant or a decoration): what it is,
 * where it stands, how it is turned and how large it is. Persistent: saved with the tank.
 *
 * Tank-local cm (see FAquariaTankGeometry): the position is the item's pivot, the centre of the
 * bottom of its shape, which may sit a little into the substrate. The shape, sizes and placement
 * rules come from the item's definition (UAquariaScapeItemDefinition, found by DefinitionId).
 * Plant items have a living part in the simulation, FAquariaPlantState, keyed by the item's id (M7).
 * Driftwood releases tannins into the water (M11): the item carries what it has left.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaScapeItemState
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Aquascape")
	FGuid ItemId;

	/** The item's definition (content id, such as scape.river_stone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape")
	FName DefinitionId;

	/** The centre of the bottom of the item's shape, tank-local cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape")
	FVector PositionCm = FVector::ZeroVector;

	/** Turn about the vertical axis, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape")
	double YawDeg = 0.0;

	/** Size relative to the definition's base size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape")
	double Scale = 1.0;

	/**
	 * Tannins the item can still release into the water as dissolved organics, mg (M11; 0 for
	 * inert items). Set from the definition when the item is placed (scaled with its size);
	 * afterwards it is simulation state, released at TanninReleasePerDay of what is left.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape|Tannins")
	double TanninRemainingMg = 0.0;

	/** Release rate of the remaining tannins, per day (a first-order rate constant, 0..1; from the definition). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aquascape|Tannins")
	double TanninReleasePerDay = 0.0;

	/** Same item, placed the same way (placement only: the tannins are simulation state, not placement). */
	bool operator==(const FAquariaScapeItemState& Other) const
	{
		return ItemId == Other.ItemId && DefinitionId == Other.DefinitionId && PositionCm == Other.PositionCm && YawDeg == Other.YawDeg && Scale == Other.Scale;
	}
	bool operator!=(const FAquariaScapeItemState& Other) const { return !(*this == Other); }
};
