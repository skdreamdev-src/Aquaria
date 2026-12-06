// M4 tests: the strict check a loaded tank state must pass, and replacing a registered tank's
// state (what loading a save does to the simulation host).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTestHelpers.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include <limits>

namespace AquariaStateValidationTest
{
	/** A tank that has lived a little: filter, fish, food, debris and bacteria. */
	FAquariaTankState MakeLivedInTank()
	{
		using namespace AquariaSimTest;
		const FAquariaSimTuning Tuning;
		FAquariaTankState Tank = MakeTankWithFilter();
		AddFishSchool(Tank, 6, 0.5, 0.6);
		SetMaturity(Tank, 0.4, 0.2);
		FAquariaTankSimulator::Feed(Tank, Tuning, 30.0);
		for (int32 Step = 0; Step < 600; ++Step)
		{
			FAquariaTankSimulator::Step(Tank, Tuning, StepSeconds);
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
		{ TEXT("ammonia not a number"), [NaN](FAquariaTankState& T) { T.Water.AmmoniaMgN = NaN; }, TEXT("AmmoniaMgN must be a number of at least 0") },
		{ TEXT("negative nitrate"), [](FAquariaTankState& T) { T.Water.NitrateMgN = -0.5; }, TEXT("NitrateMgN must be a number of at least 0") },
		{ TEXT("negative ledger entry"), [](FAquariaTankState& T) { T.Ledger.AddedAsFoodMgN = -1.0; }, TEXT("nitrogen ledger: AddedAsFoodMgN") },
		{ TEXT("hunger above 1"), [](FAquariaTankState& T) { T.Fish[2].Hunger = 1.5; }, TEXT("fish 3") },
		{ TEXT("fish without id"), [](FAquariaTankState& T) { T.Fish[0].FishId.Invalidate(); }, TEXT("FishId is missing") },
		{ TEXT("two fish with one id"), [](FAquariaTankState& T) { T.Fish[1].FishId = T.Fish[0].FishId; }, TEXT("is used more than once") },
		{ TEXT("fish without species"), [](FAquariaTankState& T) { T.Fish[0].SpeciesId = NAME_None; }, TEXT("SpeciesId is missing") },
		{ TEXT("filter of another tank"), [](FAquariaTankState& T) { T.Filters[0].TankId = FGuid::NewGuid(); }, TEXT("not this tank") },
		{ TEXT("pump condition above 1"), [](FAquariaTankState& T) { T.Filters[0].PumpCondition = 1.2; }, TEXT("PumpCondition must be within 0..1") },
		{ TEXT("maturity above 1"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[1].AobMaturity = 1.01; }, TEXT("medium 2") },
		{ TEXT("negative debris"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[0].DebrisInertMg = -3.0; }, TEXT("DebrisInertMg") },
		{ TEXT("two media with one id"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[2].SlotId = T.Filters[0].MediaSlots[0].SlotId; }, TEXT("Media slot id") },
		{ TEXT("unknown process"), [](FAquariaTankState& T) { T.Filters[0].MediaSlots[0].Process = static_cast<EAquariaFilterProcess>(9); }, TEXT("is not a filtration process") },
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
