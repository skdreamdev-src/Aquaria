// M2 simulation-core additions: the feeding outcome, starting conditions, derived ids, species
// specs, and the multi-tank simulation host that the game's world subsystem drives.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimIds.h"
#include "AquariaSimulation.h"
#include "AquariaSpeciesSpec.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeedResultTest, "Aquaria.Sim.Fish.FeedResultMatchesSimulation", AquariaSimTest::Flags)

bool FAquariaFeedResultTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTank();
	// Appetite = hunger x 2 % of body mass: 40, 10 and 0 mg.
	const FGuid Big = FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("a"), 2.0, 1.0).FishId;
	const FGuid Small = FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("b"), 1.0, 0.5).FishId;
	FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("c"), 3.0, 0.0);

	FAquariaFeedResult Result;
	const double Eaten = FAquariaTankSimulator::Feed(Tank, Tuning, 25.0, &Result);
	TestEqual(TEXT("Result food"), Result.FoodMg, 25.0, 0.0);
	TestEqual(TEXT("Result eaten equals the return value"), Result.EatenMg, Eaten, 0.0);
	TestEqual(TEXT("All of a small feeding is eaten"), Result.EatenMg, 25.0, 1e-12);
	TestEqual(TEXT("Nothing left over"), Result.UneatenMg, 0.0, 1e-12);
	if (TestEqual(TEXT("Only fish that ate have a meal"), Result.Meals.Num(), 2))
	{
		TestEqual(TEXT("Meals are in tank order"), Result.Meals[0].FishId, Big);
		TestEqual(TEXT("Meals are in tank order"), Result.Meals[1].FishId, Small);
		TestEqual(TEXT("Food is shared by appetite (40:10)"), Result.Meals[0].EatenMg, 20.0, 1e-12);
		TestEqual(TEXT("Food is shared by appetite (40:10)"), Result.Meals[1].EatenMg, 5.0, 1e-12);
	}

	FAquariaFeedResult Overfed;
	const double ParticulatesBefore = Tank.Water.GetSuspendedSolidsMg();
	FAquariaTankSimulator::Feed(Tank, Tuning, 500.0, &Overfed);
	double MealSum = 0.0;
	for (const FAquariaFishMeal& Meal : Overfed.Meals)
	{
		MealSum += Meal.EatenMg;
	}
	TestEqual(TEXT("Meals add up to the eaten mass"), MealSum, Overfed.EatenMg, 1e-9);
	TestEqual(TEXT("Remaining appetite is eaten (20 + 5 mg)"), Overfed.EatenMg, 25.0, 1e-9);
	TestEqual(TEXT("Eaten + uneaten = food"), Overfed.EatenMg + Overfed.UneatenMg, 500.0, 1e-9);
	TestEqual(TEXT("Uneaten food becomes suspended particulates (plus feces)"),
		Tank.Water.GetSuspendedSolidsMg() - ParticulatesBefore, Overfed.UneatenMg + Overfed.EatenMg * Tuning.FecesDryMassFraction, 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFeedInvalidTest, "Aquaria.Sim.Fish.FeedIgnoresInvalidAmounts", AquariaSimTest::Flags)

bool FAquariaFeedInvalidTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTank();
	AddFishSchool(Tank, 3, 2.0, 1.0);

	for (const double Food : { 0.0, -5.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN() })
	{
		FAquariaFeedResult Result;
		Result.FoodMg = 123.0; // must be overwritten
		Result.Meals.AddDefaulted();
		const double Eaten = FAquariaTankSimulator::Feed(Tank, Tuning, Food, &Result);
		TestEqual(*FString::Printf(TEXT("Nothing eaten for %g"), Food), Eaten, 0.0, 0.0);
		TestTrue(*FString::Printf(TEXT("Empty result for %g"), Food), Result.FoodMg == 0.0 && Result.EatenMg == 0.0 && Result.UneatenMg == 0.0 && Result.Meals.IsEmpty());
	}
	TestEqual(TEXT("No food nitrogen recorded"), Tank.Ledger.AddedAsFoodMgN, 0.0, 0.0);
	TestEqual(TEXT("Hunger unchanged"), Tank.Fish[0].Hunger, 1.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDailyRationTest, "Aquaria.Sim.Fish.DailyRation", AquariaSimTest::Flags)

bool FAquariaDailyRationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeTank();
	TestEqual(TEXT("No fish, no ration"), FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning), 0.0, 0.0);

	AddFishSchool(Tank, 4, 2.0, 1.0);
	FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("big"), 10.0, 1.0);
	const double Ration = FAquariaTankSimulator::GetDailyRationMg(Tank, Tuning);
	TestEqual(TEXT("Ration = 2 % of total body mass (18 g -> 360 mg)"), Ration, 360.0, 1e-9);

	FAquariaFeedResult Result;
	FAquariaTankSimulator::Feed(Tank, Tuning, Ration, &Result);
	TestEqual(TEXT("Fully hungry fish eat one full ration"), Result.EatenMg, Ration, 1e-9);
	TestEqual(TEXT("A full ration leaves nothing over"), Result.UneatenMg, 0.0, 1e-9);
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		TestEqual(TEXT("A full ration satisfies every fish"), Fish.Hunger, 0.0, 1e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSetMaturityTest, "Aquaria.Sim.Filter.SetBacterialMaturity", AquariaSimTest::Flags)

bool FAquariaSetMaturityTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	FAquariaTankState Tank = MakeTankWithFilter();
	FAquariaFilterState& Filter = Tank.Filters[0];

	FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.9, 0.8);
	TestEqual(TEXT("Sponge hosts bacteria (AOB)"), Filter.MediaSlots[SpongeSlot].AobMaturity, 0.9, 0.0);
	TestEqual(TEXT("Rings host bacteria (NOB)"), Filter.MediaSlots[RingsSlot].NobMaturity, 0.8, 0.0);
	TestEqual(TEXT("Carbon has no bio capacity and stays empty"), Filter.MediaSlots[CarbonSlot].AobMaturity, 0.0, 0.0);

	FAquariaTankSimulator::SetBacterialMaturity(Filter, 2.0, -1.0);
	TestEqual(TEXT("Maturity is clamped to 1"), Filter.MediaSlots[RingsSlot].AobMaturity, 1.0, 0.0);
	TestEqual(TEXT("Maturity is clamped to 0"), Filter.MediaSlots[RingsSlot].NobMaturity, 0.0, 0.0);

	FAquariaTankSimulator::SetBacterialMaturity(Filter, std::numeric_limits<double>::quiet_NaN(), 0.5);
	TestEqual(TEXT("Non-finite maturity becomes 0"), Filter.MediaSlots[RingsSlot].AobMaturity, 0.0, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDerivedIdsTest, "Aquaria.Sim.Ids.DerivedIdsAreStableAndDistinct", AquariaSimTest::Flags)

bool FAquariaDerivedIdsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	const FGuid Parent(0x12345678, 0x9abcdef0, 0x0fedcba9, 0x87654321);
	const FGuid A = AquariaIds::Derive(Parent, TEXT("filter"), 0);
	TestTrue(TEXT("Derived id is valid"), A.IsValid());
	TestEqual(TEXT("Same inputs give the same id"), AquariaIds::Derive(Parent, TEXT("filter"), 0), A);
	TestNotEqual(TEXT("Another index gives another id"), AquariaIds::Derive(Parent, TEXT("filter"), 1), A);
	TestNotEqual(TEXT("Another name gives another id"), AquariaIds::Derive(Parent, TEXT("fish"), 0), A);
	TestNotEqual(TEXT("Another parent gives another id"), AquariaIds::Derive(FGuid(1, 2, 3, 4), TEXT("filter"), 0), A);
	TestNotEqual(TEXT("A child id differs from its parent"), A, Parent);
	TestFalse(TEXT("An invalid parent gives an invalid id"), AquariaIds::Derive(FGuid(), TEXT("filter"), 0).IsValid());

	FAquariaTankState First = MakeTank();
	FAquariaTankState Second = MakeTank();
	const FGuid FilterId = FGuid::NewGuid();
	// Copy the ids at once: installing another filter may move the tank's filter array.
	const FGuid FirstRingsId = FAquariaTankSimulator::InstallFilter(First, MakeCompactCanisterSpec(), FilterId).MediaSlots[RingsSlot].SlotId;
	const FGuid SecondRingsId = FAquariaTankSimulator::InstallFilter(Second, MakeCompactCanisterSpec(), FilterId).MediaSlots[RingsSlot].SlotId;
	const FGuid OtherRingsId = FAquariaTankSimulator::InstallFilter(Second, MakeCompactCanisterSpec(), FGuid::NewGuid()).MediaSlots[RingsSlot].SlotId;
	TestEqual(TEXT("The same filter id gives the same slot ids"), FirstRingsId, SecondRingsId);
	TestNotEqual(TEXT("Another filter has other slot ids"), SecondRingsId, OtherRingsId);

	// Slot ids follow the medium a slot holds, not its position: reordering a model's slots keeps
	// each medium's id, and slots holding the same medium are told apart by their order.
	auto SlotIdsByMedium = [](const FAquariaFilterModelSpec& Model, const FGuid& Id)
	{
		FAquariaTankState Tank = MakeTank();
		TMap<FName, TArray<FGuid>> Ids;
		for (const FAquariaMediaSlotState& Slot : FAquariaTankSimulator::InstallFilter(Tank, Model, Id).MediaSlots)
		{
			Ids.FindOrAdd(Slot.MediaId).Add(Slot.SlotId);
		}
		return Ids;
	};
	const FAquariaFilterModelSpec Canister = MakeCompactCanisterSpec();
	FAquariaFilterModelSpec Reordered = Canister;
	Reordered.MediaSlots = { Canister.MediaSlots[CarbonSlot], Canister.MediaSlots[SpongeSlot], Canister.MediaSlots[RingsSlot] };
	FAquariaFilterModelSpec TwoSponges = Canister;
	TwoSponges.MediaSlots.Insert(Canister.MediaSlots[SpongeSlot], 0);
	const TMap<FName, TArray<FGuid>> InOrder = SlotIdsByMedium(Canister, FilterId);
	const TMap<FName, TArray<FGuid>> OutOfOrder = SlotIdsByMedium(Reordered, FilterId);
	const TMap<FName, TArray<FGuid>> Doubled = SlotIdsByMedium(TwoSponges, FilterId);
	const FName Sponge = Canister.MediaSlots[SpongeSlot].MediaId;
	const FName Rings = Canister.MediaSlots[RingsSlot].MediaId;
	const FName Carbon = Canister.MediaSlots[CarbonSlot].MediaId;
	TestTrue(TEXT("Each medium has one slot id in the canister"), InOrder.Num() == 3 && InOrder.FindRef(Sponge).Num() == 1 && InOrder.FindRef(Rings).Num() == 1 && InOrder.FindRef(Carbon).Num() == 1);
	TestTrue(TEXT("Reordering a filter model's slots keeps each medium's slot id"), OutOfOrder.OrderIndependentCompareEqual(InOrder));
	const TArray<FGuid> SingleSponge = InOrder.FindRef(Sponge);
	const TArray<FGuid> Sponges = Doubled.FindRef(Sponge);
	TestTrue(TEXT("Two slots with the same medium get different ids, the first keeping the single slot's id"),
		SingleSponge.Num() == 1 && Sponges.Num() == 2 && Sponges[0] != Sponges[1] && Sponges[0] == SingleSponge[0]);
	TestTrue(TEXT("Adding a slot keeps the other media's slot ids"), Doubled.FindRef(Rings) == InOrder.FindRef(Rings) && Doubled.FindRef(Carbon) == InOrder.FindRef(Carbon));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSpeciesSpecTest, "Aquaria.Sim.Species.SpecValidation", AquariaSimTest::Flags)

bool FAquariaSpeciesSpecTest::RunTest(const FString& Parameters)
{
	TArray<FString> Errors;
	TestTrue(TEXT("Default spec is valid"), FAquariaSpeciesSimSpec().Validate(Errors));
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}

	const FAquariaToleranceRange Range(6.0, 8.0, 7.0);
	TestTrue(TEXT("Range contains its bounds"), Range.Contains(6.0) && Range.Contains(8.0) && Range.Contains(7.2));
	TestFalse(TEXT("Range excludes values outside"), Range.Contains(5.99) || Range.Contains(8.01) || Range.Contains(std::numeric_limits<double>::quiet_NaN()));

	FAquariaSpeciesSimSpec Broken;
	Broken.AdultBodyMassG = 0.0;
	Broken.TemperatureC = FAquariaToleranceRange(28.0, 22.0, 25.0); // inverted
	Broken.Ph = FAquariaToleranceRange(6.0, 7.0, 7.5); // preferred outside the range
	TArray<FString> BrokenErrors;
	TestFalse(TEXT("Invalid spec is rejected"), Broken.Validate(BrokenErrors));
	TestEqual(TEXT("Each problem is reported"), BrokenErrors.Num(), 3);

	FAquariaSpeciesSimSpec OutOfModel;
	OutOfModel.TemperatureC = FAquariaToleranceRange(30.0, 45.0, 35.0);
	TArray<FString> ModelErrors;
	TestFalse(TEXT("Ranges outside what the model simulates are rejected"), OutOfModel.Validate(ModelErrors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHostRegistryTest, "Aquaria.Sim.Host.RegistersTanksById", AquariaSimTest::Flags)

bool FAquariaHostRegistryTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	FAquariaSimulation Sim;
	FAquariaTankState TankA = MakeTankWithFilter();
	const FGuid IdA = TankA.TankId;
	TestTrue(TEXT("A tank registers"), Sim.AddTank(MoveTemp(TankA)));

	AddExpectedMessagePlain(TEXT("is already registered"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaTankState Duplicate = MakeTank();
	Duplicate.TankId = IdA;
	TestFalse(TEXT("A duplicate id is refused"), Sim.AddTank(MoveTemp(Duplicate)));
	TestEqual(TEXT("The first tank is untouched"), Sim.FindTank(IdA)->Filters.Num(), 1);

	AddExpectedMessagePlain(TEXT("has no valid id"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaTankState NoId = MakeTank();
	NoId.TankId.Invalidate();
	TestFalse(TEXT("An invalid id is refused"), Sim.AddTank(MoveTemp(NoId)));

	int32 Builds = 0;
	bool bAdded = true;
	const FAquariaTankState* Found = Sim.FindOrAddTank(IdA, [&Builds]() { ++Builds; return FAquariaTankState(); }, bAdded);
	TestTrue(TEXT("FindOrAdd returns the registered tank"), Found == Sim.FindTank(IdA));
	TestFalse(TEXT("... without adding"), bAdded);
	TestEqual(TEXT("... and without building a new state"), Builds, 0);

	const FGuid IdB = FGuid::NewGuid();
	const FAquariaTankState* Added = Sim.FindOrAddTank(IdB, [&Builds, IdB]() { ++Builds; return FAquariaTankSimulator::MakeTank(IdB, 100.0, 25.0, 7.0, 2.0); }, bAdded);
	TestTrue(TEXT("FindOrAdd registers a new tank"), Added != nullptr && bAdded && Builds == 1 && Sim.ContainsTank(IdB));

	AddExpectedMessagePlain(TEXT("the initial state has id"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	const FGuid IdC = FGuid::NewGuid();
	TestNull(TEXT("A built state with another id is refused"),
		Sim.FindOrAddTank(IdC, []() { return FAquariaTankSimulator::MakeTank(FGuid::NewGuid(), 100.0, 25.0, 7.0, 2.0); }, bAdded));
	TestFalse(TEXT("... and not registered"), Sim.ContainsTank(IdC));

	TArray<FGuid> Expected = { IdA, IdB };
	Expected.Sort();
	TestEqual(TEXT("Tank ids are listed sorted"), Sim.GetTankIds(), Expected);

	TestTrue(TEXT("A tank can be removed"), Sim.RemoveTank(IdA));
	TestFalse(TEXT("Removing twice reports false"), Sim.RemoveTank(IdA));
	TestEqual(TEXT("One tank left"), Sim.GetTankCount(), 1);

	AddExpectedMessagePlain(TEXT("is not registered"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FAquariaFeedResult Result;
	TestFalse(TEXT("Feeding an unknown tank fails"), Sim.FeedTank(IdA, 10.0, Result));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHostMatchesDirectTest, "Aquaria.Sim.Host.MatchesDirectStepping", AquariaSimTest::Flags)

bool FAquariaHostMatchesDirectTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	FAquariaSimulation Sim;
	Sim.Clock.TimeScale = 3600.0; // one game hour per real second

	// Two different tanks, and identical copies stepped directly for comparison.
	FAquariaTankState A = MakeTankWithFilter();
	AddFishSchool(A, 8, 2.0, 0.5);
	SetMaturity(A, 0.5, 0.3);
	FAquariaTankState B = MakeTankWithFilter(false);
	AddFishSchool(B, 3, 4.0, 1.0);
	FAquariaTankState DirectA = A;
	FAquariaTankState DirectB = B;
	const FGuid IdA = A.TankId;
	const FGuid IdB = B.TankId;
	Sim.AddTank(MoveTemp(A));
	Sim.AddTank(MoveTemp(B));

	FAquariaFeedResult HostFeed;
	TestTrue(TEXT("Feeding a registered tank works"), Sim.FeedTank(IdA, 80.0, HostFeed));
	FAquariaFeedResult DirectFeed;
	FAquariaTankSimulator::Feed(DirectA, Sim.Tuning, 80.0, &DirectFeed);
	TestEqual(TEXT("Host feeding equals direct feeding"), HostFeed.EatenMg, DirectFeed.EatenMg, 0.0);

	// Irregular frame times (30-144 fps with hitches) over about 30 real seconds.
	const double Deltas[] = { 1.0 / 60.0, 1.0 / 144.0, 1.0 / 30.0, 0.2, 1.0 / 90.0, 0.05 };
	int32 TotalSteps = 0;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		const int32 Steps = Sim.AdvanceRealTime(Deltas[Frame % UE_ARRAY_COUNT(Deltas)]);
		TotalSteps += Steps;
		if (Steps > 0)
		{
			const FAquariaStepReport* Report = Sim.FindLastReport(IdB);
			TestTrue(TEXT("Each tank reports the steps of the last advance"), Report && Report->Steps == Steps);
		}
	}
	TestTrue(TEXT("Steps were run"), TotalSteps > 0);
	for (int32 Step = 0; Step < TotalSteps; ++Step)
	{
		FAquariaTankSimulator::Step(DirectA, Sim.Tuning, Sim.Clock.StepSeconds);
		FAquariaTankSimulator::Step(DirectB, Sim.Tuning, Sim.Clock.StepSeconds);
	}
	FString Difference;
	TestTrue(TEXT("Host tank A equals direct stepping"), AreTanksIdentical(*Sim.FindTank(IdA), DirectA, Difference));
	if (!Difference.IsEmpty())
	{
		AddError(Difference);
	}
	TestTrue(TEXT("Host tank B equals direct stepping"), AreTanksIdentical(*Sim.FindTank(IdB), DirectB, Difference));

	Sim.Clock.bPaused = true;
	const double TimeBefore = Sim.FindTank(IdA)->SimTimeSeconds;
	TestEqual(TEXT("A paused clock runs no steps"), Sim.AdvanceRealTime(0.1), 0);
	TestEqual(TEXT("A paused tank does not change"), Sim.FindTank(IdA)->SimTimeSeconds, TimeBefore, 0.0);
	Sim.RunSteps(2);
	TestEqual(TEXT("RunSteps ignores pause (fast-forward)"), Sim.FindTank(IdA)->SimTimeSeconds, TimeBefore + 2.0 * Sim.Clock.StepSeconds, 1e-9);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
