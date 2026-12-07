#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaEquipmentState.h"
#include "AquariaUnlocks.h"
#include "Data/AquariaDataTypes.h"
#include "AquariaEquipmentDefinition.generated.h"

class UAquariaFilterModelDefinition;

/**
 * What every piece of tank equipment defines (M12): its name, what it does, how to look after it
 * and the tanks it suits. Each kind (heaters, lights, air pumps and feeders) adds its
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

	/** What it costs, whole coins (M18; a placeholder): paid when the player swaps it in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 PriceCoins = 0;

	/**
	 * What its service costs, whole coins (M18; a placeholder): the parts that make it new (a
	 * heater's service is a new heater of its model). 0 when it does not wear or its service is free.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 ServiceCoins = 0;

	/**
	 * What the player must achieve before it is offered (M20; a placeholder): a reputation reached
	 * and objectives completed. Empty: offered from the start.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression")
	FAquariaUnlockRule Unlock;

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

	/** The setpoint it comes set to, degC (on its dial): when the player installs one new (M22). A swap keeps the setpoint it replaces. */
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

/**
 * A light bar on a timer (M13): its simulation values (Spec: power and intensity, 1 being the
 * slice's light), the hours its timer comes set to, and its size (it lies along the top of the
 * tank, centred over the water; it must not be longer than the tank is wide).
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaLightDefinition : public UAquariaEquipmentDefinition
{
	GENERATED_BODY()

public:
	/** Simulation values, with the stable ModelId. Copied into a light when it is installed; saves keep the copy. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	FAquariaLightSpec Spec;

	/**
	 * The hours of the day its timer comes set to switch it on and off, 0..24 (over midnight when off
	 * is earlier), for when the player installs one new (M22). A tank's starting light takes its
	 * setup's timer, and a swap keeps the timer it replaces.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "24"))
	double DefaultOnHour = 10.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "24"))
	double DefaultOffHour = 20.0;

	/** Length of the bar, cm (along the tank's width). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "10", ClampMax = "300"))
	double LengthCm = 100.0;

	/** Colour of the light it gives (a placeholder for its spectrum). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor LightColor = FLinearColor(1.0f, 0.97f, 0.9f);

	/** Placeholder colour of its drawn body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor BodyColor = FLinearColor(0.12f, 0.14f, 0.16f);

	virtual FName GetEquipmentId() const override { return Spec.ModelId; }
	virtual FString GetIdPrefix() const override { return TEXT("light."); }
	virtual bool Validate(TArray<FString>& OutErrors) const override;
};

/**
 * A small air pump driving an air stone (M13): its simulation values (Spec: power and airflow),
 * when it comes set to run, and the size of its air stone (the stone lies on the substrate at the
 * back right; the pump stands outside the tank, on the stand).
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaAirPumpDefinition : public UAquariaEquipmentDefinition
{
	GENERATED_BODY()

public:
	/** Simulation values, with the stable ModelId. Copied into an air pump when it is installed; saves keep the copy. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	FAquariaAirPumpSpec Spec;

	/**
	 * When it comes set to run, for when the player installs one new (M22), except in a tank with an
	 * air-driven filter, where it runs all the time (AquariaEquipmentView::GetNewAirPumpMode). A
	 * tank's starting air pump takes its setup's mode, and a swap keeps the mode.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	EAquariaAirPumpMode DefaultMode = EAquariaAirPumpMode::Off;

	/** Length of its air stone, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "1", ClampMax = "30"))
	double StoneLengthCm = 5.0;

	/** Placeholder colour of its drawn body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor BodyColor = FLinearColor(0.12f, 0.14f, 0.16f);

	virtual FName GetEquipmentId() const override { return Spec.ModelId; }
	virtual FString GetIdPrefix() const override { return TEXT("air_pump."); }
	virtual bool Validate(TArray<FString>& OutErrors) const override;
};

/**
 * An automatic feeder (M15): a battery drum clamped to the back rim that drops a portion of dry
 * food into the water at set hours. Its simulation values (Spec: hopper, portion range, feedings a
 * day), the schedule and portion it comes set to, and its drum's size (the drum lies along the
 * tank's width above the water, just in front of the back glass, left of the middle).
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaFeederDefinition : public UAquariaEquipmentDefinition
{
	GENERATED_BODY()

public:
	/** Simulation values, with the stable ModelId. Copied into a feeder when it is installed; saves keep the copy. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	FAquariaFeederSpec Spec;

	/** The hours of the day it comes set to feed, 0..24 (24 excluded), rising, at least MinFeedingGapHours apart. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	TArray<double> DefaultFeedingHours = { 11.0, 18.0 };

	/** The portion it comes set to drop, mg (within Spec's range). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Simulation", meta = (ClampMin = "0"))
	double DefaultPortionMg = 300.0;

	/** Diameter of its drum, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "2", ClampMax = "20"))
	double DrumDiameterCm = 5.0;

	/** Length of its drum, cm (along the tank's width). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "3", ClampMax = "40"))
	double DrumLengthCm = 9.0;

	/** Placeholder colour of its drawn body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor BodyColor = FLinearColor(0.12f, 0.14f, 0.16f);

	virtual FName GetEquipmentId() const override { return Spec.ModelId; }
	virtual FString GetIdPrefix() const override { return TEXT("feeder."); }
	virtual bool Validate(TArray<FString>& OutErrors) const override;
};

/**
 * The equipment a tank offers, in display order: heaters, lights, air pumps and feeders, and
 * the filter models the player can swap the tank's filter for (M14).
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaEquipmentCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaEquipmentDefinition>> Equipment;

	/** The filter models offered (M14), in display order (Data/filter_models.json's order). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaFilterModelDefinition>> Filters;

	/** The filter model with this model id, or null. */
	const UAquariaFilterModelDefinition* FindFilter(FName ModelId) const;

	/** The catalog's filter models, in catalog order (missing entries skipped). */
	TArray<const UAquariaFilterModelDefinition*> GetFilters() const;

	/** The heater with this model id, or null. */
	const UAquariaHeaterDefinition* FindHeater(FName ModelId) const;

	/** The catalog's heaters, in catalog order. */
	TArray<const UAquariaHeaterDefinition*> GetHeaters() const;

	/** The light with this model id, or null. */
	const UAquariaLightDefinition* FindLight(FName ModelId) const;

	/** The catalog's lights, in catalog order. */
	TArray<const UAquariaLightDefinition*> GetLights() const;

	/** The air pump with this model id, or null. */
	const UAquariaAirPumpDefinition* FindAirPump(FName ModelId) const;

	/** The catalog's air pumps, in catalog order. */
	TArray<const UAquariaAirPumpDefinition*> GetAirPumps() const;

	/** The feeder with this model id, or null. */
	const UAquariaFeederDefinition* FindFeeder(FName ModelId) const;

	/** The catalog's feeders, in catalog order. */
	TArray<const UAquariaFeederDefinition*> GetFeeders() const;

	/** Feeder food, coins a gram (M18; a placeholder): a refill costs the food it adds (GetRefillCoins). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supplies", meta = (ClampMin = "0"))
	double FoodCoinsPerGram = 0.0;

	/** One dose of buffer, whole coins (M18; a placeholder). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supplies", meta = (ClampMin = "0"))
	int32 BufferDoseCoins = 0;

	/** What a feeder refill that adds AddedMg of food costs: FoodCoinsPerGram rounded up to whole coins, 0 when it adds nothing. */
	double GetRefillCoins(double AddedMg) const;

	/** The most FoodCoinsPerGram may be (a bound for damaged content). */
	static constexpr double MaxFoodCoinsPerGram = 1000.0;

	/** Every definition and filter model valid, none missing, no id twice, the supplies' prices valid. Appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
