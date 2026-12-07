#include "UI/AquariaHelpView.h"

#include "Core/AquariaInputSet.h"
#include "HAL/FileManager.h"
#include "InputAction.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "AquariaHelpView"

namespace AquariaHelpImpl
{
	using EGroup = EAquariaControlGroup;
	using EChord = EAquariaControlChord;

	FAquariaControlKey K(const FKey& Key, EChord Chord = EChord::None)
	{
		FAquariaControlKey Out;
		Out.Key = Key;
		Out.Chord = Chord;
		return Out;
	}

	FAquariaControl Row(EGroup Group, const FText& Keys, const FText& What, const FText& Short,
		TArray<FAquariaControlKey> Bound, TArray<const UInputAction*> (*Actions)(const FAquariaInputSet&))
	{
		FAquariaControl Control;
		Control.Group = Group;
		Control.Keys = Keys;
		Control.What = What;
		Control.Short = Short;
		Control.Bound = MoveTemp(Bound);
		Control.Actions = Actions;
		return Control;
	}

	/** A row of keys the input set does not read. */
	FAquariaControl Unbound(EGroup Group, const FText& Keys, const FText& What, const FText& Short)
	{
		return Row(Group, Keys, What, Short, {}, nullptr);
	}

	TArray<const UInputAction*> Build(const FAquariaInputSet& Set, std::initializer_list<EAquariaBuildCommand> Commands)
	{
		TArray<const UInputAction*> Actions;
		for (const EAquariaBuildCommand Command : Commands)
		{
			Actions.Add(Set.GetBuildCommand(Command));
		}
		return Actions;
	}

	TArray<FAquariaControl> MakeControls()
	{
		TArray<FAquariaControl> C;
		// Camera.
		C.Add(Row(EGroup::Camera, LOCTEXT("OrbitDragKeys", "Right mouse button + drag"), LOCTEXT("OrbitDrag", "Orbit around the aquarium"), LOCTEXT("OrbitDragShort", "Right-drag orbit"),
			{ K(EKeys::Mouse2D, EChord::RightMouse) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.OrbitDrag }; }));
		C.Add(Row(EGroup::Camera, LOCTEXT("PanDragKeys", "Middle mouse button + drag"), LOCTEXT("PanDrag", "Move the camera sideways and up or down"), LOCTEXT("PanDragShort", "Middle-drag pan"),
			{ K(EKeys::Mouse2D, EChord::MiddleMouse) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.PanDrag }; }));
		C.Add(Row(EGroup::Camera, LOCTEXT("ZoomKeys", "Mouse wheel"), LOCTEXT("Zoom", "Zoom in and out"), LOCTEXT("ZoomShort", "Wheel zoom"),
			{ K(EKeys::MouseWheelAxis) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.Zoom }; }));
		C.Add(Row(EGroup::Camera, LOCTEXT("PanKeysKeys", "W A S D"), LOCTEXT("PanKeys", "Move the camera sideways and up or down"), LOCTEXT("PanKeysShort", "WASD pan"),
			{ K(EKeys::W), K(EKeys::A), K(EKeys::S), K(EKeys::D) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.PanKeys }; }));
		C.Add(Row(EGroup::Camera, LOCTEXT("OrbitKeysKeys", "Q and E"), LOCTEXT("OrbitKeys", "Orbit left and right"), LOCTEXT("OrbitKeysShort", "Q/E rotate"),
			{ K(EKeys::Q), K(EKeys::E) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.OrbitKeys }; }));
		C.Add(Row(EGroup::Camera, LOCTEXT("ResetViewKeys", "R"), LOCTEXT("ResetView", "Back to the front view"), LOCTEXT("ResetViewShort", "R reset view"),
			{ K(EKeys::R) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ResetView }; }));
		C.Add(Row(EGroup::Camera, LOCTEXT("NextViewKeys", "C"), LOCTEXT("NextView", "The next view: front, top, left side, right side"), LOCTEXT("NextViewShort", "C views"),
			{ K(EKeys::C) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.NextView }; }));
		C.Add(Row(EGroup::Camera, LOCTEXT("DriftKeys", "V"), LOCTEXT("Drift", "Start or stop the camera's slow drift; moving the camera stops it too"), LOCTEXT("DriftShort", "V drift"),
			{ K(EKeys::V) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ToggleDrift }; }));

		// The aquarium.
		C.Add(Row(EGroup::Aquarium, LOCTEXT("SelectKeys", "Left click"), LOCTEXT("Select", "Inspect the fish under the cursor"), LOCTEXT("SelectShort", "Click fish inspect"),
			{ K(EKeys::LeftMouseButton) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.Select }; }));
		C.Add(Row(EGroup::Aquarium, LOCTEXT("FeedKeys", "F"), LOCTEXT("Feed", "Feed the fish one portion"), LOCTEXT("FeedShort", "F feed"),
			{ K(EKeys::F) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.Feed }; }));
		C.Add(Row(EGroup::Aquarium, LOCTEXT("PauseKeys", "P or Space"), LOCTEXT("Pause", "Pause, or go on"), LOCTEXT("PauseShort", "P/Space pause"),
			{ K(EKeys::P), K(EKeys::SpaceBar) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.TogglePause }; }));
		C.Add(Row(EGroup::Aquarium, LOCTEXT("SpeedKeys", "1, 2, 3, 4"), LOCTEXT("Speed", "The speed: 1 game minute, 10 game minutes, 1 game hour or 6 game hours each second"), LOCTEXT("SpeedShort", "1-4 speed"),
			{ K(EKeys::One), K(EKeys::Two), K(EKeys::Three), K(EKeys::Four) },
			[](const FAquariaInputSet& S)
			{
				TArray<const UInputAction*> Actions;
				for (const TObjectPtr<UInputAction>& Action : S.TimeScalePresets) { Actions.Add(Action); }
				return Actions;
			}));
		C.Add(Row(EGroup::Aquarium, LOCTEXT("TanksKeys", "Page Down and Page Up"), LOCTEXT("Tanks", "The room's next and previous aquarium"), LOCTEXT("TanksShort", "PgUp/PgDn tanks"),
			{ K(EKeys::PageDown), K(EKeys::PageUp) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.NextTank, S.PreviousTank }; }));
		C.Add(Row(EGroup::Aquarium, LOCTEXT("BuildKeys", "B"), LOCTEXT("Build", "Construction mode: place, move and remove rocks, wood and plants"), LOCTEXT("BuildShort", "B build"),
			{ K(EKeys::B) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ToggleBuild }; }));

		// The interface.
		C.Add(Row(EGroup::Interface, LOCTEXT("PanelsKeys", "Tab"), LOCTEXT("Panels", "The next panel: water, filtration, equipment, fish, plants, algae, finance, goals, species, tanks, then none"), LOCTEXT("PanelsShort", "Tab panels"),
			{ K(EKeys::Tab) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.CyclePanel }; }));
		C.Add(Row(EGroup::Interface, LOCTEXT("HelpKeys", "F1"), LOCTEXT("Help", "This help"), LOCTEXT("HelpShort", "F1 help"),
			{ K(EKeys::F1) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ToggleHelp }; }));
		C.Add(Row(EGroup::Interface, LOCTEXT("SettingsKeys", "O"), LOCTEXT("Settings", "Settings: the interface's size and text, the camera, the sound, the graphics, the window and your aquarium's saves"), LOCTEXT("SettingsShort", "O settings"),
			{ K(EKeys::O) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ToggleSettings }; }));
		C.Add(Row(EGroup::Interface, LOCTEXT("HideKeys", "H"), LOCTEXT("Hide", "Hide every panel to enjoy the aquarium, or show them again"), LOCTEXT("HideShort", "H hide UI"),
			{ K(EKeys::H) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ToggleUI }; }));
		C.Add(Row(EGroup::Interface, LOCTEXT("SaveKeys", "F5"), LOCTEXT("Save", "Save now (the game also saves by itself)"), LOCTEXT("SaveShort", "F5 save"),
			{ K(EKeys::F5) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.QuickSave }; }));
		C.Add(Row(EGroup::Interface, LOCTEXT("LoadKeys", "F9, twice"), LOCTEXT("Load", "Go back to the last save; the first press asks"), LOCTEXT("LoadShort", "F9 load"),
			{ K(EKeys::F9) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.QuickLoad }; }));
		C.Add(Row(EGroup::Interface, LOCTEXT("FocusKeys", "Enter"), LOCTEXT("Focus", "Use the buttons with the keyboard (see below)"), LOCTEXT("FocusShort", "Enter buttons by keyboard"),
			{ K(EKeys::Enter) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.FocusHud }; }));
		C.Add(Row(EGroup::Interface, LOCTEXT("OverlayKeys", "F3"), LOCTEXT("Overlay", "The diagnostics overlay: the simulation's numbers"), LOCTEXT("OverlayShort", "F3 overlay"),
			{ K(EKeys::F3) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ToggleOverlay }; }));
		C.Add(Unbound(EGroup::Interface, LOCTEXT("WindowKeys", "Alt+Enter or F11"), LOCTEXT("Window", "Switch between a window and the full screen"), FText::GetEmpty()));

		// Construction mode.
		C.Add(Row(EGroup::Construction, LOCTEXT("PlaceKeys", "Left click"), LOCTEXT("Place", "Put down the item in hand, or select an item"), LOCTEXT("PlaceShort", "Click place or select"),
			{ K(EKeys::LeftMouseButton) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.Select }; }));
		C.Add(Row(EGroup::Construction, LOCTEXT("TurnKeys", "[ and ], or , and ."), LOCTEXT("Turn", "Turn the item left or right"), LOCTEXT("TurnShort", "[ ] turn"),
			{ K(EKeys::LeftBracket), K(EKeys::Comma), K(EKeys::RightBracket), K(EKeys::Period) },
			[](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::TurnLeft, EAquariaBuildCommand::TurnRight }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("SizeKeys", "- and =, or the keypad's - and +"), LOCTEXT("Size", "Make the item smaller or larger"), LOCTEXT("SizeShort", "- = size"),
			{ K(EKeys::Hyphen), K(EKeys::Subtract), K(EKeys::Equals), K(EKeys::Add) },
			[](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::Smaller, EAquariaBuildCommand::Larger }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("NudgeKeys", "The arrow keys"), LOCTEXT("Nudge", "Nudge the item a step left, right, back or to the front"), LOCTEXT("NudgeShort", "Arrows nudge"),
			{ K(EKeys::Left), K(EKeys::Right), K(EKeys::Up), K(EKeys::Down) },
			[](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::NudgeLeft, EAquariaBuildCommand::NudgeRight, EAquariaBuildCommand::NudgeBack, EAquariaBuildCommand::NudgeFront }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("MoveKeys", "M"), LOCTEXT("Move", "Pick up the selected item to put it somewhere else"), LOCTEXT("MoveShort", "M move"),
			{ K(EKeys::M) }, [](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::Move }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("DeleteKeys", "Delete or Backspace"), LOCTEXT("Delete", "Take the selected item out of the tank"), LOCTEXT("DeleteShort", "Del remove"),
			{ K(EKeys::Delete), K(EKeys::BackSpace) }, [](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::Delete }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("UndoKeys", "Ctrl+Z"), LOCTEXT("Undo", "Undo the last change"), LOCTEXT("UndoShort", "Ctrl+Z undo"),
			{ K(EKeys::Z, EChord::Ctrl) }, [](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::Undo }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("RedoKeys", "Ctrl+Y"), LOCTEXT("Redo", "Make the change undone again"), LOCTEXT("RedoShort", "Ctrl+Y redo"),
			{ K(EKeys::Y, EChord::Ctrl) }, [](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::Redo }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("SnapKeys", "G"), LOCTEXT("Snap", "Snapping on or off: whole steps, or fine ones"), LOCTEXT("SnapShort", "G snap"),
			{ K(EKeys::G) }, [](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::ToggleSnap }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("CancelKeys", "Esc"), LOCTEXT("Cancel", "Put away the item in hand; else clear the selection; else leave construction mode"), LOCTEXT("CancelShort", "Esc back"),
			{ K(EKeys::Escape) }, [](const FAquariaInputSet& S) { return Build(S, { EAquariaBuildCommand::Cancel }); }));
		C.Add(Row(EGroup::Construction, LOCTEXT("DoneKeys", "B"), LOCTEXT("Done", "Leave construction mode; everything placed stays"), LOCTEXT("DoneShort", "B done"),
			{ K(EKeys::B) }, [](const FAquariaInputSet& S) { return TArray<const UInputAction*>{ S.ToggleBuild }; }));

		// The HUD's buttons, after Enter: SAquariaHud takes these keys itself (M25).
		C.Add(Unbound(EGroup::Buttons, LOCTEXT("NextButtonKeys", "Tab, Down or Right"), LOCTEXT("NextButton", "The next button"), FText::GetEmpty()));
		C.Add(Unbound(EGroup::Buttons, LOCTEXT("PreviousButtonKeys", "Shift+Tab, Up or Left"), LOCTEXT("PreviousButton", "The button before"), FText::GetEmpty()));
		C.Add(Unbound(EGroup::Buttons, LOCTEXT("UseButtonKeys", "Enter or Space"), LOCTEXT("UseButton", "Use the button"), FText::GetEmpty()));
		C.Add(Unbound(EGroup::Buttons, LOCTEXT("LeaveButtonsKeys", "Esc"), LOCTEXT("LeaveButtons", "Give the keyboard back to the aquarium"), FText::GetEmpty()));
		return C;
	}

	TArray<FText> MakeGettingStarted()
	{
		return {
			LOCTEXT("Start1", "Look around: hold the right mouse button and drag to orbit, the middle button to move the camera, and turn the wheel to zoom. R goes back to the front."),
			LOCTEXT("Start2", "Click a fish to see how it is doing. Tab opens the panels in turn; the buttons along the bottom open them too."),
			LOCTEXT("Start3", "Feed the fish (F, or Feed) once or twice a game day, a little at a time: food they leave rots and fouls the water."),
			LOCTEXT("Start4", "Keep an eye on the Water panel. Ammonia and nitrite should read 0. A reading marked Caution or Danger says why, and what to do."),
			LOCTEXT("Start5", "Look after the filter (Filtration panel). When the sponge clogs and the flow falls, rinse it in tank water: tap water kills the bacteria that clean the water. Replace chemical media when they are used up."),
			LOCTEXT("Start6", "Change some of the water every week or so (Water panel): the filter does not remove nitrate, and water changes take most of it out."),
			LOCTEXT("Start7", "Goals (the top bar) pay coins and raise your reputation, and reputation unlocks more species. Buy fish a few at a time, of species that suit the water (Species panel)."),
			LOCTEXT("Start8", "A new aquarium (Tanks panel) comes with a filter but no bacteria, heater or light. Install a heater (Equipment panel), then let it cycle: feed it about 60 mg of food a day for a few weeks, until the Tanks panel says it has cycled, then add fish."),
			LOCTEXT("Start9", "The game saves by itself every few minutes and when you quit, and goes on from there next time; F5 saves at once. Settings (O) has the sizes, the camera, the sound and the graphics."),
		};
	}

	TArray<FAquariaGlossaryEntry> MakeGlossary()
	{
		auto E = [](const FText& Term, const FText& Meaning)
		{
			FAquariaGlossaryEntry Entry;
			Entry.Term = Term;
			Entry.Meaning = Meaning;
			return Entry;
		};
		return {
			E(LOCTEXT("TermAmmonia", "Ammonia"), LOCTEXT("MeanAmmonia", "Fish waste and rotting food release it. It is toxic to fish, more so in warm, alkaline water. Bacteria in the filter turn it into nitrite.")),
			E(LOCTEXT("TermNitrite", "Nitrite"), LOCTEXT("MeanNitrite", "Made from ammonia by the filter's bacteria, and toxic too. Other bacteria turn it into nitrate.")),
			E(LOCTEXT("TermNitrate", "Nitrate"), LOCTEXT("MeanNitrate", "The end of the chain: far less toxic, but it builds up. The filter does not remove it. Water changes take it out, and growing plants and algae use a little.")),
			E(LOCTEXT("TermCycle", "Nitrogen cycle, cycling"), LOCTEXT("MeanCycle", "Bacteria settling in a filter until they keep up with the waste: ammonia to nitrite to nitrate. A new filter has none, and cycling takes weeks. Food in an empty tank feeds them.")),
			E(LOCTEXT("TermCycled", "Cycled"), LOCTEXT("MeanCycled", "The filter's bacteria keep up with the waste, and ammonia and nitrite read safe. Add fish a few at a time even then: the bacteria grow to the waste they get.")),
			E(LOCTEXT("TermMechanical", "Mechanical filtration"), LOCTEXT("MeanMechanical", "Sponges and floss catch the dirt floating in the water. They clog as they fill and the flow falls; rinse them, gently.")),
			E(LOCTEXT("TermBiological", "Biological filtration"), LOCTEXT("MeanBiological", "Bacteria living on the media, the sponge and the ceramic rings, turn ammonia into nitrite and nitrite into nitrate. They need flowing water with oxygen, and grow faster in warm water. Rinsing under the tap and new media lose them.")),
			E(LOCTEXT("TermChemical", "Chemical filtration"), LOCTEXT("MeanChemical", "Media that take one thing out of the water: activated carbon the yellow-brown tint, zeolite ammonia. They are used up in time, and are replaced, not cleaned.")),
			E(LOCTEXT("TermFlow", "Flow"), LOCTEXT("MeanFlow", "How much water the filter moves, in litres an hour. Clogged media and a worn pump lower it, and with it everything the filter does.")),
			E(LOCTEXT("TermClarity", "Clarity"), LOCTEXT("MeanClarity", "How clear the water looks: floating dirt, floating algae and tint cloud it. Clear water is not the same as safe water: it can still hold ammonia.")),
			E(LOCTEXT("TermPh", "pH"), LOCTEXT("MeanPh", "How acidic (below 7) or alkaline (above 7) the water is. Each species keeps well in a range of it.")),
			E(LOCTEXT("TermKh", "KH"), LOCTEXT("MeanKh", "Carbonate hardness, the water's buffer: it holds the pH steady. The filter's bacteria use it up slowly; water changes and buffer bring it back.")),
			E(LOCTEXT("TermOxygen", "Oxygen"), LOCTEXT("MeanOxygen", "Dissolved in the water; fish and filter bacteria both need it. A moving surface and an air pump add it, plants add it while the light is on.")),
			E(LOCTEXT("TermTannins", "Tannins"), LOCTEXT("MeanTannins", "New driftwood stains the water yellow-brown, less and less as the weeks go by. It harms no one; activated carbon and water changes take it out.")),
			E(LOCTEXT("TermAlgae", "Algae"), LOCTEXT("MeanAlgae", "A green film on the glass and floating algae that cloud the water. Long light and rich water feed them; plants compete with them. Scrub the glass, shorten the light, change water.")),
			E(LOCTEXT("TermStocking", "Stocking"), LOCTEXT("MeanStocking", "How many fish a tank holds. The Species panel says how many more the tank has room for, and how many its bacteria can take now.")),
			E(LOCTEXT("TermReputation", "Reputation"), LOCTEXT("MeanReputation", "How well your aquariums are kept, from 0 to 100. Days of good care and goals raise it; it unlocks species. Coins pay for fish, equipment and aquariums.")),
		};
	}
}

const TArray<FAquariaControl>& AquariaHelp::GetControls()
{
	static const TArray<FAquariaControl> Controls = AquariaHelpImpl::MakeControls();
	return Controls;
}

FText AquariaHelp::GroupTitle(EAquariaControlGroup Group)
{
	switch (Group)
	{
	case EAquariaControlGroup::Camera:       return LOCTEXT("GroupCamera", "Camera");
	case EAquariaControlGroup::Aquarium:     return LOCTEXT("GroupAquarium", "The aquarium");
	case EAquariaControlGroup::Interface:    return LOCTEXT("GroupInterface", "Panels, saving and the window");
	case EAquariaControlGroup::Construction: return LOCTEXT("GroupConstruction", "Construction mode (B)");
	case EAquariaControlGroup::Buttons:
	default:                                 return LOCTEXT("GroupButtons", "The buttons by keyboard (after Enter)");
	}
}

FString AquariaHelp::ControlsLine(TConstArrayView<EAquariaControlGroup> Groups)
{
	TArray<FString> Parts;
	for (const EAquariaControlGroup Group : Groups)
	{
		for (const FAquariaControl& Control : GetControls())
		{
			if (Control.Group == Group && !Control.Short.IsEmpty())
			{
				Parts.Add(Control.Short.ToString());
			}
		}
	}
	return FString::Join(Parts, TEXT(" | "));
}

const TArray<FText>& AquariaHelp::GetGettingStarted()
{
	static const TArray<FText> Steps = AquariaHelpImpl::MakeGettingStarted();
	return Steps;
}

const TArray<FAquariaGlossaryEntry>& AquariaHelp::GetGlossary()
{
	static const TArray<FAquariaGlossaryEntry> Glossary = AquariaHelpImpl::MakeGlossary();
	return Glossary;
}

const TCHAR* AquariaHelp::GetGuideFileName()
{
	return TEXT("PLAYER_GUIDE.txt");
}

FString AquariaHelp::FindGuide(const FString& RootDir, const FString& ProjectDir)
{
	const FString Packaged = FPaths::ConvertRelativePathToFull(FPaths::Combine(RootDir, GetGuideFileName()));
	if (!RootDir.IsEmpty() && IFileManager::Get().FileExists(*Packaged))
	{
		return Packaged;
	}
	const FString Source = FPaths::ConvertRelativePathToFull(FPaths::Combine(ProjectDir, TEXT("Docs"), TEXT("PLAYER_GUIDE.md")));
	if (!ProjectDir.IsEmpty() && IFileManager::Get().FileExists(*Source))
	{
		return Source;
	}
	return FString();
}

FAquariaHelpView AquariaHelpView::Build(const FString& GuidePath, const FString& Version)
{
	FAquariaHelpView View;
	View.bAvailable = true;

	{
		FAquariaHelpSection Start;
		Start.Title = LOCTEXT("StartTitle", "Getting started");
		Start.Intro = LOCTEXT("StartIntro", "Keep the water healthy and the fish thrive. Every panel says what its readings mean and what to do.");
		int32 Number = 0;
		for (const FText& Step : AquariaHelp::GetGettingStarted())
		{
			Start.Rows.Add({ FText::AsNumber(++Number), Step });
		}
		View.Sections.Add(MoveTemp(Start));
	}

	const EAquariaControlGroup Groups[] = { EAquariaControlGroup::Camera, EAquariaControlGroup::Aquarium, EAquariaControlGroup::Interface,
		EAquariaControlGroup::Construction, EAquariaControlGroup::Buttons };
	for (const EAquariaControlGroup Group : Groups)
	{
		FAquariaHelpSection Section;
		Section.Title = AquariaHelp::GroupTitle(Group);
		if (Group == EAquariaControlGroup::Buttons)
		{
			Section.Intro = LOCTEXT("ButtonsIntro", "Enter gives the keyboard to the buttons on screen; a ring marks the one it is on.");
		}
		for (const FAquariaControl& Control : AquariaHelp::GetControls())
		{
			if (Control.Group == Group)
			{
				Section.Rows.Add({ Control.Keys, Control.What });
			}
		}
		View.Sections.Add(MoveTemp(Section));
	}

	{
		FAquariaHelpSection Words;
		Words.Title = LOCTEXT("WordsTitle", "Words the game uses");
		for (const FAquariaGlossaryEntry& Entry : AquariaHelp::GetGlossary())
		{
			Words.Rows.Add({ Entry.Term, Entry.Meaning });
		}
		View.Sections.Add(MoveTemp(Words));
	}

	View.GuidePath = GuidePath;
	if (GuidePath.IsEmpty())
	{
		View.GuideNote = FText::Format(LOCTEXT("GuideMissing", "The player guide ({0}) is not with this copy of the game."), FText::FromString(AquariaHelp::GetGuideFileName()));
	}
	else
	{
		View.GuideNote = FText::Format(LOCTEXT("GuideFound", "The player guide says more: {0}"), FText::FromString(GuidePath));
	}
	View.GuideTooltip = LOCTEXT("GuideTip", "Open the player guide in your text editor: everything here, and more on the filter, the water and the economy.");
	View.Notes = {
		LOCTEXT("NoteSimplified", "The water's chemistry and the fish's needs are simplified for play; the readings follow real aquarium test kits."),
		LOCTEXT("NotePlaceholders", "Prices, rewards and targets are early values and will change."),
	};
	View.Version = FText::FromString(Version);
	return View;
}

#undef LOCTEXT_NAMESPACE
