#include "AquariaTankSimulator.h"
#include "AquariaCarbonate.h"
#include "AquariaEquipmentWear.h"
#include "AquariaFiltration.h"
#include "AquariaFishHealth.h"
#include "AquariaSim.h"
#include "AquariaSimIds.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaStateValidation.h"

namespace AquariaTankSimulatorImpl
{
	using namespace AquariaUnits;

	/** Changes the water's alkalinity by Mg (as CaCO3) and reports it. */
	void ChangeAlkalinity(FAquariaWaterState& Water, double Mg, FAquariaStepReport& Report)
	{
		Water.AlkalinityMgCaCO3 += Mg;
		Report.AlkalinityChangeMg += Mg;
	}

	/** Moves dry mass into the water's particulate pools; organic N stays bound to the degradable part. */
	void AddParticulates(FAquariaWaterState& Water, double DryMassMg, double InertFraction, double OrganicNMgN)
	{
		const double Inert = DryMassMg * FMath::Clamp(InertFraction, 0.0, 1.0);
		Water.SuspendedInertMg += Inert;
		Water.SuspendedDegradableMg += DryMassMg - Inert;
		Water.SuspendedOrganicNMgN += OrganicNMgN;
	}

	/** Gives a slot a medium's values (clamped to their ranges); the slot's id, contents and time are left alone. */
	void SetMedium(FAquariaMediaSlotState& Slot, const FAquariaMediaSlotSpec& Medium)
	{
		Slot.MediaId = Medium.MediaId;
		Slot.Process = Medium.Process;
		Slot.DebrisCapacityMg = FMath::Max(Medium.DebrisCapacityMg, 0.0);
		Slot.CaptureEfficiency = FMath::Clamp(Medium.CaptureEfficiency, 0.0, 1.0);
		Slot.BioCapacityMgNPerDay = FMath::Max(Medium.BioCapacityMgNPerDay, 0.0);
		Slot.ChemicalTarget = Medium.Process == EAquariaFilterProcess::Chemical ? Medium.ChemicalTarget : EAquariaChemicalTarget::None;
		Slot.ChemicalCapacity = FMath::Max(Medium.ChemicalCapacity, 0.0);
		Slot.ChemicalEfficiency = FMath::Clamp(Medium.ChemicalEfficiency, 0.0, 1.0);
	}

	/** Step 0b (M15): the feedings the tank's switched-on feeders give in [now, now + DtSeconds) on the clock. */
	void FeedFromFeeders(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double DtSeconds, FAquariaStepReport& Report)
	{
		// The end is reckoned exactly as the next step reckons its start (the step adds DtSeconds to
		// SimTimeSeconds), so a feeding on the boundary falls in one step, never both or neither.
		const double StartHours = StartHourOfDay + Tank.SimTimeSeconds / SecondsPerHour;
		const double EndHours = StartHourOfDay + (Tank.SimTimeSeconds + DtSeconds) / SecondsPerHour;
		if (!FMath::IsFinite(StartHours) || !FMath::IsFinite(EndHours))
		{
			return;
		}

		// Every feeding due in the step, given in time order (a long step can hold several of one
		// feeder's), so the hopper runs out on the latest; feeders in their order at the same moment.
		struct FDueFeeding
		{
			int32 FeederIndex = INDEX_NONE;
			double Hour = 0.0;
			double SimSeconds = 0.0;
		};
		TArray<FDueFeeding> Due;
		for (int32 FeederIndex = 0; FeederIndex < Tank.Feeders.Num(); ++FeederIndex)
		{
			const FAquariaFeederState& Feeder = Tank.Feeders[FeederIndex];
			if (!Feeder.bPowered)
			{
				continue;
			}
			for (const double Hour : Feeder.FeedingHours)
			{
				// The days k on which Hour + 24k falls in [StartHours, EndHours).
				const int64 FirstDay = static_cast<int64>(FMath::CeilToDouble((StartHours - Hour) / 24.0));
				const int64 EndDay = static_cast<int64>(FMath::CeilToDouble((EndHours - Hour) / 24.0));
				for (int64 Day = FirstDay; Day < EndDay; ++Day)
				{
					Due.Add({ FeederIndex, Hour, (Hour + 24.0 * static_cast<double>(Day) - StartHourOfDay) * SecondsPerHour });
				}
			}
		}
		Due.StableSort([](const FDueFeeding& A, const FDueFeeding& B) { return A.SimSeconds < B.SimSeconds; });

		for (const FDueFeeding& Each : Due)
		{
			// Feed changes the fish, the water and the ledger, never the feeders: Feeder stays valid.
			FAquariaFeederState& Feeder = Tank.Feeders[Each.FeederIndex];
			FAquariaFeederFeeding& Feeding = Report.FeederFeedings.AddDefaulted_GetRef();
			Feeding.FeederId = Feeder.FeederId;
			Feeding.Hour = Each.Hour;
			Feeding.SimSeconds = Each.SimSeconds;
			// A jammed drum (worn out, M16) turns no food out, however full the hopper.
			const double Portion = Feeder.HasFailed() ? 0.0 : FMath::Min(FMath::Max(Feeder.PortionMg, 0.0), FMath::Max(Feeder.FoodInHopperMg, 0.0));
			if (!(Portion > 0.0))
			{
				Feeding.bMissed = true;
				Feeding.bJammed = Feeder.HasFailed();
				++Feeder.FeedingsMissed;
				continue;
			}
			Feeder.FoodInHopperMg = FMath::Max(Feeder.FoodInHopperMg - Portion, 0.0);
			Feeder.FoodDispensedMg += Portion;
			++Feeder.FeedingsGiven;
			FAquariaTankSimulator::Feed(Tank, Tuning, Portion, &Feeding.Result);
			AquariaEquipmentWear::WearFeeder(Feeder, Each.SimSeconds, Report);
		}
	}

	/** A filter's flow (L/h) weighted by how much its return stirs the surface (M14), for the gas exchange. */
	double AgitatingLph(const FAquariaFilterState& Filter, double FlowLph)
	{
		const double Flow = FMath::IsFinite(FlowLph) ? FMath::Max(FlowLph, 0.0) : 0.0;
		const double Agitation = FMath::IsFinite(Filter.SurfaceAgitation) ? FMath::Clamp(Filter.SurfaceAgitation, 0.0, FAquariaFilterModelSpec::MaxSurfaceAgitation) : 1.0;
		return Flow * Agitation;
	}

	/**
	 * Gives the air-driven filters the air the pumps push now (after an action that changes the
	 * light or the air). The tank's own actions have no tuning, so the flow uses the default's
	 * clogging terms; the host's actions then refresh it with the host's tuning
	 * (FAquariaSimulation), and step 0 does every step.
	 */
	void RefreshAirDriven(FAquariaTankState& Tank)
	{
		FAquariaTankSimulator::UpdateAirDrivenFilters(Tank, FAquariaTankSimulator::GetLightLevel(Tank), FAquariaSimTuning());
	}

	/** Empties a slot of what the old medium held, recording the nitrogen that leaves with it. */
	void EmptyMedium(FAquariaTankState& Tank, FAquariaMediaSlotState& Slot)
	{
		Tank.Ledger.RemovedByMaintenanceMgN += Slot.DebrisOrganicNMgN + Slot.GetHeldAmmoniaMgN();
		Slot.DebrisOrganicNMgN = 0.0;
		Slot.DebrisDegradableMg = 0.0;
		Slot.DebrisInertMg = 0.0;
		Slot.AobMaturity = 0.0;
		Slot.NobMaturity = 0.0;
		Slot.ChemicalLoad = 0.0;
		Slot.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	}

	/** Growth factor from the water's inorganic nitrogen (ammonia + nitrate), 0..1. */
	double PlantNitrogenFactor(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning)
	{
		return FAquariaFiltration::Saturation(Water.ConcentrationPerL(Water.AmmoniaMgN + Water.NitrateMgN), Tuning.PlantNitrogenHalfSaturationMgNPerL);
	}

	/** Growth factor from the water's free CO2, 0..1. */
	double PlantCarbonFactor(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning)
	{
		return FAquariaFiltration::Saturation(AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Water), Tuning.PlantCarbonDioxideHalfSaturationMgPerL);
	}

	/** Growth factors of one plant, with the light level and the nitrogen and carbon factors shared by every plant of the tank. */
	FAquariaPlantGrowthFactors PlantGrowthFactors(const FAquariaPlantState& Plant, const FAquariaWaterState& Water, double Light, double NitrogenFactor, double CarbonFactor,
		const FAquariaSimTuning& Tuning)
	{
		FAquariaPlantGrowthFactors Factors;
		Factors.Light = FAquariaTankSimulator::GetPlantLightFactor(Light, Plant.Spec);
		const double Outside = FMath::Max3(Plant.Spec.MinTemperatureC - Water.TemperatureC, Water.TemperatureC - Plant.Spec.MaxTemperatureC, 0.0);
		Factors.Temperature = FMath::Clamp(1.0 - Outside / FMath::Max(Tuning.PlantTemperatureFalloffC, UE_SMALL_NUMBER), 0.0, 1.0);
		Factors.Nitrogen = NitrogenFactor;
		Factors.Carbon = CarbonFactor;
		const double Limit = Tuning.PlantMaxFullness * Plant.FullDryMassMg;
		Factors.Space = Limit > 0.0 ? FMath::Clamp(1.0 - Plant.DryMassMg / Limit, 0.0, 1.0) : 0.0;
		return Factors;
	}

	/** Plant dry mass per litre of water, mg/L. */
	double PlantMassPerL(const FAquariaTankState& Tank)
	{
		double MassMg = 0.0;
		for (const FAquariaPlantState& Plant : Tank.Plants)
		{
			MassMg += FMath::Max(Plant.DryMassMg, 0.0);
		}
		return Tank.Water.ConcentrationPerL(MassMg);
	}

	/**
	 * Logistic algae growth over one step, mg: as if SeedFraction of the capacity were always there
	 * (spores), slowing as the mass nears the capacity, and never past it.
	 */
	double AlgaeGrowthMg(double MassMg, double CapacityMg, double SeedFraction, double RatePerDay, double DtDays)
	{
		if (CapacityMg <= 0.0 || !(RatePerDay > 0.0))
		{
			return 0.0;
		}
		const double Room = FMath::Clamp(1.0 - MassMg / CapacityMg, 0.0, 1.0);
		const double Growth = RatePerDay * (FMath::Max(MassMg, 0.0) + FMath::Clamp(SeedFraction, 0.0, 1.0) * CapacityMg) * Room * DtDays;
		return FMath::Clamp(Growth, 0.0, FMath::Max(CapacityMg - MassMg, 0.0));
	}

	/** Mass a fish can still eat right now, mg. */
	double AppetiteMg(const FAquariaFishState& Fish, const FAquariaSimTuning& Tuning)
	{
		return FMath::Max(Fish.Hunger, 0.0) * Tuning.DailyRationFractionOfBodyMass * FMath::Max(Fish.BodyMassG, 0.0) * MilligramsPerGram;
	}

	/** Bacterial population change: logistic growth fed by substrate, slow die-off without it. */
	double UpdateMaturity(double Maturity, double GrowthPerDay, double SubstrateAvailability, double Environment, const FAquariaSimTuning& Tuning, double DtDays)
	{
		const double Growth = GrowthPerDay * Environment * SubstrateAvailability * (Maturity + Tuning.MaturitySeed) * (1.0 - Maturity);
		const double Starvation = Tuning.StarvationDecayPerDay * Maturity * (1.0 - SubstrateAvailability);
		return FMath::Clamp(Maturity + (Growth - Starvation) * DtDays, 0.0, 1.0);
	}

	/** Captures suspended particulates in mechanical media, in series, limited by remaining capacity. Floating algae pass through. */
	void ApplyMechanicalFiltration(FAquariaWaterState& Water, FAquariaFilterState& Filter, const FAquariaSimTuning& Tuning, double PassFraction, FAquariaStepReport& Report)
	{
		const double Degradable0 = Water.SuspendedDegradableMg;
		const double Inert0 = Water.SuspendedInertMg;
		const double OrganicN0 = Water.SuspendedOrganicNMgN;
		const double Solids0 = Degradable0 + Inert0;
		if (PassFraction <= 0.0 || Solids0 <= 0.0)
		{
			return;
		}

		// Share of the tank's particulates still flowing through the filter at this medium.
		double Passing = PassFraction;
		for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			if (Slot.Process != EAquariaFilterProcess::Mechanical || Slot.DebrisCapacityMg <= 0.0 || Passing <= 0.0)
			{
				continue;
			}
			const double Load = FMath::Clamp(Slot.GetDebrisMg() / Slot.DebrisCapacityMg, 0.0, 1.0);
			const double Efficiency = FMath::Clamp(Slot.CaptureEfficiency, 0.0, 1.0) * (1.0 - Tuning.CloggedCaptureEfficiencyLoss * Load);
			const double RemainingCapacityMg = FMath::Max(Slot.DebrisCapacityMg - Slot.GetDebrisMg(), 0.0);
			const double CapturedFraction = FMath::Min(Passing * Efficiency, RemainingCapacityMg / Solids0);
			if (CapturedFraction <= 0.0)
			{
				continue;
			}

			const double Degradable = FMath::Min(Degradable0 * CapturedFraction, Water.SuspendedDegradableMg);
			const double Inert = FMath::Min(Inert0 * CapturedFraction, Water.SuspendedInertMg);
			const double OrganicN = FMath::Min(OrganicN0 * CapturedFraction, Water.SuspendedOrganicNMgN);
			Water.SuspendedDegradableMg -= Degradable;
			Water.SuspendedInertMg -= Inert;
			Water.SuspendedOrganicNMgN -= OrganicN;
			Slot.DebrisDegradableMg += Degradable;
			Slot.DebrisInertMg += Inert;
			Slot.DebrisOrganicNMgN += OrganicN;

			Report.SolidsCapturedMg += Degradable + Inert;
			Passing -= CapturedFraction;
		}
	}

	/** Nitrification in the filter (ammonia -> nitrite -> nitrate) and bacterial growth. */
	void ApplyBiologicalFiltration(FAquariaWaterState& Water, FAquariaFilterState& Filter, const FAquariaSimTuning& Tuning, double PassFraction, double DtDays, FAquariaStepReport& Report)
	{
		double AobCapacity = 0.0;
		double NobCapacity = 0.0;
		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			const double SlotCapacity = FMath::Max(Slot.BioCapacityMgNPerDay, 0.0);
			AobCapacity += SlotCapacity * Slot.AobMaturity;
			NobCapacity += SlotCapacity * Slot.NobMaturity;
		}

		const double Environment = FAquariaFiltration::TemperatureFactor(Water.TemperatureC, Tuning) * FAquariaFiltration::PhFactor(Water.Ph, Tuning);
		const double AmmoniaAvailability = PassFraction > 0.0 ? FAquariaFiltration::Saturation(Water.GetAmmoniaMgNPerL(), Tuning.AmmoniaHalfSaturationMgNPerL) : 0.0;
		const double NitriteAvailability = PassFraction > 0.0 ? FAquariaFiltration::Saturation(Water.GetNitriteMgNPerL(), Tuning.NitriteHalfSaturationMgNPerL) : 0.0;

		if (PassFraction > 0.0)
		{
			// Ammonia -> nitrite. Limited by bacteria, substrate reaching the filter, and oxygen.
			const double OxygenFactorA = FAquariaFiltration::Saturation(Water.GetDissolvedOxygenMgPerL(), Tuning.OxygenHalfSaturationMgPerL);
			double AmmoniaOxidized = AobCapacity * Environment * OxygenFactorA * AmmoniaAvailability * DtDays;
			AmmoniaOxidized = FMath::Min3(AmmoniaOxidized, Water.AmmoniaMgN * PassFraction, Water.DissolvedOxygenMg / OxygenPerAmmoniaNitrogen);
			AmmoniaOxidized = FMath::Clamp(AmmoniaOxidized, 0.0, Water.AmmoniaMgN);
			Water.AmmoniaMgN -= AmmoniaOxidized;
			Water.NitriteMgN += AmmoniaOxidized;
			Water.DissolvedOxygenMg = FMath::Max(Water.DissolvedOxygenMg - AmmoniaOxidized * OxygenPerAmmoniaNitrogen, 0.0);
			// NH4+ -> NO2- releases two protons per nitrogen: the buffer is used up.
			ChangeAlkalinity(Water, -2.0 * AlkalinityPerNitrogen * AmmoniaOxidized, Report);
			Report.AmmoniaOxidizedMgN += AmmoniaOxidized;
			Report.OxygenConsumedMg += AmmoniaOxidized * OxygenPerAmmoniaNitrogen;

			// Nitrite -> nitrate. Nitrate is NOT removed by nitrification.
			const double OxygenFactorN = FAquariaFiltration::Saturation(Water.GetDissolvedOxygenMgPerL(), Tuning.OxygenHalfSaturationMgPerL);
			const double CurrentNitriteAvailability = FAquariaFiltration::Saturation(Water.GetNitriteMgNPerL(), Tuning.NitriteHalfSaturationMgNPerL);
			double NitriteOxidized = NobCapacity * Environment * OxygenFactorN * CurrentNitriteAvailability * DtDays;
			NitriteOxidized = FMath::Min3(NitriteOxidized, Water.NitriteMgN * PassFraction, Water.DissolvedOxygenMg / OxygenPerNitriteNitrogen);
			NitriteOxidized = FMath::Clamp(NitriteOxidized, 0.0, Water.NitriteMgN);
			Water.NitriteMgN -= NitriteOxidized;
			Water.NitrateMgN += NitriteOxidized;
			Water.DissolvedOxygenMg = FMath::Max(Water.DissolvedOxygenMg - NitriteOxidized * OxygenPerNitriteNitrogen, 0.0);
			Report.NitriteOxidizedMgN += NitriteOxidized;
			Report.OxygenConsumedMg += NitriteOxidized * OxygenPerNitriteNitrogen;
		}

		// Bacteria grow where they are fed (substrate reaching the media) and slowly die back without it.
		for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			if (Slot.BioCapacityMgNPerDay <= 0.0)
			{
				continue;
			}
			Slot.AobMaturity = UpdateMaturity(Slot.AobMaturity, Tuning.AobGrowthPerDay, AmmoniaAvailability, Environment, Tuning, DtDays);
			Slot.NobMaturity = UpdateMaturity(Slot.NobMaturity, Tuning.NobGrowthPerDay, NitriteAvailability, Environment, Tuning, DtDays);
		}
	}

	/**
	 * Chemical media take up their one target compound from the water passing through, in series:
	 * each takes ChemicalEfficiency of what reaches it, less as it fills, never beyond its capacity.
	 * Zeolite's ammonium exchange leaves the carbonate alkalinity unchanged (it trades ammonium for
	 * sodium or calcium; see SIMULATION_MODEL.md section 5).
	 */
	void ApplyChemicalFiltration(FAquariaWaterState& Water, FAquariaFilterState& Filter, double PassFraction, FAquariaStepReport& Report)
	{
		if (PassFraction <= 0.0)
		{
			return;
		}
		double OrganicsPassing = PassFraction;
		double AmmoniaPassing = PassFraction;
		const double Organics0 = Water.DissolvedOrganicsMg;
		const double Ammonia0 = Water.AmmoniaMgN;
		for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			if (!Slot.IsActiveChemical())
			{
				continue;
			}
			const bool bOrganics = Slot.ChemicalTarget == EAquariaChemicalTarget::DissolvedOrganics;
			double& Passing = bOrganics ? OrganicsPassing : AmmoniaPassing;
			double& Pool = bOrganics ? Water.DissolvedOrganicsMg : Water.AmmoniaMgN;
			const double Pool0 = bOrganics ? Organics0 : Ammonia0;
			const double Room = FMath::Max(Slot.ChemicalCapacity - Slot.ChemicalLoad, 0.0);
			if (Passing <= 0.0 || Pool0 <= 0.0 || Room <= 0.0)
			{
				continue;
			}
			const double Efficiency = FMath::Clamp(Slot.ChemicalEfficiency, 0.0, 1.0) * (1.0 - Slot.GetChemicalSaturation());
			const double TakenFraction = FMath::Min(Passing * Efficiency, Room / Pool0);
			const double Taken = FMath::Clamp(Pool0 * TakenFraction, 0.0, Pool);
			Pool -= Taken;
			Slot.ChemicalLoad += Taken;
			(bOrganics ? Report.DissolvedOrganicsAdsorbedMg : Report.AmmoniaAdsorbedMgN) += Taken;
			Passing -= TakenFraction;
		}
	}

	/** Clamps one value to >= 0 and finite. Returns the amount added by the correction. */
	double SanitizeNonNegative(double& Value, int32& Corrections)
	{
		if (!FMath::IsFinite(Value))
		{
			Value = 0.0;
			++Corrections;
			return 0.0;
		}
		if (Value < 0.0)
		{
			const double Added = -Value;
			Value = 0.0;
			++Corrections;
			return Added;
		}
		return 0.0;
	}

	/** Clamps a value to 0..1; not-a-number becomes Default. */
	void SanitizeUnit(double& Value, int32& Corrections, double Default = 0.0)
	{
		const double Clamped = FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0, 1.0) : Default;
		if (Clamped != Value)
		{
			Value = Clamped;
			++Corrections;
		}
	}

	/** Final validation: no negative or non-finite state. Corrections are logged and recorded. */
	void SanitizeTank(FAquariaTankState& Tank)
	{
		int32 Corrections = 0;
		double NitrogenAdded = 0.0;
		FAquariaWaterState& Water = Tank.Water;

		NitrogenAdded += SanitizeNonNegative(Water.AmmoniaMgN, Corrections);
		NitrogenAdded += SanitizeNonNegative(Water.NitriteMgN, Corrections);
		NitrogenAdded += SanitizeNonNegative(Water.NitrateMgN, Corrections);
		NitrogenAdded += SanitizeNonNegative(Water.SuspendedOrganicNMgN, Corrections);
		NitrogenAdded += SanitizeNonNegative(Water.SuspendedAlgaeNMgN, Corrections);
		SanitizeNonNegative(Water.SuspendedAlgaeMg, Corrections);
		SanitizeNonNegative(Water.DissolvedOxygenMg, Corrections);
		SanitizeNonNegative(Water.InorganicCarbonMgCO2, Corrections);
		// Alkalinity may be below 0 (strong acid), but must be a number.
		if (!FMath::IsFinite(Water.AlkalinityMgCaCO3))
		{
			Water.AlkalinityMgCaCO3 = 0.0;
			++Corrections;
		}
		SanitizeNonNegative(Water.SuspendedDegradableMg, Corrections);
		SanitizeNonNegative(Water.SuspendedInertMg, Corrections);
		SanitizeNonNegative(Water.DissolvedOrganicsMg, Corrections);
		for (FAquariaScapeItemState& Item : Tank.ScapeItems)
		{
			SanitizeNonNegative(Item.TanninRemainingMg, Corrections);
		}

		for (FAquariaFishState& Fish : Tank.Fish)
		{
			NitrogenAdded += SanitizeNonNegative(Fish.PendingExcretionMgN, Corrections);
			SanitizeUnit(Fish.Hunger, Corrections);
			SanitizeUnit(Fish.Stress, Corrections);
			// A broken health value is not a death sentence: not-a-number becomes healthy.
			SanitizeUnit(Fish.Health, Corrections, 1.0);
		}
		for (FAquariaDeadFish& Body : Tank.DeadFish)
		{
			NitrogenAdded += SanitizeNonNegative(Body.NitrogenMgN, Corrections);
			SanitizeNonNegative(Body.RemainingMg, Corrections);
		}
		for (FAquariaPlantState& Plant : Tank.Plants)
		{
			NitrogenAdded += SanitizeNonNegative(Plant.NitrogenMgN, Corrections);
			SanitizeNonNegative(Plant.DryMassMg, Corrections);
		}
		NitrogenAdded += SanitizeNonNegative(Tank.PlantLitterNMgN, Corrections);
		SanitizeNonNegative(Tank.PlantLitterMg, Corrections);
		NitrogenAdded += SanitizeNonNegative(Tank.AlgaeFilmNMgN, Corrections);
		SanitizeNonNegative(Tank.AlgaeFilmMg, Corrections);
		for (FAquariaFilterState& Filter : Tank.Filters)
		{
			SanitizeNonNegative(Filter.CurrentFlowLph, Corrections);
			SanitizeNonNegative(Filter.DrivingAirLph, Corrections);
			SanitizeUnit(Filter.PumpCondition, Corrections, 1.0);
			for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
			{
				NitrogenAdded += SanitizeNonNegative(Slot.DebrisOrganicNMgN, Corrections);
				SanitizeNonNegative(Slot.DebrisDegradableMg, Corrections);
				SanitizeNonNegative(Slot.DebrisInertMg, Corrections);
				SanitizeUnit(Slot.AobMaturity, Corrections);
				SanitizeUnit(Slot.NobMaturity, Corrections);
				// A zeolite's load is nitrogen: a correction to it is recorded like the others.
				const bool bHoldsNitrogen = Slot.Process == EAquariaFilterProcess::Chemical && Slot.ChemicalTarget == EAquariaChemicalTarget::Ammonia;
				const double Added = SanitizeNonNegative(Slot.ChemicalLoad, Corrections);
				NitrogenAdded += bHoldsNitrogen ? Added : 0.0;
			}
		}
		if (!FMath::IsFinite(Water.TemperatureC))
		{
			Water.TemperatureC = FMath::IsFinite(Tank.Room.MeanTemperatureC) ? Tank.Room.MeanTemperatureC : 25.0;
			++Corrections;
		}
		// Equipment condition (M16): a broken value is not a failure: not-a-number becomes new.
		for (FAquariaHeaterState& Heater : Tank.Heaters)
		{
			SanitizeNonNegative(Heater.EnergyUsedWh, Corrections);
			SanitizeUnit(Heater.Condition, Corrections, 1.0);
		}
		for (FAquariaFeederState& Feeder : Tank.Feeders)
		{
			// Food in the hopper is outside the tank: a correction adds no nitrogen to the water.
			SanitizeNonNegative(Feeder.FoodInHopperMg, Corrections);
			SanitizeNonNegative(Feeder.FoodDispensedMg, Corrections);
			SanitizeUnit(Feeder.Condition, Corrections, 1.0);
		}
		for (FAquariaLightState& Light : Tank.Lights)
		{
			SanitizeNonNegative(Light.EnergyUsedWh, Corrections);
		}
		for (FAquariaAirPumpState& Pump : Tank.AirPumps)
		{
			SanitizeNonNegative(Pump.EnergyUsedWh, Corrections);
			SanitizeUnit(Pump.Condition, Corrections, 1.0);
		}

		if (Corrections > 0)
		{
			Tank.InvalidValueCorrections += Corrections;
			Tank.Ledger.SanitizeCorrectionMgN += NitrogenAdded;
			UE_LOG(LogAquariaSim, Warning, TEXT("Tank %s: corrected %d invalid simulation value(s) (%.6f mg N added)."),
				*Tank.TankId.ToString(), Corrections, NitrogenAdded);
		}
	}
}

namespace AquariaTankSimulatorImpl
{
	/**
	 * The algae light factor averaged over a day of the tank's lights (M13), through the water's
	 * tint: sampled every 15 minutes, so it is exact for timers on the quarter hour.
	 */
	double DailyAlgaeLightFactor(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
	{
		constexpr int32 Samples = 96;
		const double Tint = FAquariaTankSimulator::GetTintTransmission(Tank.Water, Tuning);
		double Total = 0.0;
		for (int32 Sample = 0; Sample < Samples; ++Sample)
		{
			const double Level = FAquariaTankSimulator::GetLightLevelAt(Tank, 24.0 * Sample / Samples) * Tint;
			Total += Level > 0.0 ? FAquariaTankSimulator::GetAlgaeGrowthFactors(Tank, Tuning, Level).Light : 0.0;
		}
		return Total / Samples;
	}

	/**
	 * Step 7 (M12): the water is one temperature (well mixed). Each heater's thermostat decides at
	 * the start of the step; the heat given (heaters and pumps) is then constant through the step,
	 * so the temperature follows T(t) = Teq + (T0 - Teq) e^(-t K / C) exactly, toward
	 * Teq = room + heat / K (K: heat loss, W/K; C: heat capacity, J/K), with the room's temperature
	 * at the middle of the step. A tank without heat loss keeps its temperature, and its heaters rest.
	 */
	void ApplyHeat(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double DtSeconds, FAquariaStepReport& Report)
	{
		FAquariaWaterState& Water = Tank.Water;
		const double Loss = Tank.HeatLossWPerK;
		const double Capacity = FAquariaTankSimulator::GetHeatCapacityJPerK(Tank, Tuning);
		if (!(Loss > 0.0) || !FMath::IsFinite(Loss) || !(Capacity > 0.0))
		{
			for (FAquariaHeaterState& Heater : Tank.Heaters)
			{
				Heater.bHeating = false;
			}
			return;
		}

		const double DtHours = DtSeconds / SecondsPerHour;
		double HeaterW = 0.0;
		for (FAquariaHeaterState& Heater : Tank.Heaters)
		{
			Heater.bHeating = FAquariaTankSimulator::IsHeaterCalling(Heater, Water.TemperatureC);
			if (Heater.bHeating)
			{
				const double Power = FMath::Max(Heater.PowerW, 0.0);
				HeaterW += Power;
				Heater.EnergyUsedWh += Power * DtHours;
				Report.HeaterOnSeconds += DtSeconds;
			}
		}
		const double PumpW = FAquariaTankSimulator::GetPumpHeatW(Tank, Tuning);
		const double HeatW = HeaterW + PumpW;
		const double RoomC = Tank.Room.GetTemperatureC(HourOfDay(Tank.SimTimeSeconds + 0.5 * DtSeconds));
		const double SettlingC = RoomC + HeatW / Loss;
		const double Remaining = FMath::Exp(-Loss * DtSeconds / Capacity);
		const double StartC = Water.TemperatureC;
		// The water stays within what a saved state may hold (0..AquariaStateValidation::MaxTemperatureC):
		// a room cold enough to freeze it, or a room and heater hot enough to pass 50 degC, hold it
		// at the limit instead (a simplification: no ice and no boiling; no sensible tank gets there).
		// A temperature that is not a number is left for the step's validation to correct and count.
		const double EndC = SettlingC + (StartC - SettlingC) * Remaining;
		Water.TemperatureC = FMath::IsFinite(EndC) ? FMath::Clamp(EndC, 0.0, AquariaStateValidation::MaxTemperatureC) : EndC;

		// Heat lost to the room over the step, the integral of K (T(t) - room): what came in, less
		// what the water stored. (At a limit it also absorbs the heat the limit discards.)
		const double LostJ = HeatW * DtSeconds - Capacity * (Water.TemperatureC - StartC);
		Report.HeaterEnergyWh += HeaterW * DtHours;
		Report.PumpHeatWh += PumpW * DtHours;
		Report.HeatLostWh += LostJ / SecondsPerHour;
	}
}

FAquariaTankState FAquariaTankSimulator::MakeTank(const FGuid& TankId, double VolumeL, double TemperatureC, double Ph, double KhDkh)
{
	FAquariaTankState Tank;
	Tank.TankId = TankId.IsValid() ? TankId : FGuid::NewGuid();
	Tank.Water.VolumeL = FMath::Max(VolumeL, 0.0);
	Tank.Water.TemperatureC = TemperatureC;
	// The room is as warm as the water; the temperature stays fixed until a heat loss is set (M12).
	Tank.Room.MeanTemperatureC = TemperatureC;
	Tank.Water.DissolvedOxygenMg = AquariaUnits::OxygenSaturationMgPerL(TemperatureC) * Tank.Water.VolumeL;
	AquariaCarbonate::SetKhAndPh(Tank.Water, KhDkh, Ph);
	return Tank;
}

bool FAquariaTankSimulator::StartAt(FAquariaTankState& Tank, double SimSeconds)
{
	if (!FMath::IsFinite(SimSeconds) || SimSeconds < 0.0 || !FMath::IsFinite(Tank.SimTimeSeconds))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("StartAt: %g is not a game time a tank can start at."), SimSeconds);
		return false;
	}
	const double Shift = SimSeconds - Tank.SimTimeSeconds;
	auto Move = [Shift](double& When) { When = FMath::Max(When + Shift, 0.0); };
	Tank.SimTimeSeconds = SimSeconds;
	for (FAquariaFilterState& Filter : Tank.Filters)
	{
		for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			Move(Slot.InstalledAtSimSeconds);
		}
	}
	for (FAquariaHeaterState& Heater : Tank.Heaters)
	{
		Move(Heater.InstalledAtSimSeconds);
	}
	for (FAquariaLightState& Light : Tank.Lights)
	{
		Move(Light.InstalledAtSimSeconds);
	}
	for (FAquariaAirPumpState& Pump : Tank.AirPumps)
	{
		Move(Pump.InstalledAtSimSeconds);
	}
	for (FAquariaFeederState& Feeder : Tank.Feeders)
	{
		Move(Feeder.InstalledAtSimSeconds);
	}
	for (FAquariaPlantState& Plant : Tank.Plants)
	{
		Move(Plant.PlantedAtSimSeconds);
	}
	for (FAquariaDeadFish& Body : Tank.DeadFish)
	{
		Move(Body.DiedAtSimSeconds);
	}
	// Its first day is the one it starts on; nothing of it has been tallied yet.
	Tank.Care = FAquariaCareTally();
	Tank.Care.Day = AquariaUnits::DayNumber(SimSeconds);
	Tank.ObjectiveStreaks.Reset();
	return true;
}

FAquariaFilterState& FAquariaTankSimulator::InstallFilter(FAquariaTankState& Tank, const FAquariaFilterModelSpec& Model, const FGuid& FilterId)
{
	FAquariaFilterState& Filter = Tank.Filters.AddDefaulted_GetRef();
	Filter.FilterId = FilterId.IsValid() ? FilterId : FGuid::NewGuid();
	Filter.TankId = Tank.TankId;
	Filter.ModelId = Model.ModelId;
	Filter.NominalFlowLph = FMath::Max(Model.NominalFlowLph, 0.0);
	Filter.PowerW = FMath::Max(Model.PowerW, 0.0);
	Filter.RatedTankVolumeL = FMath::Max(Model.RatedTankVolumeL, 0.0);
	Filter.MediaResistanceFactor = FMath::Clamp(Model.MediaResistanceFactor, 0.0, 1.0);
	Filter.SurfaceAgitation = FMath::Clamp(FMath::IsFinite(Model.SurfaceAgitation) ? Model.SurfaceAgitation : 1.0, 0.0, FAquariaFilterModelSpec::MaxSurfaceAgitation);
	Filter.AirLiftWaterPerAir = FMath::Clamp(FMath::IsFinite(Model.AirLiftWaterPerAir) ? Model.AirLiftWaterPerAir : 0.0, 0.0, FAquariaFilterModelSpec::MaxAirLiftWaterPerAir);
	Filter.PumpLifeHours = FMath::Clamp(FMath::IsFinite(Model.PumpLifeHours) ? Model.PumpLifeHours : 0.0, 0.0, AquariaWear::MaxLifeHours);

	for (int32 SlotIndex = 0; SlotIndex < Model.MediaSlots.Num(); ++SlotIndex)
	{
		const FAquariaMediaSlotSpec& SlotSpec = Model.MediaSlots[SlotIndex];
		FAquariaMediaSlotState& Slot = Filter.MediaSlots.AddDefaulted_GetRef();
		// Derived from the filter id and the medium the slot holds, counting earlier slots with the
		// same medium: the same filter always has the same slot ids, and reordering the model's
		// slots keeps each medium's id.
		int32 Ordinal = 0;
		for (int32 Earlier = 0; Earlier < SlotIndex; ++Earlier)
		{
			Ordinal += Model.MediaSlots[Earlier].MediaId == SlotSpec.MediaId ? 1 : 0;
		}
		Slot.SlotId = AquariaIds::Derive(Filter.FilterId, FString(TEXT("media-slot/")) + SlotSpec.MediaId.ToString(), Ordinal);
		Slot.MediaId = SlotSpec.MediaId;
		Slot.Process = SlotSpec.Process;
		AquariaTankSimulatorImpl::SetMedium(Slot, SlotSpec);
		Slot.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	}
	// Report the flow from the start, not only after the first step: new media are clean, so the
	// clogging terms (the only tuning the flow uses) are zero and default tuning gives the same flow.
	// An air-driven filter takes its share of the air the pumps push now (M14).
	Filter.CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(Filter, FAquariaSimTuning());
	if (Filter.IsAirDriven())
	{
		AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	}
	return Filter;
}

FAquariaFishState& FAquariaTankSimulator::AddFish(FAquariaTankState& Tank, const FGuid& FishId, FName SpeciesId, double BodyMassG, double Hunger)
{
	FAquariaFishState& Fish = Tank.Fish.AddDefaulted_GetRef();
	Fish.FishId = FishId.IsValid() ? FishId : FGuid::NewGuid();
	Fish.SpeciesId = SpeciesId;
	Fish.BodyMassG = FMath::Max(BodyMassG, 0.0);
	Fish.Hunger = FMath::Clamp(Hunger, 0.0, 1.0);
	return Fish;
}

FAquariaStepReport FAquariaTankSimulator::Step(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double DtSeconds)
{
	using namespace AquariaTankSimulatorImpl;

	FAquariaStepReport Report;
	if (!FMath::IsFinite(DtSeconds) || DtSeconds <= 0.0)
	{
		return Report;
	}
	Report.Steps = 1;

	const double DtHours = DtSeconds / SecondsPerHour;
	const double DtDays = DtSeconds / SecondsPerDay;
	FAquariaWaterState& Water = Tank.Water;
	double OxygenDemandMg = 0.0; // respiration and decomposition, settled in the oxygen phase

	// 0. Lights and air pumps (M13), as they are at the start of the step: lit lights and running
	//    air pumps use their power through it; the light level drives plants and algae (step 3)
	//    and the running pumps' air the gas exchange (steps 5 and 6).
	const double LightLevel = GetLightLevel(Tank);
	{
		const double HourNow = HourOfDay(Tank.SimTimeSeconds);
		for (FAquariaLightState& Light : Tank.Lights)
		{
			if (Light.IsLitAt(HourNow))
			{
				const double Wh = FMath::Max(Light.PowerW, 0.0) * DtHours;
				Light.EnergyUsedWh += Wh;
				Report.LightEnergyWh += Wh;
			}
		}
		for (FAquariaAirPumpState& Pump : Tank.AirPumps)
		{
			Pump.bRunning = Pump.RunsAtLightLevel(LightLevel);
			if (Pump.bRunning)
			{
				const double Wh = FMath::Max(Pump.PowerW, 0.0) * DtHours;
				Pump.EnergyUsedWh += Wh;
				Report.AirPumpEnergyWh += Wh;
				Report.AirPumpOnSeconds += DtSeconds;
			}
		}
		// Air-driven filters (M14) flow on the air the running pumps push (their flow is set in step 4).
		UpdateAirDrivenFilters(Tank, LightLevel, Tuning);
	}

	// 0b. Automatic feeders (M15): each feeding hour the clock reaches in [start, end) of the step
	//     feeds at the step's start, through Feed, as a player's feeding does; an empty hopper
	//     misses it. Bounded steps keep a feeding at most a step early.
	FeedFromFeeders(Tank, Tuning, DtSeconds, Report);

	// 1. Fish: stress and health (judged on the water at the start of the step), hunger, ammonia
	//    excretion (meal-driven and basal), respiration demand. A fish whose health reaches 0 dies:
	//    its body stays in the tank (DeadFish) and rots in step 2.
	TArray<FAquariaFishStressors, TInlineAllocator<64>> Stressors;
	Stressors.Reserve(Tank.Fish.Num());
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		Stressors.Add(FAquariaFishHealth::EvaluateStressors(Tank, Fish, Tuning));
	}
	const double StressRise = 1.0 - FMath::Exp(-DtHours / FMath::Max(Tuning.FishStressRiseHours, UE_SMALL_NUMBER));
	const double StressFall = 1.0 - FMath::Exp(-DtHours / FMath::Max(Tuning.FishStressFallHours, UE_SMALL_NUMBER));
	const double ExcretionRelease = 1.0 - FMath::Exp(-DtHours / FMath::Max(Tuning.ExcretionTimeConstantHours, UE_SMALL_NUMBER));
	for (int32 FishIndex = 0; FishIndex < Tank.Fish.Num(); ++FishIndex)
	{
		FAquariaFishState& Fish = Tank.Fish[FishIndex];
		const double Target = Stressors[FishIndex].GetTotal();
		Fish.Stress = FMath::Clamp(Fish.Stress + (Target - Fish.Stress) * (Target > Fish.Stress ? StressRise : StressFall), 0.0, 1.0);
		if (Target >= Tuning.FishStressHarmThreshold)
		{
			Fish.HarmCause = Stressors[FishIndex].GetMain();
		}
		else if (Fish.Stress < Tuning.FishStressHarmThreshold)
		{
			Fish.HarmCause = EAquariaStressor::None;
		}
		const double Change = FAquariaFishHealth::GetHealthChangePerDay(Fish.Stress, Tuning, FAquariaFishHealth::GetResilience(Fish.FishId, Tuning));
		Fish.Health = FMath::Clamp(Fish.Health + Change * DtDays, 0.0, 1.0);

		Fish.Hunger = FMath::Clamp(Fish.Hunger + Tuning.HungerRisePerDay * DtDays, 0.0, 1.0);

		const double Released = Fish.PendingExcretionMgN * ExcretionRelease;
		Fish.PendingExcretionMgN -= Released;
		const double Basal = Tuning.BasalExcretionMgNPerGramPerDay * Fish.BodyMassG * DtDays;
		Water.AmmoniaMgN += Released + Basal;
		// Excreted ammonia takes up a proton as ammonium: the water gains alkalinity.
		ChangeAlkalinity(Water, (Released + Basal) * AlkalinityPerNitrogen, Report);
		Tank.Ledger.BasalExcretionMgN += Basal;
		Report.AmmoniaExcretedMgN += Released + Basal;

		OxygenDemandMg += Tuning.FishOxygenUseMgPerGramPerHour * Fish.BodyMassG * DtHours;
	}
	for (int32 FishIndex = 0; FishIndex < Tank.Fish.Num(); ++FishIndex)
	{
		const FAquariaFishState& Fish = Tank.Fish[FishIndex];
		if (Fish.Health > 0.0)
		{
			continue;
		}
		// The body enters the tank's system (living tissue was outside it); the meal it had not
		// yet excreted stays in the body.
		const double BodyMg = FMath::Max(Fish.BodyMassG, 0.0) * MilligramsPerGram;
		const double TissueN = BodyMg * FMath::Clamp(Tuning.FishBodyNitrogenFraction, 0.0, 1.0);
		FAquariaDeadFish Body;
		Body.FishId = Fish.FishId;
		Body.SpeciesId = Fish.SpeciesId;
		Body.BodyMassG = FMath::Max(Fish.BodyMassG, 0.0);
		Body.RemainingMg = BodyMg * FMath::Clamp(Tuning.FishBodyDryMassFraction, 0.0, 1.0);
		Body.NitrogenMgN = TissueN + Fish.PendingExcretionMgN;
		Body.DiedAtSimSeconds = Tank.SimTimeSeconds + DtSeconds;
		// What harmed it, even if its water was fixed while its stress eased (FAquariaFishState::HarmCause).
		Body.Cause = Fish.HarmCause != EAquariaStressor::None ? Fish.HarmCause : Stressors[FishIndex].GetMain();
		Tank.Ledger.AddedByDeadFishMgN += TissueN;
		Report.Deaths.Add(Body);
		Tank.DeadFish.Add(MoveTemp(Body));
		Stressors.RemoveAt(FishIndex);
		Tank.Fish.RemoveAt(FishIndex);
		--FishIndex;
	}

	// 2. Decomposition of degradable particulates, in the water and trapped in filter media.
	//    Trapped waste keeps releasing ammonia until the player cleans the media.
	const double DecayFraction = 1.0 - FMath::Exp(-Tuning.OrganicDecayPerDay * DtDays);
	// A share of all decomposing waste stays in the water as dissolved organics (M11).
	auto LeaveDissolvedOrganics = [&](double DecayedMass)
	{
		const double Left = FMath::Max(DecayedMass, 0.0) * FMath::Clamp(Tuning.DecayDissolvedOrganicsFraction, 0.0, 1.0);
		Water.DissolvedOrganicsMg += Left;
		Report.DissolvedOrganicsFromDecayMg += Left;
	};
	auto Decompose = [&](double& DegradableMg, double& OrganicNMgN)
	{
		const double DecayedMass = DegradableMg * DecayFraction;
		const double DecayedN = OrganicNMgN * DecayFraction;
		DegradableMg -= DecayedMass;
		OrganicNMgN -= DecayedN;
		Water.AmmoniaMgN += DecayedN;
		ChangeAlkalinity(Water, DecayedN * AlkalinityPerNitrogen, Report);
		Report.AmmoniaFromDecayMgN += DecayedN;
		Report.DegradableDecayedMg += DecayedMass;
		OxygenDemandMg += DecayedMass * Tuning.DecayOxygenUseMgPerMg;
		LeaveDissolvedOrganics(DecayedMass);
	};
	Decompose(Water.SuspendedDegradableMg, Water.SuspendedOrganicNMgN);
	for (FAquariaFilterState& Filter : Tank.Filters)
	{
		for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			Decompose(Slot.DebrisDegradableMg, Slot.DebrisOrganicNMgN);
		}
	}
	// Shed plant leaves rot on the substrate at their own rate (all of the litter decomposes).
	{
		const double LitterFraction = 1.0 - FMath::Exp(-Tuning.PlantLitterDecayPerDay * DtDays);
		const double DecayedMass = Tank.PlantLitterMg * LitterFraction;
		const double DecayedN = Tank.PlantLitterNMgN * LitterFraction;
		Tank.PlantLitterMg -= DecayedMass;
		Tank.PlantLitterNMgN -= DecayedN;
		Water.AmmoniaMgN += DecayedN;
		ChangeAlkalinity(Water, DecayedN * AlkalinityPerNitrogen, Report);
		Report.AmmoniaFromDecayMgN += DecayedN;
		Report.DegradableDecayedMg += DecayedMass;
		OxygenDemandMg += DecayedMass * Tuning.DecayOxygenUseMgPerMg;
		LeaveDissolvedOrganics(DecayedMass);
	}
	// Dead fish rot on the substrate: their nitrogen becomes ammonia. A body rotted down to
	// DeadFishGoneFraction is gone, the rest of it rotting at once.
	{
		const double BodyFraction = 1.0 - FMath::Exp(-FMath::Max(Tuning.DeadFishDecayPerDay, 0.0) * DtDays);
		auto Rot = [&](double RottedMg, double RottedN)
		{
			Water.AmmoniaMgN += RottedN;
			ChangeAlkalinity(Water, RottedN * AlkalinityPerNitrogen, Report);
			Report.AmmoniaFromDecayMgN += RottedN;
			Report.AmmoniaFromDeadFishMgN += RottedN;
			OxygenDemandMg += RottedMg * Tuning.DecayOxygenUseMgPerMg;
			LeaveDissolvedOrganics(RottedMg);
		};
		for (int32 Index = 0; Index < Tank.DeadFish.Num(); ++Index)
		{
			FAquariaDeadFish& Body = Tank.DeadFish[Index];
			const double RottedMg = Body.RemainingMg * BodyFraction;
			const double RottedN = Body.NitrogenMgN * BodyFraction;
			Body.RemainingMg -= RottedMg;
			Body.NitrogenMgN -= RottedN;
			Rot(RottedMg, RottedN);
			const double FullMg = Body.BodyMassG * MilligramsPerGram * FMath::Clamp(Tuning.FishBodyDryMassFraction, 0.0, 1.0);
			if (Body.RemainingMg <= FMath::Clamp(Tuning.DeadFishGoneFraction, 0.0, 1.0) * FullMg)
			{
				Rot(Body.RemainingMg, Body.NitrogenMgN);
				Report.RottedAway.Add(Body.FishId);
				Tank.DeadFish.RemoveAt(Index);
				--Index;
			}
		}
	}

	// Dissolved organics (M11): driftwood releases its tannins (what an item has left, at its own
	// rate), and bacteria slowly break down what is in the water (the amount after this step's decay, before the release).
	{
		const double BrokenDown = Water.DissolvedOrganicsMg * (1.0 - FMath::Exp(-FMath::Max(Tuning.DissolvedOrganicsBreakdownPerDay, 0.0) * DtDays));
		Water.DissolvedOrganicsMg -= BrokenDown;
		Report.DissolvedOrganicsBrokenDownMg += BrokenDown;
		for (FAquariaScapeItemState& Item : Tank.ScapeItems)
		{
			if (Item.TanninRemainingMg <= 0.0)
			{
				continue;
			}
			const double Released = Item.TanninRemainingMg * (1.0 - FMath::Exp(-FMath::Clamp(Item.TanninReleasePerDay, 0.0, 1.0) * DtDays));
			Item.TanninRemainingMg -= Released;
			Water.DissolvedOrganicsMg += Released;
			Report.TanninReleasedMg += Released;
		}
	}

	// 3. Plants and algae: growth limited by light, nitrogen and room (plants also by temperature
	//    and CO2, algae also by competition from plants), taking nitrogen from the water (ammonia first, then
	//    nitrate) and CO2, and releasing oxygen; respiration day and night. Old and overgrown plant leaves and
	//    dead algae film settle on the substrate as litter, which rots into ammonia (step 2); dead
	//    floating algae become particulates.
	{
		const double Light = GetLightInWater(Tank, Tuning);
		const double NitrogenFactor = PlantNitrogenFactor(Water, Tuning);
		const double CarbonFactor = Tank.Plants.IsEmpty() ? 1.0 : PlantCarbonFactor(Water, Tuning);
		TArray<double, TInlineAllocator<64>> Growth;
		Growth.SetNumZeroed(Tank.Plants.Num());
		double NitrogenNeed = 0.0;
		for (int32 Index = 0; Index < Tank.Plants.Num(); ++Index)
		{
			const FAquariaPlantState& Plant = Tank.Plants[Index];
			const double Rate = FMath::Max(Plant.Spec.MaxGrowthPerDay, 0.0) * PlantGrowthFactors(Plant, Water, Light, NitrogenFactor, CarbonFactor, Tuning).GetProduct();
			Growth[Index] = FMath::Max(Rate * Plant.DryMassMg * DtDays, 0.0);
			NitrogenNeed += Growth[Index] * Plant.Spec.NitrogenFraction;
		}
		const FAquariaAlgaeGrowthFactors Algae = GetAlgaeGrowthFactors(Tank, Tuning, Light);
		const double AlgaeNitrogenFraction = FMath::Clamp(Tuning.AlgaeNitrogenFraction, 0.0, 1.0);
		const double FilmGrowth = AlgaeGrowthMg(Tank.AlgaeFilmMg, GetAlgaeFilmCapacityMg(Water, Tuning), Tuning.AlgaeFilmSeedFraction,
			Tuning.AlgaeFilmMaxGrowthPerDay * Algae.Light * Algae.FilmNitrogen * Algae.Plants, DtDays);
		const double GreenGrowth = AlgaeGrowthMg(Water.SuspendedAlgaeMg, FMath::Max(Tuning.AlgaeGreenCapacityMgPerL, 0.0) * Water.VolumeL, Tuning.AlgaeGreenSeedFraction,
			Tuning.AlgaeGreenMaxGrowthPerDay * Algae.Light * Algae.GreenNitrogen * Algae.Plants, DtDays);
		NitrogenNeed += (FilmGrowth + GreenGrowth) * AlgaeNitrogenFraction;

		// Growth takes no more nitrogen than the water holds; when short, plants and algae all grow
		// less in proportion. The tiny margin keeps rounding from taking more than is there.
		const double Available = Water.AmmoniaMgN + Water.NitrateMgN;
		const double Share = NitrogenNeed > Available && NitrogenNeed > 0.0 ? Available / NitrogenNeed * (1.0 - 1.0e-12) : 1.0;

		double Uptake = 0.0;
		double PhotosynthesisOxygenMg = 0.0;
		for (int32 Index = 0; Index < Tank.Plants.Num(); ++Index)
		{
			FAquariaPlantState& Plant = Tank.Plants[Index];
			// Leaves lost this step, from the plant's size at the start of the step.
			const double Excess = FMath::Max(Plant.DryMassMg - Plant.FullDryMassMg, 0.0);
			const double Shed = FMath::Clamp((Tuning.PlantLeafTurnoverPerDay * Plant.DryMassMg + Tuning.PlantOvergrowthSheddingPerDay * Excess) * DtDays, 0.0, Plant.DryMassMg);
			const double ShedN = Plant.DryMassMg > 0.0 ? FMath::Min(Plant.NitrogenMgN * (Shed / Plant.DryMassMg), Plant.NitrogenMgN) : 0.0;
			OxygenDemandMg += Tuning.PlantRespirationMgO2PerGramPerHour * (Plant.DryMassMg / MilligramsPerGram) * DtHours;

			const double Grown = Growth[Index] * Share;
			const double GrownN = Grown * Plant.Spec.NitrogenFraction;
			Plant.DryMassMg += Grown - Shed;
			Plant.NitrogenMgN += GrownN - ShedN;
			Uptake += GrownN;
			Tank.PlantLitterMg += Shed;
			Tank.PlantLitterNMgN += ShedN;

			const double OxygenMg = Grown * Tuning.PlantOxygenPerDryMassMg;
			Water.DissolvedOxygenMg += OxygenMg;
			PhotosynthesisOxygenMg += OxygenMg;
			Report.PlantGrowthMg += Grown;
			Report.PlantOxygenProducedMg += OxygenMg;
			Report.PlantLitterShedMg += Shed;
		}

		// Algae: die-off from the step's starting mass, keeping each pool's nitrogen share.
		OxygenDemandMg += Tuning.AlgaeRespirationMgO2PerGramPerHour * ((Tank.AlgaeFilmMg + Water.SuspendedAlgaeMg) / MilligramsPerGram) * DtHours;
		const double FilmDeathFraction = 1.0 - FMath::Exp(-FMath::Max(Tuning.AlgaeFilmLossPerDay, 0.0) * DtDays);
		const double GreenDeathFraction = 1.0 - FMath::Exp(-FMath::Max(Tuning.AlgaeGreenLossPerDay, 0.0) * DtDays);
		const double FilmDead = Tank.AlgaeFilmMg * FilmDeathFraction;
		const double FilmDeadN = Tank.AlgaeFilmNMgN * FilmDeathFraction;
		const double GreenDead = Water.SuspendedAlgaeMg * GreenDeathFraction;
		const double GreenDeadN = Water.SuspendedAlgaeNMgN * GreenDeathFraction;

		const double FilmGrown = FilmGrowth * Share;
		const double GreenGrown = GreenGrowth * Share;
		const double AlgaeUptake = (FilmGrown + GreenGrown) * AlgaeNitrogenFraction;
		Tank.AlgaeFilmMg += FilmGrown - FilmDead;
		Tank.AlgaeFilmNMgN += FilmGrown * AlgaeNitrogenFraction - FilmDeadN;
		Water.SuspendedAlgaeMg += GreenGrown - GreenDead;
		Water.SuspendedAlgaeNMgN += GreenGrown * AlgaeNitrogenFraction - GreenDeadN;
		Tank.PlantLitterMg += FilmDead;
		Tank.PlantLitterNMgN += FilmDeadN;
		AddParticulates(Water, GreenDead, 0.0, GreenDeadN);

		const double AlgaeOxygenMg = (FilmGrown + GreenGrown) * FMath::Max(Tuning.AlgaeOxygenPerDryMassMg, 0.0);
		Water.DissolvedOxygenMg += AlgaeOxygenMg;
		Report.AlgaeGrowthMg += FilmGrown + GreenGrown;
		Report.AlgaeNitrogenUptakeMgN += AlgaeUptake;
		Report.AlgaeOxygenProducedMg += AlgaeOxygenMg;
		Report.AlgaeDiedMg += FilmDead + GreenDead;

		// Ammonia first, then nitrate; the report splits each source between plants and algae.
		const double TotalUptake = Uptake + AlgaeUptake;
		const double FromAmmonia = FMath::Min(TotalUptake, Water.AmmoniaMgN);
		const double FromNitrate = TotalUptake - FromAmmonia;
		Water.AmmoniaMgN -= FromAmmonia;
		Water.NitrateMgN -= FromNitrate;
		const double PlantPart = TotalUptake > 0.0 ? Uptake / TotalUptake : 0.0;
		Report.PlantAmmoniaUptakeMgN += FromAmmonia * PlantPart;
		Report.PlantNitrateUptakeMgN += FromNitrate * PlantPart;
		Report.AlgaeAmmoniaUptakeMgN += FromAmmonia * (1.0 - PlantPart);
		Report.AlgaeNitrateUptakeMgN += FromNitrate * (1.0 - PlantPart);
		// Taking up ammonium releases a proton, taking up nitrate takes one up (charge balance).
		ChangeAlkalinity(Water, (FromNitrate - FromAmmonia) * AlkalinityPerNitrogen, Report);

		// Photosynthesis takes CO2 for the oxygen it releases, from the water's inorganic carbon
		// (plants already grew less for want of free CO2; algae are not limited by it, a simplification).
		const double CarbonWantedMg = (PhotosynthesisOxygenMg + AlgaeOxygenMg) * CarbonDioxidePerOxygen * FMath::Max(Tuning.RespiratoryQuotient, 0.0);
		const double CarbonFixedMg = FMath::Clamp(CarbonWantedMg, 0.0, Water.InorganicCarbonMgCO2);
		Water.InorganicCarbonMgCO2 -= CarbonFixedMg;
		Report.CarbonDioxideFixedMg += CarbonFixedMg;
	}

	// 4. Filtration: flow, mechanical capture, biological conversion, then chemical media (M11) on
	//    what the bacteria left.
	for (FAquariaFilterState& Filter : Tank.Filters)
	{
		Filter.CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning);
		if (Filter.bPowered)
		{
			Filter.EnergyUsedWh += Filter.PowerW * DtHours;
		}

		// Share of the tank's water that passes through this filter during the step (well-mixed tank).
		const double PassFraction = Water.VolumeL > 0.0 ? 1.0 - FMath::Exp(-Filter.CurrentFlowLph * DtHours / Water.VolumeL) : 0.0;
		ApplyMechanicalFiltration(Water, Filter, Tuning, PassFraction, Report);
		ApplyBiologicalFiltration(Water, Filter, Tuning, PassFraction, DtDays, Report);
		ApplyChemicalFiltration(Water, Filter, PassFraction, Report);
	}

	// 5. Oxygen: respiration and decomposition, then surface gas exchange (more with filter flow and running air pumps).
	//    Decomposition continues without oxygen (anaerobic); consumption cannot exceed what is present.
	const double Consumed = FMath::Min(Water.DissolvedOxygenMg, OxygenDemandMg);
	Water.DissolvedOxygenMg -= Consumed;
	Report.OxygenConsumedMg += Consumed;

	const double SaturationMg = AquariaUnits::OxygenSaturationMgPerL(Water.TemperatureC) * Water.VolumeL;
	// The still surface, the filters' flow as each stirs it (M14) and the running air pumps' air.
	const double ExchangePerHour = GetGasExchangePerHour(Tank, Tuning, GetRunningAirflowLph(Tank, LightLevel));
	const double OxygenBefore = Water.DissolvedOxygenMg;
	Water.DissolvedOxygenMg = SaturationMg - (SaturationMg - OxygenBefore) * FMath::Exp(-ExchangePerHour * DtHours);
	Report.OxygenExchangedMg += Water.DissolvedOxygenMg - OxygenBefore;

	// 6. CO2: respiration and decomposition release it with their oxygen demand (also when oxygen
	//    runs short: decomposition goes on without it), then free CO2 moves toward equilibrium with
	//    the room's air, a little slower than oxygen. Bicarbonate stays (it is not a gas).
	const double CarbonRespiredMg = FMath::Max(OxygenDemandMg, 0.0) * CarbonDioxidePerOxygen * FMath::Max(Tuning.RespiratoryQuotient, 0.0);
	Water.InorganicCarbonMgCO2 += CarbonRespiredMg;
	Report.CarbonDioxideRespiredMg += CarbonRespiredMg;
	{
		const double FreeMgPerL = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Water);
		const double EquilibriumMgPerL = AquariaCarbonate::AirEquilibriumMgPerL(Water.TemperatureC, Tuning.AirCarbonDioxidePpm);
		const double CarbonExchangePerHour = ExchangePerHour * FMath::Max(Tuning.CarbonDioxideExchangeRatio, 0.0);
		// Moving a free-CO2 gap's worth of carbon closes the gap at most (bicarbonate buffers part
		// of it), so the exchange never overshoots the equilibrium.
		const double ExchangedMg = FMath::Max((EquilibriumMgPerL - FreeMgPerL) * Water.VolumeL * (1.0 - FMath::Exp(-CarbonExchangePerHour * DtHours)),
			-Water.InorganicCarbonMgCO2);
		Water.InorganicCarbonMgCO2 += ExchangedMg;
		Report.CarbonDioxideExchangedMg += ExchangedMg;
	}

	// 7. Heat (M12): heaters, the pumps' waste heat and the room (ApplyHeat). Last, so the step's
	//    chemistry and the fish used the temperature at its start.
	ApplyHeat(Tank, Tuning, DtSeconds, Report);

	// 7b. Wear (M16): the filters' own pumps that ran, the heaters switched on and the air pumps
	//     that ran wear for the step (feeders wore with their feedings, step 0b). The step used
	//     each part as it was at its start.
	AquariaEquipmentWear::ApplyWear(Tank, DtSeconds, Report);
	//     A pump that failed shows it at once, as a service shows the full flow at once: its
	//     filter's flow, or the air-driven filters' share of the air, is 0 from now on.
	bool bFilterPumpFailed = false;
	bool bAirPumpFailed = false;
	for (const FAquariaWearEvent& Event : Report.WearEvents)
	{
		bFilterPumpFailed |= Event.bFailed && Event.Kind == EAquariaEquipmentKind::Filter;
		bAirPumpFailed |= Event.bFailed && Event.Kind == EAquariaEquipmentKind::AirPump;
	}
	if (bFilterPumpFailed)
	{
		for (FAquariaFilterState& Filter : Tank.Filters)
		{
			if (!Filter.IsAirDriven() && Filter.HasPumpFailed())
			{
				Filter.CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning);
			}
		}
	}
	if (bAirPumpFailed)
	{
		UpdateAirDrivenFilters(Tank, LightLevel, Tuning);
	}

	// 8. Advance time, validate, and settle the pH on the water's new alkalinity and carbon.
	Tank.SimTimeSeconds += DtSeconds;
	SanitizeTank(Tank);
	AquariaCarbonate::UpdatePh(Water);
	return Report;
}

void FAquariaTankSimulator::SetBacterialMaturity(FAquariaFilterState& Filter, double AobMaturity, double NobMaturity)
{
	const double Aob = FMath::IsFinite(AobMaturity) ? FMath::Clamp(AobMaturity, 0.0, 1.0) : 0.0;
	const double Nob = FMath::IsFinite(NobMaturity) ? FMath::Clamp(NobMaturity, 0.0, 1.0) : 0.0;
	for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
	{
		if (Slot.BioCapacityMgNPerDay > 0.0)
		{
			Slot.AobMaturity = Aob;
			Slot.NobMaturity = Nob;
		}
	}
}

double FAquariaTankSimulator::GetDailyRationMg(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	double RationMg = 0.0;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		RationMg += Tuning.DailyRationFractionOfBodyMass * FMath::Max(Fish.BodyMassG, 0.0) * AquariaUnits::MilligramsPerGram;
	}
	return FMath::Max(RationMg, 0.0);
}

double FAquariaTankSimulator::Feed(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double FoodMg, FAquariaFeedResult* OutResult)
{
	using namespace AquariaTankSimulatorImpl;

	if (OutResult)
	{
		*OutResult = FAquariaFeedResult();
	}
	if (!FMath::IsFinite(FoodMg) || FoodMg <= 0.0)
	{
		return 0.0;
	}
	Tank.Ledger.AddedAsFoodMgN += FoodMg * Tuning.FoodNitrogenFraction;

	double TotalAppetiteMg = 0.0;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		TotalAppetiteMg += AppetiteMg(Fish, Tuning);
	}

	const double EatenMg = FMath::Min(FoodMg, TotalAppetiteMg);
	if (EatenMg > 0.0)
	{
		const double ExcretedShare = FMath::Max(1.0 - Tuning.AssimilatedNitrogenFraction - Tuning.FecalNitrogenFraction, 0.0);
		for (FAquariaFishState& Fish : Tank.Fish)
		{
			const double Appetite = AppetiteMg(Fish, Tuning);
			if (Appetite <= 0.0)
			{
				continue;
			}
			const double FishEatenMg = EatenMg * (Appetite / TotalAppetiteMg);
			const double FullRationMg = Tuning.DailyRationFractionOfBodyMass * Fish.BodyMassG * MilligramsPerGram;
			Fish.Hunger = FMath::Clamp(Fish.Hunger - FishEatenMg / FullRationMg, 0.0, 1.0);

			const double EatenN = FishEatenMg * Tuning.FoodNitrogenFraction;
			const double RetainedN = EatenN * Tuning.AssimilatedNitrogenFraction;
			const double ExcretedN = EatenN * ExcretedShare;
			const double FecalN = EatenN - RetainedN - ExcretedN;

			Tank.Ledger.RetainedByFishMgN += RetainedN;
			Fish.PendingExcretionMgN += ExcretedN;
			AddParticulates(Tank.Water, FishEatenMg * Tuning.FecesDryMassFraction, Tuning.FecesInertFraction, FecalN);

			if (OutResult && FishEatenMg > 0.0)
			{
				FAquariaFishMeal& Meal = OutResult->Meals.AddDefaulted_GetRef();
				Meal.FishId = Fish.FishId;
				Meal.EatenMg = FishEatenMg;
			}
		}
	}

	const double UneatenMg = FMath::Max(FoodMg - EatenMg, 0.0);
	if (UneatenMg > 0.0)
	{
		AddParticulates(Tank.Water, UneatenMg, Tuning.FoodInertFraction, UneatenMg * Tuning.FoodNitrogenFraction);
	}

	if (OutResult)
	{
		OutResult->FoodMg = FoodMg;
		OutResult->EatenMg = EatenMg;
		OutResult->UneatenMg = UneatenMg;
	}
	return EatenMg;
}

void FAquariaTankSimulator::ApplyWaterChange(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double Fraction)
{
	const double F = FMath::IsFinite(Fraction) ? FMath::Clamp(Fraction, 0.0, 1.0) : 0.0;
	if (F <= 0.0)
	{
		return;
	}
	FAquariaWaterState& Water = Tank.Water;
	const double Keep = 1.0 - F;

	Tank.Ledger.RemovedByWaterChangeMgN += Water.GetNitrogenMgN() * F;
	Water.AmmoniaMgN *= Keep;
	Water.NitriteMgN *= Keep;
	Water.NitrateMgN *= Keep;
	Water.SuspendedDegradableMg *= Keep;
	Water.SuspendedInertMg *= Keep;
	Water.SuspendedOrganicNMgN *= Keep;
	Water.SuspendedAlgaeMg *= Keep;
	Water.SuspendedAlgaeNMgN *= Keep;
	Water.DissolvedOrganicsMg *= Keep;

	// Replacement water: dechlorinated, at tank temperature, oxygen-saturated; may carry nitrate.
	const double AddedVolumeL = Water.VolumeL * F;
	const double SourceNitrateMgN = FMath::Max(Tuning.SourceWaterNitrateMgNPerL, 0.0) * AddedVolumeL;
	Water.NitrateMgN += SourceNitrateMgN;
	Tank.Ledger.AddedBySourceWaterMgN += SourceNitrateMgN;
	Water.DissolvedOxygenMg = Water.DissolvedOxygenMg * Keep + AquariaUnits::OxygenSaturationMgPerL(Water.TemperatureC) * AddedVolumeL;

	// Alkalinity and inorganic carbon mix with the source water's (its KH and pH set them).
	const double SourceAlkalinityMgPerL = FMath::Max(Tuning.SourceWaterKhDkh, 0.0) * AquariaUnits::MgCaCO3PerLPerDkh;
	const double SourceCarbonMgPerL = AquariaCarbonate::InorganicCarbonForPh(SourceAlkalinityMgPerL, Tuning.SourceWaterPh, Water.TemperatureC);
	Water.AlkalinityMgCaCO3 = Water.AlkalinityMgCaCO3 * Keep + SourceAlkalinityMgPerL * AddedVolumeL;
	Water.InorganicCarbonMgCO2 = Water.InorganicCarbonMgCO2 * Keep + SourceCarbonMgPerL * AddedVolumeL;
	AquariaCarbonate::UpdatePh(Water);
}

double FAquariaTankSimulator::AddBuffer(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	FAquariaWaterState& Water = Tank.Water;
	const double Room = AquariaCarbonate::MaxBufferedKhDkh - Water.GetKhDkh();
	const double AddedDkh = FMath::Min(FMath::Max(Tuning.BufferDoseDkh, 0.0), Room);
	if (!(AddedDkh > 0.0) || !(Water.VolumeL > 0.0))
	{
		return 0.0;
	}
	// Sodium bicarbonate: one equivalent of alkalinity and one mole of inorganic carbon per mole.
	const double AlkalinityMg = AddedDkh * AquariaUnits::MgCaCO3PerLPerDkh * Water.VolumeL;
	Water.AlkalinityMgCaCO3 += AlkalinityMg;
	Water.InorganicCarbonMgCO2 += AlkalinityMg * AquariaUnits::CarbonPerBicarbonateAlkalinity;
	AquariaCarbonate::UpdatePh(Water);
	return AddedDkh;
}

bool FAquariaTankSimulator::CleanMedia(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method)
{
	FAquariaFilterState* Filter = Tank.FindFilter(FilterId);
	FAquariaMediaSlotState* Slot = Filter ? Filter->MediaSlots.FindByPredicate([&SlotId](const FAquariaMediaSlotState& S) { return S.SlotId == SlotId; }) : nullptr;
	if (!Slot)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("CleanMedia: filter %s / slot %s not found in tank %s."), *FilterId.ToString(), *SlotId.ToString(), *Tank.TankId.ToString());
		return false;
	}

	double DebrisRemoved = 1.0;
	double BacteriaLoss = 1.0;
	switch (Method)
	{
	case EAquariaMediaCleaning::GentleRinseInTankWater:
		DebrisRemoved = Tuning.GentleRinseDebrisRemoved;
		BacteriaLoss = Tuning.GentleRinseBacteriaLoss;
		break;
	case EAquariaMediaCleaning::RinseInTapWater:
		DebrisRemoved = Tuning.TapWaterRinseDebrisRemoved;
		BacteriaLoss = Tuning.TapWaterRinseBacteriaLoss;
		break;
	case EAquariaMediaCleaning::Replace:
	default:
		break;
	}
	DebrisRemoved = FMath::Clamp(DebrisRemoved, 0.0, 1.0);
	BacteriaLoss = FMath::Clamp(BacteriaLoss, 0.0, 1.0);

	const double RemovedN = Slot->DebrisOrganicNMgN * DebrisRemoved;
	Tank.Ledger.RemovedByMaintenanceMgN += RemovedN;
	Slot->DebrisOrganicNMgN -= RemovedN;
	Slot->DebrisDegradableMg *= 1.0 - DebrisRemoved;
	Slot->DebrisInertMg *= 1.0 - DebrisRemoved;
	Slot->AobMaturity *= 1.0 - BacteriaLoss;
	Slot->NobMaturity *= 1.0 - BacteriaLoss;

	if (Method == EAquariaMediaCleaning::Replace)
	{
		AquariaTankSimulatorImpl::EmptyMedium(Tank, *Slot);
	}

	Filter->CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(*Filter, Tuning);
	return true;
}

bool FAquariaTankSimulator::ReplaceMedia(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& FilterId, const FGuid& SlotId, const FAquariaMediaSlotSpec& Medium)
{
	FAquariaFilterState* Filter = Tank.FindFilter(FilterId);
	FAquariaMediaSlotState* Slot = Filter ? Filter->MediaSlots.FindByPredicate([&SlotId](const FAquariaMediaSlotState& S) { return S.SlotId == SlotId; }) : nullptr;
	if (!Slot)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceMedia: filter %s / slot %s not found in tank %s."), *FilterId.ToString(), *SlotId.ToString(), *Tank.TankId.ToString());
		return false;
	}
	TArray<FString> Errors;
	if (!IsUsableMedium(Medium, FString::Printf(TEXT("ReplaceMedia: medium %s"), *Medium.MediaId.ToString()), Errors))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("%s"), *FString::Join(Errors, TEXT(" ")));
		return false;
	}
	if (Medium.Process != Slot->Process)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceMedia: medium %s is %s; slot %s takes %s media."), *Medium.MediaId.ToString(),
			*UEnum::GetValueAsString(Medium.Process), *SlotId.ToString(), *UEnum::GetValueAsString(Slot->Process));
		return false;
	}
	AquariaTankSimulatorImpl::EmptyMedium(Tank, *Slot);
	AquariaTankSimulatorImpl::SetMedium(*Slot, Medium);
	Filter->CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(*Filter, Tuning);
	return true;
}

bool FAquariaTankSimulator::IsUsableMedium(const FAquariaMediaSlotSpec& Medium, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	auto Fail = [&](const FString& Message) { OutErrors.Add(FString::Printf(TEXT("%s: %s"), *Where, *Message)); };
	if (Medium.MediaId.IsNone())
	{
		Fail(TEXT("MediaId is not set."));
	}
	if (Medium.Process != EAquariaFilterProcess::Mechanical && Medium.Process != EAquariaFilterProcess::Biological && Medium.Process != EAquariaFilterProcess::Chemical)
	{
		Fail(FString::Printf(TEXT("Process %d is not a filtration process."), static_cast<int32>(Medium.Process)));
	}
	auto NonNegative = [&](const TCHAR* Name, double Value)
	{
		if (!FMath::IsFinite(Value) || Value < 0.0)
		{
			Fail(FString::Printf(TEXT("%s must be >= 0 (is %g)."), Name, Value));
		}
	};
	auto Fraction = [&](const TCHAR* Name, double Value)
	{
		if (!FMath::IsFinite(Value) || Value < 0.0 || Value > 1.0)
		{
			Fail(FString::Printf(TEXT("%s must be within 0..1 (is %g)."), Name, Value));
		}
	};
	NonNegative(TEXT("DebrisCapacityMg"), Medium.DebrisCapacityMg);
	Fraction(TEXT("CaptureEfficiency"), Medium.CaptureEfficiency);
	NonNegative(TEXT("BioCapacityMgNPerDay"), Medium.BioCapacityMgNPerDay);
	NonNegative(TEXT("ChemicalCapacity"), Medium.ChemicalCapacity);
	Fraction(TEXT("ChemicalEfficiency"), Medium.ChemicalEfficiency);
	if (Medium.ChemicalTarget != EAquariaChemicalTarget::None && Medium.ChemicalTarget != EAquariaChemicalTarget::DissolvedOrganics && Medium.ChemicalTarget != EAquariaChemicalTarget::Ammonia)
	{
		Fail(FString::Printf(TEXT("ChemicalTarget %d is not a target."), static_cast<int32>(Medium.ChemicalTarget)));
	}
	else if (Medium.ChemicalTarget != EAquariaChemicalTarget::None && Medium.Process != EAquariaFilterProcess::Chemical)
	{
		Fail(TEXT("Only a chemical medium may have a ChemicalTarget."));
	}
	return OutErrors.Num() == ErrorsBefore;
}

FAquariaLightState& FAquariaTankSimulator::InstallLight(FAquariaTankState& Tank, const FAquariaLightSpec& Model, const FGuid& LightId, double OnHour, double OffHour)
{
	FAquariaLightState& Light = Tank.Lights.AddDefaulted_GetRef();
	Light.LightId = LightId.IsValid() ? LightId : FGuid::NewGuid();
	Light.ModelId = Model.ModelId;
	Light.PowerW = FMath::Clamp(FMath::IsFinite(Model.PowerW) ? Model.PowerW : 0.0, 0.0, FAquariaLightSpec::MaxPowerW);
	Light.Intensity = FMath::Clamp(FMath::IsFinite(Model.Intensity) ? Model.Intensity : 0.0, 0.0, FAquariaLightSpec::MaxIntensity);
	Light.OnHour = FMath::Clamp(FMath::IsFinite(OnHour) ? OnHour : 10.0, 0.0, 24.0);
	Light.OffHour = FMath::Clamp(FMath::IsFinite(OffHour) ? OffHour : 20.0, 0.0, 24.0);
	Light.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	return Light;
}

bool FAquariaTankSimulator::SetLightSchedule(FAquariaTankState& Tank, const FGuid& LightId, double OnHour, double OffHour)
{
	FAquariaLightState* Light = Tank.FindLight(LightId);
	const auto IsHour = [](double Hour) { return FMath::IsFinite(Hour) && Hour >= 0.0 && Hour <= 24.0; };
	if (!Light || !IsHour(OnHour) || !IsHour(OffHour))
	{
		return false;
	}
	Light->OnHour = OnHour;
	Light->OffHour = OffHour;
	AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	return true;
}

bool FAquariaTankSimulator::SetLightPowered(FAquariaTankState& Tank, const FGuid& LightId, bool bPowered)
{
	FAquariaLightState* Light = Tank.FindLight(LightId);
	if (!Light)
	{
		return false;
	}
	Light->bPowered = bPowered;
	AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	return true;
}

bool FAquariaTankSimulator::ReplaceLight(FAquariaTankState& Tank, const FGuid& LightId, const FAquariaLightSpec& Model)
{
	FAquariaLightState* Light = Tank.FindLight(LightId);
	TArray<FString> Errors;
	if (!Light || !IsUsableLight(Model, TEXT("Light"), Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceLight: %s"), *Error);
		}
		return false;
	}
	FAquariaLightState Replacement;
	Replacement.LightId = Light->LightId;
	Replacement.ModelId = Model.ModelId;
	Replacement.PowerW = Model.PowerW;
	Replacement.Intensity = Model.Intensity;
	Replacement.OnHour = Light->OnHour;
	Replacement.OffHour = Light->OffHour;
	Replacement.bPowered = Light->bPowered;
	Replacement.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	*Light = Replacement;
	AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	return true;
}

bool FAquariaTankSimulator::IsUsableLight(const FAquariaLightSpec& Model, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	auto Within = [&](const TCHAR* Name, double Value, double Min, double Max)
	{
		if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: %s must be within %g..%g (is %g)."), *Where, Name, Min, Max, Value));
		}
	};
	if (Model.ModelId.IsNone())
	{
		OutErrors.Add(FString::Printf(TEXT("%s: ModelId is missing."), *Where));
	}
	Within(TEXT("PowerW"), Model.PowerW, 0.0, FAquariaLightSpec::MaxPowerW);
	Within(TEXT("Intensity"), Model.Intensity, 0.0, FAquariaLightSpec::MaxIntensity);
	return OutErrors.Num() == ErrorsBefore;
}

FAquariaAirPumpState& FAquariaTankSimulator::InstallAirPump(FAquariaTankState& Tank, const FAquariaAirPumpSpec& Model, const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
{
	FAquariaAirPumpState& Pump = Tank.AirPumps.AddDefaulted_GetRef();
	Pump.AirPumpId = AirPumpId.IsValid() ? AirPumpId : FGuid::NewGuid();
	Pump.ModelId = Model.ModelId;
	Pump.PowerW = FMath::Clamp(FMath::IsFinite(Model.PowerW) ? Model.PowerW : 0.0, 0.0, FAquariaAirPumpSpec::MaxPowerW);
	Pump.AirflowLph = FMath::Clamp(FMath::IsFinite(Model.AirflowLph) ? Model.AirflowLph : 0.0, 0.0, FAquariaAirPumpSpec::MaxAirflowLph);
	Pump.LifeHours = FMath::Clamp(FMath::IsFinite(Model.LifeHours) ? Model.LifeHours : 0.0, 0.0, AquariaWear::MaxLifeHours);
	Pump.Mode = IsAirPumpMode(Mode) ? Mode : EAquariaAirPumpMode::Off;
	Pump.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	return Pump;
}

bool FAquariaTankSimulator::SetAirPumpMode(FAquariaTankState& Tank, const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
{
	FAquariaAirPumpState* Pump = Tank.FindAirPump(AirPumpId);
	if (!Pump || !IsAirPumpMode(Mode))
	{
		return false;
	}
	Pump->Mode = Mode;
	AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	return true;
}

bool FAquariaTankSimulator::ReplaceAirPump(FAquariaTankState& Tank, const FGuid& AirPumpId, const FAquariaAirPumpSpec& Model)
{
	FAquariaAirPumpState* Pump = Tank.FindAirPump(AirPumpId);
	TArray<FString> Errors;
	if (!Pump || !IsUsableAirPump(Model, TEXT("Air pump"), Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceAirPump: %s"), *Error);
		}
		return false;
	}
	FAquariaAirPumpState Replacement;
	Replacement.AirPumpId = Pump->AirPumpId;
	Replacement.ModelId = Model.ModelId;
	Replacement.PowerW = Model.PowerW;
	Replacement.AirflowLph = Model.AirflowLph;
	Replacement.LifeHours = Model.LifeHours;
	Replacement.Mode = Pump->Mode;
	Replacement.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	*Pump = Replacement;
	AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
	return true;
}

bool FAquariaTankSimulator::IsUsableAirPump(const FAquariaAirPumpSpec& Model, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	auto Within = [&](const TCHAR* Name, double Value, double Min, double Max)
	{
		if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: %s must be within %g..%g (is %g)."), *Where, Name, Min, Max, Value));
		}
	};
	if (Model.ModelId.IsNone())
	{
		OutErrors.Add(FString::Printf(TEXT("%s: ModelId is missing."), *Where));
	}
	Within(TEXT("PowerW"), Model.PowerW, 0.0, FAquariaAirPumpSpec::MaxPowerW);
	Within(TEXT("AirflowLph"), Model.AirflowLph, 0.0, FAquariaAirPumpSpec::MaxAirflowLph);
	Within(TEXT("LifeHours"), Model.LifeHours, 0.0, AquariaWear::MaxLifeHours);
	return OutErrors.Num() == ErrorsBefore;
}

// ---------------------------------------------------------------------------------------------
// Automatic feeders (M15)

TArray<double> FAquariaTankSimulator::MakeFeedingSchedule(const TArray<double>& Hours, int32 MaxFeedings)
{
	TArray<double> Sorted = Hours.FilterByPredicate([](double Hour) { return FMath::IsFinite(Hour) && Hour >= 0.0 && Hour < 24.0; });
	Sorted.Sort();
	TArray<double> Kept;
	// The same rule IsValidFeedingSchedule checks, rounding included.
	constexpr double Gap = FAquariaFeederSpec::MinFeedingGapHours - FAquariaFeederSpec::FeedingGapToleranceHours;
	for (const double Hour : Sorted)
	{
		if (Kept.Num() >= MaxFeedings)
		{
			break;
		}
		// Ascending, so the last kept is the nearest before it; around midnight, the first kept.
		if (!Kept.IsEmpty() && (Hour - Kept.Last() < Gap || Kept[0] + 24.0 - Hour < Gap))
		{
			continue;
		}
		Kept.Add(Hour);
	}
	return Kept;
}

bool FAquariaTankSimulator::IsValidFeedingSchedule(const TArray<double>& Hours, int32 MaxFeedings, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	if (Hours.Num() > FMath::Max(MaxFeedings, 0))
	{
		OutErrors.Add(FString::Printf(TEXT("%s: %d feedings a day; it gives at most %d."), *Where, Hours.Num(), FMath::Max(MaxFeedings, 0)));
	}
	constexpr double Gap = FAquariaFeederSpec::MinFeedingGapHours;
	for (int32 Index = 0; Index < Hours.Num(); ++Index)
	{
		const double Hour = Hours[Index];
		if (!FMath::IsFinite(Hour) || Hour < 0.0 || Hour >= 24.0)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: feeding hour %g is not on the clock (0..24, 24 excluded)."), *Where, Hour));
		}
		else if (Index > 0 && !(Hour - Hours[Index - 1] >= Gap - FAquariaFeederSpec::FeedingGapToleranceHours))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: feeding hours must rise, at least %g h apart (%g after %g)."), *Where, Gap, Hour, Hours[Index - 1]));
		}
	}
	if (OutErrors.Num() == ErrorsBefore && Hours.Num() > 1 && !(Hours[0] + 24.0 - Hours.Last() >= Gap - FAquariaFeederSpec::FeedingGapToleranceHours))
	{
		OutErrors.Add(FString::Printf(TEXT("%s: the last feeding (%g) and the first (%g) must stand at least %g h apart around midnight."), *Where, Hours.Last(), Hours[0], Gap));
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool FAquariaTankSimulator::IsUsableFeeder(const FAquariaFeederSpec& Model, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	auto Fail = [&](const FString& Message) { OutErrors.Add(FString::Printf(TEXT("%s: %s"), *Where, *Message)); };
	if (Model.ModelId.IsNone())
	{
		Fail(TEXT("ModelId is missing."));
	}
	if (!FMath::IsFinite(Model.HopperCapacityMg) || !(Model.HopperCapacityMg > 0.0) || Model.HopperCapacityMg > FAquariaFeederSpec::MaxHopperCapacityMg)
	{
		Fail(FString::Printf(TEXT("HopperCapacityMg must be above 0 and at most %g (is %g)."), FAquariaFeederSpec::MaxHopperCapacityMg, Model.HopperCapacityMg));
	}
	if (!FMath::IsFinite(Model.MinPortionMg) || !FMath::IsFinite(Model.MaxPortionMg) || !(Model.MinPortionMg > 0.0) || Model.MaxPortionMg < Model.MinPortionMg
		|| Model.MaxPortionMg > FAquariaFeederSpec::MaxPortionLimitMg)
	{
		Fail(FString::Printf(TEXT("portions must satisfy 0 < MinPortionMg <= MaxPortionMg <= %g (are %g and %g)."), FAquariaFeederSpec::MaxPortionLimitMg, Model.MinPortionMg, Model.MaxPortionMg));
	}
	if (Model.MaxFeedingsPerDay < 1 || Model.MaxFeedingsPerDay > FAquariaFeederSpec::MaxFeedingsLimit)
	{
		Fail(FString::Printf(TEXT("MaxFeedingsPerDay must be within 1..%d (is %d)."), FAquariaFeederSpec::MaxFeedingsLimit, Model.MaxFeedingsPerDay));
	}
	if (Model.LifeFeedings < 0 || Model.LifeFeedings > AquariaWear::MaxLifeFeedings)
	{
		Fail(FString::Printf(TEXT("LifeFeedings must be within 0..%d (is %d)."), AquariaWear::MaxLifeFeedings, Model.LifeFeedings));
	}
	return OutErrors.Num() == ErrorsBefore;
}

FAquariaFeederState& FAquariaTankSimulator::InstallFeeder(FAquariaTankState& Tank, const FAquariaFeederSpec& Model, const FGuid& FeederId, const TArray<double>& Hours, double PortionMg, bool bPowered)
{
	auto Finite = [](double Value, double Fallback) { return FMath::IsFinite(Value) ? Value : Fallback; };
	FAquariaFeederState& Feeder = Tank.Feeders.AddDefaulted_GetRef();
	Feeder.FeederId = FeederId.IsValid() ? FeederId : FGuid::NewGuid();
	Feeder.ModelId = Model.ModelId;
	Feeder.HopperCapacityMg = FMath::Clamp(Finite(Model.HopperCapacityMg, 0.0), 0.0, FAquariaFeederSpec::MaxHopperCapacityMg);
	Feeder.MinPortionMg = FMath::Clamp(Finite(Model.MinPortionMg, 0.0), 0.0, FAquariaFeederSpec::MaxPortionLimitMg);
	Feeder.MaxPortionMg = FMath::Clamp(Finite(Model.MaxPortionMg, 0.0), Feeder.MinPortionMg, FAquariaFeederSpec::MaxPortionLimitMg);
	Feeder.MaxFeedingsPerDay = FMath::Clamp(Model.MaxFeedingsPerDay, 0, FAquariaFeederSpec::MaxFeedingsLimit);
	Feeder.LifeFeedings = FMath::Clamp(Model.LifeFeedings, 0, AquariaWear::MaxLifeFeedings);
	Feeder.FoodInHopperMg = Feeder.HopperCapacityMg;
	Feeder.PortionMg = FMath::Clamp(Finite(PortionMg, Feeder.MinPortionMg), Feeder.MinPortionMg, Feeder.MaxPortionMg);
	Feeder.FeedingHours = MakeFeedingSchedule(Hours, Feeder.MaxFeedingsPerDay);
	Feeder.bPowered = bPowered;
	Feeder.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	return Feeder;
}

bool FAquariaTankSimulator::SetFeederSchedule(FAquariaTankState& Tank, const FGuid& FeederId, const TArray<double>& Hours)
{
	FAquariaFeederState* Feeder = Tank.FindFeeder(FeederId);
	if (!Feeder)
	{
		return false;
	}
	TArray<double> Sorted = Hours;
	Sorted.Sort();
	TArray<FString> Errors;
	if (!IsValidFeedingSchedule(Sorted, Feeder->MaxFeedingsPerDay, TEXT("SetFeederSchedule"), Errors))
	{
		return false;
	}
	Feeder->FeedingHours = MoveTemp(Sorted);
	return true;
}

bool FAquariaTankSimulator::SetFeederPortion(FAquariaTankState& Tank, const FGuid& FeederId, double PortionMg)
{
	FAquariaFeederState* Feeder = Tank.FindFeeder(FeederId);
	if (!Feeder || !FMath::IsFinite(PortionMg) || PortionMg < Feeder->MinPortionMg - UE_KINDA_SMALL_NUMBER || PortionMg > Feeder->MaxPortionMg + UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	Feeder->PortionMg = FMath::Clamp(PortionMg, Feeder->MinPortionMg, Feeder->MaxPortionMg);
	return true;
}

bool FAquariaTankSimulator::SetFeederPowered(FAquariaTankState& Tank, const FGuid& FeederId, bool bPowered)
{
	FAquariaFeederState* Feeder = Tank.FindFeeder(FeederId);
	if (!Feeder)
	{
		return false;
	}
	Feeder->bPowered = bPowered;
	return true;
}

double FAquariaTankSimulator::RefillFeeder(FAquariaTankState& Tank, const FGuid& FeederId)
{
	FAquariaFeederState* Feeder = Tank.FindFeeder(FeederId);
	if (!Feeder)
	{
		return -1.0;
	}
	const double Added = FMath::Max(Feeder->HopperCapacityMg - FMath::Max(Feeder->FoodInHopperMg, 0.0), 0.0);
	Feeder->FoodInHopperMg = Feeder->HopperCapacityMg;
	return Added;
}

bool FAquariaTankSimulator::ReplaceFeeder(FAquariaTankState& Tank, const FGuid& FeederId, const FAquariaFeederSpec& Model)
{
	FAquariaFeederState* Feeder = Tank.FindFeeder(FeederId);
	TArray<FString> Errors;
	if (!Feeder || !IsUsableFeeder(Model, TEXT("Feeder"), Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceFeeder: %s"), *Error);
		}
		return false;
	}
	FAquariaTankState Scratch;
	Scratch.SimTimeSeconds = Tank.SimTimeSeconds;
	FAquariaFeederState Replacement = InstallFeeder(Scratch, Model, Feeder->FeederId, Feeder->FeedingHours, Feeder->PortionMg, Feeder->bPowered);
	*Feeder = MoveTemp(Replacement);
	return true;
}

FAquariaHeaterState& FAquariaTankSimulator::InstallHeater(FAquariaTankState& Tank, const FAquariaHeaterSpec& Model, const FGuid& HeaterId, double SetpointC)
{
	FAquariaHeaterState& Heater = Tank.Heaters.AddDefaulted_GetRef();
	Heater.HeaterId = HeaterId.IsValid() ? HeaterId : FGuid::NewGuid();
	Heater.ModelId = Model.ModelId;
	Heater.PowerW = FMath::Clamp(FMath::IsFinite(Model.PowerW) ? Model.PowerW : 0.0, 0.0, FAquariaHeaterSpec::MaxPowerW);
	Heater.MinSetpointC = Model.MinSetpointC;
	Heater.MaxSetpointC = FMath::Max(Model.MaxSetpointC, Model.MinSetpointC);
	Heater.ThermostatBandC = FMath::Clamp(FMath::IsFinite(Model.ThermostatBandC) ? Model.ThermostatBandC : 0.0, 0.0, FAquariaHeaterSpec::MaxThermostatBandC);
	Heater.LifeHours = FMath::Clamp(FMath::IsFinite(Model.LifeHours) ? Model.LifeHours : 0.0, 0.0, AquariaWear::MaxLifeHours);
	Heater.SetpointC = FMath::Clamp(FMath::IsFinite(SetpointC) ? SetpointC : 0.5 * (Heater.MinSetpointC + Heater.MaxSetpointC), Heater.MinSetpointC, Heater.MaxSetpointC);
	Heater.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	return Heater;
}

bool FAquariaTankSimulator::SetHeaterSetpoint(FAquariaTankState& Tank, const FGuid& HeaterId, double SetpointC)
{
	FAquariaHeaterState* Heater = Tank.FindHeater(HeaterId);
	if (!Heater || !FMath::IsFinite(SetpointC))
	{
		return false;
	}
	Heater->SetpointC = FMath::Clamp(SetpointC, Heater->MinSetpointC, Heater->MaxSetpointC);
	return true;
}

bool FAquariaTankSimulator::SetHeaterPowered(FAquariaTankState& Tank, const FGuid& HeaterId, bool bPowered)
{
	FAquariaHeaterState* Heater = Tank.FindHeater(HeaterId);
	if (!Heater)
	{
		return false;
	}
	Heater->bPowered = bPowered;
	if (!bPowered)
	{
		Heater->bHeating = false;
	}
	return true;
}

bool FAquariaTankSimulator::FindEquipmentKind(const FAquariaTankState& Tank, const FGuid& EquipmentId, EAquariaEquipmentKind& OutKind)
{
	if (!EquipmentId.IsValid())
	{
		return false;
	}
	if (Tank.Filters.ContainsByPredicate([&EquipmentId](const FAquariaFilterState& Filter) { return Filter.FilterId == EquipmentId; }))
	{
		OutKind = EAquariaEquipmentKind::Filter;
	}
	else if (Tank.FindHeater(EquipmentId))
	{
		OutKind = EAquariaEquipmentKind::Heater;
	}
	else if (Tank.FindLight(EquipmentId))
	{
		OutKind = EAquariaEquipmentKind::Light;
	}
	else if (Tank.FindAirPump(EquipmentId))
	{
		OutKind = EAquariaEquipmentKind::AirPump;
	}
	else if (Tank.FindFeeder(EquipmentId))
	{
		OutKind = EAquariaEquipmentKind::Feeder;
	}
	else
	{
		return false;
	}
	return true;
}

bool FAquariaTankSimulator::ServiceEquipment(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind)
{
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Filter;
	if (!FindEquipmentKind(Tank, EquipmentId, Kind))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ServiceEquipment: tank %s has no equipment %s."), *Tank.TankId.ToString(), *EquipmentId.ToString());
		return false;
	}
	if (OutKind)
	{
		*OutKind = Kind;
	}
	switch (Kind)
	{
	case EAquariaEquipmentKind::Filter:
	{
		FAquariaFilterState* Filter = Tank.Filters.FindByPredicate([&EquipmentId](const FAquariaFilterState& Each) { return Each.FilterId == EquipmentId; });
		if (Filter->IsAirDriven())
		{
			return false; // no pump of its own: the air pump that drives it is serviced instead
		}
		Filter->PumpCondition = 1.0;
		Filter->CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(*Filter, Tuning);
		return true;
	}
	case EAquariaEquipmentKind::Heater:
		Tank.FindHeater(EquipmentId)->Condition = 1.0;
		return true;
	case EAquariaEquipmentKind::AirPump:
		Tank.FindAirPump(EquipmentId)->Condition = 1.0;
		UpdateAirDrivenFilters(Tank, GetLightLevel(Tank), Tuning);
		return true;
	case EAquariaEquipmentKind::Feeder:
		Tank.FindFeeder(EquipmentId)->Condition = 1.0;
		return true;
	default:
		return false; // a light does not wear
	}
}

bool FAquariaTankSimulator::RemoveEquipment(FAquariaTankState& Tank, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind)
{
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Filter;
	if (!FindEquipmentKind(Tank, EquipmentId, Kind))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveEquipment: tank %s has no equipment %s."), *Tank.TankId.ToString(), *EquipmentId.ToString());
		return false;
	}
	if (OutKind)
	{
		*OutKind = Kind;
	}
	switch (Kind)
	{
	case EAquariaEquipmentKind::Heater:
		Tank.Heaters.RemoveAll([&EquipmentId](const FAquariaHeaterState& Each) { return Each.HeaterId == EquipmentId; });
		return true;
	case EAquariaEquipmentKind::Light:
		Tank.Lights.RemoveAll([&EquipmentId](const FAquariaLightState& Each) { return Each.LightId == EquipmentId; });
		AquariaTankSimulatorImpl::RefreshAirDriven(Tank); // a pump on the lights' timer may stop
		return true;
	case EAquariaEquipmentKind::AirPump:
		Tank.AirPumps.RemoveAll([&EquipmentId](const FAquariaAirPumpState& Each) { return Each.AirPumpId == EquipmentId; });
		AquariaTankSimulatorImpl::RefreshAirDriven(Tank);
		return true;
	case EAquariaEquipmentKind::Feeder:
		Tank.Feeders.RemoveAll([&EquipmentId](const FAquariaFeederState& Each) { return Each.FeederId == EquipmentId; });
		return true;
	default:
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveEquipment: %s is tank %s's filter; a filter is swapped, not removed."), *EquipmentId.ToString(), *Tank.TankId.ToString());
		return false;
	}
}

bool FAquariaTankSimulator::ReplaceHeater(FAquariaTankState& Tank, const FGuid& HeaterId, const FAquariaHeaterSpec& Model)
{
	FAquariaHeaterState* Heater = Tank.FindHeater(HeaterId);
	TArray<FString> Errors;
	if (!Heater || !IsUsableHeater(Model, TEXT("Heater"), Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceHeater: %s"), *Error);
		}
		return false;
	}
	FAquariaHeaterState Replacement;
	Replacement.HeaterId = Heater->HeaterId;
	Replacement.ModelId = Model.ModelId;
	Replacement.PowerW = Model.PowerW;
	Replacement.MinSetpointC = Model.MinSetpointC;
	Replacement.MaxSetpointC = Model.MaxSetpointC;
	Replacement.ThermostatBandC = Model.ThermostatBandC;
	Replacement.LifeHours = Model.LifeHours;
	Replacement.SetpointC = FMath::Clamp(Heater->SetpointC, Model.MinSetpointC, Model.MaxSetpointC);
	Replacement.bPowered = Heater->bPowered;
	Replacement.InstalledAtSimSeconds = Tank.SimTimeSeconds;
	*Heater = Replacement;
	return true;
}

bool FAquariaTankSimulator::IsUsableHeater(const FAquariaHeaterSpec& Model, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	auto Within = [&](const TCHAR* Name, double Value, double Min, double Max)
	{
		if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
		{
			OutErrors.Add(FString::Printf(TEXT("%s: %s must be within %g..%g (is %g)."), *Where, Name, Min, Max, Value));
		}
	};
	if (Model.ModelId.IsNone())
	{
		OutErrors.Add(FString::Printf(TEXT("%s: ModelId is missing."), *Where));
	}
	Within(TEXT("PowerW"), Model.PowerW, 0.0, FAquariaHeaterSpec::MaxPowerW);
	Within(TEXT("MinSetpointC"), Model.MinSetpointC, 0.0, AquariaStateValidation::MaxTemperatureC);
	Within(TEXT("MaxSetpointC"), Model.MaxSetpointC, 0.0, AquariaStateValidation::MaxTemperatureC);
	Within(TEXT("ThermostatBandC"), Model.ThermostatBandC, 0.0, FAquariaHeaterSpec::MaxThermostatBandC);
	Within(TEXT("LifeHours"), Model.LifeHours, 0.0, AquariaWear::MaxLifeHours);
	if (FMath::IsFinite(Model.MinSetpointC) && FMath::IsFinite(Model.MaxSetpointC) && Model.MinSetpointC > Model.MaxSetpointC)
	{
		OutErrors.Add(FString::Printf(TEXT("%s: MinSetpointC (%g) must not be above MaxSetpointC (%g)."), *Where, Model.MinSetpointC, Model.MaxSetpointC));
	}
	return OutErrors.Num() == ErrorsBefore;
}

double FAquariaTankSimulator::GetHeatLossWPerK(double WidthCm, double DepthCm, double WaterHeightCm, const FAquariaSimTuning& Tuning)
{
	if (!FMath::IsFinite(WidthCm) || !FMath::IsFinite(DepthCm) || !FMath::IsFinite(WaterHeightCm) || WidthCm <= 0.0 || DepthCm <= 0.0 || WaterHeightCm <= 0.0)
	{
		return 0.0;
	}
	constexpr double SquareCmPerSquareM = 10000.0;
	const double WallsM2 = 2.0 * (WidthCm + DepthCm) * WaterHeightCm / SquareCmPerSquareM;
	const double PlanM2 = WidthCm * DepthCm / SquareCmPerSquareM;
	const double Loss = WallsM2 * Tuning.GlassHeatLossWPerM2K + PlanM2 * (Tuning.SurfaceHeatLossWPerM2K + Tuning.FloorHeatLossWPerM2K);
	return FMath::IsFinite(Loss) ? FMath::Max(Loss, 0.0) : 0.0;
}

double FAquariaTankSimulator::GetHeatCapacityJPerK(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	return FMath::Max(Tank.Water.VolumeL, 0.0) * FMath::Max(Tuning.WaterHeatCapacityJPerLK, 0.0);
}

double FAquariaTankSimulator::GetRoomTemperatureC(const FAquariaTankState& Tank)
{
	return Tank.Room.GetTemperatureC(AquariaUnits::HourOfDay(Tank.SimTimeSeconds));
}

double FAquariaTankSimulator::GetPumpHeatW(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	double Watts = 0.0;
	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		if (Filter.bPowered)
		{
			Watts += FMath::Max(Filter.PowerW, 0.0);
		}
	}
	return Watts * FMath::Clamp(Tuning.PumpHeatToWaterFraction, 0.0, 1.0);
}

double FAquariaTankSimulator::GetHeatNeededW(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double TemperatureC, double RoomC)
{
	if (!(Tank.HeatLossWPerK > 0.0) || !FMath::IsFinite(TemperatureC) || !FMath::IsFinite(RoomC))
	{
		return 0.0;
	}
	return FMath::Max(Tank.HeatLossWPerK * (TemperatureC - RoomC) - GetPumpHeatW(Tank, Tuning), 0.0);
}

double FAquariaTankSimulator::GetSettlingTemperatureC(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double RoomC, double HeaterW)
{
	if (!(Tank.HeatLossWPerK > 0.0))
	{
		return Tank.Water.TemperatureC;
	}
	return RoomC + (FMath::Max(HeaterW, 0.0) + GetPumpHeatW(Tank, Tuning)) / Tank.HeatLossWPerK;
}

double FAquariaTankSimulator::GetThermalTimeConstantHours(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	return Tank.HeatLossWPerK > 0.0 ? GetHeatCapacityJPerK(Tank, Tuning) / Tank.HeatLossWPerK / AquariaUnits::SecondsPerHour : 0.0;
}

bool FAquariaTankSimulator::IsHeaterCalling(const FAquariaHeaterState& Heater, double WaterTemperatureC)
{
	// A failed heater (worn out, M16) does not heat.
	if (!Heater.bPowered || Heater.HasFailed() || !(Heater.PowerW > 0.0) || !FMath::IsFinite(WaterTemperatureC))
	{
		return false;
	}
	if (WaterTemperatureC < Heater.GetSwitchOnC())
	{
		return true;
	}
	if (WaterTemperatureC > Heater.GetSwitchOffC())
	{
		return false;
	}
	return Heater.bHeating;
}

double FAquariaTankSimulator::GetClarityPercent(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning)
{
	return GetParticleClarityPercent(Water, Tuning) * GetAlgaeClarityPercent(Water, Tuning) / 100.0 * GetTintTransmission(Water, Tuning);
}

double FAquariaTankSimulator::GetTintTransmission(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning)
{
	const double Transmission = FMath::Exp(-FMath::Max(Water.GetDissolvedOrganicsMgPerL(), 0.0) / FMath::Max(Tuning.TintScaleMgPerL, UE_SMALL_NUMBER));
	return FMath::IsFinite(Transmission) ? FMath::Clamp(Transmission, 0.0, 1.0) : 1.0;
}

double FAquariaTankSimulator::GetParticleClarityPercent(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning)
{
	return 100.0 * FMath::Exp(-Water.GetSuspendedSolidsMgPerL() / FMath::Max(Tuning.ClaritySolidsScaleMgPerL, UE_SMALL_NUMBER));
}

double FAquariaTankSimulator::GetAlgaeClarityPercent(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning)
{
	return 100.0 * FMath::Exp(-Water.GetSuspendedAlgaeMgPerL() / FMath::Max(Tuning.ClarityAlgaeScaleMgPerL, UE_SMALL_NUMBER));
}

double FAquariaTankSimulator::GetLightHoursPerDay(const FAquariaTankState& Tank)
{
	const FAquariaLightState* Only = nullptr;
	int32 Powered = 0;
	for (const FAquariaLightState& Light : Tank.Lights)
	{
		if (Light.bPowered && Light.Intensity > 0.0)
		{
			Only = &Light;
			++Powered;
		}
	}
	if (Powered <= 1)
	{
		return Only ? Only->GetTimerHoursPerDay() : 0.0;
	}
	// Several lights: the minutes of the day some light is lit.
	int32 LitMinutes = 0;
	for (int32 Minute = 0; Minute < 24 * 60; ++Minute)
	{
		LitMinutes += GetLightLevelAt(Tank, Minute / 60.0) > 0.0 ? 1 : 0;
	}
	return LitMinutes / 60.0;
}

FAquariaAlgaeGrowthFactors FAquariaTankSimulator::GetAlgaeGrowthFactors(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double LightLevel)
{
	using namespace AquariaTankSimulatorImpl;
	FAquariaAlgaeGrowthFactors Factors;
	const double Level = FMath::IsFinite(LightLevel) ? FMath::Clamp(LightLevel, 0.0, FAquariaLightSpec::MaxIntensity) : 0.0;
	Factors.Light = Level > 0.0 ? Level / (Level + FMath::Max(Tuning.AlgaeLightHalfSaturation, UE_SMALL_NUMBER)) : 0.0;
	const double NitrogenMgNPerL = Tank.Water.ConcentrationPerL(Tank.Water.AmmoniaMgN + Tank.Water.NitrateMgN);
	Factors.FilmNitrogen = FAquariaFiltration::Saturation(NitrogenMgNPerL, Tuning.AlgaeFilmNitrogenHalfSaturationMgNPerL);
	Factors.GreenNitrogen = FAquariaFiltration::Saturation(NitrogenMgNPerL, Tuning.AlgaeGreenNitrogenHalfSaturationMgNPerL);
	Factors.Plants = 1.0 / (1.0 + PlantMassPerL(Tank) / FMath::Max(Tuning.AlgaePlantHalfSuppressionMgPerL, UE_SMALL_NUMBER));
	return Factors;
}

double FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	const FAquariaAlgaeGrowthFactors Factors = GetAlgaeGrowthFactors(Tank, Tuning, 0.0);
	return FMath::Max(Tuning.AlgaeFilmMaxGrowthPerDay, 0.0) * AquariaTankSimulatorImpl::DailyAlgaeLightFactor(Tank, Tuning) * Factors.FilmNitrogen * Factors.Plants
		- FMath::Max(Tuning.AlgaeFilmLossPerDay, 0.0);
}

double FAquariaTankSimulator::GetAlgaeGreenNetGrowthPerDay(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	const FAquariaAlgaeGrowthFactors Factors = GetAlgaeGrowthFactors(Tank, Tuning, 0.0);
	return FMath::Max(Tuning.AlgaeGreenMaxGrowthPerDay, 0.0) * AquariaTankSimulatorImpl::DailyAlgaeLightFactor(Tank, Tuning) * Factors.GreenNitrogen * Factors.Plants
		- FMath::Max(Tuning.AlgaeGreenLossPerDay, 0.0);
}

double FAquariaTankSimulator::GetAlgaeFilmCapacityMg(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning)
{
	return FMath::Max(Tuning.AlgaeFilmCapacityMgPerL, 0.0) * FMath::Max(Water.VolumeL, 0.0);
}

double FAquariaTankSimulator::GetAlgaeFilmCoverage(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	const double CapacityMg = GetAlgaeFilmCapacityMg(Tank.Water, Tuning);
	return CapacityMg > 0.0 ? FMath::Clamp(Tank.AlgaeFilmMg / CapacityMg, 0.0, 1.0) : 0.0;
}

bool FAquariaTankSimulator::RemoveFish(FAquariaTankState& Tank, const FGuid& FishId)
{
	const int32 Index = Tank.Fish.IndexOfByPredicate([&FishId](const FAquariaFishState& Fish) { return Fish.FishId == FishId; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	const double Pending = Tank.Fish[Index].PendingExcretionMgN;
	if (FMath::IsFinite(Pending) && Pending > 0.0)
	{
		Tank.Water.AmmoniaMgN += Pending;
		Tank.Water.AlkalinityMgCaCO3 += Pending * AquariaUnits::AlkalinityPerNitrogen;
	}
	Tank.Fish.RemoveAt(Index);
	return true;
}

int32 FAquariaTankSimulator::RemoveDeadFish(FAquariaTankState& Tank)
{
	const int32 Removed = Tank.DeadFish.Num();
	for (const FAquariaDeadFish& Body : Tank.DeadFish)
	{
		Tank.Ledger.RemovedWithDeadFishMgN += Body.NitrogenMgN;
	}
	Tank.DeadFish.Reset();
	return Removed;
}

int32 FAquariaTankSimulator::SetSpecies(FAquariaTankState& Tank, const TArray<FAquariaTankSpecies>& Entries)
{
	auto Same = [](const FAquariaTankSpecies& A, const FAquariaTankSpecies& B)
	{
		return A.SpeciesId == B.SpeciesId && A.Sim.AdultBodyMassG == B.Sim.AdultBodyMassG
			&& A.Sim.TemperatureC.Min == B.Sim.TemperatureC.Min && A.Sim.TemperatureC.Max == B.Sim.TemperatureC.Max && A.Sim.TemperatureC.Preferred == B.Sim.TemperatureC.Preferred
			&& A.Sim.Ph.Min == B.Sim.Ph.Min && A.Sim.Ph.Max == B.Sim.Ph.Max && A.Sim.Ph.Preferred == B.Sim.Ph.Preferred
			&& A.SocialGroupMinimum == B.SocialGroupMinimum && A.AdultLengthCm == B.AdultLengthCm && A.Aggression == B.Aggression;
	};
	int32 Changed = 0;
	for (const FAquariaTankSpecies& Entry : Entries)
	{
		FAquariaTankSpecies* Existing = Tank.Species.FindByPredicate([&Entry](const FAquariaTankSpecies& Each) { return Each.SpeciesId == Entry.SpeciesId; });
		if (!Existing)
		{
			Tank.Species.Add(Entry);
			++Changed;
		}
		else if (!Same(*Existing, Entry))
		{
			*Existing = Entry;
			++Changed;
		}
	}
	return Changed;
}

double FAquariaTankSimulator::ScrubGlass(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	using namespace AquariaTankSimulatorImpl;
	const double Fraction = FMath::IsFinite(Tuning.AlgaeScrubRemovedFraction) ? FMath::Clamp(Tuning.AlgaeScrubRemovedFraction, 0.0, 1.0) : 0.0;
	const double LooseMg = Tank.AlgaeFilmMg * Fraction;
	if (!(LooseMg > 0.0))
	{
		return 0.0;
	}
	const double LooseN = FMath::Min(Tank.AlgaeFilmNMgN * Fraction, Tank.AlgaeFilmNMgN);
	Tank.AlgaeFilmMg -= LooseMg;
	Tank.AlgaeFilmNMgN -= LooseN;
	AddParticulates(Tank.Water, LooseMg, 0.0, LooseN);
	return LooseMg;
}

double FAquariaTankSimulator::GetLightLevelAt(const FAquariaTankState& Tank, double HourOfDay)
{
	double Level = 0.0;
	for (const FAquariaLightState& Light : Tank.Lights)
	{
		if (Light.IsLitAt(HourOfDay) && Light.Intensity > 0.0)
		{
			Level += Light.Intensity;
		}
	}
	return FMath::Clamp(Level, 0.0, FAquariaLightSpec::MaxIntensity);
}

double FAquariaTankSimulator::GetLightLevel(const FAquariaTankState& Tank)
{
	return GetLightLevelAt(Tank, AquariaUnits::HourOfDay(Tank.SimTimeSeconds));
}

double FAquariaTankSimulator::GetLightInWater(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	return GetLightLevel(Tank) * GetTintTransmission(Tank.Water, Tuning);
}

double FAquariaTankSimulator::GetRunningAirflowLph(const FAquariaTankState& Tank, double LightLevel)
{
	double AirflowLph = 0.0;
	for (const FAquariaAirPumpState& Pump : Tank.AirPumps)
	{
		if (Pump.RunsAtLightLevel(LightLevel))
		{
			AirflowLph += Pump.GetEffectiveAirflowLph();
		}
	}
	return AirflowLph;
}

double FAquariaTankSimulator::GetGasExchangePerHour(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph)
{
	const double VolumeL = Tank.Water.VolumeL;
	if (!(VolumeL > 0.0))
	{
		return FMath::Max(Tuning.BaseReaerationPerHour, 0.0);
	}
	const double Air = FMath::IsFinite(AirflowLph) ? FMath::Max(AirflowLph, 0.0) : 0.0;
	return FMath::Max(Tuning.BaseReaerationPerHour + Tuning.FlowReaerationPerTurnover * GetAgitatingTurnoversPerHour(Tank)
		+ Tuning.AirReaerationPerAirTurnover * Air / VolumeL, 0.0);
}

double FAquariaTankSimulator::GetAgitatingTurnoversPerHour(const FAquariaTankState& Tank)
{
	const double VolumeL = Tank.Water.VolumeL;
	if (!(VolumeL > 0.0))
	{
		return 0.0;
	}
	double AgitatingLph = 0.0;
	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		AgitatingLph += AquariaTankSimulatorImpl::AgitatingLph(Filter, Filter.CurrentFlowLph);
	}
	return AgitatingLph / VolumeL;
}

double FAquariaTankSimulator::GetGasExchangePerHourAtAirflow(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double AirflowLph)
{
	const double VolumeL = Tank.Water.VolumeL;
	if (!(VolumeL > 0.0))
	{
		return FMath::Max(Tuning.BaseReaerationPerHour, 0.0);
	}
	const double Air = FMath::IsFinite(AirflowLph) ? FMath::Max(AirflowLph, 0.0) : 0.0;
	const int32 AirDriven = Tank.Filters.FilterByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); }).Num();
	double AgitatingLph = 0.0;
	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		// The air-driven filters share this air as UpdateAirDrivenFilters shares the pumps'.
		const double Flow = Filter.IsAirDriven() ? FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning, Air / AirDriven) : Filter.CurrentFlowLph;
		AgitatingLph += AquariaTankSimulatorImpl::AgitatingLph(Filter, Flow);
	}
	return FMath::Max(Tuning.BaseReaerationPerHour + Tuning.FlowReaerationPerTurnover * AgitatingLph / VolumeL
		+ Tuning.AirReaerationPerAirTurnover * Air / VolumeL, 0.0);
}

void FAquariaTankSimulator::UpdateAirDrivenFilters(FAquariaTankState& Tank, double LightLevel, const FAquariaSimTuning& Tuning)
{
	int32 AirDriven = 0;
	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		AirDriven += Filter.IsAirDriven() ? 1 : 0;
	}
	if (AirDriven == 0)
	{
		return;
	}
	// Simplified: one gang valve shares the pumps' air equally among the air-driven filters. The
	// air still breaks the surface (in their lift tubes), so it counts for gas exchange as before.
	const double Share = GetRunningAirflowLph(Tank, LightLevel) / AirDriven;
	for (FAquariaFilterState& Filter : Tank.Filters)
	{
		if (Filter.IsAirDriven())
		{
			Filter.DrivingAirLph = FMath::IsFinite(Share) ? FMath::Max(Share, 0.0) : 0.0;
			Filter.CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(Filter, Tuning);
		}
	}
}

FAquariaFilterSwapPreview FAquariaTankSimulator::PreviewFilterSwap(const FAquariaFilterState& Filter, const FAquariaFilterModelSpec& Model)
{
	FAquariaFilterSwapPreview Preview;
	double AobPopulation = 0.0;
	double NobPopulation = 0.0;
	for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
	{
		const double Capacity = FMath::IsFinite(Slot.BioCapacityMgNPerDay) ? FMath::Max(Slot.BioCapacityMgNPerDay, 0.0) : 0.0;
		Preview.OldBioCapacityMgNPerDay += Capacity;
		AobPopulation += Capacity * FMath::Clamp(Slot.AobMaturity, 0.0, 1.0);
		NobPopulation += Capacity * FMath::Clamp(Slot.NobMaturity, 0.0, 1.0);
	}
	for (const FAquariaMediaSlotSpec& Slot : Model.MediaSlots)
	{
		Preview.NewBioCapacityMgNPerDay += FMath::IsFinite(Slot.BioCapacityMgNPerDay) ? FMath::Max(Slot.BioCapacityMgNPerDay, 0.0) : 0.0;
	}
	const double NewCapacity = Preview.NewBioCapacityMgNPerDay;
	Preview.AobMaturity = NewCapacity > 0.0 ? FMath::Min(AobPopulation / NewCapacity, 1.0) : 0.0;
	Preview.NobMaturity = NewCapacity > 0.0 ? FMath::Min(NobPopulation / NewCapacity, 1.0) : 0.0;
	const double Before = AobPopulation + NobPopulation;
	const double After = NewCapacity * (Preview.AobMaturity + Preview.NobMaturity);
	Preview.KeptShare = Before > 0.0 ? FMath::Clamp(After / Before, 0.0, 1.0) : 1.0;
	Preview.NewWorkingCapacityMgNPerDay = NewCapacity * FMath::Min(Preview.AobMaturity, Preview.NobMaturity);
	return Preview;
}

bool FAquariaTankSimulator::ReplaceFilter(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& FilterId, const FAquariaFilterModelSpec& Model)
{
	const int32 Index = Tank.Filters.IndexOfByPredicate([&FilterId](const FAquariaFilterState& Filter) { return Filter.FilterId == FilterId; });
	if (Index == INDEX_NONE)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceFilter: filter %s not found in tank %s."), *FilterId.ToString(), *Tank.TankId.ToString());
		return false;
	}
	TArray<FString> Errors;
	if (!IsUsableFilterModel(Model, TEXT("Filter"), Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceFilter: %s"), *Error);
		}
		return false;
	}
	FAquariaFilterState Old = Tank.Filters[Index];
	const FAquariaFilterSwapPreview Preview = PreviewFilterSwap(Old, Model);
	// What the old media held leaves with them (the bacteria move, below).
	for (FAquariaMediaSlotState& Slot : Old.MediaSlots)
	{
		AquariaTankSimulatorImpl::EmptyMedium(Tank, Slot);
	}

	// Install the new model in place: same id, tank and switch; a new pump and energy meter.
	FAquariaTankState Scratch;
	Scratch.TankId = Tank.TankId;
	Scratch.SimTimeSeconds = Tank.SimTimeSeconds;
	FAquariaFilterState Replacement = InstallFilter(Scratch, Model, Old.FilterId);
	Replacement.bPowered = Old.bPowered;
	for (FAquariaMediaSlotState& Slot : Replacement.MediaSlots)
	{
		if (Slot.BioCapacityMgNPerDay > 0.0)
		{
			Slot.AobMaturity = Preview.AobMaturity;
			Slot.NobMaturity = Preview.NobMaturity;
		}
	}
	Tank.Filters[Index] = MoveTemp(Replacement);
	FAquariaFilterState& Installed = Tank.Filters[Index];
	Installed.CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(Installed, Tuning);
	UpdateAirDrivenFilters(Tank, GetLightLevel(Tank), Tuning);
	return true;
}

bool FAquariaTankSimulator::IsUsableFilterModel(const FAquariaFilterModelSpec& Model, const FString& Where, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	auto Fail = [&](const FString& Message) { OutErrors.Add(FString::Printf(TEXT("%s: %s"), *Where, *Message)); };
	if (Model.ModelId.IsNone())
	{
		Fail(TEXT("ModelId is not set."));
	}
	auto Within = [&](const TCHAR* Name, double Value, double Min, double Max)
	{
		if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
		{
			Fail(FString::Printf(TEXT("%s must be within %g..%g (is %g)."), Name, Min, Max, Value));
		}
	};
	constexpr double Huge = 1.0e9;
	Within(TEXT("NominalFlowLph"), Model.NominalFlowLph, 0.0, Huge);
	Within(TEXT("PowerW"), Model.PowerW, 0.0, Huge);
	Within(TEXT("RatedTankVolumeL"), Model.RatedTankVolumeL, 0.0, Huge);
	Within(TEXT("MediaResistanceFactor"), Model.MediaResistanceFactor, 0.0, 1.0);
	Within(TEXT("SurfaceAgitation"), Model.SurfaceAgitation, 0.0, FAquariaFilterModelSpec::MaxSurfaceAgitation);
	Within(TEXT("AirLiftWaterPerAir"), Model.AirLiftWaterPerAir, 0.0, FAquariaFilterModelSpec::MaxAirLiftWaterPerAir);
	Within(TEXT("PumpLifeHours"), Model.PumpLifeHours, 0.0, AquariaWear::MaxLifeHours);
	for (int32 SlotIndex = 0; SlotIndex < Model.MediaSlots.Num(); ++SlotIndex)
	{
		IsUsableMedium(Model.MediaSlots[SlotIndex], FString::Printf(TEXT("%s: media slot %d"), *Where, SlotIndex + 1), OutErrors);
	}
	return OutErrors.Num() == ErrorsBefore;
}

double FAquariaTankSimulator::GetPlantLightFactor(double LightLevel, const FAquariaPlantSpec& Spec)
{
	return LightLevel > 0.0 ? LightLevel / (LightLevel + FMath::Max(Spec.LightHalfSaturation, UE_SMALL_NUMBER)) : 0.0;
}

bool FAquariaTankSimulator::CanTrimPlant(const FAquariaPlantState& Plant, const FAquariaSimTuning& Tuning)
{
	return Plant.GetFullness() > Tuning.TrimTargetFullness;
}

FAquariaPlantGrowthFactors FAquariaTankSimulator::GetPlantGrowthFactors(const FAquariaTankState& Tank, const FAquariaPlantState& Plant, const FAquariaSimTuning& Tuning)
{
	using namespace AquariaTankSimulatorImpl;
	return PlantGrowthFactors(Plant, Tank.Water, GetLightInWater(Tank, Tuning), PlantNitrogenFactor(Tank.Water, Tuning), PlantCarbonFactor(Tank.Water, Tuning), Tuning);
}

FAquariaPlantState& FAquariaTankSimulator::AddPlant(FAquariaTankState& Tank, const FGuid& ItemId, const FAquariaPlantSpec& Spec, double Scale, double Fullness)
{
	FAquariaPlantState& Plant = Tank.Plants.AddDefaulted_GetRef();
	Plant.ItemId = ItemId;
	Plant.Spec = Spec;
	const double SafeScale = FMath::IsFinite(Scale) ? FMath::Max(Scale, 0.0) : 0.0;
	Plant.FullDryMassMg = FMath::Max(Spec.FullDryMassMg, 0.0) * SafeScale * SafeScale;
	Plant.DryMassMg = Plant.FullDryMassMg * (FMath::IsFinite(Fullness) ? FMath::Max(Fullness, 0.0) : 0.0);
	Plant.NitrogenMgN = Plant.DryMassMg * FMath::Max(Spec.NitrogenFraction, 0.0);
	Plant.PlantedAtSimSeconds = Tank.SimTimeSeconds;
	Tank.Ledger.AddedWithPlantsMgN += Plant.NitrogenMgN;
	return Plant;
}

void FAquariaTankSimulator::UpdatePlant(FAquariaTankState& Tank, FAquariaPlantState& Plant, const FAquariaPlantSpec& Spec, double Scale)
{
	const double SafeScale = FMath::IsFinite(Scale) ? FMath::Max(Scale, 0.0) : 0.0;
	const double NewFullMg = FMath::Max(Spec.FullDryMassMg, 0.0) * SafeScale * SafeScale;
	const double Ratio = Plant.FullDryMassMg > 0.0 ? NewFullMg / Plant.FullDryMassMg : 0.0;
	const double NewNitrogenMgN = Plant.NitrogenMgN * Ratio;
	if (NewNitrogenMgN >= Plant.NitrogenMgN)
	{
		Tank.Ledger.AddedWithPlantsMgN += NewNitrogenMgN - Plant.NitrogenMgN;
	}
	else
	{
		Tank.Ledger.RemovedWithPlantsMgN += Plant.NitrogenMgN - NewNitrogenMgN;
	}
	Plant.Spec = Spec;
	Plant.FullDryMassMg = NewFullMg;
	Plant.DryMassMg *= Ratio;
	Plant.NitrogenMgN = NewNitrogenMgN;
}

bool FAquariaTankSimulator::RemovePlant(FAquariaTankState& Tank, const FGuid& ItemId)
{
	const int32 Index = Tank.Plants.IndexOfByPredicate([&ItemId](const FAquariaPlantState& Plant) { return Plant.ItemId == ItemId; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Tank.Ledger.RemovedWithPlantsMgN += Tank.Plants[Index].NitrogenMgN;
	Tank.Plants.RemoveAt(Index);
	return true;
}

double FAquariaTankSimulator::TrimPlant(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FGuid& ItemId)
{
	FAquariaPlantState* Plant = Tank.FindPlant(ItemId);
	if (!Plant)
	{
		return 0.0;
	}
	const double TargetMg = Plant->FullDryMassMg * FMath::Max(Tuning.TrimTargetFullness, 0.0);
	const double CutMg = Plant->DryMassMg - TargetMg;
	if (!(CutMg > 0.0) || Plant->DryMassMg <= 0.0)
	{
		return 0.0;
	}
	const double CutN = FMath::Min(Plant->NitrogenMgN * (CutMg / Plant->DryMassMg), Plant->NitrogenMgN);
	Plant->DryMassMg = TargetMg;
	Plant->NitrogenMgN -= CutN;
	Tank.Ledger.RemovedByTrimmingMgN += CutN;
	return CutMg;
}
