#pragma once

#include "CoreMinimal.h"
#include "AquariaFishState.generated.h"

/**
 * Simulation state of one individual fish (needs and waste only; movement is presentation).
 * Species-specific values arrive with species data in the vertical slice; M1 uses FAquariaSimTuning.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaFishState
{
	GENERATED_BODY()

	/** Stable identity for saves and UI. Never use the array index as identity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	FGuid FishId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	FName SpeciesId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double BodyMassG = 2.0;

	/** 0 = full, 1 = fully hungry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double Hunger = 0.5;

	/** Nitrogen from recent meals not yet excreted as ammonia, mg N. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double PendingExcretionMgN = 0.0;
};
