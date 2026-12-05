#pragma once

#include "CoreMinimal.h"
#include "AquariaSimClock.generated.h"

/**
 * Fixed-step simulation clock, independent of render frame rate.
 *
 * Each frame, call Advance() with the real frame delta and then run the returned number of
 * simulation steps of StepSeconds each. Real time is converted to game time by TimeScale.
 * Large deltas (hitches, debugger pauses, alt-tab) are clamped, and catch-up work per frame is
 * capped; game time beyond the cap is dropped and counted in DroppedSeconds.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaSimClock
{
	GENERATED_BODY()

	/** Game seconds simulated by one fixed step. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clock")
	double StepSeconds = 60.0;

	/** Game seconds per real second (60 = one game minute per real second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clock")
	double TimeScale = 60.0;

	/** Longest real frame delta accepted, seconds. Longer deltas are clamped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clock")
	double MaxRealDeltaSeconds = 0.25;

	/** Most fixed steps returned by a single Advance() call. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clock")
	int32 MaxStepsPerAdvance = 240;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clock")
	bool bPaused = false;

	/** Game time received but not yet simulated, seconds (always < StepSeconds after Advance). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Clock")
	double AccumulatedSeconds = 0.0;

	/** Game time discarded by the catch-up cap, seconds (diagnostics). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Clock")
	double DroppedSeconds = 0.0;

	/** Accumulates a real frame delta and returns how many fixed steps to simulate now. */
	int32 Advance(double RealDeltaSeconds);
};
