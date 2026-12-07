#pragma once

#include "CoreMinimal.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Tank/AquariaTankGeometry.h"

class AAquariaTankActor;
class UAquariaSimulationSubsystem;
class UAquariaTankFormatDefinition;
struct FAquariaTankState;

/** One of the room's aquariums as the Tanks panel lists it (M23). */
struct AQUARIA_API FAquariaRoomTankView
{
	FGuid TankId;
	/** "Classic 120" (its format's name), or the tank's own name when it has no format. */
	FText Name;
	/** "120 × 45 × 50 cm · 252 L" */
	FText Size;
	/** "6 fish · 2 plants", or "Empty: no fish or plants yet." */
	FText Contents;
	/** "The room's own aquarium." or "Bought; it stands in place 2." */
	FText Place;
	/** Its filter's bacteria are still establishing: say so (fish wait until they are). Empty when they are established. */
	FText Cycling;
	/** The camera shows it. */
	bool bViewed = false;
};

/** A tank format the room sells, as the Tanks panel offers it (M23). */
struct AQUARIA_API FAquariaRoomFormatView
{
	FName FormatId;
	FText Name;
	/** "60 × 35 × 40 cm · 69 L" */
	FText Size;
	/** "Comes with an internal filter (Internal compact), new." */
	FText Filter;
	FText Description;
	FText CareNotes;
	/** "Buy · 160 coins" */
	FText BuyLabel;
	/** What buying does, or why it cannot be bought now. */
	FText BuyTooltip;
	/** Why it cannot be bought now; empty when it can. */
	FText Reason;
	EAquariaTankOffer Offer = EAquariaTankOffer::NoRoom;
	bool bCanBuy = false;
};

/** The room's tanks and the tanks it sells, for the Tanks panel and the tank chip (M23). */
struct AQUARIA_API FAquariaRoomView
{
	/** The room has its own running tank; without it the panel says so and offers nothing. */
	bool bHasRoom = false;
	/**
	 * The tank in view, for the status strip: "Classic 120 · 1 of 2". Empty when none is in view,
	 * and while the room has one aquarium and sells none (there is no choice to show).
	 */
	FText Chip;
	FText ChipTooltip;
	/** "2 aquariums; room for 2 more." */
	FText Summary;
	/** The room's tanks in order: its own, then the bought ones by place. */
	TArray<FAquariaRoomTankView> Tanks;
	TArray<FAquariaRoomFormatView> Formats;
	/** What to know before buying, one sentence each. */
	TArray<FText> Notes;
};

/** What the room view is built from: plain data, so it is tested without a world. */
struct AQUARIA_API FAquariaRoomViewInput
{
	struct FTank
	{
		/** Its stable id (AAquariaTankActor::GetTankId), which the Tanks panel's View button names. */
		FGuid TankId;
		/** The tank's own name, shown when it has no format. */
		FText Name;
		/** Its format, or null. */
		const UAquariaTankFormatDefinition* Format = nullptr;
		FAquariaTankGeometry Geometry;
		/** Its simulation state, or null when it is not running. */
		const FAquariaTankState* State = nullptr;
		/** 0 for the room's own tank, 1.. for a bought one. */
		int32 Slot = 0;
	};

	struct FOffer
	{
		const UAquariaTankFormatDefinition* Format = nullptr;
		EAquariaTankOffer Offer = EAquariaTankOffer::NoRoom;
		FText Reason;
	};

	bool bHasRoom = false;
	TArray<FTank> Tanks;
	TArray<FOffer> Offers;
	/** The stable id of the tank the camera shows (invalid: none). */
	FGuid ViewedTankId;
	/** How many more tanks the room has space for: its free slots. */
	int32 FreeSlots = 0;
};

/** Builds the Tanks panel (M23) from the room's tanks and offers. */
namespace AquariaRoomView
{
	AQUARIA_API FAquariaRoomView Build(const FAquariaRoomViewInput& Input);

	/** Inside size and water: "120 × 45 × 50 cm · 252 L". */
	AQUARIA_API FText SizeText(const FAquariaTankGeometry& Geometry);

	/** Gathers the input from the room and the simulation of a world; Viewed is the tank the camera shows, or null. */
	AQUARIA_API FAquariaRoomViewInput Gather(const UAquariaRoomSubsystem& Room, const UAquariaSimulationSubsystem& Simulation, const AAquariaTankActor* Viewed);
}
