// M3 HUD widget tests: SAquariaHud built from panel views, checked through the texts it shows
// and the requests its clicks make (no viewport is needed; nothing is drawn in headless runs).
// The HUD actor that feeds it from the simulation is tested in AquariaWorldTests
// (Aquaria.World.HudPanelsAndPicking).

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/SAquariaHud.h"
#include "Widgets/Input/SButton.h"

namespace AquariaHudTests
{
	bool AnyContains(const TArray<FString>& Texts, const TCHAR* Fragment)
	{
		return Texts.ContainsByPredicate([Fragment](const FString& Text) { return Text.Contains(Fragment); });
	}

	void CollectLabels(const TSharedRef<SWidget>& Widget, TArray<FString>& Out)
	{
		if (Widget->GetType() == FName(TEXT("STextBlock")))
		{
			Out.Add(StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString());
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				CollectLabels(Children->GetChildAt(Index), Out);
			}
		}
	}

	/** The first button shown whose label is exactly Label, or null. */
	TSharedPtr<SButton> FindButton(const TSharedRef<SWidget>& Widget, const FString& Label)
	{
		if (Widget->GetType() == FName(TEXT("SButton")))
		{
			TArray<FString> Labels;
			CollectLabels(Widget, Labels);
			if (Labels.Contains(Label))
			{
				return StaticCastSharedRef<SButton>(Widget);
			}
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				if (TSharedPtr<SButton> Found = FindButton(Children->GetChildAt(Index), Label))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	/** Everything the requests asked for, in order. */
	struct FRecorder
	{
		TArray<FString> Calls;

		FAquariaHudCallbacks MakeCallbacks()
		{
			FAquariaHudCallbacks Callbacks;
			Callbacks.OpenPanel = [this](EAquariaHudPanel Panel) { Calls.Add(FString::Printf(TEXT("panel %d"), static_cast<int32>(Panel))); };
			Callbacks.Feed = [this]() { Calls.Add(TEXT("feed")); };
			Callbacks.TogglePause = [this]() { Calls.Add(TEXT("pause")); };
			Callbacks.SetSpeed = [this](int32 Index) { Calls.Add(FString::Printf(TEXT("speed %d"), Index)); };
			Callbacks.HideUI = [this]() { Calls.Add(TEXT("hide")); };
			Callbacks.SelectFish = [this](const FGuid& FishId) { Calls.Add(TEXT("fish ") + FishId.ToString()); };
			Callbacks.CleanMedia = [this](const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method)
			{
				Calls.Add(FString::Printf(TEXT("clean %s %s %d"), *FilterId.ToString(), *SlotId.ToString(), static_cast<int32>(Method)));
			};
			Callbacks.ChangeWater = [this](double Fraction) { Calls.Add(FString::Printf(TEXT("water %.2f"), Fraction)); };
			Callbacks.Save = [this]() { Calls.Add(TEXT("save")); };
			Callbacks.Load = [this]() { Calls.Add(TEXT("load")); };
			return Callbacks;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudWidgetTest, "Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions", AquariaTest::Flags)

bool FAquariaHudWidgetTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	if (!TestTrue(TEXT("Slate is running (the editor runs it even without a display)"), FSlateApplication::IsInitialized()))
	{
		return false;
	}

	// A tank with toxic ammonia, a young filter and two fish of a shoaling species.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->SocialGroupMinimum = 6;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0);
	FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model->Spec, FGuid(5, 6, 7, 8));
	FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.2, 0.1);
	Filter.CurrentFlowLph = 650.0;
	Tank.Water.DissolvedOxygenMg = 8.0 * 200.0;
	Tank.Water.AmmoniaMgN = 1.2 / AquariaUnits::NitrogenToAmmoniaNH3 * 200.0;
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), TEXT("species.tetra"), 0.4, 0.2);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 2), TEXT("species.tetra"), 0.4, 0.9);

	FAquariaHudState State;
	State.bHasTank = true;
	State.TankName = FText::FromString(TEXT("Show tank"));
	State.Clock = FText::FromString(TEXT("Day 2, 05:30"));
	State.Speed = FText::FromString(TEXT("1 game min/s"));
	State.SpeedLabels = { FText::FromString(TEXT("1 min/s")), FText::FromString(TEXT("10 min/s")) };
	State.SpeedPreset = 0;
	State.ControlsHint = FText::FromString(TEXT("Keys help"));
	{
		FAquariaWaterViewInput WaterInput;
		WaterInput.Tank = &Tank;
		WaterInput.Tuning = &Tuning;
		WaterInput.Guidance = &Guidance;
		WaterInput.Species = { Tetra.Get() };
		State.Water = AquariaWaterView::Build(WaterInput);
		FAquariaFiltrationViewInput FilterInput;
		FilterInput.Tank = &Tank;
		FilterInput.Tuning = &Tuning;
		FilterInput.Models = { Model.Get() };
		State.Filtration = AquariaFilterView::Build(FilterInput);
		FAquariaFishViewInput FishInput;
		FishInput.Tank = &Tank;
		FishInput.Guidance = &Guidance;
		FishInput.Species = { Tetra.Get() };
		State.FishList = AquariaFishView::BuildList(FishInput);
		State.FishDetail = AquariaFishView::BuildDetail(FishInput, FGuid(1, 0, 0, 2));
	}

	FRecorder Recorder;
	// No minimum time between the two clicks of a confirmation, so the test can confirm at once
	// (the double-click guard is checked below with the default delay).
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	Hud->SetState(State);
	TArray<FString> Texts = Hud->CollectTexts();

	// The status strip and toolbar, with no panel open: the aquarium stays dominant.
	TestTrue(TEXT("The water chip shows the verdict with its symbol"), AnyContains(Texts, TEXT("!!  Water: Danger")));
	TestTrue(TEXT("The filter chip shows the young bacteria as a caution"), AnyContains(Texts, TEXT("!  Filter: Caution")));
	TestTrue(TEXT("The fish chip counts the fish needing care"), AnyContains(Texts, TEXT("Fish 2 · 2 need care")));
	TestTrue(TEXT("The clock and speed are shown"), AnyContains(Texts, TEXT("Day 2, 05:30 · 1 game min/s")));
	TestTrue(TEXT("The toolbar has the panels, feeding, pause, speeds and hide"), AnyContains(Texts, TEXT("Filtration")) && AnyContains(Texts, TEXT("Feed"))
		&& AnyContains(Texts, TEXT("Pause")) && AnyContains(Texts, TEXT("10 min/s")) && AnyContains(Texts, TEXT("Hide UI")));
	TestFalse(TEXT("No panel is open by default"), AnyContains(Texts, TEXT("Readings")));

	// Saving takes one click; loading, which loses everything since the save, takes two.
	const TSharedPtr<SButton> SaveButton = FindButton(Hud, TEXT("Save"));
	if (TestTrue(TEXT("The toolbar has a Save button"), SaveButton.IsValid()))
	{
		SaveButton->SimulateClick();
		TestTrue(TEXT("...which saves at once"), Recorder.Calls.Num() == 1 && Recorder.Calls.Last() == TEXT("save"));
	}
	FAquariaHudAction LoadAction;
	LoadAction.Kind = FAquariaHudAction::EKind::Load;
	LoadAction.bNeedsConfirmation = true;
	const TSharedPtr<SButton> LoadButton = FindButton(Hud, TEXT("Load"));
	if (TestTrue(TEXT("The toolbar has a Load button"), LoadButton.IsValid()))
	{
		LoadButton->SimulateClick();
		TestTrue(TEXT("The first click on Load only asks"), Recorder.Calls.Num() == 1 && Hud->IsArmed(LoadAction));
		TestTrue(TEXT("...and its button asks for confirmation"), AnyContains(Hud->CollectTexts(), TEXT("Confirm: Load")));
		TestTrue(TEXT("The second click loads"), Hud->HandleAction(LoadAction) && Recorder.Calls.Num() == 2 && Recorder.Calls.Last() == TEXT("load"));
	}
	Recorder.Calls.Reset();

	// Refreshes: new values are written into the widgets shown; new structure, highlights or
	// actions rebuild them, so no button keeps an old action or look.
	const int32 ReplacementsAtStart = Hud->GetReplacementCount();
	State.Clock = FText::FromString(TEXT("Day 2, 05:31"));
	Hud->SetState(State);
	TestTrue(TEXT("A new clock time is shown"), AnyContains(Hud->CollectTexts(), TEXT("Day 2, 05:31")));
	TestEqual(TEXT("...by updating the text in place, not rebuilding (hover, tooltips and clicks survive)"), Hud->GetReplacementCount(), ReplacementsAtStart);
	State.SpeedPreset = 1;
	Hud->SetState(State);
	TestTrue(TEXT("A new speed highlight rebuilds the toolbar"), Hud->GetReplacementCount() > ReplacementsAtStart);
	State.SpeedPreset = 0;
	State.Panel = EAquariaHudPanel::Water;
	Hud->SetState(State);
	const TSharedPtr<SButton> WaterButton = FindButton(Hud, TEXT("Water"));
	if (TestTrue(TEXT("The toolbar has a Water button"), WaterButton.IsValid()))
	{
		WaterButton->SimulateClick();
		TestTrue(TEXT("With the water panel open, the Water button closes it (its action follows the state)"), Recorder.Calls.Num() == 1 && Recorder.Calls.Last() == TEXT("panel 0"));
	}
	{
		// A new reading updates the open panel in place.
		FAquariaTankState Changed = Tank;
		Changed.Water.AmmoniaMgN = 1.3 / AquariaUnits::NitrogenToAmmoniaNH3 * 200.0;
		FAquariaWaterViewInput WaterInput;
		WaterInput.Tank = &Changed;
		WaterInput.Tuning = &Tuning;
		WaterInput.Guidance = &Guidance;
		WaterInput.Species = { Tetra.Get() };
		FAquariaHudState Updated = State;
		Updated.Water = AquariaWaterView::Build(WaterInput);
		const int32 ReplacementsBefore = Hud->GetReplacementCount();
		Hud->SetState(Updated);
		TestTrue(TEXT("The new ammonia value is shown"), AnyContains(Hud->CollectTexts(), TEXT("1.30 mg/L")));
		TestEqual(TEXT("...without rebuilding the panel"), Hud->GetReplacementCount(), ReplacementsBefore);
	}
	TestFalse(TEXT("No rebuild waits: no mouse button is held on the widget"), Hud->IsRebuildDeferred());
	Recorder.Calls.Reset();
	State.Panel = EAquariaHudPanel::None;
	Hud->SetState(State);

	// Water panel: verdict, next action, readings with explanations where they matter.
	State.Panel = EAquariaHudPanel::Water;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The water panel opens"), AnyContains(Texts, TEXT("Water quality")) && AnyContains(Texts, TEXT("Readings")));
	TestTrue(TEXT("It leads with the next action"), AnyContains(Texts, TEXT("Next: Change half of the water")));
	TestTrue(TEXT("Ammonia is shown with its value"), AnyContains(Texts, TEXT("Ammonia (NH3)")) && AnyContains(Texts, TEXT("1.20 mg/L")));
	TestTrue(TEXT("The dangerous reading explains itself inline"), AnyContains(Texts, TEXT("still establishing (20% mature)")));
	TestTrue(TEXT("Water changes are offered"), AnyContains(Texts, TEXT("Change 25% of the water")) && AnyContains(Texts, TEXT("Change 50%")));
	TestTrue(TEXT("Clarity is apart, with its note"), AnyContains(Texts, TEXT("Appearance")) && AnyContains(Texts, TEXT("not water quality")));

	// Filtration panel: the card, the media and their actions, the effect on the water.
	State.Panel = EAquariaHudPanel::Filtration;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The filter card shows the model"), AnyContains(Texts, TEXT("Test canister")));
	TestTrue(TEXT("The media can be rinsed or replaced"), AnyContains(Texts, TEXT("Rinse in tank water")) && AnyContains(Texts, TEXT("Replace with new media")));
	TestTrue(TEXT("The effect on the water is explained"), AnyContains(Texts, TEXT("Effect on the water")) && AnyContains(Texts, TEXT("the filter does not")));

	// Destructive actions take two clicks.
	const FGuid SpongeId = State.Filtration.Filters[0].Media[0].SlotId;
	const FAquariaHudAction Replace = FAquariaHudAction::MakeCleanMedia(FGuid(5, 6, 7, 8), SpongeId, EAquariaMediaCleaning::Replace, true);
	TestFalse(TEXT("The first click on Replace only asks"), Hud->HandleAction(Replace));
	TestEqual(TEXT("...and asks nothing of the game yet"), Recorder.Calls.Num(), 0);
	TestTrue(TEXT("Replace is armed"), Hud->IsArmed(Replace));
	TestTrue(TEXT("Its button asks for confirmation"), AnyContains(Hud->CollectTexts(), TEXT("Confirm: Replace with new media?")));
	TestTrue(TEXT("The second click replaces"), Hud->HandleAction(Replace));
	TestTrue(TEXT("...asking the game to replace that medium"), Recorder.Calls.Num() == 1
		&& Recorder.Calls[0] == FString::Printf(TEXT("clean %s %s %d"), *FGuid(5, 6, 7, 8).ToString(), *SpongeId.ToString(), static_cast<int32>(EAquariaMediaCleaning::Replace)));
	TestFalse(TEXT("The button returns to normal"), AnyContains(Hud->CollectTexts(), TEXT("Confirm:")));
	{
		// With the default delay, the second half of a double-click does not confirm.
		FRecorder GuardedRecorder;
		const TSharedRef<SAquariaHud> Guarded = SNew(SAquariaHud, GuardedRecorder.MakeCallbacks());
		Guarded->SetState(State);
		TestFalse(TEXT("Double-click: the first click arms"), Guarded->HandleAction(Replace));
		TestFalse(TEXT("Double-click: the second click, at once, does not replace"), Guarded->HandleAction(Replace));
		TestTrue(TEXT("...the action stays armed for a deliberate second click"), Guarded->IsArmed(Replace) && GuardedRecorder.Calls.Num() == 0);
	}

	TestFalse(TEXT("Arm again"), Hud->HandleAction(Replace));
	TestTrue(TEXT("A gentle rinse needs no confirmation"), Hud->HandleAction(FAquariaHudAction::MakeCleanMedia(FGuid(5, 6, 7, 8), SpongeId, EAquariaMediaCleaning::GentleRinseInTankWater, false)));
	TestFalse(TEXT("...and cancels the pending replace"), Hud->IsArmed(Replace));
	TestTrue(TEXT("A water change goes straight through"), Hud->HandleAction(FAquariaHudAction::MakeChangeWater(0.25)) && Recorder.Calls.Last() == TEXT("water 0.25"));

	// Fish panel: the selected fish first, then the list.
	State.Panel = EAquariaHudPanel::Fish;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The selected fish is shown by name"), AnyContains(Texts, TEXT("Tetra 2")));
	TestTrue(TEXT("Its needs come first"), AnyContains(Texts, TEXT("What it needs")) && AnyContains(Texts, TEXT("This fish is hungry")));
	TestTrue(TEXT("The list shows every fish"), AnyContains(Texts, TEXT("In this tank (2)")) && AnyContains(Texts, TEXT("Tetra 1")));
	TestTrue(TEXT("Health is honestly not simulated"), AnyContains(Texts, TEXT("not simulated yet")));
	FAquariaHudAction Select;
	Select.Kind = FAquariaHudAction::EKind::SelectFish;
	Select.FishId = FGuid(1, 0, 0, 1);
	TestTrue(TEXT("Selecting a fish in the list asks for it"), Hud->HandleAction(Select) && Recorder.Calls.Last() == TEXT("fish ") + FGuid(1, 0, 0, 1).ToString());

	TestTrue(TEXT("Opening a panel is requested"), Hud->HandleAction(FAquariaHudAction::MakeOpenPanel(EAquariaHudPanel::Water)) && Recorder.Calls.Last() == TEXT("panel 1"));

	// Feedback, problems and showcase mode.
	State.Feedback = FText::FromString(TEXT("Changed 25% of the water."));
	State.Problems = { FText::FromString(TEXT("The filter is too small.")) };
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The last action's result is shown"), AnyContains(Texts, TEXT("Changed 25% of the water.")));
	TestTrue(TEXT("Configuration problems are shown as alerts"), AnyContains(Texts, TEXT("!!  The filter is too small.")));
	State.bHidden = true;
	Hud->SetState(State);
	TestEqual(TEXT("Hiding the UI hides every element"), Hud->CollectTexts().Num(), 0);

	// No tank.
	FAquariaHudState Empty;
	Empty.Panel = EAquariaHudPanel::Water;
	Empty.Water = AquariaWaterView::Build(FAquariaWaterViewInput());
	Hud->SetState(Empty);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("Without a tank the strip says so"), AnyContains(Texts, TEXT("No aquarium in view")));
	TestTrue(TEXT("...and the water panel too"), AnyContains(Texts, TEXT("No running aquarium in view.")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
