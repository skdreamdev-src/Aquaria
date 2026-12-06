#include "UI/AquariaHUD.h"

#include "Aquaria.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "Core/AquariaPlayerController.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "TimerManager.h"
#include "UI/AquariaDebugText.h"
#include "UI/AquariaUIFormat.h"

#define LOCTEXT_NAMESPACE "AquariaHUD"

AAquariaHUD::AAquariaHUD()
{
	// The panels replace the debug overlay; F3 still shows it.
	SetOverlayVisible(false);
}

UAquariaSimulationSubsystem* AAquariaHUD::GetSimulation() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

void AAquariaHUD::BeginPlay()
{
	Super::BeginPlay();

	if (UAquariaSimulationSubsystem* Simulation = GetSimulation())
	{
		UISteppedHandle = Simulation->OnTankStepped.AddUObject(this, &AAquariaHUD::HandleUIStepped);
		UIChangedHandle = Simulation->OnTankChanged.AddUObject(this, &AAquariaHUD::HandleUIChanged);
		UIFedHandle = Simulation->OnTankFed.AddUObject(this, &AAquariaHUD::HandleUIFed);
		UIClockHandle = Simulation->OnClockChanged.AddUObject(this, &AAquariaHUD::MarkUIDirty);
	}
	CreateHudWidget();
	GetWorldTimerManager().SetTimer(RefreshTimer, this, &AAquariaHUD::HandleRefreshTimer, FMath::Max(RefreshIntervalSeconds, 0.05f), true);
	RefreshNow();
}

void AAquariaHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(RefreshTimer);
	if (UAquariaSimulationSubsystem* Simulation = GetSimulation())
	{
		Simulation->OnTankStepped.Remove(UISteppedHandle);
		Simulation->OnTankChanged.Remove(UIChangedHandle);
		Simulation->OnTankFed.Remove(UIFedHandle);
		Simulation->OnClockChanged.Remove(UIClockHandle);
	}
	UISteppedHandle.Reset();
	UIChangedHandle.Reset();
	UIFedHandle.Reset();
	UIClockHandle.Reset();
	RemoveHudWidget();
	Super::EndPlay(EndPlayReason);
}

void AAquariaHUD::CreateHudWidget()
{
	if (HudWidget || !FSlateApplication::IsInitialized())
	{
		return;
	}

	// The widget may outlive this actor briefly (Slate releases it later): call back through a weak pointer.
	const TWeakObjectPtr<AAquariaHUD> WeakThis(this);
	FAquariaHudCallbacks Callbacks;
	Callbacks.OpenPanel = [WeakThis](EAquariaHudPanel NewPanel)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->OpenPanel(NewPanel); }
	};
	Callbacks.Feed = [WeakThis]()
	{
		AAquariaHUD* Hud = WeakThis.Get();
		AAquariaPlayerController* Controller = Hud ? Cast<AAquariaPlayerController>(Hud->GetOwningPlayerController()) : nullptr;
		if (Controller && !Controller->FeedFocusedTank())
		{
			Hud->ShowFeedback(LOCTEXT("FeedNoTank", "Nothing to feed: no running aquarium in view."));
		}
	};
	Callbacks.TogglePause = [WeakThis]()
	{
		AAquariaHUD* Hud = WeakThis.Get();
		if (AAquariaPlayerController* Controller = Hud ? Cast<AAquariaPlayerController>(Hud->GetOwningPlayerController()) : nullptr) { Controller->TogglePause(); }
	};
	Callbacks.SetSpeed = [WeakThis](int32 Index)
	{
		AAquariaHUD* Hud = WeakThis.Get();
		if (AAquariaPlayerController* Controller = Hud ? Cast<AAquariaPlayerController>(Hud->GetOwningPlayerController()) : nullptr) { Controller->SetTimeScalePreset(Index); }
	};
	Callbacks.HideUI = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SetUIHidden(true); }
	};
	Callbacks.SelectFish = [WeakThis](const FGuid& FishId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SelectFish(FishId); }
	};
	Callbacks.CleanMedia = [WeakThis](const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->CleanMedia(FilterId, SlotId, Method); }
	};
	Callbacks.ChangeWater = [WeakThis](double Fraction)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ChangeWater(Fraction); }
	};

	HudWidget = SNew(SAquariaHud, MoveTemp(Callbacks));

	// Headless runs (tests, commandlets) have no game viewport: the widget then exists but is not shown.
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		Viewport->AddViewportWidgetContent(HudWidget.ToSharedRef(), 10);
		WidgetViewport = Viewport;
	}
}

void AAquariaHUD::RemoveHudWidget()
{
	if (HudWidget)
	{
		if (UGameViewportClient* Viewport = WidgetViewport.Get())
		{
			Viewport->RemoveViewportWidgetContent(HudWidget.ToSharedRef());
		}
		HudWidget.Reset();
	}
	WidgetViewport.Reset();
}

void AAquariaHUD::HandleRefreshTimer()
{
	if (!Feedback.IsEmpty() && FPlatformTime::Seconds() - FeedbackShownAtSeconds > FeedbackSeconds)
	{
		Feedback = FText::GetEmpty();
		bUIDirty = true;
	}
	if (bUIDirty)
	{
		RefreshNow();
	}
}

void AAquariaHUD::RefreshNow()
{
	HudState = BuildHudState();
	bUIDirty = false;
	if (HudWidget)
	{
		HudWidget->SetState(HudState);
	}
}

void AAquariaHUD::RecordWater(const FGuid& TankId)
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const FAquariaTankState* Tank = Simulation ? Simulation->FindTank(TankId) : nullptr;
	if (Tank)
	{
		WaterHistories.FindOrAdd(TankId).Record(FAquariaWaterSample::FromTank(*Tank, Simulation->GetTuning()));
	}
	else
	{
		WaterHistories.Remove(TankId);
	}
}

void AAquariaHUD::HandleUIStepped(const FGuid& TankId, const FAquariaStepReport& Report)
{
	RecordWater(TankId);
	MarkUIDirty();
}

void AAquariaHUD::HandleUIChanged(const FGuid& TankId)
{
	RecordWater(TankId);
	MarkUIDirty();
}

void AAquariaHUD::HandleUIFed(const FGuid& TankId, const FAquariaFeedResult& Result)
{
	const AAquariaTankActor* Tank = GetViewedTank();
	if (Tank && Tank->GetActiveTankId() == TankId)
	{
		using namespace AquariaUIFormat;
		ShowFeedback(FText::Format(LOCTEXT("Fed", "Fed {0} mg: {1} mg eaten, {2} mg left over (it clouds the water and decays into ammonia)."),
			Number(Result.FoodMg, 0), Number(Result.EatenMg, 0), Number(Result.UneatenMg, 0)));
	}
	MarkUIDirty();
}

void AAquariaHUD::ShowFeedback(const FText& Text)
{
	Feedback = Text;
	FeedbackShownAtSeconds = FPlatformTime::Seconds();
	MarkUIDirty();
}

void AAquariaHUD::OpenPanel(EAquariaHudPanel NewPanel)
{
	Panel = NewPanel;
	RefreshNow();
}

void AAquariaHUD::CyclePanel()
{
	switch (Panel)
	{
	case EAquariaHudPanel::None:       OpenPanel(EAquariaHudPanel::Water); break;
	case EAquariaHudPanel::Water:      OpenPanel(EAquariaHudPanel::Filtration); break;
	case EAquariaHudPanel::Filtration: OpenPanel(EAquariaHudPanel::Fish); break;
	default:                           OpenPanel(EAquariaHudPanel::None); break;
	}
}

void AAquariaHUD::SetUIHidden(bool bHide)
{
	bUIHidden = bHide;
	RefreshNow();
}

void AAquariaHUD::SelectFish(const FGuid& FishId)
{
	SelectedFish = FishId;
	if (FishId.IsValid())
	{
		Panel = EAquariaHudPanel::Fish;
		bUIHidden = false;
	}
	RefreshNow();
}

bool AAquariaHUD::CleanMedia(const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Tank && Simulation ? Tank->GetSimulationState() : nullptr;
	const FAquariaFilterState* Filter = State ? State->FindFilter(FilterId) : nullptr;
	const FAquariaMediaSlotState* Slot = Filter ? Filter->MediaSlots.FindByPredicate([&SlotId](const FAquariaMediaSlotState& S) { return S.SlotId == SlotId; }) : nullptr;
	if (!Slot)
	{
		ShowFeedback(LOCTEXT("CleanNotFound", "That filter medium is not in the aquarium in view."));
		return false;
	}
	// Chemical media are not simulated yet: the panel offers no actions for them, and none are taken.
	const TArray<FAquariaMediaActionView> Actions = AquariaFilterView::GetActions(Slot->Process, Simulation->GetTuning());
	const FAquariaMediaActionView* Action = Actions.FindByPredicate([Method](const FAquariaMediaActionView& A) { return A.Method == Method; });
	if (!Action)
	{
		ShowFeedback(FText::Format(LOCTEXT("CleanNotOffered", "{0} cannot be maintained yet."), NameFromId(Slot->MediaId)));
		return false;
	}
	const FText MediaName = NameFromId(Slot->MediaId);
	if (!Simulation->CleanFilterMedia(Tank->GetActiveTankId(), FilterId, SlotId, Method))
	{
		ShowFeedback(FText::Format(LOCTEXT("CleanFailed", "{0} could not be maintained."), MediaName));
		return false;
	}
	ShowFeedback(FText::Format(LOCTEXT("Cleaned", "{0}: {1}. {2}"), MediaName, Action->Label, Action->Consequence));
	RefreshNow();
	return true;
}

bool AAquariaHUD::ChangeWater(double Fraction)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	if (!Simulation || !Tank || !Tank->IsRunningInSimulation() || !Simulation->ChangeWater(Tank->GetActiveTankId(), Fraction))
	{
		ShowFeedback(LOCTEXT("ChangeFailed", "No water was changed: no running aquarium in view."));
		return false;
	}
	FText Result = FText::Format(LOCTEXT("Changed", "Changed {0} of the water: the same share of ammonia, nitrite, nitrate and particles went with it."),
		AquariaUIFormat::Percent(Fraction));
	const double SourceNitrateNO3 = Simulation->GetTuning().SourceWaterNitrateMgNPerL * AquariaUnits::NitrogenToNitrateNO3;
	if (SourceNitrateNO3 > 0.0)
	{
		Result = FText::Format(LOCTEXT("ChangedSourceNitrate", "{0} The new water brings {1} mg/L of nitrate from its source."), Result, AquariaUIFormat::Compact(SourceNitrateNO3, 1));
	}
	ShowFeedback(Result);
	RefreshNow();
	return true;
}

FAquariaHudState AAquariaHUD::BuildHudState() const
{
	FAquariaHudState State;
	State.Panel = Panel;
	State.bHidden = bUIHidden;
	State.Feedback = Feedback;
	State.ControlsHint = FText::FromString(AquariaDebugText::GetControlsHelp());
	for (const double Preset : AAquariaPlayerController::TimeScalePresets)
	{
		State.SpeedLabels.Add(FText::FromString(AquariaDebugText::FormatTimeScale(Preset).Replace(TEXT("game "), TEXT(""))));
	}

	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (Simulation)
	{
		State.bPaused = Simulation->IsPaused();
		State.Speed = FText::FromString(AquariaDebugText::FormatTimeScale(Simulation->GetTimeScale()));
		for (int32 Index = 0; Index < FAquariaInputSet::NumTimeScalePresets; ++Index)
		{
			if (AAquariaPlayerController::TimeScalePresets[Index] == Simulation->GetTimeScale())
			{
				State.SpeedPreset = Index;
			}
		}
	}

	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* TankState = Tank && Simulation ? Tank->GetSimulationState() : nullptr;
	if (Tank)
	{
		for (const FString& Error : Tank->GetConfigurationErrors())
		{
			State.Problems.Add(FText::FromString(Error));
		}
	}

	// Species definitions the tank's fish may belong to.
	TArray<const UAquariaSpeciesDefinition*> Species;
	if (const UAquariaFishSchoolComponent* School = Tank ? Tank->GetFishSchool() : nullptr)
	{
		for (int32 Index = 0; Index < School->GetSpeciesCount(); ++Index)
		{
			if (const UAquariaSpeciesDefinition* Definition = School->GetSpecies(Index))
			{
				Species.AddUnique(Definition);
			}
		}
	}

	FAquariaWaterViewInput WaterInput;
	FAquariaFiltrationViewInput FilterInput;
	FAquariaFishViewInput FishInput;
	if (TankState)
	{
		State.bHasTank = true;
		State.TankName = FText::FromString(Tank->GetActorNameOrLabel());
		State.Clock = FText::FromString(AquariaDebugText::FormatGameTime(TankState->SimTimeSeconds));

		WaterInput.Tank = TankState;
		WaterInput.Tuning = &Simulation->GetTuning();
		WaterInput.Guidance = &Simulation->GetWaterGuidance();
		WaterInput.History = WaterHistories.Find(Tank->GetActiveTankId());
		// Only species with fish in the tank set the temperature and pH targets.
		for (const UAquariaSpeciesDefinition* Definition : Species)
		{
			if (TankState->Fish.ContainsByPredicate([Definition](const FAquariaFishState& Fish) { return Fish.SpeciesId == Definition->SpeciesId; }))
			{
				WaterInput.Species.Add(Definition);
			}
		}

		FilterInput.Tank = TankState;
		FilterInput.Tuning = &Simulation->GetTuning();
		FilterInput.LastReport = Simulation->FindLastReport(Tank->GetActiveTankId());
		FilterInput.StepSeconds = Simulation->GetClock().StepSeconds;
		FilterInput.TankName = State.TankName;
		if (const UAquariaFilterComponent* FilterComponent = Tank->GetFilter())
		{
			FilterInput.Models.Add(FilterComponent->FilterModel);
		}

		FishInput.Tank = TankState;
		FishInput.Guidance = &Simulation->GetWaterGuidance();
		FishInput.Species = Species;
	}
	State.Water = AquariaWaterView::Build(WaterInput);
	State.Filtration = AquariaFilterView::Build(FilterInput);
	State.FishList = AquariaFishView::BuildList(FishInput);
	State.FishDetail = AquariaFishView::BuildDetail(FishInput, SelectedFish);
	return State;
}

#undef LOCTEXT_NAMESPACE
