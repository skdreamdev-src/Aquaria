#include "UI/AquariaAlgaeView.h"

#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "UI/AquariaEquipmentView.h"

#define LOCTEXT_NAMESPACE "AquariaAlgaeView"

namespace AquariaAlgaeViewImpl
{
	using namespace AquariaUIFormat;
	using namespace AquariaAlgaeView;
	using G = FAquariaWaterGuidance;

	FAquariaAlgaeReadingView BuildGlass(double Coverage)
	{
		FAquariaAlgaeReadingView Glass;
		Glass.Label = LOCTEXT("GlassLabel", "Glass");
		Glass.Band = Coverage >= ScrubFilmCoverage ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		Glass.Value = Coverage < VisibleFilmCoverage ? LOCTEXT("GlassClean", "Clean")
			: FText::Format(LOCTEXT("GlassCoated", "{0} coated"), Percent(Coverage));
		Glass.Detail = Coverage >= HeavyFilmCoverage ? LOCTEXT("GlassHeavy", "Heavily coated with algae: they spoil the view into the tank. Scrub the glass.")
			: Coverage >= ScrubFilmCoverage ? LOCTEXT("GlassBuilding", "Algae are building up on the glass. Scrub it before they spoil the view.")
			: Coverage >= VisibleFilmCoverage ? LOCTEXT("GlassFilm", "A light algae film on the glass; it is normal in a lit tank.")
			: LOCTEXT("GlassCleanDetail", "No algae film to speak of.");
		return Glass;
	}

	FAquariaAlgaeReadingView BuildWater(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double HazyPercent)
	{
		FAquariaAlgaeReadingView Water;
		Water.Label = LOCTEXT("WaterLabel", "Floating algae");
		const double ClarityLeft = FAquariaTankSimulator::GetAlgaeClarityPercent(Tank.Water, Tuning);
		const bool bMultiplying = FAquariaTankSimulator::GetAlgaeGreenNetGrowthPerDay(Tank, Tuning) > 0.0;
		Water.Band = ClarityLeft < HazyPercent ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		Water.Value = ClarityLeft < HazyPercent ? LOCTEXT("WaterGreen", "Green water")
			: ClarityLeft < GreenTintClarityPercent ? LOCTEXT("WaterTint", "A green tint")
			: LOCTEXT("WaterNone", "None to see");
		const FText Trend = bMultiplying
			? LOCTEXT("WaterMultiplying", "They are multiplying: the water holds enough nitrogen for them to grow faster than they die.")
			: LOCTEXT("WaterFading", "They die off faster than they multiply here.");
		// The share of clarity the algae alone take (the water panel's clarity also counts particles).
		Water.Detail = ClarityLeft < GreenTintClarityPercent
			? FText::Format(LOCTEXT("WaterDetailSeen", "Floating algae alone leave the water {0}% clear. {1}"), FText::AsNumber(FMath::FloorToInt32(ClarityLeft)), Trend)
			: FText::Format(LOCTEXT("WaterDetailUnseen", "Floating algae: too few to see. {0}"), Trend);
		return Water;
	}

	FAquariaAlgaeReadingView BuildGrowth(double NetPerDay, double LightHours)
	{
		FAquariaAlgaeReadingView Growth;
		Growth.Label = LOCTEXT("GrowthLabel", "Algae growth");
		if (!FMath::IsFinite(NetPerDay))
		{
			Growth.Band = EAquariaWaterBand::Unknown;
			Growth.Value = LOCTEXT("GrowthUnknown", "Unknown");
			Growth.Detail = LOCTEXT("GrowthUnknownDetail", "The growth rate could not be worked out from the tank's state.");
			return Growth;
		}
		Growth.Band = NetPerDay >= FastGrowthPerDay ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
		if (!(LightHours > 0.0))
		{
			Growth.Value = LOCTEXT("GrowthDark", "None: no light");
			Growth.Detail = LOCTEXT("GrowthDarkDetail", "Algae grow only in the light; without it they die back.");
			return Growth;
		}
		Growth.Value = NetPerDay <= 0.0 ? LOCTEXT("GrowthFading", "Fading")
			: NetPerDay < SlowGrowthPerDay ? LOCTEXT("GrowthSlow", "Slow")
			: NetPerDay < FastGrowthPerDay ? LOCTEXT("GrowthSteady", "Steady")
			: LOCTEXT("GrowthFast", "Fast");
		if (NetPerDay <= 0.0)
		{
			Growth.Detail = LOCTEXT("GrowthFadingDetail", "Algae on the glass die back faster than they grow.");
		}
		else
		{
			// A thin film grows by NetPerDay per day: it doubles in ln 2 / NetPerDay days.
			const double DoublingDays = FMath::Loge(2.0) / NetPerDay;
			Growth.Detail = DoublingDays > MaxDoublingDaysShown
				? LOCTEXT("GrowthDoublingSlow", "A thin film on the glass grows very slowly: it takes more than a year to double.")
				: FText::Format(LOCTEXT("GrowthDoubling", "A thin film on the glass doubles in about {0} {0}|plural(one=day,other=days)."),
					FText::AsNumber(FMath::Max(1, FMath::RoundToInt32(DoublingDays))));
		}
		return Growth;
	}
}

FAquariaAlgaeView AquariaAlgaeView::Build(const FAquariaAlgaeViewInput& Input)
{
	using namespace AquariaAlgaeViewImpl;
	FAquariaAlgaeView View;
	if (!Input.Tank || !Input.Tuning)
	{
		View.Summary = LOCTEXT("NoTank", "No running aquarium in view.");
		return View;
	}
	const FAquariaTankState& Tank = *Input.Tank;
	const FAquariaSimTuning& Tuning = *Input.Tuning;
	const double HazyPercent = Input.Guidance ? Input.Guidance->ClarityHazyPercent : FAquariaWaterGuidance().ClarityHazyPercent;
	View.bHasTank = true;

	const double Coverage = FAquariaTankSimulator::GetAlgaeFilmCoverage(Tank, Tuning);
	const double LightHours = FAquariaTankSimulator::GetLightHoursPerDay(Tank);
	const double FilmNetPerDay = FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Tank, Tuning);
	View.GlassCoverage = Coverage;
	View.Glass = BuildGlass(Coverage);
	View.Water = BuildWater(Tank, Tuning, HazyPercent);
	View.Growth = BuildGrowth(FilmNetPerDay, LightHours);
	View.Band = G::Worst(G::Worst(View.Glass.Band, View.Water.Band), View.Growth.Band);
	View.bCanScrub = Coverage >= MinScrubCoverage;

	const bool bGreenWater = View.Water.Band == EAquariaWaterBand::Caution;
	const bool bFast = View.Growth.Band == EAquariaWaterBand::Caution;
	View.Summary = bGreenWater ? LOCTEXT("SummaryGreen", "Green water: floating algae cloud the tank")
		: Coverage >= ScrubFilmCoverage ? LOCTEXT("SummaryScrub", "Algae building up on the glass")
		: bFast ? LOCTEXT("SummaryFast", "Algae are growing fast")
		: Coverage >= VisibleFilmCoverage ? LOCTEXT("SummaryFilm", "A light algae film on the glass")
		: LOCTEXT("SummaryClean", "Clean glass and clear water");

	// What drives them: the simulation's own factors (the light's part comes from the daily rate, so none is asked for here).
	const FAquariaAlgaeGrowthFactors Factors = FAquariaTankSimulator::GetAlgaeGrowthFactors(Tank, Tuning, 0.0);
	const double NitrateNO3 = Tank.Water.GetNitrateMgNPerL() * AquariaUnits::NitrogenToNitrateNO3;
	View.Drivers.Add(FText::Format(LOCTEXT("DriverNitrogen", "Food: nitrate at {0} mg/L (and any ammonia) feeds them, enough for {1} of the film's top pace and {2} of floating algae's. Water changes take it out."),
		Compact(NitrateNO3, 1), Percent(Factors.FilmNitrogen), Percent(Factors.GreenNitrogen)));
	// A day longer than plants need (M13): the light's timer is the strongest lever on algae.
	const bool bLongDay = LightHours > AquariaEquipmentView::LongPhotoperiodHours;
	View.Drivers.Add(!(LightHours > 0.0) ? LOCTEXT("DriverNoLight", "Light: off all day, so algae cannot grow.")
		: bLongDay ? FText::Format(LOCTEXT("DriverLongLight", "Light: on {0} {0}|plural(one=hour,other=hours) a day, longer than plants need. Algae grow only while it is on; set its timer to {1} hours or less (Equipment panel)."),
			Compact(LightHours, 1), Compact(AquariaEquipmentView::LongPhotoperiodHours, 0))
		: FText::Format(LOCTEXT("DriverLight", "Light: on {0} {0}|plural(one=hour,other=hours) a day. Algae grow only while it is on; the longer and brighter, the faster."), Compact(LightHours, 1)));
	View.Drivers.Add(Tank.Plants.IsEmpty()
		? LOCTEXT("DriverNoPlants", "Plants: none, so nothing competes with the algae for light and nitrogen.")
		: FText::Format(LOCTEXT("DriverPlants", "Plants: they compete for light and nitrogen, holding algae to {0} of their pace."), Percent(Factors.Plants)));

	// Advice: the most useful next step.
	double SpongeLoad = 0.0;
	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		SpongeLoad = FMath::Max(SpongeLoad, FAquariaFiltration::GetMechanicalLoadFraction(Filter));
	}
	if (bGreenWater)
	{
		View.Advice = Tank.Plants.IsEmpty()
			? LOCTEXT("AdviceGreen", "Change some water and add plants: floating algae live on the water's nitrogen, and filter sponges cannot catch them.")
			: LOCTEXT("AdviceGreenPlanted", "Change some water and add more plants: floating algae live on the water's nitrogen, and filter sponges cannot catch them.");
	}
	else if (Coverage >= ScrubFilmCoverage)
	{
		View.Advice = SpongeLoad >= CloggedSpongeLoad
			? LOCTEXT("AdviceRinseThenScrub", "Rinse the clogged sponge first, then scrub the glass: a full sponge cannot catch the loose algae.")
			: LOCTEXT("AdviceScrub", "Scrub the glass.");
	}
	else if (bFast && bLongDay)
	{
		View.Advice = FText::Format(LOCTEXT("AdviceFastLongDay", "Algae are growing fast. Shorten the light's day to {0} hours or less (Equipment panel) and change some water to cut the nitrate they feed on."),
			Compact(AquariaEquipmentView::LongPhotoperiodHours, 0));
	}
	else if (bFast)
	{
		View.Advice = Tank.Plants.IsEmpty()
			? LOCTEXT("AdviceFastNoPlants", "Algae are growing fast. Plants would compete with them; water changes cut the nitrate they feed on.")
			: LOCTEXT("AdviceFast", "Algae are growing fast. Change some water to cut the nitrate they feed on.");
	}

	View.Notes.Add(LOCTEXT("NoteScrub", "Scrubbing knocks the film loose into the water: the filter catches it if the sponge has room, a water change takes it out, and what stays rots into ammonia."));
	View.Notes.Add(LOCTEXT("NoteGreen", "Floating algae are too fine for filter sponges: water changes dilute them, and plants starve them of nitrogen."));
	return View;
}

#undef LOCTEXT_NAMESPACE
