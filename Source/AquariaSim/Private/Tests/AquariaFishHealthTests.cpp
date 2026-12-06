// Fish health (M9): what stresses a fish (water, temperature and pH outside its range, hunger,
// too small a group, aggressive tankmates), how stress and health change over time, death, dead
// fish rotting and being removed, the species table, validation, and two whole-tank scenarios
// (starvation, and a new tank's cycle with and without water changes).

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaFishHealth.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaWaterGuidance.h"
#include <limits>

namespace AquariaFishHealthTest
{
	using namespace AquariaSimTest;
	using namespace AquariaUnits;

	const FName SpeciesA(TEXT("species.test.a"));
	const FName SpeciesB(TEXT("species.test.b"));

	/** A species living at 22-28 degC and pH 6-8, needing a group of 6, 4 cm long, peaceful. */
	FAquariaTankSpecies MakeSpecies(FName Id = SpeciesA, double LengthCm = 4.0, double Aggression = 0.0, int32 Group = 6)
	{
		FAquariaTankSpecies Species;
		Species.SpeciesId = Id;
		Species.Sim.AdultBodyMassG = 1.0;
		Species.Sim.TemperatureC = FAquariaToleranceRange(22.0, 28.0, 25.0);
		Species.Sim.Ph = FAquariaToleranceRange(6.0, 8.0, 7.0);
		Species.SocialGroupMinimum = Group;
		Species.AdultLengthCm = LengthCm;
		Species.Aggression = Aggression;
		return Species;
	}

	/** A 100 L tank at 25 degC and pH 7 with clean, oxygen-saturated water, no filter. */
	FAquariaTankState MakeCleanTank()
	{
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid::NewGuid(), 100.0, 25.0, 7.0, AquariaSimTest::KhDkh);
		return Tank;
	}

	/** Adds Count fed (hunger 0) fish of a species. Returns the first one's index. */
	int32 AddFish(FAquariaTankState& Tank, FName Species, int32 Count, double BodyMassG = 1.0)
	{
		const int32 First = Tank.Fish.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), Species, BodyMassG, 0.0);
		}
		return First;
	}

	void SetAmmoniaNH3(FAquariaTankState& Tank, double MgPerL) { Tank.Water.AmmoniaMgN = MgPerL / NitrogenToAmmoniaNH3 * Tank.Water.VolumeL; }
	void SetNitriteNO2(FAquariaTankState& Tank, double MgPerL) { Tank.Water.NitriteMgN = MgPerL / NitrogenToNitriteNO2 * Tank.Water.VolumeL; }
	void SetNitrateNO3(FAquariaTankState& Tank, double MgPerL) { Tank.Water.NitrateMgN = MgPerL / NitrogenToNitrateNO3 * Tank.Water.VolumeL; }
	void SetOxygen(FAquariaTankState& Tank, double MgPerL) { Tank.Water.DissolvedOxygenMg = MgPerL * Tank.Water.VolumeL; }

	FAquariaFishStressors Evaluate(const FAquariaTankState& Tank, int32 FishIndex, const FAquariaSimTuning& Tuning)
	{
		return FAquariaFishHealth::EvaluateStressors(Tank, Tank.Fish[FishIndex], Tuning);
	}

	/** Tests that system nitrogen changed exactly as the ledger says. */
	void ExpectBalanced(FAutomationTestBase& Test, const TCHAR* What, const FAquariaTankState& Before, const FAquariaTankState& After)
	{
		const double Change = After.GetSystemNitrogenMgN() - Before.GetSystemNitrogenMgN();
		const double Booked = After.Ledger.GetNetAddedMgN() - Before.Ledger.GetNetAddedMgN();
		Test.TestEqual(FString::Printf(TEXT("%s: system nitrogen changes as the ledger says (%.9f vs %.9f mg N)"), What, Change, Booked), Change, Booked, 1e-9);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaAmmoniaToxicityTest, "Aquaria.Sim.FishHealth.AmmoniaToxicity", AquariaSimTest::Flags)

bool FAquariaAmmoniaToxicityTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("At pH 7.5 and 25 degC the factor is 1 (the stress levels are given there)"), FAquariaFishHealth::GetAmmoniaToxicityFactor(7.5, 25.0), 1.0, 1e-12);
	const double PhUp = FAquariaFishHealth::GetAmmoniaToxicityFactor(8.5, 25.0);
	const double PhDown = FAquariaFishHealth::GetAmmoniaToxicityFactor(6.5, 25.0);
	TestTrue(FString::Printf(TEXT("One pH unit up makes ammonia about ten times as toxic (%.2f)"), PhUp), PhUp > 8.0 && PhUp < 10.0);
	TestTrue(FString::Printf(TEXT("One pH unit down, about a tenth (%.3f)"), PhDown), PhDown > 0.09 && PhDown < 0.11);
	TestTrue(TEXT("Warmer water makes it more toxic"), FAquariaFishHealth::GetAmmoniaToxicityFactor(7.5, 30.0) > 1.2);
	TestTrue(TEXT("Cooler water, less"), FAquariaFishHealth::GetAmmoniaToxicityFactor(7.5, 20.0) < 0.8);
	TestEqual(TEXT("pH is clamped to 4..10"), FAquariaFishHealth::GetAmmoniaToxicityFactor(12.0, 25.0), FAquariaFishHealth::GetAmmoniaToxicityFactor(10.0, 25.0));
	TestEqual(TEXT("Not-a-number gives 1"), FAquariaFishHealth::GetAmmoniaToxicityFactor(std::numeric_limits<double>::quiet_NaN(), 25.0), 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishStressorsTest, "Aquaria.Sim.FishHealth.Stressors", AquariaSimTest::Flags)

bool FAquariaFishStressorsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishHealthTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeCleanTank();
	Tank.Species.Add(MakeSpecies());
	AddFish(Tank, SpeciesA, 6);

	FAquariaFishStressors S = Evaluate(Tank, 0, Tuning);
	TestEqual(TEXT("Clean water, a full group, fed: no stress"), S.GetTotal(), 0.0);
	TestTrue(TEXT("...and no main stressor"), S.GetMain() == EAquariaStressor::None);

	// Water: each ramps from its start level to its full level (halfway gives 0.5).
	SetAmmoniaNH3(Tank, 1.125);
	Tank.Water.Ph = 7.5;
	TestEqual(TEXT("Ammonia halfway between 0.25 and 2 mg/L at pH 7.5, 25 degC: 0.5"), Evaluate(Tank, 0, Tuning).Ammonia, 0.5, 1e-9);
	Tank.Water.Ph = 8.0;
	TestEqual(TEXT("...the same ammonia at pH 8 is far more toxic: full"), Evaluate(Tank, 0, Tuning).Ammonia, 1.0);
	Tank.Water.Ph = 6.5;
	TestTrue(TEXT("...and at pH 6.5 nearly harmless"), Evaluate(Tank, 0, Tuning).Ammonia < 0.1);
	Tank.Water.Ph = 7.0;
	SetAmmoniaNH3(Tank, 0.0);
	SetNitriteNO2(Tank, 1.125);
	TestEqual(TEXT("Nitrite at 1.125 mg/L: 0.5"), Evaluate(Tank, 0, Tuning).Nitrite, 0.5, 1e-9);
	SetNitriteNO2(Tank, 0.0);
	SetNitrateNO3(Tank, 120.0);
	TestEqual(TEXT("Nitrate at 120 mg/L: 0.5"), Evaluate(Tank, 0, Tuning).Nitrate, 0.5, 1e-9);
	SetNitrateNO3(Tank, 30.0);
	TestEqual(TEXT("...at 30 mg/L: none"), Evaluate(Tank, 0, Tuning).Nitrate, 0.0);
	SetNitrateNO3(Tank, 0.0);
	const double SaturatedOxygen = Tank.Water.DissolvedOxygenMg;
	SetOxygen(Tank, 3.5);
	TestEqual(TEXT("Oxygen at 3.5 mg/L, halfway down from 5 to 2: 0.5"), Evaluate(Tank, 0, Tuning).Oxygen, 0.5, 1e-9);
	Tank.Water.DissolvedOxygenMg = SaturatedOxygen;

	// Temperature and pH outside the species' range.
	Tank.Water.TemperatureC = 30.0;
	TestEqual(TEXT("2 degC above the range (of a 4 degC span): 0.5"), Evaluate(Tank, 0, Tuning).Temperature, 0.5, 1e-9);
	Tank.Water.TemperatureC = 27.0;
	TestEqual(TEXT("...inside the range: none"), Evaluate(Tank, 0, Tuning).Temperature, 0.0);
	Tank.Water.TemperatureC = 25.0;
	Tank.Water.Ph = 5.5;
	TestEqual(TEXT("pH 0.5 below the range: 0.5"), Evaluate(Tank, 0, Tuning).Ph, 0.5, 1e-9);
	Tank.Water.Ph = 7.0;

	// Hunger.
	Tank.Fish[0].Hunger = 0.9;
	TestEqual(TEXT("Hunger 0.9, halfway from 0.8 to starving: half of the hunger maximum"), Evaluate(Tank, 0, Tuning).Hunger, 0.5 * Tuning.FishHungerStressMax, 1e-9);
	Tank.Fish[0].Hunger = 0.5;
	TestEqual(TEXT("...hunger 0.5: none"), Evaluate(Tank, 0, Tuning).Hunger, 0.0);
	Tank.Fish[0].Hunger = 0.0;

	// Group: fewer of its kind than the species needs.
	Tank.Fish.SetNum(3);
	TestEqual(TEXT("3 of a group of 6: half the group maximum"), Evaluate(Tank, 0, Tuning).Group, 0.5 * Tuning.FishGroupStressMax, 1e-9);
	Tank.Fish.SetNum(1);
	TestEqual(TEXT("...alone: five sixths of it"), Evaluate(Tank, 0, Tuning).Group, 5.0 / 6.0 * Tuning.FishGroupStressMax, 1e-9);
	AddFish(Tank, SpeciesA, 5);

	// Tankmates: aggression, scaled by the tankmate's size relative to the fish.
	Tank.Species.Add(MakeSpecies(SpeciesB, 8.0, 1.0, 1));
	TestEqual(TEXT("An aggressive species listed but not in the tank: no stress"), Evaluate(Tank, 0, Tuning).Tankmates, 0.0);
	const int32 Bully = AddFish(Tank, SpeciesB, 1);
	TestEqual(TEXT("A larger aggressive tankmate: the full tankmate stress"), Evaluate(Tank, 0, Tuning).Tankmates, Tuning.FishTankmateStressMax, 1e-9);
	TestEqual(TEXT("...while the bully itself is not stressed by its peaceful tankmates"), Evaluate(Tank, Bully, Tuning).Tankmates, 0.0);
	Tank.Species[1].AdultLengthCm = 3.0;
	TestEqual(TEXT("A tankmate three quarters the fish's length: half of it"), Evaluate(Tank, 0, Tuning).Tankmates, 0.5 * Tuning.FishTankmateStressMax, 1e-9);
	Tank.Species[1].AdultLengthCm = 2.0;
	TestEqual(TEXT("...half its length: none"), Evaluate(Tank, 0, Tuning).Tankmates, 0.0);
	Tank.Species[1].AdultLengthCm = 8.0;
	Tank.Species[1].Aggression = 0.0;
	TestEqual(TEXT("A peaceful tankmate, however large: none"), Evaluate(Tank, 0, Tuning).Tankmates, 0.0);
	Tank.Fish.RemoveAt(Bully);
	Tank.Species.RemoveAt(1);

	// A fish whose species has no entry: water and hunger only.
	const int32 Stranger = AddFish(Tank, TEXT("species.test.unknown"), 1);
	Tank.Water.TemperatureC = 35.0;
	S = Evaluate(Tank, Stranger, Tuning);
	TestTrue(TEXT("Without species data, temperature and group are not judged"), S.Temperature == 0.0 && S.Group == 0.0 && S.Ph == 0.0);
	TestTrue(TEXT("...while a fish with data is"), Evaluate(Tank, 0, Tuning).Temperature == 1.0);
	Tank.Water.TemperatureC = 25.0;

	// Stressors add up, never past 1; the main one is the largest.
	SetNitriteNO2(Tank, 1.125);
	SetNitrateNO3(Tank, 120.0);
	S = Evaluate(Tank, 0, Tuning);
	TestEqual(TEXT("Two stressors of 0.5 add up to 0.75"), S.GetTotal(), 0.75, 1e-9);
	TestTrue(TEXT("...a tie goes to the first listed (nitrite)"), S.GetMain() == EAquariaStressor::Nitrite);
	SetNitrateNO3(Tank, 200.0);
	TestTrue(TEXT("...the larger one is the main one"), Evaluate(Tank, 0, Tuning).GetMain() == EAquariaStressor::Nitrate);
	SetAmmoniaNH3(Tank, 50.0);
	TestEqual(TEXT("...and with full ammonia the total is 1"), Evaluate(Tank, 0, Tuning).GetTotal(), 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishStressAndHealthTest, "Aquaria.Sim.FishHealth.StressAndHealth", AquariaSimTest::Flags)

bool FAquariaFishStressAndHealthTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishHealthTest;
	// No algae: they would take up the nitrate that sets the stress here.
	const FAquariaSimTuning Tuning = WithoutAlgae();

	// The health rule.
	TestEqual(TEXT("Full stress costs FishHealthLossPerDay"), FAquariaFishHealth::GetHealthChangePerDay(1.0, Tuning), -Tuning.FishHealthLossPerDay, 1e-12);
	TestEqual(TEXT("...stress 0.75, half of it"), FAquariaFishHealth::GetHealthChangePerDay(0.75, Tuning), -0.5 * Tuning.FishHealthLossPerDay, 1e-12);
	TestEqual(TEXT("At the harm threshold, nothing"), FAquariaFishHealth::GetHealthChangePerDay(0.5, Tuning), 0.0);
	TestEqual(TEXT("Between the thresholds, nothing"), FAquariaFishHealth::GetHealthChangePerDay(0.4, Tuning), 0.0);
	TestEqual(TEXT("No stress recovers FishHealthRecoveryPerDay"), FAquariaFishHealth::GetHealthChangePerDay(0.0, Tuning), Tuning.FishHealthRecoveryPerDay, 1e-12);
	TestEqual(TEXT("...half the recovery threshold, half of it"), FAquariaFishHealth::GetHealthChangePerDay(0.125, Tuning), 0.5 * Tuning.FishHealthRecoveryPerDay, 1e-12);
	TestEqual(TEXT("Not-a-number changes nothing"), FAquariaFishHealth::GetHealthChangePerDay(std::numeric_limits<double>::quiet_NaN(), Tuning), 0.0);
	TestEqual(TEXT("A sturdier fish (resilience 1.25) loses health more slowly"), FAquariaFishHealth::GetHealthChangePerDay(1.0, Tuning, 1.25), -Tuning.FishHealthLossPerDay / 1.25, 1e-12);
	TestEqual(TEXT("...but recovers at the same pace"), FAquariaFishHealth::GetHealthChangePerDay(0.0, Tuning, 1.25), Tuning.FishHealthRecoveryPerDay, 1e-12);

	// Resilience: fixed by the id, within the spread, varied across fish.
	{
		double Lowest = 2.0, Highest = 0.0;
		for (int32 Index = 0; Index < 200; ++Index)
		{
			const FGuid Id(Index, 7 * Index + 1, 0x5eed, Index * Index);
			const double R = FAquariaFishHealth::GetResilience(Id, Tuning);
			Lowest = FMath::Min(Lowest, R);
			Highest = FMath::Max(Highest, R);
		}
		TestTrue(FString::Printf(TEXT("Resilience stays within 1 +- the spread and varies (%.3f..%.3f)"), Lowest, Highest),
			Lowest >= 1.0 - Tuning.FishResilienceSpread - 1e-12 && Highest <= 1.0 + Tuning.FishResilienceSpread + 1e-12 && Highest - Lowest > Tuning.FishResilienceSpread);
		const FGuid Id(1, 2, 3, 4);
		TestEqual(TEXT("...the same for the same fish"), FAquariaFishHealth::GetResilience(Id, Tuning), FAquariaFishHealth::GetResilience(FGuid(1, 2, 3, 4), Tuning));
		FAquariaSimTuning Uniform = Tuning;
		Uniform.FishResilienceSpread = 0.0;
		TestEqual(TEXT("...and 1 for every fish without a spread"), FAquariaFishHealth::GetResilience(Id, Uniform), 1.0);
		TestEqual(TEXT("...and for an invalid id"), FAquariaFishHealth::GetResilience(FGuid(), Tuning), 1.0);
	}

	// Stress rises toward its target with FishStressRiseHours, and falls with FishStressFallHours.
	FAquariaTankState Tank = MakeCleanTank();
	Tank.Species.Add(MakeSpecies(SpeciesA, 4.0, 0.0, 1));
	AddFish(Tank, SpeciesA, 1);
	SetNitriteNO2(Tank, 1.125);
	RunFor(Tank, Tuning, Tuning.FishStressRiseHours * Hour);
	TestEqual(TEXT("After one rise time, stress has come 63% of the way to its target (0.5)"), Tank.Fish[0].Stress, 0.5 * (1.0 - FMath::Exp(-1.0)), 1e-3);
	TestEqual(TEXT("...below the harm threshold, health is untouched"), Tank.Fish[0].Health, 1.0);
	SetNitriteNO2(Tank, 0.0);
	const double Raised = Tank.Fish[0].Stress;
	RunFor(Tank, Tuning, Tuning.FishStressFallHours * Hour);
	TestEqual(TEXT("In clean water it falls back 63% of the way in one fall time"), Tank.Fish[0].Stress, Raised * FMath::Exp(-1.0), 1e-3);

	// Health under steady stress, and recovery.
	SetNitriteNO2(Tank, 1.125);
	SetNitrateNO3(Tank, 120.0);
	Tank.Fish[0].Stress = 0.75;
	Tank.Fish[0].Hunger = 0.0;
	const FAquariaStepReport HalfDay = RunFor(Tank, Tuning, 0.5 * AquariaSimTest::Day);
	const double Resilience = FAquariaFishHealth::GetResilience(Tank.Fish[0].FishId, Tuning);
	TestEqual(FString::Printf(TEXT("At stress 0.75 a fish loses a quarter of its health in half a day, divided by its resilience (%.3f)"), Resilience),
		Tank.Fish[0].Health, 1.0 - 0.25 / Resilience, 1e-6);
	TestEqual(TEXT("...and is still alive"), HalfDay.Deaths.Num(), 0);
	SetNitriteNO2(Tank, 0.0);
	SetNitrateNO3(Tank, 0.0);
	Tank.Fish[0].Stress = 0.0;
	Tank.Fish[0].Hunger = 0.0;
	RunFor(Tank, Tuning, 0.5 * AquariaSimTest::Day);
	TestEqual(TEXT("In clean water, fed, it recovers FishHealthRecoveryPerDay (a tenth in half a day)"), Tank.Fish[0].Health, 1.1 - 0.25 / Resilience, 1e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishDeathTest, "Aquaria.Sim.FishHealth.DeathAndDecay", AquariaSimTest::Flags)

bool FAquariaFishDeathTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishHealthTest;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = MakeCleanTank();
	Tank.Species.Add(MakeSpecies(SpeciesA, 4.0, 0.0, 1));
	AddFish(Tank, SpeciesA, 1, 2.0);
	Tank.Fish[0].Health = 0.01;
	Tank.Fish[0].Stress = 1.0;
	Tank.Fish[0].PendingExcretionMgN = 0.5;
	const FGuid VictimId = Tank.Fish[0].FishId;
	SetNitriteNO2(Tank, 5.0);

	FAquariaTankState Start = Tank;
	const FAquariaStepReport Hour1 = RunFor(Tank, Tuning, Hour);
	if (!TestEqual(TEXT("A fish at 1% health under full stress dies within the hour"), Hour1.Deaths.Num(), 1))
	{
		return false;
	}
	const FAquariaDeadFish& Death = Hour1.Deaths[0];
	const double TissueN = 2.0 * MilligramsPerGram * Tuning.FishBodyNitrogenFraction;
	TestTrue(TEXT("...it is the weak one, killed by nitrite"), Death.FishId == VictimId && Death.SpeciesId == SpeciesA && Death.Cause == EAquariaStressor::Nitrite);
	TestEqual(TEXT("...its body holds its tissue's nitrogen and (about) the meal it had not excreted"), Death.NitrogenMgN, TissueN + Start.Fish[0].PendingExcretionMgN, 0.05);
	TestEqual(TEXT("...its dry mass is the body's dry share"), Death.RemainingMg, 2.0 * MilligramsPerGram * Tuning.FishBodyDryMassFraction, 1e-9);
	TestEqual(TEXT("...the ledger books the tissue as nitrogen entering the system"), Tank.Ledger.AddedByDeadFishMgN, TissueN, 1e-12);
	TestTrue(TEXT("It is gone from the living fish, and lies in the tank"), Tank.Fish.IsEmpty() && Tank.DeadFish.Num() == 1 && Tank.DeadFish[0].FishId == VictimId);
	TestTrue(TEXT("...dead at the time of the step it died in"), Death.DiedAtSimSeconds > Start.SimTimeSeconds && Death.DiedAtSimSeconds <= Tank.SimTimeSeconds);
	ExpectBalanced(*this, TEXT("Over the death"), Start, Tank);

	// The body rots into ammonia.
	const FAquariaTankState BeforeRot = Tank;
	const FAquariaStepReport Day1 = RunFor(Tank, Tuning, AquariaSimTest::Day);
	TestTrue(TEXT("The body rots into ammonia"), Day1.AmmoniaFromDeadFishMgN > 0.0 && Day1.AmmoniaFromDecayMgN >= Day1.AmmoniaFromDeadFishMgN);
	TestEqual(TEXT("...a share DeadFishDecayPerDay of it a day"), Tank.DeadFish[0].RemainingMg, BeforeRot.DeadFish[0].RemainingMg * FMath::Exp(-Tuning.DeadFishDecayPerDay), 1e-6);
	ExpectBalanced(*this, TEXT("Over a day of rotting"), BeforeRot, Tank);
	const FAquariaStepReport Week = RunFor(Tank, Tuning, 7.0 * AquariaSimTest::Day);
	TestTrue(TEXT("Within a week it has rotted away, and the report says so"), Tank.DeadFish.IsEmpty() && Week.RottedAway.Contains(VictimId));
	ExpectBalanced(*this, TEXT("Over the whole death and decay"), Start, Tank);

	// The player takes a dead fish out: its nitrogen leaves with it. (A new fish adds no nitrogen.)
	AddFish(Tank, SpeciesA, 1, 2.0);
	Tank.Fish[0].Health = 0.001;
	Tank.Fish[0].Stress = 1.0;
	RunFor(Tank, Tuning, Hour);
	if (TestEqual(TEXT("A second fish in the same water dies too"), Tank.DeadFish.Num(), 1))
	{
		const FAquariaTankState BeforeRemoval = Tank;
		const double BodyN = Tank.DeadFish[0].NitrogenMgN;
		TestEqual(TEXT("Removing the dead fish takes out one"), FAquariaTankSimulator::RemoveDeadFish(Tank), 1);
		TestTrue(TEXT("...none is left"), Tank.DeadFish.IsEmpty());
		TestEqual(TEXT("...the ledger books its nitrogen as removed"), Tank.Ledger.RemovedWithDeadFishMgN - BeforeRemoval.Ledger.RemovedWithDeadFishMgN, BodyN, 1e-12);
		ExpectBalanced(*this, TEXT("Over the removal"), BeforeRemoval, Tank);
		TestEqual(TEXT("Removing again removes nothing"), FAquariaTankSimulator::RemoveDeadFish(Tank), 0);
	}

	// Through the simulation: a dead fish's id stays in use; unknown tanks are refused.
	FAquariaSimulation Simulation;
	FAquariaTankState Registered = MakeCleanTank();
	Registered.Species.Add(MakeSpecies(SpeciesA, 4.0, 0.0, 1));
	AddFish(Registered, SpeciesA, 1);
	Registered.Fish[0].Health = 0.001;
	Registered.Fish[0].Stress = 1.0;
	SetNitriteNO2(Registered, 5.0);
	const FGuid RegisteredId = Registered.TankId;
	const FGuid DeadId = Registered.Fish[0].FishId;
	TestTrue(TEXT("The tank registers"), Simulation.AddTank(MoveTemp(Registered)));
	Simulation.RunSteps(60);
	TestTrue(TEXT("Its fish dies"), Simulation.FindTank(RegisteredId) && Simulation.FindTank(RegisteredId)->DeadFish.Num() == 1);
	FAquariaScapeItemState Reused;
	Reused.ItemId = DeadId;
	Reused.DefinitionId = TEXT("scape.test.stone");
	AddExpectedMessagePlain(TEXT("is already used in this simulation"), EAutomationExpectedMessageFlags::Contains, 1);
	TestFalse(TEXT("...and its id stays in use: a new item may not take it"), Simulation.PutScapeItem(RegisteredId, Reused, nullptr));
	TestEqual(TEXT("The simulation removes it"), Simulation.RemoveDeadFish(RegisteredId), 1);
	AddExpectedMessagePlain(TEXT("RemoveDeadFish: tank"), EAutomationExpectedMessageFlags::Contains, 1);
	TestEqual(TEXT("...and refuses an unknown tank"), Simulation.RemoveDeadFish(FGuid::NewGuid()), int32(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHarmCauseTest, "Aquaria.Sim.FishHealth.CauseOfDeathOutlastsTheWater", AquariaSimTest::Flags)

bool FAquariaHarmCauseTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishHealthTest;
	const FAquariaSimTuning Tuning;

	// A group of 6 poisoned by ammonia for 6 hours: stress rises toward full, and ammonia harms them
	// (at pH 7.5, where the ammonia stress levels are given).
	FAquariaTankState Tank = MakeCleanTank();
	AquariaCarbonate::SetKhAndPh(Tank.Water, AquariaSimTest::KhDkh, FAquariaFishHealth::ReferencePh);
	Tank.Species.Add(MakeSpecies());
	AddFish(Tank, SpeciesA, 6);
	TestTrue(TEXT("Nothing harms a fish at first"), Tank.Fish.ContainsByPredicate([](const FAquariaFishState& Fish) { return Fish.HarmCause == EAquariaStressor::None; }));
	SetAmmoniaNH3(Tank, 4.0);
	RunFor(Tank, Tuning, 6.0 * Hour);
	TestTrue(TEXT("After 6 hours every fish is stressed past harm, by ammonia"), !Tank.Fish.ContainsByPredicate([&Tuning](const FAquariaFishState& Fish)
		{ return Fish.Stress < Tuning.FishStressHarmThreshold || Fish.HarmCause != EAquariaStressor::Ammonia; }));

	// The keeper changes 95% of the water: ammonia is gone, a little nitrate is left (a small
	// stressor), but stress eases only over hours, and a weak fish dies meanwhile.
	FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.95);
	SetNitrateNO3(Tank, 50.0);
	const FGuid Weak = Tank.Fish[0].FishId;
	const FGuid Strong = Tank.Fish[1].FishId;
	Tank.Fish[0].Health = 0.05;
	const FAquariaFishStressors Now = Evaluate(Tank, 0, Tuning);
	TestEqual(TEXT("The water no longer stresses a fish with ammonia"), Now.Ammonia, 0.0);
	TestEqual(TEXT("...its largest stressor now is the nitrate"), Now.GetMain(), EAquariaStressor::Nitrate);
	TestTrue(TEXT("...which alone would not harm it"), Now.GetTotal() < Tuning.FishStressHarmThreshold);

	TArray<FAquariaDeadFish> Deaths;
	bool bStrongStillHarmedByAmmonia = false;
	for (int32 HourIndex = 0; HourIndex < 12; ++HourIndex)
	{
		Deaths.Append(RunFor(Tank, Tuning, Hour).Deaths);
		if (HourIndex == 3)
		{
			const FAquariaFishState* Fish = Tank.FindFish(Strong);
			bStrongStillHarmedByAmmonia = Fish && Fish->Stress >= Tuning.FishStressHarmThreshold && Fish->HarmCause == EAquariaStressor::Ammonia;
		}
	}
	const FAquariaDeadFish* Dead = Tank.FindDeadFish(Weak);
	TestTrue(TEXT("The weak fish died after the water was fixed"), Dead != nullptr && Deaths.Num() == 1);
	TestEqual(TEXT("...of ammonia, which harmed it, not of the nitrate it died with"), Dead ? Dead->Cause : EAquariaStressor::None, EAquariaStressor::Ammonia);
	TestTrue(TEXT("Hours later, a stronger fish still harmed by its easing stress still names ammonia"), bStrongStillHarmedByAmmonia);
	const FAquariaFishState* Survivor = Tank.FindFish(Strong);
	TestTrue(TEXT("Once its stress is below the harm threshold, nothing harms it"), Survivor && Survivor->Stress < Tuning.FishStressHarmThreshold
		&& Survivor->HarmCause == EAquariaStressor::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSpeciesTableTest, "Aquaria.Sim.FishHealth.SpeciesTableAndValidation", AquariaSimTest::Flags)

bool FAquariaSpeciesTableTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishHealthTest;
	FAquariaSimulation Simulation;
	FAquariaTankState Tank = MakeCleanTank();
	const FGuid TankId = Tank.TankId;
	AddFish(Tank, SpeciesA, 2);
	Simulation.AddTank(MoveTemp(Tank));

	TestEqual(TEXT("Two new species are added"), Simulation.SetSpecies(TankId, { MakeSpecies(SpeciesA), MakeSpecies(SpeciesB, 8.0, 0.5, 1) }), 2);
	TestEqual(TEXT("The same again changes nothing"), Simulation.SetSpecies(TankId, { MakeSpecies(SpeciesA) }), 0);
	TestEqual(TEXT("A changed entry is replaced"), Simulation.SetSpecies(TankId, { MakeSpecies(SpeciesA, 5.0) }), 1);
	TestEqual(TEXT("...the table holds both, the changed one updated"), Simulation.FindTank(TankId)->Species.Num(), 2);
	TestEqual(TEXT("...with its new length"), Simulation.FindTank(TankId)->FindSpecies(SpeciesA)->AdultLengthCm, 5.0);

	FAquariaTankSpecies Bad = MakeSpecies(SpeciesA);
	Bad.Aggression = 2.0;
	AddExpectedMessagePlain(TEXT("SetSpecies: tank"), EAutomationExpectedMessageFlags::Contains, 3);
	TestEqual(TEXT("An invalid entry is refused"), Simulation.SetSpecies(TankId, { Bad }), int32(INDEX_NONE));
	TestEqual(TEXT("...changing nothing"), Simulation.FindTank(TankId)->FindSpecies(SpeciesA)->Aggression, 0.0);
	TestEqual(TEXT("A species listed twice is refused"), Simulation.SetSpecies(TankId, { MakeSpecies(SpeciesA), MakeSpecies(SpeciesA) }), int32(INDEX_NONE));
	TestEqual(TEXT("An unknown tank is refused"), Simulation.SetSpecies(FGuid::NewGuid(), { MakeSpecies(SpeciesA) }), int32(INDEX_NONE));

	// State validation.
	FAquariaTankState Checked = *Simulation.FindTank(TankId);
	TArray<FString> Errors;
	TestTrue(TEXT("The tank is valid"), AquariaStateValidation::ValidateTank(Checked, Errors));
	auto ExpectInvalid = [&](const TCHAR* What, const FAquariaTankState& State, const TCHAR* Fragment)
	{
		TArray<FString> Problems;
		const bool bValid = AquariaStateValidation::ValidateTank(State, Problems);
		const FString All = FString::Join(Problems, TEXT(" | "));
		TestTrue(FString::Printf(TEXT("%s is refused, naming it (%s)"), What, *All), !bValid && All.Contains(Fragment));
	};
	FAquariaTankState Broken = Checked;
	Broken.Fish[0].Health = 0.0;
	ExpectInvalid(TEXT("A living fish with no health"), Broken, TEXT("Health must be above 0"));
	Broken = Checked;
	Broken.Fish[0].Stress = 1.5;
	ExpectInvalid(TEXT("Stress above 1"), Broken, TEXT("Stress must be within"));
	Broken = Checked;
	FAquariaDeadFish Body;
	Body.FishId = Broken.Fish[0].FishId;
	Body.SpeciesId = SpeciesA;
	Body.BodyMassG = 1.0;
	Broken.DeadFish.Add(Body);
	ExpectInvalid(TEXT("A dead fish sharing a living fish's id"), Broken, TEXT("used more than once"));
	Broken = Checked;
	Body.FishId = FGuid::NewGuid();
	Body.NitrogenMgN = -1.0;
	Broken.DeadFish.Add(Body);
	ExpectInvalid(TEXT("A dead fish with negative nitrogen"), Broken, TEXT("NitrogenMgN"));
	Broken = Checked;
	Broken.Species.Add(MakeSpecies(SpeciesA));
	ExpectInvalid(TEXT("A species listed twice"), Broken, TEXT("listed twice"));
	Broken = Checked;
	Broken.Species[0].AdultLengthCm = 0.0;
	ExpectInvalid(TEXT("A species without a length"), Broken, TEXT("AdultLengthCm"));
	Broken = Checked;
	Broken.Ledger.AddedByDeadFishMgN = -1.0;
	ExpectInvalid(TEXT("A negative dead-fish ledger entry"), Broken, TEXT("AddedByDeadFishMgN"));

	// Tuning validation.
	auto ExpectTuningInvalid = [&](const TCHAR* What, const FAquariaSimTuning& Tuning, const TCHAR* Fragment)
	{
		TArray<FString> Problems;
		const bool bValid = Tuning.Validate(Problems);
		const FString All = FString::Join(Problems, TEXT(" | "));
		TestTrue(FString::Printf(TEXT("%s is refused (%s)"), What, *All), !bValid && All.Contains(Fragment));
	};
	FAquariaSimTuning Tuning;
	Tuning.FishNitriteStressFullMgPerL = 0.1;
	ExpectTuningInvalid(TEXT("A nitrite ramp running backwards"), Tuning, TEXT("FishNitriteStressFullMgPerL must be above"));
	Tuning = FAquariaSimTuning();
	Tuning.FishOxygenStressFullMgPerL = 6.0;
	ExpectTuningInvalid(TEXT("An oxygen ramp running backwards"), Tuning, TEXT("FishOxygenStressFullMgPerL must be below"));
	Tuning = FAquariaSimTuning();
	Tuning.FishStressRecoveryThreshold = 0.7;
	ExpectTuningInvalid(TEXT("Recovery above harm"), Tuning, TEXT("thresholds must satisfy"));
	Tuning = FAquariaSimTuning();
	Tuning.FishHungerStressStart = 1.0;
	ExpectTuningInvalid(TEXT("Hunger stress starting at 1"), Tuning, TEXT("FishHungerStressStart must be below 1"));
	Tuning = FAquariaSimTuning();
	Tuning.DeadFishGoneFraction = 1.5;
	ExpectTuningInvalid(TEXT("A gone fraction above 1"), Tuning, TEXT("DeadFishGoneFraction"));
	TArray<FString> DefaultProblems;
	TestTrue(TEXT("The default tuning is valid"), FAquariaSimTuning().Validate(DefaultProblems));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaStarvationTest, "Aquaria.Sim.Scenario.Starvation", AquariaSimTest::Flags)

bool FAquariaStarvationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaFishHealthTest;
	const FAquariaSimTuning Tuning;
	// An established tank with a group of 6, never fed.
	FAquariaTankState Tank = MakeTankWithFilter();
	SetMaturity(Tank, 1.0, 1.0);
	Tank.Species.Add(MakeSpecies());
	AddFish(Tank, SpeciesA, 6);
	int32 FirstDeathDay = INDEX_NONE;
	EAquariaStressor Cause = EAquariaStressor::None;
	double LowestHealthDay3 = 1.0;
	for (int32 DayIndex = 1; DayIndex <= 10 && FirstDeathDay == INDEX_NONE; ++DayIndex)
	{
		const FAquariaStepReport Report = RunFor(Tank, Tuning, AquariaSimTest::Day);
		if (!Report.Deaths.IsEmpty())
		{
			FirstDeathDay = DayIndex;
			Cause = Report.Deaths[0].Cause;
		}
		if (DayIndex == 3)
		{
			for (const FAquariaFishState& Fish : Tank.Fish)
			{
				LowestHealthDay3 = FMath::Min(LowestHealthDay3, Fish.Health);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Unfed fish: lowest health on day 3 %.2f; first death on day %d"), LowestHealthDay3, FirstDeathDay));
	TestTrue(TEXT("Unfed fish weaken but survive three days"), LowestHealthDay3 < 1.0 && LowestHealthDay3 > 0.3);
	TestTrue(TEXT("...and starve within ten days"), FirstDeathDay != INDEX_NONE && FirstDeathDay > 3);
	TestTrue(TEXT("...of hunger"), Cause == EAquariaStressor::Hunger);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaNewTankSyndromeTest, "Aquaria.Sim.Scenario.NewTankSyndrome", AquariaSimTest::Flags)

bool FAquariaNewTankSyndromeTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSimTest;
	using namespace AquariaFishHealthTest;
	const FAquariaSimTuning Tuning;

	// Aquaria.Sim.Scenario.NewTankCycle's tank (new filter, 10 small fish fed daily), now with fish
	// health: first left alone, then with a 50% water change on any day ammonia or nitrite reaches
	// the water panel's Caution level (0.25 mg/L).
	FString PhRange;
	auto Run = [&](bool bWaterChanges, TArray<FAquariaDeadFish>& OutDeaths, int32& OutWaterChanges, double& OutLowestHealth)
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		AddFishSchool(Tank, 10, 2.0, 1.0);
		OutWaterChanges = 0;
		OutLowestHealth = 1.0;
		double LowestPh = Tank.Water.Ph;
		double HighestPh = Tank.Water.Ph;
		for (int32 DayIndex = 0; DayIndex < 60; ++DayIndex)
		{
			const FAquariaWaterGuidance Guidance;
			if (bWaterChanges && (FAquariaWaterGuidance::GetAmmoniaMgPerL(Tank.Water) >= Guidance.AmmoniaCautionMgPerL
				|| FAquariaWaterGuidance::GetNitriteMgPerL(Tank.Water) >= Guidance.NitriteCautionMgPerL))
			{
				FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.5);
				++OutWaterChanges;
			}
			// Feed what the living fish eat (their ration), as a keeper would.
			FAquariaTankSimulator::Feed(Tank, Tuning, 40.0 * Tank.Fish.Num());
			for (int32 HourIndex = 0; HourIndex < 24; ++HourIndex)
			{
				OutDeaths.Append(RunFor(Tank, Tuning, AquariaSimTest::Hour).Deaths);
				LowestPh = FMath::Min(LowestPh, Tank.Water.Ph);
				HighestPh = FMath::Max(HighestPh, Tank.Water.Ph);
			}
			for (const FAquariaFishState& Fish : Tank.Fish)
			{
				OutLowestHealth = FMath::Min(OutLowestHealth, Fish.Health);
			}
		}
		PhRange = FString::Printf(TEXT("pH %.2f-%.2f, KH %.2f at the end"), LowestPh, HighestPh, Tank.Water.GetKhDkh());
		return Tank;
	};
	TArray<FAquariaDeadFish> Deaths;
	int32 Changes = 0;
	double LowestHealth = 1.0;
	Run(false, Deaths, Changes, LowestHealth);
	FString Causes;
	for (const FAquariaDeadFish& Death : Deaths)
	{
		Causes += FString::Printf(TEXT(" day %.1f (%s);"), Death.DiedAtSimSeconds / AquariaSimTest::Day, *UEnum::GetValueAsString(Death.Cause));
	}
	AddInfo(FString::Printf(TEXT("Left alone (%s): %d of 10 fish died:%s"), *PhRange, Deaths.Num(), *Causes));
	TestTrue(TEXT("Left alone, the cycle's ammonia and nitrite kill fish"), Deaths.Num() >= 1);
	TestTrue(TEXT("...of ammonia or nitrite"), !Deaths.IsEmpty() && (Deaths[0].Cause == EAquariaStressor::Ammonia || Deaths[0].Cause == EAquariaStressor::Nitrite));

	TArray<FAquariaDeadFish> SavedDeaths;
	Run(true, SavedDeaths, Changes, LowestHealth);
	AddInfo(FString::Printf(TEXT("With water changes (%s): %d deaths, %d water changes, lowest health %.2f"), *PhRange, SavedDeaths.Num(), Changes, LowestHealth));
	TestEqual(TEXT("Water changes whenever a daily test reads Caution save every fish"), SavedDeaths.Num(), 0);
	TestTrue(TEXT("...it takes several"), Changes >= 3);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
