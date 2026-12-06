#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaObjectiveState.h"
#include "Data/AquariaDataTypes.h"
#include "AquariaObjectiveDefinition.generated.h"

/**
 * One objective (M19): what the player is asked to do, in words, and its condition and reward
 * (Spec, which the simulation checks). Created from Data/objectives.json by
 * Scripts/Editor/ImportContent.py.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaObjectiveDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Its name in the Goals panel ("A cycled filter"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaDataStatus DataStatus = EAquariaDataStatus::Placeholder;

	/** What it asks, shown under its name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText Description;

	/** How to get there, shown while it is open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText Hint;

	/** Its id, condition, requirements and reward. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FAquariaObjectiveSpec Spec;

	FName GetObjectiveId() const { return Spec.ObjectiveId; }

	/** Appends a readable message for every invalid value (the words set, the spec valid). Returns true if the definition is valid. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/** The objectives the game offers (M19), in the Goals panel's order. */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaObjectiveCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaObjectiveDefinition>> Objectives;

	/** The objective with this id, or null. */
	const UAquariaObjectiveDefinition* FindObjective(FName ObjectiveId) const;

	/** The catalog's objectives, in catalog order (missing entries skipped). */
	TArray<const UAquariaObjectiveDefinition*> GetObjectives() const;

	/** Their specs, in catalog order (missing entries skipped), for the simulation. */
	TArray<FAquariaObjectiveSpec> GetSpecs() const;

	/** Every objective valid and none missing; ids unique, requirements among them, none leading back to itself. Appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
