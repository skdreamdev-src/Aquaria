// M20 unlocks: a rule's reputation and objectives against the progression, the highest
// reputation reached (kept by the host, never falling), and rule validation.

#include "AquariaSimTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaEconomy.h"
#include "AquariaObjectives.h"
#include "AquariaSimulation.h"
#include "AquariaUnlocks.h"
#include <limits>

namespace AquariaUnlocksTest
{
	FAquariaObjectiveCompletion MakeCompletion(const TCHAR* ObjectiveId)
	{
		FAquariaObjectiveCompletion Done;
		Done.ObjectiveId = ObjectiveId;
		Done.TankId = FGuid(1, 2, 3, 4);
		Done.SimSeconds = 0.0;
		Done.Day = 1;
		return Done;
	}

	bool AnyContains(const TArray<FString>& Messages, const TCHAR* Text)
	{
		return Messages.ContainsByPredicate([Text](const FString& Message) { return Message.Contains(Text); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUnlocksRulesTest, "Aquaria.Sim.Unlocks.Rules", AquariaSimTest::Flags)

bool FAquariaUnlocksRulesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUnlocksTest;
	FAquariaProgressionState Progression;
	TestEqual(TEXT("A new game's highest reputation is the starting reputation"), Progression.PeakReputation, AquariaEconomy::StartingReputation);

	const FAquariaUnlockRule Free;
	TestTrue(TEXT("An empty rule asks for nothing"), Free.IsFree());
	TestTrue(TEXT("...and is unlocked from the start"), AquariaUnlocks::IsUnlocked(Free, Progression));

	FAquariaUnlockRule Renown;
	Renown.MinReputation = 40.0;
	TestFalse(TEXT("A reputation rule is not free"), Renown.IsFree());
	TestFalse(TEXT("...and locked below its reputation"), AquariaUnlocks::IsUnlocked(Renown, Progression));
	TestFalse(TEXT("...its reputation part unmet"), AquariaUnlocks::IsReputationMet(Renown, Progression));
	Progression.PeakReputation = 40.0;
	TestTrue(TEXT("...unlocked at exactly its reputation"), AquariaUnlocks::IsUnlocked(Renown, Progression));

	FAquariaUnlockRule Both;
	Both.MinReputation = 30.0;
	Both.RequiredObjectives = { TEXT("objective.cycle"), TEXT("objective.week") };
	TestTrue(TEXT("A rule with objectives: the reputation part can be met alone"), AquariaUnlocks::IsReputationMet(Both, Progression));
	TestFalse(TEXT("...but it stays locked while an objective is missing"), AquariaUnlocks::IsUnlocked(Both, Progression));
	TestTrue(TEXT("...both missing, in the rule's order"), AquariaUnlocks::GetMissingObjectives(Both, Progression) == TArray<FName>({ TEXT("objective.cycle"), TEXT("objective.week") }));
	Progression.Completed.Add(MakeCompletion(TEXT("objective.week")));
	TestTrue(TEXT("...one completed, one missing"), AquariaUnlocks::GetMissingObjectives(Both, Progression) == TArray<FName>({ TEXT("objective.cycle") }));
	Progression.Completed.Add(MakeCompletion(TEXT("objective.cycle")));
	TestTrue(TEXT("...both completed: unlocked"), AquariaUnlocks::IsUnlocked(Both, Progression) && AquariaUnlocks::GetMissingObjectives(Both, Progression).IsEmpty());
	Progression.PeakReputation = 29.5;
	TestFalse(TEXT("...and locked again only by its reputation"), AquariaUnlocks::IsUnlocked(Both, Progression));

	// The highest reputation only rises.
	FAquariaProgressionState Peak;
	TestTrue(TEXT("A higher reputation raises the peak"), AquariaUnlocks::NoteReputation(Peak, 55.5));
	TestEqual(TEXT("...to it"), Peak.PeakReputation, 55.5);
	TestFalse(TEXT("A lower one does not"), AquariaUnlocks::NoteReputation(Peak, 30.0));
	TestFalse(TEXT("...nor the same one"), AquariaUnlocks::NoteReputation(Peak, 55.5));
	TestFalse(TEXT("...nor one that is not a number"), AquariaUnlocks::NoteReputation(Peak, std::numeric_limits<double>::quiet_NaN()) || AquariaUnlocks::NoteReputation(Peak, std::numeric_limits<double>::infinity()));
	TestEqual(TEXT("...the peak kept"), Peak.PeakReputation, 55.5);
	TestTrue(TEXT("One above the range is held at the range's top"), AquariaUnlocks::NoteReputation(Peak, 250.0) && Peak.PeakReputation == AquariaEconomy::MaxReputation);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUnlocksValidationTest, "Aquaria.Sim.Unlocks.Validation", AquariaSimTest::Flags)

bool FAquariaUnlocksValidationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUnlocksTest;
	TArray<FString> Errors;
	FAquariaUnlockRule Rule;
	Rule.MinReputation = 50.0;
	Rule.RequiredObjectives = { TEXT("objective.cycle") };
	TestTrue(TEXT("A sound rule is valid"), AquariaUnlocks::ValidateRule(Rule, TEXT("Item"), Errors) && Errors.IsEmpty());
	TestTrue(TEXT("...and valid against a catalog that has its objective"), AquariaUnlocks::ValidateRule(Rule, TSet<FName>({ TEXT("objective.cycle") }), TEXT("Item"), Errors));
	TestFalse(TEXT("...not against one without it"), AquariaUnlocks::ValidateRule(Rule, TSet<FName>({ TEXT("objective.week") }), TEXT("Item"), Errors));
	TestTrue(TEXT("...saying which"), AnyContains(Errors, TEXT("Item: requires objective.cycle, which is not in the objective catalog")));

	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(FAquariaUnlockRule&)> Break;
		const TCHAR* Expected;
	};
	const FCase Cases[] = {
		{ TEXT("negative reputation"), [](FAquariaUnlockRule& R) { R.MinReputation = -1.0; }, TEXT("MinReputation must be within 0..100") },
		{ TEXT("reputation above the range"), [](FAquariaUnlockRule& R) { R.MinReputation = 100.5; }, TEXT("MinReputation must be within 0..100") },
		{ TEXT("reputation not a number"), [](FAquariaUnlockRule& R) { R.MinReputation = std::numeric_limits<double>::quiet_NaN(); }, TEXT("MinReputation must be within") },
		{ TEXT("an objective without its prefix"), [](FAquariaUnlockRule& R) { R.RequiredObjectives = { TEXT("cycle") }; }, TEXT("\"cycle\" must start with \"objective.\"") },
		{ TEXT("an objective with no name"), [](FAquariaUnlockRule& R) { R.RequiredObjectives = { NAME_None }; }, TEXT("must start with \"objective.\"") },
		{ TEXT("an objective twice"), [](FAquariaUnlockRule& R) { R.RequiredObjectives = { TEXT("objective.a"), TEXT("objective.a") }; }, TEXT("requires objective.a twice") },
		{ TEXT("too many objectives"), [](FAquariaUnlockRule& R)
			{
				R.RequiredObjectives.Reset();
				for (int32 Index = 0; Index <= AquariaUnlocks::MaxRequiredObjectives; ++Index)
				{
					R.RequiredObjectives.Add(FName(*FString::Printf(TEXT("objective.o%d"), Index)));
				}
			}, TEXT("requires at most 8 objectives") },
	};
	for (const FCase& Case : Cases)
	{
		FAquariaUnlockRule Broken = Rule;
		Case.Break(Broken);
		Errors.Reset();
		TestFalse(FString::Printf(TEXT("A rule with %s is refused"), Case.Name), AquariaUnlocks::ValidateRule(Broken, TEXT("Item"), Errors));
		TestTrue(FString::Printf(TEXT("...saying so (%s): %s"), Case.Expected, *FString::Join(Errors, TEXT(" | "))), AnyContains(Errors, Case.Expected) && AnyContains(Errors, TEXT("Item: ")));
	}

	// The progression's peak is checked with it.
	FAquariaProgressionState Progression;
	Errors.Reset();
	TestTrue(TEXT("A new progression is valid"), AquariaObjectives::ValidateProgression(Progression, Errors));
	for (const double Bad : { -0.5, 100.5, std::numeric_limits<double>::quiet_NaN() })
	{
		Progression.PeakReputation = Bad;
		Errors.Reset();
		TestFalse(FString::Printf(TEXT("A peak of %g is refused"), Bad), AquariaObjectives::ValidateProgression(Progression, Errors));
		TestTrue(TEXT("...saying so"), AnyContains(Errors, TEXT("PeakReputation must be within 0..100")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaUnlocksHostTest, "Aquaria.Sim.Unlocks.Host", AquariaSimTest::Flags)

bool FAquariaUnlocksHostTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUnlocksTest;
	FAquariaSimulation Simulation;
	Simulation.AddTank(AquariaSimTest::MakeTankWithFilter());

	// The host raises the peak after a step, and keeps it when the reputation falls.
	Simulation.Economy.Reputation = 47.0;
	Simulation.RunSteps(1);
	TestTrue(TEXT("After a step the peak is the reputation reached"), Simulation.Progression.PeakReputation >= 47.0 - 0.01 && Simulation.Progression.PeakReputation <= 47.0);
	const double Reached = Simulation.Progression.PeakReputation;
	Simulation.Economy.Reputation = 12.0;
	Simulation.RunSteps(1);
	TestEqual(TEXT("A fall in reputation keeps the peak"), Simulation.Progression.PeakReputation, Reached);
	FAquariaUnlockRule Rule;
	Rule.MinReputation = 45.0;
	TestTrue(TEXT("...so what it unlocked stays unlocked"), AquariaUnlocks::IsUnlocked(Rule, Simulation.Progression));

	// A reward that lifts the reputation in a step lifts the peak in that step.
	FAquariaObjectiveSpec Lift;
	Lift.ObjectiveId = TEXT("objective.lift");
	Lift.Kind = EAquariaObjectiveKind::Reputation;
	Lift.MinReputation = 10.0;
	Lift.RewardReputation = 50.0;
	Lift.RewardLabel = TEXT("Goal: lift");
	TestTrue(TEXT("A reputation objective with a reputation reward is set"), Simulation.SetObjectives({ Lift }));
	Simulation.RunSteps(1);
	TestTrue(TEXT("It completes"), Simulation.Progression.IsCompleted(Lift.ObjectiveId));
	TestTrue(TEXT("...and the peak follows its reward"), Simulation.Progression.PeakReputation >= Simulation.Economy.Reputation && Simulation.Economy.Reputation > 60.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
