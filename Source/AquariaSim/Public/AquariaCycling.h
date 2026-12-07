#pragma once

#include "CoreMinimal.h"

struct FAquariaSimTuning;
struct FAquariaTankState;
struct FAquariaWaterGuidance;

/** Where a tank's nitrogen cycle stands (M33), from its filters' bacteria and its water. */
enum class EAquariaCycleStage : uint8
{
	/** No filter media host bacteria (no filter, or none with biological capacity): nothing converts ammonia. */
	NoMedia,
	/** The ammonia-converting bacteria are short of what counts as cycled. */
	Ammonia,
	/** The ammonia converters have grown; the nitrite-converting bacteria are still short. */
	Nitrite,
	/** Both groups have grown, but ammonia or nitrite reads Caution or worse: the bacteria are catching up with more waste than they grew on. */
	CatchingUp,
	/** Both groups have grown, and ammonia and nitrite read Safe. */
	Cycled,
};

/**
 * A tank's nitrogen cycle, judged (M33). Bacteria grow to the waste they get, not to what their
 * media could hold (SIMULATION_MODEL.md §5), so a large filter on a light load cycles with most of
 * its media unused: what matters is how much the bacteria convert, not their share of the media.
 *
 * A tank is cycled when each group of its bacteria could convert NeededMgNPerDay and its ammonia
 * and nitrite read Safe. Nothing is remembered: a tank whose bacteria starve below that, or whose
 * readings rise, is judged again as it is. The bacteria's figures are at full rate: what they would convert with
 * ammonia or nitrite plentiful at the ideal temperature, pH and oxygen. A filter that is off keeps
 * its bacteria for a while, so they count; they take no waste while it is off
 * (ComfortableWasteMgNPerDay), and the water soon shows it.
 */
struct AQUARIASIM_API FAquariaCycleStatus
{
	EAquariaCycleStage Stage = EAquariaCycleStage::NoMedia;
	/** What the ammonia-converting bacteria of all its filters could convert, mg N/day: capacity x maturity, summed. */
	double AmmoniaBacteriaMgNPerDay = 0.0;
	/** What the nitrite-converting bacteria could convert, mg N/day. */
	double NitriteBacteriaMgNPerDay = 0.0;
	/** What its filters' media could host fully mature, mg N/day. */
	double CapacityMgNPerDay = 0.0;
	/**
	 * What each group must convert for the tank to count as cycled, mg N/day: Tuning's
	 * CycledBacteriaMgNPerDay, or CycledMaturity x CapacityMgNPerDay when that is less. With fish
	 * in, what would take their waste at the nitrite Caution reading (FishWasteMgNPerDay over the
	 * converters' share of their full rate there, about 3 times the waste) when that is less still:
	 * bacteria settle to the waste they get, so a lightly stocked tank keeps fewer than the target.
	 */
	double NeededMgNPerDay = 0.0;
	/** The nitrogen its living fish give the water at their full ration, mg N/day (AquariaCycling::GetFishWasteMgNPerDay). */
	double FishWasteMgNPerDay = 0.0;
	/**
	 * The fish waste its bacteria take as they are now while ammonia and nitrite stay Safe, mg N/day:
	 * at a steady load, each group converting at the ammonia or nitrite of the Caution reading, at the
	 * water's temperature, pH and oxygen, and only in filters with water flowing through them. More
	 * waste than this raises a reading to Caution until the bacteria grow to it (they double in
	 * about a week at most). Plants, which take up some ammonia, are left out.
	 */
	double ComfortableWasteMgNPerDay = 0.0;
	/**
	 * Whether water flows through a filter whose media host bacteria (or could): without, they
	 * convert nothing however grown they are, and ComfortableWasteMgNPerDay is 0.
	 */
	bool bFiltering = false;

	bool IsCycled() const { return Stage == EAquariaCycleStage::Cycled; }
	/** Whether the ammonia-converting bacteria have grown to NeededMgNPerDay; false without media. */
	bool HasAmmoniaBacteria() const;
	/** Whether the nitrite-converting bacteria have grown to NeededMgNPerDay; false without media. */
	bool HasNitriteBacteria() const;
	/** Whether both groups have grown to NeededMgNPerDay (CatchingUp or Cycled). */
	bool HasGrown() const { return Stage == EAquariaCycleStage::CatchingUp || Stage == EAquariaCycleStage::Cycled; }
	/** How far the weaker group has grown toward NeededMgNPerDay, 0..1: 1 once both have, 0 without media. */
	double GetProgress() const;
	/** The waste the bacteria take beyond what the fish make now, mg N/day; 0 when they take no more. */
	double GetRoomForWasteMgNPerDay() const;
};

/** Judges a tank's nitrogen cycle (M33) for the panels and the buy buttons. Read only. */
namespace AquariaCycling
{
	AQUARIASIM_API FAquariaCycleStatus Assess(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance);

	/**
	 * The nitrogen a fish of BodyMassG gives the water a day at its full ration, mg N: the nitrogen of
	 * what it eats (DailyRationFractionOfBodyMass x its mass x FoodNitrogenFraction) less what it
	 * keeps (AssimilatedNitrogenFraction), its feces included, plus its basal excretion. About 1 mg N
	 * a gram of fish with the default tuning. Guidance, simplified: a fish fed less makes less, and
	 * feces caught in the filter and rinsed out never reach the water. 0 for a mass that is not a
	 * positive number.
	 */
	AQUARIASIM_API double GetFishWasteMgNPerDay(double BodyMassG, const FAquariaSimTuning& Tuning);

	/** GetFishWasteMgNPerDay summed over the tank's living fish. */
	AQUARIASIM_API double GetFishWasteMgNPerDay(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning);

	/**
	 * How many more fish of BodyMassG the bacteria take now (FAquariaCycleStatus::GetRoomForWasteMgNPerDay
	 * over each one's waste), rounded down; 0 for a mass that is not a positive number.
	 */
	AQUARIASIM_API int32 GetRoomForFish(const FAquariaCycleStatus& Status, double BodyMassG, const FAquariaSimTuning& Tuning);
}
