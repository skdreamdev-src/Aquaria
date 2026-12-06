#pragma once

#include "CoreMinimal.h"
#include "AquariaEquipmentState.generated.h"

/**
 * Definition of a heater model (content data, not runtime state; M12): a submersible heater with
 * a thermostat. Copied into the heater's state when it is installed, so saves keep the copy.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaHeaterSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	FName ModelId;

	/** Heat given to the water while it heats, W: all of the electrical power it draws (a simplification). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	double PowerW = 100.0;

	/** Lowest temperature its thermostat can be set to, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	double MinSetpointC = 18.0;

	/** Highest temperature its thermostat can be set to, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	double MaxSetpointC = 32.0;

	/**
	 * The thermostat's switching band, degC: it starts heating once the water is half of this
	 * below the setpoint and stops once it is half of this above it, so it does not switch every
	 * moment.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	double ThermostatBandC = 0.5;

	/** Largest power a heater may have, W (a sanity bound, far above any aquarium heater). */
	static constexpr double MaxPowerW = 5000.0;

	/** Widest switching band a thermostat may have, degC. */
	static constexpr double MaxThermostatBandC = 5.0;
};

/** Runtime state of one installed heater (M12). Model values are copied at installation. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaHeaterState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heater")
	FGuid HeaterId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heater")
	FName ModelId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heater")
	double PowerW = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heater")
	double MinSetpointC = 18.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heater")
	double MaxSetpointC = 32.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heater")
	double ThermostatBandC = 0.5;

	/** The temperature the player set its thermostat to, degC (within MinSetpointC..MaxSetpointC). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	double SetpointC = 25.0;

	/** Switched on (the player's switch). A switched-off heater never heats. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	bool bPowered = true;

	/**
	 * Whether it heated during the last step: the thermostat's state, which carries it through the
	 * switching band (it keeps heating, or keeps resting, until the water leaves the band).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heater")
	bool bHeating = false;

	/** Electrical energy used while heating, Wh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Heater")
	double EnergyUsedWh = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heater")
	double InstalledAtSimSeconds = 0.0;

	/** The water temperature below which it starts heating, degC. */
	double GetSwitchOnC() const { return SetpointC - 0.5 * ThermostatBandC; }

	/** The water temperature above which it stops heating, degC. */
	double GetSwitchOffC() const { return SetpointC + 0.5 * ThermostatBandC; }
};

/**
 * The room a tank stands in (M12): its air temperature over the day, a cosine around the mean,
 * warmest at WarmestHour and coldest twelve hours later. The water loses heat to the room (or
 * gains it, when the room is warmer).
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaRoomClimate
{
	GENERATED_BODY()

	/** The room's mean temperature over a day, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room", meta = (ClampMin = "-20", ClampMax = "50"))
	double MeanTemperatureC = 22.0;

	/** How far the room warms above and cools below the mean over a day, degC (half the day's range). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room", meta = (ClampMin = "0", ClampMax = "20"))
	double DailySwingC = 0.0;

	/** The hour of the day the room is warmest (0..24). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room", meta = (ClampMin = "0", ClampMax = "24"))
	double WarmestHour = 16.0;

	/** Accepted room temperatures, degC (bounds for damaged files and content). */
	static constexpr double MinTemperatureC = -20.0;
	static constexpr double MaxTemperatureC = 50.0;
	static constexpr double MaxDailySwingC = 20.0;

	/** The room's temperature at an hour of the day (0..24), degC. */
	double GetTemperatureC(double HourOfDay) const;

	double GetColdestC() const { return MeanTemperatureC - FMath::Abs(DailySwingC); }
	double GetWarmestC() const { return MeanTemperatureC + FMath::Abs(DailySwingC); }

	/** The hour of the day the room is coldest (0..24). */
	double GetColdestHour() const;

	/** True when every value is usable; otherwise appends one message per problem, each starting with Where. */
	bool Validate(const FString& Where, TArray<FString>& OutErrors) const;

	bool operator==(const FAquariaRoomClimate& Other) const
	{
		return MeanTemperatureC == Other.MeanTemperatureC && DailySwingC == Other.DailySwingC && WarmestHour == Other.WarmestHour;
	}
};
