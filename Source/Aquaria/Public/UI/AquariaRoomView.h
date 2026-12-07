#pragma once

#include "CoreMinimal.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Tank/AquariaTankGeometry.h"

class AAquariaTankActor;
class UAquariaSimulationSubsystem;
class UAquariaTankFormatDefinition;
enum class EAquariaCycleStage : uint8;
struct FAquariaCycleStatus;
struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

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
	/**
	 * Its nitrogen cycle (M33, AquariaCycling): how far it is and, for an empty one, how to cycle it
	 * (feed it as if it held fish) or that fish can go in. Empty for a stocked aquarium that is
	 * cycled, and for one without filter media for bacteria.
	 */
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
	/** The simulation's tuning and water guidance, to judge each tank's cycle; null: the defaults. */
	const FAquariaSimTuning* Tuning = nullptr;
	const FAquariaWaterGuidance* Guidance = nullptr;
};

/** Builds the Tanks panel (M23) from the room's tanks and offers. */
namespace AquariaRoomView
{
	AQUARIA_API FAquariaRoomView Build(const FAquariaRoomViewInput& Input);

	/**
	 * What the Tanks panel says of a tank's cycle (FAquariaRoomTankView::Cycling): for an empty one,
	 * how to cycle it (about Tuning.CyclingFoodMgPerDay of food a day) or that fish can go in. A
	 * filter that is not running is named first: its bacteria convert nothing, whatever their stage.
	 */
	AQUARIA_API FText CyclingText(const FAquariaCycleStatus& Status, bool bHasFish, const FAquariaSimTuning& Tuning);

	/**
	 * What the HUD says when a tank has just cycled (M33), Before being its stage when last noted
	 * (null: not noted yet; see NotedStage). Empty unless it went from cycling (the ammonia or nitrite
	 * stage) to cycled: a first look, and a return from catching up, are not news.
	 */
	AQUARIA_API FText CycledNotice(const EAquariaCycleStage* Before, const FAquariaCycleStatus& Now, bool bHasFish);

	/**
	 * The stage the HUD notes for a tank now at Now, Before being the one noted last. A tank cycling
	 * usually passes through catching up (its bacteria grown, nitrite still high) on the way to
	 * cycled: it stays noted as cycling then, so CycledNotice still speaks when it gets there. A tank
	 * catching up after it had cycled, or first seen catching up, is noted as catching up.
	 */
	AQUARIA_API EAquariaCycleStage NotedStage(const EAquariaCycleStage* Before, EAquariaCycleStage Now);

	/** Inside size and water: "120 × 45 × 50 cm · 252 L". */
	AQUARIA_API FText SizeText(const FAquariaTankGeometry& Geometry);

	/** Gathers the input from the room and the simulation of a world; Viewed is the tank the camera shows, or null. */
	AQUARIA_API FAquariaRoomViewInput Gather(const UAquariaRoomSubsystem& Room, const UAquariaSimulationSubsystem& Simulation, const AAquariaTankActor* Viewed);
}
