// M2 UI and input tests: the debug overlay's text (the HUD never draws in headless runs, so its
// content is tested here, including the unit conversions), the default input bindings, and the
// input config that the controller's per-pixel mouse sensitivities depend on.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Core/AquariaInputSet.h"
#include "GameFramework/InputSettings.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "UI/AquariaDebugText.h"
#include <limits>

namespace AquariaUITests
{
	const FAquariaDebugLine* FindLine(const TArray<FAquariaDebugLine>& Lines, const FString& Fragment)
	{
		return Lines.FindByPredicate([&Fragment](const FAquariaDebugLine& Line) { return Line.Text.Contains(Fragment); });
	}

	/** A 200 L tank with round-number chemistry, an established filter and three fish. */
	FAquariaTankState MakeKnownTank()
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
		FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model->Spec, FGuid(5, 6, 7, 8));
		FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.8, 0.6);
		Filter.CurrentFlowLph = 350.0;
		Filter.MediaSlots[0].DebrisInertMg = 500.0; // a quarter of the sponge's 2000 mg capacity

		FAquariaWaterState& Water = Tank.Water;
		Water.AmmoniaMgN = 0.1 * 200.0;   // 0.1 mg N/L
		Water.NitriteMgN = 0.05 * 200.0;  // 0.05 mg N/L
		Water.NitrateMgN = 2.0 * 200.0;   // 2 mg N/L
		Water.DissolvedOxygenMg = 8.0 * 200.0;
		Water.SuspendedInertMg = 3.0 * 200.0;
		Water.SuspendedDegradableMg = 0.0;
		Water.SuspendedOrganicNMgN = 0.0;

		const double Hungers[] = { 0.2, 0.4, 0.6 };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FAquariaTankSimulator::AddFish(Tank, FGuid(9, 9, 9, Index), TEXT("species.test"), 1.0, Hungers[Index]);
		}
		Tank.SimTimeSeconds = 20.0 * AquariaUnits::SecondsPerHour + 30.0 * 60.0; // from 09:00 on day 1: day 2, 05:30
		return Tank;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDebugTextFormatTest, "Aquaria.UI.DebugOverlayFormatting", AquariaTest::Flags)

bool FAquariaDebugTextFormatTest::RunTest(const FString& Parameters)
{
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	TestEqual(TEXT("A game starts on day 1, 09:00"), AquariaDebugText::FormatGameTime(0.0), TEXT("Day 1, 09:00"));
	TestEqual(TEXT("Game time: day 2, 13:05"), AquariaDebugText::FormatGameTime(86400.0 + 4.0 * 3600.0 + 5.0 * 60.0 + 59.0), TEXT("Day 2, 13:05"));
	TestEqual(TEXT("The day turns at midnight, 15 hours in"), AquariaDebugText::FormatGameTime(15.0 * 3600.0), TEXT("Day 2, 00:00"));
	TestEqual(TEXT("Negative game time shows the start"), AquariaDebugText::FormatGameTime(-5.0), TEXT("Day 1, 09:00"));
	TestEqual(TEXT("Invalid game time shows the start"), AquariaDebugText::FormatGameTime(NaN), TEXT("Day 1, 09:00"));
	TestEqual(TEXT("Day 100"), AquariaDebugText::FormatGameTime(99.0 * 86400.0), TEXT("Day 100, 09:00"));

	TestEqual(TEXT("Speed key 1"), AquariaDebugText::FormatTimeScale(60.0), TEXT("1 game min/s"));
	TestEqual(TEXT("Speed key 2"), AquariaDebugText::FormatTimeScale(600.0), TEXT("10 game min/s"));
	TestEqual(TEXT("Speed key 3"), AquariaDebugText::FormatTimeScale(3600.0), TEXT("1 game h/s"));
	TestEqual(TEXT("Speed key 4"), AquariaDebugText::FormatTimeScale(21600.0), TEXT("6 game h/s"));
	TestEqual(TEXT("Fractional speeds keep one decimal"), AquariaDebugText::FormatTimeScale(90.0), TEXT("1.5 game min/s"));
	TestEqual(TEXT("Slow speeds are in seconds"), AquariaDebugText::FormatTimeScale(2.0), TEXT("2 game s/s"));
	TestEqual(TEXT("Zero speed"), AquariaDebugText::FormatTimeScale(0.0), TEXT("stopped"));
	TestEqual(TEXT("Invalid speed"), AquariaDebugText::FormatTimeScale(NaN), TEXT("stopped"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaDebugTextContentTest, "Aquaria.UI.DebugOverlayContent", AquariaTest::Flags)

bool FAquariaDebugTextContentTest::RunTest(const FString& Parameters)
{
	using namespace AquariaUITests;

	const FAquariaSimTuning Tuning;
	const FAquariaTankState Tank = MakeKnownTank();
	FAquariaFeedResult Feeding;
	Feeding.FoodMg = 80.0;
	Feeding.EatenMg = 60.0;
	Feeding.UneatenMg = 20.0;

	FAquariaDebugTextInput Input;
	Input.TankName = TEXT("Test tank");
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.TimeScale = 60.0;
	Input.SwimmingFish = 2;
	Input.LastFeeding = &Feeding;
	Input.Errors = { TEXT("Broken thing.") };
	Input.Warnings = { TEXT("Odd thing.") };
	const TArray<FAquariaDebugLine> Lines = AquariaDebugText::BuildLines(Input);

	if (!TestTrue(TEXT("The overlay has lines"), Lines.Num() >= 8))
	{
		return false;
	}
	TestEqual(TEXT("Title line"), Lines[0].Text, TEXT("Test tank | Day 2, 05:30 | Speed 1 game min/s"));
	TestTrue(TEXT("The first line is the title"), Lines[0].Kind == EAquariaDebugLineKind::Title);

	const FAquariaDebugLine* Water = FindLine(Lines, TEXT("Water "));
	TestTrue(TEXT("Water line: volume, temperature (with a real degree sign) and pH"),
		Water && Water->Text.Contains(TEXT("Water 200.0 L")) && Water->Text.Contains(TEXT("25.0°C")) && Water->Text.Contains(TEXT("pH 7.0")));

	// The simulation stores nitrogen; test kits read the compounds. 0.1 mg N/L of ammonia is
	// 0.12 mg/L as NH3; 0.05 mg N/L of nitrite is 0.16 mg/L as NO2; 2 mg N/L of nitrate is 8.9 mg/L as NO3.
	const FAquariaDebugLine* Nitrogen = FindLine(Lines, TEXT("Total ammonia"));
	TestTrue(TEXT("Nitrogen line converts nitrogen to the compounds test kits show"),
		Nitrogen
		&& Nitrogen->Text.Contains(FString::Printf(TEXT("Total ammonia (as NH3) %.2f mg/L"), 0.1 * AquariaUnits::NitrogenToAmmoniaNH3))
		&& Nitrogen->Text.Contains(FString::Printf(TEXT("Nitrite (NO2) %.2f mg/L"), 0.05 * AquariaUnits::NitrogenToNitriteNO2))
		&& Nitrogen->Text.Contains(FString::Printf(TEXT("Nitrate (NO3) %.1f mg/L"), 2.0 * AquariaUnits::NitrogenToNitrateNO3)));
	TestTrue(TEXT("Nitrogen values read as expected"), Nitrogen && Nitrogen->Text.Contains(TEXT("0.12 mg/L")) && Nitrogen->Text.Contains(TEXT("0.16 mg/L")) && Nitrogen->Text.Contains(TEXT("8.9 mg/L")));

	const FAquariaDebugLine* Oxygen = FindLine(Lines, TEXT("Oxygen "));
	const double SaturationPercent = 100.0 * 8.0 / AquariaUnits::OxygenSaturationMgPerL(25.0);
	TestTrue(TEXT("Oxygen line: concentration and saturation"), Oxygen && Oxygen->Text.Contains(FString::Printf(TEXT("Oxygen 8.0 mg/L (%.0f%% of saturation)"), SaturationPercent)));
	TestTrue(TEXT("Clarity is shown separately from chemistry"),
		Oxygen && Oxygen->Text.Contains(FString::Printf(TEXT("Clarity %.0f%% (suspended solids 3.0 mg/L, organics 0.0 mg/L, tint lets 100%% through)"), FAquariaTankSimulator::GetClarityPercent(Tank.Water, Tuning))));

	const FAquariaDebugLine* Filter = FindLine(Lines, TEXT("Filter filter.test_canister"));
	TestTrue(TEXT("Filter line: flow, clogging, bacteria and power"),
		Filter && Filter->Text.Contains(TEXT("flow 350 L/h (50%)")) && Filter->Text.Contains(TEXT("clogging 25%"))
		&& Filter->Text.Contains(TEXT("bacteria 60% mature")) && Filter->Text.Contains(TEXT("10 W")) && !Filter->Text.Contains(TEXT("pump")));
	TestTrue(TEXT("A powered filter is a normal line"), Filter && Filter->Kind == EAquariaDebugLineKind::Normal);

	TestNotNull(TEXT("Fish line: count, shown count and average hunger"), FindLine(Lines, TEXT("Fish 3 (2 shown) | average hunger 40%")));
	TestNotNull(TEXT("Last feeding line"), FindLine(Lines, TEXT("Last feeding 80 mg: 60 mg eaten, 20 mg left over as waste")));

	const FAquariaDebugLine* Error = FindLine(Lines, TEXT("Error: Broken thing."));
	TestTrue(TEXT("Configuration errors are shown as errors"), Error && Error->Kind == EAquariaDebugLineKind::Error);
	const FAquariaDebugLine* Warning = FindLine(Lines, TEXT("Warning: Odd thing."));
	TestTrue(TEXT("Configuration warnings are shown as warnings"), Warning && Warning->Kind == EAquariaDebugLineKind::Warning);
	TestTrue(TEXT("The controls are the last line"), Lines.Last().Kind == EAquariaDebugLineKind::Hint && Lines.Last().Text == AquariaDebugText::GetControlsHelp());

	// A failing, unpowered filter is a warning line that says so.
	FAquariaTankState Unpowered = Tank;
	Unpowered.Filters[0].bPowered = false;
	Unpowered.Filters[0].PumpCondition = 0.5;
	Input.Tank = &Unpowered;
	const TArray<FAquariaDebugLine> UnpoweredLines = AquariaDebugText::BuildLines(Input);
	const FAquariaDebugLine* Off = FindLine(UnpoweredLines, TEXT("Filter filter.test_canister"));
	TestTrue(TEXT("An unpowered filter shows OFF as a warning, with the pump's condition"),
		Off && Off->Kind == EAquariaDebugLineKind::Warning && Off->Text.Contains(TEXT("OFF")) && Off->Text.Contains(TEXT("pump 50%")));

	// No filter at all is an error.
	FAquariaTankState NoFilter = Tank;
	NoFilter.Filters.Reset();
	Input.Tank = &NoFilter;
	const FAquariaDebugLine* Missing = FindLine(AquariaDebugText::BuildLines(Input), TEXT("No filter installed"));
	TestTrue(TEXT("A tank without a filter shows an error line"), Missing && Missing->Kind == EAquariaDebugLineKind::Error);

	// Paused, not running, no controls.
	FAquariaDebugTextInput Idle;
	Idle.bPaused = true;
	Idle.bShowControls = false;
	const TArray<FAquariaDebugLine> IdleLines = AquariaDebugText::BuildLines(Idle);
	TestTrue(TEXT("Without a running tank the title says so, and shows the pause"),
		IdleLines.Num() == 1 && IdleLines[0].Text == TEXT("Aquarium | not running | PAUSED"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaInputBindingsTest, "Aquaria.UI.InputBindings", AquariaTest::Flags)

bool FAquariaInputBindingsTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("Without an outer nothing is created"), FAquariaInputSet::Create(nullptr).IsComplete());

	const TStrongObjectPtr<UAquariaSpeciesDefinition> Outer(NewObject<UAquariaSpeciesDefinition>(GetTransientPackage()));
	const FAquariaInputSet Set = FAquariaInputSet::Create(Outer.Get());
	if (!TestTrue(TEXT("Every action and the mapping context exist"), Set.IsComplete()))
	{
		return false;
	}

	TestTrue(TEXT("Drags are 2D axes"), Set.OrbitDrag->ValueType == EInputActionValueType::Axis2D && Set.PanDrag->ValueType == EInputActionValueType::Axis2D);
	TestTrue(TEXT("WASD is a 2D axis"), Set.PanKeys->ValueType == EInputActionValueType::Axis2D);
	TestTrue(TEXT("Wheel and Q/E are 1D axes"), Set.Zoom->ValueType == EInputActionValueType::Axis1D && Set.OrbitKeys->ValueType == EInputActionValueType::Axis1D);
	TestTrue(TEXT("Commands are buttons"), Set.Feed->ValueType == EInputActionValueType::Boolean && Set.TogglePause->ValueType == EInputActionValueType::Boolean);

	const TArray<FEnhancedActionKeyMapping>& Mappings = Set.Context->GetMappings();
	auto IndexOf = [&Mappings](const UInputAction* Action, const FKey& Key)
	{
		return Mappings.IndexOfByPredicate([Action, &Key](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Action == Action && Mapping.Key == Key; });
	};
	auto Triggers = [&Mappings](int32 Index) -> const TArray<TObjectPtr<UInputTrigger>>& { return Mappings[Index].Triggers; };
	auto Modifiers = [&Mappings](int32 Index) -> const TArray<TObjectPtr<UInputModifier>>& { return Mappings[Index].Modifiers; };
	auto ChordOf = [&](int32 Index) -> const UInputAction*
	{
		for (const TObjectPtr<UInputTrigger>& Trigger : Triggers(Index))
		{
			if (const UInputTriggerChordAction* Chord = Cast<UInputTriggerChordAction>(Trigger))
			{
				return Chord->ChordAction;
			}
		}
		return nullptr;
	};
	auto IsPressedOnly = [&](int32 Index) { return Triggers(Index).Num() == 1 && Triggers(Index)[0]->IsA<UInputTriggerPressed>() && Modifiers(Index).Num() == 0; };
	auto IsPlain = [&](int32 Index) { return Triggers(Index).Num() == 0 && Modifiers(Index).Num() == 0; };

	// Mouse.
	const int32 OrbitHold = IndexOf(Set.OrbitHold, EKeys::RightMouseButton);
	const int32 PanHold = IndexOf(Set.PanHold, EKeys::MiddleMouseButton);
	const int32 OrbitDrag = IndexOf(Set.OrbitDrag, EKeys::Mouse2D);
	const int32 PanDrag = IndexOf(Set.PanDrag, EKeys::Mouse2D);
	const int32 Zoom = IndexOf(Set.Zoom, EKeys::MouseWheelAxis);
	TestTrue(TEXT("Right mouse button holds orbit"), OrbitHold != INDEX_NONE && IsPlain(OrbitHold));
	TestTrue(TEXT("Middle mouse button holds pan"), PanHold != INDEX_NONE && IsPlain(PanHold));
	TestTrue(TEXT("Mouse movement orbits while the right button is held"), OrbitDrag != INDEX_NONE && ChordOf(OrbitDrag) == Set.OrbitHold && Modifiers(OrbitDrag).Num() == 0);
	TestTrue(TEXT("Mouse movement pans while the middle button is held"), PanDrag != INDEX_NONE && ChordOf(PanDrag) == Set.PanHold && Modifiers(PanDrag).Num() == 0);
	// Enhanced Input blocks a chorded mapping only from mappings of the same key that come after it,
	// so the orbit drag must come first for orbit to win when both buttons are held.
	TestTrue(TEXT("With both buttons held, orbit wins (orbit drag is mapped before pan drag)"), OrbitDrag != INDEX_NONE && PanDrag != INDEX_NONE && OrbitDrag < PanDrag);
	TestTrue(TEXT("The wheel zooms"), Zoom != INDEX_NONE && IsPlain(Zoom));

	// Keys.
	auto HasNegate = [&](int32 Index) { return Modifiers(Index).ContainsByPredicate([](const TObjectPtr<UInputModifier>& M) { return M && M->IsA<UInputModifierNegate>(); }); };
	auto HasSwizzleToY = [&](int32 Index)
	{
		return Modifiers(Index).ContainsByPredicate([](const TObjectPtr<UInputModifier>& M)
		{
			const UInputModifierSwizzleAxis* Swizzle = Cast<UInputModifierSwizzleAxis>(M);
			return Swizzle && Swizzle->Order == EInputAxisSwizzle::YXZ;
		});
	};
	const int32 D = IndexOf(Set.PanKeys, EKeys::D);
	const int32 A = IndexOf(Set.PanKeys, EKeys::A);
	const int32 W = IndexOf(Set.PanKeys, EKeys::W);
	const int32 S = IndexOf(Set.PanKeys, EKeys::S);
	TestTrue(TEXT("D pans right (+X)"), D != INDEX_NONE && IsPlain(D));
	TestTrue(TEXT("A pans left (-X)"), A != INDEX_NONE && HasNegate(A) && !HasSwizzleToY(A));
	TestTrue(TEXT("W pans up (+Y)"), W != INDEX_NONE && HasSwizzleToY(W) && !HasNegate(W));
	TestTrue(TEXT("S pans down (-Y)"), S != INDEX_NONE && HasSwizzleToY(S) && HasNegate(S));
	const int32 E = IndexOf(Set.OrbitKeys, EKeys::E);
	const int32 Q = IndexOf(Set.OrbitKeys, EKeys::Q);
	TestTrue(TEXT("E orbits one way, Q the other"), E != INDEX_NONE && IsPlain(E) && Q != INDEX_NONE && HasNegate(Q));

	struct FCommand
	{
		const UInputAction* Action;
		FKey Key;
		const TCHAR* What;
	};
	const FCommand Commands[] = {
		{ Set.Feed, EKeys::F, TEXT("F feeds") },
		{ Set.TogglePause, EKeys::P, TEXT("P pauses") },
		{ Set.TogglePause, EKeys::SpaceBar, TEXT("Space pauses") },
		{ Set.ResetView, EKeys::R, TEXT("R resets the view") },
		{ Set.ToggleOverlay, EKeys::F3, TEXT("F3 toggles the overlay") },
		{ Set.Select, EKeys::LeftMouseButton, TEXT("Left click inspects a fish") },
		{ Set.CyclePanel, EKeys::Tab, TEXT("Tab cycles the panels") },
		{ Set.ToggleUI, EKeys::H, TEXT("H hides the UI") },
		{ Set.QuickSave, EKeys::F5, TEXT("F5 saves") },
		{ Set.QuickLoad, EKeys::F9, TEXT("F9 loads (after a second press)") },
		{ Set.NextTank, EKeys::PageDown, TEXT("Page Down views the next aquarium") },
		{ Set.PreviousTank, EKeys::PageUp, TEXT("Page Up views the previous aquarium") },
		{ Set.ToggleSettings, EKeys::O, TEXT("O opens the settings") },
		{ Set.ToggleHelp, EKeys::F1, TEXT("F1 opens the help") },
		{ Set.NextView, EKeys::C, TEXT("C turns the camera to its next view") },
		{ Set.ToggleDrift, EKeys::V, TEXT("V starts or stops the camera's drift") },
		{ Set.FocusHud, EKeys::Enter, TEXT("Enter gives the keyboard to the HUD's buttons") },
		{ Set.TimeScalePresets[0], EKeys::One, TEXT("1 sets speed 1") },
		{ Set.TimeScalePresets[1], EKeys::Two, TEXT("2 sets speed 2") },
		{ Set.TimeScalePresets[2], EKeys::Three, TEXT("3 sets speed 3") },
		{ Set.TimeScalePresets[3], EKeys::Four, TEXT("4 sets speed 4") },
		{ Set.ToggleBuild, EKeys::B, TEXT("B toggles construction mode") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::TurnLeft), EKeys::LeftBracket, TEXT("[ turns left") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::TurnLeft), EKeys::Comma, TEXT(", turns left") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::TurnRight), EKeys::RightBracket, TEXT("] turns right") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::TurnRight), EKeys::Period, TEXT(". turns right") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Smaller), EKeys::Hyphen, TEXT("- makes smaller") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Smaller), EKeys::Subtract, TEXT("Keypad - makes smaller") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Larger), EKeys::Equals, TEXT("= makes larger") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Larger), EKeys::Add, TEXT("Keypad + makes larger") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::NudgeLeft), EKeys::Left, TEXT("Left arrow nudges left") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::NudgeRight), EKeys::Right, TEXT("Right arrow nudges right") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::NudgeBack), EKeys::Up, TEXT("Up arrow nudges back") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::NudgeFront), EKeys::Down, TEXT("Down arrow nudges forward") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Move), EKeys::M, TEXT("M moves the selected item") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Delete), EKeys::Delete, TEXT("Delete removes it") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Delete), EKeys::BackSpace, TEXT("Backspace removes it") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::Cancel), EKeys::Escape, TEXT("Esc cancels") },
		{ Set.GetBuildCommand(EAquariaBuildCommand::ToggleSnap), EKeys::G, TEXT("G toggles snapping") },
	};
	for (const FCommand& Command : Commands)
	{
		const int32 Index = IndexOf(Command.Action, Command.Key);
		TestTrue(FString::Printf(TEXT("%s, once per press"), Command.What), Index != INDEX_NONE && IsPressedOnly(Index));
	}

	// Undo and redo: Ctrl+Z and Ctrl+Y, once per press of Z or Y while a Ctrl key is held.
	const int32 LeftCtrl = IndexOf(Set.CtrlHold, EKeys::LeftControl);
	const int32 RightCtrl = IndexOf(Set.CtrlHold, EKeys::RightControl);
	TestTrue(TEXT("Either Ctrl key holds the chord"), LeftCtrl != INDEX_NONE && IsPlain(LeftCtrl) && RightCtrl != INDEX_NONE && IsPlain(RightCtrl));
	auto IsPressedWithCtrl = [&](int32 Index)
	{
		return Index != INDEX_NONE && Triggers(Index).Num() == 2 && Triggers(Index).ContainsByPredicate([](const TObjectPtr<UInputTrigger>& T) { return T && T->IsA<UInputTriggerPressed>(); })
			&& ChordOf(Index) == Set.CtrlHold && Modifiers(Index).Num() == 0;
	};
	TestTrue(TEXT("Ctrl+Z undoes"), IsPressedWithCtrl(IndexOf(Set.GetBuildCommand(EAquariaBuildCommand::Undo), EKeys::Z)));
	TestTrue(TEXT("Ctrl+Y redoes"), IsPressedWithCtrl(IndexOf(Set.GetBuildCommand(EAquariaBuildCommand::Redo), EKeys::Y)));
	TestEqual(TEXT("No other mappings exist"), Mappings.Num(), 54);

	// Apart from the two chorded mouse drags, no key does two things.
	TSet<FKey> Keys;
	int32 Repeated = 0;
	for (const FEnhancedActionKeyMapping& Mapping : Mappings)
	{
		if (Mapping.Key != EKeys::Mouse2D)
		{
			bool bAlreadyUsed = false;
			Keys.Add(Mapping.Key, &bAlreadyUsed);
			Repeated += bAlreadyUsed ? 1 : 0;
		}
	}
	TestEqual(TEXT("Each key is bound once"), Repeated, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaMouseAxisConfigTest, "Aquaria.UI.MouseAxesAreUnscaled", AquariaTest::Flags)

bool FAquariaMouseAxisConfigTest::RunTest(const FString& Parameters)
{
	// Enhanced Input turns the legacy axis config into modifiers on mouse mappings (cvar
	// input.GlobalAxisConfigMode, default "mouse only"), and its sensitivity stacks with any
	// modifier of our own. The controller's sensitivities are per mouse unit and the pan moves the
	// scene one view pixel per unit, so the mouse axes must not be scaled, dead-zoned, curved or
	// inverted there. The engine's BaseInput.ini scales them by 0.07; Config/DefaultInput.ini
	// sets 1.
	const UInputSettings* Settings = UInputSettings::GetInputSettings();
	if (!TestNotNull(TEXT("Input settings exist"), Settings))
	{
		return false;
	}
	for (const TCHAR* AxisName : { TEXT("MouseX"), TEXT("MouseY"), TEXT("Mouse2D"), TEXT("MouseWheelAxis") })
	{
		const FName Axis(AxisName);
		const FInputAxisConfigEntry* Entry = Settings->AxisConfig.FindByPredicate([Axis](const FInputAxisConfigEntry& Candidate) { return Candidate.AxisKeyName == Axis; });
		if (!Entry)
		{
			continue; // no entry, no modifier
		}
		const FInputAxisProperties& Properties = Entry->AxisProperties;
		TestEqual(FString::Printf(TEXT("%s sensitivity is 1"), AxisName), Properties.Sensitivity, 1.0f);
		TestEqual(FString::Printf(TEXT("%s has no dead zone"), AxisName), Properties.DeadZone, 0.0f);
		TestEqual(FString::Printf(TEXT("%s has no response curve"), AxisName), Properties.Exponent, 1.0f);
		TestFalse(FString::Printf(TEXT("%s is not inverted"), AxisName), static_cast<bool>(Properties.bInvert));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
