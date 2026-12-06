#include "Scape/AquariaConstructionComponent.h"

#include "AquariaTankState.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaUIFormat.h"
#include "UI/AquariaUnlockView.h"

#define LOCTEXT_NAMESPACE "AquariaConstruction"

UAquariaConstructionComponent::UAquariaConstructionComponent()
{
	// Ticks only while an item is in hand, to follow the cursor.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

bool UAquariaConstructionComponent::IsActive() const
{
	return Tank.IsValid() && Tank->IsRunningInSimulation();
}

bool UAquariaConstructionComponent::Begin(AAquariaTankActor* InTank)
{
	if (IsActive() && Tank.Get() == InTank)
	{
		return true;
	}
	Leave(false);
	if (!InTank || !InTank->IsRunningInSimulation())
	{
		Say(LOCTEXT("NoTank", "There is no running aquarium in view to build in."));
		return false;
	}
	const UAquariaScapeCatalog* Catalog = InTank->GetScapeCatalog();
	if (!Catalog || Catalog->Items.IsEmpty())
	{
		Say(LOCTEXT("NoCatalog", "This aquarium offers no aquascape items to place."));
		return false;
	}
	Tank = InTank;
	Tool = EAquariaBuildTool::Select;
	Selected.Invalidate();
	bGhostOnFloor = false;
	BindTank();
	Say(LOCTEXT("Begin", "Construction mode: pick an item to place, or click a placed one to select it."));
	Changed();
	return true;
}

void UAquariaConstructionComponent::End()
{
	Leave(true);
}

void UAquariaConstructionComponent::Leave(bool bSay)
{
	const bool bWasActive = !Tank.IsExplicitlyNull();
	UnbindTank();
	SetTool(EAquariaBuildTool::Select);
	if (AAquariaTankActor* Current = Tank.Get())
	{
		Current->SetSelectedScapeItem(FGuid());
	}
	Tank.Reset();
	Selected.Invalidate();
	bGhostOnFloor = false;
	GhostCheck = FAquariaScapeCheck();
	if (bWasActive)
	{
		if (bSay)
		{
			Say(LOCTEXT("Left", "Left construction mode."));
		}
		Changed();
	}
}

void UAquariaConstructionComponent::BindTank()
{
	UWorld* World = GetWorld();
	if (UAquariaSimulationSubsystem* Simulation = World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr)
	{
		ScapeChangedHandle = Simulation->OnScapeChanged.AddUObject(this, &UAquariaConstructionComponent::HandleScapeChanged);
		TankReplacedHandle = Simulation->OnTankReplaced.AddUObject(this, &UAquariaConstructionComponent::HandleTankReplaced);
	}
}

void UAquariaConstructionComponent::UnbindTank()
{
	UWorld* World = GetWorld();
	if (UAquariaSimulationSubsystem* Simulation = World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr)
	{
		Simulation->OnScapeChanged.Remove(ScapeChangedHandle);
		Simulation->OnTankReplaced.Remove(TankReplacedHandle);
	}
	ScapeChangedHandle.Reset();
	TankReplacedHandle.Reset();
}

void UAquariaConstructionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Leave(false);
	Super::EndPlay(EndPlayReason);
}

void UAquariaConstructionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsActive())
	{
		End();
		return;
	}
	if (Tool == EAquariaBuildTool::Select)
	{
		SetComponentTickEnabled(false);
		return;
	}
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	FVector Origin;
	FVector Direction;
	if (Controller && Controller->DeprojectMousePositionToWorld(Origin, Direction)
		&& (!Origin.Equals(LastAimOrigin, 1e-3) || !Direction.Equals(LastAimDirection, 1e-7)))
	{
		AimAlongRay(Origin, Direction);
	}
}

const UAquariaScapeItemDefinition* UAquariaConstructionComponent::FindDefinition(FName DefinitionId) const
{
	const UAquariaScapeCatalog* Catalog = Tank.IsValid() ? Tank->GetScapeCatalog() : nullptr;
	return Catalog ? Catalog->FindItem(DefinitionId) : nullptr;
}

FText UAquariaConstructionComponent::GetItemName(FName DefinitionId) const
{
	const UAquariaScapeItemDefinition* Definition = FindDefinition(DefinitionId);
	return Definition ? Definition->DisplayName : FText::FromName(DefinitionId);
}

const FAquariaScapeItemState* UAquariaConstructionComponent::FindSelected() const
{
	const FAquariaTankState* State = Tank.IsValid() && Selected.IsValid() ? Tank->GetSimulationState() : nullptr;
	return State ? State->FindScapeItem(Selected) : nullptr;
}

void UAquariaConstructionComponent::SetTool(EAquariaBuildTool NewTool)
{
	Tool = NewTool;
	SetComponentTickEnabled(NewTool != EAquariaBuildTool::Select);
	// The next tick aims along the cursor even if it did not move.
	LastAimOrigin = FVector(TNumericLimits<double>::Max());
	if (AAquariaTankActor* Current = Tank.Get())
	{
		Current->SetHiddenScapeItem(NewTool == EAquariaBuildTool::Move ? Selected : FGuid());
		if (NewTool == EAquariaBuildTool::Select)
		{
			Current->HideScapeGhost();
		}
	}
	if (NewTool == EAquariaBuildTool::Select)
	{
		GhostCheck = FAquariaScapeCheck();
	}
}

void UAquariaConstructionComponent::DropTool()
{
	if (Tool != EAquariaBuildTool::Select)
	{
		SetTool(EAquariaBuildTool::Select);
	}
}

void UAquariaConstructionComponent::UpdateGhost()
{
	AAquariaTankActor* Current = Tank.Get();
	if (!Current)
	{
		return;
	}
	if (Tool == EAquariaBuildTool::Select || !bGhostOnFloor)
	{
		GhostCheck = FAquariaScapeCheck();
		Current->HideScapeGhost();
		return;
	}
	GhostCheck = Current->CheckScapeItem(Ghost);
	Ghost.PositionCm.Z = GhostCheck.Placed.PositionCm.Z;
	Ghost.YawDeg = GhostCheck.Placed.YawDeg;
	Current->ShowScapeGhost(GhostCheck.Placed, GhostCheck.IsValid());
}

bool UAquariaConstructionComponent::BeginPlacing(FName DefinitionId)
{
	if (!IsActive())
	{
		return false;
	}
	const UAquariaScapeItemDefinition* Definition = FindDefinition(DefinitionId);
	if (!Definition)
	{
		Say(FText::Format(LOCTEXT("NotOffered", "\"{0}\" is not an aquascape item this tank offers."), FText::FromName(DefinitionId)));
		return false;
	}
	// A locked item cannot be taken in hand (M20); items already in the tank can still be moved.
	FText LockedReason;
	if (IsLocked(*Definition, LockedReason))
	{
		Say(FText::Format(LOCTEXT("Locked", "{0} is locked. {1}"), Definition->DisplayName, LockedReason));
		return false;
	}
	// A new item takes the place of the one in hand, so switching items keeps the spot.
	const bool bKeepSpot = Tool != EAquariaBuildTool::Select && bGhostOnFloor;
	const FVector Spot = Ghost.PositionCm;
	DropTool();
	Selected.Invalidate();
	Tank->SetSelectedScapeItem(FGuid());

	Ghost = FAquariaScapeItemState();
	Ghost.ItemId = FGuid::NewGuid();
	Ghost.DefinitionId = DefinitionId;
	Ghost.YawDeg = NextYawDeg;
	Ghost.Scale = AquariaConstruction::StepScale(*Definition, 1.0, 0, bSnap);
	Ghost.PositionCm = bKeepSpot ? Spot : FVector::ZeroVector;
	bGhostOnFloor = bKeepSpot;
	SetTool(EAquariaBuildTool::Place);
	UpdateGhost();
	Say(FText::Format(LOCTEXT("Placing", "Placing {0}: click the tank's floor to place it. Esc stops."), Definition->DisplayName));
	Changed();
	return true;
}

bool UAquariaConstructionComponent::BeginMoving()
{
	const FAquariaScapeItemState* Item = IsActive() ? FindSelected() : nullptr;
	if (!Item)
	{
		Say(LOCTEXT("NothingToMove", "Select an item to move first."));
		return false;
	}
	if (Tool == EAquariaBuildTool::Move)
	{
		return false;
	}
	Ghost = *Item;
	bGhostOnFloor = true;
	SetTool(EAquariaBuildTool::Move);
	UpdateGhost();
	Say(FText::Format(LOCTEXT("Moving", "Moving {0}: click where it should go. Esc puts it back."), GetItemName(Ghost.DefinitionId)));
	Changed();
	return true;
}

bool UAquariaConstructionComponent::AimAlongRay(const FVector& WorldOrigin, const FVector& WorldDirection)
{
	if (!IsActive() || Tool == EAquariaBuildTool::Select)
	{
		return false;
	}
	LastAimOrigin = WorldOrigin;
	LastAimDirection = WorldDirection;
	FVector LocalOrigin;
	FVector LocalRay;
	FVector2D Point;
	const bool bOnFloor = Tank->WorldRayToLocal(WorldOrigin, WorldDirection, MaxReachCm, LocalOrigin, LocalRay)
		&& AquariaConstruction::RayToFloor(Tank->Setup.Geometry, LocalOrigin, LocalRay, Point);
	if (!bOnFloor && Tool == EAquariaBuildTool::Move)
	{
		// An item being moved stays where it was last aimed, so it never vanishes.
		return false;
	}
	const FVector Before = Ghost.PositionCm;
	const bool bWasOnFloor = bGhostOnFloor;
	if (bOnFloor)
	{
		FVector2D Snapped = AquariaConstruction::SnapPosition(Point, bSnap);
		if (const UAquariaScapeItemDefinition* Definition = FindDefinition(Ghost.DefinitionId))
		{
			// Items stop at the glass: pointing at the foot of the back glass stands the item in front of it.
			FAquariaScapeItemState AtOrigin = Ghost;
			AtOrigin.PositionCm = FVector::ZeroVector;
			Snapped = AquariaConstruction::KeepInsideGlass(Tank->Setup.Geometry, AquariaScapePlacement::GetFootprint(*Definition, AtOrigin).GetBounds(), Snapped, bSnap);
		}
		Ghost.PositionCm.X = Snapped.X;
		Ghost.PositionCm.Y = Snapped.Y;
	}
	bGhostOnFloor = bOnFloor;
	if (bWasOnFloor != bGhostOnFloor || Before.X != Ghost.PositionCm.X || Before.Y != Ghost.PositionCm.Y)
	{
		UpdateGhost();
		Changed();
	}
	return bOnFloor;
}

bool UAquariaConstructionComponent::ClickAlongRay(const FVector& WorldOrigin, const FVector& WorldDirection)
{
	if (!IsActive())
	{
		return false;
	}
	if (Tool != EAquariaBuildTool::Select)
	{
		// An unmoved cursor keeps the item where it is: nudged with the arrow keys, perhaps.
		if (!WorldOrigin.Equals(LastAimOrigin, 1e-3) || !WorldDirection.Equals(LastAimDirection, 1e-7))
		{
			AimAlongRay(WorldOrigin, WorldDirection);
		}
		return Commit();
	}
	FVector LocalOrigin;
	FVector LocalRay;
	FGuid Hit;
	if (Tank->WorldRayToLocal(WorldOrigin, WorldDirection, MaxReachCm, LocalOrigin, LocalRay))
	{
		Hit = AquariaConstruction::FindItemAlongRay(Tank->GetScapeCatalog(), Tank->GetScapeItems(), LocalOrigin, LocalRay, 1.0);
	}
	SelectItem(Hit);
	return Hit.IsValid();
}

bool UAquariaConstructionComponent::Commit()
{
	if (!IsActive() || Tool == EAquariaBuildTool::Select)
	{
		return false;
	}
	const FText Name = GetItemName(Ghost.DefinitionId);
	// A new item is placed only while unlocked (M20): a load can take back what the player had reached.
	FText LockedReason;
	const UAquariaScapeItemDefinition* Definition = Tool == EAquariaBuildTool::Place ? FindDefinition(Ghost.DefinitionId) : nullptr;
	if (Definition && IsLocked(*Definition, LockedReason))
	{
		DropTool();
		Say(FText::Format(LOCTEXT("Locked", "{0} is locked. {1}"), Name, LockedReason));
		Changed();
		return false;
	}
	if (!bGhostOnFloor)
	{
		Say(FText::Format(LOCTEXT("PointAtFloor", "Point at the tank's floor to place {0}."), Name));
		return false;
	}
	FAquariaScapeCheck Check;
	if (!Tank->PlaceScapeItem(Ghost, Check))
	{
		GhostCheck = Check;
		Say(Check.Reasons.IsEmpty() ? FText::Format(LOCTEXT("CannotStand", "{0} can't stand here."), Name) : Check.Reasons[0]);
		return false;
	}
	if (Tool == EAquariaBuildTool::Place)
	{
		// The next one of the same kind is in hand at once, turned the same way.
		NextYawDeg = Ghost.YawDeg;
		Ghost.ItemId = FGuid::NewGuid();
		UpdateGhost();
		Say(FText::Format(LOCTEXT("Placed", "Placed {0}. Click to place another; Esc stops."), Name));
	}
	else
	{
		SetTool(EAquariaBuildTool::Select);
		Tank->SetSelectedScapeItem(Selected);
		Say(FText::Format(LOCTEXT("Moved", "Moved {0}."), Name));
	}
	Changed();
	return true;
}

bool UAquariaConstructionComponent::SelectItem(const FGuid& ItemId)
{
	if (!IsActive())
	{
		return false;
	}
	DropTool();
	const FAquariaTankState* State = Tank->GetSimulationState();
	Selected = ItemId.IsValid() && State && State->FindScapeItem(ItemId) ? ItemId : FGuid();
	Tank->SetSelectedScapeItem(Selected);
	Changed();
	return Selected.IsValid();
}

bool UAquariaConstructionComponent::Adjust(TFunctionRef<void(FAquariaScapeItemState&)> Change, const FText& UnchangedMessage)
{
	if (!IsActive())
	{
		return false;
	}
	if (Tool != EAquariaBuildTool::Select)
	{
		const FAquariaScapeItemState Before = Ghost;
		Change(Ghost);
		if (Ghost == Before)
		{
			Say(UnchangedMessage);
			return false;
		}
		if (Tool == EAquariaBuildTool::Place)
		{
			NextYawDeg = Ghost.YawDeg;
		}
		UpdateGhost();
		Changed();
		return true;
	}
	const FAquariaScapeItemState* Item = FindSelected();
	if (!Item)
	{
		Say(LOCTEXT("NothingSelected", "Select an item first, or pick one to place."));
		return false;
	}
	FAquariaScapeItemState Candidate = *Item;
	Change(Candidate);
	if (Candidate == *Item)
	{
		Say(UnchangedMessage);
		return false;
	}
	FAquariaScapeCheck Check;
	if (!Tank->PlaceScapeItem(Candidate, Check))
	{
		Say(Check.Reasons.IsEmpty() ? FText::Format(LOCTEXT("CannotChange", "{0} can't be changed that way here."), GetItemName(Candidate.DefinitionId)) : Check.Reasons[0]);
		return false;
	}
	Changed();
	return true;
}

bool UAquariaConstructionComponent::Turn(int32 Steps)
{
	const bool bSnapNow = bSnap;
	return Adjust([Steps, bSnapNow](FAquariaScapeItemState& Item) { Item.YawDeg = AquariaConstruction::TurnYaw(Item.YawDeg, Steps, bSnapNow); }, FText::GetEmpty());
}

bool UAquariaConstructionComponent::Resize(int32 Steps)
{
	const FAquariaScapeItemState* Item = Tool != EAquariaBuildTool::Select ? &Ghost : FindSelected();
	const UAquariaScapeItemDefinition* Definition = Item ? FindDefinition(Item->DefinitionId) : nullptr;
	if (!Definition)
	{
		return Adjust([](FAquariaScapeItemState&) {}, LOCTEXT("NothingSelected", "Select an item first, or pick one to place."));
	}
	const double Limit = Steps > 0 ? Definition->MaxScale : Definition->MinScale;
	const FText AtLimit = FText::Format(Steps > 0
		? LOCTEXT("AtLargest", "{0} is at its largest size ({1}x).")
		: LOCTEXT("AtSmallest", "{0} is at its smallest size ({1}x)."), Definition->DisplayName, AquariaUIFormat::Compact(Limit, 2));
	const bool bSnapNow = bSnap;
	return Adjust([Definition, Steps, bSnapNow](FAquariaScapeItemState& Item) { Item.Scale = AquariaConstruction::StepScale(*Definition, Item.Scale, Steps, bSnapNow); }, AtLimit);
}

bool UAquariaConstructionComponent::Nudge(const FVector2D& Direction)
{
	const bool bSnapNow = bSnap;
	return Adjust([&Direction, bSnapNow](FAquariaScapeItemState& Item)
	{
		const double Step = bSnapNow ? AquariaConstruction::SnapNudgeCm : AquariaConstruction::FineNudgeCm;
		const FVector2D Moved = AquariaConstruction::SnapPosition(FVector2D(Item.PositionCm.X, Item.PositionCm.Y) + Direction * Step, bSnapNow);
		Item.PositionCm.X = Moved.X;
		Item.PositionCm.Y = Moved.Y;
	}, FText::GetEmpty());
}

bool UAquariaConstructionComponent::DeleteSelected()
{
	if (!IsActive())
	{
		return false;
	}
	if (Tool == EAquariaBuildTool::Place)
	{
		// The new item in hand is not placed yet: putting it away is all there is to remove.
		DropTool();
		Say(LOCTEXT("StoppedPlacing", "Stopped placing."));
		Changed();
		return true;
	}
	const FAquariaScapeItemState* Item = FindSelected();
	if (!Item)
	{
		Say(LOCTEXT("NothingToRemove", "Select an item to remove first."));
		return false;
	}
	const FGuid ItemId = Item->ItemId;
	const FText Name = GetItemName(Item->DefinitionId);
	if (!Tank->RemoveScapeItem(ItemId))
	{
		Say(FText::Format(LOCTEXT("NotRemoved", "{0} could not be removed: the aquarium refused the change (the log says why)."), Name));
		return false;
	}
	DropTool();
	Selected.Invalidate();
	Tank->SetSelectedScapeItem(FGuid());
	Say(FText::Format(LOCTEXT("Removed", "Removed {0}. Ctrl+Z brings it back."), Name));
	Changed();
	return true;
}

bool UAquariaConstructionComponent::StepHistory(bool bUndo)
{
	if (!IsActive())
	{
		return false;
	}
	if (!(bUndo ? Tank->CanUndoScape() : Tank->CanRedoScape()))
	{
		Say(bUndo ? LOCTEXT("NothingToUndo", "Nothing to undo.") : LOCTEXT("NothingToRedo", "Nothing to redo."));
		return false;
	}
	// The item being moved goes back first: the history describes the aquascape as it stands.
	if (Tool == EAquariaBuildTool::Move)
	{
		DropTool();
	}
	if (!(bUndo ? Tank->UndoScape() : Tank->RedoScape()))
	{
		Say(LOCTEXT("HistoryLost", "That change can't be taken back any more: the aquascape was changed another way since. The undo history was cleared."));
		Changed();
		return false;
	}
	Say(bUndo ? LOCTEXT("Undone", "Undone.") : LOCTEXT("Redone", "Redone."));
	Changed();
	return true;
}

bool UAquariaConstructionComponent::Cancel()
{
	if (Tool != EAquariaBuildTool::Select)
	{
		const bool bWasMoving = Tool == EAquariaBuildTool::Move;
		DropTool();
		Say(bWasMoving ? LOCTEXT("PutBack", "Put back where it was.") : LOCTEXT("StoppedPlacing", "Stopped placing."));
		Changed();
		return true;
	}
	if (Selected.IsValid())
	{
		SelectItem(FGuid());
		return true;
	}
	if (!Tank.IsExplicitlyNull())
	{
		End();
		return true;
	}
	return false;
}

void UAquariaConstructionComponent::ToggleSnap()
{
	bSnap = !bSnap;
	Say(bSnap
		? LOCTEXT("SnapOn", "Snapping on: a 1 cm grid, 15 degree turns and 0.1x sizes.")
		: LOCTEXT("SnapOff", "Snapping off: fine steps of 1 degree, 0.02x and 0.2 cm."));
	Changed();
}

bool UAquariaConstructionComponent::Execute(EAquariaBuildCommand Command)
{
	if (!IsActive())
	{
		return false;
	}
	switch (Command)
	{
	case EAquariaBuildCommand::TurnLeft: return Turn(-1);
	case EAquariaBuildCommand::TurnRight: return Turn(1);
	case EAquariaBuildCommand::Smaller: return Resize(-1);
	case EAquariaBuildCommand::Larger: return Resize(1);
	// From the front: right is +Y (the tank's width), back is +X (its depth).
	case EAquariaBuildCommand::NudgeLeft: return Nudge(FVector2D(0.0, -1.0));
	case EAquariaBuildCommand::NudgeRight: return Nudge(FVector2D(0.0, 1.0));
	case EAquariaBuildCommand::NudgeBack: return Nudge(FVector2D(1.0, 0.0));
	case EAquariaBuildCommand::NudgeFront: return Nudge(FVector2D(-1.0, 0.0));
	case EAquariaBuildCommand::Move: return BeginMoving();
	case EAquariaBuildCommand::Delete: return DeleteSelected();
	case EAquariaBuildCommand::Undo: return StepHistory(true);
	case EAquariaBuildCommand::Redo: return StepHistory(false);
	case EAquariaBuildCommand::Cancel: return Cancel();
	case EAquariaBuildCommand::ToggleSnap: ToggleSnap(); return true;
	default: return false;
	}
}

void UAquariaConstructionComponent::HandleScapeChanged(const FGuid& ChangedTankId)
{
	AAquariaTankActor* Current = Tank.Get();
	if (!Current || ChangedTankId != Current->GetActiveTankId())
	{
		return;
	}
	if (Selected.IsValid() && !FindSelected())
	{
		// Undone, or gone with a load.
		if (Tool == EAquariaBuildTool::Move)
		{
			SetTool(EAquariaBuildTool::Select);
		}
		Selected.Invalidate();
		Current->SetSelectedScapeItem(FGuid());
	}
	UpdateGhost();
	Changed();
}

void UAquariaConstructionComponent::HandleTankReplaced(const FGuid& ReplacedTankId)
{
	const AAquariaTankActor* Current = Tank.Get();
	if (Current && ReplacedTankId == Current->GetActiveTankId() && Tool == EAquariaBuildTool::Move)
	{
		// Putting it down would write the item as it was before the load over the loaded one.
		DropTool();
		Say(LOCTEXT("LoadedWhileMoving", "The aquarium was loaded: the item being moved was put back as it was saved."));
	}
	// The loaded game may not have unlocked the item in hand (M20).
	const UAquariaScapeItemDefinition* InHand = Current && ReplacedTankId == Current->GetActiveTankId() && Tool == EAquariaBuildTool::Place ? FindDefinition(Ghost.DefinitionId) : nullptr;
	FText LockedReason;
	if (InHand && IsLocked(*InHand, LockedReason))
	{
		DropTool();
		Say(FText::Format(LOCTEXT("LoadedLocked", "The aquarium was loaded: {0} is locked in it and was put away. {1}"), InHand->DisplayName, LockedReason));
	}
	HandleScapeChanged(ReplacedTankId);
}

bool UAquariaConstructionComponent::IsLocked(const UAquariaScapeItemDefinition& Definition, FText& OutReason) const
{
	const AAquariaTankActor* Current = Tank.Get();
	const UAquariaSimulationSubsystem* Simulation = Current && Current->GetWorld() ? Current->GetWorld()->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
	if (!Simulation)
	{
		return false;
	}
	const FAquariaUnlockView Lock = AquariaUnlockView::Make(Definition.Unlock, &Simulation->GetProgression(), Simulation->GetObjectiveCatalog());
	OutReason = Lock.Reason;
	return !Lock.bUnlocked;
}

void UAquariaConstructionComponent::Say(const FText& Message)
{
	LastMessage = Message;
	if (!Message.IsEmpty())
	{
		OnMessage.Broadcast(Message);
	}
}

#undef LOCTEXT_NAMESPACE
