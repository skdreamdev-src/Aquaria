#include "UI/AquariaWaterView.h"

#include "AquariaCarbonate.h"
#include "AquariaCycling.h"
#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFilterView.h"

#define LOCTEXT_NAMESPACE "AquariaWaterView"

namespace AquariaWaterViewImpl
{
	using namespace AquariaUIFormat;

	/** What the filters' chemical media do about one target, in rising order of what to say. */
	enum class EChemicalMedium : uint8
	{
		/** No medium takes it up. */
		None,
		/** The only media for it are used up. */
		UsedUp,
		/** A medium could take it up, but its filter has no flow. */
		Stopped,
		/** A medium takes it up. */
		Working
	};

	/** The media for one target: what they do, and the name of the one that says it. */
	struct FChemicalMedia
	{
		EChemicalMedium State = EChemicalMedium::None;
		/** As it reads mid-sentence ("activated carbon"). */
		FText Name;
		/** A medium for this target the tank offers, mid-sentence; empty when it offers none. */
		FText Offered;
	};

	/** The filters' combined condition, for explanations. */
	struct FFilterContext
	{
		bool bHasFilter = false;
		bool bRunning = false;
		/**
		 * The filters' flow as a share of what their drives allow (FAquariaFiltration::GetDrivenFlowLph):
		 * low when clogging or wear holds them back, not when a sponge filter gets little air.
		 */
		double FlowFraction = 0.0;
		bool bHasBioCapacity = false;
		/** Whether any filter has a chemical slot (somewhere to put a chemical medium). */
		bool bHasChemicalSlot = false;
		/** Whether any filter is driven by the air pump's air (a sponge filter, M14). */
		bool bAirDriven = false;
		/** Whether a switched-on air-driven filter gets no air now (so it does not flow). */
		bool bAirStarved = false;
		/** Whether a switched-on filter's own pump has worn out (M16), so it does not flow. */
		bool bPumpBroken = false;
		/** The air-driven filters that get air: what their air lifts, as a share of their maximum flow (1 without any). */
		double AirLiftFraction = 1.0;
		FChemicalMedia Organics;
		FChemicalMedia Ammonia;
	};

	FText MediumName(const UAquariaFilterMediaCatalog* Catalog, FName MediaId)
	{
		const UAquariaFilterMediaDefinition* Medium = Catalog ? Catalog->FindMedium(MediaId) : nullptr;
		return MidSentence(Medium && !Medium->DisplayName.IsEmpty() ? Medium->DisplayName : NameFromId(MediaId));
	}

	/** A medium's state counts if it says more than what is known (working beats stopped, beats used up). */
	void NoteChemical(FChemicalMedia& Media, EChemicalMedium State, const UAquariaFilterMediaCatalog* Catalog, FName MediaId)
	{
		if (State > Media.State)
		{
			Media.State = State;
			Media.Name = MediumName(Catalog, MediaId);
		}
	}

	/** The first medium of the catalog for a target, mid-sentence; empty if there is none. */
	FText OfferedFor(const UAquariaFilterMediaCatalog* Catalog, EAquariaChemicalTarget Target)
	{
		if (Catalog)
		{
			for (const UAquariaFilterMediaDefinition* Medium : Catalog->GetMediaFor(EAquariaFilterProcess::Chemical))
			{
				if (Medium->Spec.ChemicalTarget == Target)
				{
					return MediumName(Catalog, Medium->GetMediaId());
				}
			}
		}
		return FText::GetEmpty();
	}

	FFilterContext GetFilterContext(const FAquariaTankState& Tank, const UAquariaFilterMediaCatalog* Catalog)
	{
		FFilterContext Context;
		double Nominal = 0.0;
		double Current = 0.0;
		double AirLifted = 0.0;
		double AirLiftMax = 0.0;
		double BioCapacity = 0.0;
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			Context.bHasFilter = true;
			Context.bRunning |= Filter.bPowered && Filter.CurrentFlowLph > 0.0;
			Context.bAirDriven |= Filter.IsAirDriven();
			Context.bPumpBroken |= Filter.bPowered && !Filter.IsAirDriven() && Filter.HasPumpFailed();
			const double Driven = FAquariaFiltration::GetDrivenFlowLph(Filter);
			if (Filter.IsAirDriven() && Filter.bPowered)
			{
				Context.bAirStarved |= !(Filter.DrivingAirLph > 0.0);
				if (Filter.DrivingAirLph > 0.0)
				{
					AirLifted += Driven;
					AirLiftMax += FMath::Max(Filter.NominalFlowLph, 0.0);
				}
			}
			Nominal += Driven;
			Current += FMath::Max(Filter.CurrentFlowLph, 0.0);
			BioCapacity += FAquariaFiltration::GetBioCapacityMgNPerDay(Filter);
			// Chemical media take up nothing without flow through their filter.
			const bool bFlowing = Filter.bPowered && Filter.CurrentFlowLph > 0.0;
			for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
			{
				Context.bHasChemicalSlot |= Slot.Process == EAquariaFilterProcess::Chemical;
				if (Slot.IsActiveChemical())
				{
					const EChemicalMedium State = Slot.GetChemicalSaturation() >= AquariaFilterView::UsedUp ? EChemicalMedium::UsedUp
						: bFlowing ? EChemicalMedium::Working : EChemicalMedium::Stopped;
					NoteChemical(Slot.ChemicalTarget == EAquariaChemicalTarget::Ammonia ? Context.Ammonia : Context.Organics, State, Catalog, Slot.MediaId);
				}
			}
		}
		Context.FlowFraction = Nominal > 0.0 ? FMath::Clamp(Current / Nominal, 0.0, 1.0) : 0.0;
		Context.AirLiftFraction = AirLiftMax > 0.0 ? FMath::Clamp(AirLifted / AirLiftMax, 0.0, 1.0) : 1.0;
		Context.bHasBioCapacity = BioCapacity > 0.0;
		Context.Organics.Offered = OfferedFor(Catalog, EAquariaChemicalTarget::DissolvedOrganics);
		Context.Ammonia.Offered = OfferedFor(Catalog, EAquariaChemicalTarget::Ammonia);
		return Context;
	}

	/**
	 * When the water is hazy though no single cause would make it so, a cause counts as dimming it
	 * if it alone leaves less than this much clarity, %.
	 */
	constexpr double NoticeableClarityPercent = 98.0;

	/** Below this share of nominal flow the explanations call the flow low. */
	constexpr double LowFlowFraction = 0.5;

	/**
	 * KH this far above the source water's is extra (from buffer): high pH advice then asks for no
	 * more buffer and for water changes, which bring it back down. At or below the source water's
	 * KH, water changes would raise it, so the advice names the cause instead.
	 */
	constexpr double KhAboveSourceDkh = 0.25;

	FText Range(const FAquariaToleranceRange& R, int32 Decimals)
	{
		return FText::Format(LOCTEXT("RangeFormat", "{0}-{1}"), Compact(R.Min, Decimals), Compact(R.Max, Decimals));
	}

	/**
	 * "Target 23-26 °C (suits every fish)", the species that disagree, or the default range when
	 * there are no fish. Unit is appended to numbers ("" for pH).
	 */
	FText RangeTarget(const TArray<const UAquariaSpeciesDefinition*>& Species, const FAquariaToleranceRange& Default,
		TFunctionRef<const FAquariaToleranceRange&(const FAquariaSpeciesSimSpec&)> GetRange, const FText& Unit, int32 Decimals)
	{
		if (Species.IsEmpty())
		{
			return FText::Format(LOCTEXT("DefaultRangeTarget", "General range {0}{1} (no fish yet)"), Range(Default, Decimals), Unit);
		}
		double Min = -UE_DOUBLE_BIG_NUMBER;
		double Max = UE_DOUBLE_BIG_NUMBER;
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			const FAquariaToleranceRange& R = GetRange(Definition->Sim);
			Min = FMath::Max(Min, R.Min);
			Max = FMath::Min(Max, R.Max);
		}
		if (Min <= Max)
		{
			const FText Shared = FText::Format(LOCTEXT("SharedRange", "{0}-{1}"), Compact(Min, Decimals), Compact(Max, Decimals));
			return Species.Num() == 1
				? FText::Format(LOCTEXT("OneSpeciesTarget", "Target {0}{1} ({2})"), Shared, Unit,
					Species[0]->CommonName.IsEmpty() ? AquariaUIFormat::NameFromId(Species[0]->SpeciesId) : Species[0]->CommonName)
				: FText::Format(LOCTEXT("SharedTarget", "Target {0}{1} (suits every species here)"), Shared, Unit);
		}
		TArray<FText> Parts;
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			const FText Name = Definition->CommonName.IsEmpty() ? AquariaUIFormat::NameFromId(Definition->SpeciesId) : Definition->CommonName;
			Parts.Add(FText::Format(LOCTEXT("SpeciesRange", "{0} {1}{2}"), Name, Range(GetRange(Definition->Sim), Decimals), Unit));
		}
		return FText::Format(LOCTEXT("NoSharedRange", "No value suits every species: {0}"), FText::Join(LOCTEXT("ListSeparator", ", "), Parts));
	}

	/** The action for a reading that has to come down: caution and danger wording differ. */
	FText LowerAction(EAquariaWaterBand Band, const FText& Caution, const FText& Danger)
	{
		return Band == EAquariaWaterBand::Danger ? Danger : Band == EAquariaWaterBand::Caution ? Caution : FText::GetEmpty();
	}

	/**
	 * A group of bacteria short of what counts as cycled (M33, AquariaCycling): how far it has grown
	 * toward it. They grow to the waste they get, so a large filter on a light load is not "immature".
	 */
	FText BacteriaClause(double GroupMgNPerDay, double NeededMgNPerDay, const FText& Group)
	{
		const double Progress = NeededMgNPerDay > 0.0 ? FMath::Clamp(GroupMgNPerDay / NeededMgNPerDay, 0.0, 1.0) : 0.0;
		return FText::Format(LOCTEXT("BacteriaEstablishing", " The filter's {0} are still establishing ({1} of the way to cycled)."), Group, Percent(Progress));
	}

	/** A group grown to what counts as cycled, but its reading is up: more waste than they grew on. */
	FText CatchingUpClause(const FText& Group)
	{
		return FText::Format(LOCTEXT("BacteriaCatchingUp", " The filter's {0} have grown, but are catching up with more waste than they had."), Group);
	}
}

const FAquariaWaterParameterView* FAquariaWaterView::Find(EAquariaWaterReading Reading) const
{
	if (Reading == EAquariaWaterReading::Clarity)
	{
		return bHasTank ? &Clarity : nullptr;
	}
	return Parameters.FindByPredicate([Reading](const FAquariaWaterParameterView& P) { return P.Reading == Reading; });
}

FAquariaWaterView AquariaWaterView::Build(const FAquariaWaterViewInput& Input)
{
	using namespace AquariaWaterViewImpl;

	FAquariaWaterView View;
	// The Add buffer button (M18): a dose is paid for.
	View.BufferPrice = AquariaPriceView::Make(Input.BufferDoseCoins, Input.Economy);
	View.BufferLabel = AquariaPriceView::WithPrice(LOCTEXT("AddBuffer", "Add buffer"), View.BufferPrice);
	View.BufferTip = AquariaPriceView::TipWithPrice(LOCTEXT("BufferTip", "Doses sodium bicarbonate, raising the KH by one step. The pH steadies and rises a little. It removes no ammonia, nitrite or nitrate: only water changes do."),
		View.BufferPrice, Input.Economy);
	if (!Input.Tank || !Input.Tuning || !Input.Guidance)
	{
		View.OverallLabel = LOCTEXT("NoTankLabel", "Water quality: no aquarium");
		View.Summary = LOCTEXT("NoTankSummary", "No running aquarium in view.");
		return View;
	}

	const FAquariaTankState& Tank = *Input.Tank;
	const FAquariaWaterState& Water = Tank.Water;
	const FAquariaSimTuning& Tuning = *Input.Tuning;
	const FAquariaWaterGuidance& Guidance = *Input.Guidance;

	TArray<const UAquariaSpeciesDefinition*> Species;
	TArray<const FAquariaSpeciesSimSpec*> Specs;
	for (const UAquariaSpeciesDefinition* Definition : Input.Species)
	{
		if (Definition && !Species.Contains(Definition))
		{
			Species.Add(Definition);
			Specs.Add(&Definition->Sim);
		}
	}

	const FAquariaWaterAssessment Assessment = FAquariaWaterAssessment::Assess(Water, Tuning, Guidance, Specs);
	const FFilterContext Filter = GetFilterContext(Tank, Input.MediaCatalog);
	// The tank's cycle (M33): whether its bacteria have grown to what counts as cycled.
	const FAquariaCycleStatus Cycle = AquariaCycling::Assess(Tank, Tuning, Guidance);
	// With no living fish, high ammonia and nitrite harm nobody and feed the bacteria: an empty tank
	// cycling is left to it, while its filter can cycle (running, with media for bacteria). Without
	// that, the ammonia would never fall, and the usual actions stand.
	const bool bEmptyCycling = Tank.Fish.IsEmpty() && Filter.bHasFilter && Filter.bRunning && Filter.bHasBioCapacity && Cycle.bFiltering;
	const FText EmptyTankAction = LOCTEXT("EmptyTankAction", "No fish live here for it to harm, and the filter's bacteria live on it: no water change is needed. Add fish once ammonia and nitrite read safe.");
	const bool bPlants = !Tank.Plants.IsEmpty();
	// Automatic feeders (M15): one that feeds keeps feeding whatever the player does by hand, so
	// "feed less" names it.
	double FeederDailyMg = 0.0;
	for (const FAquariaFeederState& Feeder : Tank.Feeders)
	{
		if (Feeder.bPowered && !Feeder.HasFailed() && Feeder.FoodInHopperMg > 0.0)
		{
			FeederDailyMg += Feeder.GetDailyFoodMg();
		}
	}
	const auto WithFeeder = [FeederDailyMg](const FText& Action, bool bStop)
	{
		return Action.IsEmpty() || !(FeederDailyMg > 0.0) ? Action
			: bStop ? FText::Format(LOCTEXT("FeederStop", "{0} Switch the automatic feeder off meanwhile (Equipment panel): it keeps feeding otherwise."), Action)
			: FText::Format(LOCTEXT("FeederLess", "{0} The automatic feeder drops {1} a day: lower its portion or remove a feeding (Equipment panel)."),
				Action, AquariaEquipmentView::FoodText(FeederDailyMg));
	};
	// Air pumps (M13): one that could run but is set off is advice for low oxygen and acid water.
	bool bAirRunsSometimes = false;
	bool bAirRunsByDay = false;
	bool bAirIdle = false;
	bool bHasAirPump = false;
	// A pump whose diaphragm is worn through (M16) pushes no air: it counts as running for none of
	// the advice, which asks for a new diaphragm first when no working pump runs.
	bool bAnyAirWorn = false;
	for (const FAquariaAirPumpState& Pump : Tank.AirPumps)
	{
		bAnyAirWorn |= Pump.AirflowLph > 0.0 && Pump.HasFailed();
		if (Pump.GetEffectiveAirflowLph() > 0.0)
		{
			bHasAirPump = true;
			bAirRunsSometimes |= Pump.Mode != EAquariaAirPumpMode::Off;
			bAirRunsByDay |= Pump.Mode == EAquariaAirPumpMode::Always;
			bAirIdle |= Pump.Mode == EAquariaAirPumpMode::Off;
		}
	}
	bAirIdle &= !bAirRunsSometimes;
	const bool bAirWornOut = bAnyAirWorn && !bAirRunsSometimes;
	bHasAirPump |= bAnyAirWorn;
	// A sponge filter (M14) flows only while its air pump runs: advice then asks for air all day,
	// never night-only air, and does not take its low flow for clogging.
	const bool bSpongeNeedsAir = Filter.bAirDriven && !bAirRunsByDay;
	const bool bSpongeShortOfAir = Filter.bAirDriven && !bSpongeNeedsAir && Filter.AirLiftFraction < LowFlowFraction;
	View.bHasTank = true;

	auto MakeParameter = [&Input](EAquariaWaterReading Reading, EAquariaWaterBand Band)
	{
		FAquariaWaterParameterView Parameter;
		Parameter.Reading = Reading;
		Parameter.Band = Band;
		if (Input.History)
		{
			Parameter.Trend = Input.History->GetTrend(Reading);
			Parameter.History = Input.History->GetSeries(Reading);
		}
		return Parameter;
	};

	const FText DegreesC = LOCTEXT("UnitDegreesC", " °C");
	const FText MgPerL = LOCTEXT("UnitMgPerL", " mg/L");

	// Temperature.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Temperature, Assessment.Temperature);
		P.Label = LOCTEXT("TemperatureLabel", "Temperature");
		P.Help = LOCTEXT("TemperatureHelp", "Water temperature. Each species tolerates a range; outside it fish are stressed.");
		P.Value = FText::Format(LOCTEXT("TemperatureValue", "{0} °C"), NumberForBand(Water.TemperatureC, 1,
			[&](double Value) { return FAquariaWaterAssessment::RateTemperature(Value, Guidance, Specs); }));
		P.Target = RangeTarget(Species, Guidance.DefaultTemperatureC, [](const FAquariaSpeciesSimSpec& S) -> const FAquariaToleranceRange& { return S.TemperatureC; }, DegreesC, 1);
		// The range every fish tolerates (the guidance's general range with no fish), for the advice.
		double SafeMinC = Specs.IsEmpty() ? Guidance.DefaultTemperatureC.Min : -UE_DOUBLE_BIG_NUMBER;
		double SafeMaxC = Specs.IsEmpty() ? Guidance.DefaultTemperatureC.Max : UE_DOUBLE_BIG_NUMBER;
		for (const FAquariaSpeciesSimSpec* Spec : Specs)
		{
			SafeMinC = FMath::Max(SafeMinC, Spec->TemperatureC.Min);
			SafeMaxC = FMath::Min(SafeMaxC, Spec->TemperatureC.Max);
		}
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, SafeMinC, SafeMaxC, P.Band, P.Explanation, P.Action);
		View.Parameters.Add(MoveTemp(P));
	}

	// pH.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Ph, Assessment.Ph);
		P.Label = LOCTEXT("PhLabel", "pH");
		P.Help = LOCTEXT("PhHelp", "How acidic (below 7) or alkaline (above 7) the water is.");
		P.Value = NumberForBand(Water.Ph, 1, [&](double Value) { return FAquariaWaterAssessment::RatePh(Value, Guidance, Specs); });
		P.Target = RangeTarget(Species, Guidance.DefaultPh, [](const FAquariaSpeciesSimSpec& S) -> const FAquariaToleranceRange& { return S.Ph; }, FText::GetEmpty(), 1);
		const double FreeCarbonDioxide = AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Water);
		P.Explanation = FText::Format(LOCTEXT("PhExplanation", "The pH follows the KH, which holds it up, and the dissolved CO2 (now {0} mg/L), which pulls it down. {1} Filter bacteria slow down in acidic water."),
			Number(FreeCarbonDioxide, 1),
			bPlants ? LOCTEXT("PhPlantsUseCarbon", "Fish and bacteria give off CO2 and plants use it while the light is on, so the pH rises by day and dips at night.")
				: LOCTEXT("PhSurfaceCarbon", "Fish and bacteria give off CO2 and surface movement lets it escape."));
		// Too acid: KH used up (water change, buffer) or CO2 trapped (flow). Too alkaline: extra KH
		// from buffer (water changes), or plants taking up CO2 in the light (it eases at night).
		bool bTooAcid = false;
		for (const FAquariaSpeciesSimSpec* Spec : Specs)
		{
			bTooAcid |= Water.Ph < Spec->Ph.Min;
		}
		bTooAcid |= Specs.IsEmpty() && Water.Ph < Guidance.DefaultPh.Min;
		const bool bLowKh = Assessment.Kh == EAquariaWaterBand::Caution || Assessment.Kh == EAquariaWaterBand::Danger;
		if (bTooAcid && bLowKh)
		{
			P.Action = LowerAction(P.Band,
				LOCTEXT("PhLowCaution", "Change about 25% of the water: it brings back KH. Add buffer if the KH stays low."),
				LOCTEXT("PhLowDanger", "Change 25-50% of the water now and add buffer: the KH is used up."));
		}
		else if (bTooAcid)
		{
			if (!Filter.bHasFilter)
			{
				P.Action = LOCTEXT("PhLowNoFilter", "Add buffer to hold the pH up: with no filter moving the surface, CO2 builds up and the water turns acid.");
			}
			else if (!Filter.bRunning && Filter.bAirStarved && bAirWornOut)
			{
				P.Action = LOCTEXT("PhLowAirWorn", "Fit the air pump a new diaphragm (Equipment panel): worn through, it pushes no air, so the sponge filter does not flow; without surface movement CO2 builds up and the water turns acid.");
			}
			else if (!Filter.bRunning && Filter.bAirStarved)
			{
				P.Action = bHasAirPump
					? LOCTEXT("PhLowNoAir", "Set the air pump to run all the time (Equipment panel): it drives the sponge filter, and without surface movement CO2 builds up and the water turns acid.")
					: LOCTEXT("PhLowNoAirPump", "Install an air pump (Equipment panel), or swap the sponge filter for a filter with its own pump: with no air pump it does not flow, and without surface movement CO2 builds up and the water turns acid.");
			}
			else if (!Filter.bRunning)
			{
				P.Action = Filter.bPumpBroken
					? LOCTEXT("PhLowPumpBroken", "Service the filter's pump (Filtration panel): its impeller wore out, and without surface movement CO2 builds up and the water turns acid.")
					: LOCTEXT("PhLowNoFlow", "Get the filter running: without surface movement CO2 builds up and the water turns acid.");
			}
			else if (Filter.FlowFraction < LowFlowFraction)
			{
				P.Action = FText::Format(LOCTEXT("PhLowLowFlow", "Restore filter flow (rinse clogged mechanical media): at {0} of its flow the surface moves less, so CO2 builds up and the water turns acid."),
					Percent(Filter.FlowFraction));
			}
			else if (bAirWornOut)
			{
				P.Action = LOCTEXT("PhLowSoftWaterAirWorn", "Add buffer: more KH lifts the pH. A new diaphragm for the air pump (Equipment panel) also lets its bubbles drive out CO2 again: worn through, it pushes no air.");
			}
			else if (bAirIdle)
			{
				P.Action = Filter.bAirDriven
					? LOCTEXT("PhLowSoftWaterAirFilter", "Add buffer: more KH lifts the pH. Running the air pump all the time (Equipment panel) also drives out CO2 and keeps the sponge filter flowing.")
					: LOCTEXT("PhLowSoftWaterAir", "Add buffer: more KH lifts the pH. Running the air pump at night (Equipment panel) also drives out CO2 and lifts it a little.");
			}
			else
			{
				P.Action = LOCTEXT("PhLowSoftWater", "Add buffer: more KH lifts the pH. Or keep species that suit softer water.");
			}
		}
		else if (Water.GetKhDkh() > Tuning.SourceWaterKhDkh + KhAboveSourceDkh)
		{
			P.Action = LowerAction(P.Band,
				FText::Format(LOCTEXT("PhHighCaution", "Stop adding buffer: water changes bring the KH back toward the source water's {0} dKH. Or keep species that suit this pH."), Compact(Tuning.SourceWaterKhDkh, 1)),
				LOCTEXT("PhHighDanger", "This pH is harmful to some fish here: stop adding buffer and change about 25% of the water."));
		}
		else if (bPlants)
		{
			P.Action = LowerAction(P.Band,
				LOCTEXT("PhHighPlantsCaution", "Plants take up CO2 while the light is on, so the pH rises by day and falls back at night. Keep species that suit this pH."),
				LOCTEXT("PhHighPlantsDanger", "This pH is harmful to some fish here: plants lift it while the light is on. Keep species that suit it."));
		}
		else
		{
			P.Action = LowerAction(P.Band,
				LOCTEXT("PhHighSourceCaution", "Keep species that suit this pH: the water's KH, close to the source water's, holds it about here."),
				LOCTEXT("PhHighSourceDanger", "This pH is harmful to some fish here: keep species that suit it."));
		}
		View.Parameters.Add(MoveTemp(P));
	}

	// KH (carbonate hardness): the buffer that holds the pH up.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Kh, Assessment.Kh);
		P.Label = LOCTEXT("KhLabel", "KH");
		P.Help = LOCTEXT("KhHelp", "Carbonate hardness: the water's buffer, which holds the pH steady, as a test kit reads it in dKH.");
		P.Value = FText::Format(LOCTEXT("KhValue", "{0} dKH"), NumberForBand(FAquariaWaterGuidance::GetTestKitKhDkh(Water), 2,
			[&](double Value) { return FAquariaWaterGuidance::RateBelow(Value, Guidance.KhCautionDkh, Guidance.KhDangerDkh); }));
		P.Target = FText::Format(LOCTEXT("KhTarget", "Keep above {0} dKH; danger below {1} dKH"), Compact(Guidance.KhCautionDkh, 2), Compact(Guidance.KhDangerDkh, 2));
		P.Explanation = FText::Format(LOCTEXT("KhExplanation", "The filter's bacteria make acid as they turn ammonia into nitrite, and the KH neutralises it, so a little is used up every day. Water changes bring it back toward the source water's {0} dKH; buffer raises it at once. With little KH left, the pH falls."),
			Compact(Tuning.SourceWaterKhDkh, 1));
		// An empty tank cycling needs its ammonia: buffer, which takes none of it away, comes first.
		P.Action = bEmptyCycling && Cycle.Stage != EAquariaCycleStage::Cycled
			? LowerAction(P.Band,
				LOCTEXT("KhCautionCycling", "Add buffer: while the tank cycles, a water change would also take away the ammonia its bacteria grow on."),
				LOCTEXT("KhDangerCycling", "Add buffer now: once the KH is gone the pH crashes and the bacteria stop. While the tank cycles, buffer is better than a water change, which takes their ammonia away."))
			: LowerAction(P.Band,
				LOCTEXT("KhCaution", "Change about 25% of the water, or add buffer."),
				LOCTEXT("KhDanger", "Change 25-50% of the water and add buffer now: once the KH is gone the pH crashes."));
		View.Parameters.Add(MoveTemp(P));
	}

	// Ammonia.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Ammonia, Assessment.Ammonia);
		P.Label = LOCTEXT("AmmoniaLabel", "Ammonia (NH3)");
		P.Help = LOCTEXT("AmmoniaHelp", "Total ammonia, as an aquarium test kit reads it. Toxic to fish, and more so the higher the pH and temperature (the fish panel shows how much it harms them).");
		P.Value = FText::Format(LOCTEXT("AmmoniaValue", "{0} mg/L"), NumberForBand(FAquariaWaterGuidance::GetAmmoniaMgPerL(Water), 2,
			[&](double Value) { return FAquariaWaterGuidance::RateAbove(Value, Guidance.AmmoniaCautionMgPerL, Guidance.AmmoniaDangerMgPerL); }));
		P.Target = FText::Format(LOCTEXT("AmmoniaTarget", "Ideally 0; caution from {0}{2}, danger from {1}{2}"),
			Compact(Guidance.AmmoniaCautionMgPerL, 2), Compact(Guidance.AmmoniaDangerMgPerL, 2), MgPerL);
		FText Cause = bPlants
			? LOCTEXT("AmmoniaCausePlants", "Fish waste, decaying food and fallen plant leaves release ammonia; growing plants take some up, and bacteria in the filter turn the rest into nitrite.")
			: LOCTEXT("AmmoniaCause", "Fish waste and decaying food release ammonia; bacteria in the filter turn it into nitrite.");
		if (!Filter.bHasFilter)
		{
			Cause = FText::Format(LOCTEXT("AmmoniaNoFilter", "{0} No filter is installed, so nothing converts it."), Cause);
		}
		else if (!Filter.bRunning)
		{
			Cause = Filter.bPumpBroken
				? FText::Format(LOCTEXT("AmmoniaPumpBroken", "{0} The filter's pump has worn out, so its bacteria get no water to treat: service the pump (Filtration panel)."), Cause)
				: FText::Format(LOCTEXT("AmmoniaFilterOff", "{0} The filter is not running, so its bacteria get no water to treat."), Cause);
		}
		else if (!Filter.bHasBioCapacity)
		{
			Cause = FText::Format(LOCTEXT("AmmoniaNoBioMedia", "{0} The filter has no media for bacteria to live on, so nothing converts it."), Cause);
		}
		else if (!Cycle.HasAmmoniaBacteria())
		{
			Cause = FText::Format(LOCTEXT("AmmoniaImmature", "{0}{1}"), Cause,
				BacteriaClause(Cycle.AmmoniaBacteriaMgNPerDay, Cycle.NeededMgNPerDay, LOCTEXT("AobGroup", "ammonia-converting bacteria")));
			// Only when the slot has no ammonia medium at all: a used-up one is named below.
			if (Filter.bHasChemicalSlot && Filter.Ammonia.State == EChemicalMedium::None && !Filter.Ammonia.Offered.IsEmpty())
			{
				Cause = FText::Format(LOCTEXT("AmmoniaZeoliteHint", "{0} Meanwhile, {1} in the filter's chemical slot can hold ammonia down, though it also slows the bacteria."), Cause, Filter.Ammonia.Offered);
			}
		}
		// A stopped filter is explained above: its media take up nothing either.
		if (Filter.Ammonia.State == EChemicalMedium::Working)
		{
			Cause = FText::Format(LOCTEXT("AmmoniaZeolite", "{0} The {1} in the filter takes some up until it is used up."), Cause, Filter.Ammonia.Name);
		}
		else if (Filter.Ammonia.State == EChemicalMedium::UsedUp)
		{
			Cause = FText::Format(LOCTEXT("AmmoniaZeoliteUsedUp", "{0} The {1} in the filter is used up and takes up no more."), Cause, Filter.Ammonia.Name);
		}
		else if (Filter.bHasFilter && Filter.bRunning && Cycle.HasAmmoniaBacteria() && P.Band != EAquariaWaterBand::Safe)
		{
			Cause = FText::Format(LOCTEXT("AmmoniaCatchingUp", "{0}{1}"), Cause, CatchingUpClause(LOCTEXT("AobGroup", "ammonia-converting bacteria")));
		}
		P.Explanation = Cause;
		P.Action = bEmptyCycling ? LowerAction(P.Band, EmptyTankAction, EmptyTankAction) : LowerAction(P.Band,
			WithFeeder(LOCTEXT("AmmoniaCaution", "Feed less and change about 25% of the water."), false),
			WithFeeder(LOCTEXT("AmmoniaDanger", "Change half of the water now and skip feeding until ammonia falls."), true));
		View.Parameters.Add(MoveTemp(P));
	}

	// Nitrite.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Nitrite, Assessment.Nitrite);
		P.Label = LOCTEXT("NitriteLabel", "Nitrite (NO2)");
		P.Help = LOCTEXT("NitriteHelp", "Nitrite, as a test kit reads it. Toxic to fish; made from ammonia by filter bacteria.");
		P.Value = FText::Format(LOCTEXT("NitriteValue", "{0} mg/L"), NumberForBand(FAquariaWaterGuidance::GetNitriteMgPerL(Water), 2,
			[&](double Value) { return FAquariaWaterGuidance::RateAbove(Value, Guidance.NitriteCautionMgPerL, Guidance.NitriteDangerMgPerL); }));
		P.Target = FText::Format(LOCTEXT("NitriteTarget", "Ideally 0; caution from {0}{2}, danger from {1}{2}"),
			Compact(Guidance.NitriteCautionMgPerL, 2), Compact(Guidance.NitriteDangerMgPerL, 2), MgPerL);
		FText Cause = LOCTEXT("NitriteCause", "A second group of filter bacteria turns nitrite into nitrate. They establish more slowly than the ammonia converters.");
		if (Filter.bHasFilter && Filter.bRunning && Filter.bHasBioCapacity && !Cycle.HasNitriteBacteria())
		{
			Cause = FText::Format(LOCTEXT("NitriteImmature", "{0}{1}"), Cause,
				BacteriaClause(Cycle.NitriteBacteriaMgNPerDay, Cycle.NeededMgNPerDay, LOCTEXT("NobGroup", "nitrite-converting bacteria")));
		}
		else if (Filter.bHasFilter && Filter.bRunning && Cycle.HasNitriteBacteria() && P.Band != EAquariaWaterBand::Safe)
		{
			Cause = FText::Format(LOCTEXT("NitriteCatchingUp", "{0}{1}"), Cause, CatchingUpClause(LOCTEXT("NobGroup", "nitrite-converting bacteria")));
		}
		P.Explanation = Cause;
		P.Action = bEmptyCycling ? LowerAction(P.Band, EmptyTankAction, EmptyTankAction) : LowerAction(P.Band,
			LOCTEXT("NitriteCaution", "Change about 25% of the water and leave the biological media alone while bacteria establish."),
			LOCTEXT("NitriteDanger", "Change half of the water now; do not clean or replace the biological media."));
		View.Parameters.Add(MoveTemp(P));
	}

	// Nitrate.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Nitrate, Assessment.Nitrate);
		P.Label = LOCTEXT("NitrateLabel", "Nitrate (NO3)");
		P.Help = LOCTEXT("NitrateHelp", "Nitrate, as a test kit reads it. Far less toxic than ammonia or nitrite, but it builds up.");
		P.Value = FText::Format(LOCTEXT("NitrateValue", "{0} mg/L"), NumberForBand(FAquariaWaterGuidance::GetNitrateMgPerL(Water), 1,
			[&](double Value) { return FAquariaWaterGuidance::RateAbove(Value, Guidance.NitrateCautionMgPerL, Guidance.NitrateDangerMgPerL); }));
		P.Target = FText::Format(LOCTEXT("NitrateTarget", "Keep below {0}{2}; danger from {1}{2}"),
			Compact(Guidance.NitrateCautionMgPerL, 1), Compact(Guidance.NitrateDangerMgPerL, 1), MgPerL);
		P.Explanation = bPlants
			? LOCTEXT("NitrateExplanationPlants", "Nitrate is the end product of biological filtration. The filter does not remove it. Growing plants take some up while the light is on, and trimming takes out what they hold; water changes remove the rest.")
			: LOCTEXT("NitrateExplanation", "Nitrate is the end product of biological filtration. The filter does not remove it; water changes do.");
		P.Action = LowerAction(P.Band,
			LOCTEXT("NitrateCaution", "Change about 25% of the water."),
			LOCTEXT("NitrateDanger", "Change half of the water now, then make smaller changes regularly."));
		View.Parameters.Add(MoveTemp(P));
	}

	// Oxygen.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Oxygen, Assessment.Oxygen);
		const double OxygenMgPerL = Water.GetDissolvedOxygenMgPerL();
		const double Saturation = AquariaUnits::OxygenSaturationMgPerL(Water.TemperatureC);
		P.Label = LOCTEXT("OxygenLabel", "Oxygen");
		P.Help = LOCTEXT("OxygenHelp", "Dissolved oxygen. Fish and filter bacteria both need it.");
		const FText OxygenShown = NumberForBand(OxygenMgPerL, 1,
			[&](double Value) { return FAquariaWaterGuidance::RateBelow(Value, Guidance.OxygenCautionMgPerL, Guidance.OxygenDangerMgPerL); });
		P.Value = Saturation > 0.0
			? FText::Format(LOCTEXT("OxygenValueSaturation", "{0} mg/L ({1} of saturation)"), OxygenShown, Percent(OxygenMgPerL / Saturation))
			: FText::Format(LOCTEXT("OxygenValue", "{0} mg/L"), OxygenShown);
		P.Target = FText::Format(LOCTEXT("OxygenTarget", "Keep above {0}{2}; danger below {1}{2}"),
			Compact(Guidance.OxygenCautionMgPerL, 1), Compact(Guidance.OxygenDangerMgPerL, 1), MgPerL);
		FText Cause = LOCTEXT("OxygenCause", "Fish, bacteria and decaying waste use oxygen; surface movement from the filter outflow brings it back.");
		if (bPlants)
		{
			Cause = FText::Format(LOCTEXT("OxygenPlants", "{0} Plants add oxygen while the light is on and use a little at night, so it is lowest just before the light comes on."), Cause);
		}
		if (bAirRunsSometimes)
		{
			Cause = bAirRunsByDay
				? FText::Format(LOCTEXT("OxygenAir", "{0} The air pump's bubbles stir the surface too."), Cause)
				: FText::Format(LOCTEXT("OxygenAirNight", "{0} The air pump's bubbles stir the surface too while the lights are off."), Cause);
		}
		else if (bAirWornOut && !Filter.bAirStarved)
		{
			Cause = FText::Format(LOCTEXT("OxygenAirWornOut", "{0} The air pump's diaphragm is worn through, so it pushes no air and its bubbles no longer stir the surface."), Cause);
		}
		if (!Filter.bRunning && Filter.bAirStarved)
		{
			Cause = bAirWornOut
				? FText::Format(LOCTEXT("OxygenAirWorn", "{0} The air pump's diaphragm is worn through, so the sponge filter gets no air, does not flow and the surface barely moves."), Cause)
				: FText::Format(LOCTEXT("OxygenNoAir", "{0} The sponge filter gets no air now, so it does not flow and the surface barely moves."), Cause);
		}
		else if (!Filter.bRunning)
		{
			Cause = Filter.bPumpBroken
				? FText::Format(LOCTEXT("OxygenPumpBroken", "{0} The filter's pump has worn out, so there is no flow and the surface barely moves."), Cause)
				: FText::Format(LOCTEXT("OxygenNoFlow", "{0} With no filter flow the surface barely moves."), Cause);
		}
		else if (Filter.FlowFraction < LowFlowFraction)
		{
			Cause = FText::Format(LOCTEXT("OxygenLowFlow", "{0} Filter flow is down to {1}, so the surface moves less."), Cause, Percent(Filter.FlowFraction));
		}
		else if (bSpongeShortOfAir)
		{
			Cause = FText::Format(LOCTEXT("OxygenLowAir", "{0} The sponge filter gets little air, so it lifts only {1} of its flow."), Cause, Percent(Filter.AirLiftFraction));
		}
		P.Explanation = Cause;
		P.Action = bSpongeNeedsAir && bAirWornOut
			? LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCautionAirWorn", "Fit the air pump a new diaphragm (Equipment panel): it drives the sponge filter, whose flow stirs the surface. Feed less."), false),
				LOCTEXT("OxygenDangerAirWorn", "Change some water now (fresh water carries oxygen) and fit the air pump a new diaphragm (Equipment panel)."))
			: Filter.bPumpBroken && !Filter.bRunning
			? LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCautionPumpBroken", "Service the filter's pump (Filtration panel): its flow stirs the surface. Feed less."), false),
				LOCTEXT("OxygenDangerPumpBroken", "Change some water now (fresh water carries oxygen) and service the filter's pump (Filtration panel)."))
			: bSpongeNeedsAir && !bHasAirPump
			? LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCautionNoAirPump", "Install an air pump (Equipment panel), or swap the sponge filter for a filter with its own pump: without an air pump it does not flow or stir the surface. Feed less."), false),
				LOCTEXT("OxygenDangerNoAirPump", "Change some water now (fresh water carries oxygen), and install an air pump (Equipment panel) or swap the sponge filter for a filter with its own pump."))
			: bSpongeNeedsAir
			? LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCautionAirFilter", "Set the air pump to run all the time (Equipment panel): it drives the sponge filter, whose flow stirs the surface. Feed less."), false),
				LOCTEXT("OxygenDangerAirFilter", "Change some water now (fresh water carries oxygen) and set the air pump to run all the time (Equipment panel)."))
			: bSpongeShortOfAir && !(Filter.FlowFraction < LowFlowFraction)
			? LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCautionMoreAir", "Give the sponge filter more air (a stronger air pump, Equipment panel): it lifts more water and stirs the surface more. Feed less."), false),
				LOCTEXT("OxygenDangerMoreAir", "Change some water now (fresh water carries oxygen) and give the sponge filter more air (a stronger air pump, Equipment panel)."))
			: bAirWornOut
			? LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCautionAirWornOut", "Fit the air pump a new diaphragm (Equipment panel), restore filter flow (rinse clogged mechanical media) and feed less."), false),
				LOCTEXT("OxygenDangerAirWornOut", "Change some water now (fresh water carries oxygen) and fit the air pump a new diaphragm (Equipment panel)."))
			: bAirIdle
			? LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCautionAir", "Set the air pump to run at night (Equipment panel), restore filter flow (rinse clogged mechanical media) and feed less."), false),
				LOCTEXT("OxygenDangerAir", "Change some water now (fresh water carries oxygen) and set the air pump to run (Equipment panel)."))
			: LowerAction(P.Band,
				WithFeeder(LOCTEXT("OxygenCaution", "Restore filter flow (rinse clogged mechanical media) and feed less."), false),
				LOCTEXT("OxygenDanger", "Change some water now (fresh water carries oxygen) and restore filter flow."));
		View.Parameters.Add(MoveTemp(P));
	}

	// Clarity: appearance, kept apart from the chemistry.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Clarity, Assessment.Clarity);
		P.Label = LOCTEXT("ClarityLabel", "Clarity");
		P.Help = LOCTEXT("ClarityHelp", "How clear the water looks: reduced by suspended particles, floating algae and a yellow-brown tint.");
		P.Value = FText::Format(LOCTEXT("ClarityValue", "{0}% clear"), NumberForBand(FAquariaTankSimulator::GetClarityPercent(Water, Tuning), 0,
			[&](double Value) { return FAquariaWaterAssessment::RateClarity(Value, Guidance); }));
		P.Target = FText::Format(LOCTEXT("ClarityTarget", "Looks clear from {0}%"), Compact(Guidance.ClarityHazyPercent, 1));
		// The cause: a cause on its own below the hazy threshold is named alone (the algae panel
		// judges green water by the same threshold). When none alone is, every cause that dims the
		// water noticeably is named; in hazy water at least one does (three causes at 98% each still
		// leave 94%).
		const double Hazy = Guidance.ClarityHazyPercent;
		const double ParticlePercent = FAquariaTankSimulator::GetParticleClarityPercent(Water, Tuning);
		const double AlgaePercent = FAquariaTankSimulator::GetAlgaeClarityPercent(Water, Tuning);
		const double TintPercent = 100.0 * FAquariaTankSimulator::GetTintTransmission(Water, Tuning);
		bool bCloudy = ParticlePercent < Hazy;
		bool bGreen = AlgaePercent < Hazy;
		bool bTinted = TintPercent < Hazy;
		if (!bCloudy && !bGreen && !bTinted)
		{
			bCloudy = ParticlePercent < NoticeableClarityPercent;
			bGreen = AlgaePercent < NoticeableClarityPercent;
			bTinted = TintPercent < NoticeableClarityPercent;
			if (!bCloudy && !bGreen && !bTinted)
			{
				// Clear water (its explanation is then only how clarity works).
				bCloudy = bGreen = true;
			}
		}
		const FText How = LOCTEXT("ClarityExplanation", "Suspended particles such as uneaten food and waste cloud the water; mechanical media catch them. Floating algae tint it green and pass through filter sponges. Dissolved organics, such as tannins from new driftwood, tint it yellow-brown; chemical media made for them take them up.");
		const FText MorePlants = Tank.Plants.IsEmpty() ? LOCTEXT("ClarityAddPlants", "add plants") : LOCTEXT("ClarityAddMorePlants", "add more plants");
		const FChemicalMedia& Organics = Filter.Organics;
		const FText TintAction = Organics.State == EChemicalMedium::Working
			? FText::Format(LOCTEXT("ClarityTintCarbonWorking", "The filter's {0} is taking the tint up; water changes speed it. It does not harm the fish."), Organics.Name)
			: Organics.State == EChemicalMedium::Stopped
			? FText::Format(LOCTEXT("ClarityTintCarbonStopped", "The filter is stopped, so its {0} takes nothing up: get it running (filter panel). Water changes also lighten the tint. It does not harm the fish."), Organics.Name)
			: Organics.State == EChemicalMedium::UsedUp
			? FText::Format(LOCTEXT("ClarityTintCarbonUsedUp", "Replace the used-up {0} in the filter (filter panel); water changes also lighten the tint. It does not harm the fish."), Organics.Name)
			: !Filter.bHasChemicalSlot || Organics.Offered.IsEmpty()
			? LOCTEXT("ClarityTintNoSlot", "Water changes lighten it over the weeks; new driftwood releases less and less. It does not harm the fish.")
			: Filter.Ammonia.State == EChemicalMedium::Working
			? FText::Format(LOCTEXT("ClarityTintSlotBusy", "The filter's chemical slot holds {0}, which does not take up the tint: once the ammonia is under control, swap it for {1} (filter panel), or let water changes lighten the tint over the weeks. It does not harm the fish."), Filter.Ammonia.Name, Organics.Offered)
			: FText::Format(LOCTEXT("ClarityTintNoCarbon", "Put {0} in the filter's chemical slot (filter panel), or let water changes lighten it over the weeks. It does not harm the fish."), Organics.Offered);
		FText Explanation = How;
		FText Action;
		if (bTinted && !bCloudy && !bGreen)
		{
			Explanation = FText::Format(LOCTEXT("ClarityTinted", "The water is tinted yellow-brown by dissolved organics. {0}"), How);
			Action = TintAction;
		}
		else
		{
			Explanation = bGreen && !bCloudy ? FText::Format(LOCTEXT("ClarityGreen", "The water is green with floating algae. {0}"), How)
				: bCloudy && !bGreen ? FText::Format(LOCTEXT("ClarityCloudy", "The water is cloudy with suspended particles. {0}"), How)
				: FText::Format(LOCTEXT("ClarityBoth", "Both suspended particles and floating algae cloud the water. {0}"), How);
			Action = bGreen && !bCloudy ? FText::Format(LOCTEXT("ClarityGreenAction", "Change some water and {0}: floating algae live on the water's nitrogen, and the filter cannot catch them."), MorePlants)
				: bCloudy && !bGreen ? WithFeeder(LOCTEXT("ClarityAction", "Feed less; if the mechanical media is clogging, rinse it in tank water."), false)
				: WithFeeder(FText::Format(LOCTEXT("ClarityBothAction", "Feed less and rinse clogging mechanical media for the particles; change some water and {0} for the algae."), MorePlants), false);
			if (bTinted)
			{
				Explanation = FText::Format(LOCTEXT("ClarityAlsoTinted", "{0} Dissolved organics also tint it yellow-brown."), Explanation);
				Action = FText::Format(LOCTEXT("ClarityAlsoTintAction", "{0} For the tint: {1}"), Action, TintAction);
			}
		}
		P.Explanation = P.Band != EAquariaWaterBand::Caution ? How : Explanation;
		P.Action = P.Band != EAquariaWaterBand::Caution ? FText::GetEmpty() : Action;
		View.Clarity = MoveTemp(P);
		View.ClarityNote = LOCTEXT("ClarityNote", "Clarity is not water quality: clear water can still hold ammonia or nitrite.");
	}

	// Overall verdict: the worst chemical reading; the action comes from the most urgent of them.
	View.Overall = Assessment.Chemistry;
	View.OverallLabel = FText::Format(LOCTEXT("OverallLabel", "Water quality: {0}"), BandLabel(View.Overall));
	const EAquariaWaterReading Priority[] = { EAquariaWaterReading::Ammonia, EAquariaWaterReading::Nitrite, EAquariaWaterReading::Oxygen,
		EAquariaWaterReading::Temperature, EAquariaWaterReading::Ph, EAquariaWaterReading::Kh, EAquariaWaterReading::Nitrate };
	TArray<FText> Worst;
	for (EAquariaWaterReading Reading : Priority)
	{
		const FAquariaWaterParameterView* P = View.Find(Reading);
		if (P && P->Band == View.Overall && (View.Overall == EAquariaWaterBand::Caution || View.Overall == EAquariaWaterBand::Danger))
		{
			if (View.NextAction.IsEmpty())
			{
				View.NextAction = P->Action;
			}
			Worst.Add(P->Label);
		}
	}
	const FText Names = FText::Join(LOCTEXT("NameSeparator", ", "), Worst);
	switch (View.Overall)
	{
	case EAquariaWaterBand::Danger:
		View.Summary = FText::Format(LOCTEXT("SummaryDanger", "Harmful to the fish: {0}."), Names);
		break;
	case EAquariaWaterBand::Caution:
		View.Summary = FText::Format(LOCTEXT("SummaryCaution", "Needs attention: {0}."), Names);
		break;
	case EAquariaWaterBand::Safe:
		View.Summary = LOCTEXT("SummarySafe", "The water suits the fish.");
		break;
	default:
		View.Summary = LOCTEXT("SummaryUnknown", "Some readings could not be judged.");
		break;
	}
	if (View.NextAction.IsEmpty() && View.Clarity.Band == EAquariaWaterBand::Caution)
	{
		View.NextAction = View.Clarity.Action;
	}
	return View;
}

#undef LOCTEXT_NAMESPACE
