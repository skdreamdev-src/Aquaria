// M35 tests: the Help panel's content. The controls it lists against the keys the input set binds,
// its view, finding the player guide, and the guide against the game's texts.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Core/AquariaInputSet.h"
#include "HAL/FileManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UI/AquariaDebugText.h"
#include "UI/AquariaHelpView.h"
#include "UObject/StrongObjectPtr.h"

namespace AquariaHelpTests
{
	FString Describe(const FAquariaControlKey& Key)
	{
		const TCHAR* Chord = Key.Chord == EAquariaControlChord::Ctrl ? TEXT("Ctrl+")
			: Key.Chord == EAquariaControlChord::RightMouse ? TEXT("RightMouse+")
			: Key.Chord == EAquariaControlChord::MiddleMouse ? TEXT("MiddleMouse+") : TEXT("");
		return FString(Chord) + Key.Key.ToString();
	}

	FString Describe(const TArray<FAquariaControlKey>& Keys)
	{
		TArray<FString> Names;
		for (const FAquariaControlKey& Key : Keys)
		{
			Names.Add(Describe(Key));
		}
		Names.Sort();
		return FString::Join(Names, TEXT(", "));
	}
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHelpControlsTest, "Aquaria.UI.Help.ControlsMatchTheBindings", AquariaTest::Flags)

bool FAquariaHelpControlsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHelpTests;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Outer(NewObject<UAquariaSpeciesDefinition>(GetTransientPackage()));
	const FAquariaInputSet Set = FAquariaInputSet::Create(Outer.Get());
	if (!TestTrue(TEXT("Every action and the mapping context exist"), Set.IsComplete()))
	{
		return false;
	}
	const TArray<FEnhancedActionKeyMapping>& Mappings = Set.Context->GetMappings();

	// What each chord stands for is what its hold action is bound to.
	auto KeysOf = [&Mappings](const UInputAction* Action)
	{
		TArray<FKey> Keys;
		for (const FEnhancedActionKeyMapping& Mapping : Mappings)
		{
			if (Mapping.Action == Action)
			{
				Keys.Add(Mapping.Key);
			}
		}
		return Keys;
	};
	TestTrue(TEXT("Ctrl is either Ctrl key"), KeysOf(Set.CtrlHold).Num() == 2 && KeysOf(Set.CtrlHold).Contains(EKeys::LeftControl) && KeysOf(Set.CtrlHold).Contains(EKeys::RightControl));
	TestTrue(TEXT("The right mouse button holds orbiting"), KeysOf(Set.OrbitHold) == TArray<FKey>{ EKeys::RightMouseButton });
	TestTrue(TEXT("The middle mouse button holds panning"), KeysOf(Set.PanHold) == TArray<FKey>{ EKeys::MiddleMouseButton });

	// The keys a row's actions are bound to, with the key held with each.
	auto BoundTo = [&Mappings, &Set](const TArray<const UInputAction*>& Actions)
	{
		TArray<FAquariaControlKey> Keys;
		for (const FEnhancedActionKeyMapping& Mapping : Mappings)
		{
			if (!Actions.Contains(Mapping.Action))
			{
				continue;
			}
			FAquariaControlKey Key;
			Key.Key = Mapping.Key;
			for (const TObjectPtr<UInputTrigger>& Trigger : Mapping.Triggers)
			{
				if (const UInputTriggerChordAction* Chord = Cast<UInputTriggerChordAction>(Trigger))
				{
					Key.Chord = Chord->ChordAction == Set.CtrlHold ? EAquariaControlChord::Ctrl
						: Chord->ChordAction == Set.OrbitHold ? EAquariaControlChord::RightMouse
						: Chord->ChordAction == Set.PanHold ? EAquariaControlChord::MiddleMouse : EAquariaControlChord::None;
				}
			}
			Keys.Add(Key);
		}
		return Keys;
	};

	TSet<const UInputAction*> Listed;
	for (const FAquariaControl& Control : AquariaHelp::GetControls())
	{
		const FString Name = Control.Keys.ToString();
		TestFalse(FString::Printf(TEXT("'%s' says its keys and what they do"), *Name), Control.Keys.IsEmpty() || Control.What.IsEmpty());
		if (!Control.Actions)
		{
			TestTrue(FString::Printf(TEXT("'%s', not the input set's, names no keys to check"), *Name), Control.Bound.IsEmpty());
			continue;
		}
		const TArray<const UInputAction*> Actions = Control.Actions(Set);
		TestTrue(FString::Printf(TEXT("'%s' names actions that exist"), *Name), !Actions.IsEmpty() && !Actions.Contains(nullptr));
		Listed.Append(Actions);
		TestEqual(FString::Printf(TEXT("'%s' lists the keys its actions are bound to"), *Name), Describe(Control.Bound), Describe(BoundTo(Actions)));
	}

	// Every action the player presses is listed; the holds are listed as the chords of others.
	TArray<const UInputAction*> Pressed = { Set.OrbitDrag, Set.PanDrag, Set.Zoom, Set.PanKeys, Set.OrbitKeys, Set.Feed, Set.TogglePause, Set.ResetView, Set.ToggleOverlay,
		Set.Select, Set.CyclePanel, Set.ToggleUI, Set.QuickSave, Set.QuickLoad, Set.NextTank, Set.PreviousTank, Set.ToggleSettings, Set.ToggleHelp, Set.NextView,
		Set.ToggleDrift, Set.FocusHud, Set.ToggleBuild };
	for (const TObjectPtr<UInputAction>& Action : Set.TimeScalePresets) { Pressed.Add(Action); }
	for (const TObjectPtr<UInputAction>& Action : Set.BuildCommands) { Pressed.Add(Action); }
	for (const UInputAction* Action : Pressed)
	{
		TestTrue(FString::Printf(TEXT("%s is in the controls"), *GetNameSafe(Action)), Listed.Contains(Action));
	}
	for (const FEnhancedActionKeyMapping& Mapping : Mappings)
	{
		const bool bHold = Mapping.Action == Set.CtrlHold || Mapping.Action == Set.OrbitHold || Mapping.Action == Set.PanHold;
		TestTrue(FString::Printf(TEXT("%s's mapping to %s is in the controls"), *GetNameSafe(Mapping.Action), *Mapping.Key.ToString()), bHold || Listed.Contains(Mapping.Action));
	}

	// The one-line hints come from the same rows.
	const EAquariaControlGroup Game[] = { EAquariaControlGroup::Camera, EAquariaControlGroup::Aquarium, EAquariaControlGroup::Interface };
	const FString Line = AquariaHelp::ControlsLine(Game);
	TestTrue(TEXT("The game's hint line names F1"), Line.Contains(TEXT("F1 help")) && Line.Contains(TEXT("F feed")) && Line.Contains(TEXT("Right-drag orbit")));
	TestFalse(TEXT("...and leaves construction mode's keys out"), Line.Contains(TEXT("Ctrl+Z undo")));
	TestEqual(TEXT("The overlay's hint line is it"), AquariaDebugText::GetControlsHelp(), Line);
	const EAquariaControlGroup Build[] = { EAquariaControlGroup::Construction };
	TestTrue(TEXT("Construction mode's hint line has its keys"), AquariaHelp::ControlsLine(Build).StartsWith(TEXT("Click place or select | [ ] turn")) && AquariaHelp::ControlsLine(Build).EndsWith(TEXT("Esc back | B done")));
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHelpViewTest, "Aquaria.UI.Help.View", AquariaTest::Flags)

bool FAquariaHelpViewTest::RunTest(const FString& Parameters)
{
	FAquariaHelpView View = AquariaHelpView::Build(FString());
	TestTrue(TEXT("The panel is shown"), View.bAvailable);
	if (!TestEqual(TEXT("Getting started, five groups of controls and the words"), View.Sections.Num(), 7))
	{
		return false;
	}
	TestEqual(TEXT("Getting started comes first"), View.Sections[0].Title.ToString(), FString(TEXT("Getting started")));
	TestEqual(TEXT("...with every step"), View.Sections[0].Rows.Num(), AquariaHelp::GetGettingStarted().Num());
	TestEqual(TEXT("...numbered"), View.Sections[0].Rows[0].Label.ToString(), FString(TEXT("1")));
	TestEqual(TEXT("The camera's controls come next"), View.Sections[1].Title.ToString(), FString(TEXT("Camera")));
	TestTrue(TEXT("The buttons' section says what Enter does"), View.Sections[5].Intro.ToString().Contains(TEXT("Enter")));
	int32 ControlRows = 0;
	for (int32 Index = 1; Index <= 5; ++Index)
	{
		ControlRows += View.Sections[Index].Rows.Num();
	}
	TestEqual(TEXT("Every control is listed once"), ControlRows, AquariaHelp::GetControls().Num());
	const FAquariaHelpSection& Words = View.Sections[6];
	TestEqual(TEXT("The words come last"), Words.Title.ToString(), FString(TEXT("Words the game uses")));
	auto Meaning = [&Words](const TCHAR* Term)
	{
		const FAquariaHelpRow* Row = Words.Rows.FindByPredicate([Term](const FAquariaHelpRow& Candidate) { return Candidate.Label.ToString() == Term; });
		return Row ? Row->Text.ToString() : FString();
	};
	// The filtration rules of CLAUDE.md, as the player reads them.
	TestTrue(TEXT("Biological filtration turns ammonia into nitrite, and nitrite into nitrate"), Meaning(TEXT("Biological filtration")).Contains(TEXT("turn ammonia into nitrite and nitrite into nitrate")));
	TestTrue(TEXT("...and does not remove nitrate"), Meaning(TEXT("Nitrate")).Contains(TEXT("The filter does not remove it")));
	// Only what the simulation does: the tap and new media lose them (there is no drying), warmth speeds them.
	TestTrue(TEXT("Its bacteria are lost to the tap and new media"), Meaning(TEXT("Biological filtration")).Contains(TEXT("Rinsing under the tap and new media lose them"))
		&& !Meaning(TEXT("Biological filtration")).Contains(TEXT("drying")));
	TestTrue(TEXT("...and grow faster when warm"), Meaning(TEXT("Biological filtration")).Contains(TEXT("grow faster in warm water")));
	TestTrue(TEXT("Chemical media are used up"), Meaning(TEXT("Chemical filtration")).Contains(TEXT("used up")));
	TestTrue(TEXT("Clarity is not water quality"), Meaning(TEXT("Clarity")).Contains(TEXT("not the same as safe water")));
	TestTrue(TEXT("Cycling takes weeks"), Meaning(TEXT("Nitrogen cycle, cycling")).Contains(TEXT("takes weeks")));

	TestTrue(TEXT("No guide: said"), View.GuidePath.IsEmpty() && View.GuideNote.ToString().Contains(TEXT("is not with this copy")));
	View = AquariaHelpView::Build(TEXT("C:/Games/Aquaria/PLAYER_GUIDE.txt"));
	TestTrue(TEXT("A guide: its path is given"), View.GuidePath == TEXT("C:/Games/Aquaria/PLAYER_GUIDE.txt") && View.GuideNote.ToString().Contains(TEXT("C:/Games/Aquaria/PLAYER_GUIDE.txt")));
	TestFalse(TEXT("Notes close the panel"), View.Notes.IsEmpty());
	TestTrue(TEXT("No version given: none shown"), View.Version.IsEmpty());
	TestEqual(TEXT("The version given is shown as given (M36)"), AquariaHelpView::Build(FString(), TEXT("AQUARIA 1.2.3")).Version.ToString(), FString(TEXT("AQUARIA 1.2.3")));

	// Finding the guide: beside a package first, else in the project's Docs.
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("HelpTests"), FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Dir, false, true); };
	const FString Root = FPaths::Combine(Dir, TEXT("Package"));
	const FString Project = FPaths::Combine(Dir, TEXT("Project"));
	TestTrue(TEXT("Neither: none"), AquariaHelp::FindGuide(Root, Project).IsEmpty());
	FFileHelper::SaveStringToFile(FString(TEXT("# Guide")), *FPaths::Combine(Project, TEXT("Docs"), TEXT("PLAYER_GUIDE.md")));
	TestEqual(TEXT("The project's Docs in the editor"), AquariaHelp::FindGuide(Root, Project), FPaths::ConvertRelativePathToFull(FPaths::Combine(Project, TEXT("Docs"), TEXT("PLAYER_GUIDE.md"))));
	FFileHelper::SaveStringToFile(FString(TEXT("# Guide")), *FPaths::Combine(Root, TEXT("PLAYER_GUIDE.txt")));
	TestEqual(TEXT("Beside the package first"), AquariaHelp::FindGuide(Root, Project), FPaths::ConvertRelativePathToFull(FPaths::Combine(Root, TEXT("PLAYER_GUIDE.txt"))));
	TestTrue(TEXT("This project's guide is found"), !AquariaHelp::FindGuide(FString(), FPaths::ProjectDir()).IsEmpty());
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHelpGuideTest, "Aquaria.UI.Help.GuideMatchesTheGame", AquariaTest::Flags)

bool FAquariaHelpGuideTest::RunTest(const FString& Parameters)
{
	// Docs/PLAYER_GUIDE.md, shipped as PLAYER_GUIDE.txt, says what the Help panel says, word for word.
	FString Guide;
	if (!TestTrue(TEXT("The player guide reads"), FFileHelper::LoadFileToString(Guide, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Docs"), TEXT("PLAYER_GUIDE.md")))))
	{
		return false;
	}
	Guide.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
	TArray<FString> Lines;
	Guide.ParseIntoArray(Lines, TEXT("\n"), false);
	auto Has = [&Lines](const FString& Line) { return Lines.Contains(Line); };

	int32 Number = 0;
	for (const FText& Step : AquariaHelp::GetGettingStarted())
	{
		const FString Line = FString::Printf(TEXT("%d. %s"), ++Number, *Step.ToString());
		TestTrue(FString::Printf(TEXT("The guide has step %d as the game says it"), Number), Has(Line));
	}
	const EAquariaControlGroup Groups[] = { EAquariaControlGroup::Camera, EAquariaControlGroup::Aquarium, EAquariaControlGroup::Interface, EAquariaControlGroup::Construction, EAquariaControlGroup::Buttons };
	for (const EAquariaControlGroup Group : Groups)
	{
		const FString Title = AquariaHelp::GroupTitle(Group).ToString();
		TestTrue(FString::Printf(TEXT("The guide has the group '%s'"), *Title), Has(TEXT("### ") + Title));
	}
	for (const FAquariaControl& Control : AquariaHelp::GetControls())
	{
		const FString Row = FString::Printf(TEXT("| %s | %s |"), *Control.Keys.ToString(), *Control.What.ToString());
		TestTrue(FString::Printf(TEXT("The guide lists '%s' as the game does"), *Control.Keys.ToString()), Has(Row));
	}
	for (const FAquariaGlossaryEntry& Entry : AquariaHelp::GetGlossary())
	{
		const FString Line = FString::Printf(TEXT("- **%s**: %s"), *Entry.Term.ToString(), *Entry.Meaning.ToString());
		TestTrue(FString::Printf(TEXT("The guide explains '%s' as the game does"), *Entry.Term.ToString()), Has(Line));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
