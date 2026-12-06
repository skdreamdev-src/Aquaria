#pragma once

#include "CoreMinimal.h"
#include "AquariaScapeState.h"
#include "AquariaWaterGuidance.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Scape/AquariaConstruction.h"

class UAquariaConstructionComponent;
class UAquariaObjectiveCatalog;
struct FAquariaProgressionState;
struct FAquariaScapeCheck;
struct FAquariaTankGeometry;

/** One item the construction item panel offers. */
struct AQUARIA_API FAquariaScapeCardView
{
	FName DefinitionId;
	/** "River stone" */
	FText Name;
	/** Its size at scale 1, and for plants where they usually go: "Midground · 12 x 12 x 15 cm" */
	FText Detail;
	/** What it is (the card's tooltip). */
	FText Description;
	/** The placeholder's colour, shown as a swatch. */
	FLinearColor Color = FLinearColor::Gray;
	/** A new one of these is in hand. */
	bool bInHand = false;
	/** Locked (M20): the player has not unlocked it yet, so it cannot be taken in hand; LockedReason says what unlocks it. */
	bool bLocked = false;
	FText LockedReason;
};

/** The items of one category, in the catalog's order. */
struct AQUARIA_API FAquariaScapeCategoryView
{
	EAquariaScapeCategory Category = EAquariaScapeCategory::Rock;
	/** "Rocks" */
	FText Title;
	TArray<FAquariaScapeCardView> Items;
};

/** "Label: value" in the properties panel. */
struct AQUARIA_API FAquariaScapeFact
{
	FText Label;
	FText Value;
};

/**
 * Everything construction mode shows: the item panel (left), the properties panel (right) and
 * the construction toolbar's state. bActive is false outside construction mode, and nothing else
 * is filled in then.
 */
struct AQUARIA_API FAquariaConstructionView
{
	bool bActive = false;
	EAquariaBuildTool Tool = EAquariaBuildTool::Select;
	/** Categories with at least one item, in a fixed order: rocks, driftwood, plants, decorations. */
	TArray<FAquariaScapeCategoryView> Categories;
	/** What the player can do now, one sentence. */
	FText Instruction;

	/** The subject is the item in hand (placing or moving) or, without one, the selected placed item. */
	bool bHasSubject = false;
	bool bSubjectInHand = false;
	FText SubjectName;
	/** "Plant · Midground" / "Rock" */
	FText SubjectKind;
	/** Fits (Safe), can't stand there (Danger), placed (Safe) or no place yet (Unknown). */
	EAquariaWaterBand SubjectBand = EAquariaWaterBand::Unknown;
	/** "Fits here" / "Can't stand here" / "Placed" / "No place yet" */
	FText SubjectStatus;
	/** Size, scale, turn and position. */
	TArray<FAquariaScapeFact> Facts;
	/** Why the item in hand can't stand where it is, one sentence each (empty when it can). */
	TArray<FText> Problems;
	FText Description;

	/** Turn, size and nudge apply: there is a subject the catalog knows. */
	bool bCanAdjust = false;
	/**
	 * The panel's nudge buttons apply: a placed item is selected. An item in hand follows the
	 * cursor, which leaves the tank to reach a button, so it is nudged with the arrow keys only.
	 */
	bool bCanNudge = false;
	/** A placed item is selected and nothing is in hand. */
	bool bCanMove = false;
	/** A placed item is selected (and not a new one in hand). */
	bool bCanDelete = false;
	bool bCanUndo = false;
	bool bCanRedo = false;
	bool bSnap = true;
	/** "1 cm grid, 15° turns, 0.1x sizes" or the fine steps. */
	FText SnapDetail;
	/** "7 of 48 items" */
	FText ItemCount;
	/** True when the tank holds the most items it may. */
	bool bFull = false;
	/** Construction's keys, in one line. */
	FText KeysHint;
};

/** What the construction view is built from. Pointers are read only during Build and may be null. */
struct AQUARIA_API FAquariaConstructionViewInput
{
	bool bActive = false;
	const UAquariaScapeCatalog* Catalog = nullptr;
	const FAquariaTankGeometry* Geometry = nullptr;
	/** The placed items. */
	TArray<FAquariaScapeItemState> Items;
	EAquariaBuildTool Tool = EAquariaBuildTool::Select;
	FGuid SelectedItemId;
	/** The item in hand, when Tool is Place or Move. */
	FAquariaScapeItemState Ghost;
	/** The cursor points at the floor, so the item in hand has a place, which Check judges. */
	bool bGhostShown = false;
	const FAquariaScapeCheck* Check = nullptr;
	bool bCanUndo = false;
	bool bCanRedo = false;
	bool bSnap = true;
	/** The player's progression (M20), for which items are unlocked; null when not known (all unlocked). */
	const FAquariaProgressionState* Progression = nullptr;
	/** The objectives, to name those an unlock needs (optional). */
	const UAquariaObjectiveCatalog* Objectives = nullptr;
};

/**
 * Builds construction mode's panels from the construction component's state and the tank's
 * aquascape, with no engine widgets, so it is unit-tested (Aquaria.UI.ConstructionView).
 */
namespace AquariaConstructionView
{
	AQUARIA_API FAquariaConstructionView Build(const FAquariaConstructionViewInput& Input);

	/** The input for a construction component (inactive without one or outside construction mode). */
	AQUARIA_API FAquariaConstructionViewInput MakeInput(const UAquariaConstructionComponent* Construction);

	/** "Rocks", "Driftwood", "Plants" or "Decorations". */
	AQUARIA_API FText CategoryTitle(EAquariaScapeCategory Category);

	/** "Rock", "Driftwood", "Plant" or "Decoration". */
	AQUARIA_API FText CategoryName(EAquariaScapeCategory Category);

	/** "Foreground", "Midground", "Background" (empty for None). */
	AQUARIA_API FText ZoneLabel(EAquariaPlantZone Zone);
}
