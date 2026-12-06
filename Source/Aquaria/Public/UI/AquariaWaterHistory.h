#pragma once

#include "CoreMinimal.h"
#include "UI/AquariaUIFormat.h"

struct FAquariaSimTuning;
struct FAquariaTankState;

/** The water readings the panels show, in display units. */
enum class EAquariaWaterReading : uint8
{
	/** degC */
	Temperature,
	Ph,
	/** Total ammonia as NH3, mg/L. */
	Ammonia,
	/** Nitrite as NO2, mg/L. */
	Nitrite,
	/** Nitrate as NO3, mg/L. */
	Nitrate,
	/** Dissolved oxygen, mg/L. */
	Oxygen,
	/** Carbonate hardness, dKH (M10). */
	Kh,
	/** Percent. */
	Clarity,
	Num
};

/** One set of readings at a game time. */
struct AQUARIA_API FAquariaWaterSample
{
	double SimSeconds = 0.0;
	double Values[static_cast<int32>(EAquariaWaterReading::Num)] = {};

	double Get(EAquariaWaterReading Reading) const { return Values[static_cast<int32>(Reading)]; }

	/** The tank's current readings in display units. */
	static FAquariaWaterSample FromTank(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);
};

/**
 * Recent water readings of one tank, for the water panel's trends. Presentation only: rebuilt
 * from simulation events while the game runs and never saved. Samples are taken at most every
 * SampleIntervalSeconds of game time, so the history covers the same game time at any speed.
 */
class AQUARIA_API FAquariaWaterHistory
{
public:
	struct FSettings
	{
		/** Game time between samples, s. */
		double SampleIntervalSeconds = 600.0;
		/** Samples kept: 144 at 10 game minutes is one game day. */
		int32 MaxSamples = 144;
	};

	/** How a reading's trend is judged: the change over WindowSeconds, ignoring changes smaller than Tolerance. */
	struct FTrendRule
	{
		double WindowSeconds = 7200.0;
		double Tolerance = 0.0;
	};

	FAquariaWaterHistory() = default;
	explicit FAquariaWaterHistory(const FSettings& InSettings) : Settings(InSettings) {}

	/**
	 * Adds Sample if it is the first, or at least SampleIntervalSeconds of game time after the
	 * last one. A sample earlier than the last (another state was loaded) clears the history
	 * first. Returns true if the sample was kept.
	 */
	bool Record(const FAquariaWaterSample& Sample);

	void Reset() { Samples.Reset(); }

	/** Oldest first. */
	const TArray<FAquariaWaterSample>& GetSamples() const { return Samples; }

	/** Values of one reading, oldest first (for a small trend line). */
	TArray<double> GetSeries(EAquariaWaterReading Reading) const;

	/**
	 * Rising or Falling if the reading changed by at least the rule's tolerance between the
	 * newest sample and the newest sample at least the rule's window older; Steady if it changed
	 * less. Unknown while the samples span less than the window.
	 */
	EAquariaTrend GetTrend(EAquariaWaterReading Reading) const;

	/**
	 * Trend windows and tolerances per reading. Fast readings (ammonia, nitrite, oxygen, clarity)
	 * use a 2-hour window; nitrate accumulates over days, so it uses a 12-hour window.
	 */
	static FTrendRule GetTrendRule(EAquariaWaterReading Reading);

private:
	FSettings Settings;
	TArray<FAquariaWaterSample> Samples;
};
