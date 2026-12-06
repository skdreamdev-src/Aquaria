#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaEquipmentState.h"
#include "Data/AquariaDataTypes.h"
#include "AquariaEquipmentDefinition.generated.h"

/**
 * What every piece of tank equipment defines (M12): its name, what it does, how to look after it
 * and the tanks it suits. Each kind (heaters now; lights, air pumps and feeders later) adds its
 * simulation values and its size. Created from Data/equipment.json by
 * Scripts/Editor/ImportContent.py.
 */
UCLASS(Abstract, BlueprintType)
class AQUARIA_API UAquariaEquipmentDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaDataStatus DataStatus = EAquariaDataStatus::Placeholder;

	/** What it does, shown when the player chooses equipment. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText Description;

	/** How to look after it, shown with it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText CareNotes;

	/** The smallest tank it suits, L (its requirement; a smaller tank is warned about, not refused). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Requirements", meta = (ClampMin = "0"))
	double MinTankVolumeL = 0.0;

	/** The largest tank it suits, L. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Requirements", meta = (ClampMin = "0"))
	double MaxTankVolumeL = 0.0;

	/** The stable id saves refer to (such as "heater.compact_200w"). */
	virtual FName GetEquipmentId() const PURE_VIRTUAL(UAquariaEquipmentDefinition::GetEquipmentId, return NAME_None;);

	/** The id's required prefix ("heater."). */
	virtual FString GetIdPrefix() const PURE_VIRTUAL(UAquariaEquipmentDefinition::GetIdPrefix, return FString(););

	/** Appends a readable message for every invalid value. Returns true if the definition is valid. */
	virtual bool Validate(TArray<FString>& OutErrors) const;

	/** True when a tank of VolumeL is within MinTankVolumeL..MaxTankVolumeL. */
	bool SuitsTankVolume(double VolumeL) const { return VolumeL >= MinTankVolumeL && VolumeL <= MaxTankVolumeL; }

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/**
 * A submersible heater with a thermostat (M12): its simulation values (Spec: power, the dial's
 * range, the switching band), the setpoint it comes set to, and its size, which the tank's layout
 * needs (it stands upright against the left side glass, near the back).
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaHeaterDefinition : public UAquariaEquipmentDefinition
{
	GENERATED_BODY()

public:
	/** Simulation values, with the stable ModelId. Copied into a heater when it is installed; saves keep the copy. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	FAquariaHeaterSpec Spec;

	/** The setpoint it comes set to, degC (on its dial). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	double DefaultSetpointC = 25.0;

	/** Length of the glass tube with its thermostat head, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "1", ClampMax = "100"))
	double LengthCm = 30.0;

	/** Diameter of the glass tube, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "0.5", ClampMax = "10"))
	double DiameterCm = 2.5;

	/** Placeholder colour of its drawn body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor BodyColor = FLinearColor(0.12f, 0.14f, 0.16f);

	virtual FName GetEquipmentId() const override { return Spec.ModelId; }
	virtual FString GetIdPrefix() const override { return TEXT("heater."); }
	virtual bool Validate(TArray<FString>& OutErrors) const override;
};

/** The equipment a tank offers, in display order (M12: heaters; later lights, air pumps and feeders). */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaEquipmentCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaEquipmentDefinition>> Equipment;

	/** The heater with this model id, or null. */
	const UAquariaHeaterDefinition* FindHeater(FName ModelId) const;

	/** The catalog's heaters, in catalog order. */
	TArray<const UAquariaHeaterDefinition*> GetHeaters() const;

	/** Every definition valid, none missing, no id twice. Appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
