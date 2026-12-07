// M3 HUD widget tests: SAquariaHud built from panel views, checked through the texts it shows
// and the requests its clicks make (no viewport is needed; nothing is drawn in headless runs).
// The HUD actor that feeds it from the simulation is tested in AquariaWorldTests
// (Aquaria.World.HudPanelsAndPicking).

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaEconomy.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Framework/Application/SlateApplication.h"
#include "Scape/AquariaScapePlacement.h"
#include "UI/AquariaEncyclopediaView.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFinanceView.h"
#include "UI/AquariaObjectivesView.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "UI/AquariaRoomView.h"
#include "UI/AquariaSettingsView.h"
#include "UI/AquariaWearView.h"
#include "UI/SAquariaHud.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SVirtualWindow.h"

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

	/** Every button shown whose label is exactly Label, in the order they are laid out. */
	void FindButtons(const TSharedRef<SWidget>& Widget, const FString& Label, TArray<TSharedRef<SButton>>& Out)
	{
		if (Widget->GetType() == FName(TEXT("SButton")))
		{
			TArray<FString> Labels;
			CollectLabels(Widget, Labels);
			if (Labels.Contains(Label))
			{
				Out.Add(StaticCastSharedRef<SButton>(Widget));
			}
			return;
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				FindButtons(Children->GetChildAt(Index), Label, Out);
			}
		}
	}

	/** The first text shown that is exactly Label, or null. */
	TSharedPtr<STextBlock> FindText(const TSharedRef<SWidget>& Widget, const FString& Label)
	{
		if (Widget->GetType() == FName(TEXT("STextBlock")))
		{
			const TSharedRef<STextBlock> Block = StaticCastSharedRef<STextBlock>(Widget);
			return Block->GetText().ToString() == Label ? Block.ToSharedPtr() : nullptr;
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				if (TSharedPtr<STextBlock> Found = FindText(Children->GetChildAt(Index), Label))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	/** The first text in Widget, or null. */
	TSharedPtr<STextBlock> FirstText(const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetType() == FName(TEXT("STextBlock")))
		{
			return StaticCastSharedRef<STextBlock>(Widget).ToSharedPtr();
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				if (TSharedPtr<STextBlock> Found = FirstText(Children->GetChildAt(Index)))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	/** The text of a widget's tooltip, or null. */
	TSharedPtr<STextBlock> TipText(const TSharedPtr<SWidget>& Widget)
	{
		const TSharedPtr<IToolTip> Tip = Widget.IsValid() ? Widget->GetToolTip() : nullptr;
		return Tip.IsValid() ? FirstText(Tip->AsWidget()) : nullptr;
	}

	/** Whether a border shown is drawn with a brush of this colour. */
	bool AnyBorderTinted(const TSharedRef<SWidget>& Widget, const FLinearColor& Color)
	{
		if (Widget->GetType() == FName(TEXT("SBorder")))
		{
			const FSlateBrush* Brush = StaticCastSharedRef<SBorder>(Widget)->GetBorderImage();
			if (Brush && Brush->TintColor.GetSpecifiedColor().Equals(Color))
			{
				return true;
			}
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				if (AnyBorderTinted(Children->GetChildAt(Index), Color))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Everything the requests asked for, in order. */
	struct FRecorder
	{
		TArray<FString> Calls;
		/** The buttons' sounds asked for (M26), apart from the calls. */
		TArray<EAquariaSynthCue> Sounds;

		FAquariaHudCallbacks MakeCallbacks()
		{
			FAquariaHudCallbacks Callbacks;
			Callbacks.PlaySound = [this](EAquariaSynthCue Cue) { Sounds.Add(Cue); };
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
			Callbacks.ReplaceMedia = [this](const FGuid& FilterId, const FGuid& SlotId, FName MediaId)
			{
				Calls.Add(FString::Printf(TEXT("swap %s %s %s"), *FilterId.ToString(), *SlotId.ToString(), *MediaId.ToString()));
			};
			Callbacks.ChangeWater = [this](double Fraction) { Calls.Add(FString::Printf(TEXT("water %.2f"), Fraction)); };
			Callbacks.Save = [this]() { Calls.Add(TEXT("save")); };
			Callbacks.Load = [this]() { Calls.Add(TEXT("load")); };
			Callbacks.ToggleBuild = [this]() { Calls.Add(TEXT("build")); };
			Callbacks.PlaceItem = [this](FName DefinitionId) { Calls.Add(TEXT("place ") + DefinitionId.ToString()); };
			Callbacks.BuildCommand = [this](EAquariaBuildCommand Command) { Calls.Add(Call(Command)); };
			Callbacks.TrimPlant = [this](const FGuid& ItemId) { Calls.Add(TEXT("trim ") + ItemId.ToString()); };
			Callbacks.TrimAllPlants = [this]() { Calls.Add(TEXT("trim all")); };
			Callbacks.ScrubGlass = [this]() { Calls.Add(TEXT("scrub")); };
			Callbacks.RemoveDeadFish = [this]() { Calls.Add(TEXT("remove dead")); };
			Callbacks.AddBuffer = [this]() { Calls.Add(TEXT("buffer")); };
			Callbacks.SetHeaterSetpoint = [this](const FGuid& HeaterId, double SetpointC) { Calls.Add(FString::Printf(TEXT("setpoint %s %.2f"), *HeaterId.ToString(), SetpointC)); };
			Callbacks.ToggleHeater = [this](const FGuid& HeaterId) { Calls.Add(TEXT("toggle ") + HeaterId.ToString()); };
			Callbacks.ReplaceHeater = [this](const FGuid& HeaterId, FName ModelId) { Calls.Add(FString::Printf(TEXT("heater %s %s"), *HeaterId.ToString(), *ModelId.ToString())); };
			Callbacks.SetLightTimer = [this](const FGuid& LightId, double OnHour, double OffHour) { Calls.Add(FString::Printf(TEXT("timer %s %.2f %.2f"), *LightId.ToString(), OnHour, OffHour)); };
			Callbacks.ToggleLight = [this](const FGuid& LightId) { Calls.Add(TEXT("light ") + LightId.ToString()); };
			Callbacks.ReplaceLight = [this](const FGuid& LightId, FName ModelId) { Calls.Add(FString::Printf(TEXT("swap light %s %s"), *LightId.ToString(), *ModelId.ToString())); };
			Callbacks.SetAirPumpMode = [this](const FGuid& AirPumpId, EAquariaAirPumpMode Mode) { Calls.Add(FString::Printf(TEXT("air %s %d"), *AirPumpId.ToString(), static_cast<int32>(Mode))); };
			Callbacks.ReplaceAirPump = [this](const FGuid& AirPumpId, FName ModelId) { Calls.Add(FString::Printf(TEXT("swap air %s %s"), *AirPumpId.ToString(), *ModelId.ToString())); };
			Callbacks.ReplaceFilter = [this](const FGuid& FilterId, FName ModelId) { Calls.Add(FString::Printf(TEXT("swap filter %s %s"), *FilterId.ToString(), *ModelId.ToString())); };
			Callbacks.MoveFeedingTime = [this](const FGuid& FeederId, int32 Index, double DeltaHours) { Calls.Add(FString::Printf(TEXT("move feeding %s %d %.2f"), *FeederId.ToString(), Index, DeltaHours)); };
			Callbacks.AddFeedingTime = [this](const FGuid& FeederId) { Calls.Add(TEXT("add feeding ") + FeederId.ToString()); };
			Callbacks.RemoveFeedingTime = [this](const FGuid& FeederId, int32 Index) { Calls.Add(FString::Printf(TEXT("remove feeding %s %d"), *FeederId.ToString(), Index)); };
			Callbacks.SetFeederPortion = [this](const FGuid& FeederId, double PortionMg) { Calls.Add(FString::Printf(TEXT("portion %s %.1f"), *FeederId.ToString(), PortionMg)); };
			Callbacks.ToggleFeeder = [this](const FGuid& FeederId) { Calls.Add(TEXT("feeder ") + FeederId.ToString()); };
			Callbacks.RefillFeeder = [this](const FGuid& FeederId) { Calls.Add(TEXT("refill ") + FeederId.ToString()); };
			Callbacks.ReplaceFeeder = [this](const FGuid& FeederId, FName ModelId) { Calls.Add(FString::Printf(TEXT("swap feeder %s %s"), *FeederId.ToString(), *ModelId.ToString())); };
			Callbacks.ServiceEquipment = [this](const FGuid& EquipmentId) { Calls.Add(TEXT("service ") + EquipmentId.ToString()); };
			Callbacks.SelectSpecies = [this](FName SpeciesId) { Calls.Add(TEXT("species ") + SpeciesId.ToString()); };
			Callbacks.SetSpeciesFilter = [this](const FAquariaEncyclopediaFilter& Filter) { Calls.Add(TEXT("filter ") + Filter.GetKey()); };
			Callbacks.BuyFish = [this](FName SpeciesId, int32 Count) { Calls.Add(FString::Printf(TEXT("buy %s %d"), *SpeciesId.ToString(), Count)); };
			Callbacks.RehomeFish = [this](const FGuid& FishId) { Calls.Add(TEXT("rehome ") + FishId.ToString()); };
			Callbacks.InstallEquipment = [this](EAquariaEquipmentKind Kind, FName ModelId) { Calls.Add(FString::Printf(TEXT("install %d %s"), static_cast<int32>(Kind), *ModelId.ToString())); };
			Callbacks.RemoveEquipment = [this](const FGuid& EquipmentId) { Calls.Add(TEXT("remove part ") + EquipmentId.ToString()); };
			Callbacks.ViewTank = [this](const FGuid& TankId) { Calls.Add(TEXT("view tank ") + TankId.ToString()); };
			Callbacks.BuyTank = [this](FName FormatId) { Calls.Add(TEXT("buy tank ") + FormatId.ToString()); };
			Callbacks.ChangeSetting = [this](EAquariaSetting Setting, int32 Direction) { Calls.Add(FString::Printf(TEXT("setting %d %d"), static_cast<int32>(Setting), Direction)); };
			Callbacks.ResetSettings = [this]() { Calls.Add(TEXT("reset settings")); };
			Callbacks.KeepDisplay = [this]() { Calls.Add(TEXT("keep display")); };
			Callbacks.RevertDisplay = [this]() { Calls.Add(TEXT("revert display")); };
			Callbacks.OpenGuide = [this]() { Calls.Add(TEXT("open guide")); };
			return Callbacks;
		}

		static FString Call(EAquariaBuildCommand Command)
		{
			return FString::Printf(TEXT("command %d"), static_cast<int32>(Command));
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

	// A tank with toxic ammonia, a young filter (grown for its fish, M33, but catching up) and two fish of a shoaling species.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->SocialGroupMinimum = 6;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model->Spec, FGuid(5, 6, 7, 8));
	FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.2, 0.1);
	Filter.CurrentFlowLph = 650.0;
	Tank.Water.DissolvedOxygenMg = 8.0 * 200.0;
	Tank.Water.AmmoniaMgN = 1.2 / AquariaUnits::NitrogenToAmmoniaNH3 * 200.0;
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), TEXT("species.tetra"), 0.4, 0.2);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 2), TEXT("species.tetra"), 0.4, 0.9);

	const AquariaTest::FTestMedia Media;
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
		FilterInput.MediaCatalog = Media.Catalog.Get();
		State.Filtration = AquariaFilterView::Build(FilterInput);
	}
	FAquariaFishViewInput FishInput;
	FishInput.Tank = &Tank;
	FishInput.Tuning = &Tuning;
	FishInput.Guidance = &Guidance;
	FishInput.Species = { Tetra.Get() };
	auto BuildFishState = [&State, &FishInput](const FGuid& Selected)
	{
		State.FishList = AquariaFishView::BuildList(FishInput);
		State.FishDetail = AquariaFishView::BuildDetail(FishInput, Selected);
		State.FishSummary = AquariaFishView::BuildSummary(FishInput);
		State.FishCompatibility = AquariaFishView::BuildCompatibility(FishInput);
	};
	BuildFishState(FGuid(1, 0, 0, 2));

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
	TestTrue(TEXT("The dangerous reading explains itself inline"), AnyContains(Texts, TEXT("ammonia-converting bacteria have grown, but are catching up with more waste than they had")));
	TestTrue(TEXT("Water changes are offered"), AnyContains(Texts, TEXT("Change 25% of the water")) && AnyContains(Texts, TEXT("Change 50%")));
	TestTrue(TEXT("...and buffer, with the KH reading"), AnyContains(Texts, TEXT("Add buffer")) && AnyContains(Texts, TEXT("dKH")));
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
	TestTrue(TEXT("The sponge can be swapped for floss"), AnyContains(Hud->CollectTexts(), TEXT("Swap for: floss")));
	const FAquariaHudAction Swap = FAquariaHudAction::MakeReplaceMedia(FGuid(5, 6, 7, 8), SpongeId, TEXT("media.floss"), true);
	TestFalse(TEXT("Swapping a medium with bacteria asks first"), Hud->HandleAction(Swap));
	TestTrue(TEXT("...and the second click asks the game to swap it"), Hud->HandleAction(Swap)
		&& Recorder.Calls.Last() == FString::Printf(TEXT("swap %s %s media.floss"), *FGuid(5, 6, 7, 8).ToString(), *SpongeId.ToString()));

	// Filter types (M14): the card says how the filter stirs the surface and what drives it, and
	// offers other filters in its place; one that does not fit is greyed out with the reason.
	{
		FAquariaFilterView& Card = State.Filtration.Filters[0];
		Card.Drive = FText::FromString(TEXT("Air lift: 150 L/h of air from the air pump lifts 225 L/h of water (up to 300 L/h)."));
		Card.Surface = FText::FromString(TEXT("Stirs the surface gently."));
		FAquariaFilterSwapView Fits;
		Fits.ModelId = TEXT("filter.hang_on_back");
		Fits.Label = FText::FromString(TEXT("Swap for: Hang-on-back filter"));
		Fits.Consequence = FText::FromString(TEXT("Hang-on-back filter: 600 L/h, 7 W."));
		FAquariaFilterSwapView TooBig;
		TooBig.ModelId = TEXT("filter.big");
		TooBig.Label = FText::FromString(TEXT("Swap for: Big filter"));
		TooBig.Consequence = FText::FromString(TEXT("Big filter does not fit this tank."));
		TooBig.bFits = false;
		Card.Swaps = { Fits, TooBig };
	}
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The filter card shows its drive and its surface"), AnyContains(Texts, TEXT("Air lift: 150 L/h of air")) && AnyContains(Texts, TEXT("Stirs the surface gently.")));
	TestTrue(TEXT("...and the other filters"), AnyContains(Texts, TEXT("Other filters")) && AnyContains(Texts, TEXT("Swap for: Hang-on-back filter")));
	const TSharedPtr<SButton> HangOnBackButton = FindButton(Hud, TEXT("Swap for: Hang-on-back filter"));
	const TSharedPtr<SButton> BigButton = FindButton(Hud, TEXT("Swap for: Big filter"));
	TestTrue(TEXT("A filter that fits can be chosen; one that does not is greyed out"), HangOnBackButton.IsValid() && HangOnBackButton->IsEnabled() && BigButton.IsValid() && !BigButton->IsEnabled());
	const FAquariaHudAction SwapFilter = FAquariaHudAction::MakeReplaceFilter(FGuid(5, 6, 7, 8), TEXT("filter.hang_on_back"), true);
	const int32 CallsBeforeFilterSwap = Recorder.Calls.Num();
	TestFalse(TEXT("Swapping the filter asks first (every medium goes)"), Hud->HandleAction(SwapFilter));
	TestTrue(TEXT("...asking nothing of the game yet"), Recorder.Calls.Num() == CallsBeforeFilterSwap && Hud->IsArmed(SwapFilter));
	TestTrue(TEXT("...and the second click asks the game for that model"), Hud->HandleAction(SwapFilter)
		&& Recorder.Calls.Last() == FString::Printf(TEXT("swap filter %s filter.hang_on_back"), *FGuid(5, 6, 7, 8).ToString()));

	TestTrue(TEXT("A water change goes straight through"), Hud->HandleAction(FAquariaHudAction::MakeChangeWater(0.25)) && Recorder.Calls.Last() == TEXT("water 0.25"));
	TestTrue(TEXT("So does a buffer dose"), Hud->HandleAction(FAquariaHudAction::MakeAddBuffer()) && Recorder.Calls.Last() == TEXT("buffer"));

	// Fish panel: the selected fish first, then the list.
	State.Panel = EAquariaHudPanel::Fish;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The selected fish is shown by name"), AnyContains(Texts, TEXT("Tetra 2")));
	TestTrue(TEXT("Its needs come first"), AnyContains(Texts, TEXT("What it needs")) && AnyContains(Texts, TEXT("This fish is hungry")));
	TestTrue(TEXT("The list shows every fish"), AnyContains(Texts, TEXT("In this tank (2)")) && AnyContains(Texts, TEXT("Tetra 1")));
	TestTrue(TEXT("Its condition is shown: health, stress and what stresses it"), AnyContains(Texts, TEXT("Condition")) && AnyContains(Texts, TEXT("Health"))
		&& AnyContains(Texts, TEXT("Stress: Ammonia")));
	TestTrue(TEXT("How health works is said, as simplified rules"), AnyContains(Texts, TEXT("Simplified gameplay rules")));
	TestTrue(TEXT("The tank mates' compatibility is shown"), AnyContains(Texts, TEXT("Tank mates")) && AnyContains(Texts, TEXT("Tetra 2 of 6")));
	TestFalse(TEXT("No dead-fish button while no fish has died"), FindButton(Hud, TEXT("Remove dead fish")).IsValid());

	// A fish dies: the chip and the panel say so and offer to take it out.
	{
		FAquariaDeadFish& Dead = Tank.DeadFish.AddDefaulted_GetRef();
		Dead.FishId = FGuid(1, 0, 0, 9);
		Dead.SpeciesId = TEXT("species.tetra");
		Dead.BodyMassG = 0.4;
		Dead.RemainingMg = 50.0;
		Dead.Cause = EAquariaStressor::Ammonia;
		BuildFishState(FGuid(1, 0, 0, 9));
		Hud->SetState(State);
		Texts = Hud->CollectTexts();
		TestTrue(TEXT("The fish chip counts the dead fish"), AnyContains(Texts, TEXT("Fish 2 · 1 dead")));
		TestTrue(TEXT("The panel says to take it out"), AnyContains(Texts, TEXT("A dead fish is in the tank")) && FindButton(Hud, TEXT("Remove dead fish")).IsValid());
		TestTrue(TEXT("The list counts it apart and names it"), AnyContains(Texts, TEXT("In this tank (2, 1 dead)")) && AnyContains(Texts, TEXT("Tetra 1 (dead)")));
		TestTrue(TEXT("The selected dead fish says what killed it"), AnyContains(Texts, TEXT("of ammonia poisoning")) && AnyContains(Texts, TEXT("What to do")));
		TestTrue(TEXT("Removing the dead fish asks for it"), Hud->HandleAction(FAquariaHudAction::MakeRemoveDeadFish()) && Recorder.Calls.Last() == TEXT("remove dead"));
		TestFalse(TEXT("A dead fish has no Rehome button"), FindButton(Hud, TEXT("Rehome")).IsValid());
		Tank.DeadFish.Reset();
		BuildFishState(FGuid(1, 0, 0, 2));
		Hud->SetState(State);
		Texts = Hud->CollectTexts();
	}
	// Rehoming a living fish (M21) cannot be undone: it asks for confirmation first.
	{
		const TSharedPtr<SButton> Rehome = FindButton(Hud, TEXT("Rehome"));
		TestTrue(TEXT("The selected living fish has a Rehome button"), Rehome.IsValid() && Rehome->IsEnabled());
		Recorder.Calls.Reset();
		const FAquariaHudAction Action = FAquariaHudAction::MakeRehomeFish(FGuid(1, 0, 0, 2));
		TestTrue(TEXT("Its first click only arms it"), !Hud->HandleAction(Action) && Recorder.Calls.IsEmpty() && FindButton(Hud, TEXT("Confirm: Rehome?")).IsValid());
		TestTrue(TEXT("...the second rehomes that fish"), Hud->HandleAction(Action) && Recorder.Calls.Num() == 1 && Recorder.Calls.Last() == TEXT("rehome ") + FGuid(1, 0, 0, 2).ToString());
		TestNotEqual(TEXT("Buying differs by count in its key"), FAquariaHudAction::MakeBuyFish(TEXT("species.tetra"), 1, false).GetKey(), FAquariaHudAction::MakeBuyFish(TEXT("species.tetra"), 4, false).GetKey());
		// After the review: a sick fish's Rehome is shown disabled, saying why.
		FAquariaFishState* Selected = Tank.Fish.FindByPredicate([](const FAquariaFishState& Fish) { return Fish.FishId == FGuid(1, 0, 0, 2); });
		if (TestNotNull(TEXT("The selected fish"), Selected))
		{
			const double Health = Selected->Health;
			Selected->Health = 0.5;
			BuildFishState(FGuid(1, 0, 0, 2));
			Hud->SetState(State);
			const TSharedPtr<SButton> Weak = FindButton(Hud, TEXT("Rehome"));
			TestTrue(TEXT("A sick fish's Rehome is disabled"), Weak.IsValid() && !Weak->IsEnabled());
			Selected->Health = Health;
			BuildFishState(FGuid(1, 0, 0, 2));
			Hud->SetState(State);
			Texts = Hud->CollectTexts();
		}
	}
	FAquariaHudAction Select;
	Select.Kind = FAquariaHudAction::EKind::SelectFish;
	Select.FishId = FGuid(1, 0, 0, 1);
	TestTrue(TEXT("Selecting a fish in the list asks for it"), Hud->HandleAction(Select) && Recorder.Calls.Last() == TEXT("fish ") + FGuid(1, 0, 0, 1).ToString());

	TestTrue(TEXT("Opening a panel is requested"), Hud->HandleAction(FAquariaHudAction::MakeOpenPanel(EAquariaHudPanel::Water)) && Recorder.Calls.Last() == TEXT("panel 1"));

	// Plants panel: a chip, the light, each plant with its trim button, and trim all.
	{
		FAquariaPlantsView& Plants = State.Plants;
		Plants.bHasTank = true;
		Plants.Light = FText::FromString(TEXT("Light on until 20:00"));
		Plants.bLightOn = true;
		Plants.Band = EAquariaWaterBand::Caution;
		Plants.Summary = FText::FromString(TEXT("2 plants · 1 overgrown: trim them"));
		Plants.bCanTrimAny = true;
		FAquariaPlantEntryView Young;
		Young.ItemId = FGuid(9, 0, 0, 1);
		Young.Name = FText::FromString(TEXT("Java fern 1"));
		Young.Size = FText::FromString(TEXT("50% grown"));
		Young.Status = FText::FromString(TEXT("Growing"));
		Young.Band = EAquariaWaterBand::Safe;
		Young.Detail = FText::FromString(TEXT("Growing as fast as it can at this size."));
		FAquariaPlantEntryView Over = Young;
		Over.ItemId = FGuid(9, 0, 0, 2);
		Over.Name = FText::FromString(TEXT("Vallisneria 1"));
		Over.Size = FText::FromString(TEXT("130% of full size"));
		Over.Status = FText::FromString(TEXT("Overgrown: shedding leaves"));
		Over.Band = EAquariaWaterBand::Caution;
		Over.bCanTrim = true;
		Plants.Plants = { Young, Over };
		Plants.Effects = { FText::FromString(TEXT("At night they only breathe, using a little oxygen.")) };
	}
	State.Panel = EAquariaHudPanel::Plants;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The strip has a plants chip and the light"), AnyContains(Texts, TEXT("Plants 2")) && AnyContains(Texts, TEXT("Light on until 20:00")));
	TestTrue(TEXT("The plants panel lists each plant with its size and status"), AnyContains(Texts, TEXT("Java fern 1")) && AnyContains(Texts, TEXT("130% of full size"))
		&& AnyContains(Texts, TEXT("Overgrown: shedding leaves")) && AnyContains(Texts, TEXT("At night they only breathe")));
	TestTrue(TEXT("The toolbar has a plants button"), FindButton(Hud, TEXT("Plants")).IsValid());
	const TSharedPtr<SButton> TrimAll = FindButton(Hud, TEXT("Trim all"));
	TestTrue(TEXT("Trim all is offered while a plant can be trimmed"), TrimAll.IsValid() && TrimAll->IsEnabled());
	TestTrue(TEXT("Trimming a plant asks for that plant"), Hud->HandleAction(FAquariaHudAction::MakeTrimPlant(FGuid(9, 0, 0, 2))) && Recorder.Calls.Last() == TEXT("trim ") + FGuid(9, 0, 0, 2).ToString());
	TestTrue(TEXT("Trim all asks for every plant"), Hud->HandleAction(FAquariaHudAction::MakeTrimAllPlants()) && Recorder.Calls.Last() == TEXT("trim all"));
	State.Plants.bCanTrimAny = false;
	Hud->SetState(State);
	TestFalse(TEXT("With nothing to trim, Trim all is greyed out"), FindButton(Hud, TEXT("Trim all"))->IsEnabled());

	// Algae panel: no chip while all is well; the readings, drivers and the scrub button.
	{
		FAquariaAlgaeView& Algae = State.Algae;
		Algae.bHasTank = true;
		Algae.Band = EAquariaWaterBand::Safe;
		Algae.Summary = FText::FromString(TEXT("A light algae film on the glass"));
		Algae.Glass = { FText::FromString(TEXT("Glass")), FText::FromString(TEXT("12% coated")), EAquariaWaterBand::Safe, FText::FromString(TEXT("A light algae film on the glass; it is normal in a lit tank.")) };
		Algae.Water = { FText::FromString(TEXT("Floating algae")), FText::FromString(TEXT("None to see")), EAquariaWaterBand::Safe, FText::FromString(TEXT("Floating algae die off faster than they multiply here.")) };
		Algae.Growth = { FText::FromString(TEXT("Algae growth")), FText::FromString(TEXT("Steady")), EAquariaWaterBand::Safe, FText::FromString(TEXT("A thin film on the glass doubles in about 6 days.")) };
		Algae.Drivers = { FText::FromString(TEXT("Light: on 10 hours a day.")) };
		Algae.Notes = { FText::FromString(TEXT("Floating algae are too fine for filter sponges.")) };
		Algae.bCanScrub = true;
	}
	State.Panel = EAquariaHudPanel::Algae;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestFalse(TEXT("Algae have no chip while they need no attention"), AnyContains(Texts, TEXT("  Algae")));
	TestTrue(TEXT("The algae panel shows the glass, the water, the growth and what drives it"), AnyContains(Texts, TEXT("12% coated")) && AnyContains(Texts, TEXT("None to see"))
		&& AnyContains(Texts, TEXT("doubles in about 6 days")) && AnyContains(Texts, TEXT("on 10 hours a day")) && AnyContains(Texts, TEXT("too fine for filter sponges")));
	TestTrue(TEXT("The toolbar has an algae button"), FindButton(Hud, TEXT("Algae")).IsValid());
	const TSharedPtr<SButton> Scrub = FindButton(Hud, TEXT("Scrub glass"));
	TestTrue(TEXT("Scrub glass is offered while there is a film"), Scrub.IsValid() && Scrub->IsEnabled());
	TestTrue(TEXT("Scrubbing asks for it"), Hud->HandleAction(FAquariaHudAction::MakeScrubGlass()) && Recorder.Calls.Last() == TEXT("scrub"));
	State.Algae.Band = EAquariaWaterBand::Caution;
	State.Algae.Summary = FText::FromString(TEXT("Algae building up on the glass"));
	State.Algae.Advice = FText::FromString(TEXT("Scrub the glass."));
	State.Algae.bCanScrub = false;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("While algae need attention the strip shows an algae chip"), AnyContains(Texts, TEXT("Algae")) && Texts.ContainsByPredicate([](const FString& T) { return T.EndsWith(TEXT("  Algae")); }));
	TestTrue(TEXT("...and the panel its advice"), AnyContains(Texts, TEXT("Scrub the glass.")));
	TestFalse(TEXT("With clean glass, Scrub glass is greyed out"), FindButton(Hud, TEXT("Scrub glass"))->IsEnabled());
	State.Algae = FAquariaAlgaeView();

	// Equipment panel: no chip while the heater needs no attention; its setting, switch and swaps.
	const FGuid HeaterId(7, 7, 7, 7);
	{
		FAquariaEquipmentView& Equipment = State.Equipment;
		Equipment.bHasTank = true;
		Equipment.Band = EAquariaWaterBand::Safe;
		Equipment.Room = FText::FromString(TEXT("Room: 20.5 °C now, 19 °C to 23 °C over the day (coldest around 04:00)."));
		Equipment.Water = FText::FromString(TEXT("Water: 25.0 °C. It follows the heater and the room slowly."));
		Equipment.Need = FText::FromString(TEXT("Holding 25 °C takes about 54 W on average."));
		FAquariaHeaterView Heater;
		Heater.HeaterId = HeaterId;
		Heater.Title = FText::FromString(TEXT("Compact heater, 200 W"));
		Heater.Band = EAquariaWaterBand::Safe;
		Heater.Status = FText::FromString(TEXT("Resting: it heats again when the water falls below 24.8 °C."));
		Heater.Setpoint = FText::FromString(TEXT("Set to 25 °C (dial 18 to 32 °C)."));
		Heater.SetpointC = 25.0;
		Heater.bCanRaise = true;
		Heater.bCanLower = false;
		Heater.bPowered = true;
		Heater.Power = FText::FromString(TEXT("200 W · 1.42 kWh used"));
		Heater.Notes = FText::FromString(TEXT("Leave room around it."));
		FAquariaHeaterSwapView Fits;
		Fits.ModelId = TEXT("heater.compact_300w");
		Fits.Label = FText::FromString(TEXT("Swap for: Compact heater, 300 W"));
		Fits.Consequence = FText::FromString(TEXT("300 W: enough here."));
		FAquariaHeaterSwapView TooLong;
		TooLong.ModelId = TEXT("heater.long");
		TooLong.Label = FText::FromString(TEXT("Swap for: Long heater"));
		TooLong.Consequence = FText::FromString(TEXT("Too long for this tank."));
		TooLong.bFits = false;
		Heater.Swaps = { Fits, TooLong };
		Equipment.Heaters = { Heater };
	}
	State.Panel = EAquariaHudPanel::Equipment;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestFalse(TEXT("The heater has no chip while it needs no attention"), Texts.ContainsByPredicate([](const FString& T) { return T.EndsWith(TEXT("  Heater")); }));
	TestTrue(TEXT("The equipment panel shows the room, the water, the heater and what keeping warm takes"), AnyContains(Texts, TEXT("coldest around 04:00")) && AnyContains(Texts, TEXT("Water: 25.0 °C"))
		&& AnyContains(Texts, TEXT("Compact heater, 200 W")) && AnyContains(Texts, TEXT("Set to 25 °C (dial 18 to 32 °C).")) && AnyContains(Texts, TEXT("200 W · 1.42 kWh used"))
		&& AnyContains(Texts, TEXT("Holding 25 °C takes about 54 W")) && AnyContains(Texts, TEXT("Leave room around it.")) && AnyContains(Texts, TEXT("Other heaters")));
	TestTrue(TEXT("The toolbar has an equipment button"), FindButton(Hud, TEXT("Equipment")).IsValid());
	const TSharedPtr<SButton> TurnUp = FindButton(Hud, TEXT("Turn up to 25.5 °C"));
	const TSharedPtr<SButton> TurnDown = FindButton(Hud, TEXT("Turn down to 24.5 °C"));
	TestTrue(TEXT("Turning up is offered; turning down is greyed out at the dial's end"), TurnUp.IsValid() && TurnUp->IsEnabled() && TurnDown.IsValid() && !TurnDown->IsEnabled());
	TestTrue(TEXT("Turning it up asks the game for the new setting"), Hud->HandleAction(FAquariaHudAction::MakeSetHeaterSetpoint(HeaterId, 25.5))
		&& Recorder.Calls.Last() == FString::Printf(TEXT("setpoint %s 25.50"), *HeaterId.ToString()));
	const FAquariaHudAction SwitchOff = FAquariaHudAction::MakeToggleHeater(HeaterId, true);
	TestTrue(TEXT("A heater that is on offers Switch off"), FindButton(Hud, TEXT("Switch off")).IsValid());
	TestFalse(TEXT("Switching it off asks first"), Hud->HandleAction(SwitchOff));
	TestTrue(TEXT("...and the second click switches it"), Hud->HandleAction(SwitchOff) && Recorder.Calls.Last() == TEXT("toggle ") + HeaterId.ToString());
	const TSharedPtr<SButton> SwapFits = FindButton(Hud, TEXT("Swap for: Compact heater, 300 W"));
	const TSharedPtr<SButton> SwapTooLong = FindButton(Hud, TEXT("Swap for: Long heater"));
	TestTrue(TEXT("A heater that fits can be swapped in; one that does not is greyed out"), SwapFits.IsValid() && SwapFits->IsEnabled() && SwapTooLong.IsValid() && !SwapTooLong->IsEnabled());
	TestTrue(TEXT("A swap asks the game for that model"), Hud->HandleAction(FAquariaHudAction::MakeReplaceHeater(HeaterId, TEXT("heater.compact_300w")))
		&& Recorder.Calls.Last() == FString::Printf(TEXT("heater %s heater.compact_300w"), *HeaterId.ToString()));
	// Prices (M18): a swap the funds do not cover is greyed out, its label and tooltip as the view words them.
	State.Equipment.Heaters[0].Swaps[0].Price = AquariaPriceView::Make(50.0, nullptr);
	State.Equipment.Heaters[0].Swaps[0].Price.bAffordable = false;
	State.Equipment.Heaters[0].Swaps[0].Label = FText::FromString(TEXT("Swap for: Compact heater, 300 W (50 coins)"));
	Hud->SetState(State);
	{
		const TSharedPtr<SButton> Dear = FindButton(Hud, TEXT("Swap for: Compact heater, 300 W (50 coins)"));
		TestTrue(TEXT("A swap the funds do not cover is greyed out, with its price"), Dear.IsValid() && !Dear->IsEnabled());
	}
	State.Equipment.Heaters[0].Swaps[0].Price.bAffordable = true;
	Hud->SetState(State);
	{
		const TSharedPtr<SButton> Paid = FindButton(Hud, TEXT("Swap for: Compact heater, 300 W (50 coins)"));
		TestTrue(TEXT("...and offered once they do"), Paid.IsValid() && Paid->IsEnabled());
	}
	// Unlocks (M20): a locked swap is greyed out, however affordable, with what unlocks it in its tooltip.
	State.Equipment.Heaters[0].Swaps[0].bLocked = true;
	State.Equipment.Heaters[0].Swaps[0].Label = FText::FromString(TEXT("Swap for: Compact heater, 300 W (50 coins) (locked)"));
	State.Equipment.Heaters[0].Swaps[0].Consequence = FText::FromString(TEXT("Unlocks at reputation 30 (your best so far: 20).\nHeats faster."));
	Hud->SetState(State);
	{
		const TSharedPtr<SButton> Locked = FindButton(Hud, TEXT("Swap for: Compact heater, 300 W (50 coins) (locked)"));
		TestTrue(TEXT("A locked swap is greyed out"), Locked.IsValid() && !Locked->IsEnabled());
		TestTrue(TEXT("...its tooltip saying what unlocks it"), Locked.IsValid() && Locked->GetToolTip().IsValid()
			&& AnyContains(Hud->CollectTexts(), TEXT("(locked)")));
	}
	State.Equipment.Heaters[0].Swaps[0].bLocked = false;
	State.Equipment.Heaters[0].Swaps[0].Label = FText::FromString(TEXT("Swap for: Compact heater, 300 W (50 coins)"));
	Hud->SetState(State);
	State.Equipment.Heaters[0].bPowered = false;
	State.Equipment.Band = EAquariaWaterBand::Caution;
	State.Equipment.Warnings = { FText::FromString(TEXT("Compact heater, 200 W is switched off: the water drifts toward the room.")) };
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("While the heater needs attention the strip shows an equipment chip"), Texts.ContainsByPredicate([](const FString& T) { return T.EndsWith(TEXT("  Equipment")); }));
	TestTrue(TEXT("...and the panel its warning"), AnyContains(Texts, TEXT("is switched off: the water drifts toward the room.")));
	TestTrue(TEXT("A heater that is off offers Switch on instead"), FindButton(Hud, TEXT("Switch on")).IsValid() && !FindButton(Hud, TEXT("Switch off")).IsValid());
	TestTrue(TEXT("Switching it on needs no confirmation"), Hud->HandleAction(FAquariaHudAction::MakeToggleHeater(HeaterId, false)) && Recorder.Calls.Last() == TEXT("toggle ") + HeaterId.ToString());
	State.Equipment.Heaters.Reset();
	State.Equipment.Empty = FText::FromString(TEXT("No heater installed: the water follows the room."));
	Hud->SetState(State);
	TestTrue(TEXT("Without a heater the panel says so"), AnyContains(Hud->CollectTexts(), TEXT("No heater installed")));
	State.Equipment = FAquariaEquipmentView();

	// Equipment panel, light and air pump cards (M13): the timer steps, the switch, the mode buttons and the swaps.
	const FGuid LightId(8, 8, 8, 8);
	const FGuid PumpId(9, 9, 9, 9);
	{
		FAquariaEquipmentView& Equipment = State.Equipment;
		Equipment.bHasTank = true;
		Equipment.Band = EAquariaWaterBand::Safe;
		Equipment.LightDay = FText::FromString(TEXT("Lights: on 10 hours a day (10:00 to 20:00)."));
		FAquariaLightView Light;
		Light.LightId = LightId;
		Light.ModelId = TEXT("light.led_bar_planted");
		Light.Title = FText::FromString(TEXT("Planted LED bar"));
		Light.Band = EAquariaWaterBand::Safe;
		Light.Status = FText::FromString(TEXT("Lit until 20:00."));
		Light.Timer = FText::FromString(TEXT("Timer: on at 10:00, off at 20:00 (10 hours a day)."));
		Light.OnHour = 10.0;
		Light.OffHour = 11.0;
		Light.bPowered = true;
		Light.Brightness = FText::FromString(TEXT("Brightness 1.0."));
		Light.Power = FText::FromString(TEXT("20 W · 0.40 kWh used"));
		FAquariaEquipmentSwapView Brighter;
		Brighter.ModelId = TEXT("light.led_bar_high");
		Brighter.Label = FText::FromString(TEXT("Swap for: High-output LED bar"));
		Brighter.Consequence = FText::FromString(TEXT("Brighter: faster plants and algae."));
		Light.Swaps = { Brighter };
		Equipment.Lights = { Light };
		FAquariaAirPumpView Pump;
		Pump.AirPumpId = PumpId;
		Pump.ModelId = TEXT("air_pump.medium");
		Pump.Title = FText::FromString(TEXT("Medium air pump"));
		Pump.Band = EAquariaWaterBand::Safe;
		Pump.Status = FText::FromString(TEXT("Resting until the lights go off."));
		Pump.Mode = EAquariaAirPumpMode::LightsOff;
		Pump.ModeText = FText::FromString(TEXT("Runs at night, while the lights are off."));
		Pump.Effect = FText::FromString(TEXT("While it runs the surface trades gas about 75% faster."));
		Pump.Power = FText::FromString(TEXT("4 W · 0.05 kWh used"));
		FAquariaEquipmentSwapView Small;
		Small.ModelId = TEXT("air_pump.small");
		Small.Label = FText::FromString(TEXT("Swap for: Small air pump"));
		Small.Consequence = FText::FromString(TEXT("Too small for this tank."));
		Small.bFits = false;
		Pump.Swaps = { Small };
		Equipment.AirPumps = { Pump };
	}
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The equipment panel shows the light's day, its card and the air pump's card"), AnyContains(Texts, TEXT("Lights: on 10 hours a day")) && AnyContains(Texts, TEXT("Planted LED bar"))
		&& AnyContains(Texts, TEXT("Timer: on at 10:00, off at 20:00")) && AnyContains(Texts, TEXT("Other lights")) && AnyContains(Texts, TEXT("Medium air pump"))
		&& AnyContains(Texts, TEXT("Runs at night, while the lights are off.")) && AnyContains(Texts, TEXT("about 75% faster")) && AnyContains(Texts, TEXT("Other air pumps")));
	const TSharedPtr<SButton> OnEarlier = FindButton(Hud, TEXT("On at 09:00"));
	const TSharedPtr<SButton> OnLater = FindButton(Hud, TEXT("On at 11:00"));
	const TSharedPtr<SButton> OffEarlier = FindButton(Hud, TEXT("Off at 10:00"));
	const TSharedPtr<SButton> OffLater = FindButton(Hud, TEXT("Off at 12:00"));
	TestTrue(TEXT("The timer offers an hour either way at both ends; a step that would leave the light never on is greyed out"),
		OnEarlier.IsValid() && OnEarlier->IsEnabled() && OnLater.IsValid() && !OnLater->IsEnabled() && OffEarlier.IsValid() && !OffEarlier->IsEnabled() && OffLater.IsValid() && OffLater->IsEnabled());
	TestTrue(TEXT("A timer step asks the game for the new hours"), Hud->HandleAction(FAquariaHudAction::MakeSetLightTimer(LightId, 9.0, 11.0))
		&& Recorder.Calls.Last() == FString::Printf(TEXT("timer %s 9.00 11.00"), *LightId.ToString()));
	const FAquariaHudAction LightOff = FAquariaHudAction::MakeToggleLight(LightId, true);
	TestTrue(TEXT("A light that is on offers Switch off"), FindButton(Hud, TEXT("Switch off")).IsValid());
	TestFalse(TEXT("Switching the light off asks first"), Hud->HandleAction(LightOff));
	TestTrue(TEXT("...and the second click switches it"), Hud->HandleAction(LightOff) && Recorder.Calls.Last() == TEXT("light ") + LightId.ToString());
	TestTrue(TEXT("Switching a light on needs no confirmation"), Hud->HandleAction(FAquariaHudAction::MakeToggleLight(LightId, false)) && Recorder.Calls.Last() == TEXT("light ") + LightId.ToString());
	const TSharedPtr<SButton> SwapLight = FindButton(Hud, TEXT("Swap for: High-output LED bar"));
	TestTrue(TEXT("A light swap that fits is offered"), SwapLight.IsValid() && SwapLight->IsEnabled());
	TestTrue(TEXT("...and asks the game for that model"), Hud->HandleAction(FAquariaHudAction::MakeReplaceLight(LightId, TEXT("light.led_bar_high")))
		&& Recorder.Calls.Last() == FString::Printf(TEXT("swap light %s light.led_bar_high"), *LightId.ToString()));
	const TSharedPtr<SButton> ModeOff = FindButton(Hud, TEXT("Off"));
	const TSharedPtr<SButton> ModeNight = FindButton(Hud, TEXT("At night"));
	const TSharedPtr<SButton> ModeAlways = FindButton(Hud, TEXT("Always"));
	TestTrue(TEXT("The air pump offers its three modes; the one in use is not offered again"),
		ModeOff.IsValid() && ModeOff->IsEnabled() && ModeNight.IsValid() && !ModeNight->IsEnabled() && ModeAlways.IsValid() && ModeAlways->IsEnabled());
	TestTrue(TEXT("A mode asks the game for it"), Hud->HandleAction(FAquariaHudAction::MakeSetAirPumpMode(PumpId, EAquariaAirPumpMode::Always))
		&& Recorder.Calls.Last() == FString::Printf(TEXT("air %s %d"), *PumpId.ToString(), static_cast<int32>(EAquariaAirPumpMode::Always)));
	const TSharedPtr<SButton> SwapPump = FindButton(Hud, TEXT("Swap for: Small air pump"));
	TestTrue(TEXT("An air pump that does not fit is greyed out"), SwapPump.IsValid() && !SwapPump->IsEnabled());
	TestTrue(TEXT("An air pump swap asks the game for that model"), Hud->HandleAction(FAquariaHudAction::MakeReplaceAirPump(PumpId, TEXT("air_pump.small")))
		&& Recorder.Calls.Last() == FString::Printf(TEXT("swap air %s air_pump.small"), *PumpId.ToString()));
	State.Equipment.Lights[0].OnHour = 24.0;
	State.Equipment.Lights[0].OffHour = 2.0;
	Hud->SetState(State);
	const TSharedPtr<SButton> ToMidnight = FindButton(Hud, TEXT("Off at 01:00"));
	TestTrue(TEXT("From 24:00 to 02:00, Off at 01:00 is offered (a shorter day)"), ToMidnight.IsValid() && ToMidnight->IsEnabled());
	State.Equipment.Lights[0].OffHour = 1.0;
	Hud->SetState(State);
	const TSharedPtr<SButton> Never = FindButton(Hud, TEXT("Off at 00:00"));
	TestTrue(TEXT("...but from 24:00 to 01:00, Off at 00:00 would never light it (24:00 is 00:00) and is greyed out"), Never.IsValid() && !Never->IsEnabled());
	State.Equipment.Lights[0].OnHour = 0.0;
	State.Equipment.Lights[0].OffHour = 24.0;
	Hud->SetState(State);
	const TSharedPtr<SButton> AllDayOnEarlier = FindButton(Hud, TEXT("On at 23:00"));
	const TSharedPtr<SButton> AllDayOnLater = FindButton(Hud, TEXT("On at 01:00"));
	const TSharedPtr<SButton> AllDayOffEarlier = FindButton(Hud, TEXT("Off at 23:00"));
	TestTrue(TEXT("Lit all day, the steps that promise a longer day are greyed out; the shorter ones are offered"), AllDayOnEarlier.IsValid() && !AllDayOnEarlier->IsEnabled()
		&& AllDayOnLater.IsValid() && AllDayOnLater->IsEnabled() && AllDayOffEarlier.IsValid() && AllDayOffEarlier->IsEnabled());
	State.Equipment.Lights[0].OnHour = 10.0;
	State.Equipment.Lights[0].OffHour = 11.0;
	State.Equipment.Lights[0].bPowered = false;
	Hud->SetState(State);
	TestTrue(TEXT("A light that is off offers Switch on instead"), FindButton(Hud, TEXT("Switch on")).IsValid() && !FindButton(Hud, TEXT("Switch off")).IsValid());
	State.Equipment.Lights.Reset();
	State.Equipment.NoLights = FText::FromString(TEXT("No light: plants cannot grow."));
	Hud->SetState(State);
	TestTrue(TEXT("Without a light the panel says so"), AnyContains(Hud->CollectTexts(), TEXT("No light: plants cannot grow.")));

	// The feeder card (M15): its times with earlier / later / remove, adding one, the portion, the
	// hopper and refill, the switch and swaps.
	{
		const FGuid FeederId(0xFE, 0xED, 0, 1);
		FAquariaFeederView Feeder;
		Feeder.FeederId = FeederId;
		Feeder.ModelId = TEXT("feeder.compact");
		Feeder.Title = FText::FromString(TEXT("Automatic feeder"));
		Feeder.Band = EAquariaWaterBand::Safe;
		Feeder.Status = FText::FromString(TEXT("Next feeding at 18:00: 300 mg."));
		Feeder.bPowered = true;
		FAquariaFeedingTimeView Morning;
		Morning.Hour = 11.0;
		Morning.Time = FText::FromString(TEXT("11:00"));
		Morning.bCanMoveEarlier = true;
		Morning.bCanMoveLater = false;
		FAquariaFeedingTimeView Evening;
		Evening.Hour = 18.0;
		Evening.Time = FText::FromString(TEXT("18:00"));
		Evening.bCanMoveEarlier = true;
		Evening.bCanMoveLater = true;
		Feeder.Times = { Morning, Evening };
		Feeder.Schedule = FText::FromString(TEXT("Feeds at 11:00 and 18:00: 2 of at most 4 feedings a day."));
		Feeder.bCanAddFeeding = true;
		Feeder.AddHour = 8.0;
		Feeder.Portion = FText::FromString(TEXT("300 mg a feeding, 600 mg a day: about 75% of what the fish eat in a day (800 mg)."));
		Feeder.PortionMg = 300.0;
		Feeder.RaisedPortionMg = 350.0;
		Feeder.LoweredPortionMg = 250.0;
		Feeder.bCanRaisePortion = false;
		Feeder.bCanLowerPortion = true;
		Feeder.Hopper = FText::FromString(TEXT("Hopper: 8.4 g of 10 g, about 14 days at this schedule."));
		Feeder.HopperFill = 0.84;
		Feeder.bCanRefill = true;
		Feeder.RefillLabel = FText::FromString(TEXT("Refill"));
		Feeder.Record = FText::FromString(TEXT("Given 4 feedings (1.2 g)."));
		FAquariaEquipmentSwapView Large;
		Large.ModelId = TEXT("feeder.large");
		Large.Label = FText::FromString(TEXT("Swap for: Large automatic feeder"));
		Large.Consequence = FText::FromString(TEXT("Holds 30 g."));
		Feeder.Swaps = { Large };
		State.Equipment.Feeders = { Feeder };
		Hud->SetState(State);
		Texts = Hud->CollectTexts();
		TestTrue(TEXT("The equipment panel shows the feeder's card"), AnyContains(Texts, TEXT("Feeding")) && AnyContains(Texts, TEXT("Automatic feeder"))
			&& AnyContains(Texts, TEXT("Next feeding at 18:00: 300 mg.")) && AnyContains(Texts, TEXT("Feeds at 11:00 and 18:00")) && AnyContains(Texts, TEXT("about 75% of what the fish eat"))
			&& AnyContains(Texts, TEXT("Hopper: 8.4 g of 10 g")) && AnyContains(Texts, TEXT("Given 4 feedings")) && AnyContains(Texts, TEXT("Other feeders")));
		const TSharedPtr<SButton> MorningEarlier = FindButton(Hud, TEXT("To 10:00"));
		const TSharedPtr<SButton> MorningLater = FindButton(Hud, TEXT("To 12:00"));
		const TSharedPtr<SButton> EveningLater = FindButton(Hud, TEXT("To 19:00"));
		TestTrue(TEXT("Each time offers an hour either way, greyed out where the times would come too close"), MorningEarlier.IsValid() && MorningEarlier->IsEnabled()
			&& MorningLater.IsValid() && !MorningLater->IsEnabled() && EveningLater.IsValid() && EveningLater->IsEnabled());
		TestTrue(TEXT("A step asks the game to move that feeding"), Hud->HandleAction(FAquariaHudAction::MakeMoveFeedingTime(FeederId, 1, 1.0))
			&& Recorder.Calls.Last() == FString::Printf(TEXT("move feeding %s 1 1.00"), *FeederId.ToString()));
		TestTrue(TEXT("Remove asks the game to remove that feeding"), FindButton(Hud, TEXT("Remove")).IsValid() && Hud->HandleAction(FAquariaHudAction::MakeRemoveFeedingTime(FeederId, 0))
			&& Recorder.Calls.Last() == FString::Printf(TEXT("remove feeding %s 0"), *FeederId.ToString()));
		const TSharedPtr<SButton> Add = FindButton(Hud, TEXT("Add 08:00"));
		TestTrue(TEXT("Adding offers the free hour, and asks the game"), Add.IsValid() && Add->IsEnabled() && Hud->HandleAction(FAquariaHudAction::MakeAddFeedingTime(FeederId))
			&& Recorder.Calls.Last() == TEXT("add feeding ") + FeederId.ToString());
		const TSharedPtr<SButton> Less = FindButton(Hud, TEXT("250 mg a feeding"));
		const TSharedPtr<SButton> More = FindButton(Hud, TEXT("350 mg a feeding"));
		TestTrue(TEXT("The portion steps down, and up only where it may"), Less.IsValid() && Less->IsEnabled() && More.IsValid() && !More->IsEnabled());
		TestTrue(TEXT("...asking the game for the new portion"), Hud->HandleAction(FAquariaHudAction::MakeSetFeederPortion(FeederId, 250.0))
			&& Recorder.Calls.Last() == FString::Printf(TEXT("portion %s 250.0"), *FeederId.ToString()));
		const TSharedPtr<SButton> Refill = FindButton(Hud, TEXT("Refill"));
		TestTrue(TEXT("Refill is offered and asks the game"), Refill.IsValid() && Refill->IsEnabled() && Hud->HandleAction(FAquariaHudAction::MakeRefillFeeder(FeederId))
			&& Recorder.Calls.Last() == TEXT("refill ") + FeederId.ToString());
		TestTrue(TEXT("A feeder that is on offers Switch off, without asking first"), FindButton(Hud, TEXT("Switch off")).IsValid()
			&& Hud->HandleAction(FAquariaHudAction::MakeToggleFeeder(FeederId)) && Recorder.Calls.Last() == TEXT("feeder ") + FeederId.ToString());
		const TSharedPtr<SButton> SwapFeeder = FindButton(Hud, TEXT("Swap for: Large automatic feeder"));
		TestTrue(TEXT("A feeder swap is offered and asks the game for that model"), SwapFeeder.IsValid() && SwapFeeder->IsEnabled()
			&& Hud->HandleAction(FAquariaHudAction::MakeReplaceFeeder(FeederId, TEXT("feeder.large"))) && Recorder.Calls.Last() == FString::Printf(TEXT("swap feeder %s feeder.large"), *FeederId.ToString()));
		// Prices (M18): a refill or a swap the funds do not cover is greyed out.
		State.Equipment.Feeders[0].RefillLabel = FText::FromString(TEXT("Refill (3 coins)"));
		State.Equipment.Feeders[0].RefillPrice = AquariaPriceView::Make(3.0, nullptr);
		State.Equipment.Feeders[0].RefillPrice.bAffordable = false;
		State.Equipment.Feeders[0].Swaps[0].Price.bAffordable = false;
		Hud->SetState(State);
		{
			const TSharedPtr<SButton> DearRefill = FindButton(Hud, TEXT("Refill (3 coins)"));
			const TSharedPtr<SButton> DearSwap = FindButton(Hud, TEXT("Swap for: Large automatic feeder"));
			TestTrue(TEXT("A refill and a swap the funds do not cover are greyed out"), DearRefill.IsValid() && !DearRefill->IsEnabled() && DearSwap.IsValid() && !DearSwap->IsEnabled());
		}
		State.Equipment.Feeders[0].RefillLabel = FText::FromString(TEXT("Refill"));
		State.Equipment.Feeders[0].RefillPrice = FAquariaPriceView();
		State.Equipment.Feeders[0].Swaps[0].Price = FAquariaPriceView();
		State.Equipment.Feeders[0].bPowered = false;
		State.Equipment.Feeders[0].bCanRefill = false;
		State.Equipment.Feeders[0].bCanAddFeeding = false;
		Hud->SetState(State);
		TestTrue(TEXT("A feeder that is off offers Switch on"), FindButton(Hud, TEXT("Switch on")).IsValid() && !FindButton(Hud, TEXT("Switch off")).IsValid());
		{
			const TSharedPtr<SButton> FullRefill = FindButton(Hud, TEXT("Refill"));
			const TSharedPtr<SButton> AddFeeding = FindButton(Hud, TEXT("Add a feeding"));
			TestTrue(TEXT("A full hopper is not refilled, and no feeding is added where none may be"), FullRefill.IsValid() && !FullRefill->IsEnabled()
				&& AddFeeding.IsValid() && !AddFeeding->IsEnabled());
		}
		TestTrue(TEXT("The actions are told apart for confirmation"), FAquariaHudAction::MakeMoveFeedingTime(FeederId, 0, 1.0).GetKey() != FAquariaHudAction::MakeMoveFeedingTime(FeederId, 1, 1.0).GetKey()
			&& FAquariaHudAction::MakeMoveFeedingTime(FeederId, 0, 1.0).GetKey() != FAquariaHudAction::MakeMoveFeedingTime(FeederId, 0, -1.0).GetKey()
			&& FAquariaHudAction::MakeSetFeederPortion(FeederId, 250.0).GetKey() != FAquariaHudAction::MakeSetFeederPortion(FeederId, 350.0).GetKey());

		// Wear (M16): the drum's condition on the card, and its service button, offered only once worn.
		FAquariaFeederState Drum;
		Drum.FeederId = FeederId;
		Drum.LifeFeedings = 120;
		Drum.Condition = 1.0;
		Drum.bPowered = true;
		Drum.FeedingHours = { 11.0, 18.0 };
		State.Equipment.Feeders[0].Wear = AquariaWearView::ForFeeder(Drum);
		Hud->SetState(State);
		TestTrue(TEXT("The feeder card shows its drum's wear"), AnyContains(Hud->CollectTexts(), TEXT("Drum: 100% condition")));
		const TSharedPtr<SButton> Clean = FindButton(Hud, TEXT("Clean drum"));
		TestTrue(TEXT("...with its service greyed out while it is as new"), Clean.IsValid() && !Clean->IsEnabled());
		Drum.Condition = 0.0;
		State.Equipment.Feeders[0].Wear = AquariaWearView::ForFeeder(Drum);
		Hud->SetState(State);
		TestTrue(TEXT("A jammed drum says so"), AnyContains(Hud->CollectTexts(), TEXT("Drum jammed: it misses its feedings until you clean it.")));
		TestTrue(TEXT("...offering its service, which asks the game"), FindButton(Hud, TEXT("Clean drum")).IsValid() && FindButton(Hud, TEXT("Clean drum"))->IsEnabled()
			&& Hud->HandleAction(FAquariaHudAction::MakeServiceEquipment(FeederId)) && Recorder.Calls.Last() == TEXT("service ") + FeederId.ToString());
		// Prices (M18): a service the funds do not cover is greyed out, its price on the button.
		FAquariaEconomyState Short;
		Short.Funds = 2.0;
		AquariaWearView::ApplyServicePrice(State.Equipment.Feeders[0].Wear, 5.0, &Short);
		Hud->SetState(State);
		{
			const TSharedPtr<SButton> DearService = FindButton(Hud, TEXT("Clean drum (5 coins)"));
			TestTrue(TEXT("A service the funds do not cover is greyed out, its price on the button"), DearService.IsValid() && !DearService->IsEnabled());
		}
		TestTrue(TEXT("...told apart from the feeder's other actions"), FAquariaHudAction::MakeServiceEquipment(FeederId).GetKey() != FAquariaHudAction::MakeRefillFeeder(FeederId).GetKey());
	}
	State.Equipment = FAquariaEquipmentView();
	State.Panel = EAquariaHudPanel::Water;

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudConstructionTest, "Aquaria.UI.Hud.ConstructionPanels", AquariaTest::Flags)

bool FAquariaHudConstructionTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	if (!TestTrue(TEXT("Slate is running (the editor runs it even without a display)"), FSlateApplication::IsInitialized()))
	{
		return false;
	}

	const AquariaTest::FTestScape Scape;
	const FAquariaTankGeometry Geometry;
	const FAquariaScapeItemState Stone = Scape.MakeItem(*Scape.Stone, 0.0, 0.0);
	FAquariaConstructionViewInput Input;
	Input.bActive = true;
	Input.Catalog = Scape.Catalog.Get();
	Input.Geometry = &Geometry;
	Input.Items = { Stone };

	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	FAquariaHudState State;
	State.bHasTank = true;
	State.ControlsHint = FText::FromString(TEXT("Keys help"));
	Hud->SetState(State);
	auto Click = [&](const TCHAR* Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	auto IsEnabled = [&](const TCHAR* Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		return Button.IsValid() && Button->IsEnabled();
	};

	// Outside construction mode: a Build button and no construction panels.
	TArray<FString> Texts = Hud->CollectTexts();
	TestFalse(TEXT("No construction panels outside construction mode"), AnyContains(Texts, TEXT("Aquascape")) || AnyContains(Texts, TEXT("Rocks")));
	TestEqual(TEXT("The toolbar's Build button asks for construction mode"), Click(TEXT("Build")), FString(TEXT("build")));

	// Construction mode, nothing in hand: the items on the left, what to do on the right, and the construction toolbar.
	State.Construction = AquariaConstructionView::Build(Input);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The item panel lists the categories"), AnyContains(Texts, TEXT("Rocks")) && AnyContains(Texts, TEXT("Driftwood")) && AnyContains(Texts, TEXT("Plants")));
	TestTrue(TEXT("...and their items with their sizes"), AnyContains(Texts, TEXT("test fern")) && AnyContains(Texts, TEXT("Midground · 12 x 12 x 15 cm")));
	TestTrue(TEXT("...and counts the items placed"), AnyContains(Texts, TEXT("1 of 48 items")));
	TestTrue(TEXT("The construction panel says what to do"), AnyContains(Texts, TEXT("Construction")) && AnyContains(Texts, TEXT("Pick an item to place")));
	TestTrue(TEXT("...and how snapping steps"), AnyContains(Texts, TEXT("On: 1 cm grid, 15° turns, 0.1x sizes")));
	TestFalse(TEXT("The construction toolbar takes the usual one's place"), FindButton(Hud, TEXT("Feed")).IsValid() || FindButton(Hud, TEXT("Build")).IsValid());
	TestFalse(TEXT("Undo waits for something to undo"), IsEnabled(TEXT("Undo")));
	TestFalse(TEXT("Turning, sizing, moving and removing wait for an item"), IsEnabled(TEXT("Turn left")) || IsEnabled(TEXT("Larger")) || IsEnabled(TEXT("Move")) || IsEnabled(TEXT("Remove")));
	TestTrue(TEXT("Snapping is on, and highlighted"), FindButton(Hud, TEXT("Snap: on")).IsValid());
	TestEqual(TEXT("An item card takes one in hand"), Click(TEXT("test fern")), FString(TEXT("place scape.test_fern")));
	TestEqual(TEXT("The snap button toggles snapping"), Click(TEXT("Snap: on")), FRecorder::Call(EAquariaBuildCommand::ToggleSnap));
	TestEqual(TEXT("Cancel is Esc"), Click(TEXT("Cancel")), FRecorder::Call(EAquariaBuildCommand::Cancel));
	TestEqual(TEXT("Done leaves construction mode"), Click(TEXT("Done")), FString(TEXT("build")));

	// Unlocks (M20): a locked item's card is greyed out and says what unlocks it.
	{
		FAquariaScapeCardView* FernCard = nullptr;
		for (FAquariaScapeCategoryView& Category : State.Construction.Categories)
		{
			for (FAquariaScapeCardView& Card : Category.Items)
			{
				FernCard = Card.DefinitionId == Scape.Fern->ItemId ? &Card : FernCard;
			}
		}
		TestNotNull(TEXT("The fern has a card"), FernCard);
		if (FernCard)
		{
			FernCard->bLocked = true;
			FernCard->Detail = FText::FromString(TEXT("Locked · Reputation 30"));
			FernCard->LockedReason = FText::FromString(TEXT("Unlocks at reputation 30 (your best so far: 20)."));
			Hud->SetState(State);
			TestFalse(TEXT("A locked card can't be taken in hand"), IsEnabled(TEXT("test fern")));
			TestTrue(TEXT("...and says what unlocks it"), AnyContains(Hud->CollectTexts(), TEXT("Locked · Reputation 30")));
			State.Construction = AquariaConstructionView::Build(Input);
			Hud->SetState(State);
			TestTrue(TEXT("Unlocked again, it can"), IsEnabled(TEXT("test fern")));
		}
	}

	// A new fern in hand that can't stand where it is.
	FAquariaScapeContext Context;
	Context.Geometry = Geometry;
	Context.Catalog = Scape.Catalog.Get();
	Context.Items = Input.Items;
	Input.Tool = EAquariaBuildTool::Place;
	Input.Ghost = Scape.MakeItem(*Scape.Fern, 0.0, 0.0);
	const FAquariaScapeCheck Check = AquariaScapePlacement::Check(Context, Input.Ghost);
	Input.bGhostShown = true;
	Input.Check = &Check;
	Input.bCanUndo = true;
	State.Construction = AquariaConstructionView::Build(Input);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The fern on the stone can't stand"), !Check.IsValid() && AnyContains(Texts, TEXT("!! Can't stand here")));
	TestTrue(TEXT("...for the reason the rules give, marked"), Check.Reasons.Num() > 0 && AnyContains(Texts, *(TEXT("!!  ") + Check.Reasons[0].ToString())));
	TestTrue(TEXT("Undo is offered now"), IsEnabled(TEXT("Undo")));
	TestTrue(TEXT("The item in hand can be turned and sized, not moved or removed"), IsEnabled(TEXT("Turn right")) && IsEnabled(TEXT("Smaller")) && !IsEnabled(TEXT("Move")) && !IsEnabled(TEXT("Remove")));
	TestFalse(TEXT("The item in hand has no nudge buttons"), FindButton(Hud, TEXT("Left")).IsValid());
	TestTrue(TEXT("...the panel says the arrow keys nudge it"), AnyContains(Texts, TEXT("Arrow keys nudge it while the cursor stays still")));
	TestEqual(TEXT("Turn right turns it"), Click(TEXT("Turn right")), FRecorder::Call(EAquariaBuildCommand::TurnRight));
	TestEqual(TEXT("The card of the item in hand puts it away"), Click(TEXT("test fern")), FRecorder::Call(EAquariaBuildCommand::Cancel));
	TestEqual(TEXT("Undo undoes"), Click(TEXT("Undo")), FRecorder::Call(EAquariaBuildCommand::Undo));

	// The selected stone: its facts, nudges, moving and removing.
	Input.Tool = EAquariaBuildTool::Select;
	Input.SelectedItemId = Stone.ItemId;
	Input.bGhostShown = false;
	Input.Check = nullptr;
	State.Construction = AquariaConstructionView::Build(Input);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The selected stone is shown"), AnyContains(Texts, TEXT("test stone")) && AnyContains(Texts, TEXT("OK Placed")));
	TestTrue(TEXT("...with where it stands"), AnyContains(Texts, TEXT("60 cm from the left glass, 22.5 cm from the front")));
	TestTrue(TEXT("...and its description"), AnyContains(Texts, TEXT("A test item.")));
	TestEqual(TEXT("Nudge left"), Click(TEXT("Left")), FRecorder::Call(EAquariaBuildCommand::NudgeLeft));
	TestEqual(TEXT("Nudge back"), Click(TEXT("Back")), FRecorder::Call(EAquariaBuildCommand::NudgeBack));
	TestEqual(TEXT("Move picks it up"), Click(TEXT("Move")), FRecorder::Call(EAquariaBuildCommand::Move));
	TestEqual(TEXT("Remove takes it out"), Click(TEXT("Remove")), FRecorder::Call(EAquariaBuildCommand::Delete));

	// A detail panel opened in construction mode takes the right side; the items stay.
	State.Panel = EAquariaHudPanel::Water;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("A detail panel takes the construction panel's place"), AnyContains(Texts, TEXT("Water quality")) && !AnyContains(Texts, TEXT("OK Placed")));
	TestTrue(TEXT("...the items stay"), AnyContains(Texts, TEXT("Rocks")));
	TestEqual(TEXT("...and its Close button closes it"), Click(TEXT("Close")), FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::None)));

	// Hidden: nothing of it shows.
	State.Panel = EAquariaHudPanel::None;
	State.bHidden = true;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestFalse(TEXT("Hiding the UI hides construction's panels too"), AnyContains(Texts, TEXT("Rocks")) || AnyContains(Texts, TEXT("test stone")) || AnyContains(Texts, TEXT("Done")));

	// Leaving construction mode brings back the usual toolbar and closes its panels.
	State.bHidden = false;
	State.Construction = FAquariaConstructionView();
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("Out of construction mode the usual toolbar is back"), FindButton(Hud, TEXT("Build")).IsValid() && FindButton(Hud, TEXT("Feed")).IsValid());
	TestFalse(TEXT("...and its panels are gone"), AnyContains(Texts, TEXT("Rocks")) || AnyContains(Texts, TEXT("Construction")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudFinanceTest, "Aquaria.UI.Hud.FinancePanel", AquariaTest::Flags)

bool FAquariaHudFinanceTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	if (!TestTrue(TEXT("Slate is running (the editor runs it even without a display)"), FSlateApplication::IsInitialized()))
	{
		return false;
	}

	FAquariaEconomyState Economy;
	Economy.Funds = 533.0;
	Economy.Reputation = 32.6;
	FAquariaCareDay First;
	First.TankId = FGuid(1, 2, 3, 4);
	First.Day = 1;
	First.SampledSeconds = 15.0 * AquariaUnits::SecondsPerHour;
	First.StockedSeconds = First.SampledSeconds;
	First.WaterScore = 1.0;
	First.FishScore = 0.85;
	First.Care = 0.85;
	First.Income = 26.0;
	AquariaEconomy::PayDay(Economy, First, First.SampledSeconds);
	Economy.Funds = 533.0;
	Economy.Reputation = 32.6;
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), TEXT("species.tetra"), 0.4, 0.5);
	Tank.SimTimeSeconds = AquariaUnits::DayEndSeconds(1) + 6.0 * AquariaUnits::SecondsPerHour;
	Tank.Care.Day = 2;
	Tank.Care.SampledSeconds = 6.0 * AquariaUnits::SecondsPerHour;
	Tank.Care.StockedSeconds = Tank.Care.SampledSeconds;
	Tank.Care.WaterScoreSeconds = Tank.Care.SampledSeconds;
	Tank.Care.FishScoreSeconds = 0.9 * Tank.Care.SampledSeconds;
	FAquariaFinanceViewInput Input;
	Input.Economy = &Economy;
	Input.Tank = &Tank;

	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	FAquariaHudState State;
	State.bHasTank = true;
	State.ControlsHint = FText::FromString(TEXT("Keys help"));
	State.Finance = AquariaFinanceView::Build(Input);
	Hud->SetState(State);
	auto Click = [&](const FString& Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), *Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	const FString OpenFinance = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::Finance));
	const FString ClosePanel = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::None));

	TArray<FString> Texts = Hud->CollectTexts();
	TestTrue(TEXT("The strip shows the coins and the reputation"), AnyContains(Texts, TEXT("533 coins · Reputation 32")));
	TestFalse(TEXT("The panel is closed"), AnyContains(Texts, TEXT("Last days")));
	TestEqual(TEXT("The coins chip opens the finance panel"), Click(TEXT("533 coins · Reputation 32")), OpenFinance);
	TestEqual(TEXT("So does the toolbar's Finance button"), Click(TEXT("Finance")), OpenFinance);

	State.Panel = EAquariaHudPanel::Finance;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The panel shows the funds and the reputation"), AnyContains(Texts, TEXT("533 coins")) && AnyContains(Texts, TEXT("Known locally (32 / 100)"))
		&& AnyContains(Texts, TEXT("Income x0.83.")));
	TestTrue(TEXT("...today's care and its factors"), AnyContains(Texts, TEXT("Today (day 2) so far")) && AnyContains(Texts, TEXT("Well kept today"))
		&& AnyContains(Texts, TEXT("OK 90%")) && AnyContains(Texts, TEXT("How safe the water was today")) && AnyContains(Texts, TEXT("Today so far is worth")));
	TestTrue(TEXT("...the last days"), AnyContains(Texts, TEXT("Last days")) && AnyContains(Texts, TEXT("Day 1")) && AnyContains(Texts, TEXT("+26 coins")));
	TestTrue(TEXT("...the payments"), AnyContains(Texts, TEXT("Coins in and out")) && AnyContains(Texts, TEXT("Day 1's care")) && AnyContains(Texts, TEXT("+26")));
	TestTrue(TEXT("...and how it works"), AnyContains(Texts, TEXT("Good to know")) && AnyContains(Texts, TEXT("paid at midnight")));
	TestEqual(TEXT("With the panel open, the chip closes it"), Click(TEXT("533 coins · Reputation 32")), ClosePanel);

	// Advice shows when care falls.
	Tank.Care.Deaths = 1;
	State.Finance = AquariaFinanceView::Build(Input);
	Hud->SetState(State);
	TestTrue(TEXT("A death is the advice"), AnyContains(Hud->CollectTexts(), TEXT("1 fish died today")));

	// No days yet; no simulation.
	Economy.History.Reset();
	Economy.Transactions.Reset();
	State.Finance = AquariaFinanceView::Build(Input);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("Before the first midnight the panel says when the first day is paid"), AnyContains(Texts, TEXT("No day has ended yet")));
	TestFalse(TEXT("...and lists no payments"), AnyContains(Texts, TEXT("Coins in and out")));
	State.Finance = AquariaFinanceView::Build(FAquariaFinanceViewInput());
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestFalse(TEXT("Without a simulation there is no coins chip"), AnyContains(Texts, TEXT("Reputation")));
	TestTrue(TEXT("...and the panel says so"), AnyContains(Texts, TEXT("No running simulation.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudGoalsTest, "Aquaria.UI.Hud.GoalsPanel", AquariaTest::Flags)

bool FAquariaHudGoalsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	if (!TestTrue(TEXT("Slate is running (the editor runs it even without a display)"), FSlateApplication::IsInitialized()))
	{
		return false;
	}

	// A clean tank with a mature filter that has held the cycle 6 h; the reputation 20.
	const AquariaTest::FTestObjectives Objectives;
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	FAquariaTankSimulator::SetBacterialMaturity(FAquariaTankSimulator::InstallFilter(Tank, Model->Spec, FGuid(5, 6, 7, 8)), 0.9, 0.9);
	Tank.Water.DissolvedOxygenMg = 8.0 * 200.0;
	FAquariaObjectiveStreak& Held = Tank.ObjectiveStreaks.AddDefaulted_GetRef();
	Held.ObjectiveId = TEXT("objective.test.cycle");
	Held.HeldSeconds = 6.0 * AquariaUnits::SecondsPerHour;
	FAquariaProgressionState Progression;
	FAquariaEconomyState Economy;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	FAquariaObjectivesViewInput Input;
	Input.Catalog = Objectives.Catalog.Get();
	Input.Progression = &Progression;
	Input.Economy = &Economy;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Guidance = &Guidance;

	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	FAquariaHudState State;
	State.bHasTank = true;
	State.ControlsHint = FText::FromString(TEXT("Keys help"));
	State.Objectives = AquariaObjectivesView::Build(Input);
	Hud->SetState(State);
	auto Click = [&](const FString& Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), *Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	const FString OpenGoals = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::Goals));
	const FString ClosePanel = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::None));

	TArray<FString> Texts = Hud->CollectTexts();
	TestTrue(TEXT("The strip shows the goals done"), AnyContains(Texts, TEXT("Goals 0/4")));
	TestFalse(TEXT("The panel is closed"), AnyContains(Texts, TEXT("Opens after")));
	TestEqual(TEXT("The goals chip opens the Goals panel"), Click(TEXT("Goals 0/4")), OpenGoals);
	TestEqual(TEXT("So does the toolbar's Goals button"), Click(TEXT("Goals")), OpenGoals);

	State.Panel = EAquariaHudPanel::Goals;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The panel says how many are done"), AnyContains(Texts, TEXT("0 of 4 goals done")));
	TestTrue(TEXT("...the open goals with their conditions, progress, hints and rewards"), AnyContains(Texts, TEXT("A cycled filter")) && AnyContains(Texts, TEXT("Filter bacteria"))
		&& AnyContains(Texts, TEXT("OK 90%")) && AnyContains(Texts, TEXT("Held 6 h of 24 h.")) && AnyContains(Texts, TEXT("How to get A cycled filter."))
		&& AnyContains(Texts, TEXT("Reward: 60 coins and 2 reputation")));
	TestTrue(TEXT("...a school with no fish to keep"), AnyContains(Texts, TEXT("No living fish of a species that needs a group")));
	TestTrue(TEXT("...the goals for later"), AnyContains(Texts, TEXT("Later")) && AnyContains(Texts, TEXT("Opens after: A cycled filter")));
	TestTrue(TEXT("...and how goals work"), AnyContains(Texts, TEXT("Good to know")) && AnyContains(Texts, TEXT("shared by every aquarium")));
	TestFalse(TEXT("Nothing is done yet"), AnyContains(Texts, TEXT("Done on day")));

	// The progress bar's fill is redrawn as the hold goes on (a text update alone would leave it).
	const int32 ReplacementsBefore = Hud->GetReplacementCount();
	Tank.ObjectiveStreaks[0].HeldSeconds = 12.0 * AquariaUnits::SecondsPerHour;
	State.Objectives = AquariaObjectivesView::Build(Input);
	Hud->SetState(State);
	TestTrue(TEXT("A longer hold is shown"), AnyContains(Hud->CollectTexts(), TEXT("Held 12 h of 24 h.")));
	TestTrue(TEXT("...and rebuilds the panel, so its bar moves"), Hud->GetReplacementCount() > ReplacementsBefore);
	TestEqual(TEXT("With the panel open, the chip closes it"), Click(TEXT("Goals 0/4")), ClosePanel);

	// The cycle done.
	FAquariaObjectiveCompletion& Done = Progression.Completed.AddDefaulted_GetRef();
	Done.ObjectiveId = TEXT("objective.test.cycle");
	Done.TankId = Tank.TankId;
	Done.Day = 2;
	Done.RewardCoins = 60.0;
	Done.RewardReputation = 2.0;
	State.Objectives = AquariaObjectivesView::Build(Input);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The chip counts it"), AnyContains(Texts, TEXT("Goals 1/4")));
	TestTrue(TEXT("The panel lists it as done, with what it paid"), AnyContains(Texts, TEXT("OK Done")) && AnyContains(Texts, TEXT("Done on day 2: paid 60 coins and 2 reputation.")));
	TestFalse(TEXT("Nothing waits any more"), AnyContains(Texts, TEXT("Opens after")));

	// No catalog: no chip, and the panel says there are no goals.
	State.Objectives = AquariaObjectivesView::Build(FAquariaObjectivesViewInput());
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestFalse(TEXT("No goals, no chip"), AnyContains(Texts, TEXT("Goals 0/")));
	TestTrue(TEXT("...and the panel says so"), AnyContains(Texts, TEXT("No goals are set for this game.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudSpeciesTest, "Aquaria.UI.Hud.SpeciesPanel", AquariaTest::Flags)

bool FAquariaHudSpeciesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	if (!TestTrue(TEXT("Slate is running (the editor runs it even without a display)"), FSlateApplication::IsInitialized()))
	{
		return false;
	}

	// Two tetras in a clean tank; a loach that asks for reputation 30 (the player's best is 20).
	const AquariaTest::FTestObjectives Objectives;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.test_tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->SocialGroupMinimum = 6;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Loach = AquariaTest::MakeSpecies(TEXT("species.test_loach"), 8.0, 5.0, 0.0, 0.3);
	Loach->CommonName = FText::FromString(TEXT("Loach"));
	Loach->Unlock.MinReputation = 30.0;
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), Tetra->SpeciesId, 0.4, 0.2);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 2), Tetra->SpeciesId, 0.4, 0.2);
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies() });
	{
		// A cycled filter (M33), so the bacteria take more fish.
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModel();
		FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model->Spec, FGuid(5, 6, 7, 8));
		FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.9, 0.9);
		Filter.CurrentFlowLph = 650.0;
		Tank.Water.DissolvedOxygenMg = 8.0 * 200.0;
	}
	FAquariaProgressionState Progression;
	const FAquariaSimTuning Tuning;
	FAquariaEncyclopediaViewInput Input;
	Input.Species = { Tetra.Get(), Loach.Get() };
	Input.Progression = &Progression;
	Input.Objectives = Objectives.Catalog.Get();
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Tetra->PriceCoins = 3;
	FAquariaEconomyState Economy;
	Economy.Funds = 10.0;
	Input.Economy = &Economy;

	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	FAquariaHudState State;
	State.bHasTank = true;
	State.ControlsHint = FText::FromString(TEXT("Keys help"));
	State.Encyclopedia = AquariaEncyclopediaView::Build(Input);
	Hud->SetState(State);
	auto Click = [&](const FString& Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), *Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	const FString OpenSpecies = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::Species));
	TArray<FString> Texts = Hud->CollectTexts();
	TestFalse(TEXT("The panel is closed"), AnyContains(Texts, TEXT("2 species")));
	TestEqual(TEXT("The toolbar's Species button opens it"), Click(TEXT("Species")), OpenSpecies);

	State.Panel = EAquariaHudPanel::Species;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The panel counts the species and those unlocked"), AnyContains(Texts, TEXT("2 species · 1 unlocked")));
	TestTrue(TEXT("...lists each with its summary"), AnyContains(Texts, TEXT("Tetra")) && AnyContains(Texts, TEXT("3.5 cm · Peaceful · Beginner · Middle")) && AnyContains(Texts, TEXT("Loach")));
	TestTrue(TEXT("...how each would suit this tank"), AnyContains(Texts, TEXT("With care")) && AnyContains(Texts, TEXT("Suits")));
	TestTrue(TEXT("...and the locked one, with what unlocks it"), AnyContains(Texts, TEXT("Locked")) && AnyContains(Texts, TEXT("Unlocks at reputation 30 (your best so far: 20).")));
	TestTrue(TEXT("...the filters"), AnyContains(Texts, TEXT("Care: any")) && AnyContains(Texts, TEXT("Temperament: any")) && AnyContains(Texts, TEXT("Swims: anywhere"))
		&& AnyContains(Texts, TEXT("Size: any")) && AnyContains(Texts, TEXT("Suits this tank")) && AnyContains(Texts, TEXT("Unlocked only")));
	TestFalse(TEXT("...but nothing to clear"), AnyContains(Texts, TEXT("Show all")));
	TestTrue(TEXT("...and how it judges"), AnyContains(Texts, TEXT("Good to know")) && AnyContains(Texts, TEXT("by the rules the fish's health follows")));
	TestFalse(TEXT("No species is open"), AnyContains(Texts, TEXT("In this aquarium")));

	TestEqual(TEXT("A species' row picks it"), Click(TEXT("Loach")), FString(TEXT("species species.test_loach")));
	TestEqual(TEXT("The care button steps the filter on"), Click(TEXT("Care: any")), FString(TEXT("filter d0 t- z0 s0 f0 u0")));
	TestEqual(TEXT("The zone button too"), Click(TEXT("Swims: anywhere")), FString(TEXT("filter d- t- z1 s0 f0 u0")));
	TestEqual(TEXT("Unlocked only toggles"), Click(TEXT("Unlocked only")), FString(TEXT("filter d- t- z0 s0 f0 u1")));
	TestEqual(TEXT("Suits this tank toggles"), Click(TEXT("Suits this tank")), FString(TEXT("filter d- t- z0 s0 f1 u0")));

	// The tetra picked: its fit, care and notes.
	int32 Replacements = Hud->GetReplacementCount();
	Input.SelectedSpeciesId = Tetra->SpeciesId;
	State.Encyclopedia = AquariaEncyclopediaView::Build(Input);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("Picking a species rebuilds the panel"), Hud->GetReplacementCount() > Replacements);
	TestTrue(TEXT("...showing how it would fare here"), AnyContains(Texts, TEXT("In this aquarium")) && AnyContains(Texts, TEXT("Possible here, with care"))
		&& AnyContains(Texts, TEXT("2 live here; it needs 6 or more")) && AnyContains(Texts, TEXT("2 living in this aquarium.")));
	TestTrue(TEXT("...its care facts"), AnyContains(Texts, TEXT("6 or more together")) && AnyContains(Texts, TEXT("22-28 °C (best 25 °C)")) && AnyContains(Texts, TEXT("Testus fishus")));
	TestTrue(TEXT("...where it lives and its notes"), AnyContains(Texts, TEXT("In the wild")) && AnyContains(Texts, TEXT("Test streams.")) && AnyContains(Texts, TEXT("Test notes.")));
	TestTrue(TEXT("...and that its values are placeholders"), AnyContains(Texts, TEXT("Placeholder values, still to be checked against husbandry sources.")));
	TestTrue(TEXT("...how stocked this aquarium is"), AnyContains(Texts, TEXT("Stocking")) && AnyContains(Texts, TEXT("5% stocked now, 8% with one more")));
	// Buying (M21): one tetra at 3 coins, or the four that complete its group (12 coins, more than the 10 the player has).
	TestTrue(TEXT("...what one costs"), AnyContains(Texts, TEXT("Buy")) && AnyContains(Texts, TEXT("3 coins a fish")));
	TestEqual(TEXT("Buy one asks for one tetra"), Click(TEXT("Buy one (3 coins)")), FString(TEXT("buy species.test_tetra 1")));
	{
		const TSharedPtr<SButton> Group = FindButton(Hud, TEXT("Buy 4 for a group (12 coins)"));
		TestTrue(TEXT("The group is shown, disabled: 10 coins do not cover it"), Group.IsValid() && !Group->IsEnabled());
	}
	TestEqual(TEXT("Its row, clicked again, asks to hide it"), Click(TEXT("Tetra")), FString(TEXT("species species.test_tetra")));

	// The locked loach picked: what unlocks it.
	Input.SelectedSpeciesId = Loach->SpeciesId;
	State.Encyclopedia = AquariaEncyclopediaView::Build(Input);
	Hud->SetState(State);
	TestTrue(TEXT("A locked species picked says what unlocks it"), AnyContains(Hud->CollectTexts(), TEXT("Unlocks with")) && AnyContains(Hud->CollectTexts(), TEXT("Reputation 30")));
	{
		const TSharedPtr<SButton> Locked = FindButton(Hud, TEXT("Buy one (locked)"));
		TestTrue(TEXT("...and cannot be bought"), Locked.IsValid() && !Locked->IsEnabled());
	}
	// A purchase that would not suit the aquarium asks first.
	Recorder.Calls.Reset();
	TestTrue(TEXT("An unsuitable purchase only arms at first"), !Hud->HandleAction(FAquariaHudAction::MakeBuyFish(Loach->SpeciesId, 1, true)) && Recorder.Calls.IsEmpty());
	TestTrue(TEXT("...and buys when confirmed"), Hud->HandleAction(FAquariaHudAction::MakeBuyFish(Loach->SpeciesId, 1, true)) && Recorder.Calls.Last() == TEXT("buy species.test_loach 1"));
	// After the review: a purchase's key names no tank, so a confirmation armed for one tank is
	// cancelled when another comes into view; a refresh of the same tank keeps it.
	{
		Recorder.Calls.Reset();
		const FAquariaHudAction Unsuitable = FAquariaHudAction::MakeBuyFish(Loach->SpeciesId, 1, true);
		TestFalse(TEXT("Armed for the tank in view"), Hud->HandleAction(Unsuitable));
		State.TankId = FGuid(9, 9, 9, 9);
		Hud->SetState(State);
		TestTrue(TEXT("...another tank in view cancels it: the next click only arms again"), !Hud->HandleAction(Unsuitable) && Recorder.Calls.IsEmpty());
		Hud->SetState(State);
		TestTrue(TEXT("...a refresh of the same tank keeps it armed"), Hud->HandleAction(Unsuitable) && Recorder.Calls.Num() == 1);
	}

	// A filter that leaves none: said, the active filter highlighted, and a way back.
	Input.Filter = FAquariaEncyclopediaFilter().NextTemperament().NextTemperament().NextTemperament();
	State.Encyclopedia = AquariaEncyclopediaView::Build(Input);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("No species match"), AnyContains(Texts, TEXT("No species match these filters.")) && AnyContains(Texts, TEXT("Showing 0 of 2")) && !AnyContains(Texts, TEXT("Tetra")));
	TestTrue(TEXT("...the temperament filter says which"), AnyContains(Texts, TEXT("Temperament: Aggressive")));
	TestEqual(TEXT("...it steps back to any"), Click(TEXT("Temperament: Aggressive")), FString(TEXT("filter d- t- z0 s0 f0 u0")));
	TestEqual(TEXT("...and Show all clears every filter"), Click(TEXT("Show all")), FString(TEXT("filter d- t- z0 s0 f0 u0")));

	// No species at all.
	State.Encyclopedia = AquariaEncyclopediaView::Build(FAquariaEncyclopediaViewInput());
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("Nothing to list: said, with no filters"), AnyContains(Texts, TEXT("No species to show.")) && !AnyContains(Texts, TEXT("Care: any")));
	return true;
}

// M22: the equipment panel offers to install a part of each kind the tank has none of, and each
// card a Remove button that asks for a second click.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudEquipmentInstallTest, "Aquaria.UI.Hud.EquipmentInstallAndRemove", AquariaTest::Flags)

bool FAquariaHudEquipmentInstallTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	if (!TestTrue(TEXT("Slate is running (the editor runs it even without a display)"), FSlateApplication::IsInitialized()))
	{
		return false;
	}

	// A 200 L tank with a filter and a light only; the player has 50 coins.
	const TStrongObjectPtr<UAquariaFilterModelDefinition> Canister = AquariaTest::MakeFilterModel();
	const AquariaTest::FTestEquipment Equipment;
	Equipment.Large->PriceCoins = 80;
	Equipment.Medium->PriceCoins = 40;
	const FAquariaSimTuning Tuning;
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	FAquariaTankSimulator::InstallFilter(Tank, Canister->Spec, FGuid(5, 6, 7, 8));
	const FGuid LightId(9, 0, 0, 2);
	FAquariaTankSimulator::InstallLight(Tank, Equipment.PlantedLight->Spec, LightId, 10.0, 20.0);
	FAquariaEconomyState Economy;
	Economy.Funds = 50.0;
	FAquariaEquipmentViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Catalog = Equipment.Catalog.Get();
	Input.Economy = &Economy;

	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	FAquariaHudState State;
	State.bHasTank = true;
	State.ControlsHint = FText::FromString(TEXT("Keys help"));
	State.Equipment = AquariaEquipmentView::Build(Input);
	State.Panel = EAquariaHudPanel::Equipment;
	Hud->SetState(State);
	auto Click = [&](const FString& Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), *Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	const TArray<FString> Texts = Hud->CollectTexts();
	TestTrue(TEXT("The panel says what the tank lacks"), AnyContains(Texts, TEXT("No heater installed")) && AnyContains(Texts, TEXT("No air pump"))
		&& AnyContains(Texts, TEXT("No automatic feeder")));

	// Each kind it lacks offers the catalog's models; one the player can pay for installs at a click.
	TestEqual(TEXT("A heater the player can pay for is installed at one click"), Click(TEXT("Install: Test heater 100 W (40 coins)")),
		FString::Printf(TEXT("install %d heater.test_100w"), static_cast<int32>(EAquariaEquipmentKind::Heater)));
	const TSharedPtr<SButton> TooDear = FindButton(Hud, TEXT("Install: Test heater 200 W (80 coins)"));
	TestTrue(TEXT("...one that costs more than the player has is shown disabled"), TooDear.IsValid() && !TooDear->IsEnabled());
	TestEqual(TEXT("An air pump"), Click(TEXT("Install: Test air pump 60 L/h")), FString::Printf(TEXT("install %d air_pump.test_small"), static_cast<int32>(EAquariaEquipmentKind::AirPump)));
	TestEqual(TEXT("A feeder"), Click(TEXT("Install: Test feeder 30 g")), FString::Printf(TEXT("install %d feeder.test_large"), static_cast<int32>(EAquariaEquipmentKind::Feeder)));
	TestFalse(TEXT("A light is not offered: the tank has one"), FindButton(Hud, TEXT("Install: Test light 1")).IsValid());

	// The light's card: Remove asks first, then takes it out.
	const FAquariaHudAction Remove = FAquariaHudAction::MakeRemoveEquipment(LightId);
	TestTrue(TEXT("Removing asks for confirmation"), Remove.bNeedsConfirmation);
	TestEqual(TEXT("The first click on Remove only asks"), Click(TEXT("Remove the light")), FString());
	TestTrue(TEXT("...the button now armed"), Hud->IsArmed(Remove) && FindButton(Hud, TEXT("Confirm: Remove the light?")).IsValid());
	TestEqual(TEXT("The second click takes it out"), Click(TEXT("Confirm: Remove the light?")), TEXT("remove part ") + LightId.ToString());
	TestNotEqual(TEXT("Installs of two kinds are told apart"), FAquariaHudAction::MakeInstallEquipment(EAquariaEquipmentKind::Heater, TEXT("heater.test_100w")).GetKey(),
		FAquariaHudAction::MakeInstallEquipment(EAquariaEquipmentKind::Light, TEXT("heater.test_100w")).GetKey());
	TestNotEqual(TEXT("...as are an install and a removal"), FAquariaHudAction::MakeInstallEquipment(EAquariaEquipmentKind::Light, TEXT("light.test")).GetKey(),
		Remove.GetKey());

	// Two parts: arming one part's Remove and then clicking another's arms the other instead of removing either.
	const FGuid HeaterId(9, 0, 0, 1);
	FAquariaTankSimulator::InstallHeater(Tank, Equipment.Medium->Spec, HeaterId, 25.0);
	State.Equipment = AquariaEquipmentView::Build(Input);
	Hud->SetState(State);
	const FAquariaHudAction RemoveHeater = FAquariaHudAction::MakeRemoveEquipment(HeaterId);
	TestEqual(TEXT("Arming the light's Remove calls nothing"), Click(TEXT("Remove the light")), FString());
	TestEqual(TEXT("...nor does the heater's Remove clicked next"), Click(TEXT("Remove the heater")), FString());
	TestTrue(TEXT("...which arms the heater's instead of the light's"), Hud->IsArmed(RemoveHeater) && !Hud->IsArmed(Remove)
		&& FindButton(Hud, TEXT("Remove the light")).IsValid() && FindButton(Hud, TEXT("Confirm: Remove the heater?")).IsValid());
	TestEqual(TEXT("...so its confirmation takes out the heater"), Click(TEXT("Confirm: Remove the heater?")), TEXT("remove part ") + HeaterId.ToString());
	return true;
}

// ---------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudTanksTest, "Aquaria.UI.Hud.TanksPanel", AquariaTest::Flags)

bool FAquariaHudTanksTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	auto MakeFormat = [](FName FormatId, const TCHAR* Name, int32 Price)
	{
		TStrongObjectPtr<UAquariaTankFormatDefinition> Format(NewObject<UAquariaTankFormatDefinition>(GetTransientPackage(), NAME_None, RF_Transient));
		Format->FormatId = FormatId;
		Format->DisplayName = FText::FromString(Name);
		Format->Description = FText::FromString(TEXT("A tank for the test."));
		Format->PriceCoins = Price;
		return Format;
	};
	const TStrongObjectPtr<UAquariaTankFormatDefinition> Cube = MakeFormat(TEXT("tank.test_cube"), TEXT("Test cube"), 100);
	const TStrongObjectPtr<UAquariaTankFormatDefinition> Grand = MakeFormat(TEXT("tank.test_grand"), TEXT("Test grand"), 900);

	FAquariaTankState Own;
	FAquariaTankState Bought;
	FAquariaRoomViewInput Input;
	Input.bHasRoom = true;
	Input.FreeSlots = 2;
	FAquariaRoomViewInput::FTank& OwnEntry = Input.Tanks.AddDefaulted_GetRef();
	OwnEntry.TankId = FGuid(1, 0, 0, 1);
	OwnEntry.Name = FText::FromString(TEXT("Placed"));
	OwnEntry.State = &Own;
	FAquariaRoomViewInput::FTank& BoughtEntry = Input.Tanks.AddDefaulted_GetRef();
	BoughtEntry.TankId = FGuid(1, 0, 0, 2);
	BoughtEntry.Format = Cube.Get();
	BoughtEntry.Geometry = Cube->Geometry;
	BoughtEntry.State = &Bought;
	BoughtEntry.Slot = 1;
	Input.ViewedTankId = OwnEntry.TankId;
	Input.Offers.Add({ Cube.Get(), EAquariaTankOffer::Available, FText::GetEmpty() });
	Input.Offers.Add({ Grand.Get(), EAquariaTankOffer::CannotAfford, FText::FromString(TEXT("Test grand costs 900 coins: you have 400 coins.")) });

	FAquariaHudState State;
	State.bHasTank = true;
	State.Room = AquariaRoomView::Build(Input);
	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	Hud->SetState(State);
	auto Click = [&](const FString& Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), *Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	const FString OpenTanks = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::Tanks));
	TArray<FString> Texts = Hud->CollectTexts();
	TestTrue(TEXT("The strip shows the aquarium in view, of how many"), AnyContains(Texts, TEXT("Placed · 1 of 2")));
	TestEqual(TEXT("...which opens the Tanks panel"), Click(TEXT("Placed · 1 of 2")), OpenTanks);
	TestEqual(TEXT("So does the toolbar's Tanks button"), Click(TEXT("Tanks")), OpenTanks);
	TestFalse(TEXT("The panel is closed"), AnyContains(Texts, TEXT("Buy an aquarium")));

	State.Panel = EAquariaHudPanel::Tanks;
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("The panel counts the aquariums and the space left"), AnyContains(Texts, TEXT("2 aquariums in the room; space for 2 more.")));
	TestTrue(TEXT("...lists the room's, the one in view marked"), AnyContains(Texts, TEXT("Placed")) && AnyContains(Texts, TEXT("Test cube")) && AnyContains(Texts, TEXT("In view")));
	TestTrue(TEXT("...each with what it holds and where it stands"), AnyContains(Texts, TEXT("Empty: no fish or plants yet.")) && AnyContains(Texts, TEXT("The room's own aquarium."))
		&& AnyContains(Texts, TEXT("it stands in place 1")));
	TestTrue(TEXT("...and the aquariums it sells, with their prices"), AnyContains(Texts, TEXT("Buy an aquarium")) && AnyContains(Texts, TEXT("Buy · 100 coins"))
		&& AnyContains(Texts, TEXT("Buy · 900 coins")));
	TestTrue(TEXT("...why one cannot be bought"), AnyContains(Texts, TEXT("Test grand costs 900 coins: you have 400 coins.")));
	TestTrue(TEXT("...and what to know"), AnyContains(Texts, TEXT("Good to know")) && AnyContains(Texts, TEXT("has no bacteria yet")));
	const TSharedPtr<SButton> Dear = FindButton(Hud, TEXT("Buy · 900 coins"));
	TestTrue(TEXT("The one the funds do not cover cannot be clicked"), Dear.IsValid() && !Dear->IsEnabled());

	TestEqual(TEXT("View turns the camera to the other aquarium"), Click(TEXT("View")), TEXT("view tank ") + BoughtEntry.TankId.ToString());
	TestEqual(TEXT("Buying asks first: the first click only arms it"), Click(TEXT("Buy · 100 coins")), FString());
	TestTrue(TEXT("...its button asking for confirmation"), Hud->IsArmed(FAquariaHudAction::MakeBuyTank(TEXT("tank.test_cube"))));
	TestEqual(TEXT("...and the confirmation buys it"), Click(TEXT("Confirm: Buy · 100 coins?")), FString(TEXT("buy tank tank.test_cube")));

	// One aquarium and none to buy: no choice, so no chip.
	FAquariaRoomViewInput Lone = Input;
	Lone.Tanks.SetNum(1);
	Lone.Offers.Reset();
	State.Room = AquariaRoomView::Build(Lone);
	State.Panel = EAquariaHudPanel::None;
	Hud->SetState(State);
	TestFalse(TEXT("A room with one aquarium and none to sell shows no tank chip"), AnyContains(Hud->CollectTexts(), TEXT("Placed")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudSettingsTest, "Aquaria.UI.Hud.SettingsPanel", AquariaTest::Flags)

bool FAquariaHudSettingsTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	FAquariaHudState State;
	State.bHasTank = true;
	State.Settings = AquariaSettingsView::Build(FAquariaSettings(), {});
	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	Hud->SetState(State);
	auto ClickButton = [&](const TSharedPtr<SButton>& Button, const FString& Label)
	{
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), *Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	auto Click = [&](const FString& Label) { return ClickButton(FindButton(Hud, Label), Label); };
	auto Nth = [&](const FString& Label, int32 Index)
	{
		TArray<TSharedRef<SButton>> Buttons;
		FindButtons(Hud, Label, Buttons);
		return Buttons.IsValidIndex(Index) ? Buttons[Index].ToSharedPtr() : TSharedPtr<SButton>();
	};
	auto Count = [&](const FString& Label)
	{
		TArray<TSharedRef<SButton>> Buttons;
		FindButtons(Hud, Label, Buttons);
		return Buttons.Num();
	};
	auto Setting = [](EAquariaSetting Which, int32 Direction) { return FString::Printf(TEXT("setting %d %d"), static_cast<int32>(Which), Direction); };
	const FString OpenSettings = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::Settings));

	TestEqual(TEXT("The strip's Settings button opens the panel"), Click(TEXT("Settings")), OpenSettings);
	TestFalse(TEXT("The panel is closed"), AnyContains(Hud->CollectTexts(), TEXT("Interface size")));
	TestEqual(TEXT("The standard display is at full size"), Hud->GetUiScale(), 1.0f);

	State.Panel = EAquariaHudPanel::Settings;
	Hud->SetState(State);
	TArray<FString> Texts = Hud->CollectTexts();
	TestTrue(TEXT("The panel shows its sections"), AnyContains(Texts, TEXT("Display")) && AnyContains(Texts, TEXT("Camera")) && AnyContains(Texts, TEXT("Messages")));
	TestTrue(TEXT("...each setting and its value"), AnyContains(Texts, TEXT("Interface size")) && AnyContains(Texts, TEXT("100%")) && AnyContains(Texts, TEXT("Normal"))
		&& AnyContains(Texts, TEXT("Reduced motion")) && AnyContains(Texts, TEXT("8 s")) && AnyContains(Texts, TEXT("Wear warnings")));
	TestTrue(TEXT("...and what to know"), AnyContains(Texts, TEXT("Good to know")) && AnyContains(Texts, TEXT("apart from saved games")));
	TestTrue(TEXT("Each setting says what it changes, not only in its tooltip"), AnyContains(Texts, TEXT("The size of the whole interface")) && AnyContains(Texts, TEXT("goes straight where it is sent")));
	{
		const TSharedPtr<STextBlock> Tip = TipText(FindButton(Hud, TEXT("Settings")));
		TestTrue(TEXT("Tooltips are in the HUD's colours and size"), Tip.IsValid() && Tip->GetText().ToString().StartsWith(TEXT("Settings (O)"))
			&& Tip->GetFont().Size == 9 && Tip->GetColorAndOpacity().GetSpecifiedColor().Equals(AquariaHudTheme::Standard().Text));
	}
	TestEqual(TEXT("The Settings button closes it again"), Click(TEXT("Settings")), FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::None)));

	// Values have - and + in the panel's order: interface size, text size, camera speed, message time,
	// then the four volumes (M26), then the window and resolution (M31), quality, smoothing,
	// resolution scale and frame limit (M28).
	TestEqual(TEXT("Fourteen values have a + button"), Count(TEXT("+")), 14);
	TestEqual(TEXT("...and a - button"), Count(TEXT("-")), 14);
	TestEqual(TEXT("+ changes the window"), ClickButton(Nth(TEXT("+"), 8), TEXT("+")), Setting(EAquariaSetting::WindowMode, 1));
	TestTrue(TEXT("...while borderless's resolution cannot be changed"), Nth(TEXT("+"), 9).IsValid() && !Nth(TEXT("+"), 9)->IsEnabled() && !Nth(TEXT("-"), 9)->IsEnabled());
	TestEqual(TEXT("+ raises the graphics quality"), ClickButton(Nth(TEXT("+"), 10), TEXT("+")), Setting(EAquariaSetting::GraphicsQuality, 1));
	TestEqual(TEXT("- lowers the frame rate limit"), ClickButton(Nth(TEXT("-"), 13), TEXT("-")), Setting(EAquariaSetting::FrameRateLimit, -1));
	TestFalse(TEXT("Nothing waits to be kept, so there is no Keep"), FindButton(Hud, TEXT("Keep")).IsValid() || FindButton(Hud, TEXT("Go back")).IsValid());
	TestEqual(TEXT("+ grows the interface"), ClickButton(Nth(TEXT("+"), 0), TEXT("+")), Setting(EAquariaSetting::UiScale, 1));
	TestEqual(TEXT("- shrinks the text"), ClickButton(Nth(TEXT("-"), 1), TEXT("-")), Setting(EAquariaSetting::TextSize, -1));
	TestEqual(TEXT("+ speeds up the camera"), ClickButton(Nth(TEXT("+"), 2), TEXT("+")), Setting(EAquariaSetting::CameraSpeed, 1));
	TestEqual(TEXT("- shortens the messages"), ClickButton(Nth(TEXT("-"), 3), TEXT("-")), Setting(EAquariaSetting::MessageSeconds, -1));
	TestEqual(TEXT("- lowers the volume"), ClickButton(Nth(TEXT("-"), 4), TEXT("-")), Setting(EAquariaSetting::MasterVolume, -1));
	TestEqual(TEXT("+ raises the interface's"), ClickButton(Nth(TEXT("+"), 7), TEXT("+")), Setting(EAquariaSetting::InterfaceVolume, 1));
	// Switches show their state: high contrast, invert, reduced motion and mute off; the four messages
	// and vertical sync on.
	TestEqual(TEXT("Four switches are off"), Count(TEXT("Off")), 4);
	TestEqual(TEXT("...five on"), Count(TEXT("On")), 5);
	TestEqual(TEXT("On turns vertical sync off"), ClickButton(Nth(TEXT("On"), 4), TEXT("On")), Setting(EAquariaSetting::VSync, 1));
	TestEqual(TEXT("Off turns high contrast on"), ClickButton(Nth(TEXT("Off"), 0), TEXT("Off")), Setting(EAquariaSetting::HighContrast, 1));
	TestEqual(TEXT("Off turns reduced motion on"), ClickButton(Nth(TEXT("Off"), 2), TEXT("Off")), Setting(EAquariaSetting::ReducedMotion, 1));
	TestEqual(TEXT("On turns the wear warnings off"), ClickButton(Nth(TEXT("On"), 3), TEXT("On")), Setting(EAquariaSetting::WearWarnings, 1));
	TestEqual(TEXT("Off mutes the sound"), ClickButton(Nth(TEXT("Off"), 3), TEXT("Off")), Setting(EAquariaSetting::Mute, 1));
	const TSharedPtr<SButton> Reset = FindButton(Hud, TEXT("Reset to defaults"));
	TestTrue(TEXT("At the defaults Reset cannot be clicked"), Reset.IsValid() && !Reset->IsEnabled());

	// Settings at an end, and changed from the defaults.
	FAquariaSettings Changed;
	Changed.UiScale = AquariaSettings::MaxUiScale;
	Changed.bReducedMotion = true;
	State.Settings = AquariaSettingsView::Build(Changed, {});
	Hud->SetState(State);
	TestTrue(TEXT("At 150% the interface cannot grow"), AnyContains(Hud->CollectTexts(), TEXT("150%")) && Nth(TEXT("+"), 0).IsValid() && !Nth(TEXT("+"), 0)->IsEnabled()
		&& Nth(TEXT("-"), 0)->IsEnabled());
	TestEqual(TEXT("Reduced motion shows On"), Count(TEXT("On")), 6);
	TestTrue(TEXT("Reset can be clicked"), FindButton(Hud, TEXT("Reset to defaults")).IsValid() && FindButton(Hud, TEXT("Reset to defaults"))->IsEnabled());
	TestEqual(TEXT("Reset asks first: the first click only arms it"), Click(TEXT("Reset to defaults")), FString());
	TestTrue(TEXT("...its button asking for confirmation"), Hud->IsArmed(FAquariaHudAction::MakeResetSettings()));
	TestEqual(TEXT("...and the confirmation resets"), Click(TEXT("Confirm: Reset to defaults?")), FString(TEXT("reset settings")));

	// A display change waiting to be kept (M31): the question at the top, and its two answers.
	{
		FAquariaDisplayStatus Waiting;
		Waiting.bPending = true;
		Waiting.SecondsLeft = 9;
		Waiting.Kept.Mode = EAquariaWindowMode::Borderless;
		Waiting.Kept.Size = FIntPoint(1920, 1080);
		FAquariaSettings Tried = Changed;
		Tried.WindowMode = EAquariaWindowMode::Windowed;
		State.Settings = AquariaSettingsView::Build(Tried, {}, true, false, false, true, Waiting);
		Hud->SetState(State);
		TestTrue(TEXT("The HUD asks whether to keep the display"), AnyContains(Hud->CollectTexts(), TEXT("Keep this display? Unless you keep it, it goes back to Borderless")));
		TestEqual(TEXT("Keep keeps it, at once"), Click(TEXT("Keep")), FString(TEXT("keep display")));
		TestEqual(TEXT("Go back goes back"), Click(TEXT("Go back")), FString(TEXT("revert display")));
		TestTrue(TEXT("The keyboard begins on Keep"), Hud->BeginKeyboardNavigation() && Hud->GetFocusedControlId().StartsWith(TEXT("display:"))
			&& Hud->GetFocusedControlLabel().ToString() == TEXT("Keep"));
		Hud->EndKeyboardNavigation(false);
		State.Panel = EAquariaHudPanel::None;
		Hud->SetState(State);
		TestTrue(TEXT("The question stays with the panel closed"), AnyContains(Hud->CollectTexts(), TEXT("Keep this display?")));
		State.bHidden = true;
		Hud->SetState(State);
		const TArray<FString> Hidden = Hud->CollectTexts();
		TestTrue(TEXT("...and with the interface hidden, alone"), AnyContains(Hidden, TEXT("Keep this display?")) && AnyContains(Hidden, TEXT("Keep"))
			&& !AnyContains(Hidden, TEXT("Graphics")));
		TestEqual(TEXT("...where Keep still answers it"), Click(TEXT("Keep")), FString(TEXT("keep display")));
		State.bHidden = false;
		State.Panel = EAquariaHudPanel::Settings;
		State.Settings = AquariaSettingsView::Build(Changed, {});
		Hud->SetState(State);
		TestFalse(TEXT("Answered, it goes"), AnyContains(Hud->CollectTexts(), TEXT("Keep this display?")));
	}

	State.Settings = AquariaSettingsView::Build(Changed, { TEXT("ui_scale 7 is outside 0.8..1.5: 1.5 is used.") }, true, true);
	Hud->SetState(State);
	Texts = Hud->CollectTexts();
	TestTrue(TEXT("Problems with the file are shown"), AnyContains(Texts, TEXT("The settings file: ui_scale 7")) && AnyContains(Texts, TEXT("could not be written")));

	// The display: interface scale, text size and palette.
	const TSharedPtr<STextBlock> LabelBefore = FindText(Hud, TEXT("Interface size"));
	const float NormalSize = LabelBefore.IsValid() ? LabelBefore->GetFont().Size : 0.0f;
	TestTrue(TEXT("The label has a font size"), NormalSize > 0.0f);
	TestTrue(TEXT("...in the standard colour"), LabelBefore.IsValid() && LabelBefore->GetColorAndOpacity().GetSpecifiedColor().Equals(AquariaHudTheme::Standard().Text));
	TestTrue(TEXT("The panel is drawn in the standard colour"), AnyBorderTinted(Hud, AquariaHudTheme::Standard().Surface));
	State.Display.UiScale = 1.3;
	State.Display.TextScale = AquariaSettings::GetTextScale(EAquariaTextSize::Larger);
	State.Display.bHighContrast = true;
	Hud->SetState(State);
	TestEqual(TEXT("The interface takes the scale"), Hud->GetUiScale(), 1.3f, 1e-6f);
	const TSharedPtr<STextBlock> LabelAfter = FindText(Hud, TEXT("Interface size"));
	TestTrue(FString::Printf(TEXT("Larger text is 30%% larger (%.2f, was %.2f)"), LabelAfter.IsValid() ? LabelAfter->GetFont().Size : 0.0f, NormalSize),
		LabelAfter.IsValid() && FMath::IsNearlyEqual(LabelAfter->GetFont().Size, NormalSize * 1.3f, 0.51f));
	TestTrue(TEXT("High contrast writes it in its own colour"), LabelAfter.IsValid() && LabelAfter->GetColorAndOpacity().GetSpecifiedColor().Equals(AquariaHudTheme::HighContrast().Text));
	TestTrue(TEXT("...on its opaque panel"), AnyBorderTinted(Hud, AquariaHudTheme::HighContrast().Surface) && !AnyBorderTinted(Hud, AquariaHudTheme::Standard().Surface));
	{
		// A tooltip opens in a window of its own, outside the HUD's scale: it takes both sizes itself.
		const TSharedPtr<STextBlock> Tip = TipText(Nth(TEXT("+"), 0));
		TestTrue(FString::Printf(TEXT("A tooltip takes the text size and the interface size (%.0f pt)"), Tip.IsValid() ? Tip->GetFont().Size : 0.0f),
			Tip.IsValid() && Tip->GetFont().Size == FMath::RoundToInt32(9.0f * 1.3f * 1.3f) && Tip->GetColorAndOpacity().GetSpecifiedColor().Equals(AquariaHudTheme::HighContrast().Text));
	}

	// Laid out on a 1920 x 1080 screen at the largest sizes, nothing runs off it or under the panel.
	State.Display.UiScale = AquariaSettings::MaxUiScale;
	State.Display.TextScale = AquariaSettings::GetTextScale(EAquariaTextSize::Larger);
	Hud->SetState(State);
	TestEqual(TEXT("Before its first layout the HUD knows no width"), Hud->GetLogicalWidth(), 0.0f);
	Hud->SlatePrepass(1.0f);
	const float OneLine = static_cast<float>(Hud->GetToolbarSize().X);
	Hud->Tick(FGeometry::MakeRoot(FVector2D(1920.0, 1080.0), FSlateLayoutTransform()), 0.0, 1.0f / 60.0f);
	Hud->SlatePrepass(1.0f);
	const float Width = Hud->GetLogicalWidth();
	TestEqual(TEXT("At 150% the screen is 1280 units wide"), Width, 1280.0f, 0.01f);
	const FVector2D ToolbarSize = Hud->GetToolbarSize();
	const FVector2D StatusSize = Hud->GetStatusSize();
	const FVector2D PanelSize = Hud->GetPanelSize();
	AddInfo(FString::Printf(TEXT("At 150%% and Larger text on 1920 px: toolbar %.0f x %.0f (%.0f on one line), strip %.0f x %.0f, panel %.0f wide, of %.0f."),
		ToolbarSize.X, ToolbarSize.Y, OneLine, StatusSize.X, StatusSize.Y, PanelSize.X, Width));
	TestTrue(TEXT("The toolbar is measured"), ToolbarSize.X > 200.0 && ToolbarSize.Y > 20.0);
	TestTrue(TEXT("The toolbar fits between the margins, wrapping if it must"), ToolbarSize.X + 2.0 * 16.0 <= Width + 0.5);
	TestTrue(TEXT("The strip stays clear of the open panel"), PanelSize.X > 0.0 && StatusSize.X + PanelSize.X + 3.0 * 16.0 <= Width + 0.5);
	// With the panel closed, the strip's Settings button is the only "Settings" shown.
	State.Panel = EAquariaHudPanel::None;
	Hud->SetState(State);
	const TSharedPtr<STextBlock> StripLabel = FindText(Hud, TEXT("Settings"));
	TestTrue(TEXT("The whole HUD follows, not only the panel"), StripLabel.IsValid() && StripLabel->GetColorAndOpacity().GetSpecifiedColor().Equals(AquariaHudTheme::HighContrast().Text));

	State.Panel = EAquariaHudPanel::Settings;
	State.Display = FAquariaHudDisplay();
	Hud->SetState(State);
	const TSharedPtr<STextBlock> LabelBack = FindText(Hud, TEXT("Interface size"));
	TestTrue(TEXT("Back to the standard display, everything is as before"), Hud->GetUiScale() == 1.0f && LabelBack.IsValid() && LabelBack->GetFont().Size == NormalSize
		&& LabelBack->GetColorAndOpacity().GetSpecifiedColor().Equals(AquariaHudTheme::Standard().Text) && AnyBorderTinted(Hud, AquariaHudTheme::Standard().Surface));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudHelpTest, "Aquaria.UI.Hud.HelpPanel", AquariaTest::Flags)

bool FAquariaHudHelpTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	const FString GuidePath = TEXT("C:/Games/Aquaria/PLAYER_GUIDE.txt");
	FAquariaHudState State;
	State.bHasTank = true;
	State.Help = AquariaHelpView::Build(GuidePath, TEXT("AQUARIA 1.2.3"));
	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	Hud->SetState(State);
	auto Click = [&](const FString& Label)
	{
		const TSharedPtr<SButton> Button = FindButton(Hud, Label);
		if (!Button.IsValid())
		{
			AddError(FString::Printf(TEXT("No button \"%s\" is shown."), *Label));
			return FString();
		}
		Recorder.Calls.Reset();
		Button->SimulateClick();
		return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last();
	};
	const FString OpenHelp = FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::Help));

	TestEqual(TEXT("The strip's Help button opens the panel"), Click(TEXT("Help")), OpenHelp);
	{
		const TSharedPtr<STextBlock> Tip = TipText(FindButton(Hud, TEXT("Help")));
		TestTrue(TEXT("...and its tooltip names the key"), Tip.IsValid() && Tip->GetText().ToString().StartsWith(TEXT("Help (F1)")));
	}
	TestFalse(TEXT("The panel is closed"), AnyContains(Hud->CollectTexts(), TEXT("Getting started")));

	State.Panel = EAquariaHudPanel::Help;
	Hud->SetState(State);
	const TArray<FString> Texts = Hud->CollectTexts();
	TestTrue(TEXT("The panel shows how to begin"), AnyContains(Texts, TEXT("Getting started")) && AnyContains(Texts, TEXT("Keep the water healthy and the fish thrive")));
	TestTrue(TEXT("...each group of controls"), AnyContains(Texts, TEXT("Camera")) && AnyContains(Texts, TEXT("The aquarium")) && AnyContains(Texts, TEXT("Panels, saving and the window"))
		&& AnyContains(Texts, TEXT("Construction mode (B)")) && AnyContains(Texts, TEXT("The buttons by keyboard (after Enter)")));
	TestTrue(TEXT("...the keys beside what they do"), AnyContains(Texts, TEXT("Right mouse button + drag")) && AnyContains(Texts, TEXT("Orbit around the aquarium"))
		&& AnyContains(Texts, TEXT("F1")) && AnyContains(Texts, TEXT("This help")));
	TestTrue(TEXT("...the words the game uses"), AnyContains(Texts, TEXT("Words the game uses")) && AnyContains(Texts, *AquariaHelp::GetGlossary()[0].Term.ToString()));
	TestTrue(TEXT("...and where the player guide is"), AnyContains(Texts, *(TEXT("The player guide says more: ") + GuidePath)));
	TestTrue(TEXT("...ending with the game's version (M36)"), AnyContains(Texts, TEXT("AQUARIA 1.2.3")));
	{
		const TSharedPtr<SButton> Open = FindButton(Hud, TEXT("Open the guide"));
		TestTrue(TEXT("With the guide found, it can be opened"), Open.IsValid() && Open->IsEnabled());
	}
	TestEqual(TEXT("Open the guide asks the HUD to open it"), Click(TEXT("Open the guide")), FString(TEXT("open guide")));
	TestEqual(TEXT("The Help button closes the panel again"), Click(TEXT("Help")), FString::Printf(TEXT("panel %d"), static_cast<int32>(EAquariaHudPanel::None)));

	// Without the guide: said so, and the button cannot be used.
	State.Help = AquariaHelpView::Build(FString());
	Hud->SetState(State);
	{
		const TSharedPtr<SButton> Open = FindButton(Hud, TEXT("Open the guide"));
		TestTrue(TEXT("Without the guide, it cannot be opened"), Open.IsValid() && !Open->IsEnabled());
		TestTrue(TEXT("...and the panel says it is missing"), AnyContains(Hud->CollectTexts(), TEXT("(PLAYER_GUIDE.txt) is not with this copy of the game")));
	}

	// The keyboard reaches the chip (M25).
	TestTrue(TEXT("The keyboard can reach the Help button"), Hud->GetFocusableControlIds().ContainsByPredicate([](const FString& Id) { return Id.EndsWith(TEXT(":chip help")); }));

	// Laid out on a 1920 x 1080 screen at the largest sizes, the open Help panel leaves the strip clear.
	State.Help = AquariaHelpView::Build(GuidePath);
	State.Display.UiScale = AquariaSettings::MaxUiScale;
	State.Display.TextScale = AquariaSettings::GetTextScale(EAquariaTextSize::Larger);
	Hud->SetState(State);
	Hud->Tick(FGeometry::MakeRoot(FVector2D(1920.0, 1080.0), FSlateLayoutTransform()), 0.0, 1.0f / 60.0f);
	Hud->SlatePrepass(1.0f);
	const float Width = Hud->GetLogicalWidth();
	const FVector2D StatusSize = Hud->GetStatusSize();
	const FVector2D PanelSize = Hud->GetPanelSize();
	AddInfo(FString::Printf(TEXT("At 150%% and Larger text on 1920 px: strip %.0f x %.0f, Help panel %.0f x %.0f, of %.0f."), StatusSize.X, StatusSize.Y, PanelSize.X, PanelSize.Y, Width));
	TestTrue(TEXT("The strip stays clear of the open Help panel"), PanelSize.X > 0.0 && StatusSize.X + PanelSize.X + 3.0 * 16.0 <= Width + 0.5);
	return true;
}

namespace AquariaHudTests
{
	FKeyEvent MakeKey(const FKey& Key, bool bShift = false, bool bRepeat = false, bool bControl = false)
	{
		const FModifierKeysState Modifiers(bShift, false, bControl, false, false, false, false, false, false);
		return FKeyEvent(Key, Modifiers, 0, bRepeat, 0, 0);
	}

	/** Stands where the game's viewport does, above the HUD: records the keys that bubble up to it. */
	class SKeyCatcher : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SKeyCatcher) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			ChildSlot[InArgs._Content.Widget];
		}

		virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
		{
			Keys.Add(InKeyEvent.GetKey());
			return FReply::Handled();
		}

		TArray<FKey> Keys;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudKeyboardTest, "Aquaria.UI.Hud.KeyboardNavigation", AquariaTest::Flags)

bool FAquariaHudKeyboardTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	FAquariaHudState State;
	State.bHasTank = true;
	State.Settings = AquariaSettingsView::Build(FAquariaSettings(), {});
	State.Panel = EAquariaHudPanel::Settings;
	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	Hud->SetState(State);
	auto Press = [&](const FKey& Key, bool bShift = false, bool bRepeat = false, bool bControl = false)
	{
		Recorder.Calls.Reset();
		return Hud->HandleNavigationKey(MakeKey(Key, bShift, bRepeat, bControl));
	};
	auto LastCall = [&]() { return Recorder.Calls.IsEmpty() ? FString() : Recorder.Calls.Last(); };
	auto Focused = [&]() { return Hud->GetFocusedControlLabel().ToString(); };
	auto LineShown = [&]() { return AnyContains(Hud->CollectTexts(), TEXT("Tab or the arrows: next button")); };
	auto Setting = [](EAquariaSetting Which, int32 Direction) { return FString::Printf(TEXT("setting %d %d"), static_cast<int32>(Which), Direction); };
	/** Tabs forward until the focused button's label is Label; false if it is never reached. */
	auto TabTo = [&](const FString& Label)
	{
		for (int32 Step = 0; Step <= Hud->GetFocusableControlIds().Num(); ++Step)
		{
			if (Focused() == Label)
			{
				return true;
			}
			Press(EKeys::Tab);
		}
		return false;
	};

	// Until Enter, every key is the game's.
	TestFalse(TEXT("Before navigation the HUD takes no key"), Press(EKeys::Tab));
	TestFalse(TEXT("...nor Slate's focus"), Hud->SupportsKeyboardFocus());
	TestFalse(TEXT("...and shows no focus line"), LineShown());
	TestTrue(TEXT("...nor a focused button"), Hud->GetFocusedControlId().IsEmpty() && Focused().IsEmpty());

	TestTrue(TEXT("Navigation begins"), Hud->BeginKeyboardNavigation());
	TestTrue(TEXT("...taking the keyboard"), Hud->IsKeyboardNavigating() && Hud->SupportsKeyboardFocus());
	TestEqual(TEXT("The keyboard enters the open panel at its first setting, not its Close"), Focused(), FString(TEXT("Interface size: 100%")));
	TestTrue(TEXT("...its id names the panel"), Hud->GetFocusedControlId().StartsWith(TEXT("panel:")));
	TestTrue(TEXT("A line says what it does, as its tooltip would"), AnyContains(Hud->CollectTexts(), TEXT("Interface size: 100%. Less: The size of the whole interface")) && LineShown());

	// Every button, in reading order: the strip, the panel, the toolbar.
	const TArray<FString> Ids = Hud->GetFocusableControlIds();
	auto PartRank = [](const FString& Id) { return Id.StartsWith(TEXT("status:")) ? 0 : Id.StartsWith(TEXT("items:")) ? 1 : Id.StartsWith(TEXT("panel:")) ? 2 : Id.StartsWith(TEXT("toolbar:")) ? 3 : -1; };
	bool bOrdered = Ids.Num() > 10;
	TSet<FString> Unique;
	for (int32 Index = 0; Index < Ids.Num(); ++Index)
	{
		Unique.Add(Ids[Index]);
		bOrdered &= PartRank(Ids[Index]) >= 0 && (Index == 0 || PartRank(Ids[Index]) >= PartRank(Ids[Index - 1]));
	}
	TestTrue(FString::Printf(TEXT("%d buttons, strip first and toolbar last"), Ids.Num()), bOrdered && PartRank(Ids[0]) == 0 && PartRank(Ids.Last()) == 3);
	TestEqual(TEXT("...each with its own id"), Unique.Num(), Ids.Num());
	const int32 Start = Ids.IndexOfByKey(Hud->GetFocusedControlId());
	TArray<FString> Labels;
	for (int32 Step = 0; Step < Ids.Num(); ++Step)
	{
		Labels.Add(Focused());
		TestTrue(TEXT("Tab is the HUD's"), Press(EKeys::Tab));
	}
	TestEqual(TEXT("Tab goes round every button and back"), Hud->GetFocusedControlId(), Ids[Start]);
	TestTrue(TEXT("...the strip's Settings, the panel's Close, switches and Reset, and the toolbar's"), Labels.Contains(TEXT("Settings")) && Labels.Contains(TEXT("High contrast: Off"))
		&& Labels.Contains(TEXT("Reset to defaults")) && Labels.Contains(TEXT("Drift")) && Labels.Contains(TEXT("Hide UI")));
	TestTrue(TEXT("Shift+Tab goes back"), Press(EKeys::Tab, true) && Hud->GetFocusedControlId() == Ids[(Start - 1 + Ids.Num()) % Ids.Num()]);
	TestTrue(TEXT("Down goes on"), Press(EKeys::Down) && Hud->GetFocusedControlId() == Ids[Start]);
	TestTrue(TEXT("Up goes back"), Press(EKeys::Up) && Hud->GetFocusedControlId() == Ids[(Start - 1 + Ids.Num()) % Ids.Num()]);
	TestTrue(TEXT("Right goes on"), Press(EKeys::Right) && Hud->GetFocusedControlId() == Ids[Start]);
	{
		// The panel's Close, beside its title, comes just before its first setting; it is not in the panel's scroll box.
		const TSharedPtr<SScrollBox> SettingScroll = Hud->GetFocusedScrollBox();
		TestTrue(TEXT("The first setting is in the panel's scroll box"), SettingScroll.IsValid());
		Press(EKeys::Tab, true);
		TestTrue(TEXT("Before it, the panel's Close, outside the scroll box (it is never asked to scroll there)"),
			Focused() == TEXT("Close") && Hud->GetFocusedControlId().StartsWith(TEXT("panel:")) && !Hud->GetFocusedScrollBox().IsValid());
		Press(EKeys::Tab);
	}
	{
		// From the first button back to the last.
		while (Hud->GetFocusedControlId() != Ids[0] && Press(EKeys::Up)) {}
		TestTrue(TEXT("Left from the first button wraps to the last"), Press(EKeys::Left) && Hud->GetFocusedControlId() == Ids.Last());
		while (Hud->GetFocusedControlId() != Ids[Start] && Press(EKeys::Tab)) {}
	}

	// Enter and Space use the button, as a click does; a held key does not repeat it.
	TestTrue(TEXT("Enter is the HUD's"), Press(EKeys::Enter));
	TestEqual(TEXT("...and makes the interface smaller"), LastCall(), Setting(EAquariaSetting::UiScale, -1));
	TestTrue(TEXT("A held Enter is taken"), Press(EKeys::Enter, false, /*bRepeat*/ true));
	TestTrue(TEXT("...but does nothing"), Recorder.Calls.IsEmpty());
	Press(EKeys::Tab);
	TestTrue(TEXT("Space uses the next button: larger"), Press(EKeys::SpaceBar) && LastCall() == Setting(EAquariaSetting::UiScale, 1));

	// Other keys and chords stay the game's.
	TestFalse(TEXT("F (feed) goes on to the game"), Press(EKeys::F));
	TestFalse(TEXT("...and Ctrl+Z (undo)"), Press(EKeys::Z, false, false, /*bControl*/ true));
	TestFalse(TEXT("...and Ctrl+Tab"), Press(EKeys::Tab, false, false, true));

	// A button that cannot be used says why, and Enter leaves it.
	TestTrue(TEXT("Tab reaches Reset"), TabTo(TEXT("Reset to defaults")));
	TestTrue(TEXT("...which says it cannot be used now, and why"), AnyContains(Hud->CollectTexts(), TEXT("Reset to defaults (unavailable). Every setting is at its default.")));
	Recorder.Sounds.Reset();
	TestTrue(TEXT("Enter on it does nothing"), Press(EKeys::Enter) && Recorder.Calls.IsEmpty());
	TestTrue(TEXT("...but sounds refused (M26)"), Recorder.Sounds == TArray<EAquariaSynthCue>({ EAquariaSynthCue::Refuse }));

	// A new state keeps the place: Reset can now be used, and asks first.
	FAquariaSettings Changed;
	Changed.bReducedMotion = true;
	State.Settings = AquariaSettingsView::Build(Changed, {});
	const FString ResetId = Hud->GetFocusedControlId();
	Hud->SetState(State);
	TestEqual(TEXT("The keyboard stays on Reset through the rebuild"), Hud->GetFocusedControlId(), ResetId);
	Recorder.Sounds.Reset();
	TestTrue(TEXT("Enter arms it"), Press(EKeys::Enter) && Recorder.Calls.IsEmpty() && Hud->IsArmed(FAquariaHudAction::MakeResetSettings()));
	TestTrue(TEXT("...which sounds armed"), Recorder.Sounds == TArray<EAquariaSynthCue>({ EAquariaSynthCue::Arm }));
	TestEqual(TEXT("...still on it, now asking"), Focused(), FString(TEXT("Confirm: Reset to defaults?")));
	TestTrue(TEXT("...which the line says"), AnyContains(Hud->CollectTexts(), TEXT("Confirm: Reset to defaults? Put every setting back")) && AnyContains(Hud->CollectTexts(), TEXT("press Enter, to confirm")));
	TestTrue(TEXT("Enter again resets"), Press(EKeys::Enter) && LastCall() == TEXT("reset settings"));
	TestTrue(TEXT("...with a click"), Recorder.Sounds == TArray<EAquariaSynthCue>({ EAquariaSynthCue::Arm, EAquariaSynthCue::Click }));

	// A value changed in place: the button and its name follow it.
	while (Hud->GetFocusedControlId() != Ids[Start] && Press(EKeys::Tab)) {}
	const int32 Replacements = Hud->GetReplacementCount();
	FAquariaSettings Larger = Changed;
	Larger.UiScale = 1.1;
	State.Settings = AquariaSettingsView::Build(Larger, {});
	Hud->SetState(State);
	TestEqual(TEXT("The panel is updated in place"), Hud->GetReplacementCount(), Replacements);
	TestTrue(TEXT("...the keyboard stays on the button"), Hud->GetFocusedControlId() == Ids[Start]);
	TestEqual(TEXT("...whose name shows the new value"), Focused(), FString(TEXT("Interface size: 110%")));

	// The panel closes under the keyboard: it goes to the toolbar.
	State.Panel = EAquariaHudPanel::None;
	Hud->SetState(State);
	TestTrue(TEXT("With the panel closed the keyboard is on the toolbar"), Hud->IsKeyboardNavigating() && Hud->GetFocusedControlId().StartsWith(TEXT("toolbar:")));

	// Hiding the UI ends navigation; Esc ends it too, by the player's choice.
	State.bHidden = true;
	Hud->SetState(State);
	TestTrue(TEXT("Hiding the UI ends navigation"), !Hud->IsKeyboardNavigating() && !LineShown());
	TestFalse(TEXT("...and it cannot begin while hidden"), Hud->BeginKeyboardNavigation());
	State.bHidden = false;
	Hud->SetState(State);
	TestTrue(TEXT("Shown again, it begins on the toolbar"), Hud->BeginKeyboardNavigation() && Hud->GetFocusedControlId().StartsWith(TEXT("toolbar:")));
	TestTrue(TEXT("Esc is the HUD's"), Press(EKeys::Escape));
	TestTrue(TEXT("...and gives the keyboard back"), !Hud->IsKeyboardNavigating() && !LineShown() && Hud->GetFocusedControlId().IsEmpty());
	TestFalse(TEXT("Esc after that is the game's"), Press(EKeys::Escape));

	// Construction: its items come between the strip and the panel.
	State.Construction.bActive = true;
	FAquariaScapeCategoryView& Rocks = State.Construction.Categories.AddDefaulted_GetRef();
	Rocks.Title = FText::FromString(TEXT("Rocks"));
	Rocks.Items.SetNum(2);
	Rocks.Items[0].DefinitionId = TEXT("rock_a");
	Rocks.Items[0].Name = FText::FromString(TEXT("Rock A"));
	Rocks.Items[1].DefinitionId = TEXT("rock_b");
	Rocks.Items[1].Name = FText::FromString(TEXT("Rock B"));
	Hud->SetState(State);
	const TArray<FString> BuildIds = Hud->GetFocusableControlIds();
	const int32 FirstItem = BuildIds.IndexOfByPredicate([](const FString& Id) { return Id.StartsWith(TEXT("items:")); });
	TestTrue(TEXT("Construction's items are reached after the strip"), FirstItem > 0 && BuildIds[FirstItem - 1].StartsWith(TEXT("status:"))
		&& BuildIds.ContainsByPredicate([](const FString& Id) { return Id == TEXT("items:card rock_b"); }));
	TestTrue(TEXT("Navigation begins in construction"), Hud->BeginKeyboardNavigation());
	TestTrue(TEXT("Tab reaches Rock B"), TabTo(TEXT("Rock B")));
	TestTrue(TEXT("...and Enter takes it in hand"), Press(EKeys::Enter) && LastCall() == TEXT("place rock_b"));
	Hud->EndKeyboardNavigation();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaHudKeyboardRoutingTest, "Aquaria.UI.Hud.KeyboardFocusRouting", AquariaTest::Flags)

bool FAquariaHudKeyboardRoutingTest::RunTest(const FString& Parameters)
{
	using namespace AquariaHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddError(TEXT("This test needs Slate's application, which this run does not have."));
		return false;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	FAquariaHudState State;
	State.bHasTank = true;
	State.Settings = AquariaSettingsView::Build(FAquariaSettings(), {});
	State.Panel = EAquariaHudPanel::Settings;
	FRecorder Recorder;
	const TSharedRef<SAquariaHud> Hud = SNew(SAquariaHud, Recorder.MakeCallbacks()).ConfirmDelaySeconds(0.0);
	Hud->SetState(State);

	// The HUD in a window of its own that Slate knows, under a widget standing for the game's viewport.
	const TSharedRef<SKeyCatcher> Game = SNew(SKeyCatcher)[Hud];
	const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(FVector2D(1920.0, 1080.0));
	Window->SetContent(Game);
	Slate.RegisterVirtualWindow(Window);
	ON_SCOPE_EXIT
	{
		Hud->EndKeyboardNavigation(false);
		if (Hud->HasAnyUserFocus().IsSet())
		{
			Slate.ClearAllUserFocus(EFocusCause::Cleared);
		}
		Slate.UnregisterVirtualWindow(Window);
	};
	Window->SlatePrepass(1.0f);

	TestTrue(TEXT("Navigation begins"), Hud->BeginKeyboardNavigation());
	TestTrue(TEXT("...with Slate's keyboard focus on the HUD"), Hud->HasKeyboardFocus());
	const FString Start = Hud->GetFocusedControlId();
	TestTrue(TEXT("Tab through Slate is the HUD's"), Slate.ProcessKeyDownEvent(MakeKey(EKeys::Tab)));
	TestTrue(TEXT("...and moves the keyboard on"), !Start.IsEmpty() && Hud->GetFocusedControlId() != Start);
	TestTrue(TEXT("Shift+Tab through Slate moves it back"), Slate.ProcessKeyDownEvent(MakeKey(EKeys::Tab, true)) && Hud->GetFocusedControlId() == Start);
	Recorder.Calls.Reset();
	TestTrue(TEXT("Enter through Slate uses the button"), Slate.ProcessKeyDownEvent(MakeKey(EKeys::Enter))
		&& Recorder.Calls.Num() == 1 && Recorder.Calls[0] == FString::Printf(TEXT("setting %d -1"), static_cast<int32>(EAquariaSetting::UiScale)));
	TestTrue(TEXT("None of the HUD's keys went on to the game"), Game->Keys.IsEmpty());
	TestTrue(TEXT("A key that is not the HUD's goes on up to the game"), Slate.ProcessKeyDownEvent(MakeKey(EKeys::F)) && Game->Keys.Num() == 1 && Game->Keys[0] == EKeys::F);
	TestTrue(TEXT("...and so does Ctrl+Z"), Slate.ProcessKeyDownEvent(MakeKey(EKeys::Z, false, false, true)) && Game->Keys.Num() == 2 && Game->Keys[1] == EKeys::Z);
	TestTrue(TEXT("...and the HUD keeps the keyboard"), Hud->HasKeyboardFocus() && Hud->IsKeyboardNavigating());
	TestTrue(TEXT("Esc through Slate gives it back"), Slate.ProcessKeyDownEvent(MakeKey(EKeys::Escape)) && !Hud->IsKeyboardNavigating() && Game->Keys.Num() == 2);

	// Painted (making the draw elements needs no renderer; painting also ticks the widgets, which
	// scrolls a scroll box to the button asked for), at 125% in a short window so the panel scrolls.
	State.Display.UiScale = 1.25;
	Hud->SetState(State);
	Window->Resize(FVector2D(1280.0, 560.0));
	auto Paint = [&]()
	{
		Window->SlatePrepass(1.0f);
		FSlateWindowElementList Elements(Window);
		Window->PaintWindow(Slate.GetCurrentTime(), 1.0f / 60.0f, Elements, FWidgetStyle(), true);
	};
	auto Near = [](const FSlateRect& A, const FSlateRect& B)
	{
		return A.IsValid() && B.IsValid() && FMath::IsNearlyEqual(A.Left, B.Left, 0.5f) && FMath::IsNearlyEqual(A.Top, B.Top, 0.5f)
			&& FMath::IsNearlyEqual(A.Right, B.Right, 0.5f) && FMath::IsNearlyEqual(A.Bottom, B.Bottom, 0.5f);
	};
	auto Within = [](const FSlateRect& Inner, const FSlateRect& Outer)
	{
		return Inner.IsValid() && Outer.IsValid() && Inner.Left >= Outer.Left - 0.5f && Inner.Top >= Outer.Top - 0.5f && Inner.Right <= Outer.Right + 0.5f && Inner.Bottom <= Outer.Bottom + 0.5f;
	};
	auto Describe = [](const FSlateRect& Rect) { return FString::Printf(TEXT("(%.0f, %.0f)-(%.0f, %.0f)"), Rect.Left, Rect.Top, Rect.Right, Rect.Bottom); };
	TestTrue(TEXT("Navigation begins again"), Hud->BeginKeyboardNavigation() && Hud->HasKeyboardFocus());
	Paint();
	{
		TArray<TSharedRef<SButton>> Minus;
		FindButtons(Hud, TEXT("-"), Minus);
		const FSlateRect Button = Minus.Num() > 0 ? Minus[0]->GetPaintSpaceGeometry().GetRenderBoundingRect() : FSlateRect();
		TestTrue(FString::Printf(TEXT("The ring goes round the first setting's button %s, where it was painted %s"), *Describe(Hud->GetLastFocusRing()), *Describe(Button)),
			Near(Hud->GetLastFocusRing(), Button));
		TestTrue(TEXT("...within the panel's scroll box, which clips it"), Within(Hud->GetLastFocusRing(), Hud->GetLastFocusRingClip()));
	}
	{
		// The last button of the panel, below the fold: the scroll box brings it into view.
		for (int32 Step = 0; Step < 100 && Hud->GetFocusedControlLabel().ToString() != TEXT("Reset to defaults"); ++Step)
		{
			Hud->HandleNavigationKey(MakeKey(EKeys::Tab));
		}
		const TSharedPtr<SScrollBox> Scroll = Hud->GetFocusedScrollBox();
		// A few frames: the layout settles a frame after the panel's texts learn their width.
		for (int32 Frame = 0; Frame < 4; ++Frame)
		{
			Paint();
		}
		const TSharedPtr<SButton> Reset = FindButton(Hud, TEXT("Reset to defaults"));
		const FSlateRect Button = Reset.IsValid() ? Reset->GetPaintSpaceGeometry().GetRenderBoundingRect() : FSlateRect();
		AddInfo(FString::Printf(TEXT("Panel scrolled to %.0f of %.0f; ring %s, clip %s."), Scroll ? Scroll->GetScrollOffset() : -1.0f, Scroll ? Scroll->GetScrollOffsetOfEnd() : -1.0f,
			*Describe(Hud->GetLastFocusRing()), *Describe(Hud->GetLastFocusRingClip())));
		TestTrue(TEXT("The panel is taller than its space here"), Scroll.IsValid() && Scroll->GetScrollOffsetOfEnd() > 1.0f);
		TestTrue(TEXT("...so it scrolled to Reset"), Scroll.IsValid() && Scroll->GetScrollOffset() > 1.0f);
		TestTrue(TEXT("...and the ring goes round it, in view"), Near(Hud->GetLastFocusRing(), Button) && Within(Hud->GetLastFocusRing(), Hud->GetLastFocusRingClip()));
	}
	{
		// The panel's Close, above its scroll box: ringed, unclipped, never scrolled to.
		for (int32 Step = 0; Step < 100 && Hud->GetFocusedControlLabel().ToString() != TEXT("Close"); ++Step)
		{
			Hud->HandleNavigationKey(MakeKey(EKeys::Tab));
		}
		Paint();
		Paint();
		const TSharedPtr<SButton> Close = FindButton(Hud, TEXT("Close"));
		const FSlateRect Button = Close.IsValid() ? Close->GetPaintSpaceGeometry().GetRenderBoundingRect() : FSlateRect();
		TestTrue(FString::Printf(TEXT("The ring goes round the panel's Close %s"), *Describe(Button)), Near(Hud->GetLastFocusRing(), Button) && !Hud->GetLastFocusRingClip().IsValid());
	}
	TestTrue(TEXT("Slate draws no focus rectangle of its own round the HUD"), Hud->GetFocusBrush() == nullptr);

	// The keyboard taken elsewhere (a click on the aquarium focuses the viewport) ends navigation.
	Slate.ClearKeyboardFocus(EFocusCause::Mouse);
	TestTrue(TEXT("Losing the focus ends navigation"), !Hud->IsKeyboardNavigating());
	Paint();
	TestFalse(TEXT("...and the ring is gone"), Hud->GetLastFocusRing().IsValid());
	TestFalse(TEXT("...and the HUD no longer takes it"), Hud->SupportsKeyboardFocus());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
