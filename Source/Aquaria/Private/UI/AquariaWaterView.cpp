#include "UI/AquariaWaterView.h"

#include "AquariaCarbonate.h"
#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Data/AquariaSpeciesDefinition.h"

#define LOCTEXT_NAMESPACE "AquariaWaterView"

namespace AquariaWaterViewImpl
{
	using namespace AquariaUIFormat;

	/** The filters' combined condition, for explanations. */
	struct FFilterContext
	{
		bool bHasFilter = false;
		bool bRunning = false;
		double FlowFraction = 0.0;
		double Aob = 0.0;
		double Nob = 0.0;
		bool bHasBioCapacity = false;
	};

	FFilterContext GetFilterContext(const FAquariaTankState& Tank)
	{
		FFilterContext Context;
		double Nominal = 0.0;
		double Current = 0.0;
		double BioCapacity = 0.0;
		double AobWeighted = 0.0;
		double NobWeighted = 0.0;
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			Context.bHasFilter = true;
			Context.bRunning |= Filter.bPowered && Filter.CurrentFlowLph > 0.0;
			Nominal += FMath::Max(Filter.NominalFlowLph, 0.0);
			Current += FMath::Max(Filter.CurrentFlowLph, 0.0);
			double Aob = 0.0;
			double Nob = 0.0;
			FAquariaFiltration::GetBacterialMaturity(Filter, Aob, Nob);
			const double Capacity = FAquariaFiltration::GetBioCapacityMgNPerDay(Filter);
			BioCapacity += Capacity;
			AobWeighted += Capacity * Aob;
			NobWeighted += Capacity * Nob;
		}
		Context.FlowFraction = Nominal > 0.0 ? FMath::Clamp(Current / Nominal, 0.0, 1.0) : 0.0;
		Context.bHasBioCapacity = BioCapacity > 0.0;
		Context.Aob = Context.bHasBioCapacity ? AobWeighted / BioCapacity : 0.0;
		Context.Nob = Context.bHasBioCapacity ? NobWeighted / BioCapacity : 0.0;
		return Context;
	}

	/** Below this maturity the explanations say the bacteria are still establishing. */
	constexpr double EstablishedMaturity = 0.5;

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

	FText BacteriaClause(double Maturity, const FText& Group)
	{
		return FText::Format(LOCTEXT("BacteriaEstablishing", " The filter's {0} are still establishing ({1} mature)."), Group, Percent(Maturity));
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
	const FFilterContext Filter = GetFilterContext(Tank);
	const bool bPlants = !Tank.Plants.IsEmpty();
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
		P.Explanation = LOCTEXT("TemperatureExplanation", "Each species tolerates a temperature range. The temperature is fixed in this version; heaters arrive with more equipment.");
		P.Action = LowerAction(P.Band,
			LOCTEXT("TemperatureCaution", "Keep species that suit this temperature."),
			LOCTEXT("TemperatureDanger", "This temperature is harmful to some fish here: keep species that suit it."));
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
			else if (!Filter.bRunning)
			{
				P.Action = LOCTEXT("PhLowNoFlow", "Get the filter running: without surface movement CO2 builds up and the water turns acid.");
			}
			else if (Filter.FlowFraction < LowFlowFraction)
			{
				P.Action = FText::Format(LOCTEXT("PhLowLowFlow", "Restore filter flow (rinse clogged mechanical media): at {0} of its flow the surface moves less, so CO2 builds up and the water turns acid."),
					Percent(Filter.FlowFraction));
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
		P.Action = LowerAction(P.Band,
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
			Cause = FText::Format(LOCTEXT("AmmoniaFilterOff", "{0} The filter is not running, so its bacteria get no water to treat."), Cause);
		}
		else if (!Filter.bHasBioCapacity)
		{
			Cause = FText::Format(LOCTEXT("AmmoniaNoBioMedia", "{0} The filter has no media for bacteria to live on, so nothing converts it."), Cause);
		}
		else if (Filter.Aob < EstablishedMaturity)
		{
			Cause = FText::Format(LOCTEXT("AmmoniaImmature", "{0}{1}"), Cause, BacteriaClause(Filter.Aob, LOCTEXT("AobGroup", "ammonia-converting bacteria")));
		}
		P.Explanation = Cause;
		P.Action = LowerAction(P.Band,
			LOCTEXT("AmmoniaCaution", "Feed less and change about 25% of the water."),
			LOCTEXT("AmmoniaDanger", "Change half of the water now and skip feeding until ammonia falls."));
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
		if (Filter.bHasFilter && Filter.bRunning && Filter.bHasBioCapacity && Filter.Nob < EstablishedMaturity)
		{
			Cause = FText::Format(LOCTEXT("NitriteImmature", "{0}{1}"), Cause, BacteriaClause(Filter.Nob, LOCTEXT("NobGroup", "nitrite-converting bacteria")));
		}
		P.Explanation = Cause;
		P.Action = LowerAction(P.Band,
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
		if (!Filter.bRunning)
		{
			Cause = FText::Format(LOCTEXT("OxygenNoFlow", "{0} With no filter flow the surface barely moves."), Cause);
		}
		else if (Filter.FlowFraction < LowFlowFraction)
		{
			Cause = FText::Format(LOCTEXT("OxygenLowFlow", "{0} Filter flow is down to {1}, so the surface moves less."), Cause, Percent(Filter.FlowFraction));
		}
		P.Explanation = Cause;
		P.Action = LowerAction(P.Band,
			LOCTEXT("OxygenCaution", "Restore filter flow (rinse clogged mechanical media) and feed less."),
			LOCTEXT("OxygenDanger", "Change some water now (fresh water carries oxygen) and restore filter flow."));
		View.Parameters.Add(MoveTemp(P));
	}

	// Clarity: appearance, kept apart from the chemistry.
	{
		FAquariaWaterParameterView P = MakeParameter(EAquariaWaterReading::Clarity, Assessment.Clarity);
		P.Label = LOCTEXT("ClarityLabel", "Clarity");
		P.Help = LOCTEXT("ClarityHelp", "How clear the water looks: reduced by suspended particles and floating algae.");
		P.Value = FText::Format(LOCTEXT("ClarityValue", "{0}% clear"), NumberForBand(FAquariaTankSimulator::GetClarityPercent(Water, Tuning), 0,
			[&](double Value) { return FAquariaWaterAssessment::RateClarity(Value, Guidance); }));
		P.Target = FText::Format(LOCTEXT("ClarityTarget", "Looks clear from {0}%"), Compact(Guidance.ClarityHazyPercent, 1));
		// The cause, by the same rule as the algae panel: a cause on its own below the hazy threshold
		// is named alone; when both or neither alone would be, both are named.
		const bool bGreen = FAquariaTankSimulator::GetAlgaeClarityPercent(Water, Tuning) < Guidance.ClarityHazyPercent;
		const bool bCloudy = FAquariaTankSimulator::GetParticleClarityPercent(Water, Tuning) < Guidance.ClarityHazyPercent;
		const FText How = LOCTEXT("ClarityExplanation", "Suspended particles such as uneaten food and waste cloud the water; mechanical media catch them. Floating algae tint it green and pass through filter sponges.");
		const FText MorePlants = Tank.Plants.IsEmpty() ? LOCTEXT("ClarityAddPlants", "add plants") : LOCTEXT("ClarityAddMorePlants", "add more plants");
		P.Explanation = P.Band != EAquariaWaterBand::Caution ? How
			: bGreen && !bCloudy ? FText::Format(LOCTEXT("ClarityGreen", "The water is green with floating algae. {0}"), How)
			: bCloudy && !bGreen ? FText::Format(LOCTEXT("ClarityCloudy", "The water is cloudy with suspended particles. {0}"), How)
			: FText::Format(LOCTEXT("ClarityBoth", "Both suspended particles and floating algae cloud the water. {0}"), How);
		P.Action = P.Band != EAquariaWaterBand::Caution ? FText::GetEmpty()
			: bGreen && !bCloudy ? FText::Format(LOCTEXT("ClarityGreenAction", "Change some water and {0}: floating algae live on the water's nitrogen, and the filter cannot catch them."), MorePlants)
			: bCloudy && !bGreen ? LOCTEXT("ClarityAction", "Feed less; if the mechanical media is clogging, rinse it in tank water.")
			: FText::Format(LOCTEXT("ClarityBothAction", "Feed less and rinse clogging mechanical media for the particles; change some water and {0} for the algae."), MorePlants);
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
