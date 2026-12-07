// M22 panel content tests: what the equipment panel offers to install for a kind the tank has none
// of (each catalog model, with what it would do, how it comes set, its price and lock, or why it
// does not fit), the mode a new air pump comes in, and what each card's Remove button says taking
// the part out does. Pure functions of content and tank state; the widget is tested in
// AquariaHudTests and installing and removing in AquariaWorldTests.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaEconomy.h"
#include "AquariaObjectiveState.h"
#include "AquariaSimTuning.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "UI/AquariaEquipmentView.h"

namespace AquariaEquipmentInstallViewTest
{
	bool Contains(const FText& Text, const TCHAR* Fragment)
	{
		return Text.ToString().Contains(Fragment);
	}

	const FAquariaEquipmentSwapView* FindOffer(const TArray<FAquariaEquipmentSwapView>& Offers, FName ModelId)
	{
		return Offers.FindByPredicate([ModelId](const FAquariaEquipmentSwapView& Offer) { return Offer.ModelId == ModelId; });
	}

	/**
	 * A 200 L tank with the slice's heat loss (120 x 45 cm, water 47 cm) in a room of 19..23 degC,
	 * a mature filter of Model and nothing else: no heater, light, air pump or feeder.
	 */
	FAquariaTankState MakeBareTank(const UAquariaFilterModelDefinition& Model, const FAquariaSimTuning& Tuning)
	{
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
		Tank.HeatLossWPerK = FAquariaTankSimulator::GetHeatLossWPerK(120.0, 45.0, 47.0, Tuning);
		Tank.Room.MeanTemperatureC = 21.0;
		Tank.Room.DailySwingC = 2.0;
		Tank.Room.WarmestHour = 16.0;
		FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model.Spec, FGuid(5, 6, 7, 8));
		FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.9, 0.9);
		return Tank;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEquipmentInstallViewTest, "Aquaria.UI.Panels.EquipmentInstall", AquariaTest::Flags)

bool FAquariaEquipmentInstallViewTest::RunTest(const FString& Parameters)
{
	using namespace AquariaEquipmentInstallViewTest;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Canister = AquariaTest::MakeFilterModel();
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Species = AquariaTest::MakeSpecies(TEXT("species.test_fish"), 3.0, 0.4, 0.3, 0.7);
	const AquariaTest::FTestObjectives Objectives;
	const AquariaTest::FTestEquipment Equipment;
	const FAquariaSimTuning Tuning;
	Equipment.Large->PriceCoins = 80;
	Equipment.Small->PriceCoins = 30;
	Equipment.Long->Unlock.MinReputation = 50.0;
	Equipment.MediumAirPump->DefaultMode = EAquariaAirPumpMode::LightsOff;
	FAquariaEconomyState Economy;
	Economy.Funds = 50.0;
	FAquariaProgressionState Progression;
	Progression.PeakReputation = 20.0;

	FAquariaTankState Tank = MakeBareTank(*Canister, Tuning);
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.Species = { Species.Get() };
	Input.Economy = &Economy;
	Input.Progression = &Progression;
	Input.Objectives = Objectives.Catalog.Get();
	FAquariaEquipmentView View = AquariaEquipmentView::Build(Input);

	// Every kind is empty: each says so and offers the catalog's models, in its order.
	TestTrue(TEXT("No heater, said"), View.Heaters.IsEmpty() && Contains(View.Empty, TEXT("No heater installed")));
	TestTrue(TEXT("No light, said"), View.Lights.IsEmpty() && Contains(View.NoLights, TEXT("No light")));
	TestTrue(FString::Printf(TEXT("No air pump, said (%s)"), *View.NoAirPumps.ToString()), View.AirPumps.IsEmpty() && View.NoAirPumps.ToString() == TEXT("No air pump: the surface trades gas only as the filter stirs it."));
	TestTrue(TEXT("No feeder, said"), View.Feeders.IsEmpty() && View.NoFeeders.ToString() == TEXT("No automatic feeder: you feed the fish by hand."));
	if (!TestEqual(TEXT("Four heaters are offered"), View.HeaterInstalls.Num(), 4) || !TestEqual(TEXT("...three lights"), View.LightInstalls.Num(), 3)
		|| !TestEqual(TEXT("...two air pumps"), View.AirPumpInstalls.Num(), 2) || !TestEqual(TEXT("...and two feeders"), View.FeederInstalls.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("...in the catalog's order"), View.HeaterInstalls[0].ModelId == Equipment.Small->GetEquipmentId() && View.HeaterInstalls[3].ModelId == Equipment.Long->GetEquipmentId());

	// A heater: what it would do here at its default setpoint, its price, the volumes it suits.
	const FAquariaEquipmentSwapView* Large = FindOffer(View.HeaterInstalls, Equipment.Large->GetEquipmentId());
	TestTrue(FString::Printf(TEXT("The 200 W heater: labelled with its price (%s)"), Large ? *Large->Label.ToString() : TEXT("missing")),
		Large && Large->Label.ToString() == TEXT("Install: Test heater 200 W (80 coins)") && Large->bFits && !Large->bLocked);
	TestTrue(FString::Printf(TEXT("...enough here, set to 25 °C and switched on (%s)"), Large ? *Large->Consequence.ToString() : TEXT("")),
		Large && Contains(Large->Consequence, TEXT("200 W: enough here, even when the room is coldest")) && Contains(Large->Consequence, TEXT("It comes set to 25 °C, switched on.")));
	TestTrue(TEXT("...more than the 50 coins the player has"), Large && !Large->Price.bAffordable && Contains(Large->Consequence, TEXT("80 coins")));
	const FAquariaEquipmentSwapView* Small = FindOffer(View.HeaterInstalls, Equipment.Small->GetEquipmentId());
	TestTrue(FString::Printf(TEXT("The 50 W heater: too weak here, made for smaller tanks, affordable (%s)"), Small ? *Small->Consequence.ToString() : TEXT("missing")),
		Small && Contains(Small->Consequence, TEXT("too weak")) && Contains(Small->Consequence, TEXT("It is made for tanks of 20 to 60 L; this one holds 200 L.")) && Small->Price.bAffordable);
	const FAquariaEquipmentSwapView* Long = FindOffer(View.HeaterInstalls, Equipment.Long->GetEquipmentId());
	TestTrue(TEXT("The locked heater says what unlocks it"), Long && Long->bLocked && Contains(Long->Label, TEXT("(locked)"))
		&& Long->Consequence.ToString().StartsWith(TEXT("Unlocks at reputation 50 (your best so far: 20).\n")));

	// A light on its default timer.
	const FAquariaEquipmentSwapView* Planted = FindOffer(View.LightInstalls, Equipment.PlantedLight->GetEquipmentId());
	TestTrue(FString::Printf(TEXT("A light: its brightness, power and timer (%s)"), Planted ? *Planted->Consequence.ToString() : TEXT("missing")),
		Planted && Planted->Label.ToString() == TEXT("Install: Test light 1") && Contains(Planted->Consequence, TEXT("Brightness 1: most plants grow well under it. 20 W."))
		&& Contains(Planted->Consequence, TEXT("Its timer comes set to light the tank from 10:00 to 20:00 (10 hours a day).")));

	// Air pumps: each comes in its model's mode where nothing needs its air.
	const FAquariaEquipmentSwapView* SmallPump = FindOffer(View.AirPumpInstalls, Equipment.SmallAirPump->GetEquipmentId());
	const FAquariaEquipmentSwapView* MediumPump = FindOffer(View.AirPumpInstalls, Equipment.MediumAirPump->GetEquipmentId());
	TestTrue(FString::Printf(TEXT("A pump that comes off says so (%s)"), SmallPump ? *SmallPump->Consequence.ToString() : TEXT("missing")),
		SmallPump && Contains(SmallPump->Consequence, TEXT("60 L/h, 2 W: while it runs the surface would trade gas")) && Contains(SmallPump->Consequence, TEXT("It comes switched off: choose when it runs on its card.")));
	TestTrue(FString::Printf(TEXT("...one that comes set for the night too, which in a tank with no light is all the time (%s)"), MediumPump ? *MediumPump->Consequence.ToString() : TEXT("missing")),
		MediumPump && Contains(MediumPump->Consequence, TEXT("It comes set to run while the lights are off, which in this tank, with no light on, is all the time.")));
	{
		FAquariaTankState Lit = Tank;
		FAquariaTankSimulator::InstallLight(Lit, Equipment.PlantedLight->Spec, FGuid(9, 9, 9, 9), 10.0, 20.0);
		FAquariaEquipmentViewInput LitInput = Input;
		LitInput.Tank = &Lit;
		const FAquariaEquipmentView LitView = AquariaEquipmentView::Build(LitInput);
		const FAquariaEquipmentSwapView* LitPump = FindOffer(LitView.AirPumpInstalls, Equipment.MediumAirPump->GetEquipmentId());
		TestTrue(FString::Printf(TEXT("...and in a lit tank runs by night only (%s)"), LitPump ? *LitPump->Consequence.ToString() : TEXT("missing")),
			LitPump && Contains(LitPump->Consequence, TEXT("It comes set to run while the lights are off: oxygen at night, and the CO2 left for the plants by day.")));
	}
	TestTrue(TEXT("GetNewAirPumpMode keeps the model's mode in a tank without a sponge filter"),
		AquariaEquipmentView::GetNewAirPumpMode(*Equipment.SmallAirPump, Tank) == EAquariaAirPumpMode::Off
		&& AquariaEquipmentView::GetNewAirPumpMode(*Equipment.MediumAirPump, Tank) == EAquariaAirPumpMode::LightsOff);

	// A feeder: full, switched off, at its default times and portion.
	const FAquariaEquipmentSwapView* Feeder = FindOffer(View.FeederInstalls, Equipment.CompactFeeder->GetEquipmentId());
	TestTrue(FString::Printf(TEXT("A feeder: what it holds and how it comes (%s)"), Feeder ? *Feeder->Consequence.ToString() : TEXT("missing")),
		Feeder && Feeder->Consequence.ToString().StartsWith(TEXT("Holds 10 g; 50 mg to 600 mg a feeding, up to 4 feedings a day. It comes full and switched off, set to drop 300 mg at 11:00 and 18:00")));

	// A model that does not fit is offered disabled, saying why.
	Input.HeaterFitProblems.Add(Equipment.Medium->GetEquipmentId(), FText::FromString(TEXT("Test heater 100 W stands where the stone is.")));
	View = AquariaEquipmentView::Build(Input);
	const FAquariaEquipmentSwapView* Medium = FindOffer(View.HeaterInstalls, Equipment.Medium->GetEquipmentId());
	TestTrue(TEXT("A heater that does not fit is disabled, with the reason"), Medium && !Medium->bFits && Contains(Medium->Consequence, TEXT("stands where the stone is")));
	Input.HeaterFitProblems.Reset();

	// A sponge filter needs the air: a new pump comes set to run all the time.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Sponge = AquariaTest::MakeFilterModelOfType(EAquariaFilterType::Sponge);
	FAquariaTankState SpongeTank = MakeBareTank(*Sponge, Tuning);
	Input.Tank = &SpongeTank;
	View = AquariaEquipmentView::Build(Input);
	TestTrue(FString::Printf(TEXT("Without a pump the sponge filter does not flow, said (%s)"), *View.NoAirPumps.ToString()), Contains(View.NoAirPumps, TEXT("the sponge filter")) && Contains(View.NoAirPumps, TEXT("does not flow")));
	TestTrue(TEXT("GetNewAirPumpMode: all the time beside a sponge filter"), AquariaEquipmentView::GetNewAirPumpMode(*Equipment.SmallAirPump, SpongeTank) == EAquariaAirPumpMode::Always);
	SmallPump = FindOffer(View.AirPumpInstalls, Equipment.SmallAirPump->GetEquipmentId());
	TestTrue(FString::Printf(TEXT("...and its offer says what it would lift (%s)"), SmallPump ? *SmallPump->Consequence.ToString() : TEXT("missing")),
		SmallPump && Contains(SmallPump->Consequence, TEXT("L/h through the sponge filter")) && Contains(SmallPump->Consequence, TEXT("It comes set to run all the time, so the sponge filter flows day and night.")));

	// With one of each installed nothing is offered, and each card says what taking it out does.
	Input.Tank = &Tank;
	const FGuid HeaterId(9, 0, 0, 1);
	const FGuid LightId(9, 0, 0, 2);
	const FGuid PumpId(9, 0, 0, 3);
	const FGuid FeederId(9, 0, 0, 4);
	FAquariaTankSimulator::InstallHeater(Tank, Equipment.Large->Spec, HeaterId, 25.0);
	FAquariaTankSimulator::InstallLight(Tank, Equipment.PlantedLight->Spec, LightId, 10.0, 20.0);
	FAquariaTankSimulator::InstallAirPump(Tank, Equipment.MediumAirPump->Spec, PumpId, EAquariaAirPumpMode::LightsOff);
	FAquariaTankSimulator::InstallFeeder(Tank, Equipment.CompactFeeder->Spec, FeederId, { 11.0, 18.0 }, 300.0, false);
	View = AquariaEquipmentView::Build(Input);
	TestTrue(TEXT("A tank with one of each is offered nothing to install"), View.HeaterInstalls.IsEmpty() && View.LightInstalls.IsEmpty() && View.AirPumpInstalls.IsEmpty() && View.FeederInstalls.IsEmpty());
	TestTrue(TEXT("...and has no empty texts for them"), View.NoAirPumps.IsEmpty() && View.NoFeeders.IsEmpty());
	const FAquariaHeaterView* HeaterCard = View.FindHeater(HeaterId);
	TestTrue(FString::Printf(TEXT("Removing the heater: the water follows the room, too cold for the fish (%s)"), HeaterCard ? *HeaterCard->RemoveTip.ToString() : TEXT("missing")),
		HeaterCard && HeaterCard->RemoveTip.ToString().StartsWith(TEXT("Take the heater out, with no refund: the water then follows the room, between about "))
		&& Contains(HeaterCard->RemoveTip, TEXT("That is colder than Test fish tolerates (22 to 28 °C).")));
	const FAquariaLightView* LightCard = View.FindLight(LightId);
	TestTrue(FString::Printf(TEXT("Removing the light: dark, and the night pump runs all the time (%s)"), LightCard ? *LightCard->RemoveTip.ToString() : TEXT("missing")),
		LightCard && Contains(LightCard->RemoveTip, TEXT("the tank goes dark, so algae stop growing and plants slowly shrink, shedding leaves that rot into ammonia."))
		&& Contains(LightCard->RemoveTip, TEXT("runs all the time")));
	const FAquariaAirPumpView* PumpCard = View.FindAirPump(PumpId);
	TestTrue(TEXT("Removing the air pump: only the filter's stir is left"), PumpCard && PumpCard->RemoveTip.ToString() == TEXT("Take the air pump out, with no refund: the surface then trades gas only as the filter stirs it."));
	const FAquariaFeederView* FeederCard = View.FindFeeder(FeederId);
	TestTrue(FString::Printf(TEXT("Removing the feeder: its food goes with it (%s)"), FeederCard ? *FeederCard->RemoveTip.ToString() : TEXT("missing")),
		FeederCard && FeederCard->RemoveTip.ToString() == TEXT("Take the feeder out, with no refund: the 10 g of food in its hopper goes with it. Feed the fish by hand."));

	// Beside a sponge filter the pump's Remove tip warns that filtering stops.
	FAquariaTankSimulator::InstallAirPump(SpongeTank, Equipment.SmallAirPump->Spec, PumpId, EAquariaAirPumpMode::Always);
	Input.Tank = &SpongeTank;
	View = AquariaEquipmentView::Build(Input);
	PumpCard = View.FindAirPump(PumpId);
	TestTrue(TEXT("Removing the pump that drives the sponge filter warns that nothing is filtered"), PumpCard && Contains(PumpCard->RemoveTip, TEXT("the sponge filter it drives stops, so nothing is filtered")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
