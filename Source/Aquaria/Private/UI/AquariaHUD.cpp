#include "UI/AquariaHUD.h"

#include "Aquaria.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Core/AquariaPlayerController.h"
#include "AquariaTankSimulator.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Save/AquariaSaveSubsystem.h"
#include "Scape/AquariaConstructionComponent.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "TimerManager.h"
#include "UI/AquariaDebugText.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaPlantView.h"
#include "UI/AquariaUIFormat.h"

#define LOCTEXT_NAMESPACE "AquariaHUD"

namespace AquariaEquipmentViewImplHud
{
	/** A heater's name: its definition's, or one made from its model id. */
	FText HeaterName(const AAquariaTankActor& Tank, FName ModelId)
	{
		const UAquariaHeaterDefinition* Model = Tank.FindHeaterDefinition(ModelId);
		return Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : AquariaUIFormat::NameFromId(ModelId);
	}

	/** A light's name, as HeaterName. */
	FText LightName(const AAquariaTankActor& Tank, FName ModelId)
	{
		const UAquariaLightDefinition* Model = Tank.FindLightDefinition(ModelId);
		return Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : AquariaUIFormat::NameFromId(ModelId);
	}

	/** An air pump's name, as HeaterName. */
	FText AirPumpName(const AAquariaTankActor& Tank, FName ModelId)
	{
		const UAquariaAirPumpDefinition* Model = Tank.FindAirPumpDefinition(ModelId);
		return Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : AquariaUIFormat::NameFromId(ModelId);
	}
}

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

UAquariaConstructionComponent* AAquariaHUD::GetConstruction() const
{
	const AAquariaPlayerController* Controller = Cast<AAquariaPlayerController>(GetOwningPlayerController());
	return Controller ? Controller->GetConstruction() : nullptr;
}

void AAquariaHUD::HandleConstructionMessage(const FText& Message)
{
	ShowFeedback(Message);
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
		UIReplacedHandle = Simulation->OnTankReplaced.AddUObject(this, &AAquariaHUD::HandleUIReplaced);
	}
	if (UAquariaConstructionComponent* Construction = GetConstruction())
	{
		BoundConstruction = Construction;
		ConstructionChangedHandle = Construction->OnChanged.AddUObject(this, &AAquariaHUD::MarkUIDirty);
		ConstructionMessageHandle = Construction->OnMessage.AddUObject(this, &AAquariaHUD::HandleConstructionMessage);
	}
	CreateHudWidget();
	GetWorldTimerManager().SetTimer(RefreshTimer, this, &AAquariaHUD::HandleRefreshTimer, FMath::Max(RefreshIntervalSeconds, 0.05f), true);
	ShowSaveHint();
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
		Simulation->OnTankReplaced.Remove(UIReplacedHandle);
	}
	if (UAquariaConstructionComponent* Construction = BoundConstruction.Get())
	{
		Construction->OnChanged.Remove(ConstructionChangedHandle);
		Construction->OnMessage.Remove(ConstructionMessageHandle);
	}
	BoundConstruction.Reset();
	ConstructionChangedHandle.Reset();
	ConstructionMessageHandle.Reset();
	UIReplacedHandle.Reset();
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
	Callbacks.ReplaceMedia = [WeakThis](const FGuid& FilterId, const FGuid& SlotId, FName MediaId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ReplaceMedia(FilterId, SlotId, MediaId); }
	};
	Callbacks.ChangeWater = [WeakThis](double Fraction)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ChangeWater(Fraction); }
	};
	Callbacks.Save = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SaveGame(); }
	};
	Callbacks.Load = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->LoadGame(); }
	};
	// Construction requests show their result at once, not at the next timed refresh.
	Callbacks.ToggleBuild = [WeakThis]()
	{
		AAquariaHUD* Hud = WeakThis.Get();
		if (AAquariaPlayerController* Controller = Hud ? Cast<AAquariaPlayerController>(Hud->GetOwningPlayerController()) : nullptr)
		{
			Controller->ToggleConstruction();
			Hud->RefreshNow();
		}
	};
	Callbacks.PlaceItem = [WeakThis](FName DefinitionId)
	{
		AAquariaHUD* Hud = WeakThis.Get();
		if (UAquariaConstructionComponent* Construction = Hud ? Hud->GetConstruction() : nullptr)
		{
			Construction->BeginPlacing(DefinitionId);
			Hud->RefreshNow();
		}
	};
	Callbacks.BuildCommand = [WeakThis](EAquariaBuildCommand Command)
	{
		AAquariaHUD* Hud = WeakThis.Get();
		if (UAquariaConstructionComponent* Construction = Hud ? Hud->GetConstruction() : nullptr)
		{
			Construction->Execute(Command);
			Hud->RefreshNow();
		}
	};

	Callbacks.TrimPlant = [WeakThis](const FGuid& ItemId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->TrimPlant(ItemId); }
	};
	Callbacks.TrimAllPlants = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->TrimAllPlants(); }
	};
	Callbacks.ScrubGlass = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ScrubGlass(); }
	};
	Callbacks.RemoveDeadFish = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->RemoveDeadFish(); }
	};
	Callbacks.AddBuffer = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->AddBuffer(); }
	};
	Callbacks.SetHeaterSetpoint = [WeakThis](const FGuid& HeaterId, double SetpointC)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SetHeaterSetpoint(HeaterId, SetpointC); }
	};
	Callbacks.ToggleHeater = [WeakThis](const FGuid& HeaterId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ToggleHeater(HeaterId); }
	};
	Callbacks.ReplaceHeater = [WeakThis](const FGuid& HeaterId, FName ModelId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ReplaceHeater(HeaterId, ModelId); }
	};
	Callbacks.SetLightTimer = [WeakThis](const FGuid& LightId, double OnHour, double OffHour)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SetLightTimer(LightId, OnHour, OffHour); }
	};
	Callbacks.ToggleLight = [WeakThis](const FGuid& LightId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ToggleLight(LightId); }
	};
	Callbacks.ReplaceLight = [WeakThis](const FGuid& LightId, FName ModelId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ReplaceLight(LightId, ModelId); }
	};
	Callbacks.SetAirPumpMode = [WeakThis](const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SetAirPumpMode(AirPumpId, Mode); }
	};
	Callbacks.ReplaceAirPump = [WeakThis](const FGuid& AirPumpId, FName ModelId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ReplaceAirPump(AirPumpId, ModelId); }
	};
	Callbacks.ReplaceFilter = [WeakThis](const FGuid& FilterId, FName ModelId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ReplaceFilter(FilterId, ModelId); }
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
		bFeedbackWhenHidden = false;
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
	if (!Report.Deaths.IsEmpty())
	{
		ShowDeaths(TankId, Report);
	}
	MarkUIDirty();
}

void AAquariaHUD::ShowDeaths(const FGuid& TankId, const FAquariaStepReport& Report)
{
	const AAquariaTankActor* Tank = GetViewedTank();
	if (!Tank || Tank->GetActiveTankId() != TankId)
	{
		return;
	}
	// Name the species as the fish panel does.
	const UAquariaFishSchoolComponent* School = Tank->GetFishSchool();
	auto SpeciesName = [School](FName SpeciesId)
	{
		for (int32 Index = 0; School && Index < School->GetSpeciesCount(); ++Index)
		{
			const UAquariaSpeciesDefinition* Definition = School->GetSpecies(Index);
			if (Definition && Definition->SpeciesId == SpeciesId && !Definition->CommonName.IsEmpty())
			{
				return Definition->CommonName;
			}
		}
		return AquariaUIFormat::NameFromId(SpeciesId);
	};
	const FAquariaDeadFish& First = Report.Deaths[0];
	const bool bSameCause = !Report.Deaths.ContainsByPredicate([&First](const FAquariaDeadFish& Dead) { return Dead.Cause != First.Cause; });
	const FText Message = Report.Deaths.Num() == 1
		? FText::Format(LOCTEXT("FishDied", "A fish died: {0}, of {1}. Take it out (fish panel) before it rots into ammonia."),
			SpeciesName(First.SpeciesId), AquariaFishView::CauseOfDeath(First.Cause))
		: bSameCause
			? FText::Format(LOCTEXT("FishDiedManySameCause", "{0} fish died, of {1}. Take them out (fish panel) before they rot into ammonia."),
				FText::AsNumber(Report.Deaths.Num()), AquariaFishView::CauseOfDeath(First.Cause))
			: FText::Format(LOCTEXT("FishDiedMany", "{0} fish died. Take them out (fish panel) before they rot into ammonia; the fish panel says what killed each."),
				FText::AsNumber(Report.Deaths.Num()));
	ShowFeedback(Message);
}

int32 AAquariaHUD::RemoveDeadFish()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	if (!Simulation || !Tank || !Tank->IsRunningInSimulation())
	{
		ShowFeedback(LOCTEXT("RemoveDeadNoTank", "Nothing taken out: no running aquarium in view."));
		return 0;
	}
	const FAquariaTankState* State = Simulation->FindTank(Tank->GetActiveTankId());
	const bool bSelectedWasDead = State && SelectedFish.IsValid() && State->FindDeadFish(SelectedFish);
	const int32 Removed = Simulation->RemoveDeadFish(Tank->GetActiveTankId());
	if (Removed <= 0)
	{
		ShowFeedback(LOCTEXT("RemoveDeadNone", "There are no dead fish to take out."));
		RefreshNow();
		return 0;
	}
	if (bSelectedWasDead)
	{
		SelectedFish.Invalidate();
	}
	ShowFeedback(FText::Format(LOCTEXT("RemovedDead", "Took out {0} dead fish. The ammonia {0}|plural(one=it,other=they) already released stays in the water until a water change or the filter's bacteria deal with it."),
		FText::AsNumber(Removed)));
	RefreshNow();
	return Removed;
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

void AAquariaHUD::HandleUIReplaced(const FGuid& TankId)
{
	// The recorded readings belong to the state before the load: start the trends again.
	WaterHistories.Remove(TankId);
	if (SelectedFish.IsValid())
	{
		const UAquariaSimulationSubsystem* Simulation = GetSimulation();
		const FAquariaTankState* Tank = Simulation ? Simulation->FindTank(TankId) : nullptr;
		const AAquariaTankActor* Viewed = GetViewedTank();
		if (Tank && Viewed && Viewed->GetActiveTankId() == TankId && !Tank->FindFish(SelectedFish) && !Tank->FindDeadFish(SelectedFish))
		{
			SelectedFish.Invalidate();
		}
	}
	MarkUIDirty();
}

namespace AquariaHUDImpl
{
	/** The first message of a list, or a fallback. */
	FText FirstOf(const TArray<FString>& Messages, const FText& Fallback)
	{
		for (const FString& Message : Messages)
		{
			if (!Message.TrimStartAndEnd().IsEmpty() && !Message.EndsWith(TEXT(":")))
			{
				return FText::FromString(Message.TrimStartAndEnd());
			}
		}
		return Fallback;
	}

	FText GameTime(double SimTimeSeconds)
	{
		return FText::FromString(AquariaDebugText::FormatGameTime(SimTimeSeconds));
	}

	/** Why the latest save was not used, as the end of a sentence ("the latest save ..."). */
	FText WhyNotLatest(EAquariaSaveFileState State)
	{
		return State == EAquariaSaveFileState::FromNewerGame
			? LOCTEXT("LatestNewer", "the latest save was made by a newer version of the game")
			: LOCTEXT("LatestDamaged", "the latest save is damaged");
	}
}

void AAquariaHUD::ShowSaveHint()
{
	using namespace AquariaHUDImpl;
	const UWorld* World = GetWorld();
	UAquariaSaveSubsystem* Saves = World ? World->GetSubsystem<UAquariaSaveSubsystem>() : nullptr;
	if (!Saves || !Saves->HasSave(UAquariaSaveSubsystem::QuickSlot))
	{
		return;
	}
	FAquariaSaveSummary Summary;
	TArray<FString> Errors;
	if (!Saves->PeekSave(UAquariaSaveSubsystem::QuickSlot, Summary, Errors))
	{
		ShowFeedback(Summary.LatestState == EAquariaSaveFileState::FromNewerGame
			? LOCTEXT("SaveHintNewer", "The saved aquarium was made by a newer version of the game, which this one cannot load. Saving here keeps that file apart; it is not deleted.")
			: LOCTEXT("SaveHintDamaged", "A saved aquarium exists but cannot be read. Saving here keeps that file apart as a damaged copy; it is not deleted."));
	}
	else if (Summary.bFromBackup)
	{
		ShowFeedback(FText::Format(LOCTEXT("SaveHintBackup", "A saved aquarium from {0} is available: Load (F9). It is the backup: {1}."), GameTime(Summary.SimTimeSeconds), WhyNotLatest(Summary.LatestState)));
	}
	else
	{
		ShowFeedback(FText::Format(LOCTEXT("SaveHint", "A saved aquarium from {0} is available: Load (F9)."), GameTime(Summary.SimTimeSeconds)));
	}
}

bool AAquariaHUD::SaveGame()
{
	using namespace AquariaHUDImpl;
	const UWorld* World = GetWorld();
	UAquariaSaveSubsystem* Saves = World ? World->GetSubsystem<UAquariaSaveSubsystem>() : nullptr;
	const FString& Slot = UAquariaSaveSubsystem::QuickSlot;
	if (Saves && Saves->HasSave(Slot) && !Saves->IsSlotFromThisSession(Slot) && !SaveGate.Request(TEXT("save"), FPlatformTime::Seconds()))
	{
		// The save on disk was left by an earlier session: saving over it needs a second request.
		FAquariaSaveSummary Summary;
		TArray<FString> Errors;
		if (Saves->PeekSave(Slot, Summary, Errors))
		{
			ShowFeedback(FText::Format(LOCTEXT("SaveAsk", "The saved aquarium from {0} was not loaded in this session. Save again (F5) to replace it (it is kept as the backup), or load it (F9)."),
				GameTime(Summary.SimTimeSeconds)), true);
		}
		else
		{
			ShowFeedback(FText::Format(LOCTEXT("SaveAskUnreadable", "The save on disk cannot be loaded: {0}. Save again (F5) to replace it; that file is kept apart, not deleted."),
				WhyNotLatest(Summary.LatestState)), true);
		}
		return false;
	}
	FAquariaSaveResult Result;
	if (!Saves || !Saves->SaveGame(Slot, Result))
	{
		SaveGate.Reset();
		ShowFeedback(FText::Format(LOCTEXT("SaveFailed", "Not saved: {0}"), FirstOf(Result.Errors, LOCTEXT("SaveNoWorld", "saving is not available here."))), true);
		return false;
	}
	SaveGate.Reset();
	LoadKeyGate.Reset();
	ShowFeedback(FText::Format(LOCTEXT("Saved", "Saved the aquarium at {0}."), GameTime(Result.Summary.SimTimeSeconds)), true);
	return true;
}

bool AAquariaHUD::LoadGame()
{
	using namespace AquariaHUDImpl;
	LoadKeyGate.Reset();
	const UWorld* World = GetWorld();
	UAquariaSaveSubsystem* Saves = World ? World->GetSubsystem<UAquariaSaveSubsystem>() : nullptr;
	if (Saves && !Saves->HasSave(UAquariaSaveSubsystem::QuickSlot))
	{
		ShowFeedback(LOCTEXT("LoadNoSave", "There is no saved aquarium yet: save first (F5)."), true);
		return false;
	}
	FAquariaLoadResult Result;
	if (!Saves || !Saves->LoadGame(UAquariaSaveSubsystem::QuickSlot, Result))
	{
		ShowFeedback(FText::Format(LOCTEXT("LoadFailed", "Nothing loaded: {0}"), FirstOf(Result.Errors, LOCTEXT("LoadNoWorld", "loading is not available here."))), true);
		return false;
	}
	SaveGate.Reset();
	ShowFeedback(Result.bFromBackup
		? FText::Format(LOCTEXT("LoadedBackup", "Loaded the aquarium saved at {0} (the backup: {1})."), GameTime(Result.Summary.SimTimeSeconds), WhyNotLatest(Result.Summary.LatestState))
		: FText::Format(LOCTEXT("Loaded", "Loaded the aquarium saved at {0}."), GameTime(Result.Summary.SimTimeSeconds)), true);
	RefreshNow();
	return true;
}

bool AAquariaHUD::RequestLoadByKey()
{
	using namespace AquariaHUDImpl;
	const double Now = FPlatformTime::Seconds();
	if (LoadKeyGate.Request(TEXT("load"), Now))
	{
		return LoadGame();
	}
	if (!LoadKeyGate.IsArmed(TEXT("load"), Now))
	{
		return false;
	}
	const UWorld* World = GetWorld();
	UAquariaSaveSubsystem* Saves = World ? World->GetSubsystem<UAquariaSaveSubsystem>() : nullptr;
	FAquariaSaveSummary Summary;
	TArray<FString> Errors;
	if (!Saves || !Saves->HasSave(UAquariaSaveSubsystem::QuickSlot))
	{
		LoadKeyGate.Reset();
		ShowFeedback(LOCTEXT("LoadNoSave", "There is no saved aquarium yet: save first (F5)."), true);
	}
	else if (!Saves->PeekSave(UAquariaSaveSubsystem::QuickSlot, Summary, Errors))
	{
		LoadKeyGate.Reset();
		ShowFeedback(FText::Format(LOCTEXT("LoadUnreadable", "The save cannot be loaded: {0}"), FirstOf(Errors, FText::GetEmpty())), true);
	}
	else if (Summary.bFromBackup)
	{
		ShowFeedback(FText::Format(LOCTEXT("LoadAskBackup", "Press F9 again to load the aquarium saved at {0} (the backup: {1}). Anything since then is lost."),
			GameTime(Summary.SimTimeSeconds), WhyNotLatest(Summary.LatestState)), true);
	}
	else
	{
		ShowFeedback(FText::Format(LOCTEXT("LoadAsk", "Press F9 again to load the aquarium saved at {0}. Anything since then is lost."), GameTime(Summary.SimTimeSeconds)), true);
	}
	return false;
}

void AAquariaHUD::ShowFeedback(const FText& Text, bool bEvenWhenUIHidden)
{
	Feedback = Text;
	bFeedbackWhenHidden = bEvenWhenUIHidden;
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
	case EAquariaHudPanel::Filtration: OpenPanel(EAquariaHudPanel::Equipment); break;
	case EAquariaHudPanel::Equipment:  OpenPanel(EAquariaHudPanel::Fish); break;
	case EAquariaHudPanel::Fish:       OpenPanel(EAquariaHudPanel::Plants); break;
	case EAquariaHudPanel::Plants:     OpenPanel(EAquariaHudPanel::Algae); break;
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
	// Only what the panel offers is done: chemical media are only replaced, and only while they work.
	const TArray<FAquariaMediaActionView> Actions = Slot->Process == EAquariaFilterProcess::Chemical
		? AquariaFilterView::GetChemicalActions(*Slot)
		: AquariaFilterView::GetActions(Slot->Process, Simulation->GetTuning());
	const FAquariaMediaActionView* Action = Actions.FindByPredicate([Method](const FAquariaMediaActionView& A) { return A.Method == Method; });
	const UAquariaFilterMediaCatalog* Catalog = Tank->GetMediaCatalog();
	const UAquariaFilterMediaDefinition* Definition = Catalog ? Catalog->FindMedium(Slot->MediaId) : nullptr;
	const FText MediaName = Definition && !Definition->DisplayName.IsEmpty() ? Definition->DisplayName : NameFromId(Slot->MediaId);
	if (!Action)
	{
		ShowFeedback(FText::Format(LOCTEXT("CleanNotOffered", "That is not offered for the {0}: swap it for another medium instead."), MediaName));
		return false;
	}
	// New media are the catalog's current medium of the same kind when it has one, so a
	// replacement follows content changes as a swap does; otherwise the slot's saved values.
	const bool bFreshFromCatalog = Method == EAquariaMediaCleaning::Replace && Definition && Definition->Spec.Process == Slot->Process;
	const bool bDone = bFreshFromCatalog
		? Simulation->ReplaceFilterMedia(Tank->GetActiveTankId(), FilterId, SlotId, Definition->Spec)
		: Simulation->CleanFilterMedia(Tank->GetActiveTankId(), FilterId, SlotId, Method);
	if (!bDone)
	{
		ShowFeedback(FText::Format(LOCTEXT("CleanFailed", "{0} could not be maintained."), MediaName));
		return false;
	}
	ShowFeedback(FText::Format(LOCTEXT("Cleaned", "{0}: {1}. {2}"), MediaName, Action->Label, Action->Consequence));
	RefreshNow();
	return true;
}

bool AAquariaHUD::ReplaceMedia(const FGuid& FilterId, const FGuid& SlotId, FName MediaId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Tank && Simulation ? Tank->GetSimulationState() : nullptr;
	const FAquariaFilterState* Filter = State ? State->FindFilter(FilterId) : nullptr;
	const FAquariaMediaSlotState* Slot = Filter ? Filter->MediaSlots.FindByPredicate([&SlotId](const FAquariaMediaSlotState& S) { return S.SlotId == SlotId; }) : nullptr;
	if (!Slot)
	{
		ShowFeedback(LOCTEXT("SwapNotFound", "That filter medium is not in the aquarium in view."));
		return false;
	}
	const UAquariaFilterMediaCatalog* Catalog = Tank->GetMediaCatalog();
	const UAquariaFilterMediaDefinition* Medium = Catalog ? Catalog->FindMedium(MediaId) : nullptr;
	if (!Medium)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapNoMedium", "{0} is not among this aquarium's filter media."), NameFromId(MediaId)));
		return false;
	}
	const UAquariaFilterMediaDefinition* Old = Catalog->FindMedium(Slot->MediaId);
	const FText OldName = MidSentence(Old && !Old->DisplayName.IsEmpty() ? Old->DisplayName : NameFromId(Slot->MediaId));
	const FText NewName = Medium->DisplayName.IsEmpty() ? NameFromId(MediaId) : Medium->DisplayName;
	if (Medium->Spec.Process != Slot->Process)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapWrongProcess", "{0} does not fit there: that slot takes {1} media."), NewName, MidSentence(AquariaFilterView::ProcessLabel(Slot->Process))));
		return false;
	}
	// Only what the panel offers is done (it never offers the same medium again while it works:
	// that would throw its bacteria away without the panel's confirmation).
	if (!AquariaFilterView::GetSwaps(*Slot, Catalog).ContainsByPredicate([MediaId](const FAquariaMediaSwapView& Swap) { return Swap.MediaId == MediaId; }))
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapNotOffered", "{0} is not offered for the {1}."), NewName, OldName));
		return false;
	}
	// Decided before the swap: afterwards the slot holds the new medium's id.
	const bool bSameMedium = Slot->MediaId == MediaId;
	if (!Simulation->ReplaceFilterMedia(Tank->GetActiveTankId(), FilterId, SlotId, Medium->Spec))
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapFailed", "The {0} could not be put in (the log says why)."), NewName));
		return false;
	}
	ShowFeedback(bSameMedium
		? FText::Format(LOCTEXT("SwappedFresh", "Fresh {0} put in. {1}"), MidSentence(NewName), Medium->Description)
		: FText::Format(LOCTEXT("Swapped", "The {0} was swapped for {1}. {2}"), OldName, MidSentence(NewName), Medium->Description));
	RefreshNow();
	return true;
}

bool AAquariaHUD::SetHeaterSetpoint(const FGuid& HeaterId, double SetpointC)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaHeaterState* Heater = State ? State->FindHeater(HeaterId) : nullptr;
	if (!Heater)
	{
		ShowFeedback(LOCTEXT("HeaterNotFound", "That heater is not in the aquarium in view."));
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::HeaterName(*Tank, Heater->ModelId);
	if (!FMath::IsFinite(SetpointC) || SetpointC < Heater->MinSetpointC || SetpointC > Heater->MaxSetpointC)
	{
		ShowFeedback(FText::Format(LOCTEXT("SetpointOffDial", "{0} can be set from {1} to {2} °C."), Name, Compact(Heater->MinSetpointC, 1), Compact(Heater->MaxSetpointC, 1)));
		return false;
	}
	const double Before = Heater->SetpointC;
	if (!Simulation->SetHeaterSetpoint(Tank->GetActiveTankId(), HeaterId, SetpointC))
	{
		ShowFeedback(FText::Format(LOCTEXT("SetpointFailed", "{0} could not be set."), Name));
		return false;
	}
	FText Result = FText::Format(LOCTEXT("SetpointSet", "{0} set to {1} °C (was {2} °C). The water follows over some hours."), Name, Compact(SetpointC, 1), Compact(Before, 1));
	if (const FAquariaTankState* After = Simulation->FindTank(Tank->GetActiveTankId()))
	{
		for (const UAquariaSpeciesDefinition* Species : GetLivingSpecies(*Tank, *After))
		{
			const FAquariaToleranceRange& Range = Species->Sim.TemperatureC;
			if (!Range.Contains(SetpointC))
			{
				Result = FText::Format(LOCTEXT("SetpointSpecies", "{0} {1} tolerates {2} to {3} °C."), Result,
					Species->CommonName.IsEmpty() ? NameFromId(Species->SpeciesId) : Species->CommonName, Compact(Range.Min, 1), Compact(Range.Max, 1));
			}
		}
	}
	ShowFeedback(Result);
	RefreshNow();
	return true;
}

bool AAquariaHUD::ToggleHeater(const FGuid& HeaterId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaHeaterState* Heater = State ? State->FindHeater(HeaterId) : nullptr;
	if (!Heater)
	{
		ShowFeedback(LOCTEXT("ToggleNotFound", "That heater is not in the aquarium in view."));
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::HeaterName(*Tank, Heater->ModelId);
	const bool bOn = !Heater->bPowered;
	const double SwitchOnC = Heater->GetSwitchOnC();
	if (!Simulation->SetHeaterPowered(Tank->GetActiveTankId(), HeaterId, bOn))
	{
		ShowFeedback(FText::Format(LOCTEXT("ToggleFailed", "{0} could not be switched."), Name));
		return false;
	}
	ShowFeedback(bOn
		? FText::Format(LOCTEXT("HeaterSwitchedOn", "{0} switched on: it heats whenever the water falls below {1} °C."), Name, Compact(SwitchOnC, 1))
		: FText::Format(LOCTEXT("HeaterSwitchedOff", "{0} switched off: the water cools toward the room ({1} °C now) over some hours."),
			Name, Compact(FAquariaTankSimulator::GetRoomTemperatureC(*State), 1)));
	RefreshNow();
	return true;
}

bool AAquariaHUD::ReplaceHeater(const FGuid& HeaterId, FName ModelId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaHeaterState* Heater = State ? State->FindHeater(HeaterId) : nullptr;
	if (!Heater)
	{
		ShowFeedback(LOCTEXT("SwapHeaterNotFound", "That heater is not in the aquarium in view."));
		return false;
	}
	// The tank swaps its first heater (the one its layout draws); the panel offers swaps on it only.
	if (Heater != &State->Heaters[0])
	{
		ShowFeedback(LOCTEXT("SwapHeaterNotFirst", "Only the tank's first heater can be swapped."));
		return false;
	}
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const UAquariaHeaterDefinition* Model = Catalog ? Catalog->FindHeater(ModelId) : nullptr;
	if (!Model)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapHeaterUnknown", "{0} is not among this aquarium's equipment."), NameFromId(ModelId)));
		return false;
	}
	const FText NewName = Model->DisplayName.IsEmpty() ? NameFromId(ModelId) : Model->DisplayName;
	const FText OldName = MidSentence(AquariaEquipmentViewImplHud::HeaterName(*Tank, Heater->ModelId));
	if (Heater->ModelId == ModelId)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapHeaterSame", "That is the {0} already in the tank."), OldName));
		return false;
	}
	FText Reason;
	if (!Tank->ReplaceHeater(ModelId, Reason))
	{
		ShowFeedback(Reason);
		return false;
	}
	const FAquariaTankState* After = Simulation->FindTank(Tank->GetActiveTankId());
	const FAquariaHeaterState* Installed = After ? After->FindHeater(HeaterId) : nullptr;
	ShowFeedback(FText::Format(LOCTEXT("SwappedHeater", "The {0} was swapped for the {1}, set to {2} °C. {3}"), OldName, MidSentence(NewName),
		Compact(Installed ? Installed->SetpointC : Model->DefaultSetpointC, 1), Model->Description));
	RefreshNow();
	return true;
}

bool AAquariaHUD::SetLightTimer(const FGuid& LightId, double OnHour, double OffHour)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaLightState* Light = State ? State->FindLight(LightId) : nullptr;
	if (!Light)
	{
		ShowFeedback(LOCTEXT("LightNotFound", "That light is not in the aquarium in view."));
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::LightName(*Tank, Light->ModelId);
	if (!FMath::IsFinite(OnHour) || !FMath::IsFinite(OffHour) || OnHour < 0.0 || OnHour > 24.0 || OffHour < 0.0 || OffHour > 24.0)
	{
		ShowFeedback(FText::Format(LOCTEXT("TimerOffClock", "{0}'s timer takes hours of the day, 00:00 to 24:00."), Name));
		return false;
	}
	if (!(AquariaEquipmentView::GetTimerHours(OnHour, OffHour) > 0.0))
	{
		// Equal hours, or 24:00 and 00:00, which are the same hour.
		ShowFeedback(FText::Format(LOCTEXT("TimerSameHour", "{0} would switch on and off at the same hour and never light the tank. To darken it, switch it off."), Name));
		return false;
	}
	const double HoursBefore = Light->GetTimerHoursPerDay();
	if (!Simulation->SetLightSchedule(Tank->GetActiveTankId(), LightId, OnHour, OffHour))
	{
		ShowFeedback(FText::Format(LOCTEXT("TimerFailed", "{0}'s timer could not be set."), Name));
		return false;
	}
	const FAquariaTankState* After = Simulation->FindTank(Tank->GetActiveTankId());
	const FAquariaLightState* Set = After ? After->FindLight(LightId) : nullptr;
	const double HoursAfter = Set ? Set->GetTimerHoursPerDay() : 0.0;
	FText Result = FText::Format(LOCTEXT("TimerSet", "{0} now lights the tank from {1} to {2}: {3} {3}|plural(one=hour,other=hours) a day (was {4})."), Name,
		AquariaPlantView::HourText(OnHour), AquariaPlantView::HourText(OffHour), Compact(HoursAfter, 1), Compact(HoursBefore, 1));
	if (HoursAfter > AquariaEquipmentView::LongPhotoperiodHours)
	{
		Result = FText::Format(LOCTEXT("TimerLong", "{0} Days over {1} hours feed algae more than plants need."), Result, Compact(AquariaEquipmentView::LongPhotoperiodHours, 0));
	}
	ShowFeedback(Result);
	RefreshNow();
	return true;
}

bool AAquariaHUD::ToggleLight(const FGuid& LightId)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaLightState* Light = State ? State->FindLight(LightId) : nullptr;
	if (!Light)
	{
		ShowFeedback(LOCTEXT("ToggleLightNotFound", "That light is not in the aquarium in view."));
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::LightName(*Tank, Light->ModelId);
	const bool bOn = !Light->bPowered;
	const double OnHour = Light->OnHour;
	const double OffHour = Light->OffHour;
	if (!Simulation->SetLightPowered(Tank->GetActiveTankId(), LightId, bOn))
	{
		ShowFeedback(FText::Format(LOCTEXT("ToggleLightFailed", "{0} could not be switched."), Name));
		return false;
	}
	const double TimerHours = AquariaEquipmentView::GetTimerHours(OnHour, OffHour);
	ShowFeedback(!bOn ? FText::Format(LOCTEXT("LightSwitchedOff", "{0} switched off: plants and algae stop growing until it is on again."), Name)
		: !(TimerHours > 0.0) ? FText::Format(LOCTEXT("LightSwitchedOnNever", "{0} switched on, but its timer switches it on and off at the same hour, so it never lights the tank. Set its hours."), Name)
		: TimerHours >= 24.0 ? FText::Format(LOCTEXT("LightSwitchedOnAllDay", "{0} switched on: its timer keeps it lit all day."), Name)
		: FText::Format(LOCTEXT("LightSwitchedOn", "{0} switched on: it lights the tank from {1} to {2}, on its timer."), Name,
			AquariaPlantView::HourText(OnHour), AquariaPlantView::HourText(OffHour)));
	RefreshNow();
	return true;
}

bool AAquariaHUD::ReplaceLight(const FGuid& LightId, FName ModelId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaLightState* Light = State ? State->FindLight(LightId) : nullptr;
	if (!Light)
	{
		ShowFeedback(LOCTEXT("SwapLightNotFound", "That light is not in the aquarium in view."));
		return false;
	}
	// The tank swaps its first light (the one its layout draws); the panel offers swaps on it only.
	if (Light != &State->Lights[0])
	{
		ShowFeedback(LOCTEXT("SwapLightNotFirst", "Only the tank's first light can be swapped."));
		return false;
	}
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const UAquariaLightDefinition* Model = Catalog ? Catalog->FindLight(ModelId) : nullptr;
	if (!Model)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapLightUnknown", "{0} is not among this aquarium's equipment."), NameFromId(ModelId)));
		return false;
	}
	const FText NewName = Model->DisplayName.IsEmpty() ? NameFromId(ModelId) : Model->DisplayName;
	const FText OldName = MidSentence(AquariaEquipmentViewImplHud::LightName(*Tank, Light->ModelId));
	if (Light->ModelId == ModelId)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapLightSame", "That is the {0} already on the tank."), OldName));
		return false;
	}
	FText Reason;
	if (!Tank->ReplaceLight(ModelId, Reason))
	{
		ShowFeedback(Reason);
		return false;
	}
	ShowFeedback(FText::Format(LOCTEXT("SwappedLight", "The {0} was swapped for the {1}, on the same timer. {2}"), OldName, MidSentence(NewName), Model->Description));
	RefreshNow();
	return true;
}

bool AAquariaHUD::SetAirPumpMode(const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaAirPumpState* Pump = State ? State->FindAirPump(AirPumpId) : nullptr;
	if (!Pump)
	{
		ShowFeedback(LOCTEXT("AirPumpNotFound", "That air pump is not in the aquarium in view."));
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::AirPumpName(*Tank, Pump->ModelId);
	if (Mode != EAquariaAirPumpMode::Off && Mode != EAquariaAirPumpMode::Always && Mode != EAquariaAirPumpMode::LightsOff)
	{
		ShowFeedback(FText::Format(LOCTEXT("AirModeUnknown", "{0} can be off, run all the time or run at night."), Name));
		return false;
	}
	if (Pump->Mode == Mode)
	{
		ShowFeedback(FText::Format(LOCTEXT("AirModeSame", "{0} is already set to {1}."), Name, AquariaUIFormat::MidSentence(AquariaEquipmentView::AirPumpModeLabel(Mode))));
		return false;
	}
	// A pump that drives a sponge filter (M14) is the filter's flow: say what the mode does to it.
	const bool bDrivesFilter = State->Filters.ContainsByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); });
	if (!Simulation->SetAirPumpMode(Tank->GetActiveTankId(), AirPumpId, Mode))
	{
		ShowFeedback(FText::Format(LOCTEXT("AirModeFailed", "{0} could not be set."), Name));
		return false;
	}
	ShowFeedback(bDrivesFilter
		? (Mode == EAquariaAirPumpMode::Always
			? FText::Format(LOCTEXT("AirSetAlwaysFilter", "{0} now runs all the time: the sponge filter it drives flows day and night."), Name)
			: Mode == EAquariaAirPumpMode::LightsOff
			? FText::Format(LOCTEXT("AirSetNightFilter", "{0} now runs only while the lights are off: the sponge filter it drives stops by day, and its bacteria starve without flow."), Name)
			: FText::Format(LOCTEXT("AirSetOffFilter", "{0} switched off: the sponge filter it drives stops, and its bacteria starve without flow."), Name))
		: Mode == EAquariaAirPumpMode::Always
		? FText::Format(LOCTEXT("AirSetAlways", "{0} now runs all the time: more oxygen day and night, but by day its bubbles drive out the CO2 plants use."), Name)
		: Mode == EAquariaAirPumpMode::LightsOff
			? FText::Format(LOCTEXT("AirSetNight", "{0} now runs while the lights are off: oxygen at night, when plants use it too, and the CO2 left for them by day."), Name)
			: FText::Format(LOCTEXT("AirSetOff", "{0} switched off: the surface trades gas only as the filter's flow stirs it."), Name));
	RefreshNow();
	return true;
}

bool AAquariaHUD::ReplaceAirPump(const FGuid& AirPumpId, FName ModelId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaAirPumpState* Pump = State ? State->FindAirPump(AirPumpId) : nullptr;
	if (!Pump)
	{
		ShowFeedback(LOCTEXT("SwapAirPumpNotFound", "That air pump is not in the aquarium in view."));
		return false;
	}
	// The tank swaps its first air pump (the one its layout draws); the panel offers swaps on it only.
	if (Pump != &State->AirPumps[0])
	{
		ShowFeedback(LOCTEXT("SwapAirPumpNotFirst", "Only the tank's first air pump can be swapped."));
		return false;
	}
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const UAquariaAirPumpDefinition* Model = Catalog ? Catalog->FindAirPump(ModelId) : nullptr;
	if (!Model)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapAirPumpUnknown", "{0} is not among this aquarium's equipment."), NameFromId(ModelId)));
		return false;
	}
	const FText NewName = Model->DisplayName.IsEmpty() ? NameFromId(ModelId) : Model->DisplayName;
	const FText OldName = MidSentence(AquariaEquipmentViewImplHud::AirPumpName(*Tank, Pump->ModelId));
	if (Pump->ModelId == ModelId)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapAirPumpSame", "That is the {0} already in use."), OldName));
		return false;
	}
	FText Reason;
	if (!Tank->ReplaceAirPump(ModelId, Reason))
	{
		ShowFeedback(Reason);
		return false;
	}
	ShowFeedback(FText::Format(LOCTEXT("SwappedAirPump", "The {0} was swapped for the {1}, in the same mode. {2}"), OldName, MidSentence(NewName), Model->Description));
	RefreshNow();
	return true;
}

bool AAquariaHUD::ReplaceFilter(const FGuid& FilterId, FName ModelId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	const FAquariaFilterState* Filter = State ? State->FindFilter(FilterId) : nullptr;
	if (!Filter)
	{
		ShowFeedback(LOCTEXT("SwapFilterNotFound", "That filter is not in the aquarium in view."));
		return false;
	}
	// The tank swaps its first filter (the one it draws); the panel offers swaps on it only.
	if (Filter != &State->Filters[0])
	{
		ShowFeedback(LOCTEXT("SwapFilterNotFirst", "Only the tank's first filter can be swapped."));
		return false;
	}
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const UAquariaFilterModelDefinition* Model = Catalog ? Catalog->FindFilter(ModelId) : nullptr;
	if (!Model)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapFilterUnknown", "{0} is not among this aquarium's filters."), NameFromId(ModelId)));
		return false;
	}
	const FText NewName = Model->DisplayName.IsEmpty() ? NameFromId(ModelId) : Model->DisplayName;
	const UAquariaFilterModelDefinition* Old = Tank->FindFilterDefinition(Filter->ModelId);
	const FText OldName = MidSentence(Old && !Old->DisplayName.IsEmpty() ? Old->DisplayName : NameFromId(Filter->ModelId));
	if (Filter->ModelId == ModelId)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapFilterSame", "That is the {0} already in use."), OldName));
		return false;
	}
	const FAquariaFilterSwapPreview Preview = FAquariaTankSimulator::PreviewFilterSwap(*Filter, Model->Spec);
	FText Reason;
	if (!Tank->ReplaceFilter(ModelId, Reason))
	{
		ShowFeedback(Reason);
		return false;
	}
	const double Maturity = FMath::Min(Preview.AobMaturity, Preview.NobMaturity);
	const FText Bacteria = !(Preview.NewBioCapacityMgNPerDay > 0.0)
		? LOCTEXT("SwappedFilterNoBio", "Its media host no bacteria.")
		: Maturity >= 0.999
		? LOCTEXT("SwappedFilterBioFull", "The bacteria moved over with the media: it is fully mature.")
		: FText::Format(LOCTEXT("SwappedFilterBioPart", "The bacteria moved over with the media, {0} mature: watch ammonia and nitrite while they grow."), Percent(Maturity));
	const FAquariaTankState* After = Simulation->FindTank(Tank->GetActiveTankId());
	const FText Air = Model->Spec.IsAirDriven() && After && !After->Filters.IsEmpty() && !(After->Filters[0].DrivingAirLph > 0.0)
		? LOCTEXT("SwappedFilterNoAir", " It flows only while the air pump runs, and it is not running now.")
		: FText::GetEmpty();
	ShowFeedback(FText::Format(LOCTEXT("SwappedFilter", "The {0} was swapped for the {1}, with new media. {2}{3}"), OldName, MidSentence(NewName), Bacteria, Air));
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
	if (const FAquariaTankState* State = Simulation->FindTank(Tank->GetActiveTankId()))
	{
		Result = FText::Format(LOCTEXT("ChangedKh", "{0} KH now {1} dKH, pH {2}."), Result, AquariaUIFormat::Number(FAquariaWaterGuidance::GetTestKitKhDkh(State->Water), 2), AquariaUIFormat::Number(State->Water.Ph, 1));
	}
	ShowFeedback(Result);
	RefreshNow();
	return true;
}

bool AAquariaHUD::AddBuffer()
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	if (!State)
	{
		ShowFeedback(LOCTEXT("BufferNoTank", "No buffer added: no running aquarium in view."));
		return false;
	}
	const double KhBefore = FAquariaWaterGuidance::GetTestKitKhDkh(State->Water);
	const double PhBefore = State->Water.Ph;
	const double AddedDkh = Simulation->AddBuffer(Tank->GetActiveTankId());
	if (!(AddedDkh > 0.0))
	{
		ShowFeedback(FText::Format(LOCTEXT("BufferAtLimit", "No buffer added: the KH is already {0} dKH, as high as dosing takes it."), Number(KhBefore, 1)));
		return false;
	}
	State = Simulation->FindTank(Tank->GetActiveTankId());
	const double KhAfter = State ? FAquariaWaterGuidance::GetTestKitKhDkh(State->Water) : KhBefore + AddedDkh;
	const double PhAfter = State ? State->Water.Ph : PhBefore;
	ShowFeedback(FText::Format(LOCTEXT("BufferAdded", "Added buffer: KH {0} -> {1} dKH, pH {2} -> {3}. It steadies the pH but removes no ammonia, nitrite or nitrate; water changes do."),
		Number(KhBefore, 2), Number(KhAfter, 2), Number(PhBefore, 2), Number(PhAfter, 2)));
	RefreshNow();
	return true;
}

bool AAquariaHUD::TrimPlant(const FGuid& ItemId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Tank && Simulation && Tank->IsRunningInSimulation() ? Tank->GetSimulationState() : nullptr;
	if (!State || !State->FindPlant(ItemId))
	{
		ShowFeedback(LOCTEXT("TrimNotFound", "That plant is not in the aquarium in view."));
		return false;
	}
	FAquariaPlantViewInput Input;
	Input.Tank = State;
	Input.Tuning = &Simulation->GetTuning();
	Input.Catalog = Tank->GetScapeCatalog();
	const FAquariaPlantsView View = AquariaPlantView::Build(Input);
	const FAquariaPlantEntryView* Entry = View.Plants.FindByPredicate([&ItemId](const FAquariaPlantEntryView& E) { return E.ItemId == ItemId; });
	const FText Name = Entry ? Entry->Name : LOCTEXT("ThePlant", "The plant");
	const double CutMg = Simulation->TrimPlant(Tank->GetActiveTankId(), ItemId);
	if (CutMg <= 0.0)
	{
		ShowFeedback(FText::Format(LOCTEXT("TrimNothing", "{0} is not large enough to trim."), Name));
		return false;
	}
	ShowFeedback(FText::Format(LOCTEXT("Trimmed", "Trimmed {0} back to {1} of full size ({2} g cut). The cuttings took their nitrogen out of the tank."),
		Name, Percent(Simulation->GetTuning().TrimTargetFullness), Compact(CutMg / 1000.0, 2)));
	RefreshNow();
	return true;
}

int32 AAquariaHUD::TrimAllPlants()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	if (!Simulation || !Tank || !Tank->IsRunningInSimulation())
	{
		ShowFeedback(LOCTEXT("TrimAllNoTank", "Nothing trimmed: no running aquarium in view."));
		return 0;
	}
	const int32 Trimmed = FMath::Max(Simulation->TrimAllPlants(Tank->GetActiveTankId()), 0);
	ShowFeedback(Trimmed > 0
		? FText::Format(LOCTEXT("TrimmedAll", "Trimmed {0} {0}|plural(one=plant,other=plants) back to {1} of full size. The cuttings took their nitrogen out of the tank."),
			FText::AsNumber(Trimmed), AquariaUIFormat::Percent(Simulation->GetTuning().TrimTargetFullness))
		: LOCTEXT("TrimmedNone", "No plant is large enough to trim."));
	RefreshNow();
	return Trimmed;
}

bool AAquariaHUD::ScrubGlass()
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	if (!Simulation || !Tank || !Tank->IsRunningInSimulation())
	{
		ShowFeedback(LOCTEXT("ScrubNoTank", "Nothing scrubbed: no running aquarium in view."));
		return false;
	}
	const double LooseMg = Simulation->ScrubGlass(Tank->GetActiveTankId());
	if (!(LooseMg > 0.0))
	{
		ShowFeedback(LOCTEXT("ScrubNothing", "The glass is clean: there is nothing to scrub."));
		RefreshNow();
		return false;
	}
	const FText Amount = LooseMg >= 1000.0
		? FText::Format(LOCTEXT("ScrubbedGrams", "{0} g"), AquariaUIFormat::Compact(LooseMg / 1000.0, 2))
		: FText::Format(LOCTEXT("ScrubbedMilligrams", "{0} mg"), AquariaUIFormat::Compact(LooseMg, LooseMg < 10.0 ? 1 : 0));
	ShowFeedback(FText::Format(LOCTEXT("Scrubbed", "Scrubbed the glass: {0} of algae came loose into the water. The filter catches it if the sponge has room; what it misses rots into ammonia."),
		Amount));
	RefreshNow();
	return true;
}

TArray<const UAquariaSpeciesDefinition*> AAquariaHUD::GetLivingSpecies(const AAquariaTankActor& Tank, const FAquariaTankState& State) const
{
	TArray<const UAquariaSpeciesDefinition*> Living;
	if (const UAquariaFishSchoolComponent* School = Tank.GetFishSchool())
	{
		for (int32 Index = 0; Index < School->GetSpeciesCount(); ++Index)
		{
			const UAquariaSpeciesDefinition* Definition = School->GetSpecies(Index);
			if (Definition && State.Fish.ContainsByPredicate([Definition](const FAquariaFishState& Fish) { return Fish.SpeciesId == Definition->SpeciesId; }))
			{
				Living.AddUnique(Definition);
			}
		}
	}
	return Living;
}

FAquariaHudState AAquariaHUD::BuildHudState() const
{
	FAquariaHudState State;
	State.Panel = Panel;
	State.bHidden = bUIHidden;
	State.Feedback = Feedback;
	State.bFeedbackWhenHidden = bFeedbackWhenHidden;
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
	FAquariaEquipmentViewInput EquipmentInput;
	FAquariaFishViewInput FishInput;
	FAquariaPlantViewInput PlantInput;
	FAquariaAlgaeViewInput AlgaeInput;
	if (TankState)
	{
		State.bHasTank = true;
		State.TankName = FText::FromString(Tank->GetActorNameOrLabel());
		State.Clock = FText::FromString(AquariaDebugText::FormatGameTime(TankState->SimTimeSeconds));

		WaterInput.Tank = TankState;
		WaterInput.Tuning = &Simulation->GetTuning();
		WaterInput.Guidance = &Simulation->GetWaterGuidance();
		WaterInput.History = WaterHistories.Find(Tank->GetActiveTankId());
		WaterInput.MediaCatalog = Tank->GetMediaCatalog();
		// Only species with fish in the tank set the temperature and pH targets.
		WaterInput.Species = GetLivingSpecies(*Tank, *TankState);

		EquipmentInput.Tank = TankState;
		EquipmentInput.Tuning = &Simulation->GetTuning();
		EquipmentInput.Catalog = Tank->GetEquipmentCatalog();
		EquipmentInput.Species = WaterInput.Species;
		for (const FAquariaHeaterState& Heater : TankState->Heaters)
		{
			EquipmentInput.HeaterModels.Add(Tank->FindHeaterDefinition(Heater.ModelId));
		}
		EquipmentInput.ItemsCrowdingHeater = Tank->GetItemsCrowdingHeater();
		if (EquipmentInput.Catalog && !TankState->Heaters.IsEmpty())
		{
			for (const UAquariaHeaterDefinition* Model : EquipmentInput.Catalog->GetHeaters())
			{
				FText Reason;
				if (Model->GetEquipmentId() != TankState->Heaters[0].ModelId && !Tank->CanFitHeater(*Model, Reason))
				{
					EquipmentInput.HeaterFitProblems.Add(Model->GetEquipmentId(), Reason);
				}
			}
		}
		for (const FAquariaLightState& Light : TankState->Lights)
		{
			EquipmentInput.LightModels.Add(Tank->FindLightDefinition(Light.ModelId));
		}
		for (const FAquariaAirPumpState& Pump : TankState->AirPumps)
		{
			EquipmentInput.AirPumpModels.Add(Tank->FindAirPumpDefinition(Pump.ModelId));
		}
		EquipmentInput.ItemsCrowdingAirStone = Tank->GetItemsCrowdingAirStone();
		if (EquipmentInput.Catalog && !TankState->Lights.IsEmpty())
		{
			for (const UAquariaLightDefinition* Model : EquipmentInput.Catalog->GetLights())
			{
				FText Reason;
				if (Model->GetEquipmentId() != TankState->Lights[0].ModelId && !Tank->CanFitLight(*Model, Reason))
				{
					EquipmentInput.LightFitProblems.Add(Model->GetEquipmentId(), Reason);
				}
			}
		}
		if (EquipmentInput.Catalog && !TankState->AirPumps.IsEmpty())
		{
			for (const UAquariaAirPumpDefinition* Model : EquipmentInput.Catalog->GetAirPumps())
			{
				FText Reason;
				if (Model->GetEquipmentId() != TankState->AirPumps[0].ModelId && !Tank->CanFitAirPump(*Model, Reason))
				{
					EquipmentInput.AirPumpFitProblems.Add(Model->GetEquipmentId(), Reason);
				}
			}
		}

		FilterInput.Tank = TankState;
		FilterInput.Tuning = &Simulation->GetTuning();
		FilterInput.LastReport = Simulation->FindLastReport(Tank->GetActiveTankId());
		FilterInput.StepSeconds = Simulation->GetClock().StepSeconds;
		FilterInput.TankName = State.TankName;
		FilterInput.MediaCatalog = Tank->GetMediaCatalog();
		FilterInput.Models.Add(Tank->GetInstalledFilterModel());
		FilterInput.EquipmentCatalog = Tank->GetEquipmentCatalog();
		if (FilterInput.EquipmentCatalog && !TankState->Filters.IsEmpty())
		{
			// Swaps are offered on the first filter only; the panel shows why the others do not fit.
			for (const UAquariaFilterModelDefinition* Model : FilterInput.EquipmentCatalog->GetFilters())
			{
				FText Reason;
				if (Model->GetModelId() != TankState->Filters[0].ModelId && !Tank->CanFitFilter(*Model, Reason))
				{
					FilterInput.FilterFitProblems.Add(Model->GetModelId(), Reason);
				}
			}
		}

		FishInput.Tank = TankState;
		FishInput.Tuning = &Simulation->GetTuning();
		FishInput.Guidance = &Simulation->GetWaterGuidance();
		FishInput.Species = Species;

		PlantInput.Tank = TankState;
		PlantInput.Tuning = &Simulation->GetTuning();
		PlantInput.Catalog = Tank->GetScapeCatalog();

		AlgaeInput.Tank = TankState;
		AlgaeInput.Tuning = &Simulation->GetTuning();
		AlgaeInput.Guidance = &Simulation->GetWaterGuidance();
	}
	State.Water = AquariaWaterView::Build(WaterInput);
	State.Filtration = AquariaFilterView::Build(FilterInput);
	State.Equipment = AquariaEquipmentView::Build(EquipmentInput);
	State.FishList = AquariaFishView::BuildList(FishInput);
	State.FishDetail = AquariaFishView::BuildDetail(FishInput, SelectedFish);
	State.FishSummary = AquariaFishView::BuildSummary(FishInput);
	State.FishCompatibility = AquariaFishView::BuildCompatibility(FishInput);
	State.Plants = AquariaPlantView::Build(PlantInput);
	State.Algae = AquariaAlgaeView::Build(AlgaeInput);
	State.Construction = AquariaConstructionView::Build(AquariaConstructionView::MakeInput(GetConstruction()));
	return State;
}

#undef LOCTEXT_NAMESPACE
