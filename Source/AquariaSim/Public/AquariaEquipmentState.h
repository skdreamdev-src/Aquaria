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
 * Definition of a tank light model (content data, not runtime state; M13): an LED bar over the
 * water on a daily timer. Copied into the light's state when it is installed, so saves keep the copy.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaLightSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	FName ModelId;

	/** Electrical power while it is on, W. Its heat goes to the room, not the water (a simplification). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	double PowerW = 20.0;

	/**
	 * The light level it gives the tank while it is on (1 = a light suited to a planted tank of the
	 * slice's size). Plants and algae use light with diminishing returns (half-saturation), so a
	 * brighter light helps less than its number suggests.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	double Intensity = 1.0;

	/** Largest power a light may have, W (a sanity bound). */
	static constexpr double MaxPowerW = 1000.0;

	/** Largest intensity a light may have (and the largest light level a tank can have). */
	static constexpr double MaxIntensity = 3.0;
};

/** Runtime state of one installed light (M13). Model values are copied at installation. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaLightState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FGuid LightId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FName ModelId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	double PowerW = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	double Intensity = 1.0;

	/** The hour of the day its timer switches it on, 0..24. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	double OnHour = 10.0;

	/** The hour of the day its timer switches it off, 0..24; before OnHour, it is on over midnight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	double OffHour = 20.0;

	/** Switched on (the player's switch). A switched-off light stays dark whatever its timer says. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	bool bPowered = true;

	/** Electrical energy used while lit, Wh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light")
	double EnergyUsedWh = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	double InstalledAtSimSeconds = 0.0;

	/**
	 * True when its timer has it on at this hour of the day (0..24): from OnHour until OffHour, over
	 * midnight when OffHour is earlier, never when they are equal (0 to 24 is all day).
	 */
	bool IsTimerOnAt(double HourOfDay) const;

	/** True when it is lit at this hour: switched on, and its timer on. */
	bool IsLitAt(double HourOfDay) const { return bPowered && IsTimerOnAt(HourOfDay); }

	/** Hours a day its timer has it on, 0..24. */
	double GetTimerHoursPerDay() const;
};

/** When an air pump runs (M13). */
UENUM(BlueprintType)
enum class EAquariaAirPumpMode : uint8
{
	/** Never. */
	Off,
	/** All day. */
	Always,
	/** While the tank's lights are off: oxygen for the night, CO2 left for the plants by day. */
	LightsOff
};

/** True for Off, Always and LightsOff (a value read or cast from elsewhere may be none of them). */
inline bool IsAirPumpMode(EAquariaAirPumpMode Mode)
{
	return Mode == EAquariaAirPumpMode::Off || Mode == EAquariaAirPumpMode::Always || Mode == EAquariaAirPumpMode::LightsOff;
}

/**
 * Definition of an air pump model (content data, not runtime state; M13): a small pump beside the
 * tank pushing air through an air stone. The bubbles stir the surface, so the water exchanges
 * gases with the room faster: more oxygen, and less CO2. Copied into the pump's state when it is
 * installed, so saves keep the copy.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaAirPumpSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air pump")
	FName ModelId;

	/** Electrical power while it runs, W. Its heat goes to the room (it stands outside the tank). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air pump")
	double PowerW = 3.0;

	/** Air it pushes through the air stone, L/h. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air pump")
	double AirflowLph = 120.0;

	/** Largest power an air pump may have, W (a sanity bound). */
	static constexpr double MaxPowerW = 200.0;

	/** Largest airflow an air pump may have, L/h (a sanity bound). */
	static constexpr double MaxAirflowLph = 5000.0;
};

/** Runtime state of one installed air pump (M13). Model values are copied at installation. */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaAirPumpState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air pump")
	FGuid AirPumpId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air pump")
	FName ModelId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air pump")
	double PowerW = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air pump")
	double AirflowLph = 0.0;

	/** When it runs (the player's choice). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air pump")
	EAquariaAirPumpMode Mode = EAquariaAirPumpMode::Always;

	/** Whether it ran during the last step. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air pump")
	bool bRunning = false;

	/** Electrical energy used while running, Wh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Air pump")
	double EnergyUsedWh = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air pump")
	double InstalledAtSimSeconds = 0.0;

	/** Whether it runs with the tank's light at this level (0 = dark). */
	bool RunsAtLightLevel(double LightLevel) const
	{
		return Mode == EAquariaAirPumpMode::Always || (Mode == EAquariaAirPumpMode::LightsOff && !(LightLevel > 0.0));
	}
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
