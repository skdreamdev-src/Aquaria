#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaFilterState.h"
#include "AquariaUnlocks.h"
#include "Data/AquariaDataTypes.h"
#include "AquariaFilterModelDefinition.generated.h"

/**
 * One filter product: identity, simulation values (flow, power, media) and the size of its
 * compact placeholder visual. Created from Data/filter_models.json by
 * Scripts/Editor/ImportContent.py.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaFilterModelDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaDataStatus DataStatus = EAquariaDataStatus::Placeholder;

	/** Where the values come from and how far they have been checked. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText SourceNotes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaFilterType FilterType = EAquariaFilterType::Canister;

	/**
	 * Simulation values: stable ModelId (e.g. "filter.compact_canister"), flow, power, rated tank
	 * volume and media slots. Copied into the filter's state when it is installed.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	FAquariaFilterModelSpec Spec;

	/** Outer size of the filter body, cm (X depth, Y width, Z height). Keep it compact. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FVector FootprintCm = FVector(20.0, 20.0, 32.0);

	/** Radius of the intake pipe inside the tank, cm (fish swim around it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "0.3", ClampMax = "5"))
	double IntakePipeRadiusCm = 2.0;

	/** Radius of the return (outlet) pipe inside the tank, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "0.3", ClampMax = "5"))
	double OutletPipeRadiusCm = 1.2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor BodyColor = FLinearColor(0.03f, 0.03f, 0.032f);

	/** How the player maintains this filter, shown to the player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care", meta = (MultiLine = "true"))
	FText MaintenanceNotes;

	/** What it costs, whole coins (M18; a placeholder): paid when the player swaps it in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 PriceCoins = 0;

	/** What servicing its pump costs, whole coins (M18; a placeholder): a new impeller. 0 for a filter with no pump. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 ServiceCoins = 0;

	/**
	 * What the player must achieve before it is offered (M20; a placeholder): a reputation reached
	 * and objectives completed. Empty: offered from the start.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression")
	FAquariaUnlockRule Unlock;

	FName GetModelId() const { return Spec.ModelId; }

	/** Appends a readable message for every invalid value. Returns true if the model is valid. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
