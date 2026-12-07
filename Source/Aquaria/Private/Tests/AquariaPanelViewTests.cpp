// M3 panel content tests: the water-quality, filtration and fish panels are built from
// simulation state by pure functions (no widgets), so their numbers, bands, explanations and
// actions are checked here headless. The widgets that show them are tested in AquariaHudTests.
// Construction mode's panels (M6) are built the same way (Aquaria.UI.Panels.ConstructionView),
// and so is the plants panel (M7, Aquaria.UI.Panels.PlantView) and the algae panel (M8,
// Aquaria.UI.Panels.AlgaeView).

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCarbonate.h"
#include "AquariaEconomy.h"
#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Scape/AquariaScapePlacement.h"
#include "UI/AquariaAlgaeView.h"
#include "UI/AquariaConfirmGate.h"
#include "UI/AquariaConstructionView.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFilterView.h"
#include "UI/AquariaFinanceView.h"
#include "UI/AquariaFishView.h"
#include "UI/AquariaObjectivesView.h"
#include "UI/AquariaPlantView.h"
#include "UI/AquariaUIFormat.h"
#include "UI/AquariaWaterHistory.h"
#include "UI/AquariaWaterView.h"
#include "UI/AquariaWearView.h"
#include <limits>

namespace AquariaPanelTests
{
	/** A light like the slice's (intensity 1, 20 W), independent of the content data. */
	FAquariaLightSpec MakeLightSpec(double Intensity = 1.0)
	{
		FAquariaLightSpec Spec;
		Spec.ModelId = TEXT("light.test.bar");
		Spec.Intensity = Intensity;
		Spec.PowerW = 20.0;
		return Spec;
	}

	/** A 200 L tank at 25 °C, pH 7, with clean water, a mature filter, a light on 10:00-20:00 and no fish. */
	FAquariaTankState MakeCleanTank(const UAquariaFilterModelDefinition& Model)
	{
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
		FAquariaTankSimulator::InstallLight(Tank, MakeLightSpec(), FGuid(1, 2, 3, 0x11), 10.0, 20.0);
		FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model.Spec, FGuid(5, 6, 7, 8));
		FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.9, 0.9);
		Filter.CurrentFlowLph = 650.0;
		Tank.Water.DissolvedOxygenMg = 8.0 * 200.0;
		return Tank;
	}

	/** Sets the dissolved compounds from test-kit readings (mg/L as NH3, NO2, NO3). */
	void SetReadings(FAquariaTankState& Tank, double AmmoniaNH3, double NitriteNO2, double NitrateNO3)
	{
		FAquariaWaterState& Water = Tank.Water;
		Water.AmmoniaMgN = AmmoniaNH3 / AquariaUnits::NitrogenToAmmoniaNH3 * Water.VolumeL;
		Water.NitriteMgN = NitriteNO2 / AquariaUnits::NitrogenToNitriteNO2 * Water.VolumeL;
		Water.NitrateMgN = NitrateNO3 / AquariaUnits::NitrogenToNitrateNO3 * Water.VolumeL;
	}

	bool Contains(const FText& Text, const TCHAR* Fragment)
	{
		return Text.ToString().Contains(Fragment);
	}

	FAquariaWaterSample MakeSample(double Hours, double Ammonia, double Nitrate = 0.0)
	{
		FAquariaWaterSample Sample;
		Sample.SimSeconds = Hours * AquariaUnits::SecondsPerHour;
		Sample.Values[static_cast<int32>(EAquariaWaterReading::Ammonia)] = Ammonia;
		Sample.Values[static_cast<int32>(EAquariaWaterReading::Nitrate)] = Nitrate;
		return Sample;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUIFormatTest, "Aquaria.UI.Panels.Formatting", AquariaTest::Flags)

bool FAquariaUIFormatTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUIFormat;
	TestEqual(TEXT("Fixed decimals"), Number(1.5, 2).ToString(), FString(TEXT("1.50")));
	TestEqual(TEXT("Rounding half away from zero"), Number(0.125, 2).ToString(), FString(TEXT("0.13")));
	TestEqual(TEXT("Tiny negatives print as zero"), Number(-0.001, 2).ToString(), FString(TEXT("0.00")));
	TestEqual(TEXT("No digit grouping"), Number(12345.0, 0).ToString(), FString(TEXT("12345")));
	TestEqual(TEXT("Non-numbers print as dashes"), Number(std::numeric_limits<double>::quiet_NaN(), 1).ToString(), FString(TEXT("--")));
	TestEqual(TEXT("Compact drops trailing zeros"), Compact(1.50, 2).ToString(), FString(TEXT("1.5")));
	TestEqual(TEXT("Compact drops the decimal point"), Compact(1.0, 2).ToString(), FString(TEXT("1")));
	TestEqual(TEXT("Compact rounds"), Compact(0.256, 2).ToString(), FString(TEXT("0.26")));
	TestEqual(TEXT("Percent of a fraction"), Percent(0.426).ToString(), FString(TEXT("43%")));
	TestEqual(TEXT("Percent is clamped to 0..100"), Percent(1.7).ToString(), FString(TEXT("100%")));
	TestEqual(TEXT("A name from a content id"), NameFromId(TEXT("media.example.coarse_sponge")).ToString(), FString(TEXT("Coarse sponge")));
	TestEqual(TEXT("A name from an id without dots"), NameFromId(TEXT("rings")).ToString(), FString(TEXT("Rings")));
	TestEqual(TEXT("No id, a placeholder name"), NameFromId(NAME_None).ToString(), FString(TEXT("Unnamed")));
	TestEqual(TEXT("Short ids are the first 8 hex digits"), ShortId(FGuid(0x1A2B3C4D, 2, 3, 4)), FString(TEXT("1A2B3C4D")));

	// Every band and trend has a word and a symbol, so nothing depends on colour alone.
	for (EAquariaWaterBand Band : { EAquariaWaterBand::Unknown, EAquariaWaterBand::Safe, EAquariaWaterBand::Caution, EAquariaWaterBand::Danger })
	{
		TestFalse(TEXT("Every band has a word"), BandLabel(Band).IsEmpty());
		TestFalse(TEXT("Every band has a symbol"), BandSymbol(Band).IsEmpty());
	}
	TestNotEqual(TEXT("Caution and danger symbols differ"), BandSymbol(EAquariaWaterBand::Caution).ToString(), BandSymbol(EAquariaWaterBand::Danger).ToString());
	for (EAquariaTrend Trend : { EAquariaTrend::Unknown, EAquariaTrend::Steady, EAquariaTrend::Rising, EAquariaTrend::Falling })
	{
		TestFalse(TEXT("Every trend has a word and a symbol"), TrendLabel(Trend).IsEmpty() || TrendSymbol(Trend).IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaMidSentenceTest, "Aquaria.UI.Panels.NamesMidSentence", AquariaTest::Flags)

bool FAquariaMidSentenceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUIFormat;
	TestEqual(TEXT("A display name reads lowercase inside a sentence"), MidSentence(FText::FromString(TEXT("Activated carbon"))).ToString(), FString(TEXT("activated carbon")));
	TestEqual(TEXT("...a one-letter name too"), MidSentence(FText::FromString(TEXT("A"))).ToString(), FString(TEXT("a")));
	TestEqual(TEXT("A name starting with an acronym is kept"), MidSentence(FText::FromString(TEXT("UV sterilizer"))).ToString(), FString(TEXT("UV sterilizer")));
	TestEqual(TEXT("A lowercase name is kept"), MidSentence(FText::FromString(TEXT("zeolite"))).ToString(), FString(TEXT("zeolite")));
	TestTrue(TEXT("An empty name stays empty"), MidSentence(FText::GetEmpty()).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWaterHistoryTest, "Aquaria.UI.Panels.WaterHistory", AquariaTest::Flags)

bool FAquariaWaterHistoryTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	FAquariaWaterHistory::FSettings Settings;
	Settings.SampleIntervalSeconds = 600.0;
	Settings.MaxSamples = 10;
	FAquariaWaterHistory History(Settings);

	TestTrue(TEXT("The first sample is kept"), History.Record(MakeSample(0.0, 0.10)));
	TestFalse(TEXT("A sample 5 minutes later is skipped"), History.Record(MakeSample(5.0 / 60.0, 0.11)));
	TestTrue(TEXT("A sample 10 minutes later is kept"), History.Record(MakeSample(10.0 / 60.0, 0.11)));
	TestTrue(TEXT("With less than the 2-hour window the trend is unknown"), History.GetTrend(EAquariaWaterReading::Ammonia) == EAquariaTrend::Unknown);

	History.Record(MakeSample(2.5, 0.30));
	TestTrue(TEXT("Ammonia up 0.2 mg/L over 2 hours is rising"), History.GetTrend(EAquariaWaterReading::Ammonia) == EAquariaTrend::Rising);
	History.Record(MakeSample(5.0, 0.31));
	TestTrue(TEXT("Up 0.01 mg/L (below the 0.02 tolerance) over 2.5 hours is steady"), History.GetTrend(EAquariaWaterReading::Ammonia) == EAquariaTrend::Steady);
	History.Record(MakeSample(7.5, 0.05));
	TestTrue(TEXT("Down 0.26 mg/L is falling"), History.GetTrend(EAquariaWaterReading::Ammonia) == EAquariaTrend::Falling);
	TestTrue(TEXT("Nitrate uses a 12-hour window: unknown after 7.5 hours"), History.GetTrend(EAquariaWaterReading::Nitrate) == EAquariaTrend::Unknown);

	const TArray<double> Series = History.GetSeries(EAquariaWaterReading::Ammonia);
	TestEqual(TEXT("The series holds every kept sample, oldest first"), Series.Num(), 5);
	TestEqual(TEXT("...starting with the first"), Series[0], 0.10, 1e-12);

	for (int32 Index = 0; Index < 20; ++Index)
	{
		History.Record(MakeSample(8.0 + Index, 0.05));
	}
	TestEqual(TEXT("At most MaxSamples are kept"), History.GetSamples().Num(), 10);
	TestEqual(TEXT("...the newest ones"), History.GetSamples().Last().SimSeconds, 27.0 * AquariaUnits::SecondsPerHour, 1e-9);

	TestTrue(TEXT("A sample from before the last one (another state loaded) restarts the history"), History.Record(MakeSample(1.0, 0.2)));
	TestEqual(TEXT("...with only that sample"), History.GetSamples().Num(), 1);
	FAquariaWaterSample Broken = MakeSample(2.0, 0.2);
	Broken.SimSeconds = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("A sample without a valid time is refused"), History.Record(Broken));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentViewTest, "Aquaria.UI.Panels.EquipmentView", AquariaTest::Flags)

bool FAquariaEquipmentViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const AquariaTest::FTestEquipment Equipment;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Species = AquariaTest::MakeSpecies(TEXT("species.test_fish"), 3.0, 0.4, 0.3, 0.7);

	FAquariaEquipmentViewInput Input;
	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("Without a tank there is nothing to show, and the panel says so"), !View.bHasTank && Contains(View.Empty, TEXT("No running aquarium")));

	// The slice tank's heat loss (120 x 45 cm, water 47 cm high: about 14.7 W per degC) in 200 L,
	// its filter's pump giving 5 W, in a room of 19..23 degC (coldest at 04:00), at 09:00 (20.5 degC).
	FAquariaTankState Tank = MakeCleanTank(*Model);
	Tank.HeatLossWPerK = FAquariaTankSimulator::GetHeatLossWPerK(120.0, 45.0, 47.0, Tuning);
	Tank.Room.MeanTemperatureC = 21.0;
	Tank.Room.DailySwingC = 2.0;
	Tank.Room.WarmestHour = 16.0;
	const FGuid HeaterId(9, 9, 9, 9);
	FAquariaTankSimulator::InstallHeater(Tank, Equipment.Large->Spec, HeaterId, 25.0);
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.HeaterModels = { Equipment.Large.Get() };
	Input.Catalog = Equipment.Catalog.Get();
	Input.Species = { Species.Get() };

	// Holding 25 degC takes 14.7 x 4 - 5 = 54 W on average and 14.7 x 6 - 5 = 83 W at 19 degC:
	// 27% of the time for 200 W, 1.3 kWh a day. The water closes most of a gap in 200 x 4186 / 14.7 s.
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("A tank with a heater that suits it needs no attention"), View.bHasTank && View.Band == EAquariaWaterBand::Safe && View.Warnings.IsEmpty());
	TestTrue(FString::Printf(TEXT("The room's day is shown (%s)"), *View.Room.ToString()), Contains(View.Room, TEXT("20.5 °C now, 19 °C to 23 °C over the day (coldest around 04:00)")));
	TestTrue(FString::Printf(TEXT("The water follows slowly (%s)"), *View.Water.ToString()), Contains(View.Water, TEXT("25.0 °C")) && Contains(View.Water, TEXT("about 16 h")));
	TestTrue(FString::Printf(TEXT("What holding the setpoint takes (%s)"), *View.Need.ToString()), Contains(View.Need, TEXT("Holding 25 °C takes about 54 W on average and 83 W when the room is coldest"))
		&& Contains(View.Need, TEXT("runs about 27% of the time")) && Contains(View.Need, TEXT("about 1.3 kWh a day")));
	if (!TestEqual(TEXT("One heater card"), View.Heaters.Num(), 1))
	{
		return false;
	}
	const FAquariaHeaterView* Card = View.FindHeater(HeaterId);
	TestTrue(TEXT("The card is found by the heater's id"), Card == &View.Heaters[0]);
	TestTrue(TEXT("It is named by its definition"), View.Heaters[0].Title.ToString() == TEXT("Test heater 200 W"));
	TestTrue(FString::Printf(TEXT("Resting at the setpoint (%s)"), *View.Heaters[0].Status.ToString()), Contains(View.Heaters[0].Status, TEXT("Resting: it heats again when the water falls below")));
	TestTrue(TEXT("Its setting and dial"), View.Heaters[0].Setpoint.ToString() == TEXT("Set to 25 °C (dial 18 to 32 °C).") && View.Heaters[0].bCanRaise && View.Heaters[0].bCanLower);
	TestTrue(FString::Printf(TEXT("Its power and energy (%s)"), *View.Heaters[0].Power.ToString()), View.Heaters[0].Power.ToString() == TEXT("200 W · 0.00 kWh used"));
	TestTrue(TEXT("...and its care notes"), Contains(View.Heaters[0].Notes, TEXT("Test notes")));
	{
		const TArray<FAquariaHeaterSwapView>& Swaps = View.Heaters[0].Swaps;
		if (TestEqual(TEXT("The catalog's three other heaters are offered, in order"), Swaps.Num(), 3))
		{
			TestTrue(TEXT("...by model id"), Swaps[0].ModelId == FName(TEXT("heater.test_50w")) && Swaps[1].ModelId == FName(TEXT("heater.test_100w")) && Swaps[2].ModelId == FName(TEXT("heater.test_300w")));
			TestTrue(FString::Printf(TEXT("50 W is too weak here, and made for small tanks (%s)"), *Swaps[0].Consequence.ToString()),
				Swaps[0].bFits && Contains(Swaps[0].Label, TEXT("Swap for: Test heater 50 W")) && Contains(Swaps[0].Consequence, TEXT("50 W: too weak for this tank in this room"))
				&& Contains(Swaps[0].Consequence, TEXT("settle near 24.7 °C")) && Contains(Swaps[0].Consequence, TEXT("made for tanks of 20 to 60 L; this one holds 200 L")));
			TestTrue(FString::Printf(TEXT("100 W is enough, though made for smaller tanks (%s)"), *Swaps[1].Consequence.ToString()),
				Contains(Swaps[1].Consequence, TEXT("100 W: enough here, even when the room is coldest (holding 25 °C then takes about 83 W)")) && Contains(Swaps[1].Consequence, TEXT("about 54% of the time"))
				&& Contains(Swaps[1].Consequence, TEXT("made for tanks of 50 to 150 L")));
			TestTrue(FString::Printf(TEXT("300 W is enough and suits the tank (%s)"), *Swaps[2].Consequence.ToString()),
				Contains(Swaps[2].Consequence, TEXT("300 W: enough here")) && !Contains(Swaps[2].Consequence, TEXT("made for tanks")));
		}
		Input.HeaterFitProblems.Add(TEXT("heater.test_300w"), FText::FromString(TEXT("Too long for this water.")));
		const TArray<FAquariaHeaterSwapView> Refused = AquariaEquipmentView::Build(Input).Heaters[0].Swaps;
		TestTrue(TEXT("A heater that does not fit is shown disabled, saying why"), Refused.Num() == 3 && !Refused[2].bFits && Refused[2].Consequence.ToString() == TEXT("Too long for this water.") && Refused[0].bFits);
		Input.HeaterFitProblems.Reset();
		FAquariaEquipmentViewInput NoCatalog = Input;
		NoCatalog.Catalog = nullptr;
		const FAquariaEquipmentView Uncatalogued = AquariaEquipmentView::Build(NoCatalog);
		TestTrue(TEXT("Without a catalog nothing is offered, and the card is still named"), Uncatalogued.Heaters[0].Swaps.IsEmpty() && Uncatalogued.Heaters[0].Title.ToString() == TEXT("Test heater 200 W"));
	}

	// The heater's own state.
	FAquariaHeaterState& Heater = Tank.Heaters[0];
	Heater.bHeating = true;
	TestTrue(TEXT("Heating, until the switch-off point"), Contains(AquariaEquipmentView::Build(Input).Heaters[0].Status, TEXT("Heating until the water reaches")));
	Heater.bHeating = false;
	Heater.SetpointC = 32.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("At the dial's top it cannot be turned up"), !View.Heaters[0].bCanRaise && View.Heaters[0].bCanLower);
	Heater.SetpointC = 18.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("At the dial's bottom it cannot be turned down"), View.Heaters[0].bCanRaise && !View.Heaters[0].bCanLower);

	// A setpoint some fish do not tolerate.
	Heater.SetpointC = 29.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A setpoint above a species' range is a warning, with the range that suits every fish (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()),
		View.Band == EAquariaWaterBand::Caution && View.Warnings.Num() == 1
		&& Contains(View.Warnings[0], TEXT("Test fish tolerates 22 to 28 °C; the heater is set to 29 °C. Set it between 22 and 28 °C, which suits every fish here.")));
	TestTrue(TEXT("...and marks the heater's card"), View.Heaters[0].Band == EAquariaWaterBand::Caution);
	{
		const TStrongObjectPtr<UAquariaSpeciesDefinition> Coldwater = AquariaTest::MakeSpecies(TEXT("species.test_coldwater"), 3.0, 0.4, 0.3, 0.7);
		Coldwater->CommonName = FText::FromString(TEXT("Cold fish"));
		Coldwater->Sim.TemperatureC = FAquariaToleranceRange(10.0, 20.0, 16.0);
		FAquariaEquipmentViewInput Mixed = Input;
		Mixed.Species.Add(Coldwater.Get());
		Heater.SetpointC = 25.0;
		const FAquariaEquipmentView MixedView = AquariaEquipmentView::Build(Mixed);
		// The room (up to 23 degC) also warms the water past what the cold fish tolerate.
		TestTrue(TEXT("When no setting suits every fish, the panel says so"), MixedView.Warnings.Num() == 2 && Contains(MixedView.Warnings[0], TEXT("Cold fish tolerates 10 to 20 °C"))
			&& Contains(MixedView.Warnings[0], TEXT("No setting suits every fish here.")) && Contains(MixedView.Warnings[1], TEXT("warmer than Cold fish tolerates")));
	}
	Heater.SetpointC = 25.0;

	// Switched off: the water drifts toward the room, 21 + 5 / 14.7 = 21.3 degC on average.
	Heater.bPowered = false;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A heater switched off is a warning, naming where the water settles (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()),
		View.Band == EAquariaWaterBand::Caution && View.Warnings.Num() == 1 && Contains(View.Warnings[0], TEXT("Test heater 200 W is switched off: the water drifts toward the room and settles near 21.3 °C.")));
	TestTrue(TEXT("...its card says it is off"), View.Heaters[0].Band == EAquariaWaterBand::Caution && Contains(View.Heaters[0].Status, TEXT("Off:")) && Contains(View.Heaters[0].Power, TEXT("Off")));
	TestTrue(FString::Printf(TEXT("...and what it would take (%s)"), *View.Need.ToString()), Contains(View.Need, TEXT("Holding 25 °C would take about 54 W on average and 83 W")));
	TestTrue(FString::Printf(TEXT("...and a swap says it stays off, as the swap keeps the switch (%s)"), View.Heaters[0].Swaps.IsEmpty() ? TEXT("") : *View.Heaters[0].Swaps[1].Consequence.ToString()),
		View.Heaters[0].Swaps.Num() == 3 && Contains(View.Heaters[0].Swaps[1].Consequence, TEXT("about 54% of the time. It is made for"))
		&& Contains(View.Heaters[0].Swaps[1].Consequence, TEXT("Like the heater it replaces, it stays switched off until you switch it on.")));
	Heater.bPowered = true;

	// Two heaters, one switched off: the one still on holds the setpoint. Only the first heater
	// (the one the tank draws and swaps) offers swaps.
	{
		FAquariaTankState TwoHeaters = Tank;
		FAquariaTankSimulator::InstallHeater(TwoHeaters, Equipment.Large->Spec, FGuid(8, 8, 8, 8), 25.0);
		TwoHeaters.Heaters[0].bPowered = false;
		FAquariaEquipmentViewInput TwoInput = Input;
		TwoInput.Tank = &TwoHeaters;
		const FAquariaEquipmentView Two = AquariaEquipmentView::Build(TwoInput);
		TestTrue(FString::Printf(TEXT("With another heater on, one switched off leaves the water held near the setpoint (%s)"), Two.Warnings.IsEmpty() ? TEXT("") : *Two.Warnings[0].ToString()),
			Two.Warnings.Num() == 1 && Contains(Two.Warnings[0], TEXT("Test heater 200 W is switched off: the heaters still on hold the water near 25 °C.")));
		TestTrue(TEXT("...and only the first heater offers swaps"), Two.Heaters.Num() == 2 && Two.Heaters[0].Swaps.Num() == 3 && Two.Heaters[1].Swaps.IsEmpty());
	}

	// An aquascape item against the heater (an older save's, given the heater on load).
	Input.ItemsCrowdingHeater = { FText::FromString(TEXT("Test stone")) };
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("An item against the heater is a warning (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()), View.Band == EAquariaWaterBand::Caution
		&& View.Warnings.Num() == 1 && View.Warnings[0].ToString() == TEXT("Test stone stands against the heater: move it at least 1 cm away, so the current spreads the heater's warmth."));
	Input.ItemsCrowdingHeater.Reset();

	// Too weak: 70 W is enough on average (54) but not when the room is coldest (83); 50 W is not
	// even enough on average: the water settles near 21 + 55 / 14.7 = 24.7 degC.
	FAquariaHeaterSpec Seventy = Equipment.Small->Spec;
	Seventy.PowerW = 70.0;
	FAquariaTankSimulator::ReplaceHeater(Tank, HeaterId, Seventy);
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A heater too weak at night (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()), View.Warnings.Num() == 1
		&& Contains(View.Warnings[0], TEXT("When the room is coldest (19 °C) holding 25 °C takes about 83 W and the heater gives 70 W, so the water cools below its setpoint at night.")));
	FAquariaTankSimulator::ReplaceHeater(Tank, HeaterId, Equipment.Small->Spec);
	Input.HeaterModels = { Equipment.Small.Get() };
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A heater too weak for the tank (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()), View.Warnings.Num() == 1
		&& Contains(View.Warnings[0], TEXT("too weak for this tank in this room: holding 25 °C takes about 54 W on average and it gives 50 W, so the water settles near 24.7 °C. Swap it for a stronger one.")));
	TestTrue(TEXT("...it runs all the time"), Contains(View.Need, TEXT("runs about 100% of the time")) && View.Heaters[0].Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("...and the 200 W heater is offered in its place"), View.Heaters[0].Swaps.ContainsByPredicate([](const FAquariaHeaterSwapView& Swap) { return Swap.ModelId == FName(TEXT("heater.test_200w")); }));
	// A room whose day crosses the setpoint (22 +/- 8 degC): 50 W holds 25 degC while the room is
	// near its mean (it would settle at 22 + 55 / 14.7 = 25.7 degC), though the average need over the
	// day (counting the warm hours as needing nothing) is above 50 W. It is weak at night only.
	// (Without fish, so the 30 degC afternoon warns of nothing else.)
	Tank.Room.MeanTemperatureC = 22.0;
	Tank.Room.DailySwingC = 8.0;
	FAquariaEquipmentViewInput NoFish = Input;
	NoFish.Species.Reset();
	View = AquariaEquipmentView::Build(NoFish);
	const FAquariaHeatNeed Swinging = AquariaEquipmentView::GetHeatNeed(Tank, Tuning, 25.0, 50.0);
	TestTrue(FString::Printf(TEXT("A room that crosses the setpoint: the average need is above 50 W (%.1f), yet 50 W is not too weak"), Swinging.AverageW), Swinging.AverageW > 50.0 && !Swinging.bTooWeak && Swinging.Duty < 1.0);
	TestTrue(FString::Printf(TEXT("...so the warning is about the night, not a settling point above the setpoint (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()),
		View.Warnings.Num() == 1 && Contains(View.Warnings[0], TEXT("cools below its setpoint at night")));
	Tank.Room.MeanTemperatureC = 21.0;
	Tank.Room.DailySwingC = 2.0;
	FAquariaTankSimulator::ReplaceHeater(Tank, HeaterId, Equipment.Large->Spec);
	Input.HeaterModels = { Equipment.Large.Get() };

	// A room warmer than the setpoint, and warmer than the fish like: a heater cannot cool.
	Tank.Room.MeanTemperatureC = 29.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A room that keeps the water warm leaves the heater nothing to do (%s)"), *View.Need.ToString()), Contains(View.Need, TEXT("keep the water at 25 °C or warmer all day")));
	TestTrue(FString::Printf(TEXT("A room that warms the water past what the fish tolerate is a warning (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()),
		View.Warnings.Num() == 1 && Contains(View.Warnings[0], TEXT("When the room is warmest (31 °C) it warms the water toward 31.3 °C: warmer than Test fish tolerates. A heater can only warm, not cool.")));
	Tank.Room.MeanTemperatureC = 21.0;

	// No heater: the water follows the room, 19.3..23.3 degC, too cold for the fish at night.
	TArray<FAquariaHeaterState> Saved = Tank.Heaters;
	Tank.Heaters.Reset();
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("No heater: the panel says where the water goes (%s)"), *View.Empty.ToString()),
		View.Heaters.IsEmpty() && View.Need.IsEmpty() && Contains(View.Empty, TEXT("No heater installed: the water follows the room, between about 19.3 °C and 23.3 °C.")));
	TestTrue(FString::Printf(TEXT("...and that it is too cold for the fish (%s)"), View.Warnings.IsEmpty() ? TEXT("") : *View.Warnings[0].ToString()),
		View.Warnings.Num() == 1 && Contains(View.Warnings[0], TEXT("With no heater the water cools toward 19.3 °C when the room is coldest: colder than Test fish tolerates (22 to 28 °C).")));
	Tank.Heaters = Saved;

	// A tank whose temperature is held fixed (a state without a heat model).
	Tank.HeatLossWPerK = 0.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("A fixed tank says so and needs nothing"), Contains(View.Water, TEXT("held fixed")) && View.Need.IsEmpty() && View.Warnings.IsEmpty()
		&& Contains(View.Heaters[0].Status, TEXT("held fixed")));
	Tank.HeatLossWPerK = FAquariaTankSimulator::GetHeatLossWPerK(120.0, 45.0, 47.0, Tuning);

	// The day's need directly.
	{
		const FAquariaHeatNeed Need = AquariaEquipmentView::GetHeatNeed(Tank, Tuning, 25.0, 200.0);
		const double K = Tank.HeatLossWPerK;
		TestEqual(TEXT("The average need is the loss at the room's mean, less the pump"), Need.AverageW, K * 4.0 - 5.0, 1e-9);
		TestEqual(TEXT("The coldest-hour need is the loss at 19 degC, less the pump"), Need.ColdestW, K * 6.0 - 5.0, 1e-9);
		TestTrue(TEXT("A strong heater delivers the average need, part of the time"), FMath::IsNearlyEqual(Need.DeliveredW, Need.AverageW, 1e-9) && FMath::IsNearlyEqual(Need.Duty, Need.AverageW / 200.0, 1e-9));
		TestEqual(TEXT("...using its energy over the day"), Need.KWhPerDay, Need.AverageW * 24.0 / 1000.0, 1e-9);
		const FAquariaHeatNeed Weak = AquariaEquipmentView::GetHeatNeed(Tank, Tuning, 25.0, 50.0);
		TestTrue(TEXT("A weak heater runs all the time and delivers its power"), Weak.bTooWeak && FMath::IsNearlyEqual(Weak.Duty, 1.0, 1e-9) && FMath::IsNearlyEqual(Weak.DeliveredW, 50.0, 1e-9));
		TestFalse(TEXT("...a strong one is not too weak"), Need.bTooWeak);
		const FAquariaHeatNeed None = AquariaEquipmentView::GetHeatNeed(Tank, Tuning, 25.0, 0.0);
		TestTrue(TEXT("No power delivers nothing"), None.Duty == 0.0 && None.DeliveredW == 0.0 && None.KWhPerDay == 0.0 && None.AverageW > 0.0);
		FAquariaTankState Fixed = Tank;
		Fixed.HeatLossWPerK = 0.0;
		const FAquariaHeatNeed FixedNeed = AquariaEquipmentView::GetHeatNeed(Fixed, Tuning, 25.0, 200.0);
		TestTrue(TEXT("A fixed tank needs nothing"), FixedNeed.AverageW == 0.0 && FixedNeed.ColdestW == 0.0 && FixedNeed.Duty == 0.0);
	}

	// The water panel's temperature advice.
	{
		FText Explanation;
		FText Action;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Safe, Explanation, Action);
		TestTrue(FString::Printf(TEXT("A good temperature: where it comes from, nothing to do (%s)"), *Explanation.ToString()),
			Contains(Explanation, TEXT("The heater holds the water near 25 °C; the room (20.5 °C now) draws warmth out of it")) && Action.IsEmpty());
		Tank.Water.TemperatureC = 20.0;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Danger, Explanation, Action);
		TestTrue(FString::Printf(TEXT("Cold while the heater warms it: wait (%s)"), *Action.ToString()),
			Action.ToString() == TEXT("This temperature is harmful to some fish here. The heater is warming the water toward 25 °C; that takes some hours."));
		Tank.Heaters[0].SetpointC = 21.0;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(FString::Printf(TEXT("Cold because it is set too low: turn it up (%s)"), *Action.ToString()), Action.ToString() == TEXT("Turn the heater up to between 22 and 28 °C (Equipment panel)."));
		Tank.Heaters[0].SetpointC = 25.0;
		Tank.Heaters[0].bPowered = false;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(TEXT("Cold because it is off: switch it on"), Action.ToString() == TEXT("Switch the heater on (Equipment panel).") && Contains(Explanation, TEXT("switched off")));
		Tank.Heaters[0].bPowered = true;
		FAquariaTankSimulator::ReplaceHeater(Tank, HeaterId, Seventy);
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(FString::Printf(TEXT("Cold because it is too weak: swap it (%s)"), *Action.ToString()), Contains(Action, TEXT("too weak for this tank in this room: swap it for a stronger one")));
		FAquariaTankSimulator::ReplaceHeater(Tank, HeaterId, Equipment.Large->Spec);
		Saved = Tank.Heaters;
		Tank.Heaters.Reset();
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(TEXT("Cold with no heater"), Contains(Action, TEXT("This tank has no heater")) && Contains(Explanation, TEXT("With no heater the water slowly follows the room")));
		Tank.Heaters = Saved;

		Tank.Water.TemperatureC = 29.5;
		Tank.Heaters[0].SetpointC = 29.0;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(FString::Printf(TEXT("Warm because it is set too high: turn it down (%s)"), *Action.ToString()), Action.ToString() == TEXT("Turn the heater down to between 22 and 28 °C (Equipment panel)."));
		Tank.Heaters[0].SetpointC = 25.0;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(TEXT("Warm after turning it down: wait"), Contains(Action, TEXT("cooling toward the setpoint")));
		Tank.Heaters[0].bPowered = false;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(FString::Printf(TEXT("Warm with the heater off: the water cools toward the room, not a setpoint (%s)"), *Action.ToString()),
			Action.ToString() == TEXT("The water is cooling toward the room; that takes some hours."));
		Tank.Heaters[0].SetpointC = 30.0;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(FString::Printf(TEXT("...and if it is set too high, turn it down before switching it on (%s)"), *Action.ToString()),
			Contains(Action, TEXT("cooling toward the room")) && Contains(Action, TEXT("Before switching the heater on again, turn it down to between 22 and 28 °C")));
		Tank.Heaters[0].SetpointC = 25.0;
		Tank.Heaters[0].bPowered = true;
		Saved = Tank.Heaters;
		Tank.Heaters.Reset();
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(TEXT("Warm with no heater: the water cools toward the room"), Action.ToString() == TEXT("The water is cooling toward the room; that takes some hours."));
		Tank.Heaters = Saved;
		Tank.Room.MeanTemperatureC = 29.0;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(TEXT("Warm because of the room: a heater cannot cool"), Contains(Action, TEXT("a heater cannot cool it")));
		Tank.Room.MeanTemperatureC = 21.0;
		AquariaEquipmentView::ExplainTemperature(Tank, Tuning, 28.0, 22.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(TEXT("No shared range: keep species that suit the same temperatures"), Contains(Action, TEXT("No temperature suits every fish here")));
		FAquariaTankState Fixed = Tank;
		Fixed.HeatLossWPerK = 0.0;
		AquariaEquipmentView::ExplainTemperature(Fixed, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(TEXT("A fixed tank: keep species that suit it"), Contains(Explanation, TEXT("held fixed")) && Action.ToString() == TEXT("Keep species that suit this temperature."));

		// The water panel uses it, with the range of the fish living in the tank.
		Tank.Water.TemperatureC = 20.0;
		const FAquariaWaterGuidance Guidance;
		FAquariaWaterViewInput WaterInput;
		WaterInput.Tank = &Tank;
		WaterInput.Tuning = &Tuning;
		WaterInput.Guidance = &Guidance;
		WaterInput.Species = { Species.Get() };
		const FAquariaWaterView Water = AquariaWaterView::Build(WaterInput);
		const FAquariaWaterParameterView* Temperature = Water.Find(EAquariaWaterReading::Temperature);
		TestTrue(TEXT("The water panel's temperature explains the heater and says to wait"), Temperature && Contains(Temperature->Explanation, TEXT("The heater holds the water near 25 °C"))
			&& Contains(Temperature->Action, TEXT("warming the water toward 25 °C")));
		Tank.Water.TemperatureC = 25.0;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentLightAirViewTest, "Aquaria.UI.Panels.EquipmentViewLightAndAir", AquariaTest::Flags)

bool FAquariaEquipmentLightAirViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const AquariaTest::FTestEquipment Equipment;
	auto FirstWarning = [](const FAquariaEquipmentView& View) { return View.Warnings.IsEmpty() ? FString() : View.Warnings[0].ToString(); };

	// A clean 200 L tank at 09:00 (its temperature held fixed, no heater, no fish or plants) with
	// the planted test light on 10:00-20:00 and the medium test air pump, off.
	FAquariaTankState Tank = MakeCleanTank(*Model);
	Tank.Lights.Reset();
	const FGuid LightId(7, 7, 7, 1);
	const FGuid PumpId(7, 7, 7, 2);
	FAquariaTankSimulator::InstallLight(Tank, Equipment.PlantedLight->Spec, LightId, 10.0, 20.0);
	FAquariaTankSimulator::InstallAirPump(Tank, Equipment.MediumAirPump->Spec, PumpId, EAquariaAirPumpMode::Off);
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.LightModels = { Equipment.PlantedLight.Get() };
	Input.AirPumpModels = { Equipment.MediumAirPump.Get() };

	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A 10-hour day and an air pump left off need no attention (%s)"), *FirstWarning(View)), View.Band == EAquariaWaterBand::Safe && View.Warnings.IsEmpty());
	TestEqual(TEXT("The day the lights give"), View.LightDay.ToString(), FString(TEXT("Lights: on 10 hours a day (10:00 to 20:00).")));
	if (!TestEqual(TEXT("One light card"), View.Lights.Num(), 1) || !TestEqual(TEXT("One air pump card"), View.AirPumps.Num(), 1))
	{
		return false;
	}
	const FAquariaLightView& Light = View.Lights[0];
	TestTrue(TEXT("The light card is found by the light's id"), View.FindLight(LightId) == &View.Lights[0] && Light.ModelId == FName(TEXT("light.test_planted")));
	TestEqual(TEXT("It is named by its definition"), Light.Title.ToString(), FString(TEXT("Test light 1")));
	TestEqual(TEXT("Dark before its timer switches it on"), Light.Status.ToString(), FString(TEXT("Dark until 10:00 (its timer).")));
	TestEqual(TEXT("Its timer"), Light.Timer.ToString(), FString(TEXT("Timer: on at 10:00, off at 20:00 (10 hours a day).")));
	TestTrue(FString::Printf(TEXT("Its brightness, and what it suits (%s)"), *Light.Brightness.ToString()), Contains(Light.Brightness, TEXT("most plants grow well under it")));
	TestEqual(TEXT("Its power and energy"), Light.Power.ToString(), FString(TEXT("20 W · 0.00 kWh used")));
	TestTrue(TEXT("...its timer hours, switch and notes"), Light.OnHour == 10.0 && Light.OffHour == 20.0 && Light.bPowered && Contains(Light.Notes, TEXT("Test notes")) && Light.Band == EAquariaWaterBand::Safe);
	if (TestEqual(TEXT("The catalog's two other lights are offered, in order"), Light.Swaps.Num(), 2))
	{
		TestTrue(TEXT("...by model id"), Light.Swaps[0].ModelId == FName(TEXT("light.test_basic")) && Light.Swaps[1].ModelId == FName(TEXT("light.test_high")));
		TestTrue(FString::Printf(TEXT("Each says how bright it is, its power, and that it keeps the timer (%s)"), *Light.Swaps[1].Consequence.ToString()),
			Light.Swaps[1].bFits && Contains(Light.Swaps[1].Label, TEXT("Swap for: Test light 1.6")) && Contains(Light.Swaps[1].Consequence, TEXT("demanding plants thrive, and so do algae"))
			&& Contains(Light.Swaps[1].Consequence, TEXT("(this light gives 1.) 36 W. It keeps the timer.")));
	}
	const FAquariaAirPumpView& Pump = View.AirPumps[0];
	TestTrue(TEXT("The air pump card is found by its id"), View.FindAirPump(PumpId) == &View.AirPumps[0] && Pump.Title.ToString() == TEXT("Test air pump 150 L/h"));
	TestTrue(TEXT("It is off, and says so"), Pump.Mode == EAquariaAirPumpMode::Off && Pump.Status.ToString() == TEXT("Off: it does not run.") && Pump.ModeText.ToString() == TEXT("Set to stay off."));
	// The surface trades 0.05 + 0.1 x 650 / 200 = 0.375 of its gas gap an hour; 150 L/h of air adds
	// 0.5 x 150 / 200 = 0.375: twice as fast.
	const double Gain = AquariaEquipmentView::GetAirExchangeGain(Tank, Tuning, 150.0);
	const double Base = Tuning.BaseReaerationPerHour + Tuning.FlowReaerationPerTurnover * 650.0 / 200.0;
	TestEqual(TEXT("The air pump's gain is its share of the surface's exchange"), Gain, Tuning.AirReaerationPerAirTurnover * 150.0 / 200.0 / Base, 1e-9);
	TestTrue(FString::Printf(TEXT("Its effect, as a share (%s)"), *Pump.Effect.ToString()),
		Pump.Effect.ToString() == FText::Format(FText::FromString(TEXT("While it runs (150 L/h) the surface trades gas about {0} faster: more oxygen, less CO2.")), AquariaUIFormat::Percent(Gain)).ToString());
	TestEqual(TEXT("Its power"), Pump.Power.ToString(), FString(TEXT("4 W · 0.00 kWh used")));
	if (TestEqual(TEXT("The other air pump is offered"), Pump.Swaps.Num(), 1))
	{
		TestTrue(FString::Printf(TEXT("...with its effect, the tanks it suits and that it keeps the setting (%s)"), *Pump.Swaps[0].Consequence.ToString()),
			Pump.Swaps[0].ModelId == FName(TEXT("air_pump.test_small")) && Contains(Pump.Swaps[0].Consequence, TEXT("60 L/h, 2 W: while it runs the surface would trade gas about"))
			&& Contains(Pump.Swaps[0].Consequence, TEXT("It is made for tanks of 20 to 150 L; this one holds 200 L.")) && Contains(Pump.Swaps[0].Consequence, TEXT("It keeps the setting (Off)."))
			&& AquariaEquipmentView::GetAirExchangeGain(Tank, Tuning, 60.0) < Gain);
	}

	// Lit, three hours later.
	Tank.SimTimeSeconds = 3.0 * AquariaUnits::SecondsPerHour;
	TestEqual(TEXT("At 12:00 it is lit"), AquariaEquipmentView::Build(Input).Lights[0].Status.ToString(), FString(TEXT("Lit until 20:00.")));
	Tank.SimTimeSeconds = 0.0;

	// The timer: a long day, a day over midnight, all day, and on and off at the same hour.
	FAquariaLightState& State = Tank.Lights[0];
	State.OnHour = 8.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A 12-hour day is a warning (%s)"), *FirstWarning(View)), View.Band == EAquariaWaterBand::Caution && View.Warnings.Num() == 1
		&& View.Warnings[0].ToString() == TEXT("The lights are on 12 hours a day: long days feed algae more than plants need. Set the timer to 8 to 10 hours.")
		&& View.Lights[0].Band == EAquariaWaterBand::Caution);
	State.OnHour = 22.0;
	State.OffHour = 6.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A day over midnight (%s; %s)"), *View.LightDay.ToString(), *View.Lights[0].Status.ToString()), View.Warnings.IsEmpty()
		&& View.LightDay.ToString() == TEXT("Lights: on 8 hours a day (22:00 to 06:00).") && View.Lights[0].Status.ToString() == TEXT("Dark until 22:00 (its timer)."));
	State.OnHour = 0.0;
	State.OffHour = 24.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Lit all day (%s)"), *View.LightDay.ToString()), View.LightDay.ToString() == TEXT("Lights: on 24 hours a day.")
		&& Contains(View.Lights[0].Status, TEXT("Lit day and night")) && View.Warnings.Num() == 1 && Contains(View.Warnings[0], TEXT("The lights are on 24 hours a day"))
		&& View.Lights[0].Timer.ToString() == TEXT("Timer: on all day (24 hours)."));
	TestTrue(TEXT("A timer's hours: 24:00 and 00:00 are the same hour, so 24 to 0 is never; 24 to 2 is two hours"),
		AquariaEquipmentView::GetTimerHours(24.0, 0.0) == 0.0 && AquariaEquipmentView::GetTimerHours(24.0, 2.0) == 2.0 && AquariaEquipmentView::GetTimerHours(0.0, 24.0) == 24.0
		&& AquariaEquipmentView::GetTimerHours(22.0, 6.0) == 8.0 && AquariaEquipmentView::GetTimerHours(12.0, 12.0) == 0.0);
	State.OnHour = 10.0;
	State.OffHour = 10.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("On and off at the same hour: never lit, and a warning (%s)"), *FirstWarning(View)), View.Warnings.Num() == 1
		&& View.Warnings[0].ToString() == TEXT("Test light 1's timer switches it on and off at the same hour, so it never lights the tank. Move the off time later.")
		&& Contains(View.Lights[0].Status, TEXT("Never lit")) && View.LightDay.ToString() == TEXT("Lights: dark all day, so plants cannot grow."));
	State.OffHour = 20.0;

	// Switched off.
	State.bPowered = false;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A light switched off is a warning (%s)"), *FirstWarning(View)), View.Warnings.Num() == 1
		&& View.Warnings[0].ToString() == TEXT("Test light 1 is switched off: without its light plants stop growing.")
		&& Contains(View.Lights[0].Status, TEXT("Switched off")) && View.Lights[0].Power.ToString() == TEXT("Off · 0.00 kWh used") && View.Lights[0].Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("...and a swap says it stays off, as the swap keeps the switch"), View.Lights[0].Swaps.Num() == 2
		&& Contains(View.Lights[0].Swaps[0].Consequence, TEXT("It keeps the timer and, like the light it replaces, stays switched off until you switch it on.")));
	State.bPowered = true;

	// A light that does not fit is offered disabled, saying why; without a catalog nothing is
	// offered, and without a definition the card is named from the model id.
	Input.LightFitProblems.Add(TEXT("light.test_high"), FText::FromString(TEXT("Too long for this tank.")));
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("A light that does not fit is shown disabled"), View.Lights[0].Swaps.Num() == 2 && !View.Lights[0].Swaps[1].bFits
		&& View.Lights[0].Swaps[1].Consequence.ToString() == TEXT("Too long for this tank.") && View.Lights[0].Swaps[0].bFits);
	Input.LightFitProblems.Reset();
	{
		FAquariaEquipmentViewInput Bare = Input;
		Bare.Catalog = nullptr;
		Bare.LightModels.Reset();
		Bare.AirPumpModels.Reset();
		const FAquariaEquipmentView Uncatalogued = AquariaEquipmentView::Build(Bare);
		TestTrue(FString::Printf(TEXT("Without a catalog or definitions: no swaps, names from the ids (%s, %s)"), *Uncatalogued.Lights[0].Title.ToString(), *Uncatalogued.AirPumps[0].Title.ToString()),
			Uncatalogued.Lights[0].Swaps.IsEmpty() && Uncatalogued.AirPumps[0].Swaps.IsEmpty() && Uncatalogued.Lights[0].Title.ToString() == TEXT("Test planted")
			&& Uncatalogued.AirPumps[0].Title.ToString() == TEXT("Test medium") && Uncatalogued.Lights[0].Notes.IsEmpty());
	}

	// The air pump's modes. At 09:00 the lights are off: at night it runs; all the time it runs.
	FAquariaAirPumpState& AirState = Tank.AirPumps[0];
	AirState.Mode = EAquariaAirPumpMode::LightsOff;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Set to run at night, it runs while the lights are off (%s)"), *View.AirPumps[0].Status.ToString()), View.Warnings.IsEmpty()
		&& View.AirPumps[0].Status.ToString() == TEXT("Running: bubbles stir the surface.") && Contains(View.AirPumps[0].ModeText, TEXT("Set to run while the lights are off"))
		&& Contains(View.AirPumps[0].Swaps[0].Consequence, TEXT("It keeps the setting (At night).")));
	Tank.SimTimeSeconds = 3.0 * AquariaUnits::SecondsPerHour;
	TestEqual(TEXT("...and rests while they are on"), AquariaEquipmentView::Build(Input).AirPumps[0].Status.ToString(), FString(TEXT("Resting until the lights go off.")));
	AirState.Mode = EAquariaAirPumpMode::Always;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("Set to run all the time, it runs by day too; without plants that needs no warning"), View.Warnings.IsEmpty()
		&& View.AirPumps[0].Status.ToString() == TEXT("Running: bubbles stir the surface.") && Contains(View.AirPumps[0].ModeText, TEXT("by day it drives out the CO2 plants use")));
	Tank.Plants.AddDefaulted();
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("With plants, bubbles by day are a caution on the card, not a warning: a tank may need the oxygen (%s)"), *View.AirPumps[0].ModeText.ToString()),
		View.Warnings.IsEmpty() && View.AirPumps[0].Band == EAquariaWaterBand::Caution
		&& Contains(View.AirPumps[0].ModeText, TEXT("With plants in the tank, run it at night unless the fish need the oxygen by day.")));
	AirState.AirflowLph = 0.0;
	TestEqual(TEXT("A pump that pushes no air says so"), AquariaEquipmentView::Build(Input).AirPumps[0].Status.ToString(), FString(TEXT("It pushes no air, so it does nothing.")));
	AirState.AirflowLph = 150.0;
	Tank.Lights[0].bPowered = false;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("In a dark tank, running all the time costs the plants nothing by day"), View.AirPumps[0].Band == EAquariaWaterBand::Safe
		&& !Contains(View.AirPumps[0].ModeText, TEXT("With plants in the tank")));
	Tank.Lights[0].bPowered = true;
	AirState.Mode = EAquariaAirPumpMode::Off;
	Tank.SimTimeSeconds = 0.0;

	// An aquascape item against the air stone (an older save's, given the air pump on load).
	Input.ItemsCrowdingAirStone = { FText::FromString(TEXT("Test stone")) };
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("An item against the air stone is a warning (%s)"), *FirstWarning(View)), View.Warnings.Num() == 1
		&& View.Warnings[0].ToString() == TEXT("Test stone stands against the air stone: move it at least 1 cm away, so the bubbles rise freely.")
		&& View.AirPumps[0].Band == EAquariaWaterBand::Caution);
	Input.ItemsCrowdingAirStone.Reset();

	// No light: plants cannot grow.
	Tank.Lights.Reset();
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A tank with plants and no light (%s)"), *FirstWarning(View)), View.Lights.IsEmpty() && View.NoLights.ToString() == TEXT("No light: plants and algae cannot grow.")
		&& View.Warnings.Num() == 1 && View.Warnings[0].ToString() == TEXT("The tank has no light, so its plants cannot grow."));
	Tank.Plants.Reset();
	TestTrue(TEXT("...without plants it needs no warning"), AquariaEquipmentView::Build(Input).Warnings.IsEmpty());

	// The timer's steps wrap round the clock; the mode buttons' labels.
	TestEqual(TEXT("23:00 plus an hour is 00:00"), AquariaEquipmentView::MoveTimerHour(23.0, 1.0), 0.0);
	TestEqual(TEXT("00:00 less an hour is 23:00"), AquariaEquipmentView::MoveTimerHour(0.0, -1.0), 23.0);
	TestEqual(TEXT("24:00 plus an hour is 01:00"), AquariaEquipmentView::MoveTimerHour(24.0, 1.0), 1.0);
	TestEqual(TEXT("A half hour stays a half hour"), AquariaEquipmentView::MoveTimerHour(10.5, 1.0), 11.5);
	TestEqual(TEXT("An invalid hour counts as 00:00"), AquariaEquipmentView::MoveTimerHour(std::numeric_limits<double>::quiet_NaN(), 1.0), 1.0);
	TestTrue(TEXT("The modes' labels"), AquariaEquipmentView::AirPumpModeLabel(EAquariaAirPumpMode::Off).ToString() == TEXT("Off")
		&& AquariaEquipmentView::AirPumpModeLabel(EAquariaAirPumpMode::Always).ToString() == TEXT("Always") && AquariaEquipmentView::AirPumpModeLabel(EAquariaAirPumpMode::LightsOff).ToString() == TEXT("At night"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentFeederViewTest, "Aquaria.UI.Panels.EquipmentViewFeeder", AquariaTest::Flags)

bool FAquariaEquipmentFeederViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const AquariaTest::FTestEquipment Equipment;
	auto Warnings = [](const FAquariaEquipmentView& View) { return FText::Join(FText::FromString(TEXT(" | ")), View.Warnings).ToString(); };

	// The helpers: moving, removing and adding feeding times, stepping the portion, the texts.
	using namespace AquariaEquipmentView;
	TestTrue(TEXT("A feeding an hour earlier"), MoveFeedingHour({ 11.0, 18.0 }, 0, -1.0, 4) == TArray<double>({ 10.0, 18.0 }));
	TestTrue(TEXT("...or later"), MoveFeedingHour({ 11.0, 18.0 }, 1, 1.0, 4) == TArray<double>({ 11.0, 19.0 }));
	TestTrue(TEXT("...wraps around midnight, sorted again"), MoveFeedingHour({ 0.5, 12.0 }, 0, -1.0, 4) == TArray<double>({ 12.0, 23.5 }));
	TestTrue(TEXT("Onto another feeding is refused"), MoveFeedingHour({ 11.0, 12.0 }, 0, 1.0, 4).IsEmpty());
	TestTrue(TEXT("...as is an index off the list"), MoveFeedingHour({ 11.0, 18.0 }, 2, 1.0, 4).IsEmpty());
	TestTrue(TEXT("...or more feedings than the model gives"), MoveFeedingHour({ 8.0, 12.0, 18.0 }, 0, 1.0, 2).IsEmpty());
	TestTrue(TEXT("Removing a feeding"), RemoveFeedingHour({ 11.0, 18.0 }, 0) == TArray<double>({ 18.0 }) && RemoveFeedingHour({ 11.0, 18.0 }, 5) == TArray<double>({ 11.0, 18.0 }));
	double Hour = -1.0;
	TestTrue(TEXT("With no feeding set, one is added at 11:00"), FindFeedingToAdd({}, 4, Hour) && Hour == 11.0);
	TestTrue(TEXT("...otherwise at the whole hour farthest from the others (the earliest of equals: 08:00, 3 h from 11:00)"), FindFeedingToAdd({ 11.0, 18.0 }, 4, Hour) && Hour == 8.0);
	TestFalse(TEXT("None beyond what the model gives"), FindFeedingToAdd({ 11.0, 18.0 }, 2, Hour));
	TestFalse(TEXT("...nor when no whole hour from 08:00 to 21:00 stands 1 h from the others"),
		FindFeedingToAdd({ 7.5, 9.0, 10.5, 12.0, 13.5, 15.0, 16.5, 18.0, 19.5, 21.0 }, 12, Hour));
	TestTrue(TEXT("A portion steps by 50 mg"), StepPortion(300.0, 1, 50.0, 600.0) == 350.0 && StepPortion(300.0, -1, 50.0, 600.0) == 250.0);
	TestTrue(TEXT("...from between steps, to the next step first"), StepPortion(55.0, 1, 50.0, 600.0) == 100.0 && StepPortion(580.0, 1, 50.0, 600.0) == 600.0
		&& StepPortion(80.0, -1, 50.0, 600.0) == 50.0);
	TestTrue(TEXT("...within the model's range"), StepPortion(600.0, 1, 50.0, 600.0) == 600.0 && StepPortion(50.0, -1, 50.0, 600.0) == 50.0 && StepPortion(120.0, -1, 100.0, 600.0) == 100.0);
	TestTrue(TEXT("Food in mg below a gram, in g from one"), FoodText(300.0).ToString() == TEXT("300 mg") && FoodText(8400.0).ToString() == TEXT("8.4 g")
		&& FoodText(999.6).ToString() == TEXT("1 g") && FoodText(-5.0).ToString() == TEXT("0 mg"));
	TestTrue(TEXT("Feeding times for a sentence"), FeedingTimesText({}).IsEmpty() && FeedingTimesText({ 11.0 }).ToString() == TEXT("11:00")
		&& FeedingTimesText({ 8.0, 12.5, 18.0 }).ToString() == TEXT("08:00, 12:30 and 18:00"));

	// A clean 200 L tank at 09:00 with two fish of 12.5 g (they eat 2% of their mass a day: 500 mg)
	// and the compact test feeder, on, 200 mg at 11:00 and 18:00 (400 mg a day).
	FAquariaTankState Tank = MakeCleanTank(*Model);
	FAquariaTankSimulator::AddFish(Tank, FGuid(9, 0, 0, 1), TEXT("species.test_large"), 12.5, 0.2);
	FAquariaTankSimulator::AddFish(Tank, FGuid(9, 0, 0, 2), TEXT("species.test_large"), 12.5, 0.2);
	const FGuid FeederId(7, 7, 7, 3);
	FAquariaTankSimulator::InstallFeeder(Tank, Equipment.CompactFeeder->Spec, FeederId, { 11.0, 18.0 }, 200.0, true);
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.FeederModels = { Equipment.CompactFeeder.Get() };

	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("A feeder that feeds what the fish eat needs no attention (%s)"), *Warnings(View)), View.Band == EAquariaWaterBand::Safe && View.Warnings.IsEmpty());
	if (!TestEqual(TEXT("One feeder card"), View.Feeders.Num(), 1))
	{
		return false;
	}
	{
		const FAquariaFeederView& Card = View.Feeders[0];
		TestTrue(TEXT("The card is found by the feeder's id"), View.FindFeeder(FeederId) == &View.Feeders[0] && Card.ModelId == FName(TEXT("feeder.test_compact")));
		TestEqual(TEXT("It is named by its definition"), Card.Title.ToString(), FString(TEXT("Test feeder 10 g")));
		TestEqual(TEXT("Its next feeding"), Card.Status.ToString(), FString(TEXT("Next feeding at 11:00: 200 mg.")));
		TestEqual(TEXT("Its times"), Card.Schedule.ToString(), FString(TEXT("Feeds at 11:00 and 18:00: 2 of at most 4 feedings a day.")));
		TestTrue(TEXT("...each movable an hour either way"), Card.Times.Num() == 2 && Card.Times[0].Time.ToString() == TEXT("11:00") && Card.Times[0].Hour == 11.0
			&& Card.Times[0].bCanMoveEarlier && Card.Times[0].bCanMoveLater && Card.Times[1].bCanMoveEarlier && Card.Times[1].bCanMoveLater);
		TestTrue(TEXT("A feeding can be added at 08:00"), Card.bCanAddFeeding && Card.AddHour == 8.0);
		TestEqual(TEXT("Its portion against what the fish eat"), Card.Portion.ToString(), FString(TEXT("200 mg a feeding, 400 mg a day: about 80% of what the fish eat in a day (500 mg).")));
		TestTrue(TEXT("...a step either way"), Card.PortionMg == 200.0 && Card.RaisedPortionMg == 250.0 && Card.LoweredPortionMg == 150.0 && Card.bCanRaisePortion && Card.bCanLowerPortion);
		TestEqual(TEXT("Its hopper, in days"), Card.Hopper.ToString(), FString(TEXT("Hopper: 10 g of 10 g, about 25 days at this schedule.")));
		TestTrue(TEXT("...full, so not refilled"), Card.HopperFill == 1.0 && !Card.bCanRefill);
		TestEqual(TEXT("Its record"), Card.Record.ToString(), FString(TEXT("Given 0 feedings (0 mg).")));
		TestTrue(TEXT("...switched on, safe, with its notes"), Card.bPowered && Card.Band == EAquariaWaterBand::Safe && Contains(Card.Notes, TEXT("Test notes")));
		if (TestEqual(TEXT("The other feeder is offered"), Card.Swaps.Num(), 1))
		{
			TestTrue(FString::Printf(TEXT("...with what it holds and gives, and what it keeps (%s)"), *Card.Swaps[0].Consequence.ToString()), Card.Swaps[0].bFits
				&& Card.Swaps[0].ModelId == FName(TEXT("feeder.test_large")) && Card.Swaps[0].Label.ToString() == TEXT("Swap for: Test feeder 30 g")
				&& Card.Swaps[0].Consequence.ToString() == TEXT("Holds 30 g; 100 mg to 1.5 g a feeding, up to 6 feedings a day. It comes full. It keeps the feeding times."));
		}
	}

	// After the morning feeding the next is in the evening; after the evening one, tomorrow morning.
	Tank.SimTimeSeconds = 3.0 * AquariaUnits::SecondsPerHour;
	TestEqual(TEXT("At 12:00 the next is at 18:00"), AquariaEquipmentView::Build(Input).Feeders[0].Status.ToString(), FString(TEXT("Next feeding at 18:00: 200 mg.")));
	Tank.SimTimeSeconds = 11.0 * AquariaUnits::SecondsPerHour;
	TestEqual(TEXT("At 20:00 it is 11:00 tomorrow"), AquariaEquipmentView::Build(Input).Feeders[0].Status.ToString(), FString(TEXT("Next feeding at 11:00: 200 mg.")));
	Tank.SimTimeSeconds = 0.0;

	// Overfeeding: 600 mg twice a day is more than 1.25 x what the fish eat.
	FAquariaFeederState& Feeder = Tank.Feeders[0];
	Feeder.PortionMg = 600.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Overfeeding is a warning (%s)"), *Warnings(View)), View.Band == EAquariaWaterBand::Caution && View.Warnings.Num() == 1
		&& View.Warnings[0].ToString() == TEXT("Test feeder 10 g drops 1.2 g a day, more than the fish eat (500 mg): what they leave rots in the water. Lower its portion or remove a feeding.")
		&& View.Feeders[0].Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("...at the most it gives, only lower"), !View.Feeders[0].bCanRaisePortion && View.Feeders[0].bCanLowerPortion && View.Feeders[0].LoweredPortionMg == 550.0);
	Feeder.PortionMg = 300.0;
	TestTrue(TEXT("600 mg a day (120% of the ration) is not yet overfeeding"), AquariaEquipmentView::Build(Input).Warnings.IsEmpty());

	// The hopper: under a day left, the last of it, empty.
	Feeder.PortionMg = 200.0;
	Feeder.FoodInHopperMg = 300.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Under a day of food is a warning (%s)"), *Warnings(View)), View.Warnings.Num() == 1
		&& View.Warnings[0].ToString() == TEXT("Test feeder 10 g's hopper holds less than a day of food: refill it.") && View.Feeders[0].Band == EAquariaWaterBand::Caution);
	TestEqual(TEXT("...and counted in feedings"), View.Feeders[0].Hopper.ToString(), FString(TEXT("Hopper: 300 mg of 10 g, about 2 feedings at this schedule.")));
	TestTrue(TEXT("...refillable"), View.Feeders[0].bCanRefill && FMath::IsNearlyEqual(View.Feeders[0].HopperFill, 0.03, 1e-9));
	Feeder.FoodInHopperMg = 1000.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Under three days left is low on the card, but not a warning (%s)"), *Warnings(View)), View.Warnings.IsEmpty()
		&& View.Feeders[0].Band == EAquariaWaterBand::Caution && View.Feeders[0].Hopper.ToString() == TEXT("Hopper: 1 g of 10 g, about 2 days at this schedule."));
	Feeder.FoodInHopperMg = 150.0;
	TestEqual(TEXT("Less than a portion left: the next feeding is short"), AquariaEquipmentView::Build(Input).Feeders[0].Status.ToString(),
		FString(TEXT("Next feeding at 11:00: only 150 mg left in the hopper.")));
	Feeder.FoodInHopperMg = 0.0;
	Feeder.FeedingsGiven = 3;
	Feeder.FoodDispensedMg = 600.0;
	Feeder.FeedingsMissed = 2;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("An empty hopper is a warning (%s)"), *Warnings(View)), View.Warnings.Num() == 1
		&& View.Warnings[0].ToString() == TEXT("Test feeder 10 g's hopper is empty: it misses its feedings. Refill it."));
	TestEqual(TEXT("...the card says it misses its feedings"), View.Feeders[0].Status.ToString(), FString(TEXT("Hopper empty: it misses its feedings until you refill it.")));
	TestEqual(TEXT("...and its record counts them"), View.Feeders[0].Record.ToString(), FString(TEXT("Given 3 feedings (600 mg); missed 2.")));

	// Switched off, it neither feeds nor warns.
	Feeder.bPowered = false;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Switched off, an empty feeder needs no attention (%s)"), *Warnings(View)), View.Warnings.IsEmpty()
		&& View.Feeders[0].Status.ToString() == TEXT("Switched off: it does not feed.") && !View.Feeders[0].bPowered && View.Feeders[0].Band == EAquariaWaterBand::Safe);
	Feeder.bPowered = true;
	Feeder.FoodInHopperMg = Feeder.HopperCapacityMg;

	// No feeding times.
	Feeder.FeedingHours.Reset();
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("Without times it says so, and offers one at 11:00"), View.Feeders[0].Status.ToString() == TEXT("No feeding times set: it does not feed.")
		&& View.Feeders[0].Schedule.ToString() == TEXT("No feeding times set (it gives up to 4 a day).") && View.Feeders[0].bCanAddFeeding && View.Feeders[0].AddHour == 11.0);
	TestEqual(TEXT("...and its portion alone"), View.Feeders[0].Portion.ToString(), FString(TEXT("200 mg a feeding.")));
	TestTrue(TEXT("...needing no attention"), View.Warnings.IsEmpty());

	// Four times a day, the most it gives: none can be added; times 1 h apart cannot move together.
	Feeder.FeedingHours = { 8.0, 9.0, 13.0, 18.0 };
	View = AquariaEquipmentView::Build(Input);
	TestFalse(TEXT("At four a day no feeding can be added"), View.Feeders[0].bCanAddFeeding);
	TestTrue(TEXT("08:00 can go earlier but not later onto 09:00"), View.Feeders[0].Times[0].bCanMoveEarlier && !View.Feeders[0].Times[0].bCanMoveLater);

	// No fish to eat it.
	FAquariaTankState Empty = Tank;
	Empty.Fish.Reset();
	Empty.Feeders[0].FeedingHours = { 11.0, 18.0 };
	Input.Tank = &Empty;
	TestEqual(TEXT("With no fish its food is all left over, feeding the filter's bacteria (M33)"), AquariaEquipmentView::Build(Input).Feeders[0].Portion.ToString(),
		FString(TEXT("200 mg a feeding, 400 mg a day, and there are no fish to eat it: it rots to ammonia, which grows the filter's bacteria while the tank cycles (about 60 mg a day is enough).")));
	Input.Tank = &Tank;

	// Swaps: one that does not fit, and one that gives fewer feedings and smaller portions.
	const TStrongObjectPtr<UAquariaFeederDefinition> Twice = AquariaTest::MakeFeeder(TEXT("feeder.test_twice"), 5000.0, 20.0, 400.0, 2, 100.0, 4.0, 6.0, 300.0, 900.0);
	Equipment.Catalog->Equipment.Add(Twice.Get());
	Input.FeederFitProblems.Add(TEXT("feeder.test_large"), FText::FromString(TEXT("It would be within 1 cm of the light bar.")));
	Feeder.FeedingHours = { 8.0, 12.0, 16.0, 20.0 };
	Feeder.PortionMg = 600.0;
	View = AquariaEquipmentView::Build(Input);
	if (TestEqual(TEXT("Both other feeders are offered"), View.Feeders[0].Swaps.Num(), 2))
	{
		const FAquariaEquipmentSwapView& Large = View.Feeders[0].Swaps[0];
		const FAquariaEquipmentSwapView& Small = View.Feeders[0].Swaps[1];
		TestTrue(TEXT("One that does not fit is greyed out, saying why"), !Large.bFits && Large.Consequence.ToString() == TEXT("It would be within 1 cm of the light bar."));
		TestTrue(FString::Printf(TEXT("One that gives less says what it keeps (%s)"), *Small.Consequence.ToString()), Small.bFits
			&& Small.Consequence.ToString() == TEXT("Holds 5 g; 20 mg to 400 mg a feeding, up to 2 feedings a day. It comes full. It keeps only the feedings at 08:00 and 12:00.")
			TEXT(" Its portion becomes 400 mg (this one: 600 mg). It is made for tanks of 300 to 900 L; this one holds 200 L."));
	}
	Equipment.Catalog->Equipment.Remove(Twice.Get());
	Input.FeederFitProblems.Reset();
	Feeder.FeedingHours = { 11.0, 18.0 };
	Feeder.PortionMg = 200.0;

	// The water panel's "feed less" names the feeder while it feeds, and says to switch it off when
	// feeding should stop.
	const FAquariaWaterGuidance Guidance;
	FAquariaWaterViewInput WaterInput;
	WaterInput.Tank = &Tank;
	WaterInput.Tuning = &Tuning;
	WaterInput.Guidance = &Guidance;
	auto AmmoniaAction = [&](double Reading)
	{
		SetReadings(Tank, Reading, 0.0, 10.0);
		const FAquariaWaterView Water = AquariaWaterView::Build(WaterInput);
		const FAquariaWaterParameterView* Ammonia = Water.Find(EAquariaWaterReading::Ammonia);
		return Ammonia ? Ammonia->Action.ToString() : FString();
	};
	FString Action = AmmoniaAction(0.5);
	TestEqual(TEXT("Ammonia: feed less, and the feeder's portion is how"), Action,
		FString(TEXT("Feed less and change about 25% of the water. The automatic feeder drops 400 mg a day: lower its portion or remove a feeding (Equipment panel).")));
	Action = AmmoniaAction(1.2);
	TestEqual(TEXT("Dangerous ammonia: skip feeding, and switch the feeder off"), Action,
		FString(TEXT("Change half of the water now and skip feeding until ammonia falls. Switch the automatic feeder off meanwhile (Equipment panel): it keeps feeding otherwise.")));
	Feeder.bPowered = false;
	TestEqual(TEXT("A feeder switched off is not named"), AmmoniaAction(0.5), FString(TEXT("Feed less and change about 25% of the water.")));
	Feeder.bPowered = true;
	Feeder.FoodInHopperMg = 0.0;
	TestEqual(TEXT("...nor one with nothing to drop"), AmmoniaAction(0.5), FString(TEXT("Feed less and change about 25% of the water.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWaterViewTest, "Aquaria.UI.Panels.WaterView", AquariaTest::Flags)

bool FAquariaWaterViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;

	FAquariaWaterViewInput Input;
	FAquariaWaterView View = AquariaWaterView::Build(Input);
	TestFalse(TEXT("Without a tank there is no water to show"), View.bHasTank);
	TestTrue(TEXT("...and the panel says so"), Contains(View.Summary, TEXT("No running aquarium")));

	FAquariaTankState Tank = MakeCleanTank(*Model);
	SetReadings(Tank, 0.0, 0.0, 10.0);
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Guidance = &Guidance;
	View = AquariaWaterView::Build(Input);
	TestTrue(TEXT("A tank is shown"), View.bHasTank);
	TestEqual(TEXT("Seven chemistry readings"), View.Parameters.Num(), 7);
	TestTrue(TEXT("...KH right after pH"), View.Parameters.Num() == 7 && View.Parameters[1].Reading == EAquariaWaterReading::Ph && View.Parameters[2].Reading == EAquariaWaterReading::Kh);
	TestTrue(TEXT("Clean water is good"), View.Overall == EAquariaWaterBand::Safe);
	TestTrue(TEXT("...with nothing to do"), View.NextAction.IsEmpty());
	TestTrue(TEXT("The label names the verdict in words"), Contains(View.OverallLabel, TEXT("Good")));
	if (const FAquariaWaterParameterView* Nitrate = View.Find(EAquariaWaterReading::Nitrate))
	{
		TestEqual(TEXT("Nitrate in test-kit units"), Nitrate->Value.ToString(), FString(TEXT("10.0 mg/L")));
		TestTrue(TEXT("Nitrate is not removed by the filter, and the panel says so"), Contains(Nitrate->Explanation, TEXT("does not remove it; water changes do")));
	}
	if (const FAquariaWaterParameterView* Temperature = View.Find(EAquariaWaterReading::Temperature))
	{
		TestTrue(TEXT("Without fish the general range is the target"), Contains(Temperature->Target, TEXT("General range 22-28")));
	}
	TestTrue(TEXT("Clarity is shown apart, with a note that it is not water quality"), View.Find(EAquariaWaterReading::Clarity) != nullptr && Contains(View.ClarityNote, TEXT("not water quality")));

	// Toxic ammonia with young bacteria (M33: they convert 16.2 and 8.1 mg N a day of the 20 each
	// group needs to count as cycled): danger, with the cause and the action.
	SetReadings(Tank, 1.2, 0.3, 10.0);
	FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.12, 0.06);
	View = AquariaWaterView::Build(Input);
	// With no fish in, the tank is cycling: no water change, which would take the bacteria's food.
	TestTrue(TEXT("An empty tank cycling needs no water change"), Contains(View.NextAction, TEXT("no water change is needed"))
		&& Contains(View.NextAction, TEXT("Add fish once ammonia and nitrite read safe")));
	{
		FAquariaTankState Soft = Tank;
		AquariaCarbonate::SetKhAndPh(Soft.Water, 0.4, 6.8);
		Input.Tank = &Soft;
		const FAquariaWaterView Cycling = AquariaWaterView::Build(Input);
		const FAquariaWaterParameterView* Kh = Cycling.Find(EAquariaWaterReading::Kh);
		TestTrue(TEXT("...and low KH while it cycles calls for buffer, not a water change"), Kh && Contains(Kh->Action, TEXT("Add buffer: while the tank cycles")));
		Input.Tank = &Tank;
	}
	{
		// ...but only while its filter can cycle: stopped, the ammonia would never fall.
		FAquariaTankState Stopped = Tank;
		Stopped.Filters[0].bPowered = false;
		Stopped.Filters[0].CurrentFlowLph = 0.0;
		Input.Tank = &Stopped;
		const FAquariaWaterView StoppedView = AquariaWaterView::Build(Input);
		TestTrue(FString::Printf(TEXT("An empty tank whose filter is stopped is not told to wait (%s)"), *StoppedView.NextAction.ToString()),
			!Contains(StoppedView.NextAction, TEXT("no water change is needed")) && Contains(StoppedView.NextAction, TEXT("Change half of the water")));
		Input.Tank = &Tank;
	}
	// A fish of 20 g: its waste asks the full 20 mg N a day of each group (a lighter load asks less).
	FAquariaTankSimulator::AddFish(Tank, FGuid(7, 0, 0, 1), TEXT("species.tetra"), 20.0, 0.2);
	View = AquariaWaterView::Build(Input);
	TestTrue(TEXT("Ammonia at 1.2 mg/L makes the water dangerous"), View.Overall == EAquariaWaterBand::Danger);
	TestTrue(TEXT("The summary names ammonia"), Contains(View.Summary, TEXT("Ammonia")));
	TestFalse(TEXT("...and not nitrite, which is only a caution"), Contains(View.Summary, TEXT("Nitrite")));
	TestTrue(TEXT("The next action is ammonia's danger action"), Contains(View.NextAction, TEXT("Change half of the water")));
	if (const FAquariaWaterParameterView* Ammonia = View.Find(EAquariaWaterReading::Ammonia))
	{
		TestEqual(TEXT("Ammonia shown with two decimals"), Ammonia->Value.ToString(), FString(TEXT("1.20 mg/L")));
		TestTrue(TEXT("The cause names the young bacteria and how far they have grown"), Contains(Ammonia->Explanation, TEXT("ammonia-converting bacteria are still establishing (81% of the way to cycled)")));
	}
	if (const FAquariaWaterParameterView* Nitrite = View.Find(EAquariaWaterReading::Nitrite))
	{
		TestTrue(TEXT("Nitrite at 0.3 mg/L is a caution"), Nitrite->Band == EAquariaWaterBand::Caution);
		TestTrue(TEXT("Its action protects the biological media"), Contains(Nitrite->Action, TEXT("leave the biological media alone")));
	}
	// Grown bacteria with ammonia up: catching up with more waste than they had.
	FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.9, 0.9);
	View = AquariaWaterView::Build(Input);
	if (const FAquariaWaterParameterView* Ammonia = View.Find(EAquariaWaterReading::Ammonia))
	{
		TestTrue(FString::Printf(TEXT("Grown bacteria with ammonia up are catching up (%s)"), *Ammonia->Explanation.ToString()),
			Contains(Ammonia->Explanation, TEXT("ammonia-converting bacteria have grown, but are catching up")) && !Contains(Ammonia->Explanation, TEXT("establishing")));
	}
	Tank.Fish.Reset();

	// No filter: the explanation says nothing converts the ammonia.
	FAquariaTankState Bare = Tank;
	Bare.Filters.Reset();
	Input.Tank = &Bare;
	View = AquariaWaterView::Build(Input);
	if (const FAquariaWaterParameterView* Ammonia = View.Find(EAquariaWaterReading::Ammonia))
	{
		TestTrue(TEXT("Without a filter, nothing converts ammonia"), Contains(Ammonia->Explanation, TEXT("No filter is installed")));
	}
	if (const FAquariaWaterParameterView* Oxygen = View.Find(EAquariaWaterReading::Oxygen))
	{
		TestTrue(TEXT("Without flow, the surface barely moves"), Contains(Oxygen->Explanation, TEXT("no filter flow")));
	}

	// Cloudy but clean: clarity is a caution, the water verdict stays good.
	Input.Tank = &Tank;
	SetReadings(Tank, 0.0, 0.0, 10.0);
	FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.9, 0.9);
	Tank.Water.SuspendedInertMg = 20.0 * Tank.Water.VolumeL;
	View = AquariaWaterView::Build(Input);
	TestTrue(TEXT("Cloudy water is a clarity caution"), View.Clarity.Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("...but the water quality stays good"), View.Overall == EAquariaWaterBand::Safe);
	TestTrue(TEXT("...and the next action addresses the cloudiness"), Contains(View.NextAction, TEXT("mechanical media")));
	Tank.Water.SuspendedInertMg = 0.0;

	// Species set the temperature target.
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->Sim.TemperatureC = FAquariaToleranceRange(22.0, 26.0, 24.0);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Discus = AquariaTest::MakeSpecies(TEXT("species.discus"), 15.0, 80.0, 0.3, 0.8);
	Discus->CommonName = FText::FromString(TEXT("Discus"));
	Discus->Sim.TemperatureC = FAquariaToleranceRange(28.0, 31.0, 29.5);
	Input.Species = { Tetra.Get(), nullptr, Tetra.Get() };
	View = AquariaWaterView::Build(Input);
	if (const FAquariaWaterParameterView* Temperature = View.Find(EAquariaWaterReading::Temperature))
	{
		TestEqual(TEXT("One species: its range, named (duplicates and nulls ignored)"), Temperature->Target.ToString(), FString(TEXT("Target 22-26 °C (Tetra)")));
		TestTrue(TEXT("25 °C suits it"), Temperature->Band == EAquariaWaterBand::Safe);
	}
	Input.Species = { Tetra.Get(), Discus.Get() };
	View = AquariaWaterView::Build(Input);
	if (const FAquariaWaterParameterView* Temperature = View.Find(EAquariaWaterReading::Temperature))
	{
		TestTrue(TEXT("Disjoint ranges are named per species"), Contains(Temperature->Target, TEXT("No value suits every species: Tetra 22-26 °C, Discus 28-31 °C")));
		TestTrue(TEXT("25 °C is 3 °C too cold for discus: danger"), Temperature->Band == EAquariaWaterBand::Danger);
		TestTrue(TEXT("...with an action"), !Temperature->Action.IsEmpty());
	}

	// pH and KH (M10): the pH follows the KH and the CO2; low KH is a warning before the pH falls.
	Input.Species.Reset();
	if (const FAquariaWaterParameterView* Kh = View.Find(EAquariaWaterReading::Kh))
	{
		TestTrue(TEXT("The KH has a reading in dKH"), Kh->Value.ToString() == TEXT("2.00 dKH") && Kh->Band == EAquariaWaterBand::Safe && Kh->Action.IsEmpty());
		TestTrue(TEXT("...a target"), Contains(Kh->Target, TEXT("Keep above 0.5 dKH")));
		TestTrue(TEXT("...and says what uses it up and what brings it back"), Contains(Kh->Explanation, TEXT("bacteria make acid")) && Contains(Kh->Explanation, TEXT("Water changes bring it back")));
	}
	if (const FAquariaWaterParameterView* Ph = View.Find(EAquariaWaterReading::Ph))
	{
		TestTrue(TEXT("The pH explanation names the KH and the CO2, with its value"), Contains(Ph->Explanation, TEXT("follows the KH"))
			&& Contains(Ph->Explanation, *FString::Printf(TEXT("now %.1f mg/L"), AquariaCarbonate::GetFreeCarbonDioxideMgPerL(Tank.Water))));
		TestTrue(TEXT("...and, without plants, no day and night swing"), Contains(Ph->Explanation, TEXT("surface movement")) && !Contains(Ph->Explanation, TEXT("night")));
	}
	{
		FAquariaTankState Soft = Tank;
		AquariaCarbonate::SetKhAndPh(Soft.Water, 0.4, 6.8);
		Input.Tank = &Soft;
		View = AquariaWaterView::Build(Input);
		const FAquariaWaterParameterView* Kh = View.Find(EAquariaWaterReading::Kh);
		TestTrue(TEXT("0.4 dKH is a caution, with water change and buffer as the action"), Kh && Kh->Band == EAquariaWaterBand::Caution && Contains(Kh->Action, TEXT("add buffer")));
		TestTrue(TEXT("...and is the verdict's next action"), View.Overall == EAquariaWaterBand::Caution && Contains(View.Summary, TEXT("KH")) && Contains(View.NextAction, TEXT("add buffer")));
		Soft.Water.AlkalinityMgCaCO3 = -0.05 * AquariaUnits::MgCaCO3PerLPerDkh * Soft.Water.VolumeL;
		View = AquariaWaterView::Build(Input);
		TestEqual(TEXT("Acid water's slightly negative alkalinity reads 0, as on a test kit"), View.Find(EAquariaWaterReading::Kh)->Value.ToString(), FString(TEXT("0.00 dKH")));
		AquariaCarbonate::SetKhAndPh(Soft.Water, 0.2, 5.8);
		View = AquariaWaterView::Build(Input);
		const FAquariaWaterParameterView* Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("KH used up and the pH crashed: both danger"), View.Overall == EAquariaWaterBand::Danger && Ph && Ph->Band == EAquariaWaterBand::Danger
			&& View.Find(EAquariaWaterReading::Kh)->Band == EAquariaWaterBand::Danger);
		TestTrue(TEXT("...the pH's action brings the KH back"), Ph && Contains(Ph->Action, TEXT("add buffer: the KH is used up")));
		AquariaCarbonate::SetKhAndPh(Soft.Water, 4.0, 6.2);
		View = AquariaWaterView::Build(Input);
		Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("Acid water with plenty of KH: too much CO2 for a running filter's tank, or soft-water fish"), Ph && Ph->Band != EAquariaWaterBand::Safe && Contains(Ph->Action, TEXT("Add buffer")));
		Soft.Filters[0].bPowered = false;
		Soft.Filters[0].CurrentFlowLph = 0.0;
		View = AquariaWaterView::Build(Input);
		Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("...with the filter stopped, CO2 builds up: get it running"), Ph && Contains(Ph->Action, TEXT("Get the filter running")));
		Soft.Filters[0].bPowered = true;
		Soft.Filters[0].CurrentFlowLph = 0.3 * Soft.Filters[0].NominalFlowLph;
		View = AquariaWaterView::Build(Input);
		Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("...with the filter clogged to 30% of its flow: restore the flow"), Ph && Contains(Ph->Action, TEXT("Restore filter flow")) && Contains(Ph->Action, TEXT("30%")));
		FAquariaTankState Unfiltered = Soft;
		Unfiltered.Filters.Reset();
		Input.Tank = &Unfiltered;
		View = AquariaWaterView::Build(Input);
		Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("...with no filter at all: buffer, not a filter to get running"), Ph && Contains(Ph->Action, TEXT("no filter moving the surface")) && !Contains(Ph->Action, TEXT("Get the filter running")));
		Input.Tank = &Soft;
		AquariaCarbonate::SetKhAndPh(Soft.Water, 6.0, 8.8);
		View = AquariaWaterView::Build(Input);
		Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("Too alkaline with extra KH: stop adding buffer"), Ph && Ph->Band == EAquariaWaterBand::Danger && Contains(Ph->Action, TEXT("stop adding buffer")));
		// Alkaline with no extra KH: a water change would raise the KH toward the source water's
		// and the pH with it, so the advice names the cause instead.
		AquariaCarbonate::SetKhAndPh(Soft.Water, Tuning.SourceWaterKhDkh, 8.3);
		View = AquariaWaterView::Build(Input);
		Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("Alkaline at the source water's KH: no buffer or water change advice"), Ph && Ph->Band == EAquariaWaterBand::Caution
			&& Contains(Ph->Action, TEXT("Keep species that suit this pH")) && !Contains(Ph->Action, TEXT("change")) && !Contains(Ph->Action, TEXT("buffer")));
		FAquariaTankSimulator::AddPlant(Soft, FGuid(9, 9, 9, 9), FAquariaPlantSpec(), 1.0, 1.0);
		View = AquariaWaterView::Build(Input);
		Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("...with plants, it names their CO2 uptake in the light"), Ph && Contains(Ph->Action, TEXT("Plants take up CO2")) && !Contains(Ph->Action, TEXT("change")));
		TestTrue(TEXT("...and the explanation, the day and night swing"), Ph && Contains(Ph->Explanation, TEXT("rises by day and dips at night")));
		Input.Tank = &Tank;
	}

	// Trends come from the history.
	FAquariaWaterHistory History;
	FAquariaTankState Earlier = Tank;
	SetReadings(Earlier, 0.0, 0.0, 10.0);
	Earlier.SimTimeSeconds = 0.0;
	History.Record(FAquariaWaterSample::FromTank(Earlier, Tuning));
	Tank.SimTimeSeconds = 3.0 * AquariaUnits::SecondsPerHour;
	SetReadings(Tank, 0.2, 0.0, 10.0);
	History.Record(FAquariaWaterSample::FromTank(Tank, Tuning));
	Input.History = &History;
	Input.Species.Reset();
	View = AquariaWaterView::Build(Input);
	if (const FAquariaWaterParameterView* Ammonia = View.Find(EAquariaWaterReading::Ammonia))
	{
		TestTrue(TEXT("Ammonia up 0.2 mg/L in 3 hours is rising"), Ammonia->Trend == EAquariaTrend::Rising);
		TestEqual(TEXT("The recent values come along for the trend line"), Ammonia->History.Num(), 2);
	}
	if (const FAquariaWaterParameterView* Kh = View.Find(EAquariaWaterReading::Kh))
	{
		TestTrue(TEXT("The KH is sampled too"), Kh->History.Num() == 2 && FMath::IsNearlyEqual(Kh->History.Last(), Tank.Water.GetKhDkh(), 1e-9));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterViewTest, "Aquaria.UI.Panels.FilterView", AquariaTest::Flags)

bool FAquariaFilterViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	FAquariaSimTuning Tuning;

	FAquariaFiltrationViewInput Input;
	TestFalse(TEXT("Without a tank nothing is shown"), AquariaFilterView::Build(Input).bHasTank);

	FAquariaTankState Tank = MakeCleanTank(*Model);
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Models = { nullptr, Model.Get() };
	Input.TankName = FText::FromString(TEXT("Show tank"));
	FAquariaFiltrationView View = AquariaFilterView::Build(Input);
	if (!TestEqual(TEXT("One filter card"), View.Filters.Num(), 1))
	{
		return false;
	}
	const FAquariaFilterView* Card = &View.Filters[0];
	TestEqual(TEXT("The model's display name is the title"), Card->Title.ToString(), FString(TEXT("Test canister")));
	TestTrue(TEXT("The subtitle has the type and the tank"), Contains(Card->Subtitle, TEXT("Canister filter")) && Contains(Card->Subtitle, TEXT("Show tank")));
	TestTrue(TEXT("A clean, mature, running filter is fine"), Card->Band == EAquariaWaterBand::Safe && Contains(Card->Status, TEXT("Running normally")));
	TestEqual(TEXT("Flow in L/h and percent"), Card->Flow.ToString(), FString(TEXT("650 of 700 L/h (93%)")));
	TestTrue(TEXT("Turnover per hour (650 L/h in 200 L)"), Contains(Card->Turnover, TEXT("3.3 times per hour")));
	TestTrue(TEXT("Power is shown"), Contains(Card->Power, TEXT("10 W")));
	TestTrue(TEXT("The model's care notes come along"), Contains(Card->Notes, TEXT("Rinse the sponge")));
	TestTrue(TEXT("No maintenance needed"), Contains(Card->Maintenance, TEXT("No maintenance needed")));
	TestEqual(TEXT("Two media"), Card->Media.Num(), 2);
	TestTrue(TEXT("The card is found by id"), View.FindFilter(FGuid(5, 6, 7, 8)) == Card);

	// Actions: worded with the tuning's values; the destructive ones need confirmation.
	const TArray<FAquariaMediaActionView> Actions = AquariaFilterView::GetActions(EAquariaFilterProcess::Mechanical, Tuning);
	if (TestEqual(TEXT("Three maintenance actions"), Actions.Num(), 3))
	{
		TestTrue(TEXT("A gentle rinse needs no confirmation"), Actions[0].Method == EAquariaMediaCleaning::GentleRinseInTankWater && !Actions[0].bNeedsConfirmation);
		TestTrue(TEXT("Its consequence uses the tuning (80% debris, 10% bacteria)"), Contains(Actions[0].Consequence, TEXT("80%")) && Contains(Actions[0].Consequence, TEXT("10%")));
		TestTrue(TEXT("A tap-water rinse needs confirmation"), Actions[1].Method == EAquariaMediaCleaning::RinseInTapWater && Actions[1].bNeedsConfirmation);
		TestTrue(TEXT("Its consequence warns about the bacteria (60%)"), Contains(Actions[1].Consequence, TEXT("kills about 60%")));
		TestTrue(TEXT("Replacing needs confirmation"), Actions[2].Method == EAquariaMediaCleaning::Replace && Actions[2].bNeedsConfirmation);
	}
	Tuning.GentleRinseBacteriaLoss = 0.25;
	TestTrue(TEXT("The wording follows tuning changes"), Contains(AquariaFilterView::GetActions(EAquariaFilterProcess::Biological, Tuning)[0].Consequence, TEXT("25%")));
	Tuning = FAquariaSimTuning();
	TestEqual(TEXT("Chemical media are not rinsed"), AquariaFilterView::GetActions(EAquariaFilterProcess::Chemical, Tuning).Num(), 0);

	// A clogged sponge reduces flow: the status and the maintenance hint say why.
	FAquariaMediaSlotState& Sponge = Tank.Filters[0].MediaSlots[0];
	Sponge.DebrisInertMg = 1700.0; // 85% of 2000 mg
	Tank.Filters[0].CurrentFlowLph = 300.0;
	View = AquariaFilterView::Build(Input);
	Card = &View.Filters[0];
	TestTrue(TEXT("Flow at 43% is a caution"), Card->Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("The status blames the clogged media"), Contains(Card->Status, TEXT("mechanical media 85% clogged")));
	TestTrue(TEXT("The sponge itself is in danger"), Card->Media[0].Band == EAquariaWaterBand::Danger && Contains(Card->Media[0].Condition, TEXT("85% clogged")));
	TestTrue(TEXT("The hint says to rinse it in tank water"), Contains(Card->Maintenance, TEXT("rinse it in tank water")));
	Tank.Filters[0].CurrentFlowLph = 100.0;
	TestTrue(TEXT("Flow at 14% is danger"), AquariaFilterView::Build(Input).Filters[0].Band == EAquariaWaterBand::Danger);
	Sponge.DebrisInertMg = 0.0;
	Tank.Filters[0].CurrentFlowLph = 650.0;

	// Young bacteria (M33: of 135 mg N a day of media, the nitrite group converts 10.8 of the 20 each
	// group needs to count as cycled): a caution, and advice to leave the media alone.
	FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.3, 0.08);
	View = AquariaFilterView::Build(Input);
	Card = &View.Filters[0];
	TestTrue(FString::Printf(TEXT("Young bacteria are a caution, saying how far the tank has cycled (%s)"), *Card->Status.ToString()), Card->Band == EAquariaWaterBand::Caution
		&& Contains(Card->Status, TEXT("establishing (the tank is 54% of the way to cycled)")));
	TestTrue(TEXT("The rings show both bacteria groups"), Contains(Card->Media[1].Condition, TEXT("ammonia stage 30%, nitrite stage 8%")));
	TestTrue(TEXT("Advice: leave the media alone"), Contains(Card->Maintenance, TEXT("avoid cleaning or replacing")));
	{
		const FString Cycle = FText::Join(FText::FromString(TEXT("\n")), View.Effects).ToString();
		TestTrue(FString::Printf(TEXT("The effects say how far, against what (%s)"), *Cycle), Cycle.Contains(TEXT("Cycle: 54% of the way."))
			&& Cycle.Contains(TEXT("once each group could convert 20 mg of nitrogen a day (now 40.5 and 10.8)")));
	}
	// Grown, with nitrite up: catching up with more waste than they had.
	FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.9, 0.9);
	SetReadings(Tank, 0.0, 0.5, 10.0);
	View = AquariaFilterView::Build(Input);
	Card = &View.Filters[0];
	TestTrue(FString::Printf(TEXT("Grown bacteria with nitrite up: catching up, a caution (%s | %s)"), *Card->Status.ToString(), *Card->Maintenance.ToString()),
		Card->Band == EAquariaWaterBand::Caution && Contains(Card->Status, TEXT("catching up with more waste")) && Contains(Card->Maintenance, TEXT("Its bacteria are catching up")));
	TestTrue(TEXT("...and the effects say so"), Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("Cycle: catching up with more waste.")));
	SetReadings(Tank, 0.0, 0.0, 10.0);
	View = AquariaFilterView::Build(Input);
	TestTrue(TEXT("Clean water: cycled, with what the bacteria could take and the media hold"), Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("Cycle: cycled. Its bacteria could convert"))
		&& Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("up to 135 on these media")));

	// Off.
	Tank.Filters[0].bPowered = false;
	View = AquariaFilterView::Build(Input);
	TestTrue(TEXT("A filter without power is danger"), View.Filters[0].Band == EAquariaWaterBand::Danger && Contains(View.Filters[0].Power, TEXT("Off")));
	TestTrue(TEXT("The tank-level band is the worst filter"), View.Band == EAquariaWaterBand::Danger);
	Tank.Filters[0].bPowered = true;

	// Effects: per-day rates from the last report, and the nitrate rule.
	FAquariaStepReport Report;
	Report.Steps = 60; // one game hour of 60 s steps
	Report.SolidsCapturedMg = 10.0;
	Report.AmmoniaOxidizedMgN = 0.5;
	Report.NitriteOxidizedMgN = 0.25;
	Input.LastReport = &Report;
	Input.StepSeconds = 60.0;
	View = AquariaFilterView::Build(Input);
	const FString Effects = FText::Join(FText::FromString(TEXT("\n")), View.Effects).ToString();
	TestTrue(TEXT("Particles caught per day (10 mg an hour)"), Effects.Contains(TEXT("catching 240 mg of particles a day")));
	TestTrue(TEXT("Ammonia and nitrite converted per day"), Effects.Contains(TEXT("turn 12.0 mg of ammonia nitrogen a day into nitrite, and 6.0 mg")));
	TestTrue(TEXT("The filter does not remove nitrate, and says so"), Effects.Contains(TEXT("the filter does not")));
	TestFalse(TEXT("No chemical line without chemical media"), Effects.Contains(TEXT("Chemical")));

	// A chemical medium that targets nothing (as a save from before chemical filtration holds):
	// it says so, offers no replacement of its own kind, and the card asks for it to be swapped.
	{
		FAquariaMediaSlotState Old;
		Old.SlotId = FGuid(7, 7, 7, 7);
		Old.MediaId = TEXT("media.activated_carbon");
		Old.Process = EAquariaFilterProcess::Chemical;
		Old.ChemicalCapacity = 40.0;
		Tank.Filters[0].MediaSlots.Add(Old);
		View = AquariaFilterView::Build(Input);
		const FAquariaMediaView& OldView = View.Filters[0].Media.Last();
		TestTrue(TEXT("An idle chemical medium says it takes up nothing"), Contains(OldView.Condition, TEXT("Takes up nothing")) && OldView.Band == EAquariaWaterBand::Caution && OldView.Actions.IsEmpty());
		TestEqual(TEXT("Without a catalog its name comes from its id"), OldView.Name.ToString(), FString(TEXT("Activated carbon")));
		TestTrue(TEXT("...and nothing can be swapped in"), OldView.Swaps.IsEmpty());
		TestTrue(FString::Printf(TEXT("The card says it does nothing, its name read mid-sentence, and that there is nothing to replace it with (%s | %s)"),
				*View.Filters[0].Status.ToString(), *View.Filters[0].Maintenance.ToString()), View.Filters[0].Band == EAquariaWaterBand::Caution
			&& Contains(View.Filters[0].Status, TEXT("Running; the activated carbon does nothing.")) && Contains(View.Filters[0].Maintenance, TEXT("this aquarium offers no medium to replace it with")));
		TestTrue(TEXT("The effects say it takes up nothing"), Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("takes up nothing now")));
		Tank.Filters[0].MediaSlots.Pop();
	}

	// With the tank's media catalog: names from the catalog, and swaps within a process.
	const AquariaTest::FTestMedia Media;
	Input.MediaCatalog = Media.Catalog.Get();
	View = AquariaFilterView::Build(Input);
	{
		const FAquariaMediaView& SpongeView = View.Filters[0].Media[0];
		TestEqual(TEXT("The catalog names the media"), SpongeView.Name.ToString(), FString(TEXT("sponge")));
		TestTrue(TEXT("The sponge can be swapped for floss only (same process, not itself)"), SpongeView.Swaps.Num() == 1 && SpongeView.Swaps[0].MediaId == FName(TEXT("media.floss")));
		TestTrue(TEXT("...which loses its bacteria, so it needs confirmation and says so"), SpongeView.Swaps.Num() == 1 && SpongeView.Swaps[0].bNeedsConfirmation
			&& Contains(SpongeView.Swaps[0].Consequence, TEXT("bacteria must regrow")) && Contains(SpongeView.Swaps[0].Consequence, TEXT("A test medium.")));
		TestTrue(TEXT("The rings have nothing to swap with"), View.Filters[0].Media[1].Swaps.IsEmpty());
	}

	// Active carbon: how full it is, a fresh replacement, the zeolite swap and its effect.
	FAquariaMediaSlotState Carbon;
	Carbon.SlotId = FGuid(7, 7, 7, 8);
	Carbon.MediaId = Media.Carbon->Spec.MediaId;
	Carbon.Process = EAquariaFilterProcess::Chemical;
	Carbon.ChemicalTarget = EAquariaChemicalTarget::DissolvedOrganics;
	Carbon.ChemicalCapacity = 2000.0;
	Carbon.ChemicalEfficiency = 0.5;
	Carbon.ChemicalLoad = 800.0;
	Tank.Filters[0].MediaSlots.Add(Carbon);
	Report.DissolvedOrganicsAdsorbedMg = 5.0;
	View = AquariaFilterView::Build(Input);
	{
		const FAquariaMediaView& CarbonView = View.Filters[0].Media.Last();
		TestTrue(TEXT("Carbon 40% used takes up dissolved organics"), Contains(CarbonView.Condition, TEXT("40% used")) && Contains(CarbonView.Condition, TEXT("dissolved organics"))
			&& CarbonView.Band == EAquariaWaterBand::Safe && FMath::IsNearlyEqual(CarbonView.Used, 0.4));
		TestTrue(TEXT("...offers fresh carbon without confirmation (it holds no bacteria)"), CarbonView.Actions.Num() == 1 && CarbonView.Actions[0].Method == EAquariaMediaCleaning::Replace
			&& !CarbonView.Actions[0].bNeedsConfirmation && Contains(CarbonView.Actions[0].Consequence, TEXT("takes up dissolved organics again")));
		TestTrue(TEXT("...and zeolite to swap in"), CarbonView.Swaps.Num() == 1 && CarbonView.Swaps[0].MediaId == Media.Zeolite->Spec.MediaId && !CarbonView.Swaps[0].bNeedsConfirmation
			&& Contains(CarbonView.Swaps[0].Label, TEXT("Swap for: zeolite")));
		TestTrue(TEXT("A working carbon leaves the card fine"), View.Filters[0].Band == EAquariaWaterBand::Safe);
		TestTrue(TEXT("The effect: 120 mg of dissolved organics a day (5 an hour)"), Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("the carbon takes up 120 mg of dissolved organics a day")));
	}
	Tank.Filters[0].MediaSlots.Last().ChemicalLoad = 1700.0;
	View = AquariaFilterView::Build(Input);
	TestTrue(TEXT("85% used: replace it soon"), View.Filters[0].Media.Last().Band == EAquariaWaterBand::Caution && Contains(View.Filters[0].Media.Last().Condition, TEXT("85% used, replace it soon")));
	Tank.Filters[0].MediaSlots.Last().ChemicalLoad = 2000.0;
	View = AquariaFilterView::Build(Input);
	TestTrue(TEXT("Full: used up, and the card says so"), Contains(View.Filters[0].Media.Last().Condition, TEXT("Used up")) && View.Filters[0].Band == EAquariaWaterBand::Caution
		&& Contains(View.Filters[0].Status, TEXT("the carbon is used up")) && Contains(View.Filters[0].Maintenance, TEXT("tint returns")));
	TestTrue(TEXT("...and a used-up carbon has no effect line of its own"), Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("takes up nothing now")));

	// Zeolite: takes up ammonia, which starves the bacteria a little.
	FAquariaMediaSlotState& Zeolite = Tank.Filters[0].MediaSlots.Last();
	Zeolite.MediaId = Media.Zeolite->Spec.MediaId;
	Zeolite.ChemicalTarget = EAquariaChemicalTarget::Ammonia;
	Zeolite.ChemicalCapacity = 300.0;
	Zeolite.ChemicalLoad = 30.0;
	Report.AmmoniaAdsorbedMgN = 0.1;
	View = AquariaFilterView::Build(Input);
	TestTrue(TEXT("Zeolite 10% used takes up ammonia"), Contains(View.Filters[0].Media.Last().Condition, TEXT("10% used · takes up ammonia")));
	TestTrue(TEXT("The effect: 2.4 mg of ammonia nitrogen a day, and the bacteria get less"), Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("the zeolite takes up 2.4 mg of ammonia nitrogen a day"))
		&& Contains(FText::Join(FText::FromString(TEXT("\n")), View.Effects), TEXT("grow more slowly")));
	TestTrue(TEXT("Its replacement says the held ammonia leaves with it"), Contains(View.Filters[0].Media.Last().Actions[0].Consequence, TEXT("ammonia the old media holds")));
	Zeolite.ChemicalLoad = 300.0;
	TestTrue(TEXT("Used-up zeolite: the bacteria must handle the ammonia in the end"), Contains(AquariaFilterView::Build(Input).Filters[0].Maintenance, TEXT("the filter's bacteria must handle the ammonia")));
	Input.LastReport = nullptr;

	// No filter at all.
	Tank.Filters.Reset();
	View = AquariaFilterView::Build(Input);
	TestTrue(TEXT("No filter is danger, explained"), View.Band == EAquariaWaterBand::Danger && Contains(View.Empty, TEXT("No filter installed")) && View.Filters.IsEmpty());
	return true;
}

// M14: each filter type's card says how its return stirs the surface and, for an air-driven filter,
// what drives it and why it does not flow; the card offers the catalog's other filters in its place.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFilterTypeViewTest, "Aquaria.UI.Panels.FilterTypesAndSwaps", AquariaTest::Flags)

bool FAquariaFilterTypeViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Canister = AquariaTest::MakeFilterModel();
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Internal = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Internal);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> HangOnBack = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::HangOnBack);
	const TStrongObjectPtr<UAquariaFilterModelDefinition> SpongeFilter = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Sponge);
	const TStrongObjectPtr<UAquariaEquipmentCatalog> Catalog(NewObject<UAquariaEquipmentCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Catalog->Filters = { Canister.Get(), Internal.Get(), HangOnBack.Get(), SpongeFilter.Get() };
	const FAquariaSimTuning Tuning;

	TestEqual(TEXT("The sponge filter's type label"), AquariaFilterView::FilterTypeLabel(EAquariaFilterType::Sponge).ToString(), FString(TEXT("Air-driven sponge filter")));
	TestTrue(TEXT("A waterfall stirs the surface strongly"), Contains(AquariaFilterView::SurfaceText(2.0), TEXT("Stirs the surface strongly")));
	TestTrue(TEXT("A canister's nozzle is the reference"), Contains(AquariaFilterView::SurfaceText(1.0), TEXT("like a canister's nozzle")));
	TestTrue(TEXT("A sponge filter stirs it gently"), Contains(AquariaFilterView::SurfaceText(0.5), TEXT("Stirs the surface gently")));

	// The canister's card (200 L, bacteria 90% mature): no drive line, and the catalog's three other
	// filters offered in its place, in the catalog's order.
	FAquariaTankState Tank = MakeCleanTank(*Canister);
	FAquariaFiltrationViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Models = { Canister.Get() };
	Input.EquipmentCatalog = Catalog.Get();
	FAquariaFiltrationView View = AquariaFilterView::Build(Input);
	if (!TestEqual(TEXT("One filter card"), View.Filters.Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("A filter with its own pump has no drive line"), View.Filters[0].Drive.IsEmpty());
	TestTrue(TEXT("...and stirs the surface like a canister's nozzle"), Contains(View.Filters[0].Surface, TEXT("like a canister's nozzle")));
	const TArray<FAquariaFilterSwapView>& Swaps = View.Filters[0].Swaps;
	if (!TestEqual(TEXT("Three other filters are offered"), Swaps.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("...in the catalog's order, the installed one left out"), Swaps[0].ModelId == Internal->GetModelId() && Swaps[1].ModelId == HangOnBack->GetModelId()
		&& Swaps[2].ModelId == SpongeFilter->GetModelId());
	for (const FAquariaFilterSwapView& Swap : Swaps)
	{
		TestTrue(FString::Printf(TEXT("%s: it fits, needs a second click, and says the old media go"), *Swap.Label.ToString()),
			Swap.bFits && Swap.bNeedsConfirmation && Contains(Swap.Consequence, TEXT("go with the old filter")));
	}
	TestEqual(TEXT("A swap is labelled with the model's name"), Swaps[1].Label.ToString(), FString(TEXT("Swap for: Test hang-on-back filter")));
	TestTrue(FString::Printf(TEXT("The internal filter: its flow and power, the bacteria at 90%%, small for 200 L (%s)"), *Swaps[0].Consequence.ToString()),
		Contains(Swaps[0].Consequence, TEXT("Internal filter: 450 L/h, 6 W.")) && Contains(Swaps[0].Consequence, TEXT("90% mature at first"))
		&& Contains(Swaps[0].Consequence, TEXT("Rated for 120 L: small for this 200 L tank.")));
	TestFalse(TEXT("The hang-on-back is rated for this tank"), Contains(Swaps[1].Consequence, TEXT("Rated for")));
	// The sponge holds less: the canister's bacteria fill it at once (15 mg N a day).
	TestTrue(FString::Printf(TEXT("The sponge filter: no air pump here, but its bacteria are mature at once (%s)"), *Swaps[2].Consequence.ToString()),
		Contains(Swaps[2].Consequence, TEXT("driven by an air pump; this tank has none, so it would not flow"))
		&& Contains(Swaps[2].Consequence, TEXT("fully mature at once, for 15 mg of ammonia nitrogen a day")));

	// A filter that does not fit is offered disabled, saying why.
	Input.FilterFitProblems.Add(HangOnBack->GetModelId(), FText::FromString(TEXT("Test hang-on-back filter does not fit this tank.")));
	View = AquariaFilterView::Build(Input);
	const FAquariaFilterSwapView* Refused = View.Filters[0].Swaps.FindByPredicate([&HangOnBack](const FAquariaFilterSwapView& Swap) { return Swap.ModelId == HangOnBack->GetModelId(); });
	TestTrue(TEXT("A filter that does not fit is disabled, with the reason"), Refused && !Refused->bFits && Refused->Consequence.ToString() == TEXT("Test hang-on-back filter does not fit this tank."));
	Input.FilterFitProblems.Reset();

	// With an air pump the sponge filter's offer names the air it would get, or that the pump is off.
	FAquariaAirPumpSpec Pump;
	Pump.ModelId = TEXT("air_pump.test");
	Pump.AirflowLph = 150.0;
	const FGuid PumpId(9, 9, 9, 9);
	FAquariaTankSimulator::InstallAirPump(Tank, Pump, PumpId, EAquariaAirPumpMode::Always);
	TestTrue(TEXT("With 150 L/h of air the sponge filter would move 225 L/h"), Contains(AquariaFilterView::Build(Input).Filters[0].Swaps[2].Consequence,
		TEXT("with 150 L/h of air now it would move 225 L/h (up to 300)")));
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Off);
	TestTrue(TEXT("With the pump off it says it moves water only while the pump runs"), Contains(AquariaFilterView::Build(Input).Filters[0].Swaps[2].Consequence,
		TEXT("which is not running now")));
	Input.EquipmentCatalog = nullptr;
	TestEqual(TEXT("Without a catalog nothing is offered"), AquariaFilterView::Build(Input).Filters[0].Swaps.Num(), 0);
	Input.EquipmentCatalog = Catalog.Get();

	// The sponge filter installed: its card is named from the catalog, says the air pump drives
	// it, and why it does not flow.
	FAquariaTankState SpongeTank = MakeCleanTank(*SpongeFilter);
	SpongeTank.SimTimeSeconds = (12.0 - AquariaUnits::StartHourOfDay) * AquariaUnits::SecondsPerHour; // noon: the light is on
	FAquariaFilterState& Sponge = SpongeTank.Filters[0];
	Sponge.CurrentFlowLph = 0.0;
	FAquariaFiltrationViewInput SpongeInput;
	SpongeInput.Tank = &SpongeTank;
	SpongeInput.Tuning = &Tuning;
	SpongeInput.EquipmentCatalog = Catalog.Get();
	View = AquariaFilterView::Build(SpongeInput);
	const FAquariaFilterView* Card = &View.Filters[0];
	TestEqual(TEXT("A model found only in the catalog names the card"), Card->Title.ToString(), FString(TEXT("Test sponge filter")));
	TestTrue(TEXT("Its type is in the subtitle"), Contains(Card->Subtitle, TEXT("Air-driven sponge filter")));
	TestTrue(TEXT("It uses no power of its own"), Contains(Card->Power, TEXT("None of its own: the air pump drives it")));
	TestTrue(TEXT("It stirs the surface gently"), Contains(Card->Surface, TEXT("Stirs the surface gently")));
	TestTrue(FString::Printf(TEXT("Without air, no water rises (%s)"), *Card->Drive.ToString()), Contains(Card->Drive, TEXT("no air from the air pump now, so no water rises (it lifts 1.5 L of water per litre of air, up to 300 L/h)")));
	TestTrue(TEXT("No air pump: danger, no flow"), Card->Band == EAquariaWaterBand::Danger && Contains(Card->Status, TEXT("No flow: it is driven by an air pump, and the tank has none.")));
	TestTrue(TEXT("...and the fix is another filter"), Contains(Card->Maintenance, TEXT("swap it for a filter with its own pump")));
	TestTrue(TEXT("...or an air pump"), Contains(Card->Maintenance, TEXT("install an air pump (Equipment panel)")));
	TestTrue(TEXT("It offers the three others"), Card->Swaps.Num() == 3 && Card->Swaps[0].ModelId == Canister->GetModelId());

	FAquariaTankSimulator::InstallAirPump(SpongeTank, Pump, PumpId, EAquariaAirPumpMode::Off);
	View = AquariaFilterView::Build(SpongeInput);
	TestTrue(TEXT("Its air pump off: danger, run the pump"), View.Filters[0].Band == EAquariaWaterBand::Danger && Contains(View.Filters[0].Status, TEXT("the air pump that drives it is off"))
		&& Contains(View.Filters[0].Maintenance, TEXT("Run the air pump")));
	FAquariaTankSimulator::SetAirPumpMode(SpongeTank, PumpId, EAquariaAirPumpMode::LightsOff);
	View = AquariaFilterView::Build(SpongeInput);
	TestTrue(TEXT("A night-only pump, by day: caution, it filters only at night"), View.Filters[0].Band == EAquariaWaterBand::Caution && Contains(View.Filters[0].Status, TEXT("filters only at night")));

	FAquariaTankSimulator::SetAirPumpMode(SpongeTank, PumpId, EAquariaAirPumpMode::Always);
	FAquariaTankSimulator::UpdateAirDrivenFilters(SpongeTank, FAquariaTankSimulator::GetLightLevel(SpongeTank), Tuning);
	View = AquariaFilterView::Build(SpongeInput);
	Card = &View.Filters[0];
	TestTrue(FString::Printf(TEXT("Running: the air lifts the water (%s)"), *Card->Drive.ToString()), Sponge.DrivingAirLph == 150.0 && Sponge.CurrentFlowLph > 0.0
		&& Contains(Card->Drive, *FString::Printf(TEXT("Air lift: 150 L/h of air from the air pump lifts %s L/h of water (up to 300 L/h)."), *AquariaUIFormat::Number(Sponge.CurrentFlowLph, 0).ToString())));
	TestTrue(FString::Printf(TEXT("...and the card is fine (%s)"), *Card->Status.ToString()), Card->Band == EAquariaWaterBand::Safe);
	TestTrue(TEXT("Its swap to the canister says what it would be"), Card->Swaps.Num() == 3 && Contains(Card->Swaps[0].Consequence, TEXT("Canister filter: 700 L/h, 10 W.")));
	return true;
}

// M14: an air pump that drives a sponge filter says so, the equipment panel warns while it does not
// run all the time, and no advice asks for night-only air, which would stop the filter by day.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSpongeFilterAdviceTest, "Aquaria.UI.Panels.SpongeFilterAdvice", AquariaTest::Flags)

bool FAquariaSpongeFilterAdviceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> SpongeFilter = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Sponge);
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	const AquariaTest::FTestEquipment Equipment;

	// A clean 200 L tank at 09:00 with the planted test light on 10:00-20:00, a plant, and the
	// sponge filter, but no air pump yet.
	FAquariaTankState Tank = MakeCleanTank(*SpongeFilter);
	Tank.Filters[0].CurrentFlowLph = 0.0;
	FAquariaTankSimulator::AddPlant(Tank, FGuid(3, 3, 3, 3), FAquariaPlantSpec(), 1.0, 1.0);
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.AirPumpModels = { Equipment.MediumAirPump.Get() };
	auto Warned = [](const FAquariaEquipmentView& View, const TCHAR* Fragment)
	{
		return View.Warnings.ContainsByPredicate([Fragment](const FText& Warning) { return Warning.ToString().Contains(Fragment); });
	};
	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("No air pump: the panel warns that nothing is filtered"), Warned(View, TEXT("The sponge filter is driven by an air pump, and the tank has none: nothing is filtered.")));

	const FGuid PumpId(7, 7, 7, 2);
	FAquariaTankSimulator::InstallAirPump(Tank, Equipment.MediumAirPump->Spec, PumpId, EAquariaAirPumpMode::Off);
	View = AquariaEquipmentView::Build(Input);
	if (!TestEqual(TEXT("One air pump card"), View.AirPumps.Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("Off: the panel warns the sponge filter filters nothing"), Warned(View, TEXT("The air pump is off, so the sponge filter it drives filters nothing. Set it to run all the time.")));
	TestTrue(FString::Printf(TEXT("...its card says it drives the filter, and is a caution (%s)"), *View.AirPumps[0].Effect.ToString()),
		Contains(View.AirPumps[0].Effect, TEXT("it drives the sponge filter")) && View.AirPumps[0].Band == EAquariaWaterBand::Caution
		&& View.AirPumps[0].ModeText.ToString() == TEXT("Set to stay off: the sponge filter it drives does not flow."));

	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::LightsOff);
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("Night only: the panel warns it filters only at night"), Warned(View, TEXT("The air pump runs only at night, so the sponge filter filters only at night.")));
	TestTrue(TEXT("...and the card says the filter flows only at night"), View.AirPumps[0].Band == EAquariaWaterBand::Caution && Contains(View.AirPumps[0].ModeText, TEXT("flows only at night")));

	// All the time, in a planted tank: no warning, and the card does not suggest night-only air.
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Always);
	View = AquariaEquipmentView::Build(Input);
	TestFalse(TEXT("All the time: no sponge filter warning"), Warned(View, TEXT("sponge filter")));
	TestTrue(FString::Printf(TEXT("...the card is fine and keeps the air on (%s)"), *View.AirPumps[0].ModeText.ToString()), View.AirPumps[0].Band == EAquariaWaterBand::Safe
		&& Contains(View.AirPumps[0].ModeText, TEXT("flows day and night")) && !Contains(View.AirPumps[0].ModeText, TEXT("run it at night")));

	// The water panel: with the air pump off and oxygen low, the advice is to run it all the time.
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Off);
	SetReadings(Tank, 0.0, 0.0, 10.0);
	Tank.Water.DissolvedOxygenMg = 4.0 * Tank.Water.VolumeL;
	FAquariaWaterViewInput WaterInput;
	WaterInput.Tank = &Tank;
	WaterInput.Tuning = &Tuning;
	WaterInput.Guidance = &Guidance;
	const FAquariaWaterView Water = AquariaWaterView::Build(WaterInput);
	const FAquariaWaterParameterView* Oxygen = Water.Find(EAquariaWaterReading::Oxygen);
	TestTrue(FString::Printf(TEXT("Low oxygen with the pump off: run it all the time, for the sponge filter (%s)"), Oxygen ? *Oxygen->Action.ToString() : TEXT("none")),
		Oxygen && Oxygen->Band == EAquariaWaterBand::Caution && Contains(Oxygen->Action, TEXT("Set the air pump to run all the time (Equipment panel): it drives the sponge filter")));

	// Night-only air, by day (12:00): the sponge filter gets no air now. The water panel says so
	// and asks for air all the time, not for a rinse.
	Tank.SimTimeSeconds = 3.0 * AquariaUnits::SecondsPerHour;
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::LightsOff);
	TestEqual(TEXT("By day a night-only pump gives the sponge filter no air"), Tank.Filters[0].DrivingAirLph, 0.0);
	{
		const FAquariaWaterView ByDay = AquariaWaterView::Build(WaterInput);
		const FAquariaWaterParameterView* DayOxygen = ByDay.Find(EAquariaWaterReading::Oxygen);
		TestTrue(FString::Printf(TEXT("Low oxygen by day on night-only air: no air now, so run the pump all the time (%s | %s)"),
			DayOxygen ? *DayOxygen->Explanation.ToString() : TEXT("none"), DayOxygen ? *DayOxygen->Action.ToString() : TEXT("none")),
			DayOxygen && Contains(DayOxygen->Explanation, TEXT("The sponge filter gets no air now, so it does not flow"))
			&& Contains(DayOxygen->Action, TEXT("Set the air pump to run all the time")) && !Contains(DayOxygen->Action, TEXT("rinse")));
	}

	// A small air pump all the time: its 60 L/h of air lifts 90 of the sponge filter's 300 L/h.
	// That is not clogging: the card says what the air allows, the water panel asks for more air.
	FAquariaTankSimulator::ReplaceAirPump(Tank, PumpId, Equipment.SmallAirPump->Spec);
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Always);
	TestEqual(TEXT("The small pump's air lifts 90 L/h"), Tank.Filters[0].CurrentFlowLph, 90.0, 1e-9);
	FAquariaFiltrationViewInput FilterInput;
	FilterInput.Tank = &Tank;
	FilterInput.Tuning = &Tuning;
	FilterInput.Models = { SpongeFilter.Get() };
	{
		const FAquariaFiltrationView Filters = AquariaFilterView::Build(FilterInput);
		TestTrue(FString::Printf(TEXT("The card: running on the air it gets, not reduced flow (%s)"), Filters.Filters.IsEmpty() ? TEXT("none") : *Filters.Filters[0].Status.ToString()),
			!Filters.Filters.IsEmpty() && Filters.Filters[0].Band == EAquariaWaterBand::Safe
			&& Filters.Filters[0].Status.ToString() == TEXT("Running on the air it gets: 30% of its 300 L/h. A stronger air pump would lift more."));
		const FAquariaWaterView Weak = AquariaWaterView::Build(WaterInput);
		const FAquariaWaterParameterView* WeakOxygen = Weak.Find(EAquariaWaterReading::Oxygen);
		TestTrue(FString::Printf(TEXT("Low oxygen on little air: more air, not a rinse (%s | %s)"),
			WeakOxygen ? *WeakOxygen->Explanation.ToString() : TEXT("none"), WeakOxygen ? *WeakOxygen->Action.ToString() : TEXT("none")),
			WeakOxygen && Contains(WeakOxygen->Explanation, TEXT("The sponge filter gets little air, so it lifts only 30% of its flow."))
			&& Contains(WeakOxygen->Action, TEXT("Give the sponge filter more air")) && !Contains(WeakOxygen->Action, TEXT("rinse")));
	}

	// The air pump's card: it lifts 90 L/h, and its figure is the same running or not; the
	// medium pump offered in its place would lift 225 L/h.
	Input.AirPumpModels = { Equipment.SmallAirPump.Get(), Equipment.MediumAirPump.Get() };
	View = AquariaEquipmentView::Build(Input);
	const double GainRunning = AquariaEquipmentView::GetAirExchangeGain(Tank, Tuning, 60.0);
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Off);
	TestEqual(TEXT("The pump's gas exchange figure is the same whether it runs or not"), AquariaEquipmentView::GetAirExchangeGain(Tank, Tuning, 60.0), GainRunning, 1e-12);
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Always);
	if (TestEqual(TEXT("One air pump card"), View.AirPumps.Num(), 1))
	{
		const FAquariaAirPumpView& Card = View.AirPumps[0];
		TestTrue(FString::Printf(TEXT("The card says it drives the sponge filter and lifts 90 L/h (%s)"), *Card.Effect.ToString()),
			Card.bDrivesFilter && Contains(Card.Effect, TEXT("lifting about 90 L/h through it")));
		const FAquariaEquipmentSwapView* Medium = Card.Swaps.FindByPredicate([&Equipment](const FAquariaEquipmentSwapView& Swap) { return Swap.ModelId == Equipment.MediumAirPump->GetEquipmentId(); });
		TestTrue(FString::Printf(TEXT("...and the medium pump would lift 225 L/h (%s)"), Medium ? *Medium->Consequence.ToString() : TEXT("none")),
			Medium && Contains(Medium->Consequence, TEXT("it would lift about 225 L/h through the sponge filter (this pump: 90 L/h)")));
	}

	// Clogged as well: the card and the water panel speak of clogging, judged against what its
	// air lifts (90 L/h), and advise a rinse.
	for (FAquariaMediaSlotState& Slot : Tank.Filters[0].MediaSlots)
	{
		if (Slot.Process == EAquariaFilterProcess::Mechanical)
		{
			Slot.DebrisInertMg = Slot.DebrisCapacityMg;
		}
	}
	Tank.Filters[0].CurrentFlowLph = FAquariaFiltration::ComputeEffectiveFlowLph(Tank.Filters[0], Tuning);
	{
		const FAquariaFiltrationView Filters = AquariaFilterView::Build(FilterInput);
		TestTrue(FString::Printf(TEXT("The card: clogged, against what its air lifts (%s)"), Filters.Filters.IsEmpty() ? TEXT("none") : *Filters.Filters[0].Status.ToString()),
			!Filters.Filters.IsEmpty() && Filters.Filters[0].Band == EAquariaWaterBand::Danger
			&& Filters.Filters[0].Status.ToString() == TEXT("Flow reduced to 10% of what its air lifts: mechanical media 100% clogged."));
		const FAquariaWaterView Clogged = AquariaWaterView::Build(WaterInput);
		const FAquariaWaterParameterView* CloggedOxygen = Clogged.Find(EAquariaWaterReading::Oxygen);
		TestTrue(FString::Printf(TEXT("Low oxygen with the sponge clogged: rinse (%s | %s)"),
			CloggedOxygen ? *CloggedOxygen->Explanation.ToString() : TEXT("none"), CloggedOxygen ? *CloggedOxygen->Action.ToString() : TEXT("none")),
			CloggedOxygen && Contains(CloggedOxygen->Explanation, TEXT("Filter flow is down to 10%")) && Contains(CloggedOxygen->Action, TEXT("rinse clogged mechanical media")));
	}
	return true;
}

// M11: the water panel's clarity names a yellow-brown tint and what to do about it, depending on the
// filter's chemical media, and its ammonia explanation mentions zeolite.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaWaterViewChemicalMediaTest, "Aquaria.UI.Panels.WaterViewTintAndZeolite", AquariaTest::Flags)

bool FAquariaWaterViewChemicalMediaTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Plain = AquariaTest::MakeFilterModel();
	const TStrongObjectPtr<UAquariaFilterModelDefinition> WithCarbon = AquariaTest::MakeFilterModelWithCarbon();
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	const AquariaTest::FTestMedia Media; // names the media "carbon" and "zeolite"
	FAquariaWaterViewInput Input;
	Input.Tuning = &Tuning;
	Input.Guidance = &Guidance;
	Input.MediaCatalog = Media.Catalog.Get();
	// Dissolved organics for a given share of light let through: transmission = exp(-organics per L / scale).
	auto SetTint = [&Tuning](FAquariaTankState& Tank, double Transmission)
	{
		Tank.Water.DissolvedOrganicsMg = -FMath::Loge(Transmission) * Tuning.TintScaleMgPerL * Tank.Water.VolumeL;
	};
	auto Build = [&Input](const FAquariaTankState& Tank)
	{
		Input.Tank = &Tank;
		return AquariaWaterView::Build(Input);
	};

	// A filter without a chemical slot.
	{
		FAquariaTankState Tank = MakeCleanTank(*Plain);
		SetReadings(Tank, 0.0, 0.0, 10.0);
		SetTint(Tank, 0.97);
		FAquariaWaterView View = Build(Tank);
		TestTrue(TEXT("A faint tint is no clarity caution"), View.Clarity.Band == EAquariaWaterBand::Safe && View.Clarity.Action.IsEmpty());
		SetTint(Tank, 0.75);
		View = Build(Tank);
		TestTrue(FString::Printf(TEXT("A tint below the hazy threshold is a clarity caution (%s)"), *View.Clarity.Value.ToString()),
			View.Clarity.Band == EAquariaWaterBand::Caution && Contains(View.Clarity.Value, TEXT("75% clear")));
		TestTrue(TEXT("...named as a yellow-brown tint"), Contains(View.Clarity.Explanation, TEXT("The water is tinted yellow-brown by dissolved organics.")));
		TestTrue(TEXT("...that water changes lighten, harming no fish"), Contains(View.Clarity.Action, TEXT("Water changes lighten it over the weeks")) && Contains(View.Clarity.Action, TEXT("does not harm the fish")));
		TestTrue(TEXT("...and it is not water quality"), View.Overall == EAquariaWaterBand::Safe);
	}

	// A filter with activated carbon in its chemical slot.
	{
		FAquariaTankState Tank = MakeCleanTank(*WithCarbon);
		SetReadings(Tank, 0.0, 0.0, 10.0);
		SetTint(Tank, 0.75);
		FAquariaMediaSlotState& Carbon = Tank.Filters[0].MediaSlots[2];
		Carbon.ChemicalLoad = 0.5 * Carbon.ChemicalCapacity;
		TestTrue(TEXT("Carbon working: the panel says it is taking the tint up"), Contains(Build(Tank).Clarity.Action, TEXT("The filter's carbon is taking the tint up")));
		Tank.Filters[0].bPowered = false;
		TestTrue(TEXT("...not while its filter is stopped: then it says to get the filter running"), Contains(Build(Tank).Clarity.Action, TEXT("The filter is stopped, so its carbon takes nothing up"))
			&& !Contains(Build(Tank).Clarity.Action, TEXT("taking the tint up")));
		Tank.Filters[0].bPowered = true;
		Tank.Filters[0].CurrentFlowLph = 0.0;
		TestTrue(TEXT("...or has no flow"), Contains(Build(Tank).Clarity.Action, TEXT("The filter is stopped")));
		Tank.Filters[0].CurrentFlowLph = 650.0;
		Carbon.ChemicalLoad = Carbon.ChemicalCapacity;
		TestTrue(TEXT("Carbon used up: the panel says to replace it"), Contains(Build(Tank).Clarity.Action, TEXT("Replace the used-up carbon in the filter (filter panel)")));
		Carbon.ChemicalTarget = EAquariaChemicalTarget::None;
		Carbon.ChemicalLoad = 0.0;
		TestTrue(TEXT("A chemical slot taking up nothing: the panel says to put in the tank's medium for the tint"), Contains(Build(Tank).Clarity.Action, TEXT("Put carbon in the filter's chemical slot")));
		{
			FAquariaWaterViewInput NoCatalog = Input;
			NoCatalog.MediaCatalog = nullptr;
			NoCatalog.Tank = &Tank;
			TestTrue(TEXT("...but only if the tank offers one"), Contains(AquariaWaterView::Build(NoCatalog).Clarity.Action, TEXT("Water changes lighten it over the weeks")));
		}
		Carbon.ChemicalTarget = EAquariaChemicalTarget::Ammonia;
		Carbon.MediaId = TEXT("media.zeolite");
		Carbon.ChemicalLoad = 0.1 * Carbon.ChemicalCapacity;
		TestTrue(TEXT("Zeolite in the slot: the panel says it does not take up the tint, and to swap once the ammonia is under control"),
			Contains(Build(Tank).Clarity.Action, TEXT("The filter's chemical slot holds zeolite, which does not take up the tint: once the ammonia is under control, swap it for carbon")));
		Carbon.ChemicalTarget = EAquariaChemicalTarget::None;
		Carbon.MediaId = TEXT("media.carbon");
		Carbon.ChemicalLoad = 0.0;

		// A tint and particles together, neither hazy alone: the particles are named, the tint too.
		Tank.Water.SuspendedInertMg = -FMath::Loge(0.92) * Tuning.ClaritySolidsScaleMgPerL * Tank.Water.VolumeL;
		SetTint(Tank, 0.92);
		const FAquariaWaterView View = Build(Tank);
		TestTrue(TEXT("A tint with particles: hazy"), View.Clarity.Band == EAquariaWaterBand::Caution);
		TestTrue(TEXT("...the particles named, the tint too"), Contains(View.Clarity.Explanation, TEXT("cloudy with suspended particles")) && Contains(View.Clarity.Explanation, TEXT("Dissolved organics also tint it yellow-brown.")));
		TestTrue(TEXT("...with an action for each"), Contains(View.Clarity.Action, TEXT("Feed less")) && Contains(View.Clarity.Action, TEXT("For the tint: Put carbon")));

		// Particles alone just short of hazy, algae and tint hardly noticeable: only the particles are named.
		Tank.Water.SuspendedInertMg = -FMath::Loge(0.86) * Tuning.ClaritySolidsScaleMgPerL * Tank.Water.VolumeL;
		SetTint(Tank, 0.985);
		const FAquariaWaterView Particles = Build(Tank);
		TestTrue(TEXT("Only the causes that dim the water noticeably are named"), Particles.Clarity.Band == EAquariaWaterBand::Caution
			&& Contains(Particles.Clarity.Explanation, TEXT("cloudy with suspended particles")) && !Contains(Particles.Clarity.Explanation, TEXT("Both"))
			&& !Contains(Particles.Clarity.Action, TEXT("plants")) && !Contains(Particles.Clarity.Explanation, TEXT("also tint")));
	}

	// Ammonia while the bacteria are young (M33: 13.5 of the 20 mg N a day that counts as cycled):
	// zeolite can help, and the panel says what it does.
	{
		FAquariaTankState Tank = MakeCleanTank(*WithCarbon);
		SetReadings(Tank, 0.6, 0.0, 10.0);
		FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.1, 0.05);
		auto AmmoniaText = [&]()
		{
			const FAquariaWaterView View = Build(Tank);
			const FAquariaWaterParameterView* Found = View.Find(EAquariaWaterReading::Ammonia);
			return Found ? Found->Explanation.ToString() : FString();
		};
		TestTrue(TEXT("With carbon in the chemical slot, the panel suggests zeolite meanwhile"), AmmoniaText().Contains(TEXT("Meanwhile, zeolite in the filter's chemical slot can hold ammonia down")));
		FAquariaMediaSlotState& Slot = Tank.Filters[0].MediaSlots[2];
		Slot.ChemicalTarget = EAquariaChemicalTarget::Ammonia;
		Slot.ChemicalCapacity = 300.0;
		Slot.ChemicalLoad = 30.0;
		Slot.MediaId = TEXT("media.zeolite");
		TestTrue(TEXT("Zeolite in: the panel says it takes some up until it is used up"), AmmoniaText().Contains(TEXT("The zeolite in the filter takes some up until it is used up."))
			&& !AmmoniaText().Contains(TEXT("can hold ammonia down")));
		Slot.ChemicalLoad = 300.0;
		TestTrue(TEXT("Zeolite used up: the panel says so, without suggesting zeolite again"), AmmoniaText().Contains(TEXT("The zeolite in the filter is used up and takes up no more."))
			&& !AmmoniaText().Contains(TEXT("can hold ammonia down")));
		Slot.ChemicalLoad = 30.0;
		Tank.Filters[0].bPowered = false;
		TestTrue(TEXT("A stopped filter's zeolite takes nothing up, and the panel does not claim it does"), AmmoniaText().Contains(TEXT("The filter is not running"))
			&& !AmmoniaText().Contains(TEXT("takes some up")));
		FAquariaTankState NoSlot = MakeCleanTank(*Plain);
		SetReadings(NoSlot, 0.6, 0.0, 10.0);
		FAquariaTankSimulator::SetBacterialMaturity(NoSlot.Filters[0], 0.1, 0.05);
		const FAquariaWaterView View = Build(NoSlot);
		const FAquariaWaterParameterView* Bare = View.Find(EAquariaWaterReading::Ammonia);
		TestTrue(TEXT("Without a chemical slot, zeolite is not suggested"), Bare && !Bare->Explanation.ToString().Contains(TEXT("Zeolite")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishViewTest, "Aquaria.UI.Panels.FishView", AquariaTest::Flags)

bool FAquariaFishViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaWaterGuidance Guidance;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->SocialGroupMinimum = 6;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Loach = AquariaTest::MakeSpecies(TEXT("species.loach"), 8.0, 5.0, 0.0, 0.3);
	Loach->CommonName = FText::FromString(TEXT("Loach"));

	FAquariaTankState Tank = MakeCleanTank(*Model);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), TEXT("species.tetra"), 0.4, 0.2);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 2), TEXT("species.loach"), 5.0, 0.9);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 3), TEXT("species.tetra"), 0.4, 0.5);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 4), TEXT("species.unknown_fish"), 1.0, 0.1);
	// The tank's species table, as the tank actor fills it from the content (the unknown fish has none).
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies(), Loach->MakeTankSpecies() });

	FAquariaFishViewInput Input;
	TestEqual(TEXT("Without a tank the list is empty"), AquariaFishView::BuildList(Input).Num(), 0);
	Input.Tank = &Tank;
	Input.Guidance = &Guidance;
	Input.Species = { Tetra.Get(), nullptr, Loach.Get() };

	const TArray<FAquariaFishListEntry> List = AquariaFishView::BuildList(Input);
	if (!TestEqual(TEXT("Every fish is listed"), List.Num(), 4))
	{
		return false;
	}
	TestEqual(TEXT("Names count within a species"), List[2].Name.ToString(), FString(TEXT("Tetra 2")));
	TestEqual(TEXT("...separately per species"), List[1].Name.ToString(), FString(TEXT("Loach 1")));
	TestEqual(TEXT("A fish without species data is named from its id"), List[3].Name.ToString(), FString(TEXT("Unknown fish 1")));
	TestTrue(TEXT("The list keeps the stable ids"), List[1].FishId == FGuid(1, 0, 0, 2));
	TestEqual(TEXT("A hungry loach says so"), List[1].Status.ToString(), FString(TEXT("Hungry")));
	TestEqual(TEXT("Two tetras of the six they need: group too small"), List[0].Status.ToString(), FString(TEXT("Group too small")));

	FAquariaFishDetailView Detail = AquariaFishView::BuildDetail(Input, FGuid(9, 9, 9, 9));
	TestFalse(TEXT("An unknown id finds no fish"), Detail.bFound);
	TestFalse(TEXT("An invalid id finds no fish"), AquariaFishView::BuildDetail(Input, FGuid()).bFound);

	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 3));
	TestTrue(TEXT("The fish is found"), Detail.bFound);
	TestEqual(TEXT("Its name"), Detail.Name.ToString(), FString(TEXT("Tetra 2")));
	TestEqual(TEXT("Its species with the scientific name"), Detail.Species.ToString(), FString(TEXT("Tetra · Testus fishus")));
	TestEqual(TEXT("Its short id"), Detail.Identity.ToString(), FString(TEXT("Fish 00000001")));
	TestTrue(TEXT("Group too small is a caution"), Detail.Band == EAquariaWaterBand::Caution);
	const FAquariaFishFact* Group = Detail.Needs.FindByPredicate([](const FAquariaFishFact& F) { return F.Label.ToString() == TEXT("Group"); });
	TestTrue(TEXT("The group need counts the tetras"), Group && Group->Band == EAquariaWaterBand::Caution && Contains(Group->Value, TEXT("2 of its kind here")));
	TestTrue(TEXT("A suggestion explains the group"), Detail.Suggestions.ContainsByPredicate([](const FText& S) { return S.ToString().Contains(TEXT("group of 6 or more; the tank has 2")); }));
	TestTrue(TEXT("Placeholder data is labelled"), Detail.Profile.ContainsByPredicate([](const FAquariaFishFact& F) { return F.Value.ToString().Contains(TEXT("Placeholder")); }));
	TestTrue(TEXT("How health works is said, with the simulation's thresholds"), Contains(Detail.HealthNote, TEXT("Above 50% stress")) && Contains(Detail.HealthNote, TEXT("below 25%")));
	TestTrue(TEXT("A calm, healthy fish says so"), Detail.Condition.Num() >= 3 && Detail.Condition[0].Band == EAquariaWaterBand::Safe && Contains(Detail.Condition[0].Value, TEXT("100% · steady"))
		&& Detail.Condition[1].Band == EAquariaWaterBand::Safe && Contains(Detail.Condition[1].Value, TEXT("calm, rising")));
	TestTrue(TEXT("...and lists what will stress it: its group is too small"), Detail.Condition.ContainsByPredicate([](const FAquariaFishFact& F)
		{ return F.Label.ToString() == TEXT("Stress: Small group") && F.Value.ToString().Contains(TEXT("2 of its kind here, it needs 6")); }));
	TestEqual(TEXT("The care notes come from the species"), Detail.CareNotes.ToString(), FString(TEXT("Test notes.")));

	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 2));
	TestTrue(TEXT("The hungry loach is a caution"), Detail.Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("...with a feeding suggestion"), Detail.Suggestions.Num() > 0 && Contains(Detail.Suggestions[0], TEXT("hungry")));

	// Water outside the species' range, and harmful chemistry, come first.
	Tank.Water.TemperatureC = 31.0;
	SetReadings(Tank, 1.5, 0.0, 0.0);
	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 2));
	TestTrue(TEXT("31 °C (3 °C above 28) is danger"), Detail.Band == EAquariaWaterBand::Danger);
	TestTrue(TEXT("The first suggestion is about the water"), Detail.Suggestions.Num() >= 2 && Contains(Detail.Suggestions[0], TEXT("water panel")));
	TestTrue(TEXT("Then the temperature, with the species' range"), Contains(Detail.Suggestions[1], TEXT("tolerates 22-28 °C")));
	TestEqual(TEXT("Harmful water leads the list status"), AquariaFishView::BuildList(Input)[1].Status.ToString(), FString(TEXT("Water harmful")));

	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 4));
	TestTrue(TEXT("A fish without species data still shows"), Detail.bFound && Detail.Profile.Num() == 1 && Contains(Detail.Profile[0].Value, TEXT("No species data")));

	// Health and stress, from the simulation's own rules.
	const FAquariaSimTuning Tuning;
	Input.Tuning = &Tuning;
	Tank.Water.TemperatureC = 25.0;
	SetReadings(Tank, 0.0, 0.0, 0.0);
	Tank.Fish[2].Stress = 0.7;
	Tank.Fish[2].Health = 0.5;
	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 3));
	if (TestTrue(TEXT("A stressed fish shows health, stress and a cause"), Detail.Condition.Num() >= 3))
	{
		TestTrue(TEXT("Half health is a caution, losing health with an estimate of the time left"), Detail.Condition[0].Band == EAquariaWaterBand::Caution
			&& Contains(Detail.Condition[0].Value, TEXT("50% · losing about")) && Contains(Detail.Condition[0].Value, TEXT("it dies in about")));
		TestTrue(TEXT("70% stress is danger, and eases toward its causes"), Detail.Condition[1].Band == EAquariaWaterBand::Danger
			&& Contains(Detail.Condition[1].Value, TEXT("70% · high enough to harm it, easing")));
	}
	TestTrue(TEXT("Danger leads the fish's band"), Detail.Band == EAquariaWaterBand::Danger);
	TestTrue(TEXT("The first suggestion names the main cause and what to do"), Detail.Suggestions.Num() > 0
		&& Contains(Detail.Suggestions[0], TEXT("losing health, mostly from a group too small: keep more of its kind together")));
	TestEqual(TEXT("The list says it is losing health, and why"), AquariaFishView::BuildList(Input)[2].Status.ToString(), FString(TEXT("Losing health: a group too small")));

	// Harmed by ammonia that is gone since: its stress still eases, and the panel names what harmed it.
	Tank.Fish[2].HarmCause = EAquariaStressor::Ammonia;
	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 3));
	TestEqual(TEXT("The list names what harmed it, not its largest stressor now"), AquariaFishView::BuildList(Input)[2].Status.ToString(), FString(TEXT("Losing health: ammonia")));
	TestTrue(TEXT("...and the first suggestion says its stress is easing and to keep the water as it is"), Detail.Suggestions.Num() > 0
		&& Contains(Detail.Suggestions[0], TEXT("Its stress from ammonia is easing, but it keeps losing health until its stress falls below 50%")));
	Tank.Fish[2].HarmCause = EAquariaStressor::None;

	// Ammonia is more toxic in alkaline water: the cause says so.
	Tank.Water.Ph = 8.0;
	SetReadings(Tank, 1.0, 0.0, 0.0);
	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 1));
	const FAquariaFishFact* Ammonia = Detail.Condition.FindByPredicate([](const FAquariaFishFact& F) { return F.Label.ToString() == TEXT("Stress: Ammonia"); });
	TestTrue(TEXT("The ammonia cause gives the reading and how pH raises its harm"), Ammonia && Contains(Ammonia->Value, TEXT("1 mg/L of ammonia")) && Contains(Ammonia->Value, TEXT("as harmful as at pH 7.5 and 25 °C")));
	TestTrue(TEXT("...and it is the largest cause, listed first"), Detail.Condition.Num() >= 3 && Detail.Condition[2].Label.ToString() == TEXT("Stress: Ammonia"));
	Tank.Water.Ph = 7.0;
	SetReadings(Tank, 0.0, 0.0, 0.0);

	// An aggressive, bigger tankmate: the simulation's table says so, and the panel names it.
	Loach->Temperament = EAquariaTemperament::Aggressive;
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies(), Loach->MakeTankSpecies() });
	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 1));
	TestTrue(TEXT("The tetra is harassed by the loach"), Detail.Condition.ContainsByPredicate([](const FAquariaFishFact& F)
		{ return F.Label.ToString() == TEXT("Stress: Tankmates") && F.Value.ToString().Contains(TEXT("harassed by Loach")); }));
	TestTrue(TEXT("...with advice naming it"), Detail.Suggestions.ContainsByPredicate([](const FText& S) { return S.ToString().Contains(TEXT("Loach harass it")); }));
	const FAquariaFishCompatibilityView Compatibility = AquariaFishView::BuildCompatibility(Input);
	TestTrue(TEXT("The compatibility view sees the clash as danger"), Compatibility.Band == EAquariaWaterBand::Danger
		&& Compatibility.Facts.ContainsByPredicate([](const FAquariaFishFact& F) { return F.Label.ToString() == TEXT("Temperament") && F.Value.ToString().Contains(TEXT("Loach harass Tetra")); }));
	TestTrue(TEXT("...and the shared temperature range"), Compatibility.Facts.ContainsByPredicate([](const FAquariaFishFact& F)
		{ return F.Label.ToString() == TEXT("Temperature") && F.Band == EAquariaWaterBand::Safe && F.Value.ToString().Contains(TEXT("All species tolerate 22-28 °C")); }));
	TestTrue(TEXT("...and the small group"), Compatibility.Facts.ContainsByPredicate([](const FAquariaFishFact& F)
		{ return F.Label.ToString() == TEXT("Groups") && F.Band == EAquariaWaterBand::Caution && F.Value.ToString().Contains(TEXT("Tetra 2 of 6")); }));
	Loach->Sim.TemperatureC = FAquariaToleranceRange(29.0, 32.0, 30.0);
	FAquariaTankSimulator::SetSpecies(Tank, { Loach->MakeTankSpecies() });
	TestTrue(TEXT("Species with no temperature in common are a danger"), AquariaFishView::BuildCompatibility(Input).Facts.ContainsByPredicate([](const FAquariaFishFact& F)
		{ return F.Label.ToString() == TEXT("Temperature") && F.Band == EAquariaWaterBand::Danger && F.Value.ToString().Contains(TEXT("No level suits every species")); }));

	// A dead fish: listed after the living, with what killed it and what to do.
	FAquariaDeadFish& Dead = Tank.DeadFish.AddDefaulted_GetRef();
	Dead.FishId = FGuid(1, 0, 0, 7);
	Dead.SpeciesId = TEXT("species.tetra");
	Dead.BodyMassG = 0.4;
	Dead.RemainingMg = 0.5 * 0.4 * 1000.0 * Tuning.FishBodyDryMassFraction;
	Dead.DiedAtSimSeconds = Tank.SimTimeSeconds;
	Dead.Cause = EAquariaStressor::Nitrite;
	Tank.SimTimeSeconds += 3.0 * 3600.0;
	const TArray<FAquariaFishListEntry> WithDead = AquariaFishView::BuildList(Input);
	TestTrue(TEXT("The dead fish is listed last, as dead"), WithDead.Num() == 5 && WithDead[4].bDead && WithDead[4].Band == EAquariaWaterBand::Danger
		&& WithDead[4].Name.ToString() == TEXT("Tetra 1 (dead)") && WithDead[4].Status.ToString() == TEXT("Dead"));
	Detail = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 7));
	TestTrue(TEXT("Its detail is found and marked dead"), Detail.bFound && Detail.bDead && Detail.Band == EAquariaWaterBand::Danger && Detail.Needs.IsEmpty());
	TestTrue(TEXT("...saying when and of what it died"), Detail.Condition.Num() == 2 && Contains(Detail.Condition[0].Value, TEXT("3 h ago, of nitrite poisoning")));
	TestTrue(TEXT("...and how much of it is left to rot"), Detail.Condition.Num() == 2 && Contains(Detail.Condition[1].Value, TEXT("50% left, rotting into ammonia")));
	TestTrue(TEXT("...to take it out, and how to protect the others"), Detail.Suggestions.Num() == 2 && Contains(Detail.Suggestions[0], TEXT("Take the dead fish out"))
		&& Contains(Detail.Suggestions[1], TEXT("To protect the others: change some water now")));
	const FAquariaFishSummaryView Summary = AquariaFishView::BuildSummary(Input);
	TestTrue(TEXT("The summary counts the living and the dead"), Summary.Living == 4 && Summary.Dead == 1 && Summary.bCanRemoveDead && Summary.Band == EAquariaWaterBand::Danger);
	TestEqual(TEXT("...for the chip"), Summary.ChipLabel.ToString(), FString(TEXT("Fish 4 · 1 dead")));
	TestTrue(TEXT("...and says what to do"), Contains(Summary.DeadAdvice, TEXT("A dead fish is in the tank: take it out")));
	TestEqual(TEXT("Each cause of death reads as a cause"), AquariaFishView::CauseOfDeath(EAquariaStressor::Oxygen).ToString(), FString(TEXT("lack of oxygen")));
	TestEqual(TEXT("...and an unknown one says so"), AquariaFishView::CauseOfDeath(EAquariaStressor::None).ToString(), FString(TEXT("unknown causes")));
	TestEqual(TEXT("No tank: an empty summary"), AquariaFishView::BuildSummary(FAquariaFishViewInput()).Living, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaConfirmGateTest, "Aquaria.UI.Panels.ConfirmGate", AquariaTest::Flags)

bool FAquariaConfirmGateTest::RunTest(const FString& Parameters)
{
	FAquariaConfirmGate Gate;
	Gate.TimeoutSeconds = 5.0;
	TestFalse(TEXT("The first request only arms"), Gate.Request(TEXT("replace:sponge"), 100.0));
	TestTrue(TEXT("It is armed"), Gate.IsArmed(TEXT("replace:sponge"), 101.0));
	TestTrue(TEXT("A second request within the timeout confirms"), Gate.Request(TEXT("replace:sponge"), 102.0));
	TestFalse(TEXT("Confirming disarms"), Gate.IsArmed(TEXT("replace:sponge"), 102.0));

	TestFalse(TEXT("Arm one action"), Gate.Request(TEXT("replace:sponge"), 200.0));
	TestFalse(TEXT("Another action re-arms instead of confirming"), Gate.Request(TEXT("tap:rings"), 201.0));
	TestFalse(TEXT("...so the first is no longer armed"), Gate.Request(TEXT("replace:sponge"), 202.0));
	TestFalse(TEXT("A confirmation after the timeout only re-arms"), Gate.Request(TEXT("replace:sponge"), 207.5));
	TestFalse(TEXT("A clock that went backwards never confirms"), Gate.Request(TEXT("replace:sponge"), 150.0));
	TestTrue(TEXT("...but confirms normally afterwards"), Gate.Request(TEXT("replace:sponge"), 151.0));

	TestFalse(TEXT("Arm for a double-click"), Gate.Request(TEXT("replace:sponge"), 400.0));
	TestFalse(TEXT("The second half of a double-click does not confirm"), Gate.Request(TEXT("replace:sponge"), 400.1));
	TestTrue(TEXT("...and leaves the action armed"), Gate.IsArmed(TEXT("replace:sponge"), 400.2));
	TestTrue(TEXT("A deliberate second click confirms (timed from the first click)"), Gate.Request(TEXT("replace:sponge"), 400.5));
	Gate.Request(TEXT("tap:rings"), 300.0);
	Gate.Reset();
	TestFalse(TEXT("Reset disarms"), Gate.Request(TEXT("tap:rings"), 300.5));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaConstructionViewTest, "Aquaria.UI.Panels.ConstructionView", AquariaTest::Flags)

bool FAquariaConstructionViewTest::RunTest(const FString& Parameters)
{
	const AquariaTest::FTestScape Scape;
	const FAquariaTankGeometry Geometry;
	auto Texts = [](const TArray<FAquariaScapeFact>& Facts)
	{
		TArray<FString> Out;
		for (const FAquariaScapeFact& Fact : Facts)
		{
			Out.Add(Fact.Label.ToString() + TEXT(": ") + Fact.Value.ToString());
		}
		return Out;
	};

	// Outside construction mode nothing is shown.
	FAquariaConstructionViewInput Input;
	Input.Catalog = Scape.Catalog.Get();
	const FAquariaConstructionView Off = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("Outside construction mode the view is empty"), !Off.bActive && Off.Categories.IsEmpty() && !Off.bHasSubject && Off.Instruction.IsEmpty());

	// Construction mode with nothing in hand: the catalog by category, and what to do.
	const FAquariaScapeItemState Stone = Scape.MakeItem(*Scape.Stone, 0.0, 0.0, 1.2, 30.0);
	const FAquariaScapeItemState Fern = Scape.MakeItem(*Scape.Fern, -8.0, 30.0);
	Input.bActive = true;
	Input.Geometry = &Geometry;
	Input.Items = { Stone, Fern };
	FAquariaConstructionView View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("In construction mode the view is shown"), View.bActive && View.Tool == EAquariaBuildTool::Select);
	if (TestEqual(TEXT("Categories with items are listed, in a fixed order"), View.Categories.Num(), 3))
	{
		TestTrue(TEXT("...rocks first, in the catalog's order"), View.Categories[0].Category == EAquariaScapeCategory::Rock && View.Categories[0].Title.ToString() == TEXT("Rocks")
			&& View.Categories[0].Items.Num() == 2 && View.Categories[0].Items[0].DefinitionId == Scape.Stone->ItemId && View.Categories[0].Items[1].DefinitionId == Scape.Slab->ItemId);
		TestTrue(TEXT("...then driftwood"), View.Categories[1].Category == EAquariaScapeCategory::Driftwood && View.Categories[1].Items.Num() == 1);
		TestTrue(TEXT("...then plants (no decorations: the catalog has none)"), View.Categories[2].Title.ToString() == TEXT("Plants") && View.Categories[2].Items.Num() == 3);
		const FAquariaScapeCardView& StoneCard = View.Categories[0].Items[0];
		TestEqual(TEXT("A card shows the item's name"), StoneCard.Name.ToString(), FString(TEXT("test stone")));
		TestEqual(TEXT("...its size at scale 1, width x depth x height"), StoneCard.Detail.ToString(), FString(TEXT("10 x 10 x 8.5 cm")));
		TestEqual(TEXT("A branch's length is its width"), View.Categories[1].Items[0].Detail.ToString(), FString(TEXT("30 x 6 x 6 cm")));
		TestEqual(TEXT("A plant's card says where it usually goes"), View.Categories[2].Items[0].Detail.ToString(), FString(TEXT("Midground · 12 x 12 x 15 cm")));
		TestTrue(TEXT("...and carries the description and colour"), StoneCard.Description.ToString() == TEXT("A test item.") && StoneCard.Color == Scape.Stone->Color);
		TestFalse(TEXT("Nothing is in hand"), StoneCard.bInHand);
	}
	TestTrue(TEXT("It says what to do"), View.Instruction.ToString().StartsWith(TEXT("Pick an item to place")));
	TestTrue(TEXT("Without a selection there is no subject, and nothing to turn, move or remove"), !View.bHasSubject && !View.bCanAdjust && !View.bCanMove && !View.bCanDelete);
	TestEqual(TEXT("The items are counted against the limit"), View.ItemCount.ToString(), FString(TEXT("2 of 48 items")));
	TestFalse(TEXT("...far from it"), View.bFull);
	TestEqual(TEXT("Snapping's steps are named"), View.SnapDetail.ToString(), FString(TEXT("1 cm grid, 15° turns, 0.1x sizes")));
	TestTrue(TEXT("The keys are listed"), View.KeysHint.ToString().Contains(TEXT("Ctrl+Z undo")));

	Input.bSnap = false;
	Input.bCanUndo = true;
	View = AquariaConstructionView::Build(Input);
	TestEqual(TEXT("Without snapping, the fine steps are named"), View.SnapDetail.ToString(), FString(TEXT("Fine steps: 0.2 cm, 1°, 0.02x")));
	TestTrue(TEXT("Undo and redo follow the history"), View.bCanUndo && !View.bCanRedo);

	// The selected stone: its facts, and every command but placing.
	Input.SelectedItemId = Stone.ItemId;
	View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("The selected item is the subject"), View.bHasSubject && !View.bSubjectInHand && View.SubjectName.ToString() == TEXT("test stone") && View.SubjectKind.ToString() == TEXT("Rock"));
	TestTrue(TEXT("...placed"), View.SubjectBand == EAquariaWaterBand::Safe && View.SubjectStatus.ToString() == TEXT("Placed") && View.Problems.IsEmpty());
	const TArray<FString> StoneFacts = Texts(View.Facts);
	const TArray<FString> ExpectedFacts = {
		TEXT("Size: 12 x 12 x 10.2 cm (width x depth x height)"),
		TEXT("Scale: 1.2x (from 0.5x to 2.5x)"),
		TEXT("Turned: 30°"),
		TEXT("Position: 60 cm from the left glass, 22.5 cm from the front") };
	if (!TestTrue(TEXT("...with its size, scale, turn and position"), StoneFacts == ExpectedFacts))
	{
		AddInfo(TEXT("Facts shown: ") + FString::Join(StoneFacts, TEXT(" | ")));
	}
	TestTrue(TEXT("...and its description"), View.Description.ToString() == TEXT("A test item."));
	TestTrue(TEXT("It can be turned, sized, nudged, moved and removed"), View.bCanAdjust && View.bCanNudge && View.bCanMove && View.bCanDelete);
	TestTrue(TEXT("The hint names those commands"), View.Instruction.ToString().Contains(TEXT("move it (M)")));
	Input.SelectedItemId = Fern.ItemId;
	View = AquariaConstructionView::Build(Input);
	TestEqual(TEXT("A plant's kind says where it usually goes"), View.SubjectKind.ToString(), FString(TEXT("Plant · Midground")));
	Input.SelectedItemId = FGuid::NewGuid();
	View = AquariaConstructionView::Build(Input);
	TestFalse(TEXT("A selection that is not in the tank is no subject"), View.bHasSubject || View.bCanMove || View.bCanDelete);

	// A new fern in hand: no place until the cursor points at the floor.
	Input.SelectedItemId.Invalidate();
	Input.Tool = EAquariaBuildTool::Place;
	Input.Ghost = Scape.MakeItem(*Scape.Fern, 10.0, -20.0);
	Input.bGhostShown = false;
	View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("The fern's card is marked as in hand"), View.Categories.Num() == 3 && View.Categories[2].Items[0].bInHand && !View.Categories[0].Items[0].bInHand);
	TestTrue(TEXT("The item in hand is the subject"), View.bHasSubject && View.bSubjectInHand && View.SubjectName.ToString() == TEXT("test fern"));
	TestTrue(TEXT("...with no place yet"), View.SubjectBand == EAquariaWaterBand::Unknown && View.SubjectStatus.ToString() == TEXT("No place yet"));
	TestTrue(TEXT("...and no position"), View.Facts.Num() == 3 && !Texts(View.Facts).ContainsByPredicate([](const FString& Fact) { return Fact.StartsWith(TEXT("Position")); }));
	TestEqual(TEXT("...saying where to point"), View.Instruction.ToString(), FString(TEXT("Point at the tank's floor to place test fern.")));
	TestTrue(TEXT("It can be turned and sized, not moved or removed"), View.bCanAdjust && !View.bCanMove && !View.bCanDelete);
	TestFalse(TEXT("...nor nudged from the panel (the cursor would leave the tank)"), View.bCanNudge);

	// Where it fits, and where it doesn't (with the rules' reasons).
	FAquariaScapeContext Context;
	Context.Geometry = Geometry;
	Context.Catalog = Scape.Catalog.Get();
	Context.Items = Input.Items;
	FAquariaScapeCheck Check = AquariaScapePlacement::Check(Context, Input.Ghost);
	Input.bGhostShown = true;
	Input.Check = &Check;
	View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("Where it may stand, it fits"), Check.IsValid() && View.SubjectBand == EAquariaWaterBand::Safe && View.SubjectStatus.ToString() == TEXT("Fits here") && View.Problems.IsEmpty());
	TestTrue(TEXT("...shown where it would stand"), Texts(View.Facts).Contains(TEXT("Position: 40 cm from the left glass, 32.5 cm from the front")));
	TestTrue(TEXT("...and a click places it"), View.Instruction.ToString().StartsWith(TEXT("Click to place test fern")));
	Input.Ghost = Scape.MakeItem(*Scape.Slab, 0.0, 0.0);
	Check = AquariaScapePlacement::Check(Context, Input.Ghost);
	View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("On the stone, a slab can't stand"), !Check.IsValid() && View.SubjectBand == EAquariaWaterBand::Danger && View.SubjectStatus.ToString() == TEXT("Can't stand here"));
	TestTrue(TEXT("...for the rules' reasons"), View.Problems.Num() == Check.Reasons.Num() && View.Problems.Num() > 0 && View.Problems[0].ToString() == Check.Reasons[0].ToString());
	TestTrue(TEXT("...which the hint says"), View.Instruction.ToString().Contains(TEXT("can't stand here")));

	// Moving the selected stone: it can be removed, not picked up again.
	Input.Tool = EAquariaBuildTool::Move;
	Input.SelectedItemId = Stone.ItemId;
	Input.Ghost = Stone;
	Input.Ghost.PositionCm.Y = 20.0;
	Context.Items = { Fern };
	Check = AquariaScapePlacement::Check(Context, Input.Ghost);
	View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("The stone being moved is the subject"), View.bSubjectInHand && View.SubjectName.ToString() == TEXT("test stone") && View.SubjectStatus.ToString() == TEXT("Fits here"));
	TestTrue(TEXT("...and the hint says how to put it back"), View.Instruction.ToString().Contains(TEXT("Esc puts it back")));
	TestTrue(TEXT("...it can be removed, not picked up again"), View.bCanDelete && !View.bCanMove && View.bCanAdjust);
	TestFalse(TEXT("No card is in hand while moving"), View.Categories[0].Items[0].bInHand);

	// An item of a definition the catalog lacks, and a full tank.
	Input.Tool = EAquariaBuildTool::Select;
	FAquariaScapeItemState Unknown = Scape.MakeItem(*Scape.Stone, 10.0, 40.0);
	Unknown.DefinitionId = TEXT("scape.gone");
	Input.Items = { Unknown };
	Input.SelectedItemId = Unknown.ItemId;
	View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("An unknown item is named from its id and can't be adjusted"), View.bHasSubject && View.SubjectName.ToString() == TEXT("Gone") && !View.bCanAdjust && View.Facts.IsEmpty() && View.bCanDelete);
	Input.Items.Init(Stone, AquariaScapePlacement::MaxItemsPerTank);
	Input.SelectedItemId.Invalidate();
	View = AquariaConstructionView::Build(Input);
	TestTrue(TEXT("A full tank says so"), View.bFull && View.ItemCount.ToString() == TEXT("48 of 48 items"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPlantViewTest, "Aquaria.UI.Panels.PlantView", AquariaTest::Flags)

bool FAquariaPlantViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const AquariaTest::FTestScape Scape;
	// CO2 is set aside (plants take almost none to grow at their best) until its own check below,
	// so the percentages here follow light, nitrogen and temperature alone.
	FAquariaSimTuning Tuning;
	Tuning.PlantCarbonDioxideHalfSaturationMgPerL = 1e-9;
	const double Day = AquariaUnits::SecondsPerDay;
	const double Hour = AquariaUnits::SecondsPerHour;
	auto Find = [](const FAquariaPlantsView& View, const FGuid& ItemId) -> const FAquariaPlantEntryView*
	{
		return View.Plants.FindByPredicate([&ItemId](const FAquariaPlantEntryView& Entry) { return Entry.ItemId == ItemId; });
	};

	// The clock and the light.
	TestEqual(TEXT("Hours as a clock"), AquariaPlantView::HourText(9.5).ToString(), FString(TEXT("09:30")));
	TestEqual(TEXT("...wrapped into the day"), AquariaPlantView::HourText(24.0).ToString(), FString(TEXT("00:00")));
	TestEqual(TEXT("...also backwards"), AquariaPlantView::HourText(-1.0).ToString(), FString(TEXT("23:00")));
	{
		FAquariaTankState Clock = FAquariaTankSimulator::MakeTank(FGuid::NewGuid(), 100.0, 25.0, 7.0, 2.0);
		TestEqual(TEXT("A tank without a light is dark all day"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light off all day")));
		FAquariaLightState& Light = FAquariaTankSimulator::InstallLight(Clock, MakeLightSpec(), FGuid::NewGuid(), 10.0, 20.0);
		TestEqual(TEXT("At the start of a game (09:00) the light is off until 10:00"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light off until 10:00")));
		Clock.SimTimeSeconds = 2.0 * Hour;
		TestEqual(TEXT("At 11:00 it is on until 20:00"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light on until 20:00")));
		Clock.SimTimeSeconds = 14.0 * Hour;
		Light.OnHour = 20.0;
		Light.OffHour = 6.0;
		TestEqual(TEXT("A timer over midnight"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light on until 06:00")));
		Light.OffHour = 20.0;
		TestEqual(TEXT("On and off at the same hour: never on"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light off all day")));
		Light.OnHour = 0.0;
		Light.OffHour = 24.0;
		TestEqual(TEXT("On from 00:00 to 24:00: always on"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light on all day")));
		Light.OnHour = 24.0;
		Light.OffHour = 0.0;
		TestEqual(TEXT("On at 24:00 and off at 00:00: never on"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light off all day")));
		Light.OnHour = 10.0;
		Light.OffHour = 20.0;
		Light.bPowered = false;
		Clock.SimTimeSeconds = 2.0 * Hour;
		TestEqual(TEXT("A switched-off light is off all day"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light off all day")));
		Light.bPowered = true;
		FAquariaTankSimulator::InstallLight(Clock, MakeLightSpec(0.5), FGuid::NewGuid(), 18.0, 22.0);
		TestEqual(TEXT("Two lights: on until the last goes off"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light on until 22:00")));
		Clock.SimTimeSeconds = 14.0 * Hour; // 23:00
		TestEqual(TEXT("...and off until the first comes on"), AquariaPlantView::LightSchedule(Clock).ToString(), FString(TEXT("Light off until 10:00")));
	}

	FAquariaPlantViewInput Input;
	FAquariaPlantsView View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("Without a tank there is nothing to show, and the panel says so"), !View.bHasTank && Contains(View.Summary, TEXT("No running aquarium")));

	FAquariaTankState Tank = MakeCleanTank(*Model);
	SetReadings(Tank, 0.0, 0.0, 10.0);
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Scape.Catalog.Get();
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("A tank without plants says how to plant"), View.bHasTank && View.Plants.IsEmpty() && Contains(View.Summary, TEXT("construction mode")) && View.Effects.IsEmpty());
	TestTrue(TEXT("...and still shows the light"), Contains(View.Light, TEXT("Light off until 10:00")) && !View.bLightOn);

	// Two ferns (one half grown, one overgrown), a full-grown grass and a stone, on day 3 at 11:00.
	const FAquariaPlantSpec Spec; // grows best at 20-28 degC, light half-saturation 0.25
	const FAquariaScapeItemState FernA = Scape.MakeItem(*Scape.Fern, 0.0, -20.0);
	const FAquariaScapeItemState Stone = Scape.MakeItem(*Scape.Stone, 0.0, 0.0);
	const FAquariaScapeItemState FernB = Scape.MakeItem(*Scape.Fern, 0.0, 20.0);
	const FAquariaScapeItemState Grass = Scape.MakeItem(*Scape.Grass, 15.0, 40.0);
	Tank.ScapeItems = { FernA, Stone, FernB, Grass };
	FAquariaTankSimulator::AddPlant(Tank, FernA.ItemId, Spec, 1.0, 0.5);
	FAquariaTankSimulator::AddPlant(Tank, FernB.ItemId, Spec, 1.0, 1.3);
	FAquariaTankSimulator::AddPlant(Tank, Grass.ItemId, Spec, 1.0, 1.0);
	Tank.SimTimeSeconds = 2.0 * Day + 2.0 * Hour;
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("The light is on until 20:00"), View.bLightOn && View.Light.ToString() == TEXT("Light on until 20:00"));
	if (TestEqual(TEXT("Every plant is listed, the stone not"), View.Plants.Num(), 3))
	{
		TestTrue(TEXT("...in the aquascape's order, numbered among plants of their kind"), View.Plants[0].Name.ToString() == TEXT("test fern 1")
			&& View.Plants[1].Name.ToString() == TEXT("test fern 2") && View.Plants[2].Name.ToString() == TEXT("test grass 1"));
		const FAquariaPlantEntryView& A = View.Plants[0];
		TestEqual(TEXT("A young plant shows how far it has grown"), A.Size.ToString(), FString(TEXT("50% grown")));
		TestTrue(TEXT("...is growing, which is good"), A.Status.ToString() == TEXT("Growing") && A.Band == EAquariaWaterBand::Safe);
		TestFalse(TEXT("...and is too small to trim"), A.bCanTrim);
		// The light is at full intensity, the best this tank gives; nitrogen (10 mg/L NO3 = 2.26 mg
		// N/L) / (+ 0.2) = 0.919 holds it back: 92%.
		TestTrue(TEXT("Its detail gives the rate and what holds it back"), Contains(A.Detail, TEXT("92% of its best rate")) && Contains(A.Detail, TEXT("held back most by too little nitrogen")));
		if (!Contains(A.Detail, TEXT("92%")))
		{
			AddInfo(A.Detail.ToString());
		}
		const FAquariaPlantEntryView& B = View.Plants[1];
		TestEqual(TEXT("An overgrown plant shows its size beyond 100%"), B.Size.ToString(), FString(TEXT("130% of full size")));
		TestTrue(TEXT("...is a caution"), B.Status.ToString() == TEXT("Overgrown: shedding leaves") && B.Band == EAquariaWaterBand::Caution);
		TestTrue(TEXT("...and says to trim it"), B.bCanTrim && Contains(B.Detail, TEXT("Trim it")));
		const FAquariaPlantEntryView& C = View.Plants[2];
		TestTrue(TEXT("A full-grown plant is good, and may be trimmed"), C.Size.ToString() == TEXT("100% of full size") && C.Status.ToString() == TEXT("Full grown")
			&& C.Band == EAquariaWaterBand::Safe && C.bCanTrim);
	}
	TestTrue(TEXT("The summary counts the overgrown"), View.Summary.ToString() == TEXT("3 plants · 1 overgrown: trim them") && View.Band == EAquariaWaterBand::Caution && View.bCanTrimAny);
	TestTrue(TEXT("The effects explain uptake, night and trimming"), View.Effects.Num() == 3 && Contains(View.Effects[0], TEXT("ammonia first and then nitrate"))
		&& Contains(View.Effects[1], TEXT("At night")) && Contains(View.Effects[2], TEXT("Trimming")));
	Tank.PlantLitterMg = 2500.0;
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("Fallen leaves rotting are reported"), View.Effects.Num() == 4 && Contains(View.Effects[3], TEXT("2.5 g")));

	// Plenty of nitrogen: as fast as this tank's light allows.
	SetReadings(Tank, 0.0, 0.0, 200.0);
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("With plenty of nitrogen a plant grows as fast as it can under this light"), Contains(Find(View, FernA.ItemId)->Detail, TEXT("as fast as it can")));
	SetReadings(Tank, 0.0, 0.0, 10.0);
	// A weak light holds it back: (0.3 / 0.55) / 0.8 = 0.68 of a level-1 light, x 0.919 nitrogen = 63%.
	Tank.Lights[0].Intensity = 0.3;
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("A weak light is what holds it back, and a brighter one is the fix"),
		Contains(Find(View, FernA.ItemId)->Detail, TEXT("63% of its best rate, held back most by a weak light (a brighter light helps: Equipment panel)")));
	Tank.Lights[0].Intensity = 1.0;
	// The same light let through a tint (M11): 30% transmission is the 0.3 light above, and the
	// panel names the tint and what clears it.
	Tank.Water.DissolvedOrganicsMg = -FMath::Loge(0.3) * Tuning.TintScaleMgPerL * Tank.Water.VolumeL;
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("A tint dimming the light is named as what holds it back"), Contains(Find(View, FernA.ItemId)->Detail, TEXT("63% of its best rate, held back most by the light, dimmed by the yellow-brown tint")));
	{
		FAquariaPlantSpec Shade = Spec;
		Shade.LightHalfSaturation = 2.0;
		Tank.FindPlant(FernA.ItemId)->Spec = Shade;
		View = AquariaPlantView::Build(Input);
		TestTrue(TEXT("A plant short of light in tinted water is told the tint dims it"), Contains(Find(View, FernA.ItemId)->Detail, TEXT("the yellow-brown tint in the water dims the light")));
		Tank.FindPlant(FernA.ItemId)->Spec = Spec;
	}
	Tank.Water.DissolvedOrganicsMg = 0.0;
	// A plant that needs more light than the tank gives.
	FAquariaPlantSpec Shade = Spec;
	Shade.LightHalfSaturation = 2.0;
	Tank.FindPlant(FernA.ItemId)->Spec = Shade;
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("A plant needing a brighter light says so"), Find(View, FernA.ItemId)->Status.ToString() == TEXT("Wants more light")
		&& Contains(Find(View, FernA.ItemId)->Detail, TEXT("needs a brighter light")));
	Tank.FindPlant(FernA.ItemId)->Spec = Spec;
	// Trim follows the simulation's rule; past full size the panel mentions the extra leaves.
	FAquariaPlantState& FernAPlant = *Tank.FindPlant(FernA.ItemId);
	const double FernAMass = FernAPlant.DryMassMg;
	FernAPlant.DryMassMg = 0.83 * FernAPlant.FullDryMassMg;
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("A plant just above the trim target may be trimmed, as Trim all would"), Find(View, FernA.ItemId)->bCanTrim
		&& FAquariaTankSimulator::CanTrimPlant(FernAPlant, Tuning));
	FernAPlant.DryMassMg = 1.05 * FernAPlant.FullDryMassMg;
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("Just past full size it is full grown, dropping a few extra leaves"), Find(View, FernA.ItemId)->Status.ToString() == TEXT("Full grown")
		&& Contains(Find(View, FernA.ItemId)->Detail, TEXT("Past full size it drops a few extra leaves")));
	FernAPlant.DryMassMg = FernAMass;

	// Short of nitrogen: no ammonia or nitrate.
	SetReadings(Tank, 0.0, 0.0, 0.0);
	View = AquariaPlantView::Build(Input);
	if (const FAquariaPlantEntryView* A = Find(View, FernA.ItemId))
	{
		TestTrue(TEXT("Without nitrogen a plant is short of it"), A->Status.ToString() == TEXT("Short of nitrogen") && A->Band == EAquariaWaterBand::Caution);
		TestTrue(TEXT("...which its detail names"), Contains(A->Detail, TEXT("too little nitrogen")));
	}
	TestEqual(TEXT("The summary counts the overgrown and those needing care apart"), View.Summary.ToString(), FString(TEXT("3 plants · 1 overgrown, 2 need care")));
	SetReadings(Tank, 0.0, 0.0, 10.0);

	// Temperature.
	Tank.Water.TemperatureC = 17.0;
	View = AquariaPlantView::Build(Input);
	TestEqual(TEXT("A little too cold, it grows slowly"), Find(View, FernA.ItemId)->Status.ToString(), FString(TEXT("Too cold: growing slowly")));
	Tank.Water.TemperatureC = 14.0;
	View = AquariaPlantView::Build(Input);
	TestEqual(TEXT("Far too cold, it does not grow"), Find(View, FernA.ItemId)->Status.ToString(), FString(TEXT("Too cold to grow")));
	TestTrue(TEXT("...and the detail gives its range"), Contains(Find(View, FernA.ItemId)->Detail, TEXT("The water is 14 °C; it grows from 20 to 28 °C.")));
	Tank.Water.TemperatureC = 30.0;
	View = AquariaPlantView::Build(Input);
	TestEqual(TEXT("Too warm, it grows slowly"), Find(View, FernA.ItemId)->Status.ToString(), FString(TEXT("Too warm: growing slowly")));
	Tank.Water.TemperatureC = 25.0;

	// Night, and a new plant.
	Tank.SimTimeSeconds = 2.0 * Day + 13.0 * Hour; // 22:00
	View = AquariaPlantView::Build(Input);
	TestTrue(TEXT("At night a plant rests"), Find(View, FernA.ItemId)->Status.ToString() == TEXT("Resting: the light is off") && Contains(Find(View, FernA.ItemId)->Detail, TEXT("only while the light is on")));
	Tank.SimTimeSeconds = 2.0 * Day + 2.0 * Hour;
	Tank.FindPlant(FernA.ItemId)->PlantedAtSimSeconds = Tank.SimTimeSeconds - Hour;
	View = AquariaPlantView::Build(Input);
	TestEqual(TEXT("A plant set an hour ago is newly planted"), Find(View, FernA.ItemId)->Status.ToString(), FString(TEXT("Newly planted: settling in")));

	// CO2 (M10): with the game's half-saturation, water holding little free CO2 (KH 2 at pH 8.6:
	// about 0.2 mg/L) holds a plant back more than anything else, nitrogen being plentiful. That is
	// normal in a tank without added CO2 and nothing to fix, so the detail names it but the plant
	// does not count as needing care.
	{
		const FAquariaSimTuning WithCarbon;
		Input.Tuning = &WithCarbon;
		SetReadings(Tank, 0.0, 0.0, 200.0);
		const double Ph = Tank.Water.Ph;
		AquariaCarbonate::SetKhAndPh(Tank.Water, 2.0, 8.6);
		View = AquariaPlantView::Build(Input);
		if (const FAquariaPlantEntryView* A = Find(View, FernA.ItemId))
		{
			TestTrue(TEXT("In water with little CO2 a plant still needs no care"), A->Band == EAquariaWaterBand::Safe && !Contains(A->Status, TEXT("CO2")));
			TestTrue(TEXT("...and its detail names what holds it back"), Contains(A->Detail, TEXT("held back most by the little CO2 in the water")));
		}
		AquariaCarbonate::SetKhAndPh(Tank.Water, 2.0, Ph);
		SetReadings(Tank, 0.0, 0.0, 10.0);
		Input.Tuning = &Tuning;
	}

	// Without a catalog, names come from the definition ids.
	Input.Catalog = nullptr;
	View = AquariaPlantView::Build(Input);
	TestEqual(TEXT("Without content a plant is named from its id"), View.Plants[0].Name.ToString(), FString(TEXT("Test fern 1")));

	// The water panel's explanations take plants into account.
	const FAquariaWaterGuidance Guidance;
	FAquariaWaterViewInput WaterInput;
	WaterInput.Tank = &Tank;
	WaterInput.Tuning = &Tuning;
	WaterInput.Guidance = &Guidance;
	const FAquariaWaterView Water = AquariaWaterView::Build(WaterInput);
	const FAquariaWaterParameterView* Nitrate = Water.Find(EAquariaWaterReading::Nitrate);
	const FAquariaWaterParameterView* Oxygen = Water.Find(EAquariaWaterReading::Oxygen);
	const FAquariaWaterParameterView* Ammonia = Water.Find(EAquariaWaterReading::Ammonia);
	TestTrue(TEXT("With plants, nitrate's explanation says plants take some up and the filter still does not remove it"), Nitrate
		&& Contains(Nitrate->Explanation, TEXT("Growing plants take some up")) && Contains(Nitrate->Explanation, TEXT("The filter does not remove it")));
	TestTrue(TEXT("...oxygen's says plants add it by day and use it at night"), Oxygen && Contains(Oxygen->Explanation, TEXT("Plants add oxygen while the light is on")));
	TestTrue(TEXT("...and ammonia's names fallen leaves"), Ammonia && Contains(Ammonia->Explanation, TEXT("fallen plant leaves")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaLightAirAdviceTest, "Aquaria.UI.Panels.AdviceForLightAndAir", AquariaTest::Flags)

bool FAquariaLightAirAdviceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;

	// The water panel (M13): an air pump set off is advice for low oxygen and acid water.
	FAquariaTankState Tank = MakeCleanTank(*Model);
	SetReadings(Tank, 0.0, 0.0, 10.0);
	Tank.Water.DissolvedOxygenMg = 4.0 * Tank.Water.VolumeL;
	FAquariaWaterViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Guidance = &Guidance;
	auto Oxygen = [&]() { const FAquariaWaterView View = AquariaWaterView::Build(Input); const FAquariaWaterParameterView* P = View.Find(EAquariaWaterReading::Oxygen); return P ? *P : FAquariaWaterParameterView(); };
	FAquariaWaterParameterView O2 = Oxygen();
	TestTrue(FString::Printf(TEXT("Without an air pump, low oxygen asks for filter flow (%s)"), *O2.Action.ToString()), O2.Band == EAquariaWaterBand::Caution && Contains(O2.Action, TEXT("Restore filter flow"))
		&& !Contains(O2.Action, TEXT("air pump")) && !Contains(O2.Explanation, TEXT("air pump")));
	FAquariaAirPumpSpec PumpSpec;
	PumpSpec.ModelId = TEXT("air_pump.test");
	PumpSpec.AirflowLph = 150.0;
	PumpSpec.PowerW = 4.0;
	const FGuid PumpId = FAquariaTankSimulator::InstallAirPump(Tank, PumpSpec, FGuid(4, 4, 4, 4), EAquariaAirPumpMode::Off).AirPumpId;
	O2 = Oxygen();
	TestTrue(FString::Printf(TEXT("With an air pump set off, the advice is to run it at night (%s)"), *O2.Action.ToString()),
		O2.Action.ToString() == TEXT("Set the air pump to run at night (Equipment panel), restore filter flow (rinse clogged mechanical media) and feed less."));
	Tank.Water.DissolvedOxygenMg = 2.0 * Tank.Water.VolumeL;
	O2 = Oxygen();
	TestTrue(FString::Printf(TEXT("...and, in danger, to run it now (%s)"), *O2.Action.ToString()), O2.Band == EAquariaWaterBand::Danger
		&& O2.Action.ToString() == TEXT("Change some water now (fresh water carries oxygen) and set the air pump to run (Equipment panel)."));
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::LightsOff);
	O2 = Oxygen();
	TestTrue(FString::Printf(TEXT("Running at night, the cause names it and the action does not (%s)"), *O2.Explanation.ToString()),
		Contains(O2.Explanation, TEXT("The air pump's bubbles stir the surface too while the lights are off.")) && !Contains(O2.Action, TEXT("air pump")));
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Always);
	O2 = Oxygen();
	TestTrue(TEXT("Running all the time, the cause names it"), Contains(O2.Explanation, TEXT("The air pump's bubbles stir the surface too.")) && !Contains(O2.Explanation, TEXT("while the lights are off")));
	Tank.AirPumps[0].AirflowLph = 0.0;
	TestFalse(TEXT("A pump without airflow is not counted"), Contains(Oxygen().Explanation, TEXT("air pump")));
	Tank.AirPumps[0].AirflowLph = 150.0;
	Tank.Water.DissolvedOxygenMg = 8.0 * Tank.Water.VolumeL;

	// Acid soft water with the KH in range and the filter running: buffer, and the idle air pump.
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::Off);
	Tank.Water.Ph = 6.2;
	{
		const FAquariaWaterView View = AquariaWaterView::Build(Input);
		const FAquariaWaterParameterView* Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(FString::Printf(TEXT("Acid water: buffer, and the air pump at night drives out CO2 (%s)"), Ph ? *Ph->Action.ToString() : TEXT("")),
			Ph && Ph->Action.ToString() == TEXT("Add buffer: more KH lifts the pH. Running the air pump at night (Equipment panel) also drives out CO2 and lifts it a little."));
	}
	FAquariaTankSimulator::SetAirPumpMode(Tank, PumpId, EAquariaAirPumpMode::LightsOff);
	{
		const FAquariaWaterView View = AquariaWaterView::Build(Input);
		const FAquariaWaterParameterView* Ph = View.Find(EAquariaWaterReading::Ph);
		TestTrue(TEXT("...with the pump running, buffer alone"), Ph && Ph->Action.ToString() == TEXT("Add buffer: more KH lifts the pH. Or keep species that suit softer water."));
	}

	// The algae panel (M13): a day longer than plants need is a driver to fix, and the advice when
	// algae grow fast. Rich water, no plants, a 12-hour day.
	FAquariaTankState Algae = MakeCleanTank(*Model);
	SetReadings(Algae, 0.0, 0.0, 30.0);
	FAquariaAlgaeViewInput AlgaeInput;
	AlgaeInput.Tank = &Algae;
	AlgaeInput.Tuning = &Tuning;
	AlgaeInput.Guidance = &Guidance;
	FAquariaAlgaeView AlgaeView = AquariaAlgaeView::Build(AlgaeInput);
	TestTrue(FString::Printf(TEXT("A 10-hour day is not too long (%s)"), *AlgaeView.Drivers[1].ToString()), AlgaeView.Drivers.Num() == 3 && !Contains(AlgaeView.Drivers[1], TEXT("longer than plants need"))
		&& Contains(AlgaeView.Advice, TEXT("Plants would compete")));
	Algae.Lights[0].OnHour = 8.0;
	AlgaeView = AquariaAlgaeView::Build(AlgaeInput);
	TestTrue(FString::Printf(TEXT("A 12-hour day is named as too long (%s)"), *AlgaeView.Drivers[1].ToString()), AlgaeView.Drivers.Num() == 3
		&& AlgaeView.Drivers[1].ToString() == TEXT("Light: on 12 hours a day, longer than plants need. Algae grow only while it is on; set its timer to 10 hours or less (Equipment panel)."));
	TestTrue(FString::Printf(TEXT("...and fast algae are advised a shorter day first (%s)"), *AlgaeView.Advice.ToString()), AlgaeView.Growth.Band == EAquariaWaterBand::Caution
		&& AlgaeView.Advice.ToString() == TEXT("Algae are growing fast. Shorten the light's day to 10 hours or less (Equipment panel) and change some water to cut the nitrate they feed on."));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAlgaeViewTest, "Aquaria.UI.Panels.AlgaeView", AquariaTest::Flags)

bool FAquariaAlgaeViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	auto Build = [&](const FAquariaTankState& Tank, const FAquariaSimTuning& WithTuning)
	{
		FAquariaAlgaeViewInput Input;
		Input.Tank = &Tank;
		Input.Tuning = &WithTuning;
		Input.Guidance = &Guidance;
		return AquariaAlgaeView::Build(Input);
	};
	auto SetCoverage = [&Tuning](FAquariaTankState& Tank, double Coverage)
	{
		Tank.AlgaeFilmMg = Coverage * FAquariaTankSimulator::GetAlgaeFilmCapacityMg(Tank.Water, Tuning);
	};
	auto SetGreenClarity = [&Tuning](FAquariaTankState& Tank, double ClarityPercent)
	{
		// clarity = 100 exp(-algae per L / scale)
		Tank.Water.SuspendedAlgaeMg = -FMath::Loge(ClarityPercent / 100.0) * Tuning.ClarityAlgaeScaleMgPerL * Tank.Water.VolumeL;
	};

	TestFalse(TEXT("Without a tank the panel says so"), AquariaAlgaeView::Build(FAquariaAlgaeViewInput()).bHasTank);

	// A clean tank with no nitrogen: nothing to see, nothing to do.
	FAquariaTankState Tank = MakeCleanTank(*Model);
	FAquariaAlgaeView View = Build(Tank, Tuning);
	TestTrue(TEXT("Clean glass and clear water"), View.bHasTank && View.Band == EAquariaWaterBand::Safe && Contains(View.Summary, TEXT("Clean glass and clear water")));
	TestTrue(TEXT("...the glass reads clean"), Contains(View.Glass.Value, TEXT("Clean")) && View.Glass.Band == EAquariaWaterBand::Safe);
	TestTrue(TEXT("...no floating algae to see"), Contains(View.Water.Value, TEXT("None to see")) && Contains(View.Water.Detail, TEXT("die off faster")));
	TestTrue(TEXT("...algae fade in water without nitrogen"), Contains(View.Growth.Value, TEXT("Fading")));
	TestTrue(TEXT("...nothing to scrub and nothing advised"), !View.bCanScrub && View.Advice.IsEmpty());
	TestEqual(TEXT("Three drivers: food, light and plants"), View.Drivers.Num(), 3);
	TestTrue(TEXT("...the light's hours"), View.Drivers.Num() == 3 && Contains(View.Drivers[1], TEXT("on 10 hours a day")));
	TestTrue(TEXT("...and no plants to compete"), View.Drivers.Num() == 3 && Contains(View.Drivers[2], TEXT("none, so nothing competes")));

	// The film on the glass.
	SetCoverage(Tank, 0.10);
	View = Build(Tank, Tuning);
	TestTrue(TEXT("A 10% film is a light film, fine"), Contains(View.Glass.Value, TEXT("10% coated")) && View.Glass.Band == EAquariaWaterBand::Safe && Contains(View.Summary, TEXT("light algae film")));
	TestTrue(TEXT("...that can be scrubbed"), View.bCanScrub);
	TestEqual(TEXT("...the meter shows the coverage"), View.GlassCoverage, 0.10, 1e-9);
	SetCoverage(Tank, 0.30);
	View = Build(Tank, Tuning);
	TestTrue(TEXT("At 30% algae are building up: Caution"), View.Glass.Band == EAquariaWaterBand::Caution && View.Band == EAquariaWaterBand::Caution && Contains(View.Summary, TEXT("building up")));
	TestTrue(TEXT("...and the advice is to scrub"), Contains(View.Advice, TEXT("Scrub the glass.")));
	FAquariaMediaSlotState& Sponge = Tank.Filters[0].MediaSlots[0];
	Sponge.DebrisInertMg = 0.8 * Sponge.DebrisCapacityMg;
	View = Build(Tank, Tuning);
	TestTrue(TEXT("With a clogged sponge, rinse it first (a full sponge cannot catch the loose algae)"), Contains(View.Advice, TEXT("Rinse the clogged sponge first")));
	Sponge.DebrisInertMg = 0.0;
	SetCoverage(Tank, 0.70);
	View = Build(Tank, Tuning);
	TestTrue(TEXT("At 70% the glass is heavily coated"), Contains(View.Glass.Detail, TEXT("Heavily coated")));
	SetCoverage(Tank, 0.0);

	// Floating algae.
	SetGreenClarity(Tank, 95.0);
	View = Build(Tank, Tuning);
	TestTrue(TEXT("A little floating algae is a green tint, fine"), Contains(View.Water.Value, TEXT("A green tint")) && View.Water.Band == EAquariaWaterBand::Safe);
	TestTrue(TEXT("...the detail gives the clarity the algae alone leave"), Contains(View.Water.Detail, TEXT("alone leave the water 95% clear")));
	SetGreenClarity(Tank, 80.0);
	View = Build(Tank, Tuning);
	TestTrue(TEXT("Below the hazy threshold it is green water: Caution"), View.Water.Value.ToString() == TEXT("Green water") && View.Water.Band == EAquariaWaterBand::Caution
		&& Contains(View.Water.Detail, TEXT("alone leave the water 80% clear")));
	TestTrue(TEXT("...the summary leads with it"), Contains(View.Summary, TEXT("Green water")));
	TestTrue(TEXT("...and the advice names water changes, plants and the filter's limit"), Contains(View.Advice, TEXT("Change some water and add plants")) && Contains(View.Advice, TEXT("cannot catch")));
	SetGreenClarity(Tank, 100.0);

	// Growth: rich water and no plants.
	SetReadings(Tank, 0.0, 0.0, 30.0);
	View = Build(Tank, Tuning);
	const double Net = FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Tank, Tuning);
	TestTrue(TEXT("Fast growth on clean glass: the summary says so, matching the Caution band (and the chip)"),
		View.Band == EAquariaWaterBand::Caution && Contains(View.Summary, TEXT("Algae are growing fast")));
	const int32 Days = FMath::Max(1, FMath::RoundToInt32(FMath::Loge(2.0) / Net));
	TestTrue(FString::Printf(TEXT("Nitrate at 30 mg/L without plants: fast growth (%.3f/day), Caution"), Net), Net >= AquariaAlgaeView::FastGrowthPerDay && Contains(View.Growth.Value, TEXT("Fast")) && View.Growth.Band == EAquariaWaterBand::Caution);
	TestTrue(TEXT("...a thin film doubles in the days ln 2 / rate gives"), Contains(View.Growth.Detail, *FString::Printf(TEXT("doubles in about %d"), Days)));
	TestTrue(TEXT("...the advice suggests plants and water changes"), Contains(View.Advice, TEXT("Plants would compete")));
	TestTrue(TEXT("...floating algae multiply in water this rich"), Contains(View.Water.Detail, TEXT("multiplying")) && FAquariaTankSimulator::GetAlgaeGreenNetGrowthPerDay(Tank, Tuning) > 0.0);
	TestTrue(TEXT("...the food driver shows the nitrate"), Contains(View.Drivers[0], TEXT("nitrate at 30 mg/L")));
	{
		const FAquariaAlgaeGrowthFactors Rich = FAquariaTankSimulator::GetAlgaeGrowthFactors(Tank, Tuning, 1.0);
		TestTrue(TEXT("...and how much of each pool's top pace it allows"), Contains(View.Drivers[0], *AquariaUIFormat::Percent(Rich.FilmNitrogen).ToString())
			&& Contains(View.Drivers[0], *AquariaUIFormat::Percent(Rich.GreenNitrogen).ToString()));
		// A barely positive rate: the doubling time is capped in words, never a wrapped number.
		FAquariaSimTuning Barely = Tuning;
		Barely.AlgaeFilmLossPerDay = Tuning.AlgaeFilmLossPerDay + Net - 1.0e-4;
		const FAquariaAlgaeView Slow = Build(Tank, Barely);
		TestTrue(TEXT("A barely growing film takes more than a year to double"), Contains(Slow.Growth.Value, TEXT("Slow")) && Contains(Slow.Growth.Detail, TEXT("more than a year")));
		Barely.AlgaeFilmLossPerDay = Tuning.AlgaeFilmLossPerDay + Net - 1.0e-12;
		TestTrue(TEXT("...even at a rate whose doubling time would overflow"), Contains(Build(Tank, Barely).Growth.Detail, TEXT("more than a year")));
		// A state the simulation would correct (infinite nitrate) gives no rate: the panel says it is unknown.
		FAquariaTankState Broken = Tank;
		Broken.Water.NitrateMgN = std::numeric_limits<double>::infinity();
		const FAquariaAlgaeView Unknown = Build(Broken, Tuning);
		TestTrue(TEXT("An unknowable growth rate reads Unknown, not Fast"), Unknown.Growth.Band == EAquariaWaterBand::Unknown && Contains(Unknown.Growth.Value, TEXT("Unknown")));
	}
	for (int32 Index = 0; Index < 5; ++Index)
	{
		FAquariaPlantSpec Spec;
		Spec.FullDryMassMg = 8000.0;
		const FGuid ItemId(7, 7, 7, Index);
		FAquariaTankSimulator::AddPlant(Tank, ItemId, Spec, 1.0, 1.0);
	}
	View = Build(Tank, Tuning);
	const FAquariaAlgaeGrowthFactors Factors = FAquariaTankSimulator::GetAlgaeGrowthFactors(Tank, Tuning, 1.0);
	TestTrue(TEXT("Plants show as holding algae back, by the simulation's factor"), Contains(View.Drivers[2], *AquariaUIFormat::Percent(Factors.Plants).ToString()) && Contains(View.Drivers[2], TEXT("compete")));
	TestTrue(TEXT("...and growth is slower with them"), FAquariaTankSimulator::GetAlgaeFilmNetGrowthPerDay(Tank, Tuning) < Net);

	// No light.
	FAquariaTankState Dark = Tank;
	Dark.Lights.Reset();
	View = Build(Dark, Tuning);
	TestTrue(TEXT("Without light algae cannot grow"), Contains(View.Growth.Value, TEXT("no light")) && Contains(View.Drivers[1], TEXT("off all day")));

	// The water panel's clarity names its cause.
	{
		FAquariaTankState Green = MakeCleanTank(*Model);
		SetGreenClarity(Green, 70.0);
		FAquariaWaterViewInput Input;
		Input.Tank = &Green;
		Input.Tuning = &Tuning;
		Input.Guidance = &Guidance;
		FAquariaWaterView Water = AquariaWaterView::Build(Input);
		TestTrue(TEXT("Green water: clarity says the water is green with floating algae"), Contains(Water.Clarity.Explanation, TEXT("green with floating algae")));
		TestTrue(TEXT("...and asks for water changes and plants"), Contains(Water.Clarity.Action, TEXT("add plants")));
		{
			// Planted: the advice is more plants.
			FAquariaTankState Planted = Green;
			FAquariaPlantSpec Spec;
			FAquariaTankSimulator::AddPlant(Planted, FGuid(8, 8, 8, 8), Spec, 1.0, 1.0);
			Input.Tank = &Planted;
			TestTrue(TEXT("...or more plants when there are some"), Contains(AquariaWaterView::Build(Input).Clarity.Action, TEXT("add more plants")));
			// Neither cause alone below the hazy threshold, together below it (92% x 90%): both are named,
			// and the algae panel agrees it is only a tint.
			FAquariaTankState Both = MakeCleanTank(*Model);
			SetGreenClarity(Both, 90.0);
			Both.Water.SuspendedInertMg = -FMath::Loge(0.92) * Tuning.ClaritySolidsScaleMgPerL * Both.Water.VolumeL;
			Input.Tank = &Both;
			const FAquariaWaterView BothWater = AquariaWaterView::Build(Input);
			TestTrue(TEXT("Particles and algae together: hazy, both named"), BothWater.Clarity.Band == EAquariaWaterBand::Caution
				&& Contains(BothWater.Clarity.Explanation, TEXT("Both suspended particles and floating algae")) && Contains(BothWater.Clarity.Action, TEXT("for the algae")));
			const FAquariaAlgaeView BothAlgae = Build(Both, Tuning);
			TestTrue(TEXT("...while the algae panel shows a tint, not green water"), Contains(BothAlgae.Water.Value, TEXT("A green tint")) && BothAlgae.Water.Band == EAquariaWaterBand::Safe);
		}
		FAquariaTankState Cloudy = MakeCleanTank(*Model);
		Cloudy.Water.SuspendedInertMg = 3.0 * Tuning.ClaritySolidsScaleMgPerL * Cloudy.Water.VolumeL;
		Input.Tank = &Cloudy;
		Water = AquariaWaterView::Build(Input);
		TestTrue(TEXT("Cloudy water: clarity says the water is cloudy with particles"), Contains(Water.Clarity.Explanation, TEXT("cloudy with suspended particles")));
		TestTrue(TEXT("...and asks to feed less"), Contains(Water.Clarity.Action, TEXT("Feed less")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentWearViewTest, "Aquaria.UI.Panels.EquipmentWear", AquariaTest::Flags)

bool FAquariaEquipmentWearViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const AquariaTest::FTestEquipment Equipment;
	auto Warnings = [](const FAquariaEquipmentView& View) { return FText::Join(FText::FromString(TEXT(" | ")), View.Warnings).ToString(); };

	TestEqual(TEXT("Days left, whole days"), AquariaWearView::DaysLeftText(12.7).ToString(), FString(TEXT("about 12 days")));
	TestEqual(TEXT("...a day"), AquariaWearView::DaysLeftText(1.5).ToString(), FString(TEXT("about a day")));
	TestEqual(TEXT("...less"), AquariaWearView::DaysLeftText(0.4).ToString(), FString(TEXT("less than a day")));
	TestEqual(TEXT("...a little rounding is not a day less"), AquariaWearView::DaysLeftText(1.0 / (24.0 / 2160.0)).ToString(), FString(TEXT("about 90 days")));

	// The filter's pump (2160 h, clean media: it loses 24 / 2160 a day).
	FAquariaTankState Tank = MakeCleanTank(*Model);
	FAquariaWearView Pump = AquariaWearView::ForFilterPump(Tank.Filters[0]);
	TestTrue(TEXT("A new pump wears, is fine, and has nothing to service yet"), Pump.bWears && !Pump.bFailed && Pump.Band == EAquariaWaterBand::Safe && !Pump.bCanService);
	TestEqual(TEXT("...and says how long it lasts"), Pump.Text.ToString(),
		FString(TEXT("Pump: 100% condition, about 90 days before its impeller wears out (sooner while the media are clogged).")));
	TestEqual(TEXT("...and what servicing it is"), Pump.ServiceLabel.ToString(), FString(TEXT("Service pump")));
	Tank.Filters[0].PumpCondition = 0.2;
	Pump = AquariaWearView::ForFilterPump(Tank.Filters[0]);
	TestEqual(TEXT("A worn pump says what it costs and to service it soon"), Pump.Text.ToString(),
		FString(TEXT("Pump: 20% condition, about 18 days before its impeller wears out (sooner while the media are clogged). Worn, it gives 74% of its flow. Service it soon.")));
	TestTrue(TEXT("...a caution, offering the service"), Pump.Band == EAquariaWaterBand::Caution && Pump.bCanService);
	Tank.Filters[0].bPowered = false;
	TestTrue(TEXT("Switched off it does not wear, and says so"), Contains(AquariaWearView::ForFilterPump(Tank.Filters[0]).Text, TEXT("it wears only while the filter runs")));
	Tank.Filters[0].bPowered = true;

	FAquariaFiltrationViewInput FilterInput;
	FilterInput.Tank = &Tank;
	FilterInput.Tuning = &Tuning;
	FilterInput.Models = { Model.Get() };
	FAquariaFiltrationView Filtration = AquariaFilterView::Build(FilterInput);
	if (TestEqual(TEXT("One filter card"), Filtration.Filters.Num(), 1))
	{
		const FAquariaFilterView& Card = Filtration.Filters[0];
		TestTrue(TEXT("A worn pump makes the filter card a caution"), Card.Band == EAquariaWaterBand::Caution && Contains(Card.Status, TEXT("the pump is worn (20% condition): service it soon")));
		TestTrue(TEXT("...its maintenance says to service the pump, costing no bacteria"), Contains(Card.Maintenance, TEXT("Service the pump soon")) && Contains(Card.Maintenance, TEXT("no bacteria are lost")));
		TestTrue(TEXT("...and the card carries the pump's wear"), Card.Pump.bWears && Card.Pump.Condition == 0.2);
	}
	Tank.Filters[0].PumpCondition = 0.0;
	Tank.Filters[0].CurrentFlowLph = 0.0;
	Filtration = AquariaFilterView::Build(FilterInput);
	if (TestEqual(TEXT("Still one filter card"), Filtration.Filters.Num(), 1))
	{
		const FAquariaFilterView& Card = Filtration.Filters[0];
		TestTrue(TEXT("A broken pump is a danger: no flow, no filtration"), Card.Band == EAquariaWaterBand::Danger && Filtration.Band == EAquariaWaterBand::Danger
			&& Contains(Card.Status, TEXT("Pump broken: its impeller wore out")));
		TestTrue(TEXT("...its maintenance says to service it"), Contains(Card.Maintenance, TEXT("Service the pump")));
		TestTrue(TEXT("...and its wear row says it failed"), Card.Pump.bFailed && Contains(Card.Pump.Text, TEXT("does not flow")));
	}

	// The water panel names the broken pump; a jammed feeder is not asked to feed less.
	const FGuid HeaterId(7, 7, 7, 1);
	const FGuid AirPumpId(7, 7, 7, 2);
	const FGuid FeederId(7, 7, 7, 3);
	FAquariaTankSimulator::InstallHeater(Tank, Equipment.Medium->Spec, HeaterId, 25.0);
	FAquariaTankSimulator::InstallAirPump(Tank, Equipment.SmallAirPump->Spec, AirPumpId, EAquariaAirPumpMode::LightsOff);
	FAquariaTankSimulator::InstallFeeder(Tank, Equipment.CompactFeeder->Spec, FeederId, { 11.0, 18.0 }, 200.0, true);
	const FAquariaWaterGuidance Guidance;
	FAquariaWaterViewInput WaterInput;
	WaterInput.Tank = &Tank;
	WaterInput.Tuning = &Tuning;
	WaterInput.Guidance = &Guidance;
	SetReadings(Tank, 0.5, 0.0, 10.0);
	Tank.Feeders[0].Condition = 0.0;
	// A fish for the ammonia to harm (an empty tank is told to wait, M33).
	FAquariaTankSimulator::AddFish(Tank, FGuid(7, 7, 7, 9), TEXT("species.test"), 0.4, 0.2);
	{
		const FAquariaWaterView Water = AquariaWaterView::Build(WaterInput);
		const FAquariaWaterParameterView* Ammonia = Water.Find(EAquariaWaterReading::Ammonia);
		if (TestNotNull(TEXT("Ammonia is shown"), Ammonia))
		{
			TestTrue(TEXT("Ammonia: the filter's pump has worn out, and servicing it is the way"), Contains(Ammonia->Explanation, TEXT("The filter's pump has worn out")));
			TestEqual(TEXT("...and the jammed feeder is not named (it drops nothing)"), Ammonia->Action.ToString(), FString(TEXT("Feed less and change about 25% of the water.")));
		}
	}
	Tank.Filters[0].PumpCondition = 1.0;
	Tank.Filters[0].CurrentFlowLph = 650.0;
	Tank.Feeders[0].Condition = 1.0;
	Tank.Fish.Reset();
	SetReadings(Tank, 0.0, 0.0, 10.0);

	// The equipment panel: each part's wear on its card, and a failed part a danger with a warning.
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.HeaterModels = { Equipment.Medium.Get() };
	Input.AirPumpModels = { Equipment.SmallAirPump.Get() };
	Input.FeederModels = { Equipment.CompactFeeder.Get() };
	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);
	if (!TestTrue(TEXT("One card each"), View.Heaters.Num() == 1 && View.AirPumps.Num() == 1 && View.Feeders.Num() == 1))
	{
		return false;
	}
	TestTrue(TEXT("New parts wear, and are fine"), View.Heaters[0].Wear.bWears && View.Heaters[0].Wear.Band == EAquariaWaterBand::Safe
		&& View.AirPumps[0].Wear.bWears && View.Feeders[0].Wear.bWears && !View.Feeders[0].Wear.bCanService);
	TestTrue(TEXT("...each saying how long it lasts in its use"), Contains(View.Heaters[0].Wear.Text, TEXT("Condition 100%, about 60 days switched on"))
		&& Contains(View.AirPumps[0].Wear.Text, TEXT("Diaphragm: 100% condition")) && Contains(View.Feeders[0].Wear.Text, TEXT("Drum: 100% condition, about 60 days (120 feedings) before it jams")));
	const FString Before = Warnings(View);
	TestFalse(TEXT("...with no wear warning"), Before.Contains(TEXT("worn")) || Before.Contains(TEXT("failed")) || Before.Contains(TEXT("jammed")));

	Tank.Heaters[0].Condition = 0.2;
	Tank.AirPumps[0].Condition = 0.2;
	Tank.Feeders[0].Condition = 0.2;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("Worn parts are cautions"), View.Heaters[0].Wear.Band == EAquariaWaterBand::Caution && View.AirPumps[0].Band != EAquariaWaterBand::Safe
		&& View.Feeders[0].Band != EAquariaWaterBand::Safe && Contains(View.Feeders[0].Wear.Text, TEXT("Clean it soon")));
	TestTrue(FString::Printf(TEXT("...each with a warning to service it soon (%s)"), *Warnings(View)), Warnings(View).Contains(TEXT("is worn (20% condition): replace it soon"))
		&& Warnings(View).Contains(TEXT("fit a new diaphragm soon")) && Warnings(View).Contains(TEXT("clean it soon")));
	TestTrue(TEXT("...the worn air pump pushing less air"), Contains(View.AirPumps[0].Wear.Text, TEXT("Worn, it pushes 74% of its air")));

	Tank.Heaters[0].Condition = 0.0;
	Tank.AirPumps[0].Condition = 0.0;
	Tank.Feeders[0].Condition = 0.0;
	Tank.Feeders[0].FeedingsGiven = 3;
	Tank.Feeders[0].FeedingsMissed = 2;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("A failed part makes the panel a danger"), View.Band == EAquariaWaterBand::Danger);
	TestTrue(TEXT("The failed heater says so, and to replace it"), View.Heaters[0].Band == EAquariaWaterBand::Danger && Contains(View.Heaters[0].Status, TEXT("Failed: its thermostat wore out"))
		&& View.Heaters[0].Wear.bFailed && View.Heaters[0].Wear.ServiceLabel.ToString() == TEXT("Replace heater"));
	TestTrue(TEXT("The failed air pump runs but pushes no air"), View.AirPumps[0].Band == EAquariaWaterBand::Danger && Contains(View.AirPumps[0].Status, TEXT("Diaphragm worn through")));
	TestTrue(TEXT("The jammed feeder misses its feedings"), View.Feeders[0].Band == EAquariaWaterBand::Danger && Contains(View.Feeders[0].Status, TEXT("Drum jammed"))
		&& Contains(View.Feeders[0].Wear.Text, TEXT("Drum jammed")));
	TestEqual(TEXT("...its record counts the missed feedings, whatever missed them"), View.Feeders[0].Record.ToString(), FString(TEXT("Given 3 feedings (0 mg); missed 2.")));
	TestTrue(FString::Printf(TEXT("Each failure is a warning (%s)"), *Warnings(View)), Warnings(View).Contains(TEXT("has failed: its thermostat wore out"))
		&& Warnings(View).Contains(TEXT("diaphragm is worn through")) && Warnings(View).Contains(TEXT("drum has jammed")));
	TestFalse(TEXT("...not also a worn one"), Warnings(View).Contains(TEXT("soon")));

	// A worn-out air pump beside a filter with its own pump: the water panel names it for oxygen and pH.
	Tank.Heaters[0].Condition = 1.0;
	Tank.Feeders[0].Condition = 1.0;
	Tank.Water.DissolvedOxygenMg = 4.0 * Tank.Water.VolumeL;
	{
		const FAquariaWaterView Water = AquariaWaterView::Build(WaterInput);
		const FAquariaWaterParameterView* Oxygen = Water.Find(EAquariaWaterReading::Oxygen);
		if (TestNotNull(TEXT("Oxygen is shown"), Oxygen))
		{
			TestTrue(FString::Printf(TEXT("Low oxygen: the worn-out air pump no longer stirs the surface (%s)"), *Oxygen->Explanation.ToString()),
				Contains(Oxygen->Explanation, TEXT("diaphragm is worn through, so it pushes no air")));
			TestTrue(FString::Printf(TEXT("...so the action is a new diaphragm (%s)"), *Oxygen->Action.ToString()), Contains(Oxygen->Action, TEXT("Fit the air pump a new diaphragm")));
		}
	}
	{
		FAquariaTankState Acid = Tank;
		AquariaCarbonate::SetKhAndPh(Acid.Water, 4.0, 6.2);
		FAquariaWaterViewInput AcidInput = WaterInput;
		AcidInput.Tank = &Acid;
		const FAquariaWaterView Water = AquariaWaterView::Build(AcidInput);
		const FAquariaWaterParameterView* Ph = Water.Find(EAquariaWaterReading::Ph);
		TestTrue(FString::Printf(TEXT("Acid water with plenty of KH: buffer, and a new diaphragm to drive out CO2 (%s)"), Ph ? *Ph->Action.ToString() : TEXT("no pH")),
			Ph && Contains(Ph->Action, TEXT("Add buffer")) && Contains(Ph->Action, TEXT("A new diaphragm for the air pump")));
	}
	Tank.Water.DissolvedOxygenMg = 8.0 * Tank.Water.VolumeL;

	// A failed heater the player switched off: replacing it is the way, then switching it on.
	{
		FAquariaTankState Cold = Tank;
		Cold.HeatLossWPerK = 15.0;
		Cold.Water.TemperatureC = 20.0;
		Cold.Heaters[0].Condition = 0.0;
		Cold.Heaters[0].bPowered = false;
		FText Explanation;
		FText Action;
		AquariaEquipmentView::ExplainTemperature(Cold, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestTrue(FString::Printf(TEXT("Too cold, its heater failed and switched off: it failed, replace it and switch it on (%s | %s)"), *Explanation.ToString(), *Action.ToString()),
			Contains(Explanation, TEXT("The heater has failed")) && Action.ToString() == TEXT("Replace the failed heater and switch it on (Equipment panel)."));
		Cold.Heaters[0].bPowered = true;
		AquariaEquipmentView::ExplainTemperature(Cold, Tuning, 22.0, 28.0, EAquariaWaterBand::Caution, Explanation, Action);
		TestEqual(TEXT("...switched on, replace it"), Action.ToString(), FString(TEXT("Replace the failed heater (Equipment panel).")));
	}

	// A jammed feeder: the jam is the warning, not its hopper; switched off it is still a danger.
	Tank.AirPumps[0].Condition = 1.0;
	Tank.Feeders[0].Condition = 0.0;
	Tank.Feeders[0].FoodInHopperMg = 0.0;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Jammed with its hopper empty: the jam, not the hopper (%s)"), *Warnings(View)),
		Warnings(View).Contains(TEXT("drum has jammed: it misses its feedings")) && !Warnings(View).Contains(TEXT("hopper")));
	Tank.Feeders[0].FoodInHopperMg = 100.0;
	View = AquariaEquipmentView::Build(Input);
	TestFalse(FString::Printf(TEXT("...nor with less than a day of food in it (%s)"), *Warnings(View)), Warnings(View).Contains(TEXT("hopper")));
	Tank.Feeders[0].bPowered = false;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Switched off, a jammed feeder is still the panel's danger, to clean first (%s)"), *Warnings(View)),
		View.Band == EAquariaWaterBand::Danger && View.Feeders[0].Band == EAquariaWaterBand::Danger && Warnings(View).Contains(TEXT("clean it before you switch the feeder on")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFinanceViewTest, "Aquaria.UI.Panels.FinanceView", AquariaTest::Flags)

bool FAquariaFinanceViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFinanceView;
	const FAquariaFinanceView NoSimulation = Build(FAquariaFinanceViewInput());
	TestFalse(TEXT("Without a simulation there is no economy to show"), NoSimulation.bHasEconomy);

	// Words and whole coins.
	TestEqual(TEXT("Coins"), Coins(533.0).ToString(), FString(TEXT("533 coins")));
	TestEqual(TEXT("One coin"), Coins(1.0).ToString(), FString(TEXT("1 coin")));
	TestEqual(TEXT("Coins in"), SignedCoins(42.4).ToString(), FString(TEXT("+42")));
	TestEqual(TEXT("Coins out"), SignedCoins(-12.0).ToString(), FString(TEXT("-12")));
	TestEqual(TEXT("Under half a coin"), SignedCoins(0.3).ToString(), FString(TEXT("0")));
	TestEqual(TEXT("Reputation 0"), ReputationWord(0.0).ToString(), FString(TEXT("Little known")));
	TestEqual(TEXT("Reputation 20"), ReputationWord(20.0).ToString(), FString(TEXT("Known locally")));
	TestEqual(TEXT("Reputation 45"), ReputationWord(45.0).ToString(), FString(TEXT("Respected")));
	TestEqual(TEXT("Reputation 60"), ReputationWord(60.0).ToString(), FString(TEXT("Admired")));
	TestEqual(TEXT("Reputation 99"), ReputationWord(99.0).ToString(), FString(TEXT("Renowned")));

	// A tank kept well up to noon on day 3, with two days in the record.
	const FGuid TankId(1, 2, 3, 4);
	const FGuid OtherTankId(9, 9, 9, 9);
	FAquariaEconomyState Economy;
	Economy.Funds = 533.0;
	Economy.Reputation = 32.6;
	FAquariaCareDay First;
	First.TankId = TankId;
	First.Day = 1;
	First.SampledSeconds = 15.0 * AquariaUnits::SecondsPerHour;
	First.StockedSeconds = First.SampledSeconds;
	First.WaterScore = 1.0;
	First.FishScore = 0.85;
	First.Care = 0.85;
	First.Income = 26.0;
	FAquariaCareDay Second;
	Second.TankId = OtherTankId;
	Second.Day = 2;
	Second.SampledSeconds = AquariaUnits::SecondsPerDay;
	Second.StockedSeconds = Second.SampledSeconds;
	Second.WaterScore = 0.6;
	Second.FishScore = 1.0;
	Second.Deaths = 2;
	Second.Care = 0.3;
	Second.Income = 9.0;
	AquariaEconomy::PayDay(Economy, First, First.SampledSeconds);
	AquariaEconomy::PayDay(Economy, Second, First.SampledSeconds + AquariaUnits::SecondsPerDay);
	Economy.Funds = 533.0;
	Economy.Reputation = 32.6;

	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(TankId, 200.0, 25.0, 7.0, 2.0);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), TEXT("species.tetra"), 0.4, 0.5);
	Tank.SimTimeSeconds = AquariaUnits::DayEndSeconds(2) + 12.0 * AquariaUnits::SecondsPerHour; // noon, day 3
	auto SetTally = [&Tank](double Water, double Fish, int32 Deaths, double Seconds = 12.0 * AquariaUnits::SecondsPerHour)
	{
		Tank.Care.Day = 3;
		Tank.Care.SampledSeconds = Seconds;
		Tank.Care.StockedSeconds = Seconds;
		Tank.Care.WaterScoreSeconds = Water * Seconds;
		Tank.Care.FishScoreSeconds = Fish * Seconds;
		Tank.Care.Deaths = Deaths;
	};
	SetTally(1.0, 0.9, 0);
	FAquariaFinanceViewInput Input;
	Input.Economy = &Economy;
	Input.Tank = &Tank;
	FAquariaFinanceView View = Build(Input);
	TestTrue(TEXT("The economy and the tank are shown"), View.bHasEconomy && View.bHasTank);
	TestEqual(TEXT("Funds"), View.Funds.ToString(), FString(TEXT("533 coins")));
	TestEqual(TEXT("Whole coins"), View.FundsCoins, int64(533));
	TestEqual(TEXT("Reputation word"), View.ReputationWord.ToString(), FString(TEXT("Known locally")));
	TestEqual(TEXT("Reputation value (never rounded up)"), View.ReputationValue.ToString(), FString(TEXT("32 / 100")));
	TestEqual(TEXT("The chip"), View.Chip.ToString(), FString(TEXT("533 coins · Reputation 32")));
	TestTrue(TEXT("The reputation's multiplier"), View.ReputationDetail.ToString().Contains(TEXT("Income x0.83.")));
	TestTrue(TEXT("Good care today lifts the reputation"), View.ReputationDetail.ToString().Contains(TEXT("above it, so it rises at midnight")));
	TestEqual(TEXT("Today's title"), View.TodayTitle.ToString(), FString(TEXT("Today (day 3) so far")));
	TestEqual(TEXT("Care = water x fish"), View.CareValue.ToString(), FString(TEXT("90%")));
	TestEqual(TEXT("Well kept"), View.Band, EAquariaWaterBand::Safe);
	TestEqual(TEXT("Summary"), View.Summary.ToString(), FString(TEXT("Well kept today")));
	TestEqual(TEXT("Water factor"), View.Water.Value.ToString(), FString(TEXT("100%")));
	TestEqual(TEXT("Fish factor"), View.Fish.Value.ToString(), FString(TEXT("90%")));
	TestEqual(TEXT("No deaths"), View.Deaths.Value.ToString(), FString(TEXT("None")));
	// Half a day at 0.9 care and factor 0.826 has earned 22.3; the other half would make 44.6.
	TestTrue(TEXT("Worth so far and the projection, from the payout's formula"), View.Earned.ToString().Contains(TEXT("22 coins")) && View.Earned.ToString().Contains(TEXT("about 45 coins")));
	TestTrue(TEXT("No advice while the tank is well kept"), View.Advice.IsEmpty());
	if (TestEqual(TEXT("Both days are listed"), View.Days.Num(), 2))
	{
		TestEqual(TEXT("Newest first, another tank's marked"), View.Days[0].Label.ToString(), FString(TEXT("Day 2 · another tank")));
		TestEqual(TEXT("Poor care"), View.Days[0].Band, EAquariaWaterBand::Danger);
		TestTrue(TEXT("Its deaths"), View.Days[0].Detail.ToString().Contains(TEXT("2 fish died")));
		TestFalse(TEXT("A whole day does not say how long"), View.Days[0].Detail.ToString().Contains(TEXT("over")));
		TestEqual(TEXT("This tank's day"), View.Days[1].Label.ToString(), FString(TEXT("Day 1")));
		TestEqual(TEXT("Its care"), View.Days[1].Care.ToString(), FString(TEXT("85%")));
		TestEqual(TEXT("Its income"), View.Days[1].Income.ToString(), FString(TEXT("+26 coins")));
		TestTrue(TEXT("The first day was 15 h long"), View.Days[1].Detail.ToString().Contains(TEXT("over 15 h")));
	}
	if (TestEqual(TEXT("Both payments are listed"), View.Transactions.Num(), 2))
	{
		TestEqual(TEXT("Newest first"), View.Transactions[0].Label.ToString(), FString(TEXT("Day 2's care")));
		TestEqual(TEXT("Its amount"), View.Transactions[0].Amount.ToString(), FString(TEXT("+9")));
		TestEqual(TEXT("When it was paid"), View.Transactions[1].When.ToString(), FString(TEXT("Day 2, 00:00")));
	}
	TestTrue(TEXT("Notes explain income and reputation"), View.Notes.Num() >= 3);

	// The weakest factor is named.
	SetTally(1.0, 0.9, 1);
	View = Build(Input);
	TestEqual(TEXT("A death: Caution"), View.Deaths.Band, EAquariaWaterBand::Caution);
	TestTrue(TEXT("A death is the advice, with its cost"), View.Advice.ToString().Contains(TEXT("1 fish died today")) && View.Advice.ToString().Contains(TEXT("25%")));
	SetTally(0.5, 0.9, 0);
	View = Build(Input);
	TestEqual(TEXT("Water at Caution half the day: fair care"), View.Band, EAquariaWaterBand::Caution);
	TestTrue(TEXT("The water is named"), View.Advice.ToString().Contains(TEXT("The water holds the care back")));
	TestTrue(TEXT("Fair care above the reputation still lifts it"), View.ReputationDetail.ToString().Contains(TEXT("rises")));
	SetTally(1.0, 0.3, 0);
	View = Build(Input);
	TestEqual(TEXT("Weak fish: poor care"), View.Band, EAquariaWaterBand::Danger);
	TestTrue(TEXT("The fish are named"), View.Advice.ToString().Contains(TEXT("The fish hold the care back")));
	TestTrue(TEXT("Care below the reputation lowers it"), View.ReputationDetail.ToString().Contains(TEXT("below it, so it falls at midnight")));
	SetTally(0.0, 0.0, 0, 0.0);
	View = Build(Input);
	TestEqual(TEXT("Nothing tallied: no band"), View.Band, EAquariaWaterBand::Unknown);
	TestEqual(TEXT("Nothing tallied: not yet"), View.CareValue.ToString(), FString(TEXT("Not yet")));
	TestTrue(TEXT("Nothing tallied: said"), View.Earned.ToString().Contains(TEXT("Nothing tallied yet today")));
	Tank.Fish.Reset();
	SetTally(1.0, 0.0, 0);
	View = Build(Input);
	TestTrue(TEXT("No fish: said"), View.Advice.ToString().Contains(TEXT("no fish earns nothing")));

	// Every tank's day moves the reputation: with another tank kept at 0% for as long, the average
	// is 45%, still above 32.6; at a reputation of 50 it falls.
	FAquariaCareTally Other;
	Other.Day = 3;
	Other.SampledSeconds = 12.0 * AquariaUnits::SecondsPerHour;
	Other.StockedSeconds = Other.SampledSeconds;
	Tank.Fish.Add(FAquariaFishState());
	SetTally(1.0, 0.9, 0);
	Input.Tallies = { &Tank.Care, &Other };
	View = Build(Input);
	TestTrue(TEXT("The tanks' average care is compared"), View.ReputationDetail.ToString().Contains(TEXT("The tanks' care today (45% on average) is above it, so it rises at midnight.")));
	Economy.Reputation = 50.0;
	View = Build(Input);
	TestTrue(TEXT("...so a well-kept tank in view does not hide a neglected one"), View.ReputationDetail.ToString().Contains(TEXT("below it, so it falls at midnight")));
	// A tank with no fish all day (M23) is not scored, and says so.
	{
		const TArray<FAquariaFishState> KeptFish = Tank.Fish;
		Tank.Fish.Reset();
		FAquariaCareTally Empty;
		Empty.Day = 3;
		Empty.SampledSeconds = 12.0 * AquariaUnits::SecondsPerHour;
		Tank.Care = Empty;
		Input.Tallies.Reset();
		View = Build(Input);
		TestEqual(TEXT("An empty tank's care: no fish"), View.CareValue.ToString(), FString(TEXT("No fish")));
		TestEqual(TEXT("...not scored"), View.Summary.ToString(), FString(TEXT("Not scored today: no fish")));
		TestTrue(FString::Printf(TEXT("...earning nothing, the reputation left alone (%s)"), *View.Earned.ToString()), View.Earned.ToString().Contains(TEXT("a new tank can cycle empty at no cost")));
		TestEqual(TEXT("...with no band"), View.Band, EAquariaWaterBand::Unknown);
		// Beside a stocked tank, only the stocked one's care is weighed.
		Input.Tallies = { &Tank.Care, &Other };
		View = Build(Input);
		TestTrue(FString::Printf(TEXT("An empty tank does not dilute another's care (%s)"), *View.ReputationDetail.ToString()), View.ReputationDetail.ToString().Contains(TEXT("Today's care (0%)")));
		// A day without fish in the record.
		FAquariaCareDay NoFish = First;
		NoFish.Day = 3;
		NoFish.StockedSeconds = 0.0;
		NoFish.Care = 0.0;
		NoFish.Income = 0.0;
		AquariaEconomy::PayDay(Economy, NoFish, 3.0 * AquariaUnits::SecondsPerDay);
		Input.Tallies.Reset();
		View = Build(Input);
		TestTrue(FString::Printf(TEXT("A day without fish is listed as not scored (%s)"), View.Days.IsEmpty() ? TEXT("none") : *View.Days[0].Detail.ToString()),
			!View.Days.IsEmpty() && View.Days[0].Care.ToString() == TEXT("No fish") && View.Days[0].Detail.ToString() == TEXT("Not scored: the tank held no fish.") && View.Days[0].Band == EAquariaWaterBand::Unknown);
		Economy.History.Pop();
		Economy.Transactions.Pop();
		Tank.Fish = KeptFish;
		SetTally(1.0, 0.9, 0);
	}
	Economy.Reputation = 32.6;
	Input.Tallies.Reset();

	// No tank in view: the coins and the record still show.
	Input.Tank = nullptr;
	View = Build(Input);
	TestTrue(TEXT("No tank: the economy shows"), View.bHasEconomy && !View.bHasTank);
	TestEqual(TEXT("No tank: said"), View.Summary.ToString(), FString(TEXT("No running aquarium in view.")));
	TestEqual(TEXT("No tank: no day is marked as another tank's"), View.Days[0].Label.ToString(), FString(TEXT("Day 2")));

	// The record is cut to what the panel lists.
	for (int32 Day = 3; Day <= 40; ++Day)
	{
		First.Day = Day;
		AquariaEconomy::PayDay(Economy, First, Day * AquariaUnits::SecondsPerDay);
	}
	View = Build(Input);
	TestEqual(TEXT("Days shown"), View.Days.Num(), AquariaFinanceView::DaysShown);
	TestEqual(TEXT("Transactions shown"), View.Transactions.Num(), AquariaFinanceView::TransactionsShown);
	TestEqual(TEXT("The newest day first"), View.Days[0].Label.ToString(), FString(TEXT("Day 40")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaPricesViewTest, "Aquaria.UI.Panels.Prices", AquariaTest::Flags)

bool FAquariaPricesViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	FAquariaEconomyState Economy;
	Economy.Funds = 12.0;

	// The helpers (M18): a price against the funds, on a label, in a tooltip and in the feedback line.
	{
		using namespace AquariaPriceView;
		const FAquariaPriceView Free = Make(0.0, &Economy);
		TestTrue(TEXT("Free is affordable and said"), Free.bAffordable && Free.Coins == 0.0 && Free.Text.ToString() == TEXT("Free"));
		TestEqual(TEXT("...and leaves a label alone"), WithPrice(FText::FromString(TEXT("Refill")), Free).ToString(), FString(TEXT("Refill")));
		TestEqual(TEXT("...and a tooltip"), TipWithPrice(FText::FromString(TEXT("Fill it.")), Free, &Economy).ToString(), FString(TEXT("Fill it.")));
		const FAquariaPriceView Dear = Make(40.0, &Economy);
		TestTrue(TEXT("40 coins against 12 is not affordable"), !Dear.bAffordable && Dear.Text.ToString() == TEXT("40 coins"));
		TestEqual(TEXT("The label shows the price"), WithPrice(FText::FromString(TEXT("Swap for: Test light")), Dear).ToString(), FString(TEXT("Swap for: Test light (40 coins)")));
		TestEqual(TEXT("The tooltip says the funds are short"), TipWithPrice(FText::FromString(TEXT("Brighter.")), Dear, &Economy).ToString(),
			FString(TEXT("Brighter. Costs 40 coins: you have 12 coins.")));
		const FAquariaPriceView Exact = Make(12.0, &Economy);
		TestTrue(TEXT("Exactly the funds is affordable"), Exact.bAffordable);
		TestEqual(TEXT("...and the tooltip only says the price"), TipWithPrice(FText::FromString(TEXT("Brighter.")), Exact, &Economy).ToString(), FString(TEXT("Brighter. Costs 12 coins.")));
		TestEqual(TEXT("A tooltip of only the price"), TipWithPrice(FText::GetEmpty(), Exact, &Economy).ToString(), FString(TEXT("Costs 12 coins.")));
		TestEqual(TEXT("One coin"), Make(1.0, &Economy).Text.ToString(), FString(TEXT("1 coin")));
		TestTrue(TEXT("Funds not known: affordable, and still priced"), Make(40.0, nullptr).bAffordable
			&& TipWithPrice(FText::GetEmpty(), Make(40.0, nullptr), nullptr).ToString() == TEXT("Costs 40 coins."));
		TestTrue(TEXT("A negative or invalid price is free"), Make(-5.0, &Economy).Coins == 0.0 && Make(std::numeric_limits<double>::quiet_NaN(), &Economy).Coins == 0.0
			&& Make(std::numeric_limits<double>::quiet_NaN(), &Economy).bAffordable);
		TestEqual(TEXT("Why it cannot be paid for"), ShortOfCoins(FText::FromString(TEXT("Test heater 300 W")), 50.0, 12.0).ToString(),
			FString(TEXT("Test heater 300 W costs 50 coins: you have 12 coins.")));
		TestEqual(TEXT("...never less than nothing"), ShortOfCoins(FText::FromString(TEXT("A dose")), 3.0, -4.0).ToString(), FString(TEXT("A dose costs 3 coins: you have 0 coins.")));
		TestEqual(TEXT("What was paid"), WithPaid(FText::FromString(TEXT("Swapped.")), 40.0).ToString(), FString(TEXT("Swapped. Paid 40 coins.")));
		TestEqual(TEXT("...nothing said when it was free"), WithPaid(FText::FromString(TEXT("Rinsed.")), 0.0).ToString(), FString(TEXT("Rinsed.")));
		const FAquariaCharge Charge = MakeCharge(EAquariaTransactionKind::Service, FText::FromString(TEXT("Service: pump")), 9.0, FGuid(1, 2, 3, 4));
		TestTrue(TEXT("A charge for a tank"), Charge.Coins == 9.0 && Charge.Kind == EAquariaTransactionKind::Service && Charge.Label == TEXT("Service: pump") && Charge.TankId == FGuid(1, 2, 3, 4));
	}

	// The equipment panel: swaps, a heater's replacement and the feeder's food, against 40 coins.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const FAquariaSimTuning Tuning;
	const AquariaTest::FTestEquipment Equipment;
	Equipment.Small->PriceCoins = 25;
	Equipment.Long->PriceCoins = 50;
	Equipment.Large->ServiceCoins = 40;
	Equipment.LargeFeeder->PriceCoins = 50;
	Equipment.Catalog->FoodCoinsPerGram = 0.4;
	TestTrue(TEXT("Food is paid by the gram, rounded up to whole coins"), Equipment.Catalog->GetRefillCoins(7500.0) == 3.0 && Equipment.Catalog->GetRefillCoins(300.0) == 1.0
		&& Equipment.Catalog->GetRefillCoins(2501.0) == 2.0 && Equipment.Catalog->GetRefillCoins(0.0) == 0.0 && Equipment.Catalog->GetRefillCoins(-50.0) == 0.0
		&& Equipment.Catalog->GetRefillCoins(std::numeric_limits<double>::quiet_NaN()) == 0.0);
	FAquariaTankState Tank = MakeCleanTank(*Model);
	FAquariaTankSimulator::InstallHeater(Tank, Equipment.Large->Spec, FGuid(7, 7, 7, 1), 25.0);
	FAquariaTankSimulator::InstallFeeder(Tank, Equipment.CompactFeeder->Spec, FGuid(7, 7, 7, 3), { 11.0, 18.0 }, 200.0, true);
	Tank.Feeders[0].FoodInHopperMg = 2500.0; // 7.5 g short of 10 g: 3 coins of food
	Economy.Funds = 40.0;
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.HeaterModels = { Equipment.Large.Get() };
	Input.FeederModels = { Equipment.CompactFeeder.Get() };
	Input.Economy = &Economy;
	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);
	if (!TestTrue(TEXT("A heater card and a feeder card"), View.Heaters.Num() == 1 && View.Feeders.Num() == 1))
	{
		return false;
	}
	auto FindHeaterSwap = [](const FAquariaEquipmentView& In, const TCHAR* ModelId)
	{
		return In.Heaters[0].Swaps.FindByPredicate([ModelId](const FAquariaHeaterSwapView& Swap) { return Swap.ModelId == FName(ModelId); });
	};
	{
		const FAquariaHeaterSwapView* Small = FindHeaterSwap(View, TEXT("heater.test_50w"));
		const FAquariaHeaterSwapView* Medium = FindHeaterSwap(View, TEXT("heater.test_100w"));
		const FAquariaHeaterSwapView* Long = FindHeaterSwap(View, TEXT("heater.test_300w"));
		TestTrue(FString::Printf(TEXT("A heater the funds cover, its price on the button and in the tooltip (%s)"), Small ? *Small->Consequence.ToString() : TEXT("missing")),
			Small && Small->Price.Coins == 25.0 && Small->Price.bAffordable && Small->Label.ToString() == TEXT("Swap for: Test heater 50 W (25 coins)")
			&& Small->Consequence.ToString().EndsWith(TEXT(" Costs 25 coins.")));
		TestTrue(TEXT("One they do not cover"), Long && !Long->Price.bAffordable && Contains(Long->Label, TEXT("(50 coins)"))
			&& Contains(Long->Consequence, TEXT("Costs 50 coins: you have 40 coins.")) && Long->bFits);
		TestTrue(TEXT("A free one is unchanged"), Medium && Medium->Price.Coins == 0.0 && Medium->Price.bAffordable && Medium->Label.ToString() == TEXT("Swap for: Test heater 100 W"));
		const FAquariaWearView& Wear = View.Heaters[0].Wear;
		TestTrue(FString::Printf(TEXT("The heater's replacement is priced, and the funds cover it exactly (%s)"), *Wear.ServiceLabel.ToString()),
			Wear.bWears && Wear.ServicePrice.Coins == 40.0 && Wear.ServicePrice.bAffordable && Contains(Wear.ServiceLabel, TEXT("(40 coins)")) && Contains(Wear.ServiceTip, TEXT("Costs 40 coins.")));
		TestFalse(TEXT("No service tooltip still says it is free"), Contains(Wear.ServiceTip, TEXT("Free")));
	}
	{
		const FAquariaFeederView& Feeder = View.Feeders[0];
		TestTrue(FString::Printf(TEXT("A refill pays for the food it adds: 7.5 g at 0.4 coins a gram (%s | %s)"), *Feeder.RefillLabel.ToString(), *Feeder.RefillTip.ToString()),
			Feeder.bCanRefill && Feeder.RefillPrice.Coins == 3.0 && Feeder.RefillPrice.bAffordable && Feeder.RefillLabel.ToString() == TEXT("Refill (3 coins)")
			&& Feeder.RefillTip.ToString() == TEXT("Fill the hopper: 7.5 g of food. Costs 3 coins."));
		TestTrue(TEXT("The larger feeder costs more than the funds"), Feeder.Swaps.Num() == 1 && !Feeder.Swaps[0].Price.bAffordable && Contains(Feeder.Swaps[0].Label, TEXT("(50 coins)")));
		TestTrue(TEXT("Cleaning the drum is free"), Feeder.Wear.ServicePrice.Coins == 0.0 && Feeder.Wear.ServicePrice.bAffordable && !Contains(Feeder.Wear.ServiceLabel, TEXT("coin")));
	}
	Tank.Feeders[0].FoodInHopperMg = Tank.Feeders[0].HopperCapacityMg;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("A full hopper: nothing to refill, nothing to pay"), !View.Feeders[0].bCanRefill && View.Feeders[0].RefillPrice.Coins == 0.0
		&& View.Feeders[0].RefillLabel.ToString() == TEXT("Refill") && View.Feeders[0].RefillTip.ToString() == TEXT("The hopper is full."));
	Tank.Feeders[0].FoodInHopperMg = 2500.0;
	Input.Economy = nullptr;
	View = AquariaEquipmentView::Build(Input);
	{
		const FAquariaHeaterSwapView* Long = FindHeaterSwap(View, TEXT("heater.test_300w"));
		TestTrue(TEXT("Funds not known: everything is offered, still priced"), Long && Long->Price.bAffordable && Long->Price.Coins == 50.0
			&& View.Feeders[0].RefillPrice.Coins == 3.0 && View.Feeders[0].RefillPrice.bAffordable);
	}

	// The filtration panel against 10 coins: fresh media, media swaps, filter swaps and the pump's service.
	const AquariaTest::FTestMedia Media;
	Media.Sponge->PriceCoins = 6;
	Media.Floss->PriceCoins = 3;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Internal = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Internal);
	Internal->PriceCoins = 45;
	Model->ServiceCoins = 15;
	const TStrongObjectPtr<UAquariaEquipmentCatalog> Filters(NewObject<UAquariaEquipmentCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
	Filters->Filters = { Model.Get(), Internal.Get() };
	Economy.Funds = 10.0;
	FAquariaFiltrationViewInput FilterInput;
	FilterInput.Tank = &Tank;
	FilterInput.Tuning = &Tuning;
	FilterInput.Models = { Model.Get() };
	FilterInput.MediaCatalog = Media.Catalog.Get();
	FilterInput.EquipmentCatalog = Filters.Get();
	FilterInput.Economy = &Economy;
	const FAquariaFiltrationView Filtration = AquariaFilterView::Build(FilterInput);
	if (TestEqual(TEXT("One filter card"), Filtration.Filters.Num(), 1) && TestTrue(TEXT("...with media"), Filtration.Filters[0].Media.Num() >= 1))
	{
		const FAquariaFilterView& Card = Filtration.Filters[0];
		const FAquariaMediaView& Sponge = Card.Media[0];
		const FAquariaMediaActionView* Replace = Sponge.Actions.FindByPredicate([](const FAquariaMediaActionView& Action) { return Action.Method == EAquariaMediaCleaning::Replace; });
		const FAquariaMediaActionView* Rinse = Sponge.Actions.FindByPredicate([](const FAquariaMediaActionView& Action) { return Action.Method == EAquariaMediaCleaning::GentleRinseInTankWater; });
		TestTrue(FString::Printf(TEXT("Fresh sponge is paid for (%s)"), Replace ? *Replace->Label.ToString() : TEXT("missing")),
			Replace && Replace->Price.Coins == 6.0 && Replace->Price.bAffordable && Contains(Replace->Label, TEXT("(6 coins)")) && Contains(Replace->Consequence, TEXT("Costs 6 coins.")));
		TestTrue(TEXT("Rinsing is free"), Rinse && Rinse->Price.Coins == 0.0 && Rinse->Price.bAffordable && !Contains(Rinse->Label, TEXT("coin")));
		TestTrue(TEXT("Floss to swap in, priced"), Sponge.Swaps.Num() == 1 && Sponge.Swaps[0].Price.Coins == 3.0 && Sponge.Swaps[0].Label.ToString() == TEXT("Swap for: floss (3 coins)"));
		const FAquariaFilterSwapView* InternalSwap = Card.Swaps.FindByPredicate([&Internal](const FAquariaFilterSwapView& Swap) { return Swap.ModelId == Internal->GetModelId(); });
		TestTrue(TEXT("A filter the funds do not cover"), InternalSwap && !InternalSwap->Price.bAffordable && Contains(InternalSwap->Label, TEXT("(45 coins)"))
			&& Contains(InternalSwap->Consequence, TEXT("Costs 45 coins: you have 10 coins.")));
		TestTrue(FString::Printf(TEXT("The pump's service is priced, and short (%s)"), *Card.Pump.ServiceLabel.ToString()),
			Card.Pump.bWears && Card.Pump.ServicePrice.Coins == 15.0 && !Card.Pump.ServicePrice.bAffordable && Contains(Card.Pump.ServiceLabel, TEXT("(15 coins)")));
	}

	// The water panel: a dose of buffer.
	FAquariaWaterViewInput WaterInput;
	WaterInput.BufferDoseCoins = 3.0;
	WaterInput.Economy = &Economy;
	FAquariaWaterView Water = AquariaWaterView::Build(WaterInput);
	TestTrue(FString::Printf(TEXT("Buffer is priced (%s | %s)"), *Water.BufferLabel.ToString(), *Water.BufferTip.ToString()), Water.BufferPrice.Coins == 3.0 && Water.BufferPrice.bAffordable
		&& Water.BufferLabel.ToString() == TEXT("Add buffer (3 coins)") && Water.BufferTip.ToString().EndsWith(TEXT("only water changes do. Costs 3 coins.")));
	Economy.Funds = 2.0;
	Water = AquariaWaterView::Build(WaterInput);
	TestTrue(TEXT("...and not affordable when the funds are short"), !Water.BufferPrice.bAffordable && Contains(Water.BufferTip, TEXT("Costs 3 coins: you have 2 coins.")));
	WaterInput.BufferDoseCoins = 0.0;
	Water = AquariaWaterView::Build(WaterInput);
	TestTrue(TEXT("A free dose is offered as before"), Water.BufferPrice.bAffordable && Water.BufferLabel.ToString() == TEXT("Add buffer"));

	// The finance panel says what costs coins and what is free.
	FAquariaFinanceViewInput FinanceInput;
	FinanceInput.Economy = &Economy;
	const FAquariaFinanceView Finance = AquariaFinanceView::Build(FinanceInput);
	TestTrue(TEXT("The finance notes say what costs coins"), Finance.Notes.ContainsByPredicate([](const FText& Note) { return Note.ToString().Contains(TEXT("Coins pay for new equipment"))
		&& Note.ToString().Contains(TEXT("water changes")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaObjectivesViewTest, "Aquaria.UI.Panels.Objectives", AquariaTest::Flags)

bool FAquariaObjectivesViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaPanelTests;
	const FAquariaObjectivesView None = AquariaObjectivesView::Build(FAquariaObjectivesViewInput());
	TestFalse(TEXT("Without a catalog there are no goals"), None.bHasObjectives);
	TestTrue(TEXT("...and the panel says so"), Contains(None.Summary, TEXT("No goals")));

	// Words.
	TestEqual(TEXT("A reward of coins and reputation"), AquariaObjectivesView::Reward(60.0, 2.0).ToString(), FString(TEXT("Reward: 60 coins and 2 reputation")));
	TestEqual(TEXT("Coins only"), AquariaObjectivesView::Reward(60.0, 0.0).ToString(), FString(TEXT("Reward: 60 coins")));
	TestEqual(TEXT("Reputation only"), AquariaObjectivesView::Reward(0.0, 2.5).ToString(), FString(TEXT("Reward: 2.5 reputation")));
	TestEqual(TEXT("Nothing"), AquariaObjectivesView::Reward(0.0, 0.0).ToString(), FString(TEXT("No reward")));
	TestEqual(TEXT("A goal done"), AquariaObjectivesView::Completed(FText::FromString(TEXT("A cycled filter")), 1, 60.0, 2.0).ToString(),
		FString(TEXT("Goal done: A cycled filter. You earned 60 coins and 2 reputation (Goals panel).")));
	TestEqual(TEXT("Two done, paying nothing"), AquariaObjectivesView::Completed(FText::FromString(TEXT("A, B")), 2, 0.0, 0.0).ToString(), FString(TEXT("Goals done: A, B.")));

	// A clean, mature tank with five of a schooling species that needs six.
	const AquariaTest::FTestObjectives Objectives;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.test.tetra"), 3.0, 0.4, 0.3, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Test tetra"));
	Tetra->SocialGroupMinimum = 6;
	FAquariaTankState Tank = MakeCleanTank(*Model);
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies() });
	for (int32 Index = 0; Index < 5; ++Index)
	{
		FAquariaTankSimulator::AddFish(Tank, FGuid(9, 9, 9, Index + 1), Tetra->SpeciesId, 0.4, 0.2);
	}
	FAquariaObjectiveStreak& Held = Tank.ObjectiveStreaks.AddDefaulted_GetRef();
	Held.ObjectiveId = TEXT("objective.test.cycle");
	Held.HeldSeconds = 6.0 * AquariaUnits::SecondsPerHour;
	FAquariaProgressionState Progression;
	FAquariaEconomyState Economy;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	FAquariaObjectivesViewInput Input;
	Input.Catalog = Objectives.Catalog.Get();
	Input.Progression = &Progression;
	Input.Economy = &Economy;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Guidance = &Guidance;
	Input.Species = { Tetra.Get() };

	FAquariaObjectivesView View = AquariaObjectivesView::Build(Input);
	TestTrue(TEXT("Goals and a tank"), View.bHasObjectives && View.bHasTank);
	TestEqual(TEXT("None of four done"), View.Summary.ToString(), FString(TEXT("0 of 4 goals done")));
	TestEqual(TEXT("The chip"), View.Chip.ToString(), FString(TEXT("Goals 0/4")));
	TestTrue(TEXT("The chip's tip names the open goals"), Contains(View.ChipTooltip, TEXT("Open now: A cycled filter, A happy school, A trusted keeper")));
	if (!TestEqual(TEXT("Three open"), View.Open.Num(), 3) || !TestEqual(TEXT("One waiting"), View.Locked.Num(), 1))
	{
		return false;
	}
	const FAquariaObjectiveView& Cycle = View.Open[0];
	TestEqual(TEXT("In the catalog's order"), Cycle.Name.ToString(), FString(TEXT("A cycled filter")));
	TestTrue(TEXT("Its words, hint and reward"), Contains(Cycle.Description, TEXT("What A cycled filter asks")) && Contains(Cycle.Hint, TEXT("How to get"))
		&& Cycle.Reward.ToString() == TEXT("Reward: 60 coins and 2 reputation"));
	if (TestEqual(TEXT("The cycle: bacteria, ammonia and nitrite"), Cycle.Conditions.Num(), 3))
	{
		TestTrue(TEXT("The bacteria are met"), Cycle.Conditions[0].Label.ToString() == TEXT("Filter bacteria") && Cycle.Conditions[0].Value.ToString() == TEXT("90%")
			&& Cycle.Conditions[0].bMet && Cycle.Conditions[0].Band == EAquariaWaterBand::Safe);
		TestTrue(TEXT("...and so is the water"), Cycle.Conditions[1].Value.ToString() == TEXT("Good") && Cycle.Conditions[2].Label.ToString() == TEXT("Nitrite"));
	}
	TestTrue(TEXT("It has held 6 h of 24"), Cycle.bMetNow && Cycle.Progress.ToString() == TEXT("Held 6 h of 24 h.") && FMath::IsNearlyEqual(Cycle.ProgressFraction, 0.25));

	const FAquariaObjectiveView& School = View.Open[1];
	if (TestEqual(TEXT("The school: the group and the weakest's health"), School.Conditions.Num(), 2))
	{
		TestEqual(TEXT("Five of six, named"), School.Conditions[0].Label.ToString() + TEXT(": ") + School.Conditions[0].Value.ToString(), FString(TEXT("Test tetra in the group: 5 (needs 6)")));
		TestTrue(TEXT("...not met, a caution"), !School.Conditions[0].bMet && School.Conditions[0].Band == EAquariaWaterBand::Caution);
	}
	TestTrue(TEXT("Not held now"), !School.bMetNow && Contains(School.Progress, TEXT("Not held now")) && School.ProgressFraction == 0.0);

	const FAquariaObjectiveView& Renowned = View.Open[2];
	TestTrue(TEXT("The reputation: 20 of 45"), Renowned.Conditions.Num() == 1 && Renowned.Conditions[0].Value.ToString() == TEXT("20 (needs 45)")
		&& Renowned.Progress.ToString() == TEXT("Reputation 20 of 45.") && FMath::IsNearlyEqual(Renowned.ProgressFraction, 20.0 / 45.0));
	TestEqual(TEXT("The steady week waits for the cycle"), View.Locked[0].LockedBy.ToString(), FString(TEXT("Opens after: A cycled filter")));
	TestTrue(TEXT("...with no conditions shown"), View.Locked[0].Conditions.IsEmpty() && View.Locked[0].Hint.IsEmpty());
	TestTrue(TEXT("How goals work"), View.Notes.Num() == 3 && Contains(View.Notes[0], TEXT("shared by every aquarium")));

	// Bacteria just short of the target do not read as the target.
	FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.796, 0.796);
	View = AquariaObjectivesView::Build(Input);
	TestEqual(TEXT("79.6% of 80% reads 79%"), View.Open[0].Conditions[0].Value.ToString(), FString(TEXT("79% (needs 80%)")));
	FAquariaTankSimulator::SetBacterialMaturity(Tank.Filters[0], 0.9, 0.9);

	// A hold just short of its end does not read as held.
	Held.HeldSeconds = 23.5 * AquariaUnits::SecondsPerHour;
	View = AquariaObjectivesView::Build(Input);
	TestEqual(TEXT("23.5 h of 24 h reads 23 h"), View.Open[0].Progress.ToString(), FString(TEXT("Held 23 h of 24 h.")));
	Held.HeldSeconds = 6.0 * AquariaUnits::SecondsPerHour;

	// A gentle clean: a watched sponge just above the cleaned load reads above it; the bacteria
	// judged are the weakest medium's (here a sponge rinsed under the tap).
	{
		FAquariaObjectiveSpec CleanSpec;
		CleanSpec.ObjectiveId = TEXT("objective.test.clean");
		CleanSpec.Kind = EAquariaObjectiveKind::ClearedClog;
		CleanSpec.ClogLoadFraction = 0.6;
		CleanSpec.CleanLoadFraction = 0.2;
		CleanSpec.MinBioMaturity = 0.5;
		const TStrongObjectPtr<UAquariaObjectiveDefinition> Clean = AquariaTest::MakeObjective(CleanSpec, TEXT("A gentle clean"));
		const TStrongObjectPtr<UAquariaObjectiveCatalog> CleanCatalog(NewObject<UAquariaObjectiveCatalog>(GetTransientPackage(), NAME_None, RF_Transient));
		CleanCatalog->Objectives = { Clean.Get() };
		FAquariaTankState Clogged = Tank;
		FAquariaObjectiveStreak& Watch = Clogged.ObjectiveStreaks.AddDefaulted_GetRef();
		Watch.ObjectiveId = CleanSpec.ObjectiveId;
		Watch.ClogFilterId = Clogged.Filters[0].FilterId;
		for (FAquariaMediaSlotState& Slot : Clogged.Filters[0].MediaSlots)
		{
			if (Slot.Process == EAquariaFilterProcess::Mechanical)
			{
				Slot.DebrisInertMg = 0.204 * Slot.DebrisCapacityMg;
				Slot.DebrisDegradableMg = 0.0;
				Slot.AobMaturity = 0.3;
				Slot.NobMaturity = 0.3;
				Slot.BioCapacityMgNPerDay = FMath::Max(Slot.BioCapacityMgNPerDay, 1.0);
			}
		}
		FAquariaObjectivesViewInput CleanInput = Input;
		CleanInput.Catalog = CleanCatalog.Get();
		CleanInput.Tank = &Clogged;
		const FAquariaObjectivesView CleanView = AquariaObjectivesView::Build(CleanInput);
		if (TestTrue(TEXT("The gentle clean is open with two conditions"), CleanView.Open.Num() == 1 && CleanView.Open[0].Conditions.Num() == 2))
		{
			const FAquariaObjectiveView& Goal = CleanView.Open[0];
			TestEqual(TEXT("20.4% loaded reads 21%, above the 20% asked"), Goal.Conditions[0].Value.ToString(), FString(TEXT("21% loaded: clean it to 20% or less")));
			TestEqual(TEXT("The weakest medium's bacteria"), Goal.Conditions[1].Label.ToString() + TEXT(": ") + Goal.Conditions[1].Value.ToString(),
				FString(TEXT("Bacteria on its weakest medium: 30% (needs 50%)")));
			TestTrue(TEXT("...watching the clogged sponge"), Contains(Goal.Progress, TEXT("rinse it gently, in tank water")) && !Goal.bMetNow);
		}
	}

	// The cycle done: the steady week opens; the record lists it, and one the catalog no longer has.
	FAquariaObjectiveCompletion& Done = Progression.Completed.AddDefaulted_GetRef();
	Done.ObjectiveId = TEXT("objective.test.cycle");
	Done.TankId = Tank.TankId;
	Done.Day = 2;
	Done.RewardCoins = 60.0;
	Done.RewardReputation = 2.0;
	FAquariaObjectiveCompletion& Retired = Progression.Completed.AddDefaulted_GetRef();
	Retired.ObjectiveId = TEXT("objective.test.old_goal");
	Retired.TankId = Tank.TankId;
	Retired.Day = 3;
	View = AquariaObjectivesView::Build(Input);
	TestEqual(TEXT("One of four done (one no longer offered does not count)"), View.Chip.ToString(), FString(TEXT("Goals 1/4")));
	TestTrue(TEXT("The steady week is open"), View.Locked.IsEmpty() && View.Open.ContainsByPredicate([](const FAquariaObjectiveView& Goal) { return Goal.Name.ToString() == TEXT("A steady week"); }));
	if (TestEqual(TEXT("Both completions listed"), View.Completed.Num(), 2))
	{
		TestEqual(TEXT("Newest first, by its id"), View.Completed[0].Name.ToString(), FString(TEXT("Old goal")));
		TestEqual(TEXT("...with no reward"), View.Completed[0].CompletedDetail.ToString(), FString(TEXT("Done on day 3.")));
		TestEqual(TEXT("Then the cycle, with what it paid"), View.Completed[1].CompletedDetail.ToString(), FString(TEXT("Done on day 2: paid 60 coins and 2 reputation.")));
	}

	// No tank in view: the open goals cannot be checked.
	Input.Tank = nullptr;
	View = AquariaObjectivesView::Build(Input);
	TestFalse(TEXT("No tank"), View.bHasTank);
	TestTrue(TEXT("Open goals say where to look"), View.Open.Num() == 3 && View.Open[0].Conditions.IsEmpty() && Contains(View.Open[0].Progress, TEXT("Look at an aquarium")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
