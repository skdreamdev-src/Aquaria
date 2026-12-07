#pragma once

#include "CoreMinimal.h"
#include "AquariaSimTuning.generated.h"

/**
 * Every tunable simulation value, in one place.
 *
 * Unless a comment says "factual" or "approximate", values are BALANCING PLACEHOLDERS chosen
 * for readable, teachable gameplay, not husbandry guidance. Units are in the property names.
 * See Docs/SIMULATION_MODEL.md for how each value is used.
 */
USTRUCT(BlueprintType)
struct AQUARIASIM_API FAquariaSimTuning
{
	GENERATED_BODY()

	// ---------------------------------------------------------------- Food and fish
	/** Nitrogen in dry fish food, mg N per mg (approximate: ~45% protein x 16% N). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FoodNitrogenFraction = 0.07;

	/** Share of uneaten food dry mass that does not decompose (stays as inert particulates). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FoodInertFraction = 0.15;

	/** Feces dry mass as a share of eaten food dry mass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FecesDryMassFraction = 0.25;

	/** Share of feces dry mass that does not decompose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food")
	double FecesInertFraction = 0.4;

	/** Share of eaten nitrogen retained in fish tissue (leaves the water system). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double AssimilatedNitrogenFraction = 0.30;

	/** Share of eaten nitrogen egested in feces. The rest is excreted as ammonia. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double FecalNitrogenFraction = 0.15;

	/** Time constant for releasing excreted nitrogen after a meal, hours. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double ExcretionTimeConstantHours = 6.0;

	/** Ammonia excreted even without food (body turnover), mg N per gram of fish per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double BasalExcretionMgNPerGramPerDay = 0.05;

	/** Dry food a fully hungry fish eats per day, as a share of its body mass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double DailyRationFractionOfBodyMass = 0.02;

	/** Hunger gained per day without food (0 = full, 1 = fully hungry). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double HungerRisePerDay = 1.0;

	/** Fish respiration, mg O2 per gram of fish per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish")
	double FishOxygenUseMgPerGramPerHour = 0.3;

	// ---------------------------------------------------------------- Decomposition
	/** Decomposition rate of degradable particulates (in water and trapped in filters), per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Decomposition")
	double OrganicDecayPerDay = 0.2;

	/** Oxygen used by decomposition, mg O2 per mg of degradable dry mass decomposed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Decomposition")
	double DecayOxygenUseMgPerMg = 1.0;

	// ---------------------------------------------------------------- Dissolved organics (M11)
	/**
	 * Share of the waste that decomposes (suspended, trapped, litter and dead fish) that stays in
	 * the water as dissolved organics, which tint it (approximate: the slow-to-break-down yellowing
	 * compounds, a placeholder).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organics")
	double DecayDissolvedOrganicsFraction = 0.05;

	/**
	 * Rate at which bacteria break down dissolved organics, per day: a first-order rate constant
	 * (0.02 breaks down about 2% a day; approximate: they are slow to break down).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organics")
	double DissolvedOrganicsBreakdownPerDay = 0.02;

	/**
	 * Dissolved organics that tint the water to ~37% light transmission (deep blackwater), mg/L:
	 * transmission = exp(-organics per L / scale). It lowers clarity and the light plants and algae
	 * get (approximate, a placeholder).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organics")
	double TintScaleMgPerL = 25.0;

	// ---------------------------------------------------------------- Mechanical filtration
	// How much a clean medium captures is the medium's (FAquariaMediaSlotSpec::CaptureEfficiency, M11).

	/** Capture efficiency lost at full debris load (0.5 = a full medium captures half as well). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanical")
	double CloggedCaptureEfficiencyLoss = 0.5;

	/** Flow lost at full mechanical debris load (0.9 = 90% of flow lost). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanical")
	double MaxCloggingFlowLoss = 0.9;

	/** Shape of the clogging curve: flow loss = MaxCloggingFlowLoss x load^exponent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanical")
	double CloggingFlowExponent = 1.5;

	// ---------------------------------------------------------------- Biological filtration
	/** Ammonia concentration giving half the maximum nitrification rate, mg N/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double AmmoniaHalfSaturationMgNPerL = 0.15;

	/** Nitrite concentration giving half the maximum nitrite-oxidation rate, mg N/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitriteHalfSaturationMgNPerL = 0.15;

	/** Dissolved oxygen giving half the maximum nitrification rate, mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double OxygenHalfSaturationMgPerL = 0.5;

	/** Growth rate of ammonia-oxidizing bacteria at ideal conditions, per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double AobGrowthPerDay = 0.25;

	/** Growth rate of nitrite-oxidizing bacteria at ideal conditions, per day (slower: nitrite peaks later). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NobGrowthPerDay = 0.18;

	/** Background seed population that lets brand-new media start maturing (maturity units). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double MaturitySeed = 0.02;

	/** Maturity lost per day when bacteria lack food or flow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double StarvationDecayPerDay = 0.01;

	/** Temperature at which the temperature factor is 1, degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationReferenceTemperatureC = 25.0;

	/** Rate multiplier per degC away from the reference (1.07 ~ doubling per 10 degC). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationTemperatureCoefficient = 1.07;

	/** pH at and above which nitrification is not pH-limited. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationOptimalPhMin = 7.0;

	/** pH at and below which nitrification runs at NitrificationLowPhFactor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationInhibitedPh = 6.0;

	/** Rate multiplier at NitrificationInhibitedPh; it falls on to 0 at NitrificationStoppedPh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationLowPhFactor = 0.1;

	/** pH at and below which nitrification stops (approximate: nitrifiers barely work below ~5.5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biological")
	double NitrificationStoppedPh = 5.0;

	// ---------------------------------------------------------------- Cycling (M33, AquariaCycling)
	/**
	 * What each group of a tank's bacteria must be able to convert for the tank to count as cycled,
	 * mg N per day at full rate (capacity x maturity summed over its filters). Bacteria grow to the
	 * waste they get, not to what their media could hold, so a large filter on a light load cycles
	 * with most of its media unused. 20 is half of the compact internal filter's sponge, what the
	 * panels asked for before M33; it takes the waste of a first few small fish at once.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycling")
	double CycledBacteriaMgNPerDay = 20.0;

	/**
	 * Media that could host less than CycledBacteriaMgNPerDay / CycledMaturity count as cycled at
	 * this share of their capacity instead (a small filter cannot grow 20 mg N a day of bacteria).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycling")
	double CycledMaturity = 0.5;

	/**
	 * Food a day the panels advise for cycling an empty tank, mg: it rots to the ammonia the
	 * bacteria grow on (fishless cycling by "ghost feeding"). With it each format the room sells
	 * cycles within about six weeks at 25 degC (Aquaria.Sim.Cycling.EmptyTankCycles: 25-42 days).
	 * Less is slower: on 40 mg the compact internal filter's sponge needs over two months, since its
	 * bacteria settle just above the half of its media that counts.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycling")
	double CyclingFoodMgPerDay = 60.0;

	// ---------------------------------------------------------------- Maintenance
	/** Debris removed by rinsing a medium in old tank water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double GentleRinseDebrisRemoved = 0.8;

	/** Bacterial maturity lost by rinsing a medium in old tank water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double GentleRinseBacteriaLoss = 0.1;

	/** Debris removed by rinsing a medium under tap water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double TapWaterRinseDebrisRemoved = 0.95;

	/** Bacterial maturity lost by rinsing a medium under (chlorinated) tap water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double TapWaterRinseBacteriaLoss = 0.6;

	/** Nitrate in replacement water used for water changes, mg N/L (scenario-dependent; tap water can contain nitrate). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maintenance")
	double SourceWaterNitrateMgNPerL = 0.0;

	// ---------------------------------------------------------------- Oxygen and clarity
	/** Surface gas exchange with still water, per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxygen")
	double BaseReaerationPerHour = 0.05;

	/** Extra gas exchange per tank turnover per hour of filter flow (surface agitation), per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxygen")
	double FlowReaerationPerTurnover = 0.1;

	/**
	 * Extra gas exchange per hour for each tank volume of air an air pump pushes through its air
	 * stone per hour (M13; placeholder): the rising bubbles stir the surface. The slice's 150 L/h
	 * of air in its 227 L adds about 0.33 per hour, about 90% of what its still surface and its
	 * 700 L/h filter at full flow give.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Oxygen")
	double AirReaerationPerAirTurnover = 0.5;

	// ---------------------------------------------------------------- Carbonate: KH, CO2 and pH (M10)
	/** Carbonate hardness of the replacement water used for water changes, dKH (scenario-dependent: soft tap water holds 0-3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carbonate")
	double SourceWaterKhDkh = 2.0;

	/** pH of the replacement water at tank temperature; with its KH it sets the inorganic carbon the water brings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carbonate")
	double SourceWaterPh = 7.0;

	/** CO2 in the room's air, ppm (approximate: outdoor air ~420, a lived-in room 600-1000). The water's free CO2 settles toward equilibrium with it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carbonate")
	double AirCarbonDioxidePpm = 800.0;

	/** CO2 surface exchange as a share of oxygen's (approximate: CO2 crosses the surface a little slower). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carbonate")
	double CarbonDioxideExchangeRatio = 0.9;

	/**
	 * Molecules of CO2 released per molecule of O2 used by respiration and decomposition, and taken
	 * up per molecule of O2 released by photosynthesis (approximate; one value for all of them is a
	 * simplification).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carbonate")
	double RespiratoryQuotient = 1.0;

	/** KH one dose of buffer (sodium bicarbonate) adds, dKH. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carbonate")
	double BufferDoseDkh = 0.5;

	/** Suspended-solids concentration that lowers clarity to ~37%, mg/L: clarity = 100 x exp(-solids / scale - algae / algae scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clarity")
	double ClaritySolidsScaleMgPerL = 5.0;

	/** Floating-algae concentration that alone lowers clarity to ~37% (green water), mg/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clarity")
	double ClarityAlgaeScaleMgPerL = 4.0;

	// The tank's light is equipment since M13 (FAquariaTankState::Lights): its level, timer and power.

	// ---------------------------------------------------------------- Plants (species values are in FAquariaPlantSpec)
	/** Inorganic nitrogen (ammonia + nitrate) giving half the maximum plant growth, mg N/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantNitrogenHalfSaturationMgNPerL = 0.2;

	/**
	 * Free CO2 giving half the maximum plant growth, mg/L (M10). Published half-saturation values
	 * for submerged plants are mostly 2-9 mg/L; the low end is used, so plants in a tank without
	 * added CO2 (2-4 mg/L from the fishes' breathing) grow at roughly half to two-thirds of their
	 * best rate, as low-tech tanks do, and cannot strip the water of CO2 fast enough to push the
	 * light hours' pH far up. CO2 injection is a later feature. Balancing placeholder.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantCarbonDioxideHalfSaturationMgPerL = 2.0;

	/** Size, as a share of full-grown, at which a crowded, self-shading plant stops growing (logistic limit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantMaxFullness = 2.0;

	/** Share of a plant's dry mass lost per day as old leaves die back, in any light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantLeafTurnoverPerDay = 0.01;

	/** Share per day of a plant's growth beyond full-grown that it sheds (shaded, crowded leaves). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantOvergrowthSheddingPerDay = 0.05;

	/** Decomposition rate of shed leaves rotting on the substrate (plant litter), per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantLitterDecayPerDay = 0.1;

	/** Oxygen released per mg of dry mass a plant grows, mg O2 (approximate photosynthesis stoichiometry). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantOxygenPerDryMassMg = 1.2;

	/** Plant respiration, day and night, mg O2 per gram of plant dry mass per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantRespirationMgO2PerGramPerHour = 0.3;

	/** Outside a plant's temperature range, growth falls linearly to 0 over this many degC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double PlantTemperatureFalloffC = 5.0;

	/** Size of a newly bought plant as a share of full-grown, when the player places one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double NewPlantFullness = 0.5;

	/** Trimming cuts a plant back to this share of full-grown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plants")
	double TrimTargetFullness = 0.8;

	// ---------------------------------------------------------------- Algae (BALANCING PLACEHOLDERS, see SIMULATION_MODEL.md section 5.1)
	/** Light level (1 = the slice's light; up to 3 with brighter lights) at which algae grow at half their saturating-light rate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeLightHalfSaturation = 0.3;

	/**
	 * Plant dry mass per litre of water that halves algae growth, mg/L: plants compete with algae
	 * for light and nitrogen (algae growth x 1 / (1 + plant mass per L / this)).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaePlantHalfSuppressionMgPerL = 140.0;

	/** Nitrogen in algae dry mass, mg N per mg (algae are richer in nitrogen than plants). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeNitrogenFraction = 0.07;

	/** Oxygen released per mg of dry mass algae grow, mg O2. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeOxygenPerDryMassMg = 1.2;

	/** Algae respiration, day and night, mg O2 per gram of algae dry mass per hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeRespirationMgO2PerGramPerHour = 0.3;

	/** Relative growth per day of light of the film on the glass, with saturating light, plenty of nitrogen, no plants and a thin film. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeFilmMaxGrowthPerDay = 1.6;

	/** Inorganic nitrogen (ammonia + nitrate) giving the film half its maximum growth, mg N/L. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeFilmNitrogenHalfSaturationMgNPerL = 3.0;

	/** Share of the film that dies per day, in any light (it settles as litter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeFilmLossPerDay = 0.05;

	/** Film that fully coats the glass, mg per litre of tank volume (logistic limit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeFilmCapacityMgPerL = 3.0;

	/**
	 * Algae spores are always present: the film grows as if this share of a full coat were
	 * already there (so it starts from nothing on clean glass).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeFilmSeedFraction = 0.01;

	/** Share of the film a glass scrub knocks loose (the rest is in corners and seams). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeScrubRemovedFraction = 0.9;

	/** Relative growth per day of light of floating algae, with saturating light, plenty of nitrogen and no plants. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeGreenMaxGrowthPerDay = 1.5;

	/** Inorganic nitrogen giving floating algae half their maximum growth, mg N/L: they need nitrogen-rich water to bloom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeGreenNitrogenHalfSaturationMgNPerL = 5.0;

	/** Share of the floating algae that dies per day, in any light (they become particulates). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeGreenLossPerDay = 0.2;

	/** Floating algae at which the water cannot hold more, mg/L (logistic limit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeGreenCapacityMgPerL = 20.0;

	/** As AlgaeFilmSeedFraction, for floating algae (a share of AlgaeGreenCapacityMgPerL). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Algae")
	double AlgaeGreenSeedFraction = 0.001;

	// ---------------------------------------------------------------- Fish health (BALANCING PLACEHOLDERS, see SIMULATION_MODEL.md section 5, step 1)
	// Each stressor is 0..1. Water stressors ramp linearly from a start to a full level; the
	// fish's stress moves toward 1 - product(1 - stressor). Stress above FishStressHarmThreshold
	// harms health; below FishStressRecoveryThreshold health recovers. A fish dies at health 0.

	/**
	 * Total ammonia (mg/L as NH3, scaled to pH 7.5 and 25 degC by FAquariaFishHealth::GetAmmoniaToxicityFactor)
	 * at which ammonia starts to stress fish.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishAmmoniaStressStartMgPerL = 0.25;

	/** As FishAmmoniaStressStartMgPerL: the level of full ammonia stress. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishAmmoniaStressFullMgPerL = 2.0;

	/** Nitrite (mg/L as NO2) at which it starts to stress fish. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishNitriteStressStartMgPerL = 0.25;

	/** Nitrite (mg/L as NO2) of full nitrite stress. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishNitriteStressFullMgPerL = 2.0;

	/** Nitrate (mg/L as NO3) at which it starts to stress fish (a slow, chronic stress). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishNitrateStressStartMgPerL = 40.0;

	/** Nitrate (mg/L as NO3) of full nitrate stress. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishNitrateStressFullMgPerL = 200.0;

	/** Dissolved oxygen (mg/L) below which fish start to struggle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishOxygenStressStartMgPerL = 5.0;

	/** Dissolved oxygen (mg/L) of full oxygen stress (below FishOxygenStressStartMgPerL). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishOxygenStressFullMgPerL = 2.0;

	/** Degrees outside the species' tolerated temperature range at which temperature stress is full. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishTemperatureStressSpanC = 4.0;

	/** pH units outside the species' tolerated range at which pH stress is full. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishPhStressSpan = 1.0;

	/** Hunger (0..1) from which hunger stresses a fish, rising to FishHungerStressMax at hunger 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishHungerStressStart = 0.8;

	/** Stress of a starving fish (hunger 1). Above FishStressHarmThreshold, starvation alone slowly harms. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishHungerStressMax = 0.6;

	/**
	 * Group stress at full: this x the share of the species' minimum group that is missing (a fish
	 * counts itself, so one of a species that needs 6 gets 5/6 of it), 0 once the group is complete.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishGroupStressMax = 0.4;

	/** Stress from an aggressive tankmate of the fish's size or larger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishTankmateStressMax = 0.6;

	/**
	 * Stocking guidance (M21, AquariaStocking): the adult fish length a litre of water carries by
	 * the old rule of thumb, an inch of fish per US gallon (2.54 cm / 3.785 L), cm/L. Guidance only,
	 * shown to the player: the simulation judges a tank by its water, not by this rule.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double StockingCapacityCmPerL = 0.67;

	/**
	 * Only a fish at least this healthy can be rehomed (M21), 0..1: no one takes a sick fish, so a
	 * dying fish cannot be moved out to spare the day's care its death (AquariaStocking::CanRehome).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishRehomeMinHealth = 0.8;

	/** Time constant of stress rising toward a higher target, hours. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishStressRiseHours = 2.0;

	/** Time constant of stress falling toward a lower target, hours (fish calm down slowly). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishStressFallHours = 12.0;

	/** Stress above which health falls (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishStressHarmThreshold = 0.5;

	/** Health lost per day at full stress (falling linearly to 0 at FishStressHarmThreshold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishHealthLossPerDay = 1.0;

	/** Stress below which health recovers (0..FishStressHarmThreshold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishStressRecoveryThreshold = 0.25;

	/** Health regained per day at no stress (falling linearly to 0 at FishStressRecoveryThreshold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishHealthRecoveryPerDay = 0.2;

	/**
	 * Individuals differ: each fish's resilience lies within 1 +- this (from its id, so it never
	 * changes), and divides the health it loses. 0..0.9.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishResilienceSpread = 0.2;

	/** Dry share of a fish's body mass (what rots), 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishBodyDryMassFraction = 0.25;

	/** Nitrogen in a fish's body, mg N per mg of body (wet) mass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double FishBodyNitrogenFraction = 0.03;

	/** Share of a dead fish's body that rots per day, releasing its nitrogen as ammonia. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double DeadFishDecayPerDay = 0.5;

	/** A dead fish has rotted away (and is gone) once this share of its body is left. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fish health")
	double DeadFishGoneFraction = 0.05;

	// ---------------------------------------------------------------- Heat (M12)
	/** Heat to warm 1 L of water by 1 degC, J/(L K) (factual: water's specific heat, 1 L taken as 1 kg). Glass and substrate are left out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat")
	double WaterHeatCapacityJPerLK = 4186.0;

	/**
	 * Heat lost through the wetted glass walls per m2 and degC of difference to the room, W/(m2 K)
	 * (approximate: glass with still room air outside, radiation included).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat")
	double GlassHeatLossWPerM2K = 6.0;

	/**
	 * Heat lost through the water surface under a cover per m2 and degC, W/(m2 K). Evaporation is
	 * folded in, as if it grew with the difference to the room (a simplification: the water level
	 * does not fall).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat")
	double SurfaceHeatLossWPerM2K = 8.0;

	/** Heat lost through the bottom pane into the stand per m2 and degC, W/(m2 K) (approximate). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat")
	double FloorHeatLossWPerM2K = 2.0;

	/** Share of a running filter pump's power that ends up as heat in the water, 0..1 (placeholder: a canister outside the tank gives part of it to the room). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat")
	double PumpHeatToWaterFraction = 0.5;

	/** Returns true when every value is usable; otherwise appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;
};
