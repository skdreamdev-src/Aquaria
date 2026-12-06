#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AquariaScapeState.h"
#include "Scape/AquariaConstruction.h"
#include "Scape/AquariaScapePlacement.h"
#include "AquariaConstructionComponent.generated.h"

class AAquariaTankActor;
class UAquariaScapeItemDefinition;

DECLARE_MULTICAST_DELEGATE(FAquariaOnConstructionChanged);
DECLARE_MULTICAST_DELEGATE_OneParam(FAquariaOnConstructionMessage, const FText& /*Message*/);

/**
 * Construction mode for the tank in view, on the player controller: takes a new aquascape item in
 * hand (Place) or a placed one (Move), follows the cursor with its ghost, places it where the
 * rules allow, and selects, turns, sizes, nudges and removes items. Every change goes through the
 * tank actor, so it is checked by AquariaScapePlacement and can be undone.
 *
 * The ghost follows the cursor's ray to the tank's floor (AquariaConstruction::RayToFloor) each
 * frame while an item is in hand; the component ticks only then. Snapping (on by default) moves
 * items on a 1 cm grid and turns and sizes them in steps of 15 degrees and 0.1x; off, the steps
 * are 1 degree, 0.02x and 0.2 cm nudges.
 *
 * OnChanged tells the HUD to show the new state (at its own refresh rate); OnMessage carries what
 * the player should read: a refusal's reason, or what a command did.
 */
UCLASS(ClassGroup = (Aquaria))
class AQUARIA_API UAquariaConstructionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAquariaConstructionComponent();

	/** How far a click reaches into the scene to find an item, cm (the floor is found at any distance along the cursor's ray). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Construction", meta = (ClampMin = "100"))
	double MaxReachCm = 5000.0;

	/** Starts construction mode in Tank. Returns false, with a message, if the tank isn't running or offers no items. */
	bool Begin(AAquariaTankActor* InTank);

	/** Leaves construction mode, saying so: what is in hand is put back, the markers are hidden. */
	void End();

	/** True while construction mode runs in a live tank. */
	bool IsActive() const;
	AAquariaTankActor* GetTank() const { return Tank.Get(); }

	EAquariaBuildTool GetTool() const { return Tool; }

	/** The selected placed item, or an invalid id. */
	const FGuid& GetSelectedItem() const { return Selected; }

	/** The item in hand (Place or Move) and where it would stand. */
	const FAquariaScapeItemState& GetGhost() const { return Ghost; }

	/** True when an item is in hand and the cursor points at the floor, so its ghost is shown. */
	bool IsGhostShown() const { return Tool != EAquariaBuildTool::Select && bGhostOnFloor; }

	/** What the placement rules say about the item in hand where it is. */
	const FAquariaScapeCheck& GetGhostCheck() const { return GhostCheck; }

	bool IsSnapping() const { return bSnap; }

	/** The last message given (for tests and diagnostics). */
	const FText& GetLastMessage() const { return LastMessage; }

	/** Takes a new item of this definition in hand. Returns false if the tank's catalog lacks it. */
	bool BeginPlacing(FName DefinitionId);

	/** Takes the selected item in hand to move it. Returns false if nothing is selected. */
	bool BeginMoving();

	/**
	 * Points the item in hand along a world-space ray (the cursor's). Returns true if it points at
	 * the floor. The item is kept inside the glass (AquariaConstruction::KeepInsideGlass).
	 */
	bool AimAlongRay(const FVector& WorldOrigin, const FVector& WorldDirection);

	/**
	 * A click along a world-space ray: places the new item in hand (and takes the next one), puts
	 * down the item being moved, or selects the item under the ray (none clears the selection).
	 * With an item in hand, a click along the ray last aimed along (the cursor hasn't moved) places
	 * it where it is, so a nudge with the arrow keys is kept. Returns true if something was placed,
	 * put down or selected.
	 */
	bool ClickAlongRay(const FVector& WorldOrigin, const FVector& WorldDirection);

	/** Selects a placed item (an invalid id clears the selection). Puts back anything in hand. */
	bool SelectItem(const FGuid& ItemId);

	/** Carries out a command. Returns true if it changed something. */
	bool Execute(EAquariaBuildCommand Command);

	FAquariaOnConstructionChanged OnChanged;
	FAquariaOnConstructionMessage OnMessage;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	const UAquariaScapeItemDefinition* FindDefinition(FName DefinitionId) const;
	FText GetItemName(FName DefinitionId) const;
	/** Whether the player has not unlocked the item yet (M20), with what unlocks it; false without a simulation. */
	bool IsLocked(const UAquariaScapeItemDefinition& Definition, FText& OutReason) const;
	/** The selected item's state, or null. */
	const FAquariaScapeItemState* FindSelected() const;
	/** Checks the item in hand and shows its ghost. */
	void UpdateGhost();
	/** Puts down the item in hand (Place or Move) where it is. */
	bool Commit();
	/** Puts back what is in hand without placing it. */
	void DropTool();
	/** Changes the item in hand, or the selected placed item through the tank (refused with a reason if it can't stand so). */
	bool Adjust(TFunctionRef<void(FAquariaScapeItemState&)> Change, const FText& UnchangedMessage);
	bool Turn(int32 Steps);
	bool Resize(int32 Steps);
	bool Nudge(const FVector2D& Direction);
	bool DeleteSelected();
	bool StepHistory(bool bUndo);
	bool Cancel();
	void ToggleSnap();
	/** The tank's aquascape changed (an edit or an undo): drops a selection that is gone and checks the item in hand again. */
	void HandleScapeChanged(const FGuid& TankId);
	/** A load replaced the tank's state: an item being moved is put back (its ghost holds the state before the load), then as HandleScapeChanged. */
	void HandleTankReplaced(const FGuid& TankId);
	/** Leaves construction mode; with bSay, tells the player. */
	void Leave(bool bSay);
	void BindTank();
	void UnbindTank();
	void SetTool(EAquariaBuildTool NewTool);
	void Say(const FText& Message);
	void Changed() { OnChanged.Broadcast(); }

	TWeakObjectPtr<AAquariaTankActor> Tank;
	EAquariaBuildTool Tool = EAquariaBuildTool::Select;
	FGuid Selected;
	FAquariaScapeItemState Ghost;
	FAquariaScapeCheck GhostCheck;
	bool bGhostOnFloor = false;
	bool bSnap = true;
	/** The turn the next new item starts with: the last one placed. */
	double NextYawDeg = 0.0;
	/** The cursor ray last aimed along, so an unmoved cursor costs nothing. */
	FVector LastAimOrigin = FVector(TNumericLimits<double>::Max());
	FVector LastAimDirection = FVector::ZeroVector;
	FText LastMessage;
	FDelegateHandle ScapeChangedHandle;
	FDelegateHandle TankReplacedHandle;
};
