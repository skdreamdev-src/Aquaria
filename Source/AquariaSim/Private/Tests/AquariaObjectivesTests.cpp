// M19 objectives: each kind's condition, the streaks toward them, completing them with their
// rewards, validation, and the simulation host stepping them after it pays the day.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaEconomy.h"
#include "AquariaObjectives.h"
#include "AquariaSimulation.h"
#include "AquariaStateValidation.h"
#include "AquariaWaterGuidance.h"
#include <limits>

namespace AquariaObjectivesTest
{
	using namespace AquariaSimTest;

	const FName Schooling(TEXT("species.test.schooling"));
	const FName Solitary(TEXT("species.test.solitary"));

	/** A spec of Kind with the values its kind needs set (placeholders, independent of Data/objectives.json). */
	FAquariaObjectiveSpec MakeSpec(EAquariaObjectiveKind Kind, const TCHAR* Name = TEXT("objective.test"))
	{
		FAquariaObjectiveSpec Spec;
		Spec.ObjectiveId = Name;
		Spec.Kind = Kind;
		Spec.RewardCoins = 50;
		Spec.RewardReputation = 2.0;
		Spec.RewardLabel = TEXT("Objective: test");
		switch (Kind)
		{
		case EAquariaObjectiveKind::NitrogenCycle: Spec.MinBioMaturity = 0.8; Spec.HoldHours = 1.0; break;
		case EAquariaObjectiveKind::SteadyWater: Spec.HoldHours = 1.0; break;
		case EAquariaObjectiveKind::SchoolKept: Spec.MinHealth = 0.8; Spec.HoldHours = 1.0; break;
		case EAquariaObjectiveKind::PlantedCommunity: Spec.MinPlants = 2; Spec.MinPlantFullness = 0.5; Spec.MinSpecies = 2; Spec.HoldHours = 1.0; break;
		case EAquariaObjectiveKind::ClearWater: Spec.MinBioMaturity = 0.5; Spec.HoldHours = 1.0; break;
		case EAquariaObjectiveKind::ClearedClog: Spec.ClogLoadFraction = 0.6; Spec.CleanLoadFraction = 0.2; Spec.MinBioMaturity = 0.5; break;
		case EAquariaObjectiveKind::CareDays: Spec.Days = 2; Spec.MinCare = 0.7; break;
		case EAquariaObjectiveKind::Reputation: Spec.MinReputation = 30.0; break;
		}
		return Spec;
	}

	FAquariaTankSpecies MakeSpecies(FName Id, int32 Group)
	{
		FAquariaTankSpecies Species;
		Species.SpeciesId = Id;
		Species.Sim.AdultBodyMassG = 1.0;
		Species.Sim.TemperatureC = FAquariaToleranceRange(22.0, 28.0, 25.0);
		Species.Sim.Ph = FAquariaToleranceRange(6.0, 8.0, 7.0);
		Species.SocialGroupMinimum = Group;
		return Species;
	}

	/** A filtered tank with mature bacteria and clean water (no fish). */
	FAquariaTankState MakeMatureTank()
	{
		FAquariaTankState Tank = MakeTankWithFilter();
		SetMaturity(Tank, 1.0, 1.0);
		return Tank;
	}

	void AddFishOf(FAquariaTankState& Tank, FName Species, int32 Count, double Health = 1.0)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FAquariaTankSimulator::AddFish(Tank, FGuid::NewGuid(), Species, 1.0, 0.2).Health = Health;
		}
	}

	/** Clogs the filter's mechanical media to Fraction of their capacity. */
	void Clog(FAquariaFilterState& Filter, double Fraction)
	{
		for (FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			if (Slot.Process == EAquariaFilterProcess::Mechanical)
			{
				Slot.DebrisInertMg = Fraction * Slot.DebrisCapacityMg;
				Slot.DebrisDegradableMg = 0.0;
			}
		}
	}

	FAquariaObjectiveCheck CheckNow(const FAquariaObjectiveSpec& Spec, const FAquariaTankState& Tank, const FAquariaObjectiveStreak* Streak = nullptr,
		const FAquariaEconomyState& Economy = FAquariaEconomyState())
	{
		return AquariaObjectives::Check(Spec, Tank, WithoutAlgae(), FAquariaWaterGuidance(), Economy, Streak);
	}

	const FAquariaObjectiveCondition* FindFactor(const FAquariaObjectiveCheck& Check, EAquariaObjectiveFactor Factor)
	{
		return Check.Conditions.FindByPredicate([Factor](const FAquariaObjectiveCondition& Condition) { return Condition.Factor == Factor; });
	}

	FAquariaCareDay MakeDay(int32 DayNumber, double Care)
	{
		FAquariaCareDay Result;
		Result.Day = DayNumber;
		Result.Care = Care;
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaObjectivesConditionsTest, "Aquaria.Sim.Objectives.Conditions", AquariaSimTest::Flags)

bool FAquariaObjectivesConditionsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaObjectivesTest;
	using EKind = EAquariaObjectiveKind;
	using EFactor = EAquariaObjectiveFactor;

	// The nitrogen cycle: the bacteria of every filter, with ammonia and nitrite safe.
	{
		const FAquariaObjectiveSpec Spec = MakeSpec(EKind::NitrogenCycle);
		const FAquariaObjectiveCheck Bare = CheckNow(Spec, MakeTank());
		TestFalse(TEXT("Cycle: a tank with no filter is not cycled"), Bare.bMet);
		TestNotNull(TEXT("Cycle: ...and says it has no filter"), FindFactor(Bare, EFactor::NoFilter));

		FAquariaTankState Tank = MakeMatureTank();
		FAquariaObjectiveCheck Result = CheckNow(Spec, Tank);
		TestTrue(TEXT("Cycle: mature bacteria and clean water"), Result.bMet);
		SetMaturity(Tank, 0.5, 0.5);
		Result = CheckNow(Spec, Tank);
		const FAquariaObjectiveCondition* Bio = FindFactor(Result, EFactor::BioMaturity);
		TestFalse(TEXT("Cycle: half-grown bacteria are not enough"), Result.bMet);
		if (TestNotNull(TEXT("Cycle: the bacteria are a condition"), Bio))
		{
			TestEqual(TEXT("Cycle: with their maturity"), Bio->Value, 0.5, 1e-9);
			TestEqual(TEXT("Cycle: against the spec's"), Bio->Target, 0.8, 0.0);
		}
		SetMaturity(Tank, 1.0, 1.0);
		FAquariaTankSimulator::InstallFilter(Tank, MakeCompactCanisterSpec(), FGuid::NewGuid());
		TestFalse(TEXT("Cycle: a second, new filter's bacteria count (the weakest)"), CheckNow(Spec, Tank).bMet);
		Tank = MakeMatureTank();
		Tank.Water.AmmoniaMgN = 0.5 / AquariaUnits::NitrogenToAmmoniaNH3 * Tank.Water.VolumeL;
		Result = CheckNow(Spec, Tank);
		TestFalse(TEXT("Cycle: ammonia in the water is not a cycled tank"), Result.bMet);
		const FAquariaObjectiveCondition* Ammonia = FindFactor(Result, EFactor::Ammonia);
		TestTrue(TEXT("Cycle: ammonia's band is the condition not met"), Ammonia && !Ammonia->bMet && Ammonia->Band != EAquariaWaterBand::Safe);
	}

	// Steady water: the chemistry band.
	{
		const FAquariaObjectiveSpec Spec = MakeSpec(EKind::SteadyWater);
		FAquariaTankState Tank = MakeMatureTank();
		TestTrue(TEXT("Steady: clean water is safe"), CheckNow(Spec, Tank).bMet);
		Tank.Water.NitriteMgN = 2.0 / AquariaUnits::NitrogenToNitriteNO2 * Tank.Water.VolumeL;
		const FAquariaObjectiveCheck Result = CheckNow(Spec, Tank);
		TestFalse(TEXT("Steady: nitrite breaks it"), Result.bMet);
		TestEqual(TEXT("Steady: one condition, the chemistry band"), Result.Conditions.Num(), 1);
	}

	// A school: the best kept schooling species with living fish.
	{
		const FAquariaObjectiveSpec Spec = MakeSpec(EKind::SchoolKept);
		FAquariaTankState Tank = MakeMatureTank();
		FAquariaTankSimulator::SetSpecies(Tank, { MakeSpecies(Schooling, 6), MakeSpecies(Solitary, 1) });
		AddFishOf(Tank, Solitary, 3);
		FAquariaObjectiveCheck Result = CheckNow(Spec, Tank);
		const FAquariaObjectiveCondition* Group = FindFactor(Result, EFactor::SchoolGroup);
		TestFalse(TEXT("School: fish that need no group are no school"), Result.bMet);
		TestTrue(TEXT("School: ...and no species is named"), Group && Group->Subject.IsNone());
		AddFishOf(Tank, Schooling, 5);
		Result = CheckNow(Spec, Tank);
		Group = FindFactor(Result, EFactor::SchoolGroup);
		TestFalse(TEXT("School: five of a group of six"), Result.bMet);
		if (TestNotNull(TEXT("School: the group is a condition"), Group))
		{
			TestEqual(TEXT("School: names the species"), Group->Subject, Schooling);
			TestEqual(TEXT("School: counts its fish"), Group->Value, 5.0, 0.0);
			TestEqual(TEXT("School: against its group"), Group->Target, 6.0, 0.0);
		}
		AddFishOf(Tank, Schooling, 1);
		TestTrue(TEXT("School: six healthy fish"), CheckNow(Spec, Tank).bMet);
		Tank.Fish.Last().Health = 0.5;
		Result = CheckNow(Spec, Tank);
		const FAquariaObjectiveCondition* Health = FindFactor(Result, EFactor::SchoolHealth);
		TestFalse(TEXT("School: one weak fish breaks it"), Result.bMet);
		TestTrue(TEXT("School: the least health is the value"), Health && FMath::IsNearlyEqual(Health->Value, 0.5));
	}

	// A planted community: grown plants, species of living fish, safe water.
	{
		const FAquariaObjectiveSpec Spec = MakeSpec(EKind::PlantedCommunity);
		FAquariaTankState Tank = MakeMatureTank();
		FAquariaTankSimulator::SetSpecies(Tank, { MakeSpecies(Schooling, 6), MakeSpecies(Solitary, 1) });
		AddPlantItem(Tank, MakePlantSpec(), 0.6);
		AddPlantItem(Tank, MakePlantSpec(), 0.3);
		AddFishOf(Tank, Schooling, 6);
		FAquariaObjectiveCheck Result = CheckNow(Spec, Tank);
		const FAquariaObjectiveCondition* Plants = FindFactor(Result, EFactor::Plants);
		const FAquariaObjectiveCondition* Species = FindFactor(Result, EFactor::Species);
		TestFalse(TEXT("Planted: one grown plant and one species"), Result.bMet);
		TestTrue(TEXT("Planted: counts the plants grown enough"), Plants && Plants->Value == 1.0 && !Plants->bMet);
		TestTrue(TEXT("Planted: counts the species"), Species && Species->Value == 1.0 && !Species->bMet);
		AddPlantItem(Tank, MakePlantSpec(), 0.5);
		AddFishOf(Tank, Solitary, 1);
		TestTrue(TEXT("Planted: two grown plants, two species, safe water"), CheckNow(Spec, Tank).bMet);
	}

	// Clear water: clarity safe with the bacteria.
	{
		const FAquariaObjectiveSpec Spec = MakeSpec(EKind::ClearWater);
		FAquariaTankState Tank = MakeMatureTank();
		TestTrue(TEXT("Clear: clean water with mature bacteria"), CheckNow(Spec, Tank).bMet);
		Tank.Water.SuspendedInertMg = 100.0 * Tank.Water.VolumeL;
		const FAquariaObjectiveCheck Result = CheckNow(Spec, Tank);
		const FAquariaObjectiveCondition* Clarity = FindFactor(Result, EFactor::Clarity);
		TestFalse(TEXT("Clear: cloudy water is not"), Result.bMet);
		TestTrue(TEXT("Clear: the clarity is below the hazy threshold"), Clarity && Clarity->Value < Clarity->Target && Clarity->Band != EAquariaWaterBand::Safe);
	}

	// Days of care, and the reputation.
	{
		FAquariaObjectiveSpec Spec = MakeSpec(EKind::CareDays);
		FAquariaObjectiveStreak Streak;
		Streak.DaysInRow = 1;
		TestFalse(TEXT("Care: one day of two"), CheckNow(Spec, MakeTank(), &Streak).bMet);
		Streak.DaysInRow = 2;
		TestTrue(TEXT("Care: two days of two"), CheckNow(Spec, MakeTank(), &Streak).bMet);
		TestFalse(TEXT("Care: no streak, no days"), CheckNow(Spec, MakeTank()).bMet);

		Spec = MakeSpec(EKind::Reputation);
		FAquariaEconomyState Economy;
		TestFalse(TEXT("Reputation: the starting 20 is below 30"), CheckNow(Spec, MakeTank(), nullptr, Economy).bMet);
		Economy.Reputation = 30.0;
		TestTrue(TEXT("Reputation: 30 reaches it"), CheckNow(Spec, MakeTank(), nullptr, Economy).bMet);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaObjectivesStreaksTest, "Aquaria.Sim.Objectives.Streaks", AquariaSimTest::Flags)

bool FAquariaObjectivesStreaksTest::RunTest(const FString& Parameters)
{
	using namespace AquariaObjectivesTest;
	using EKind = EAquariaObjectiveKind;

	// A held condition counts its time without a break.
	{
		FAquariaObjectiveSpec Spec = MakeSpec(EKind::SteadyWater);
		Spec.HoldHours = 2.0;
		FAquariaObjectiveCheck Met;
		Met.bMet = true;
		const FAquariaObjectiveCheck NotMet;
		FAquariaObjectiveStreak Streak;
		AquariaObjectives::UpdateStreak(Spec, Met, Hour, Streak);
		TestEqual(TEXT("Held: an hour"), Streak.HeldSeconds, Hour, 0.0);
		TestEqual(TEXT("Held: half way"), AquariaObjectives::GetHeldFraction(Spec, &Streak), 0.5, 1e-12);
		TestFalse(TEXT("Held: not yet achieved"), AquariaObjectives::IsAchieved(Spec, Met, Streak));
		AquariaObjectives::UpdateStreak(Spec, NotMet, Hour, Streak);
		TestEqual(TEXT("Held: a break starts again"), Streak.HeldSeconds, 0.0, 0.0);
		AquariaObjectives::UpdateStreak(Spec, Met, Hour, Streak);
		AquariaObjectives::UpdateStreak(Spec, Met, Hour, Streak);
		TestTrue(TEXT("Held: two hours achieve it"), AquariaObjectives::IsAchieved(Spec, Met, Streak));
		TestFalse(TEXT("Held: ...only while it is met"), AquariaObjectives::IsAchieved(Spec, NotMet, Streak));
		AquariaObjectives::UpdateStreak(Spec, Met, std::numeric_limits<double>::quiet_NaN(), Streak);
		TestEqual(TEXT("Held: a broken step adds nothing"), Streak.HeldSeconds, 2.0 * Hour, 0.0);
		Spec.HoldHours = 0.0;
		TestEqual(TEXT("Held: holding 0 h is done at once"), AquariaObjectives::GetHeldFraction(Spec, nullptr), 1.0, 0.0);
		TestTrue(TEXT("Held: ...and achieved when met"), AquariaObjectives::IsAchieved(Spec, Met, FAquariaObjectiveStreak()));
	}

	// Days in a row of care.
	{
		const FAquariaObjectiveSpec Spec = MakeSpec(EKind::CareDays);
		FAquariaObjectiveStreak Streak;
		AquariaObjectives::CountCareDays(Spec, { MakeDay(1, 0.9), MakeDay(2, 0.7) }, Streak);
		TestEqual(TEXT("Care: two good days in a row (0.7 counts)"), Streak.DaysInRow, 2);
		AquariaObjectives::CountCareDays(Spec, { MakeDay(3, 0.69) }, Streak);
		TestEqual(TEXT("Care: a poor day starts again"), Streak.DaysInRow, 0);
		AquariaObjectives::CountCareDays(Spec, { MakeDay(4, std::numeric_limits<double>::quiet_NaN()), MakeDay(5, 1.0) }, Streak);
		TestEqual(TEXT("Care: a broken day counts as poor"), Streak.DaysInRow, 1);
		FAquariaObjectiveStreak Other;
		AquariaObjectives::CountCareDays(MakeSpec(EKind::SteadyWater), { MakeDay(1, 1.0) }, Other);
		TestEqual(TEXT("Care: other kinds count no days"), Other.DaysInRow, 0);
	}

	// A clogged filter cleaned with its bacteria kept, with the tank's real cleaning.
	{
		const FAquariaObjectiveSpec Spec = MakeSpec(EKind::ClearedClog);
		const FAquariaSimTuning Tuning = WithoutAlgae();
		FAquariaTankState Tank = MakeMatureTank();
		FAquariaFilterState& Filter = Tank.Filters[0];
		const FGuid FilterId = Filter.FilterId;
		const FGuid SpongeId = Filter.MediaSlots[SpongeSlot].SlotId;
		FAquariaObjectiveStreak Streak;
		Clog(Filter, 0.4);
		FAquariaObjectiveCheck Result = CheckNow(Spec, Tank, &Streak);
		AquariaObjectives::UpdateStreak(Spec, Result, StepSeconds, Streak);
		TestFalse(TEXT("Clog: a filter not clogged yet is waited for"), Result.bMet || Streak.ClogFilterId.IsValid());
		TestEqual(TEXT("Clog: the wait shows the load"), Result.Conditions.Num() == 1 ? Result.Conditions[0].Value : -1.0, 0.4, 1e-9);
		FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater);
		Result = CheckNow(Spec, Tank, &Streak);
		TestFalse(TEXT("Clog: cleaning a filter that never clogged does not count"), Result.bMet);

		Clog(Tank.Filters[0], 0.7);
		Result = CheckNow(Spec, Tank, &Streak);
		AquariaObjectives::UpdateStreak(Spec, Result, StepSeconds, Streak);
		TestEqual(TEXT("Clog: the clogged filter is watched"), Streak.ClogFilterId, FilterId);
		TestFalse(TEXT("Clog: ...not achieved while clogged"), AquariaObjectives::IsAchieved(Spec, CheckNow(Spec, Tank, &Streak), Streak));

		// A tap-water rinse or new media for the sponge alone kills its bacteria: that clog no longer
		// counts, though the rings still hold most of the filter's.
		for (const EAquariaMediaCleaning Method : { EAquariaMediaCleaning::RinseInTapWater, EAquariaMediaCleaning::Replace })
		{
			FAquariaTankState SpongeOnly = Tank;
			FAquariaObjectiveStreak SpongeStreak = Streak;
			FAquariaTankSimulator::CleanMedia(SpongeOnly, Tuning, FilterId, SpongeId, Method);
			const TCHAR* Name = Method == EAquariaMediaCleaning::Replace ? TEXT("new sponge") : TEXT("sponge rinsed under the tap");
			Result = CheckNow(Spec, SpongeOnly, &SpongeStreak);
			const FAquariaObjectiveCondition* Bacteria = FindFactor(Result, EAquariaObjectiveFactor::MediaBacteria);
			TestTrue(FString::Printf(TEXT("Clog, %s: the weakest medium's bacteria are judged"), Name), Bacteria && Bacteria->Value < Spec.MinBioMaturity && !Bacteria->bMet);
			TestTrue(FString::Printf(TEXT("Clog, %s: cleaned but its bacteria lost, so that clog is lost"), Name), !Result.bMet && Result.bClogLost);
			AquariaObjectives::UpdateStreak(Spec, Result, StepSeconds, SpongeStreak);
			TestFalse(FString::Printf(TEXT("Clog, %s: ...and no longer watched"), Name), SpongeStreak.ClogFilterId.IsValid());
		}

		// Both media replaced: no bacteria at all.
		FAquariaTankState Harsh = Tank;
		FAquariaObjectiveStreak HarshStreak = Streak;
		FAquariaTankSimulator::CleanMedia(Harsh, Tuning, FilterId, Harsh.Filters[0].MediaSlots[SpongeSlot].SlotId, EAquariaMediaCleaning::Replace);
		FAquariaTankSimulator::CleanMedia(Harsh, Tuning, FilterId, Harsh.Filters[0].MediaSlots[RingsSlot].SlotId, EAquariaMediaCleaning::Replace);
		Result = CheckNow(Spec, Harsh, &HarshStreak);
		TestFalse(TEXT("Clog: cleaned but its bacteria lost"), Result.bMet);
		TestTrue(TEXT("Clog: ...so that clog is lost"), Result.bClogLost);
		AquariaObjectives::UpdateStreak(Spec, Result, StepSeconds, HarshStreak);
		TestFalse(TEXT("Clog: ...and no longer watched"), HarshStreak.ClogFilterId.IsValid());

		// A filter taken away loses its clog too.
		FAquariaTankState Gone = Tank;
		Gone.Filters.Reset();
		Result = CheckNow(Spec, Gone, &Streak);
		TestTrue(TEXT("Clog: its filter gone, the clog is lost"), Result.bClogLost && !Result.bMet);

		// A gentle rinse in tank water keeps the bacteria.
		FAquariaTankSimulator::CleanMedia(Tank, Tuning, FilterId, SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater);
		Result = CheckNow(Spec, Tank, &Streak);
		const double Load = FAquariaFiltration::GetMechanicalLoadFraction(Tank.Filters[0]);
		TestTrue(TEXT("Clog: a gentle rinse leaves the sponge at or below the cleaned load"), Load <= Spec.CleanLoadFraction);
		TestTrue(TEXT("Clog: cleaned with the bacteria kept"), Result.bMet && !Result.bClogLost);
		TestTrue(TEXT("Clog: achieved"), AquariaObjectives::IsAchieved(Spec, Result, Streak));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaObjectivesCompleteTest, "Aquaria.Sim.Objectives.Complete", AquariaSimTest::Flags)

bool FAquariaObjectivesCompleteTest::RunTest(const FString& Parameters)
{
	using namespace AquariaObjectivesTest;
	using EKind = EAquariaObjectiveKind;
	FAquariaObjectiveSpec First = MakeSpec(EKind::Reputation, TEXT("objective.first"));
	FAquariaObjectiveSpec Second = MakeSpec(EKind::Reputation, TEXT("objective.second"));
	Second.Requires = { First.ObjectiveId };
	FAquariaProgressionState Progression;
	TestTrue(TEXT("The first is open"), AquariaObjectives::IsAvailable(First, Progression));
	TestFalse(TEXT("The second waits for the first"), AquariaObjectives::IsAvailable(Second, Progression));

	FAquariaEconomyState Economy;
	const FGuid TankId = FGuid::NewGuid();
	const double When = 2.0 * Day;
	const FAquariaObjectiveCompletion Done = AquariaObjectives::Complete(First, TankId, When, Economy, Progression);
	TestEqual(TEXT("Its coins are paid"), Economy.Funds, AquariaEconomy::StartingFunds + 50.0, 0.0);
	TestEqual(TEXT("Its reputation is added"), Economy.Reputation, AquariaEconomy::StartingReputation + 2.0, 1e-12);
	TestEqual(TEXT("The record says what it paid"), Done.RewardCoins, 50.0, 0.0);
	TestEqual(TEXT("...and the reputation"), Done.RewardReputation, 2.0, 1e-12);
	TestEqual(TEXT("...in which tank"), Done.TankId, TankId);
	TestEqual(TEXT("...on which day"), Done.Day, AquariaUnits::DayNumber(When));
	if (TestEqual(TEXT("A reward transaction"), Economy.Transactions.Num(), 1))
	{
		const FAquariaTransaction& Reward = Economy.Transactions[0];
		TestTrue(TEXT("...of the reward's kind, amount and label"), Reward.Kind == EAquariaTransactionKind::Reward && Reward.Amount == 50.0
			&& Reward.Label == First.RewardLabel && Reward.TankId == TankId && Reward.Day == Done.Day);
	}
	TestTrue(TEXT("The first is complete"), Progression.IsCompleted(First.ObjectiveId));
	TestFalse(TEXT("...so no longer open"), AquariaObjectives::IsAvailable(First, Progression));
	TestTrue(TEXT("The second opens"), AquariaObjectives::IsAvailable(Second, Progression));
	TestFalse(TEXT("...but not in the pass that completed the first: it counts from the next"), AquariaObjectives::IsOpenInPass(Second, Progression, Progression.Completed.Num() - 1));
	TestTrue(TEXT("...from the next pass"), AquariaObjectives::IsOpenInPass(Second, Progression, Progression.Completed.Num()));
	TestFalse(TEXT("A completed objective is open in no pass"), AquariaObjectives::IsOpenInPass(First, Progression, Progression.Completed.Num()));

	AquariaObjectives::Complete(First, FGuid::NewGuid(), 3.0 * Day, Economy, Progression);
	TestEqual(TEXT("Completing it again pays nothing"), Economy.Funds, AquariaEconomy::StartingFunds + 50.0, 0.0);
	TestEqual(TEXT("...and records nothing"), Progression.Completed.Num(), 1);

	// The reward stays within the wallet and the reputation's range; no label names the objective.
	Second.RewardLabel.Empty();
	Second.RewardReputation = 50.0;
	Economy.Funds = AquariaEconomy::MaxFunds - 10.0;
	Economy.Reputation = 90.0;
	const FAquariaObjectiveCompletion Capped = AquariaObjectives::Complete(Second, TankId, When, Economy, Progression);
	TestEqual(TEXT("Coins stop at the wallet's bound"), Economy.Funds, AquariaEconomy::MaxFunds, 0.0);
	TestEqual(TEXT("...and the record says what was paid"), Capped.RewardCoins, 10.0, 0.0);
	TestEqual(TEXT("Reputation stops at 100"), Economy.Reputation, 100.0, 0.0);
	TestEqual(TEXT("...and the record says what was added"), Capped.RewardReputation, 10.0, 1e-12);
	TestEqual(TEXT("No label: the transaction names the objective"), Economy.Transactions.Last().Label, Second.ObjectiveId.ToString());

	// A reward of reputation only records no transaction.
	FAquariaObjectiveSpec NoCoins = MakeSpec(EKind::Reputation, TEXT("objective.no_coins"));
	NoCoins.RewardCoins = 0;
	const int32 Transactions = Economy.Transactions.Num();
	AquariaObjectives::Complete(NoCoins, TankId, When, Economy, Progression);
	TestEqual(TEXT("No coins, no transaction"), Economy.Transactions.Num(), Transactions);
	TestEqual(TEXT("Three completed, in order"), Progression.Completed.Num(), 3);

	TArray<FString> Errors;
	TestTrue(TEXT("The progression is valid"), AquariaObjectives::ValidateProgression(Progression, Errors));
	TestTrue(TEXT("The economy is valid"), AquariaEconomy::Validate(Economy, Errors));
	return Errors.IsEmpty();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaObjectivesValidationTest, "Aquaria.Sim.Objectives.Validation", AquariaSimTest::Flags)

bool FAquariaObjectivesValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaObjectivesTest;
	using EKind = EAquariaObjectiveKind;
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	auto Valid = [](const FAquariaObjectiveSpec& Spec)
	{
		TArray<FString> Errors;
		return AquariaObjectives::ValidateSpec(Spec, Errors);
	};
	for (EKind Kind : { EKind::SteadyWater, EKind::NitrogenCycle, EKind::SchoolKept, EKind::PlantedCommunity, EKind::ClearWater, EKind::ClearedClog, EKind::CareDays, EKind::Reputation })
	{
		TestTrue(FString::Printf(TEXT("Kind %d: the test spec is valid"), static_cast<int32>(Kind)), Valid(MakeSpec(Kind)));
	}
	auto Broken = [](EKind Kind, TFunctionRef<void(FAquariaObjectiveSpec&)> Break)
	{
		FAquariaObjectiveSpec Spec = AquariaObjectivesTest::MakeSpec(Kind);
		Break(Spec);
		return Spec;
	};
	TestFalse(TEXT("No id"), Valid(Broken(EKind::SteadyWater, [](FAquariaObjectiveSpec& S) { S.ObjectiveId = NAME_None; })));
	TestFalse(TEXT("An id without the prefix"), Valid(Broken(EKind::SteadyWater, [](FAquariaObjectiveSpec& S) { S.ObjectiveId = TEXT("goal.test"); })));
	TestFalse(TEXT("The prefix alone"), Valid(Broken(EKind::SteadyWater, [](FAquariaObjectiveSpec& S) { S.ObjectiveId = TEXT("objective."); })));
	TestFalse(TEXT("A kind past the last"), Valid(Broken(EKind::SteadyWater, [](FAquariaObjectiveSpec& S) { S.Kind = static_cast<EKind>(200); })));
	TestFalse(TEXT("A negative hold"), Valid(Broken(EKind::SteadyWater, [](FAquariaObjectiveSpec& S) { S.HoldHours = -1.0; })));
	TestFalse(TEXT("A hold past a year"), Valid(Broken(EKind::SteadyWater, [](FAquariaObjectiveSpec& S) { S.HoldHours = 24.0 * 366.0; })));
	TestFalse(TEXT("A broken maturity"), Valid(Broken(EKind::NitrogenCycle, [NaN](FAquariaObjectiveSpec& S) { S.MinBioMaturity = NaN; })));
	TestFalse(TEXT("A cycle with no maturity asked"), Valid(Broken(EKind::NitrogenCycle, [](FAquariaObjectiveSpec& S) { S.MinBioMaturity = 0.0; })));
	TestFalse(TEXT("Clear water with no maturity asked"), Valid(Broken(EKind::ClearWater, [](FAquariaObjectiveSpec& S) { S.MinBioMaturity = 0.0; })));
	TestFalse(TEXT("Health above 1"), Valid(Broken(EKind::SchoolKept, [](FAquariaObjectiveSpec& S) { S.MinHealth = 1.5; })));
	TestFalse(TEXT("A planted tank with no plants asked"), Valid(Broken(EKind::PlantedCommunity, [](FAquariaObjectiveSpec& S) { S.MinPlants = 0; })));
	TestFalse(TEXT("Negative species"), Valid(Broken(EKind::PlantedCommunity, [](FAquariaObjectiveSpec& S) { S.MinSpecies = -1; })));
	TestFalse(TEXT("A cleaned load not below the clogged one"), Valid(Broken(EKind::ClearedClog, [](FAquariaObjectiveSpec& S) { S.CleanLoadFraction = 0.6; })));
	TestFalse(TEXT("No clogged load"), Valid(Broken(EKind::ClearedClog, [](FAquariaObjectiveSpec& S) { S.ClogLoadFraction = 0.0; S.CleanLoadFraction = 0.0; })));
	TestFalse(TEXT("No days"), Valid(Broken(EKind::CareDays, [](FAquariaObjectiveSpec& S) { S.Days = 0; })));
	TestFalse(TEXT("Days past a year"), Valid(Broken(EKind::CareDays, [](FAquariaObjectiveSpec& S) { S.Days = 366; })));
	TestFalse(TEXT("Care above 1"), Valid(Broken(EKind::CareDays, [](FAquariaObjectiveSpec& S) { S.MinCare = 1.1; })));
	TestFalse(TEXT("No reputation asked"), Valid(Broken(EKind::Reputation, [](FAquariaObjectiveSpec& S) { S.MinReputation = 0.0; })));
	TestFalse(TEXT("A reputation past 100"), Valid(Broken(EKind::Reputation, [](FAquariaObjectiveSpec& S) { S.MinReputation = 101.0; })));
	TestFalse(TEXT("A negative reward"), Valid(Broken(EKind::Reputation, [](FAquariaObjectiveSpec& S) { S.RewardCoins = -5; })));
	TestFalse(TEXT("A reward past a million"), Valid(Broken(EKind::Reputation, [](FAquariaObjectiveSpec& S) { S.RewardCoins = 2000000; })));
	TestFalse(TEXT("A broken reputation reward"), Valid(Broken(EKind::Reputation, [NaN](FAquariaObjectiveSpec& S) { S.RewardReputation = NaN; })));
	TestFalse(TEXT("Requiring nothing"), Valid(Broken(EKind::Reputation, [](FAquariaObjectiveSpec& S) { S.Requires = { NAME_None }; })));
	TestFalse(TEXT("Requiring itself"), Valid(Broken(EKind::Reputation, [](FAquariaObjectiveSpec& S) { S.Requires = { S.ObjectiveId }; })));
	TestFalse(TEXT("Requiring one twice"), Valid(Broken(EKind::Reputation, [](FAquariaObjectiveSpec& S) { S.Requires = { TEXT("objective.a"), TEXT("objective.a") }; })));

	// A set: unique ids, requirements among them, no cycles.
	FAquariaObjectiveSpec A = MakeSpec(EKind::SteadyWater, TEXT("objective.a"));
	FAquariaObjectiveSpec B = MakeSpec(EKind::Reputation, TEXT("objective.b"));
	FAquariaObjectiveSpec C = MakeSpec(EKind::CareDays, TEXT("objective.c"));
	B.Requires = { A.ObjectiveId };
	C.Requires = { A.ObjectiveId, B.ObjectiveId };
	TArray<FString> Errors;
	TestTrue(TEXT("A chain is valid"), AquariaObjectives::ValidateSpecs({ A, B, C }, Errors));
	TestTrue(TEXT("No specs are valid"), AquariaObjectives::ValidateSpecs({}, Errors));
	TestEqual(TEXT("...with no errors"), Errors.Num(), 0);
	TestFalse(TEXT("An id twice"), AquariaObjectives::ValidateSpecs({ A, B, A }, Errors));
	Errors.Reset();
	TestFalse(TEXT("A requirement that is not among them"), AquariaObjectives::ValidateSpecs({ B, C }, Errors));
	TestTrue(TEXT("...names it"), Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("requires objective.a")); }));
	Errors.Reset();
	A.Requires = { C.ObjectiveId };
	TestFalse(TEXT("A cycle a -> c -> b -> a"), AquariaObjectives::ValidateSpecs({ A, B, C }, Errors));
	TestTrue(TEXT("...says it could never open"), Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("could never open")); }));

	// A progression: ids unique and set, tanks set, times and rewards sound.
	FAquariaProgressionState Progression;
	FAquariaObjectiveCompletion& Entry = Progression.Completed.AddDefaulted_GetRef();
	Entry.ObjectiveId = TEXT("objective.a");
	Entry.TankId = FGuid::NewGuid();
	Entry.SimSeconds = Day;
	Entry.Day = AquariaUnits::DayNumber(Day);
	Entry.RewardCoins = 50.0;
	Entry.RewardReputation = 2.0;
	Errors.Reset();
	TestTrue(TEXT("A sound progression"), AquariaObjectives::ValidateProgression(Progression, Errors));
	auto ProgressionValid = [&Progression](TFunctionRef<void(FAquariaProgressionState&)> Break)
	{
		FAquariaProgressionState Copy = Progression;
		Break(Copy);
		TArray<FString> Errors;
		return AquariaObjectives::ValidateProgression(Copy, Errors);
	};
	TestFalse(TEXT("Completed twice"), ProgressionValid([](FAquariaProgressionState& P) { const FAquariaObjectiveCompletion Again = P.Completed[0]; P.Completed.Add(Again); }));
	TestFalse(TEXT("No id"), ProgressionValid([](FAquariaProgressionState& P) { P.Completed[0].ObjectiveId = NAME_None; }));
	TestFalse(TEXT("No tank"), ProgressionValid([](FAquariaProgressionState& P) { P.Completed[0].TankId.Invalidate(); }));
	TestFalse(TEXT("The wrong day"), ProgressionValid([](FAquariaProgressionState& P) { P.Completed[0].Day = 7; }));
	TestFalse(TEXT("A negative time"), ProgressionValid([](FAquariaProgressionState& P) { P.Completed[0].SimSeconds = -1.0; }));
	TestFalse(TEXT("A broken reward"), ProgressionValid([NaN](FAquariaProgressionState& P) { P.Completed[0].RewardCoins = NaN; }));
	TestFalse(TEXT("A reputation past 100"), ProgressionValid([](FAquariaProgressionState& P) { P.Completed[0].RewardReputation = 150.0; }));

	// A tank's streaks: ids unique and set, held time and days within what has passed.
	FAquariaTankState Tank = MakeTank();
	Tank.SimTimeSeconds = 2.0 * Day; // day 3 at 09:00: two days closed
	FAquariaObjectiveStreak& Streak = Tank.ObjectiveStreaks.AddDefaulted_GetRef();
	Streak.ObjectiveId = TEXT("objective.a");
	Streak.HeldSeconds = Day;
	Streak.DaysInRow = 2;
	Errors.Reset();
	TestTrue(TEXT("Sound streaks"), AquariaStateValidation::ValidateTank(Tank, Errors));
	auto TankValid = [&Tank](TFunctionRef<void(FAquariaObjectiveStreak&)> Break, bool bTwice = false)
	{
		FAquariaTankState Copy = Tank;
		Break(Copy.ObjectiveStreaks[0]);
		if (bTwice)
		{
			const FAquariaObjectiveStreak Again = Copy.ObjectiveStreaks[0];
			Copy.ObjectiveStreaks.Add(Again);
		}
		TArray<FString> Errors;
		return AquariaStateValidation::ValidateTank(Copy, Errors);
	};
	TestFalse(TEXT("A streak without an id"), TankValid([](FAquariaObjectiveStreak& S) { S.ObjectiveId = NAME_None; }));
	TestFalse(TEXT("A streak twice"), TankValid([](FAquariaObjectiveStreak& S) {}, true));
	TestFalse(TEXT("Held longer than the tank has run"), TankValid([](FAquariaObjectiveStreak& S) { S.HeldSeconds = 3.0 * Day; }));
	TestFalse(TEXT("A broken held time"), TankValid([NaN](FAquariaObjectiveStreak& S) { S.HeldSeconds = NaN; }));
	TestFalse(TEXT("More days in a row than have closed"), TankValid([](FAquariaObjectiveStreak& S) { S.DaysInRow = 3; }));
	TestFalse(TEXT("Negative days"), TankValid([](FAquariaObjectiveStreak& S) { S.DaysInRow = -1; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaObjectivesHostTest, "Aquaria.Sim.Objectives.Host", AquariaSimTest::Flags)

bool FAquariaObjectivesHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaObjectivesTest;
	using EKind = EAquariaObjectiveKind;
	FAquariaSimulation Simulation;
	Simulation.Tuning = WithoutAlgae(WithoutFishHarm());

	// Refused specs keep the current ones.
	FAquariaObjectiveSpec Bad = MakeSpec(EKind::CareDays, TEXT("objective.bad"));
	Bad.Days = 0;
	AddExpectedMessagePlain(TEXT("SetObjectives:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	TestFalse(TEXT("Invalid specs are refused"), Simulation.SetObjectives({ Bad }));
	TestEqual(TEXT("...keeping none"), Simulation.GetObjectives().Num(), 0);

	FAquariaObjectiveSpec Cycle = MakeSpec(EKind::NitrogenCycle, TEXT("objective.cycle"));
	FAquariaObjectiveSpec FirstDay = MakeSpec(EKind::CareDays, TEXT("objective.first_day"));
	FirstDay.Days = 1;
	FirstDay.MinCare = 0.5;
	FAquariaObjectiveSpec Steady = MakeSpec(EKind::SteadyWater, TEXT("objective.steady"));
	Steady.Requires = { Cycle.ObjectiveId };
	Steady.HoldHours = 2.0;
	FAquariaObjectiveSpec Renowned = MakeSpec(EKind::Reputation, TEXT("objective.renowned"));
	Renowned.MinReputation = 100.0; // out of reach: it stays open
	TestTrue(TEXT("Valid specs are set"), Simulation.SetObjectives({ Cycle, FirstDay, Steady, Renowned }));

	// Two kept tanks: the shared objectives complete once, in the first tank by id.
	FAquariaTankState A = MakeMatureTank();
	FAquariaTankState B = MakeMatureTank();
	AddFishSchool(A, 4, 1.0, 0.5);
	AddFishSchool(B, 4, 1.0, 0.5);
	const FGuid FirstId = FMath::Min(A.TankId, B.TankId) == A.TankId ? A.TankId : B.TankId;
	const FGuid SecondId = FirstId == A.TankId ? B.TankId : A.TankId;
	Simulation.AddTank(MoveTemp(B));
	Simulation.AddTank(MoveTemp(A));
	const FGuid Ids[] = { FirstId, SecondId };

	const int32 StepsPerHour = FMath::RoundToInt32(Hour / Simulation.Clock.StepSeconds);
	Simulation.RunSteps(StepsPerHour - 1);
	TestEqual(TEXT("Nothing is complete before the hold"), Simulation.Progression.Completed.Num(), 0);
	const FAquariaTankState* First = Simulation.FindTank(FirstId);
	if (TestNotNull(TEXT("The first tank"), First))
	{
		TestEqual(TEXT("It tracks the three open objectives (steady waits for the cycle)"), First->ObjectiveStreaks.Num(), 3);
	}
	Simulation.RunSteps(1);
	const FAquariaObjectiveCompletion* CycleDone = Simulation.Progression.FindCompleted(Cycle.ObjectiveId);
	if (!TestNotNull(TEXT("The cycle completes after its hour"), CycleDone))
	{
		return false;
	}
	TestEqual(TEXT("...in the first tank by id"), CycleDone->TankId, FirstId);
	TestEqual(TEXT("...once"), Simulation.Progression.Completed.Num(), 1);
	TestEqual(TEXT("Its reward is paid"), Simulation.Economy.Funds, AquariaEconomy::StartingFunds + 50.0, 0.0);
	const FAquariaStepReport* Report = Simulation.FindLastReport(FirstId);
	TestTrue(TEXT("The first tank's report lists it"), Report && Report->CompletedObjectives.Num() == 1 && Report->CompletedObjectives[0].ObjectiveId == Cycle.ObjectiveId);
	Report = Simulation.FindLastReport(SecondId);
	TestTrue(TEXT("The second tank's report does not"), Report && Report->CompletedObjectives.IsEmpty());
	for (const FGuid& Id : Ids)
	{
		const FAquariaTankState* Tank = Simulation.FindTank(Id);
		TestTrue(TEXT("Each tank drops the completed objective's streak"),
			Tank && !Tank->ObjectiveStreaks.ContainsByPredicate([&Cycle](const FAquariaObjectiveStreak& S) { return S.ObjectiveId == Cycle.ObjectiveId; }));
	}

	// Steady water opened in that step, though it counts from the next one.
	First = Simulation.FindTank(FirstId);
	TestTrue(TEXT("Steady water is not tracked in the step that opened it"),
		First && !First->ObjectiveStreaks.ContainsByPredicate([&Steady](const FAquariaObjectiveStreak& S) { return S.ObjectiveId == Steady.ObjectiveId; }));
	Simulation.RunSteps(2 * StepsPerHour - 1);
	TestFalse(TEXT("Steady water holds from the step after it opened"), Simulation.Progression.IsCompleted(Steady.ObjectiveId));
	Simulation.RunSteps(1);
	TestTrue(TEXT("...and completes two hours later"), Simulation.Progression.IsCompleted(Steady.ObjectiveId));
	const double SteadyDoneSeconds = Simulation.Progression.IsCompleted(Steady.ObjectiveId) ? Simulation.Progression.FindCompleted(Steady.ObjectiveId)->SimSeconds : -1.0;
	int32 StepsRun = 3 * StepsPerHour;

	// The catalog's order changes nothing: steady listed before the cycle completes at the same time.
	{
		FAquariaSimulation Reversed;
		Reversed.Tuning = Simulation.Tuning;
		FAquariaTankState Same = MakeMatureTank();
		AddFishSchool(Same, 4, 1.0, 0.5);
		TestTrue(TEXT("Reversed specs are set"), Reversed.SetObjectives({ Steady, Cycle }));
		Reversed.AddTank(MoveTemp(Same));
		Reversed.RunSteps(StepsRun);
		const FAquariaObjectiveCompletion* Done = Reversed.Progression.FindCompleted(Steady.ObjectiveId);
		TestTrue(TEXT("...with steady listed first, it completes at the same time"), Done && Done->SimSeconds == SteadyDoneSeconds);
	}

	// The first day closes at midnight (15 h in): paid first, then the care days count.
	const int32 StepsToMidnight = FMath::RoundToInt32(15.0 * Hour / Simulation.Clock.StepSeconds);
	Simulation.RunSteps(StepsToMidnight - StepsRun - 1);
	TestFalse(TEXT("No day has closed"), Simulation.Progression.IsCompleted(FirstDay.ObjectiveId));
	const double FundsBefore = Simulation.Economy.Funds;
	Simulation.RunSteps(1);
	const FAquariaObjectiveCompletion* DayDone = Simulation.Progression.FindCompleted(FirstDay.ObjectiveId);
	if (TestNotNull(TEXT("A good first day completes its objective at midnight"), DayDone))
	{
		TestEqual(TEXT("...on day 2 (just past midnight)"), DayDone->Day, 2);
		double Income = 0.0;
		for (const FAquariaCareDay& Closed : Simulation.Economy.History)
		{
			Income += Closed.Income;
		}
		TestEqual(TEXT("The day's pay and the reward are both in"), Simulation.Economy.Funds, FundsBefore + Income + 50.0, 0.0);
		TestEqual(TEXT("The reward is the last transaction"), Simulation.Economy.Transactions.Last().Kind, EAquariaTransactionKind::Reward);
	}
	TestFalse(TEXT("An objective out of reach stays open"), Simulation.Progression.IsCompleted(Renowned.ObjectiveId));
	for (const FGuid& Id : Ids)
	{
		const FAquariaTankState* Tank = Simulation.FindTank(Id);
		TArray<FString> Errors;
		TestTrue(TEXT("Each tank stays valid"), Tank && AquariaStateValidation::ValidateTank(*Tank, Errors));
		TestTrue(TEXT("...tracking only the open objective"), Tank && Tank->ObjectiveStreaks.Num() == 1 && Tank->ObjectiveStreaks[0].ObjectiveId == Renowned.ObjectiveId);
	}
	TArray<FString> Errors;
	TestTrue(TEXT("The progression is valid"), AquariaObjectives::ValidateProgression(Simulation.Progression, Errors));

	// With no objectives set (none sent yet), the streaks wait as they are.
	TestTrue(TEXT("No objectives is valid"), Simulation.SetObjectives({}));
	Simulation.RunSteps(1);
	const FAquariaTankState* Tank = Simulation.FindTank(FirstId);
	TestTrue(TEXT("With no objectives set, the streaks are kept"), Tank && Tank->ObjectiveStreaks.Num() == 1);

	// Objectives taken out of the content drop their streaks.
	TestTrue(TEXT("Fewer objectives are set"), Simulation.SetObjectives({ Cycle, FirstDay, Steady }));
	Simulation.RunSteps(1);
	Tank = Simulation.FindTank(FirstId);
	TestTrue(TEXT("Streaks of objectives no longer offered are dropped"), Tank && Tank->ObjectiveStreaks.IsEmpty());
	TestEqual(TEXT("The completed ones stay completed"), Simulation.Progression.Completed.Num(), 3);
	return true;
}

#endif
