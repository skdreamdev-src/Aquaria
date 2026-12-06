// Buying and rehoming fish (M21): the host adds fish of a species the tank knows, up to the tank's
// limit, and takes a living fish out, leaving its undigested nitrogen in the water so the system's
// nitrogen balances; and the stocking rule of thumb the panels judge a tank by.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimulation.h"
#include "AquariaStocking.h"

namespace AquariaStockingTests
{
	const FName Tetra(TEXT("species.test.tetra"));
	const FName Cichlid(TEXT("species.test.cichlid"));

	FAquariaTankSpecies MakeSpecies(FName Id, double LengthCm, double BodyMassG)
	{
		FAquariaTankSpecies Species;
		Species.SpeciesId = Id;
		Species.Sim.AdultBodyMassG = BodyMassG;
		Species.Sim.TemperatureC = FAquariaToleranceRange(22.0, 28.0, 25.0);
		Species.Sim.Ph = FAquariaToleranceRange(6.0, 8.0, 7.0);
		Species.SocialGroupMinimum = 1;
		Species.AdultLengthCm = LengthCm;
		return Species;
	}

	/** A 100 L tank at 25 degC and pH 7, knowing a 3.5 cm tetra (0.8 g) and a 9 cm cichlid (12 g). */
	FAquariaTankState MakeStockingTank(double VolumeL = 100.0)
	{
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid::NewGuid(), VolumeL, 25.0, 7.0, AquariaSimTest::KhDkh);
		Tank.Species = { MakeSpecies(Tetra, 3.5, 0.8), MakeSpecies(Cichlid, 9.0, 12.0) };
		return Tank;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaBuyAndRehomeFishTest, "Aquaria.Sim.Stocking.BuyAndRehome", AquariaSimTest::Flags)

bool FAquariaBuyAndRehomeFishTest::RunTest(const FString& Parameters)
{
	using namespace AquariaStockingTests;
	FAquariaSimulation Simulation;
	FAquariaTankState Start = MakeStockingTank();
	const FGuid TankId = Start.TankId;
	Simulation.AddTank(MoveTemp(Start));

	// Refusals change nothing.
	AddExpectedMessagePlain(TEXT("AddTankFish:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 6);
	TestTrue(TEXT("An unknown tank takes no fish"), Simulation.AddTankFish(FGuid::NewGuid(), Tetra, 1).IsEmpty());
	TestTrue(TEXT("A species the tank has no values for is refused"), Simulation.AddTankFish(TankId, TEXT("species.test.unknown"), 1).IsEmpty());
	TestTrue(TEXT("So is a count below 1"), Simulation.AddTankFish(TankId, Tetra, 0).IsEmpty());
	TestTrue(TEXT("...or more than the tank holds"), Simulation.AddTankFish(TankId, Tetra, AquariaFishLimits::MaxFishPerTank + 1).IsEmpty());
	TestEqual(TEXT("...and the tank has no fish"), Simulation.FindTank(TankId)->Fish.Num(), 0);

	// Six tetras: adults, healthy, calm and half hungry, each with its own new id.
	const TArray<FGuid> Bought = Simulation.AddTankFish(TankId, Tetra, 6);
	const FAquariaTankState* Tank = Simulation.FindTank(TankId);
	TestEqual(TEXT("Six fish are added"), Bought.Num(), 6);
	TestEqual(TEXT("...to the tank"), Tank->Fish.Num(), 6);
	bool bAsBought = true;
	TSet<FGuid> Ids;
	for (const FAquariaFishState& Fish : Tank->Fish)
	{
		bAsBought &= Fish.SpeciesId == Tetra && Fish.BodyMassG == 0.8 && Fish.Health == 1.0 && Fish.Stress == 0.0 && Fish.Hunger == 0.5
			&& Fish.PendingExcretionMgN == 0.0 && Bought.Contains(Fish.FishId);
		Ids.Add(Fish.FishId);
	}
	TestTrue(TEXT("...each an adult of its species, healthy, calm and half hungry"), bAsBought);
	TestEqual(TEXT("...with ids of their own"), Ids.Num(), 6);
	FString Problem;
	TestTrue(FString::Printf(TEXT("The tank stays valid (%s)"), *Problem), AquariaSimTest::IsTankValid(*Tank, Problem));

	// Up to the limit, living and dead together.
	TestEqual(TEXT("The tank fills to its limit"), Simulation.AddTankFish(TankId, Cichlid, AquariaFishLimits::MaxFishPerTank - 6).Num(), AquariaFishLimits::MaxFishPerTank - 6);
	TestTrue(TEXT("...and takes no more"), Simulation.AddTankFish(TankId, Tetra, 1).IsEmpty());
	{
		FAquariaSimulation WithBody;
		FAquariaTankState Bodies = MakeStockingTank();
		const FGuid BodiesId = Bodies.TankId;
		FAquariaDeadFish Body;
		Body.FishId = FGuid::NewGuid();
		Body.SpeciesId = Tetra;
		Bodies.DeadFish.Add(Body);
		WithBody.AddTank(MoveTemp(Bodies));
		TestEqual(TEXT("A dead fish still in the tank takes a place"), WithBody.AddTankFish(BodiesId, Tetra, AquariaFishLimits::MaxFishPerTank).Num(), 0);
		TestEqual(TEXT("...so one fewer fits"), WithBody.AddTankFish(BodiesId, Tetra, AquariaFishLimits::MaxFishPerTank - 1).Num(), AquariaFishLimits::MaxFishPerTank - 1);
	}

	// Rehoming: the fish leaves; its undigested meal stays in the water as ammonia, so the system's nitrogen is unchanged.
	FAquariaSimulation Fed;
	FAquariaTankState FedStart = MakeStockingTank();
	const FGuid FedId = FedStart.TankId;
	Fed.AddTank(MoveTemp(FedStart));
	const TArray<FGuid> School = Fed.AddTankFish(FedId, Tetra, 4);
	FAquariaFeedResult Meal;
	TestTrue(TEXT("The fish are fed"), Fed.FeedTank(FedId, 40.0, Meal));
	const FAquariaTankState* FedTank = Fed.FindTank(FedId);
	const FAquariaFishState* Leaving = FedTank->FindFish(School[0]);
	const double Pending = Leaving ? Leaving->PendingExcretionMgN : 0.0;
	TestTrue(FString::Printf(TEXT("...so the one leaving holds undigested nitrogen (%.4f mg N)"), Pending), Pending > 0.0);
	const double SystemBefore = FedTank->GetSystemNitrogenMgN();
	const double LedgerBefore = FedTank->Ledger.GetNetAddedMgN();
	const double AmmoniaBefore = FedTank->Water.AmmoniaMgN;
	const double AlkalinityBefore = FedTank->Water.AlkalinityMgCaCO3;
	TestTrue(TEXT("A living fish is rehomed"), Fed.RemoveTankFish(FedId, School[0]));
	FedTank = Fed.FindTank(FedId);
	TestTrue(TEXT("...and is gone"), FedTank->Fish.Num() == 3 && !FedTank->FindFish(School[0]));
	TestEqual(TEXT("...its undigested nitrogen left in the water as ammonia"), FedTank->Water.AmmoniaMgN, AmmoniaBefore + Pending, 1e-12);
	TestEqual(TEXT("...with the alkalinity excretion adds"), FedTank->Water.AlkalinityMgCaCO3, AlkalinityBefore + Pending * AquariaUnits::AlkalinityPerNitrogen, 1e-9);
	TestEqual(TEXT("The system's nitrogen is unchanged"), FedTank->GetSystemNitrogenMgN(), SystemBefore, 1e-9);
	TestEqual(TEXT("...and the ledger needs no entry"), FedTank->Ledger.GetNetAddedMgN(), LedgerBefore, 1e-12);
	TestFalse(TEXT("A fish already rehomed cannot be again"), Fed.RemoveTankFish(FedId, School[0]));
	AddExpectedMessagePlain(TEXT("RemoveTankFish: tank"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	TestFalse(TEXT("Nor can a fish of an unknown tank"), Fed.RemoveTankFish(FGuid::NewGuid(), School[1]));
	TestTrue(FString::Printf(TEXT("The tank stays valid (%s)"), *Problem), AquariaSimTest::IsTankValid(*FedTank, Problem));

	// After the review: a sick fish is not rehomed. No one takes one, and moving a dying fish out
	// would spare the day's care its death.
	{
		FAquariaTankState Sick = *Fed.FindTank(FedId);
		FAquariaFishState* Weak = Sick.Fish.FindByPredicate([&School](const FAquariaFishState& Fish) { return Fish.FishId == School[1]; });
		if (TestNotNull(TEXT("A fish to make sick"), Weak))
		{
			Weak->Health = 0.5;
			TestTrue(TEXT("The tank takes the sick fish"), Fed.ReplaceTank(MoveTemp(Sick)));
			AddExpectedMessagePlain(TEXT("RemoveTankFish: fish"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
			TestFalse(TEXT("A fish at half health is not rehomed"), Fed.RemoveTankFish(FedId, School[1]));
			TestTrue(TEXT("...and stays in the tank"), Fed.FindTank(FedId)->Fish.Num() == 3 && Fed.FindTank(FedId)->FindFish(School[1]));
		}
		const FAquariaSimTuning& Tuning = Fed.Tuning;
		FAquariaFishState Probe;
		Probe.Health = Tuning.FishRehomeMinHealth;
		TestTrue(TEXT("A fish exactly at the threshold can be"), AquariaStocking::CanRehome(Probe, Tuning));
		Probe.Health = Tuning.FishRehomeMinHealth - 0.01;
		TestFalse(TEXT("...one just below it cannot"), AquariaStocking::CanRehome(Probe, Tuning));
		Probe.Health = std::numeric_limits<double>::quiet_NaN();
		TestFalse(TEXT("...nor one whose health is not a number"), AquariaStocking::CanRehome(Probe, Tuning));
		FedTank = Fed.FindTank(FedId);
	}

	// A day on, nitrogen still balances: what the system holds changed by what the ledger says came and went.
	const double SystemStart = FedTank->GetSystemNitrogenMgN();
	const double LedgerStart = FedTank->Ledger.GetNetAddedMgN();
	Fed.RunSteps(FMath::RoundToInt32(AquariaSimTest::Day / Fed.Clock.StepSeconds));
	FedTank = Fed.FindTank(FedId);
	TestEqual(TEXT("A day later the nitrogen balances"), FedTank->GetSystemNitrogenMgN() - SystemStart, FedTank->Ledger.GetNetAddedMgN() - LedgerStart, 1e-6);
	TestEqual(TEXT("...and the three fish live on"), FedTank->Fish.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaStockingLoadTest, "Aquaria.Sim.Stocking.Load", AquariaSimTest::Flags)

bool FAquariaStockingLoadTest::RunTest(const FString& Parameters)
{
	using namespace AquariaStockingTests;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeStockingTank(100.0);
	TestEqual(TEXT("An empty tank's fish add up to nothing"), AquariaStocking::GetAdultLengthCm(Tank), 0.0);
	TestEqual(TEXT("100 L carry 67 cm of adult fish by the rule"), AquariaStocking::GetCapacityCm(Tank, Tuning), 67.0, 1e-9);
	for (int32 Index = 0; Index < 10; ++Index)
	{
		FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), Tetra, 0.8, 0.5);
	}
	FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), Cichlid, 12.0, 0.5);
	FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), TEXT("species.test.unknown"), 1.0, 0.5);
	TestEqual(TEXT("Fish count at their species' adult length, an unknown species at nothing"), AquariaStocking::GetAdultLengthCm(Tank), 44.0, 1e-9);
	TestEqual(TEXT("The load is their share of the capacity"), AquariaStocking::GetLoad(Tank, Tuning), 44.0 / 67.0, 1e-12);
	TestEqual(TEXT("...and with fish about to be bought"), AquariaStocking::GetLoad(Tank, Tuning, 23.0), 1.0, 1e-12);
	TestEqual(TEXT("...a negative extra counting nothing"), AquariaStocking::GetLoad(Tank, Tuning, -10.0), 44.0 / 67.0, 1e-12);
	Tank.DeadFish.AddDefaulted();
	TestEqual(TEXT("Dead fish do not count"), AquariaStocking::GetAdultLengthCm(Tank), 44.0, 1e-9);

	TestEqual(TEXT("Comfortable up to 80%"), AquariaStocking::GetBand(0.8), EAquariaWaterBand::Safe);
	TestEqual(TEXT("Crowded above it"), AquariaStocking::GetBand(0.81), EAquariaWaterBand::Caution);
	TestEqual(TEXT("...up to full"), AquariaStocking::GetBand(1.0), EAquariaWaterBand::Caution);
	TestEqual(TEXT("Overstocked beyond"), AquariaStocking::GetBand(1.01), EAquariaWaterBand::Danger);
	TestEqual(TEXT("Not a number is not judged"), AquariaStocking::GetBand(std::numeric_limits<double>::quiet_NaN()), EAquariaWaterBand::Unknown);

	FAquariaTankState Dry = MakeStockingTank(100.0);
	Dry.Water.VolumeL = 0.0;
	FAquariaTankSimulator::AddFish(Dry, FGuid::NewGuid(), Tetra, 0.8, 0.5);
	TestEqual(TEXT("A tank without water has no capacity"), AquariaStocking::GetCapacityCm(Dry, Tuning), 0.0);
	TestEqual(TEXT("...and no load"), AquariaStocking::GetLoad(Dry, Tuning), 0.0);
	FAquariaSimTuning NoRule = Tuning;
	NoRule.StockingCapacityCmPerL = 0.0;
	TestEqual(TEXT("Nor does a tank without the rule"), AquariaStocking::GetCapacityCm(Tank, NoRule), 0.0);
	TArray<FString> Errors;
	TestFalse(TEXT("...which the tuning's validation refuses"), NoRule.Validate(Errors));

	// Room: a hard limit on fish, the dead counted until taken out.
	TestEqual(TEXT("Room: the limit less the 12 living and 1 dead"), AquariaStocking::GetRoomForFish(Tank), AquariaFishLimits::MaxFishPerTank - 13);
	for (int32 Index = 0; Index < AquariaFishLimits::MaxFishPerTank; ++Index)
	{
		Tank.DeadFish.AddDefaulted();
	}
	TestEqual(TEXT("...never below none"), AquariaStocking::GetRoomForFish(Tank), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
