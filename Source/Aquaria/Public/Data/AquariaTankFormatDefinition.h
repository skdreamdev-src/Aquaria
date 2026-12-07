#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaUnlocks.h"
#include "Data/AquariaDataTypes.h"
#include "Tank/AquariaTankGeometry.h"
#include "AquariaTankFormatDefinition.generated.h"

class UAquariaFilterModelDefinition;

/**
 * A tank format (M23): the size of the glass box, its water and its stand, with its name and
 * notes, the filter it comes with, its price and what unlocks it. The startup tank is one; the
 * player buys more for the room. Created from Data/tank_formats.json by
 * Scripts/Editor/ImportContent.py.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaTankFormatDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The stable id saves refer to (such as "tank.classic_120"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName FormatId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaDataStatus DataStatus = EAquariaDataStatus::Placeholder;

	/** What kind of aquarium it makes, shown when the player chooses one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText Description;

	/** How to look after a tank of its size, shown with it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText CareNotes;

	/** Its size: the glass box, the water level, the substrate and the stand it stands on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Size")
	FAquariaTankGeometry Geometry;

	/**
	 * The filter a bought tank comes with, new (every tank needs one). It must fit the format. Its
	 * bacteria start unseeded, so a new tank cycles before fish go in.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UAquariaFilterModelDefinition> StarterFilter;

	/** What a tank of this format costs, with its filter, whole coins (a placeholder). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 PriceCoins = 0;

	/** What the player must achieve before it is offered (a placeholder). Empty: offered from the start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression")
	FAquariaUnlockRule Unlock;

	/** Its water above the substrate, L (FAquariaTankGeometry::GetWaterVolumeL). */
	double GetWaterVolumeL() const { return Geometry.GetWaterVolumeL(); }

	/** Appends a readable message for every invalid value. Returns true if the format is valid. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/**
 * The tank formats the room offers, in the order the Tanks panel lists them (M23). Created from
 * Data/tank_formats.json by Scripts/Editor/ImportContent.py and named by the startup tank's setup.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaTankFormatCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaTankFormatDefinition>> Formats;

	/** The format with this id, or null. */
	const UAquariaTankFormatDefinition* FindFormat(FName FormatId) const;

	/** The catalog's formats, in catalog order (missing entries skipped). */
	TArray<const UAquariaTankFormatDefinition*> GetFormats() const;

	/** The widest format's outer width with its stand, cm: what the room spaces its tanks by (0 for none). */
	double GetWidestOuterWidthCm() const;

	/** Every format valid, none missing, no id twice, at least one. Appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
