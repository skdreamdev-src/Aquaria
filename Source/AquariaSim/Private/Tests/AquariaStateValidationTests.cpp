// M4 tests: the strict check a loaded tank state must pass, and replacing a registered tank's
// state (what loading a save does to the simulation host).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaSimIds.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include <limits>

namespace AquariaStateValidationTest
{
	FAquariaScapeItemState MakeScapeItem(const FGuid& TankId, int32 Index)
	{
		FAquariaScapeItemState Item;
		Item.ItemId = AquariaIds::Derive(TankId, TEXT("scape/scape.test"), Index);
		Item.DefinitionId = TEXT("scape.test");
		Item.PositionCm = FVector(5.0, -20.0 + 15.0 * Index, 3.0);
		Item.YawDeg = 30.0 * Index;
		Item.Scale = 1.0 + 0.5 * Index;
		return Item;
	}

	/** A tank that has lived a little: filter, heater in a cool room, fish, food, debris, bacteria and an aquascape. */
	FAquariaTankState MakeLivedInTank()
	{
		using namespace AquariaSimTest;
		const FAquariaSimTuning Tuning;
		FAquariaTankState Tank = MakeTankWithFilter();
		Tank.Room.MeanTemperatureC = 21.0;
		Tank.Room.DailySwingC = 2.0;
		Tank.HeatLossWPerK = 15.0;
		FAquariaHeaterSpec Heater;
		Heater.ModelId = TEXT("heater.example");
		Heater.PowerW = 200.0;
		FAquariaTankSimulator::InstallHeater(Tank, Heater, FGuid::NewGuid(), 25.0);
		AddFishSchool(Tank, 6, 0.5, 0.6);
		SetMaturity(Tank, 0.4, 0.2);
		FAquariaTankSimulator::Feed(Tank, Tuning, 30.0);
		for (int32 Step = 0; Step < 600; ++Step)
		{
			FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
		}
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Tank.ScapeItems.Add(MakeScapeItem(Tank.TankId, Index));
		}
		return Tank;
	}

	/** True if Tank fails validation with a message containing Fragment. */
	bool FailsWith(const FAquariaTankState& Tank, const TCHAR* Fragment, FString& OutMessages)
	{
		TArray<FString> Errors;
		const bool bValid = AquariaStateValidation::ValidateTank(Tank, Errors);
		OutMessages = FString::Join(Errors, TEXT(" | "));
		return !bValid && Errors.ContainsByPredicate([Fragment](const FString& Error) { return Error.Contains(Fragment); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaStateValidationTest, "Aquaria.Sim.Save.StateValidation", AquariaSimTest::Flags)

bool FAquariaStateValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaStateValidationTest;
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	const FAquariaTankState Good = MakeLivedInTank();
	{
		TArray<FString> Errors;
		TestTrue(TEXT("A state the simulation produced is valid"), AquariaStateValidation::ValidateTank(Good, Errors));
		TestEqual(TEXT("...with no messages"), Errors.Num(), 0);
	}

	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(FAquariaTankState&)> Break;
		const TCHAR* Expected;
	};
	const FCase Cases[] = {
		{ TEXT("missing tank id"), [](FAquariaTankState& T) { T.TankId.Invalidate(); }, TEXT("TankId is missing") },
		{ TEXT("negative time"), [](FAquariaTankState& T) { T.SimTimeSeconds = -1.0; }, TEXT("SimTimeSeconds must be") },
		{ TEXT("no water"), [](FAquariaTankState& T) { T.Water.VolumeL = 0.0; }, TEXT("water: VolumeL must be greater than 0") },
		{ TEXT("boiling water"), [](FAquariaTankState& T) { T.Water.TemperatureC = 60.0; }, TEXT("TemperatureC must be within 0..50") },
		{ TEXT("impossible pH"), [](FAquariaTankState& T) { T.Water.Ph = 15.0; }, TEXT("Ph must be within 0..14") },
		{ TEXT("absurdly hard water"), [](FAquariaTankState& T) { T.Water.AlkalinityMgCaCO3 = 2000.0 * T.Water.VolumeL; }, TEXT("AlkalinityMgCaCO3 per litre must be within -100..1000") },
		{ TEXT("absurdly acid water"), [](FAquariaTankState& T) { T.Water.AlkalinityMgCaCO3 = -500.0 * T.Water.VolumeL; }, TEXT("AlkalinityMgCaCO3 per litre") },
		{ TEXT("alkalinity not a number"), [NaN](FAquariaTankState& T) { T.Water.AlkalinityMgCaCO3 = NaN; }, TEXT("AlkalinityMgCaCO3 per litre") },
		{ TEXT("negative inorganic carbon"), [](FAquariaTankState& T) { T.Water.InorganicCarbonMgCO2 = -1.0; }, TEXT("InorganicCarbonMgCO2 must be a number of at least 0") },
		{ TEXT("ammonia not a number"), [NaN](FAquariaTankState& T) { T.Water.AmmoniaMgN = NaN; }, TEXT("AmmoniaMgN must be a number of at least 0") },
		{ TEXT("negative nitrate"), [](FAquariaTankState& T) { T.Water.NitrateMgN = -0.5; }, TEXT("NitrateMgN must be a number of at least 0") },
		{ TEXT("negative ledger entry"), [](FAquariaTankState& T) { T.Ledger.AddedAsFoodMgN = -1.0; }, TEXT("nitrogen ledger: AddedAsFoodMgN") },
		{ TEXT("hunger above 1"), [](FAquariaTankState& T) { T.Fish[2].Hunger = 1.5; }, TEXT("fish 3") },
		{ TEXT("fish without id"), [](FAquariaTankState& T) { T.Fish[0].FishId.Invalidate(); }, TEXT("FishId is missing") },
		{ TEXT("two fish with one id"), [](FAquariaTankState& T) { T.Fish[1].FishId = T.Fish[0].FishId; }, TEXT("is used more than once") },
		{ TEXT("a light sharing the filter's id"), [](FAquariaTankState& T) { T.Lights[0].LightId = T.Filters[0].FilterId; }, TEXT("Light id") },
		{ TEXT("fish without species"), [](FAquariaTankState& T) { T.Fish[0].SpeciesId = NAME_None; }, TEXT("SpeciesId is missing") },
		{ TEXT("filter of another tank"), [](FAquariaTankState& T) { T.Filters[0].TankId = FGuid::NewGuid(); }, TEXT("not this tank") },
		{ TEXT("pump condition above 1"), [](FAquariaTankState& T) { T.Filters[0].PumpCondition = 1.2; }, TEXT("PumpCondition must be within 0..1") },
		{ TEXT("maturity above 1"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[1].AobMaturity = 1.01; }, TEXT("medium 2") },
		{ TEXT("negative debris"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[0].DebrisInertMg = -3.0; }, TEXT("DebrisInertMg") },
		{ TEXT("two media with one id"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[2].SlotId = T.Filters[0].MediaSlots[0].SlotId; }, TEXT("Media slot id") },
		{ TEXT("unknown process"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[0].Process = static_cast<EAquariaFilterProcess>(9); }, TEXT("is not a filtration process") },
		{ TEXT("negative dissolved organics"), [](FAquariaTankState& T) { T.Water.DissolvedOrganicsMg = -1.0; }, TEXT("DissolvedOrganicsMg must be a number of at least 0") },
		{ TEXT("capture efficiency above 1"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[0].CaptureEfficiency = 1.5; }, TEXT("CaptureEfficiency must be within 0..1") },
		{ TEXT("chemical efficiency not a number"), [NaN](FAquariaTankState& T) { T.Filters[0].MediaSlots[2].ChemicalEfficiency = NaN; }, TEXT("ChemicalEfficiency") },
		{ TEXT("negative chemical load"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[2].ChemicalLoad = -1.0; }, TEXT("ChemicalLoad must be a number of at least 0") },
		{ TEXT("chemical medium fuller than full"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[2].ChemicalLoad = T.Filters[0].MediaSlots[2].ChemicalCapacity * 2.0; }, TEXT("is more than its ChemicalCapacity") },
		{ TEXT("unknown chemical target"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[2].ChemicalTarget = static_cast<EAquariaChemicalTarget>(7); }, TEXT("is not a target") },
		{ TEXT("a sponge with a chemical target"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[0].ChemicalTarget = EAquariaChemicalTarget::Ammonia; }, TEXT("Only a chemical medium may have a ChemicalTarget") },
		{ TEXT("aquascape item with negative tannins"), [](FAquariaTankState& T) { T.ScapeItems[0].TanninRemainingMg = -5.0; }, TEXT("TanninRemainingMg must be a number of at least 0") },
		{ TEXT("aquascape item with a tannin release rate above 1 a day"), [](FAquariaTankState& T) { T.ScapeItems[1].TanninReleasePerDay = 1.5; }, TEXT("TanninReleasePerDay must be within 0..1") },
		{ TEXT("aquascape item without id"), [](FAquariaTankState& T) { T.ScapeItems[0].ItemId.Invalidate(); }, TEXT("aquascape item 1") },
		{ TEXT("aquascape item without definition"), [](FAquariaTankState& T) { T.ScapeItems[1].DefinitionId = NAME_None; }, TEXT("DefinitionId is missing") },
		{ TEXT("aquascape item far away"), [](FAquariaTankState& T) { T.ScapeItems[0].PositionCm.Y = 5000.0; }, TEXT("PositionCm.Y must be within") },
		{ TEXT("aquascape item at no position"), [NaN](FAquariaTankState& T) { T.ScapeItems[0].PositionCm.Z = NaN; }, TEXT("PositionCm.Z") },
		{ TEXT("aquascape item turned by no angle"), [NaN](FAquariaTankState& T) { T.ScapeItems[0].YawDeg = NaN; }, TEXT("YawDeg is not a number") },
		{ TEXT("aquascape item of size 0"), [](FAquariaTankState& T) { T.ScapeItems[1].Scale = 0.0; }, TEXT("Scale must be greater than 0") },
		{ TEXT("two aquascape items with one id"), [](FAquariaTankState& T) { T.ScapeItems[1].ItemId = T.ScapeItems[0].ItemId; }, TEXT("Aquascape item id") },
		{ TEXT("items while marked to come from the setup"), [](FAquariaTankState& T) { T.bScapeFromSetup = true; }, TEXT("marked to take its aquascape from its setup") },
		{ TEXT("a room with a negative swing"), [](FAquariaTankState& T) { T.Room.DailySwingC = -1.0; }, TEXT("room: DailySwingC must be within") },
		{ TEXT("a room warmest at no hour"), [NaN](FAquariaTankState& T) { T.Room.WarmestHour = NaN; }, TEXT("WarmestHour must be within") },
		{ TEXT("a negative heat loss"), [](FAquariaTankState& T) { T.HeatLossWPerK = -1.0; }, TEXT("HeatLossWPerK must be within") },
		{ TEXT("a heater without id"), [](FAquariaTankState& T) { T.Heaters[0].HeaterId.Invalidate(); }, TEXT("HeaterId is missing") },
		{ TEXT("two heaters with one id"), [](FAquariaTankState& T) { const FAquariaHeaterState Copy = T.Heaters[0]; T.Heaters.Add(Copy); }, TEXT("Heater id") },
		{ TEXT("a heater without model"), [](FAquariaTankState& T) { T.Heaters[0].ModelId = NAME_None; }, TEXT("ModelId is missing") },
		{ TEXT("a heater of no power"), [NaN](FAquariaTankState& T) { T.Heaters[0].PowerW = NaN; }, TEXT("PowerW must be within") },
		{ TEXT("a heater set off its dial"), [](FAquariaTankState& T) { T.Heaters[0].SetpointC = 40.0; }, TEXT("SetpointC must be within") },
		{ TEXT("a heater whose dial runs backwards"), [](FAquariaTankState& T) { T.Heaters[0].MinSetpointC = 30.0; T.Heaters[0].MaxSetpointC = 20.0; }, TEXT("must not be above MaxSetpointC") },
		{ TEXT("a heater with a negative meter"), [](FAquariaTankState& T) { T.Heaters[0].EnergyUsedWh = -1.0; }, TEXT("EnergyUsedWh must be a number of at least 0") },
		{ TEXT("heaters while marked to come from the setup"), [](FAquariaTankState& T) { T.bHeatersFromSetup = true; }, TEXT("marked to take its heaters from its setup") },
	};
	for (const FCase& Case : Cases)
	{
		FAquariaTankState Broken = Good;
		Case.Break(Broken);
		FString Messages;
		TestTrue(FString::Printf(TEXT("Refused: %s (got: %s)"), Case.Name, *Messages), FailsWith(Broken, Case.Expected, Messages));
	}

	{
		// Media ids must be unique across all the tank's filters, not only within one.
		FAquariaTankState TwoFilters = Good;
		FAquariaFilterState Second = TwoFilters.Filters[0];
		Second.FilterId = FGuid::NewGuid();
		TwoFilters.Filters.Add(Second);
		FString Messages;
		TestTrue(TEXT("A medium id shared by two filters is refused"), FailsWith(TwoFilters, TEXT("Media slot id"), Messages));
	}
	{
		FAquariaTankState Many = Good;
		Many.Water.Ph = 20.0;
		Many.Fish[0].Hunger = -1.0;
		TArray<FString> Errors;
		AquariaStateValidation::ValidateTank(Many, Errors);
		TestEqual(TEXT("Every problem is reported, not only the first"), Errors.Num(), 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaScapeHostTest, "Aquaria.Sim.Host.ScapeItems", AquariaSimTest::Flags)

bool FAquariaScapeHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaStateValidationTest;
	AddExpectedMessagePlain(TEXT("PutScapeItem: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	AddExpectedMessagePlain(TEXT("PutScapeItem: Scale must be greater than 0"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("RemoveScapeItem: item"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("is used more than once"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("is already used in this simulation"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 3);

	FAquariaSimulation Simulation;
	FAquariaTankState Initial = AquariaSimTest::MakeTankWithFilter();
	const FGuid TankId = Initial.TankId;
	Initial.bScapeFromSetup = true;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Initial)));
	const FAquariaScapeItemState First = MakeScapeItem(TankId, 0);
	TestFalse(TEXT("No item is placed before the aquascape is taken from the setup"), Simulation.PutScapeItem(TankId, First, nullptr));

	FAquariaScapeItemState Second = MakeScapeItem(TankId, 1);
	TestFalse(TEXT("Two items with one id are refused"), Simulation.SetScape(TankId, { First, First }, {}, 1.0));
	TestTrue(TEXT("The setup's aquascape is set"), Simulation.SetScape(TankId, { First }, {}, 1.0));
	TestTrue(TEXT("...and the tank no longer waits for it"), !Simulation.FindTank(TankId)->bScapeFromSetup && Simulation.FindTank(TankId)->ScapeItems.Num() == 1);

	TestTrue(TEXT("An item is added"), Simulation.PutScapeItem(TankId, Second, nullptr));
	Second.PositionCm.X += 4.0;
	Second.YawDeg = 90.0;
	TestTrue(TEXT("An item with a known id is moved, not added"), Simulation.PutScapeItem(TankId, Second, nullptr));
	const FAquariaTankState* Tank = Simulation.FindTank(TankId);
	TestTrue(TEXT("...so the tank has two items, the second where it was moved"), Tank->ScapeItems.Num() == 2 && Tank->FindScapeItem(Second.ItemId) && *Tank->FindScapeItem(Second.ItemId) == Second);
	FAquariaScapeItemState Broken = Second;
	Broken.Scale = 0.0;
	TestFalse(TEXT("An unusable item is refused"), Simulation.PutScapeItem(TankId, Broken, nullptr));
	TestTrue(TEXT("...and the item is unchanged"), *Simulation.FindTank(TankId)->FindScapeItem(Second.ItemId) == Second);
	TestFalse(TEXT("Another tank's id is refused"), Simulation.PutScapeItem(FGuid::NewGuid(), Second, nullptr));

	TestTrue(TEXT("An item is removed"), Simulation.RemoveScapeItem(TankId, First.ItemId));
	TestFalse(TEXT("...only once"), Simulation.RemoveScapeItem(TankId, First.ItemId));
	TestEqual(TEXT("One item is left"), Simulation.FindTank(TankId)->ScapeItems.Num(), 1);

	// Every id in a save must be unique, so a new item may not take one already in use.
	FAquariaScapeItemState Clash = MakeScapeItem(TankId, 2);
	Clash.ItemId = Simulation.FindTank(TankId)->Filters[0].FilterId;
	TestFalse(TEXT("A new item may not take a filter's id"), Simulation.PutScapeItem(TankId, Clash, nullptr));
	Clash.ItemId = TankId;
	TestFalse(TEXT("...or its tank's"), Simulation.PutScapeItem(TankId, Clash, nullptr));
	TestFalse(TEXT("SetScape refuses such an id too"), Simulation.SetScape(TankId, { Second, Clash }, {}, 1.0));
	TestTrue(TEXT("...but takes the ids of the items it replaces"), Simulation.SetScape(TankId, { Second }, {}, 1.0));
	TestEqual(TEXT("...so one item is still there"), Simulation.FindTank(TankId)->ScapeItems.Num(), 1);
	TArray<FString> Errors;
	TestTrue(TEXT("The state is valid throughout"), AquariaStateValidation::ValidateTank(*Simulation.FindTank(TankId), Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaReplaceTankTest, "Aquaria.Sim.Host.ReplaceTank", AquariaSimTest::Flags)

bool FAquariaReplaceTankTest::RunTest(const FString& Parameters)
{
	using namespace AquariaStateValidationTest;
	AddExpectedMessagePlain(TEXT("is not registered; nothing replaced"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	FAquariaSimulation Simulation;
	const FAquariaTankState Saved = MakeLivedInTank();
	const FGuid TankId = Saved.TankId;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(FAquariaTankState(Saved)));
	Simulation.RunSteps(120);
	TestNotNull(TEXT("Running steps leaves a report"), Simulation.FindLastReport(TankId));
	TestTrue(TEXT("Time moved on"), Simulation.FindTank(TankId)->SimTimeSeconds > Saved.SimTimeSeconds);

	TestTrue(TEXT("A registered tank's state can be replaced"), Simulation.ReplaceTank(FAquariaTankState(Saved)));
	const FAquariaTankState* Now = Simulation.FindTank(TankId);
	TestTrue(TEXT("...and is exactly the saved state again"), Now && Now->SimTimeSeconds == Saved.SimTimeSeconds
		&& Now->Water.AmmoniaMgN == Saved.Water.AmmoniaMgN && Now->Fish.Num() == Saved.Fish.Num()
		&& Now->Filters[0].MediaSlots[0].DebrisInertMg == Saved.Filters[0].MediaSlots[0].DebrisInertMg);
	TestNull(TEXT("The old step report is forgotten (it described the old state)"), Simulation.FindLastReport(TankId));
	TestEqual(TEXT("Still one tank"), Simulation.GetTankCount(), 1);

	FAquariaTankState Stranger = Saved;
	Stranger.TankId = FGuid::NewGuid();
	TestFalse(TEXT("An unregistered tank cannot be replaced"), Simulation.ReplaceTank(MoveTemp(Stranger)));
	TestEqual(TEXT("...and is not added either"), Simulation.GetTankCount(), 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
