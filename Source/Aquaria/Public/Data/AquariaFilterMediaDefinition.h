#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaFilterState.h"
#include "AquariaUnlocks.h"
#include "Data/AquariaDataTypes.h"
#include "AquariaFilterMediaDefinition.generated.h"

/**
 * One filter medium: what it is called, what it does and how to look after it, and its simulation
 * values (Spec: process, capture efficiency, capacities, chemical target). A filter model's slots
 * start with copies of media specs; the player swaps a slot's medium for another of the same
 * process from the tank's media catalog. Created from Data/filter_media.json by
 * Scripts/Editor/ImportContent.py.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaFilterMediaDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaDataStatus DataStatus = EAquariaDataStatus::Placeholder;

	/** What the medium does, shown when the player chooses media. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText Description;

	/** How to look after it (when to rinse or replace it), shown with the medium. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText CareNotes;

	/**
	 * Simulation values, with the stable MediaId (such as "media.activated_carbon"). Copied into a
	 * slot when the medium is installed; saves keep the copy.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	FAquariaMediaSlotSpec Spec;

	/** What a fresh one costs, whole coins (M18; a placeholder): paid when it goes into a slot, swapped in or as a replacement. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 PriceCoins = 0;

	/**
	 * What the player must achieve before it is offered (M20; a placeholder): a reputation reached
	 * and objectives completed. Empty: offered from the start.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression")
	FAquariaUnlockRule Unlock;

	FName GetMediaId() const { return Spec.MediaId; }

	/** Appends a readable message for every invalid value. Returns true if the medium is valid. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/** The filter media a tank offers, in display order. */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaFilterMediaCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaFilterMediaDefinition>> Media;

	/** The medium with this id, or null. */
	const UAquariaFilterMediaDefinition* FindMedium(FName MediaId) const;

	/** The media of one process (what a slot of that process can take), in catalog order. */
	TArray<const UAquariaFilterMediaDefinition*> GetMediaFor(EAquariaFilterProcess Process) const;

	/** Every medium valid, none missing, no id twice. Appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
