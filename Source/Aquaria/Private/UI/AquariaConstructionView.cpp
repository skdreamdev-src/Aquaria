#include "UI/AquariaConstructionView.h"

#include "Scape/AquariaConstructionComponent.h"
#include "Scape/AquariaScapePlacement.h"
#include "Tank/AquariaTankActor.h"
#include "Tank/AquariaTankGeometry.h"
#include "Engine/World.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "UI/AquariaHelpView.h"
#include "UI/AquariaUIFormat.h"
#include "UI/AquariaUnlockView.h"

#define LOCTEXT_NAMESPACE "AquariaConstructionView"

namespace AquariaConstructionViewImpl
{
	/** "12 x 10 x 9 cm": width x depth x height, as aquarium sizes are given. */
	FText SizeText(const FVector& SizeCm)
	{
		using namespace AquariaUIFormat;
		return FText::Format(LOCTEXT("SizeFormat", "{0} x {1} x {2} cm"), Compact(SizeCm.Y, 1), Compact(SizeCm.X, 1), Compact(SizeCm.Z, 1));
	}

	FText KindText(const UAquariaScapeItemDefinition& Definition)
	{
		using namespace AquariaConstructionView;
		return Definition.IsPlant() && Definition.PlantZone != EAquariaPlantZone::None
			? FText::Format(LOCTEXT("PlantKind", "{0} · {1}"), CategoryName(Definition.Category), ZoneLabel(Definition.PlantZone))
			: CategoryName(Definition.Category);
	}
}

FText AquariaConstructionView::CategoryTitle(EAquariaScapeCategory Category)
{
	switch (Category)
	{
	case EAquariaScapeCategory::Rock:       return LOCTEXT("Rocks", "Rocks");
	case EAquariaScapeCategory::Driftwood:  return LOCTEXT("DriftwoodTitle", "Driftwood");
	case EAquariaScapeCategory::Plant:      return LOCTEXT("Plants", "Plants");
	case EAquariaScapeCategory::Decoration:
	default:                                return LOCTEXT("Decorations", "Decorations");
	}
}

FText AquariaConstructionView::CategoryName(EAquariaScapeCategory Category)
{
	switch (Category)
	{
	case EAquariaScapeCategory::Rock:       return LOCTEXT("Rock", "Rock");
	case EAquariaScapeCategory::Driftwood:  return LOCTEXT("Driftwood", "Driftwood");
	case EAquariaScapeCategory::Plant:      return LOCTEXT("Plant", "Plant");
	case EAquariaScapeCategory::Decoration:
	default:                                return LOCTEXT("Decoration", "Decoration");
	}
}

FText AquariaConstructionView::ZoneLabel(EAquariaPlantZone Zone)
{
	switch (Zone)
	{
	case EAquariaPlantZone::Foreground: return LOCTEXT("Foreground", "Foreground");
	case EAquariaPlantZone::Midground:  return LOCTEXT("Midground", "Midground");
	case EAquariaPlantZone::Background: return LOCTEXT("Background", "Background");
	default:                            return FText::GetEmpty();
	}
}

FAquariaConstructionViewInput AquariaConstructionView::MakeInput(const UAquariaConstructionComponent* Construction)
{
	FAquariaConstructionViewInput Input;
	const AAquariaTankActor* Tank = Construction && Construction->IsActive() ? Construction->GetTank() : nullptr;
	if (!Tank)
	{
		return Input;
	}
	Input.bActive = true;
	Input.Catalog = Tank->GetScapeCatalog();
	Input.Geometry = &Tank->Setup.Geometry;
	Input.Items = Tank->GetScapeItems();
	Input.Tool = Construction->GetTool();
	Input.SelectedItemId = Construction->GetSelectedItem();
	Input.Ghost = Construction->GetGhost();
	Input.bGhostShown = Construction->IsGhostShown();
	Input.Check = &Construction->GetGhostCheck();
	Input.bCanUndo = Tank->CanUndoScape();
	Input.bCanRedo = Tank->CanRedoScape();
	Input.bSnap = Construction->IsSnapping();
	if (const UAquariaSimulationSubsystem* Simulation = Tank->GetWorld() ? Tank->GetWorld()->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr)
	{
		Input.Progression = &Simulation->GetProgression();
		Input.Objectives = Simulation->GetObjectiveCatalog();
	}
	return Input;
}

FAquariaConstructionView AquariaConstructionView::Build(const FAquariaConstructionViewInput& Input)
{
	using namespace AquariaUIFormat;
	using namespace AquariaConstructionViewImpl;
	FAquariaConstructionView View;
	if (!Input.bActive)
	{
		return View;
	}
	View.bActive = true;
	View.Tool = Input.Tool;
	View.bCanUndo = Input.bCanUndo;
	View.bCanRedo = Input.bCanRedo;
	View.bSnap = Input.bSnap;
	View.SnapDetail = Input.bSnap
		? FText::Format(LOCTEXT("SnapOnDetail", "{0} cm grid, {1}° turns, {2}x sizes"),
			Compact(AquariaConstruction::SnapGridCm, 2), Compact(AquariaConstruction::SnapTurnStepDeg, 1), Compact(AquariaConstruction::SnapScaleStep, 2))
		: FText::Format(LOCTEXT("SnapOffDetail", "Fine steps: {0} cm, {1}°, {2}x"),
			Compact(AquariaConstruction::FineNudgeCm, 2), Compact(AquariaConstruction::FineTurnStepDeg, 1), Compact(AquariaConstruction::FineScaleStep, 2));
	View.ItemCount = FText::Format(LOCTEXT("ItemCount", "{0} of {1} items"), FText::AsNumber(Input.Items.Num()), FText::AsNumber(AquariaScapePlacement::MaxItemsPerTank));
	View.bFull = Input.Items.Num() >= AquariaScapePlacement::MaxItemsPerTank;
	// From the Help panel's controls (M35), which a test checks against the input set's keys.
	View.KeysHint = FText::FromString(AquariaHelp::ControlsLine({ EAquariaControlGroup::Construction }));

	// The item panel: every item the catalog offers, grouped by category.
	if (Input.Catalog)
	{
		for (const EAquariaScapeCategory Category : { EAquariaScapeCategory::Rock, EAquariaScapeCategory::Driftwood, EAquariaScapeCategory::Plant, EAquariaScapeCategory::Decoration })
		{
			FAquariaScapeCategoryView Group;
			Group.Category = Category;
			Group.Title = CategoryTitle(Category);
			for (const UAquariaScapeItemDefinition* Definition : Input.Catalog->Items)
			{
				if (!Definition || Definition->Category != Category)
				{
					continue;
				}
				FAquariaScapeCardView& Card = Group.Items.AddDefaulted_GetRef();
				Card.DefinitionId = Definition->ItemId;
				Card.Name = Definition->DisplayName.IsEmpty() ? NameFromId(Definition->ItemId) : Definition->DisplayName;
				const FText Size = SizeText(AquariaScapePlacement::GetSizeCm(*Definition, 1.0));
				Card.Detail = Definition->IsPlant() && Definition->PlantZone != EAquariaPlantZone::None
					? FText::Format(LOCTEXT("CardPlantDetail", "{0} · {1}"), ZoneLabel(Definition->PlantZone), Size)
					: Size;
				Card.Description = Definition->Description;
				Card.Color = Definition->Color;
				Card.bInHand = Input.Tool == EAquariaBuildTool::Place && Input.Ghost.DefinitionId == Definition->ItemId;
				const FAquariaUnlockView Lock = AquariaUnlockView::Make(Definition->Unlock, Input.Progression, Input.Objectives);
				Card.bLocked = !Lock.bUnlocked;
				Card.LockedReason = Lock.Reason;
				if (Card.bLocked)
				{
					Card.Detail = FText::Format(LOCTEXT("CardLockedDetail", "Locked · {0}"), Lock.Requirement);
				}
			}
			if (!Group.Items.IsEmpty())
			{
				View.Categories.Add(MoveTemp(Group));
			}
		}
	}

	// The subject: the item in hand, or the selected placed item.
	const bool bInHand = Input.Tool != EAquariaBuildTool::Select;
	const FAquariaScapeItemState* Selected = Input.SelectedItemId.IsValid()
		? Input.Items.FindByPredicate([&Input](const FAquariaScapeItemState& Item) { return Item.ItemId == Input.SelectedItemId; })
		: nullptr;
	const FAquariaScapeItemState* Subject = bInHand ? &Input.Ghost : Selected;
	const bool bJudged = bInHand && Input.bGhostShown && Input.Check;
	const bool bFits = bJudged && Input.Check->IsValid();
	if (bJudged)
	{
		View.Problems = Input.Check->Reasons;
	}
	View.bCanMove = !bInHand && Selected != nullptr;
	View.bCanDelete = Input.Tool != EAquariaBuildTool::Place && Selected != nullptr;

	const UAquariaScapeItemDefinition* Definition = Subject && Input.Catalog ? Input.Catalog->FindItem(Subject->DefinitionId) : nullptr;
	const FText Name = Definition ? (Definition->DisplayName.IsEmpty() ? NameFromId(Definition->ItemId) : Definition->DisplayName)
		: Subject ? NameFromId(Subject->DefinitionId) : FText::GetEmpty();

	switch (Input.Tool)
	{
	case EAquariaBuildTool::Place:
		View.Instruction = !Input.bGhostShown ? FText::Format(LOCTEXT("PointToPlace", "Point at the tank's floor to place {0}."), Name)
			: bFits ? FText::Format(LOCTEXT("ClickToPlace", "Click to place {0}. Esc stops placing."), Name)
			: FText::Format(LOCTEXT("CantStandPlace", "{0} can't stand here: move the cursor, turn it or change its size."), Name);
		break;
	case EAquariaBuildTool::Move:
		View.Instruction = bJudged && !bFits
			? FText::Format(LOCTEXT("CantStandMove", "{0} can't stand here: move the cursor, turn it or change its size. Esc puts it back."), Name)
			: FText::Format(LOCTEXT("ClickToMove", "Click where {0} should go. Esc puts it back."), Name);
		break;
	case EAquariaBuildTool::Select:
	default:
		View.Instruction = Selected
			? LOCTEXT("SelectedHint", "Turn, size or nudge it, move it (M) or remove it (Del). Click open water to deselect.")
			: LOCTEXT("PickHint", "Pick an item to place, or click one in the tank to select it.");
		break;
	}

	if (!Subject)
	{
		return View;
	}
	View.bHasSubject = true;
	View.bSubjectInHand = bInHand;
	View.SubjectName = Name;
	if (bInHand)
	{
		View.SubjectBand = !bJudged ? EAquariaWaterBand::Unknown : bFits ? EAquariaWaterBand::Safe : EAquariaWaterBand::Danger;
		View.SubjectStatus = !bJudged ? LOCTEXT("NoPlace", "No place yet") : bFits ? LOCTEXT("Fits", "Fits here") : LOCTEXT("CantStand", "Can't stand here");
	}
	else
	{
		View.SubjectBand = EAquariaWaterBand::Safe;
		View.SubjectStatus = LOCTEXT("Placed", "Placed");
	}
	if (!Definition)
	{
		View.SubjectKind = LOCTEXT("UnknownKind", "Not an item this tank offers");
		return View;
	}
	View.bCanAdjust = true;
	View.bCanNudge = !bInHand;
	View.SubjectKind = KindText(*Definition);
	View.Description = Definition->Description;

	View.Facts.Add({ LOCTEXT("SizeLabel", "Size"), FText::Format(LOCTEXT("SizeValue", "{0} (width x depth x height)"), SizeText(AquariaScapePlacement::GetSizeCm(*Definition, Subject->Scale))) });
	View.Facts.Add({ LOCTEXT("ScaleLabel", "Scale"), FText::Format(LOCTEXT("ScaleValue", "{0}x (from {1}x to {2}x)"),
		Compact(Subject->Scale, 2), Compact(Definition->MinScale, 2), Compact(Definition->MaxScale, 2)) });
	View.Facts.Add({ LOCTEXT("TurnLabel", "Turned"), FText::Format(LOCTEXT("TurnValue", "{0}°"), Compact(Subject->YawDeg, 1)) });
	// Where it stands, from the inside of the left and front glass (the item's centre). An item in
	// hand without a place has none.
	if (Input.Geometry && (!bInHand || Input.bGhostShown))
	{
		const FVector Position = bJudged ? Input.Check->Placed.PositionCm : Subject->PositionCm;
		View.Facts.Add({ LOCTEXT("PositionLabel", "Position"), FText::Format(LOCTEXT("PositionValue", "{0} cm from the left glass, {1} cm from the front"),
			Compact(FMath::Max(Position.Y + 0.5 * Input.Geometry->InteriorWidthCm, 0.0), 1), Compact(FMath::Max(Position.X + 0.5 * Input.Geometry->InteriorDepthCm, 0.0), 1)) });
	}
	return View;
}

#undef LOCTEXT_NAMESPACE
