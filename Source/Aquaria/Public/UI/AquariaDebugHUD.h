#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AquariaTankState.h"
#include "UI/AquariaDebugText.h"
#include "AquariaDebugHUD.generated.h"

class AAquariaTankActor;
class UAquariaSimulationSubsystem;

/**
 * Temporary debug overlay for the vertical slice: the viewed tank's water chemistry, clarity,
 * filter condition, fish and the simulation clock, plus configuration problems and the
 * controls. F3 toggles it. The real UI panels replace it in M3.
 *
 * The text is rebuilt only when the simulation reports a change (steps, feeding, clock), not
 * every frame; see AquariaDebugText for the content. The HUD does not tick: the viewport draws
 * it every frame (DrawHUD).
 */
UCLASS()
class AQUARIA_API AAquariaDebugHUD : public AHUD
{
	GENERATED_BODY()

public:
	AAquariaDebugHUD();

	void SetOverlayVisible(bool bVisible) { bOverlayVisible = bVisible; }
	bool IsOverlayVisible() const { return bOverlayVisible; }

	/** The overlay text for the current state (rebuilt if something changed since the last call). */
	const TArray<FAquariaDebugLine>& GetLines();

	/** The tank the owning player's camera looks at, or null. */
	AAquariaTankActor* GetViewedTank() const;

	// AHUD
	virtual void DrawHUD() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UAquariaSimulationSubsystem* GetSimulationSubsystem() const;
	void MarkDirty() { bLinesDirty = true; }
	void HandleTankStepped(const FGuid& TankId, const FAquariaStepReport& Report);
	void HandleTankChanged(const FGuid& TankId);
	void HandleTankFed(const FGuid& TankId, const FAquariaFeedResult& Result);

	bool bOverlayVisible = true;
	bool bLinesDirty = true;
	TWeakObjectPtr<AAquariaTankActor> LinesTank;
	TArray<FAquariaDebugLine> Lines;

	/** The most recent feeding of each tank this session. */
	TMap<FGuid, FAquariaFeedResult> LastFeedings;

	FDelegateHandle SteppedHandle;
	FDelegateHandle ChangedHandle;
	FDelegateHandle FedHandle;
	FDelegateHandle ClockHandle;
};
