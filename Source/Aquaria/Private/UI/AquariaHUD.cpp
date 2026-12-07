#include "UI/AquariaHUD.h"

#include "Aquaria.h"
#include "Audio/AquariaSynthComponent.h"
#include "AquariaCarbonate.h"
#include "AquariaEconomy.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Core/AquariaPlayerController.h"
#include "AquariaTankSimulator.h"
#include "Camera/AquariaCameraPawn.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaObjectiveDefinition.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fish/AquariaFishSchoolComponent.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "GeneralProjectSettings.h"
#include "Misc/App.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Save/AquariaAutoSaveSubsystem.h"
#include "Save/AquariaSaveSubsystem.h"
#include "Scape/AquariaConstructionComponent.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "TimerManager.h"
#include "UI/AquariaDebugText.h"
#include "UI/AquariaEncyclopediaView.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFinanceView.h"
#include "UI/AquariaObjectivesView.h"
#include "UI/AquariaPlantView.h"
#include "UI/AquariaPriceView.h"
#include "UI/AquariaProgressView.h"
#include "UI/AquariaRoomView.h"
#include "Settings/AquariaSettingsSubsystem.h"
#include "UI/AquariaSettingsView.h"
#include "UI/AquariaUIFormat.h"
#include "UI/AquariaUnlockView.h"
#include "UI/AquariaWearView.h"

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

	/** A feeder's name, as HeaterName. */
	FText FeederName(const AAquariaTankActor& Tank, FName ModelId)
	{
		const UAquariaFeederDefinition* Model = Tank.FindFeederDefinition(ModelId);
		return Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : AquariaUIFormat::NameFromId(ModelId);
	}

	/** A filter's name, as HeaterName. */
	FText FilterName(const AAquariaTankActor& Tank, FName ModelId)
	{
		const UAquariaFilterModelDefinition* Model = Tank.FindFilterDefinition(ModelId);
		return Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : AquariaUIFormat::NameFromId(ModelId);
	}

	/**
	 * A piece of the tank's equipment (M16): its name, and its condition (1 for a part that does
	 * not wear: a light, an air-driven filter, which OutbWears says). False for an unknown id.
	 */
	bool DescribeEquipment(const AAquariaTankActor& Tank, const FAquariaTankState& State, const FGuid& Id, EAquariaEquipmentKind& OutKind,
		FText& OutName, double& OutCondition, bool& OutbWears)
	{
		if (!FAquariaTankSimulator::FindEquipmentKind(State, Id, OutKind))
		{
			return false;
		}
		OutCondition = 1.0;
		OutbWears = true;
		switch (OutKind)
		{
		case EAquariaEquipmentKind::Filter:
		{
			const FAquariaFilterState* Filter = State.FindFilter(Id);
			OutName = FilterName(Tank, Filter->ModelId);
			OutCondition = Filter->PumpCondition;
			OutbWears = !Filter->IsAirDriven();
			break;
		}
		case EAquariaEquipmentKind::Heater:
			OutName = HeaterName(Tank, State.FindHeater(Id)->ModelId);
			OutCondition = State.FindHeater(Id)->Condition;
			break;
		case EAquariaEquipmentKind::AirPump:
			OutName = AirPumpName(Tank, State.FindAirPump(Id)->ModelId);
			OutCondition = State.FindAirPump(Id)->Condition;
			break;
		case EAquariaEquipmentKind::Feeder:
			OutName = FeederName(Tank, State.FindFeeder(Id)->ModelId);
			OutCondition = State.FindFeeder(Id)->Condition;
			break;
		default:
			OutName = LightName(Tank, State.FindLight(Id)->ModelId);
			OutbWears = false;
			break;
		}
		return true;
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

UAquariaRoomSubsystem* AAquariaHUD::GetRoom() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaRoomSubsystem>() : nullptr;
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
	if (UAquariaRoomSubsystem* Room = GetRoom())
	{
		RoomChangedHandle = Room->OnRoomChanged.AddUObject(this, &AAquariaHUD::MarkUIDirty);
	}
	// The automatic saving (M34): its start and failures are told; its status is in Settings.
	if (UAquariaAutoSaveSubsystem* AutoSave = GetAutoSave())
	{
		BoundAutoSave = AutoSave;
		AutoSaveHandle = AutoSave->OnAutoSave.AddUObject(this, &AAquariaHUD::HandleAutoSave);
		AutoSaveStatusHandle = AutoSave->OnStatusChanged.AddUObject(this, &AAquariaHUD::MarkUIDirty);
	}
	// The player's settings (M24): the message time now, the rest as the HUD is built.
	if (UAquariaSettingsSubsystem* Settings = GetSettingsSubsystem())
	{
		BoundSettings = Settings;
		SettingsChangedHandle = Settings->OnSettingsChanged.AddUObject(this, &AAquariaHUD::HandleSettingsChanged);
		DisplayRevertedHandle = Settings->OnDisplayReverted.AddUObject(this, &AAquariaHUD::HandleDisplayReverted);
		FeedbackSeconds = static_cast<float>(Settings->GetSettings().MessageSeconds);
	}
	if (UAquariaConstructionComponent* Construction = GetConstruction())
	{
		BoundConstruction = Construction;
		ConstructionChangedHandle = Construction->OnChanged.AddUObject(this, &AAquariaHUD::MarkUIDirty);
		ConstructionMessageHandle = Construction->OnMessage.AddUObject(this, &AAquariaHUD::HandleConstructionMessage);
	}
	// The Help panel (M35): its content, and where the player guide is (beside a package's game, or Docs/).
	// The version (M36) is Config/DefaultGame.ini's, as the executable's version resource carries it.
	const UGeneralProjectSettings* Project = GetDefault<UGeneralProjectSettings>();
	const FString VersionLine = FString::Printf(TEXT("%s %s"), *Project->ProjectName, *Project->ProjectVersion);
	UE_LOG(LogAquaria, Log, TEXT("[AQUARIA] Version: %s (%s)"), *VersionLine, LexToString(FApp::GetBuildConfiguration()));
	HelpView = AquariaHelpView::Build(AquariaHelp::FindGuide(FPaths::RootDir(), FPaths::ProjectDir()), VersionLine);
	UE_LOG(LogAquaria, Log, TEXT("[AQUARIA] Help: the player guide is %s"),
		HelpView.GuidePath.IsEmpty() ? TEXT("not found") : *HelpView.GuidePath);
	StartUiSound();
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
	if (UAquariaRoomSubsystem* Room = GetRoom())
	{
		Room->OnRoomChanged.Remove(RoomChangedHandle);
	}
	RoomChangedHandle.Reset();
	if (UAquariaAutoSaveSubsystem* AutoSave = BoundAutoSave.Get())
	{
		AutoSave->OnAutoSave.Remove(AutoSaveHandle);
		AutoSave->OnStatusChanged.Remove(AutoSaveStatusHandle);
	}
	BoundAutoSave.Reset();
	AutoSaveHandle.Reset();
	AutoSaveStatusHandle.Reset();
	if (UAquariaSettingsSubsystem* Settings = BoundSettings.Get())
	{
		Settings->OnSettingsChanged.Remove(SettingsChangedHandle);
		Settings->OnDisplayReverted.Remove(DisplayRevertedHandle);
	}
	BoundSettings.Reset();
	SettingsChangedHandle.Reset();
	DisplayRevertedHandle.Reset();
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
	if (UiSound)
	{
		UiSound->Stop();
	}
	Super::EndPlay(EndPlayReason);
}

void AAquariaHUD::StartUiSound()
{
	if (!UiSound)
	{
		UiSound = NewObject<UAquariaSynthComponent>(this, MakeUniqueObjectName(this, UAquariaSynthComponent::StaticClass(), TEXT("UiSound")), RF_Transient);
		UiSound->bIsUISound = true;
		UiSound->bAllowSpatialization = false;
		UiSound->RegisterComponent();
	}
	const UAquariaSettingsSubsystem* Settings = GetSettingsSubsystem();
	const FAquariaSettings Current = Settings ? Settings->GetSettings() : FAquariaSettings();
	UiSound->SetLevel(EAquariaSynthParam::Volume, static_cast<float>(AquariaSettings::GetSoundVolume(Current, EAquariaSoundCategory::Interface)));
	// Without an audio device (tests, -nosound) Start does nothing, and the cues are still counted.
	UiSound->Start();
}

void AAquariaHUD::PlayUiSound(EAquariaSynthCue Cue)
{
	if (UiSound)
	{
		UiSound->PlayCue(Cue);
	}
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
	Callbacks.NextCameraView = [WeakThis]()
	{
		AAquariaHUD* Hud = WeakThis.Get();
		if (AAquariaPlayerController* Controller = Hud ? Cast<AAquariaPlayerController>(Hud->GetOwningPlayerController()) : nullptr) { Controller->CycleCameraView(); }
	};
	Callbacks.ToggleCameraDrift = [WeakThis]()
	{
		AAquariaHUD* Hud = WeakThis.Get();
		if (AAquariaPlayerController* Controller = Hud ? Cast<AAquariaPlayerController>(Hud->GetOwningPlayerController()) : nullptr) { Controller->ToggleCameraDrift(); }
	};
	Callbacks.SelectFish = [WeakThis](const FGuid& FishId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SelectFish(FishId); }
	};
	Callbacks.SelectSpecies = [WeakThis](FName SpeciesId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SelectSpecies(SpeciesId); }
	};
	Callbacks.SetSpeciesFilter = [WeakThis](const FAquariaEncyclopediaFilter& Filter)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SetSpeciesFilter(Filter); }
	};
	Callbacks.BuyFish = [WeakThis](FName SpeciesId, int32 Count)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->BuyFish(SpeciesId, Count); }
	};
	Callbacks.RehomeFish = [WeakThis](const FGuid& FishId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->RehomeFish(FishId); }
	};
	Callbacks.InstallEquipment = [WeakThis](EAquariaEquipmentKind Kind, FName ModelId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->InstallEquipment(Kind, ModelId); }
	};
	Callbacks.RemoveEquipment = [WeakThis](const FGuid& EquipmentId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->RemoveEquipment(EquipmentId); }
	};
	Callbacks.ViewTank = [WeakThis](const FGuid& TankId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ViewTank(TankId); }
	};
	Callbacks.ChangeSetting = [WeakThis](EAquariaSetting Setting, int32 Direction)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ChangeSetting(Setting, Direction); }
	};
	Callbacks.PlaySound = [WeakThis](EAquariaSynthCue Cue)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->PlayUiSound(Cue); }
	};
	Callbacks.ResetSettings = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ResetSettings(); }
	};
	Callbacks.StartNewAquarium = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->StartNewAquarium(); }
	};
	Callbacks.OpenGuide = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->OpenGuide(); }
	};
	Callbacks.KeepDisplay = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->KeepDisplay(); }
	};
	Callbacks.RevertDisplay = [WeakThis]()
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->RevertDisplay(); }
	};
	Callbacks.BuyTank = [WeakThis](FName FormatId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->BuyTank(FormatId); }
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
	Callbacks.MoveFeedingTime = [WeakThis](const FGuid& FeederId, int32 Index, double DeltaHours)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->MoveFeedingTime(FeederId, Index, DeltaHours); }
	};
	Callbacks.AddFeedingTime = [WeakThis](const FGuid& FeederId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->AddFeedingTime(FeederId); }
	};
	Callbacks.RemoveFeedingTime = [WeakThis](const FGuid& FeederId, int32 Index)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->RemoveFeedingTime(FeederId, Index); }
	};
	Callbacks.SetFeederPortion = [WeakThis](const FGuid& FeederId, double PortionMg)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->SetFeederPortion(FeederId, PortionMg); }
	};
	Callbacks.ToggleFeeder = [WeakThis](const FGuid& FeederId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ToggleFeeder(FeederId); }
	};
	Callbacks.RefillFeeder = [WeakThis](const FGuid& FeederId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->RefillFeeder(FeederId); }
	};
	Callbacks.ReplaceFeeder = [WeakThis](const FGuid& FeederId, FName ModelId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ReplaceFeeder(FeederId, ModelId); }
	};
	Callbacks.ServiceEquipment = [WeakThis](const FGuid& EquipmentId)
	{
		if (AAquariaHUD* Hud = WeakThis.Get()) { Hud->ServiceEquipment(EquipmentId); }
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
		// The keyboard goes back to the game first: a removed widget holding it would leave keys going nowhere.
		HudWidget->EndKeyboardNavigation();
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
	// A display change waiting to be kept counts down in the Settings panel (M31).
	if (const UAquariaSettingsSubsystem* Settings = BoundSettings.Get())
	{
		if (Settings->GetDisplaySecondsLeft() != ShownDisplaySeconds)
		{
			bUIDirty = true;
		}
	}
	if (!Feedback.IsEmpty() && FPlatformTime::Seconds() - FeedbackShownAtSeconds > FeedbackSeconds)
	{
		Feedback = FText::GetEmpty();
		ShownProblems.Reset();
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
	ShownDisplaySeconds = HudState.Settings.bDisplayPending ? HudState.Settings.DisplaySecondsLeft : 0;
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
	// The least pressing is said first, so what needs the player stands: a day's pay (the finance
	// panel keeps it), a goal done (the Goals panel keeps it), what they unlocked (said with either;
	// the Species panel and the swaps keep it), then feedings, wear, and a death last.
	// The player's message settings (M24) leave out what the panels keep. Problems (a death, a failed
	// part, a missed feeding) are always said, in any tank of the room, and a report waits while one
	// is on screen (ShowReport, ShowProblem).
	const FAquariaSettings Settings = GetSettings();
	const int32 FeedbackBefore = FeedbackCount;
	// The messages said chime once, for what stands on screen at the end (Chime).
	bSayingStep = true;
	if (!Report.CareDays.IsEmpty() && Settings.bDayReports)
	{
		ShowCareDays(TankId, Report);
	}
	if (!Report.CompletedObjectives.IsEmpty() && Settings.bGoalMessages)
	{
		ShowCompletedObjectives(Report);
	}
	// Unlocks are the player's, judged against the tank in view's offers: said in that tank's call,
	// after its own day message, not before it in another tank's. Noted even when not said.
	const AAquariaTankActor* Viewed = GetViewedTank();
	if (Viewed && Viewed->GetActiveTankId() == TankId)
	{
		NoteUnlocks(Settings.bGoalMessages, FeedbackCount != FeedbackBefore);
	}
	// A tank that has just cycled (M33), in view or not: the Tanks panel keeps it.
	NoteCycle(TankId, Settings.bGoalMessages, FeedbackCount != FeedbackBefore);
	if (!Report.FeederFeedings.IsEmpty())
	{
		ShowFeederFeedings(TankId, Report);
	}
	if (!Report.WearEvents.IsEmpty())
	{
		ShowWearEvents(TankId, Report);
	}
	if (!Report.Deaths.IsEmpty())
	{
		ShowDeaths(TankId, Report);
	}
	bSayingStep = false;
	FlushChime();
	MarkUIDirty();
}

void AAquariaHUD::ShowFeederFeedings(const FGuid& TankId, const FAquariaStepReport& Report)
{
	const AAquariaTankActor* Tank = FindRunningTank(TankId);
	if (!Tank || Report.FeederFeedings.IsEmpty())
	{
		return;
	}
	const bool bInView = Tank == GetViewedTank();
	using AquariaEquipmentView::FoodText;
	// A missed feeding matters more than one given: say the last missed, else the last given.
	const FAquariaFeederFeeding* Shown = nullptr;
	int32 Missed = 0;
	for (const FAquariaFeederFeeding& Feeding : Report.FeederFeedings)
	{
		if (Feeding.bMissed)
		{
			++Missed;
			Shown = &Feeding;
		}
	}
	if (!Shown)
	{
		Shown = &Report.FeederFeedings.Last();
	}
	// A feeding given is said only for the tank in view, and only if the player wants it (M24); a
	// missed one always, in any tank.
	if (!Shown->bMissed && (!bInView || !GetSettings().bFeedingReports))
	{
		return;
	}
	const FAquariaTankState* State = Tank->GetSimulationState();
	const FAquariaFeederState* Feeder = State ? State->FindFeeder(Shown->FeederId) : nullptr;
	const FText Name = Feeder ? AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId) : LOCTEXT("TheFeeder", "The automatic feeder");
	const FText Time = AquariaPlantView::HourText(Shown->Hour);
	auto Problem = [this, Tank, bInView](const FText& Message) { ShowProblem(bInView ? Message : InOtherTank(*Tank, Message)); };
	if (Shown->bMissed && Shown->bJammed)
	{
		Problem(Missed == 1
			? FText::Format(LOCTEXT("FeederMissedJammed", "{0} missed its {1} feeding: its drum is jammed. Clean it on the equipment panel, or feed by hand."), Name, Time)
			: FText::Format(LOCTEXT("FeederMissedManyJammed", "{0} missed {1} feedings: its drum is jammed. Clean it on the equipment panel, or feed by hand."), Name, Missed));
		return;
	}
	if (Shown->bMissed)
	{
		Problem(Missed == 1
			? FText::Format(LOCTEXT("FeederMissed", "{0} missed its {1} feeding: its hopper is empty. Refill it on the equipment panel, or feed by hand."), Name, Time)
			: FText::Format(LOCTEXT("FeederMissedMany", "{0} missed {1} feedings: its hopper is empty. Refill it on the equipment panel, or feed by hand."), Name, Missed));
		return;
	}
	const FAquariaFeedResult& Result = Shown->Result;
	ShowReport(FText::Format(LOCTEXT("FeederFed", "{0} fed {1} at {2}: {3} eaten, {4} left over."),
		Name, FoodText(Result.FoodMg), Time, FoodText(Result.EatenMg), FoodText(Result.UneatenMg)));
}

void AAquariaHUD::ShowWearEvents(const FGuid& TankId, const FAquariaStepReport& Report)
{
	const AAquariaTankActor* Tank = FindRunningTank(TankId);
	const FAquariaTankState* State = Tank ? Tank->GetSimulationState() : nullptr;
	if (!State || Report.WearEvents.IsEmpty())
	{
		return;
	}
	const bool bInView = Tank == GetViewedTank();
	// A failure matters more than a part to service soon: say the last failure, else the last.
	const FAquariaWearEvent* Shown = nullptr;
	for (const FAquariaWearEvent& Event : Report.WearEvents)
	{
		Shown = Event.bFailed || !Shown || !Shown->bFailed ? &Event : Shown;
	}
	// A part wearing out is said only for the tank in view, and only if the player wants it (M24);
	// one that failed always, in any tank.
	if (!Shown->bFailed && (!bInView || !GetSettings().bWearWarnings))
	{
		return;
	}
	EAquariaEquipmentKind Kind = Shown->Kind;
	FText Name;
	double Condition = 1.0;
	bool bWears = true;
	if (!AquariaEquipmentViewImplHud::DescribeEquipment(*Tank, *State, Shown->EquipmentId, Kind, Name, Condition, bWears))
	{
		return; // replaced or removed since
	}
	FText Message;
	switch (Kind)
	{
	case EAquariaEquipmentKind::Filter:
		Message = Shown->bFailed
			? FText::Format(LOCTEXT("WearFilterFailed", "{0}'s pump has worn out: its impeller stopped, so the filter no longer flows. Service the pump (Filtration panel)."), Name)
			: FText::Format(LOCTEXT("WearFilterSoon", "{0}'s pump is wearing out: service it soon (Filtration panel), before the flow stops."), Name);
		break;
	case EAquariaEquipmentKind::Heater:
		Message = Shown->bFailed
			? FText::Format(LOCTEXT("WearHeaterFailed", "{0} has failed: its thermostat wore out, so it no longer heats. Replace it (Equipment panel)."), Name)
			: FText::Format(LOCTEXT("WearHeaterSoon", "{0} is wearing out: replace it soon (Equipment panel), before its thermostat fails."), Name);
		break;
	case EAquariaEquipmentKind::AirPump:
		Message = Shown->bFailed
			? FText::Format(LOCTEXT("WearAirFailed", "{0}'s diaphragm has worn through: it pushes no air. Fit a new one (Equipment panel)."), Name)
			: FText::Format(LOCTEXT("WearAirSoon", "{0}'s diaphragm is wearing out: fit a new one soon (Equipment panel)."), Name);
		break;
	case EAquariaEquipmentKind::Feeder:
		Message = Shown->bFailed
			? FText::Format(LOCTEXT("WearFeederFailed", "{0}'s drum has jammed: it will miss its feedings. Clean it (Equipment panel), or feed by hand."), Name)
			: FText::Format(LOCTEXT("WearFeederSoon", "{0}'s drum is wearing: clean it soon (Equipment panel), before it jams."), Name);
		break;
	default:
		return;
	}
	if (Shown->bFailed)
	{
		ShowProblem(bInView ? Message : InOtherTank(*Tank, Message));
		return;
	}
	ShowReport(Message);
}

bool AAquariaHUD::ServiceEquipment(const FGuid& EquipmentId)
{
	using namespace AquariaUIFormat;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Simulation && Tank && Tank->IsRunningInSimulation() ? Simulation->FindTank(Tank->GetActiveTankId()) : nullptr;
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Filter;
	FText Name;
	double Condition = 1.0;
	bool bWears = true;
	if (!State || !AquariaEquipmentViewImplHud::DescribeEquipment(*Tank, *State, EquipmentId, Kind, Name, Condition, bWears))
	{
		ShowFeedback(LOCTEXT("ServiceNotFound", "That equipment is not in the aquarium in view."));
		return false;
	}
	if (!bWears)
	{
		ShowFeedback(Kind == EAquariaEquipmentKind::Filter
			? FText::Format(LOCTEXT("ServiceAirDriven", "{0} has no pump of its own: the air pump that drives it is what wears (Equipment panel)."), Name)
			: FText::Format(LOCTEXT("ServiceNoWear", "{0} does not wear: there is nothing to service."), Name));
		return false;
	}
	if (Condition >= AquariaWearView::AsNewCondition)
	{
		ShowFeedback(FText::Format(LOCTEXT("ServiceAsNew", "{0} is as new: there is nothing to service yet."), Name));
		return false;
	}
	const bool bWasFailed = !(Condition > 0.0);
	// Paid for (M18): the parts that make it new, at its model's service price.
	const FGuid TankId = Tank->GetActiveTankId();
	const double Fee = Tank->GetServiceCoins(EquipmentId);
	const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Service, FText::Format(LOCTEXT("ServiceCharge", "Service: {0}"), Name), Fee, TankId);
	const EAquariaPurchaseResult Paid = Simulation->Buy(Charge, [Simulation, &TankId, &EquipmentId]() { return Simulation->ServiceEquipment(TankId, EquipmentId); });
	if (Paid == EAquariaPurchaseResult::CannotAfford)
	{
		ShowFeedback(AquariaPriceView::ShortOfCoins(FText::Format(LOCTEXT("ServiceWhat", "{0}'s service"), Name), Fee, Simulation->GetEconomy().Funds));
		return false;
	}
	if (Paid != EAquariaPurchaseResult::Done)
	{
		ShowFeedback(FText::Format(LOCTEXT("ServiceFailed", "{0} could not be serviced."), Name));
		return false;
	}
	// A part the player has switched off is as new, but does nothing until it is switched on.
	const FAquariaTankState* After = Simulation->FindTank(Tank->GetActiveTankId());
	const FAquariaFilterState* Filter = After ? After->FindFilter(EquipmentId) : nullptr;
	const FAquariaHeaterState* Heater = After ? After->FindHeater(EquipmentId) : nullptr;
	const FAquariaAirPumpState* Pump = After ? After->FindAirPump(EquipmentId) : nullptr;
	const FAquariaFeederState* Feeder = After ? After->FindFeeder(EquipmentId) : nullptr;
	FText Message;
	switch (Kind)
	{
	case EAquariaEquipmentKind::Filter:
		Message = Filter && !Filter->bPowered
			? FText::Format(LOCTEXT("ServicedFilterOff", "{0}'s pump serviced: a new impeller. The filter is switched off: switch it on to filter again."), Name)
			: bWasFailed
			? FText::Format(LOCTEXT("ServicedFilterFailed", "{0}'s pump serviced: a new impeller, and the filter flows again at full flow."), Name)
			: FText::Format(LOCTEXT("ServicedFilter", "{0}'s pump serviced: a new impeller, as new at full flow. Its media were not touched."), Name);
		break;
	case EAquariaEquipmentKind::Heater:
		Message = Heater && !Heater->bPowered
			? FText::Format(LOCTEXT("ServicedHeaterOff", "{0} replaced with a new one, set the same. It is switched off: switch it on to heat."), Name)
			: bWasFailed
			? FText::Format(LOCTEXT("ServicedHeaterFailed", "{0} replaced with a new one, set the same: it heats again."), Name)
			: FText::Format(LOCTEXT("ServicedHeater", "{0} replaced with a new one, set the same."), Name);
		break;
	case EAquariaEquipmentKind::AirPump:
		Message = Pump && Pump->Mode == EAquariaAirPumpMode::Off
			? FText::Format(LOCTEXT("ServicedAirOff", "{0} has a new diaphragm. It is set to Off: choose At night or Always to run it."), Name)
			: bWasFailed
			? FText::Format(LOCTEXT("ServicedAirFailed", "{0} has a new diaphragm: it pushes air again."), Name)
			: FText::Format(LOCTEXT("ServicedAir", "{0} has a new diaphragm: it pushes all its air again."), Name);
		break;
	default:
		Message = Feeder && !Feeder->bPowered
			? FText::Format(LOCTEXT("ServicedFeederOff", "{0}'s drum cleaned: as new. It is switched off: switch it on to feed."), Name)
			: bWasFailed && Feeder && !Feeder->FeedingHours.IsEmpty()
			? FText::Format(LOCTEXT("ServicedFeederFailed", "{0}'s drum cleaned: it feeds again at its next time."), Name)
			: FText::Format(LOCTEXT("ServicedFeeder", "{0}'s drum cleaned: as new."), Name);
		break;
	}
	ShowFeedback(AquariaPriceView::WithPaid(Message, Fee));
	RefreshNow();
	return true;
}

void AAquariaHUD::ShowDeaths(const FGuid& TankId, const FAquariaStepReport& Report)
{
	const AAquariaTankActor* Tank = FindRunningTank(TankId);
	if (!Tank || Report.Deaths.IsEmpty())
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
	ShowProblem(Tank == GetViewedTank() ? Message : InOtherTank(*Tank, Message));
}

void AAquariaHUD::ShowCareDays(const FGuid& TankId, const FAquariaStepReport& Report)
{
	const AAquariaTankActor* Tank = GetViewedTank();
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (!Tank || !Simulation || Tank->GetActiveTankId() != TankId || Report.CareDays.IsEmpty())
	{
		return;
	}
	using namespace AquariaUIFormat;
	// Only the last day closed in the step is said (a catch-up can close more than one).
	const FAquariaCareDay& Day = Report.CareDays.Last();
	const FAquariaEconomyState& Economy = Simulation->GetEconomy();
	ShowReport(FText::Format(LOCTEXT("DayPaid", "Day {0} is over: the tank earned {1} for {2} care. Reputation {3} ({4}). Finance panel for details."),
		FText::AsNumber(Day.Day), AquariaFinanceView::Coins(Day.Income), Percent(Day.Care),
		FText::AsNumber(FMath::FloorToInt32(FMath::Clamp(Economy.Reputation, 0.0, AquariaEconomy::MaxReputation))),
		AquariaFinanceView::ReputationWord(Economy.Reputation)));
}

void AAquariaHUD::NoteUnlocks(bool bAnnounce, bool bAppend)
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	if (!Simulation || !Tank)
	{
		UnlocksNotedFor.Reset();
		UnlockedOffers.Reset();
		return;
	}
	const TArray<FAquariaUnlockable> Offers = AquariaUnlockView::Gather(Tank->Setup);
	TSet<FName> Now = AquariaUnlockView::GetUnlockedIds(Offers, Simulation->GetProgression());
	if (bAnnounce && UnlocksNotedFor.Get() == Tank)
	{
		const FText Said = AquariaUnlockView::Announcement(AquariaUnlockView::GetNewlyUnlocked(Offers, UnlockedOffers, Now));
		if (!Said.IsEmpty())
		{
			ShowReport(bAppend && !Feedback.IsEmpty() ? FText::Format(LOCTEXT("FeedbackThenUnlocks", "{0}\n{1}"), Feedback, Said) : Said);
		}
	}
	UnlockedOffers = MoveTemp(Now);
	UnlocksNotedFor = Tank;
}

void AAquariaHUD::NoteCycle(const FGuid& TankId, bool bAnnounce, bool bAppend)
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const FAquariaTankState* State = Simulation ? Simulation->FindTank(TankId) : nullptr;
	if (!State)
	{
		NotedCycles.Remove(TankId);
		return;
	}
	const FAquariaCycleStatus Cycle = AquariaCycling::Assess(*State, Simulation->GetTuning(), Simulation->GetWaterGuidance());
	const TOptional<EAquariaCycleStage> Before = NotedCycles.Contains(TankId) ? TOptional<EAquariaCycleStage>(NotedCycles[TankId]) : TOptional<EAquariaCycleStage>();
	NotedCycles.Add(TankId, AquariaRoomView::NotedStage(Before.GetPtrOrNull(), Cycle.Stage));
	FText Said = AquariaRoomView::CycledNotice(Before.GetPtrOrNull(), Cycle, !State->Fish.IsEmpty());
	if (!bAnnounce || Said.IsEmpty())
	{
		return;
	}
	// As the other messages: only of a tank the room runs, so it can be named.
	const AAquariaTankActor* Viewed = GetViewedTank();
	const AAquariaTankActor* Tank = FindRunningTank(TankId);
	if (!Tank)
	{
		return;
	}
	if (Tank != Viewed)
	{
		Said = InOtherTank(*Tank, Said);
	}
	ShowReport(bAppend && !Feedback.IsEmpty() ? FText::Format(LOCTEXT("FeedbackThenCycled", "{0}\n{1}"), Feedback, Said) : Said);
}

void AAquariaHUD::ShowCompletedObjectives(const FAquariaStepReport& Report)
{
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const UAquariaObjectiveCatalog* Catalog = Simulation ? Simulation->GetObjectiveCatalog() : nullptr;
	auto NameOf = [Catalog](FName ObjectiveId)
	{
		const UAquariaObjectiveDefinition* Definition = Catalog ? Catalog->FindObjective(ObjectiveId) : nullptr;
		return Definition && !Definition->DisplayName.IsEmpty() ? Definition->DisplayName : AquariaUIFormat::NameFromId(ObjectiveId);
	};
	if (Report.CompletedObjectives.Num() == 1)
	{
		const FAquariaObjectiveCompletion& Done = Report.CompletedObjectives[0];
		ShowReport(AquariaObjectivesView::Completed(NameOf(Done.ObjectiveId), 1, Done.RewardCoins, Done.RewardReputation));
		return;
	}
	// Several at once (a catch-up, or one opening another): one message for all.
	TArray<FText> Names;
	double Coins = 0.0;
	double Reputation = 0.0;
	for (const FAquariaObjectiveCompletion& Done : Report.CompletedObjectives)
	{
		Names.Add(NameOf(Done.ObjectiveId));
		Coins += Done.RewardCoins;
		Reputation += Done.RewardReputation;
	}
	ShowReport(AquariaObjectivesView::Completed(FText::Join(FText::FromString(TEXT(", ")), Names), Names.Num(), Coins, Reputation));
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
	// What the loaded game has unlocked, and how far its tanks have cycled, is not news.
	NoteUnlocks(false, false);
	NoteCycle(TankId, false, false);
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
	/** A camera view in words, as the View button's tooltip names the next one. */
	FText CameraViewName(EAquariaCameraView View)
	{
		switch (View)
		{
		case EAquariaCameraView::Top:   return LOCTEXT("ViewTopName", "top");
		case EAquariaCameraView::Left:  return LOCTEXT("ViewLeftName", "left side");
		case EAquariaCameraView::Right: return LOCTEXT("ViewRightName", "right side");
		default:                        return LOCTEXT("ViewFrontName", "front");
		}
	}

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
	if (const UAquariaAutoSaveSubsystem* AutoSave = GetAutoSave(); AutoSave && AutoSave->IsActive())
	{
		// The game goes on from the save by itself (M34), and says so.
		return;
	}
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

void AAquariaHUD::ShowReport(const FText& Text)
{
	if (IsProblemShowing())
	{
		return;
	}
	ShowFeedback(Text);
	Chime(EAquariaSynthCue::Report);
}

void AAquariaHUD::ShowProblem(const FText& Text)
{
	TArray<FText> Problems = IsProblemShowing() ? ShownProblems : TArray<FText>();
	Problems.Add(Text);
	if (Problems.Num() > MaxProblemLines)
	{
		Problems.RemoveAt(0, Problems.Num() - MaxProblemLines);
	}
	ShowFeedback(FText::Join(FText::FromString(TEXT("\n")), Problems));
	ShownProblems = MoveTemp(Problems);
	Chime(EAquariaSynthCue::Problem);
}

void AAquariaHUD::Chime(EAquariaSynthCue Cue)
{
	if (!PendingChime.IsSet() || Cue == EAquariaSynthCue::Problem)
	{
		PendingChime = Cue;
	}
	if (!bSayingStep)
	{
		FlushChime();
	}
}

void AAquariaHUD::FlushChime()
{
	if (PendingChime.IsSet())
	{
		if (!bUIHidden || bFeedbackWhenHidden)
		{
			PlayUiSound(PendingChime.GetValue());
		}
		PendingChime.Reset();
	}
}

bool AAquariaHUD::IsProblemShowing() const
{
	return !ShownProblems.IsEmpty() && !Feedback.IsEmpty() && FPlatformTime::Seconds() - FeedbackShownAtSeconds <= FeedbackSeconds;
}

const AAquariaTankActor* AAquariaHUD::FindRunningTank(const FGuid& TankId) const
{
	const AAquariaTankActor* Viewed = GetViewedTank();
	if (Viewed && Viewed->GetActiveTankId() == TankId)
	{
		return Viewed;
	}
	if (const UAquariaRoomSubsystem* Room = GetRoom())
	{
		for (const AAquariaTankActor* Tank : Room->GetTanks())
		{
			if (Tank && Tank->GetActiveTankId() == TankId)
			{
				return Tank;
			}
		}
	}
	return nullptr;
}

FText AAquariaHUD::InOtherTank(const AAquariaTankActor& Tank, const FText& Message) const
{
	const UAquariaRoomSubsystem* Room = GetRoom();
	const UAquariaTankFormatDefinition* Format = Room ? Room->FindFormatOf(Tank) : nullptr;
	const FText Name = Format && !Format->DisplayName.IsEmpty() ? Format->DisplayName : FText::FromString(Tank.GetActorNameOrLabel());
	const FAquariaBoughtTank* Bought = Room ? Room->FindBoughtTank(Tank.GetTankId()) : nullptr;
	return Bought && Bought->Slot > 0
		? FText::Format(LOCTEXT("InOtherTankPlace", "In {0}, place {1} (not in view): {2}"), Name, FText::AsNumber(Bought->Slot), Message)
		: FText::Format(LOCTEXT("InOtherTank", "In {0} (not in view): {1}"), Name, Message);
}

void AAquariaHUD::ShowFeedback(const FText& Text, bool bEvenWhenUIHidden)
{
	ShownProblems.Reset();
	Feedback = Text;
	++FeedbackCount;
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
	case EAquariaHudPanel::Algae:      OpenPanel(EAquariaHudPanel::Finance); break;
	case EAquariaHudPanel::Finance:    OpenPanel(EAquariaHudPanel::Goals); break;
	case EAquariaHudPanel::Goals:      OpenPanel(EAquariaHudPanel::Species); break;
	case EAquariaHudPanel::Species:    OpenPanel(EAquariaHudPanel::Tanks); break;
	default:                           OpenPanel(EAquariaHudPanel::None); break;
	}
}

void AAquariaHUD::ToggleSettingsPanel()
{
	TogglePanelShown(EAquariaHudPanel::Settings);
}

void AAquariaHUD::ToggleHelpPanel()
{
	TogglePanelShown(EAquariaHudPanel::Help);
}

void AAquariaHUD::TogglePanelShown(EAquariaHudPanel Which)
{
	if (Panel == Which && !bUIHidden)
	{
		OpenPanel(EAquariaHudPanel::None);
		return;
	}
	bUIHidden = false;
	OpenPanel(Which);
}

void AAquariaHUD::ShowCameraView(EAquariaCameraView View)
{
	switch (View)
	{
	case EAquariaCameraView::Top:
		ShowFeedback(LOCTEXT("ViewTop", "Top view: the aquascape's layout from above."));
		break;
	case EAquariaCameraView::Left:
		ShowFeedback(LOCTEXT("ViewLeft", "Left side view: how far back things stand."));
		break;
	case EAquariaCameraView::Right:
		ShowFeedback(LOCTEXT("ViewRight", "Right side view: how far back things stand."));
		break;
	default:
		ShowFeedback(LOCTEXT("ViewFront", "Front view."));
		break;
	}
}

void AAquariaHUD::ShowCameraDrift(bool bDrifting)
{
	ShowFeedback(bDrifting
		? LOCTEXT("DriftOn", "Drift: the camera sways slowly about the front. V or moving the camera stops it.")
		: LOCTEXT("DriftOff", "Drift stopped."));
}

bool AAquariaHUD::BeginKeyboardNavigation()
{
	if (!HudWidget)
	{
		return false;
	}
	if (bUIHidden)
	{
		ShowFeedback(LOCTEXT("NavigateHidden", "The interface is hidden: H shows it."), /*bEvenWhenUIHidden*/ true);
		return false;
	}
	// The buttons focused are the ones the player sees: a refresh waiting is pushed first.
	RefreshNow();
	return HudWidget->BeginKeyboardNavigation();
}

void AAquariaHUD::SetUIHidden(bool bHide)
{
	bUIHidden = bHide;
	RefreshNow();
}

void AAquariaHUD::SelectSpecies(FName SpeciesId)
{
	SelectedSpecies = SpeciesId == SelectedSpecies ? NAME_None : SpeciesId;
	if (!SpeciesId.IsNone())
	{
		Panel = EAquariaHudPanel::Species;
		bUIHidden = false;
	}
	RefreshNow();
}

void AAquariaHUD::SetSpeciesFilter(const FAquariaEncyclopediaFilter& Filter)
{
	SpeciesFilter = Filter;
	RefreshNow();
}

bool AAquariaHUD::BuyFish(FName SpeciesId, int32 Count)
{
	using namespace AquariaUIFormat;
	AAquariaTankActor* Tank = GetViewedTank();
	if (!Tank || !Tank->IsRunningInSimulation())
	{
		ShowFeedback(LOCTEXT("BuyFishNoTank", "No fish bought: no running aquarium in view."));
		return false;
	}
	FText Reason;
	if (!Tank->BuyFish(SpeciesId, Count, Reason))
	{
		ShowFeedback(Reason);
		RefreshNow();
		return false;
	}
	const UAquariaSpeciesDefinition* Species = Tank->FindOfferedSpecies(SpeciesId);
	const FText Name = Species && !Species->CommonName.IsEmpty() ? Species->CommonName : NameFromId(SpeciesId);
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("BoughtFish", "Bought: {0} x {1}. More fish make more waste: watch the ammonia while the filter's bacteria catch up."),
		Name, FText::AsNumber(Count)), Species ? static_cast<double>(Species->PriceCoins) * Count : 0.0));
	RefreshNow();
	return true;
}

bool AAquariaHUD::BuyTank(FName FormatId)
{
	using namespace AquariaUIFormat;
	UAquariaRoomSubsystem* Room = GetRoom();
	if (!Room)
	{
		ShowFeedback(LOCTEXT("BuyTankNoRoom", "No aquarium was bought: there is no room to set one up in."));
		return false;
	}
	FText Reason;
	AAquariaTankActor* Tank = Room->BuyTank(FormatId, Reason);
	if (!Tank)
	{
		ShowFeedback(Reason);
		return false;
	}
	const UAquariaTankFormatDefinition* Format = Room->FindFormatOf(*Tank);
	const FText Name = Format && !Format->DisplayName.IsEmpty() ? Format->DisplayName : NameFromId(FormatId);
	if (AAquariaPlayerController* Controller = Cast<AAquariaPlayerController>(GetOwningPlayerController()))
	{
		Controller->FocusTank(Tank);
	}
	// Bought but not running (the log says why): it stays bought, so say so rather than that it runs.
	const FText Message = Tank->IsRunningInSimulation()
		? FText::Format(LOCTEXT("BoughtTank", "The {0} is set up beside the room's aquariums and in view: filled, its new filter running. It has to cycle before fish go in: feed it about {1} mg of food a day, as if it held fish, and its filter's bacteria grow on the waste (the Tanks panel follows them). Meanwhile install a heater and a light from the Equipment panel."),
			Name, AquariaUIFormat::Number(GetSimulation() ? GetSimulation()->GetTuning().CyclingFoodMgPerDay : FAquariaSimTuning().CyclingFoodMgPerDay, 0))
		: FText::Format(LOCTEXT("BoughtTankNotRunning", "The {0} was bought and stands beside the room's aquariums, but it does not run: the log says why."), Name);
	ShowFeedback(AquariaPriceView::WithPaid(Message, Format ? Format->PriceCoins : 0));
	RefreshNow();
	return true;
}

UAquariaSettingsSubsystem* AAquariaHUD::GetSettingsSubsystem() const
{
	return UAquariaSettingsSubsystem::Find(this);
}

FAquariaSettings AAquariaHUD::GetSettings() const
{
	const UAquariaSettingsSubsystem* Settings = GetSettingsSubsystem();
	return Settings ? Settings->GetSettings() : FAquariaSettings();
}

void AAquariaHUD::HandleSettingsChanged(const FAquariaSettings& Settings)
{
	FeedbackSeconds = static_cast<float>(Settings.MessageSeconds);
	if (UiSound)
	{
		UiSound->SetLevel(EAquariaSynthParam::Volume, static_cast<float>(AquariaSettings::GetSoundVolume(Settings, EAquariaSoundCategory::Interface)));
	}
	RefreshNow();
}

bool AAquariaHUD::ChangeSetting(EAquariaSetting Setting, int32 Direction)
{
	UAquariaSettingsSubsystem* Settings = GetSettingsSubsystem();
	if (!Settings)
	{
		ShowFeedback(LOCTEXT("SettingsUnavailable", "Settings cannot be changed here: this world has no game instance to keep them."));
		RefreshNow();
		return false;
	}
	// The panel shows the new value; the change itself rebuilds the HUD (HandleSettingsChanged).
	return Settings->StepSetting(Setting, Direction);
}

bool AAquariaHUD::ResetSettings()
{
	UAquariaSettingsSubsystem* Settings = GetSettingsSubsystem();
	if (!Settings || !Settings->ResetToDefaults())
	{
		ShowFeedback(Settings ? LOCTEXT("SettingsAlreadyDefault", "Every setting is already at its default.")
			: LOCTEXT("SettingsResetUnavailable", "Settings cannot be changed here: this world has no game instance to keep them."));
		RefreshNow();
		return false;
	}
	ShowFeedback(LOCTEXT("SettingsReset", "Every setting is back to its default."));
	RefreshNow();
	return true;
}

UAquariaAutoSaveSubsystem* AAquariaHUD::GetAutoSave() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaAutoSaveSubsystem>() : nullptr;
}

void AAquariaHUD::HandleAutoSave(const FAquariaAutoSaveEvent& Event)
{
	bool bProblem = false;
	const FText Message = AquariaProgressView::Message(Event, bProblem);
	if (Message.IsEmpty())
	{
		MarkUIDirty();
		return;
	}
	if (bProblem)
	{
		ShowProblem(Message);
	}
	else
	{
		ShowFeedback(Message, true);
	}
	RefreshNow();
}

bool AAquariaHUD::OpenGuide()
{
	const FString Path = HelpView.GuidePath;
	if (Path.IsEmpty() || !FPaths::FileExists(Path))
	{
		ShowFeedback(FText::Format(LOCTEXT("GuideNotFound", "The player guide ({0}) is not with this copy of the game."),
			FText::FromString(AquariaHelp::GetGuideFileName())));
		RefreshNow();
		return false;
	}
	bool bOpened = false;
	if (GuideOpenerForTest)
	{
		bOpened = GuideOpenerForTest(Path);
	}
	else if (GIsAutomationTesting)
	{
		// A test never starts a text editor, even one that forgot SetGuideForTest.
		UE_LOG(LogAquaria, Display, TEXT("[AQUARIA] Help: not opening %s under automated tests."), *Path);
	}
	else
	{
		bOpened = FPlatformProcess::LaunchFileInDefaultExternalApplication(*Path, nullptr, ELaunchVerb::Open, false);
	}
	ShowFeedback(bOpened
		? LOCTEXT("GuideOpened", "The player guide opens in your text editor.")
		: FText::Format(LOCTEXT("GuideNotOpened", "No program here opens the player guide; it is {0}"), FText::FromString(Path)));
	RefreshNow();
	return bOpened;
}

void AAquariaHUD::SetGuideForTest(const FString& Path, TFunction<bool(const FString&)> Opener)
{
	HelpView = AquariaHelpView::Build(Path, HelpView.Version.ToString());
	GuideOpenerForTest = MoveTemp(Opener);
	MarkUIDirty();
}

bool AAquariaHUD::StartNewAquarium()
{
	UAquariaAutoSaveSubsystem* AutoSave = GetAutoSave();
	TArray<FString> Errors;
	if (!AutoSave || !AutoSave->StartNewAquarium(Errors))
	{
		ShowFeedback(FText::Format(LOCTEXT("StartNewFailed", "No new aquarium was started; this one goes on: {0}"),
			Errors.IsEmpty() ? LOCTEXT("StartNewUnavailable", "this world cannot start one.") : FText::FromString(Errors[0])), true);
		RefreshNow();
		return false;
	}
	ShowFeedback(LOCTEXT("StartingNew", "Starting a new aquarium..."), true);
	return true;
}

bool AAquariaHUD::KeepDisplay()
{
	UAquariaSettingsSubsystem* Settings = GetSettingsSubsystem();
	if (!Settings || !Settings->KeepDisplay())
	{
		ShowFeedback(LOCTEXT("DisplayNothingWaits", "No display change is waiting to be kept."));
		RefreshNow();
		return false;
	}
	ShowFeedback(FText::Format(LOCTEXT("DisplayKept", "The display is kept: {0}."), AquariaDisplay::Describe(AquariaDisplay::Resolve(Settings->GetSettings(), Settings->GetScreen()))));
	RefreshNow();
	return true;
}

bool AAquariaHUD::RevertDisplay()
{
	UAquariaSettingsSubsystem* Settings = GetSettingsSubsystem();
	if (!Settings || !Settings->RevertDisplay())
	{
		ShowFeedback(LOCTEXT("DisplayNothingToRevert", "No display change is waiting: there is nothing to go back from."));
		RefreshNow();
		return false;
	}
	ShowFeedback(FText::Format(LOCTEXT("DisplayReverted", "The display is back to {0}."), AquariaDisplay::Describe(AquariaDisplay::Resolve(Settings->GetSettings(), Settings->GetScreen()))));
	RefreshNow();
	return true;
}

void AAquariaHUD::HandleDisplayReverted(const FAquariaDisplayPlan& Kept)
{
	// Said even with the interface hidden: the screen changed under the player.
	ShowFeedback(FText::Format(LOCTEXT("DisplayTimedOut", "The display went back to {0}: it was not kept within {1} seconds."), AquariaDisplay::Describe(Kept),
		FText::AsNumber(FMath::RoundToInt32(AquariaDisplay::ConfirmSeconds))), true);
	RefreshNow();
}

bool AAquariaHUD::ViewTank(const FGuid& TankId)
{
	const UAquariaRoomSubsystem* Room = GetRoom();
	const TArray<AAquariaTankActor*> Tanks = Room ? Room->GetTanks() : TArray<AAquariaTankActor*>();
	// The panel names tanks by their stable ids (AquariaRoomView::Gather).
	AAquariaTankActor* const* Found = TankId.IsValid() ? Tanks.FindByPredicate([&TankId](const AAquariaTankActor* Tank) { return Tank->GetTankId() == TankId; }) : nullptr;
	AAquariaPlayerController* Controller = Cast<AAquariaPlayerController>(GetOwningPlayerController());
	if (!Found || !Controller || !Controller->FocusTank(*Found))
	{
		ShowFeedback(LOCTEXT("ViewTankGone", "That aquarium is not in the room any more."));
		RefreshNow();
		return false;
	}
	return true;
}

bool AAquariaHUD::RehomeFish(const FGuid& FishId)
{
	using namespace AquariaUIFormat;
	AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Tank && Tank->IsRunningInSimulation() ? Tank->GetSimulationState() : nullptr;
	if (!State)
	{
		ShowFeedback(LOCTEXT("RehomeNoTank", "Nothing rehomed: no running aquarium in view."));
		return false;
	}
	// Its name, before it goes.
	const FAquariaFishState* Fish = State->FindFish(FishId);
	// Every species the tank knows (a stocked one may be missing from its catalog).
	const TArray<const UAquariaSpeciesDefinition*> Known = Tank->GetKnownSpecies();
	const UAquariaSpeciesDefinition* const* Found = Fish
		? Known.FindByPredicate([Fish](const UAquariaSpeciesDefinition* Each) { return Each && Each->SpeciesId == Fish->SpeciesId; })
		: nullptr;
	const UAquariaSpeciesDefinition* Species = Found ? *Found : nullptr;
	const FText Name = Species && !Species->CommonName.IsEmpty() ? Species->CommonName : Fish ? NameFromId(Fish->SpeciesId) : FText::GetEmpty();
	FText Reason;
	if (!Tank->RehomeFish(FishId, Reason))
	{
		ShowFeedback(Reason.IsEmpty() ? LOCTEXT("RehomeFailed", "The fish could not be rehomed (the log says why).") : Reason);
		RefreshNow();
		return false;
	}
	if (SelectedFish == FishId)
	{
		SelectedFish.Invalidate();
	}
	ShowFeedback(FText::Format(LOCTEXT("Rehomed", "The {0} left for a new home. Fewer fish make less waste; what is already in the water stays."), MidSentence(Name)));
	RefreshNow();
	return true;
}

bool AAquariaHUD::InstallEquipment(EAquariaEquipmentKind Kind, FName ModelId)
{
	using namespace AquariaUIFormat;
	AAquariaTankActor* Tank = GetViewedTank();
	if (!Tank || !Tank->IsRunningInSimulation())
	{
		ShowFeedback(LOCTEXT("InstallNoTank", "Nothing installed: no running aquarium in view."));
		return false;
	}
	FText Reason;
	if (!Tank->InstallEquipment(Kind, ModelId, Reason))
	{
		ShowFeedback(Reason);
		return false;
	}
	// How it came set, from the tank as it now is.
	const FAquariaTankState* State = Tank->GetSimulationState();
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const UAquariaEquipmentDefinition* Model = nullptr;
	FText How;
	switch (Kind)
	{
	case EAquariaEquipmentKind::Heater:
		Model = Catalog ? Catalog->FindHeater(ModelId) : nullptr;
		How = State && !State->Heaters.IsEmpty()
			? FText::Format(LOCTEXT("InstalledHeaterHow", "set to {0} °C"), Compact(State->Heaters[0].SetpointC, 1))
			: LOCTEXT("InstalledHeaterHowNone", "switched on");
		break;
	case EAquariaEquipmentKind::Light:
		Model = Catalog ? Catalog->FindLight(ModelId) : nullptr;
		How = State && !State->Lights.IsEmpty()
			? FText::Format(LOCTEXT("InstalledLightHow", "on its timer from {0} to {1}"), AquariaPlantView::HourText(State->Lights[0].OnHour), AquariaPlantView::HourText(State->Lights[0].OffHour))
			: LOCTEXT("InstalledLightHowNone", "on its timer");
		break;
	case EAquariaEquipmentKind::AirPump:
	{
		Model = Catalog ? Catalog->FindAirPump(ModelId) : nullptr;
		const EAquariaAirPumpMode Mode = State && !State->AirPumps.IsEmpty() ? State->AirPumps[0].Mode : EAquariaAirPumpMode::Off;
		How = Mode == EAquariaAirPumpMode::Always ? LOCTEXT("InstalledAirAlways", "set to run all the time")
			: Mode == EAquariaAirPumpMode::LightsOff
				? (State->Lights.ContainsByPredicate([](const FAquariaLightState& Light) { return Light.bPowered; })
					? LOCTEXT("InstalledAirNight", "set to run while the lights are off")
					: LOCTEXT("InstalledAirNightDark", "set to run while the lights are off, which with no light on is all the time"))
			: LOCTEXT("InstalledAirOff", "switched off: choose when it runs on its card");
		break;
	}
	default:
		Model = Catalog ? Catalog->FindFeeder(ModelId) : nullptr;
		How = LOCTEXT("InstalledFeederHow", "full and switched off: check its times, then switch it on");
		break;
	}
	const FText Name = Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : NameFromId(ModelId);
	const FText Message = FText::Format(LOCTEXT("Installed", "The {0} was installed, {1}. {2}"), MidSentence(Name), How, Model ? Model->Description : FText::GetEmpty());
	ShowFeedback(AquariaPriceView::WithPaid(Message, Model ? Model->PriceCoins : 0));
	RefreshNow();
	return true;
}

bool AAquariaHUD::RemoveEquipment(const FGuid& EquipmentId)
{
	using namespace AquariaUIFormat;
	AAquariaTankActor* Tank = GetViewedTank();
	const FAquariaTankState* State = Tank && Tank->IsRunningInSimulation() ? Tank->GetSimulationState() : nullptr;
	EAquariaEquipmentKind Kind = EAquariaEquipmentKind::Filter;
	FText Name;
	double Condition = 1.0;
	bool bWears = true;
	if (!State || !AquariaEquipmentViewImplHud::DescribeEquipment(*Tank, *State, EquipmentId, Kind, Name, Condition, bWears))
	{
		ShowFeedback(LOCTEXT("RemoveNotFound", "That part is not in the aquarium in view."));
		return false;
	}
	FText Reason;
	if (!Tank->RemoveEquipment(EquipmentId, Reason))
	{
		ShowFeedback(Reason);
		return false;
	}
	// What follows, from the tank as it now is.
	const FAquariaTankState* After = Tank->GetSimulationState();
	FText Then;
	switch (Kind)
	{
	case EAquariaEquipmentKind::Heater:
		Then = !After || !After->Heaters.IsEmpty() ? FText::GetEmpty()
			: After->HeatLossWPerK > 0.0 ? LOCTEXT("RemovedHeaterThen", "The water now drifts toward the room's temperature.")
			: LOCTEXT("RemovedHeaterThenFixed", "This aquarium's temperature is held fixed, so the water keeps it.");
		break;
	case EAquariaEquipmentKind::Light:
		Then = After && After->Lights.IsEmpty() ? LOCTEXT("RemovedLightThen", "The tank is dark: algae stop growing, and plants slowly shrink, shedding leaves that rot into ammonia.") : FText::GetEmpty();
		break;
	case EAquariaEquipmentKind::AirPump:
		Then = After && After->AirPumps.IsEmpty() && After->Filters.ContainsByPredicate([](const FAquariaFilterState& Filter) { return Filter.IsAirDriven(); })
			? LOCTEXT("RemovedAirThenFilter", "The sponge filter it drove has stopped: install an air pump or swap the filter.")
			: FText::GetEmpty();
		break;
	default:
		Then = After && After->Feeders.IsEmpty() ? LOCTEXT("RemovedFeederThen", "Feed the fish by hand.") : FText::GetEmpty();
		break;
	}
	ShowFeedback(Then.IsEmpty() ? FText::Format(LOCTEXT("RemovedOnly", "The {0} was taken out."), MidSentence(Name))
		: FText::Format(LOCTEXT("Removed", "The {0} was taken out. {1}"), MidSentence(Name), Then));
	RefreshNow();
	return true;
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
	// A replacement is a fresh medium, paid for at its price (M18); rinsing is free. A medium the
	// catalog does not know is replaced from the slot's saved values, with no price to pay.
	const FGuid TankId = Tank->GetActiveTankId();
	const double Price = Method == EAquariaMediaCleaning::Replace && Definition ? Definition->PriceCoins : 0.0;
	const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, MediaName, Price, TankId);
	const EAquariaPurchaseResult Paid = Simulation->Buy(Charge, [&]()
	{
		return bFreshFromCatalog
			? Simulation->ReplaceFilterMedia(TankId, FilterId, SlotId, Definition->Spec)
			: Simulation->CleanFilterMedia(TankId, FilterId, SlotId, Method);
	});
	if (Paid == EAquariaPurchaseResult::CannotAfford)
	{
		ShowFeedback(AquariaPriceView::ShortOfCoins(FText::Format(LOCTEXT("FreshMediumWhat", "Fresh {0}"), MidSentence(MediaName)), Price, Simulation->GetEconomy().Funds));
		return false;
	}
	if (Paid != EAquariaPurchaseResult::Done)
	{
		ShowFeedback(FText::Format(LOCTEXT("CleanFailed", "{0} could not be maintained."), MediaName));
		return false;
	}
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("Cleaned", "{0}: {1}. {2}"), MediaName, Action->Label, Action->Consequence), Price));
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
	// A medium of another kind is sold only once unlocked (M20); a fresh one of the installed kind always is.
	if (!bSameMedium)
	{
		const FAquariaUnlockView Lock = AquariaUnlockView::Make(Medium->Unlock, &Simulation->GetProgression(), Simulation->GetObjectiveCatalog());
		if (!Lock.bUnlocked)
		{
			ShowFeedback(FText::Format(LOCTEXT("SwapLocked", "{0} is locked. {1}"), NewName, Lock.Reason));
			return false;
		}
	}
	// Paid for at the new medium's price (M18).
	const FGuid TankId = Tank->GetActiveTankId();
	const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, NewName, Medium->PriceCoins, TankId);
	const EAquariaPurchaseResult Paid = Simulation->Buy(Charge, [&]() { return Simulation->ReplaceFilterMedia(TankId, FilterId, SlotId, Medium->Spec); });
	if (Paid == EAquariaPurchaseResult::CannotAfford)
	{
		ShowFeedback(AquariaPriceView::ShortOfCoins(NewName, Medium->PriceCoins, Simulation->GetEconomy().Funds));
		return false;
	}
	if (Paid != EAquariaPurchaseResult::Done)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapFailed", "The {0} could not be put in (the log says why)."), NewName));
		return false;
	}
	ShowFeedback(AquariaPriceView::WithPaid(bSameMedium
		? FText::Format(LOCTEXT("SwappedFresh", "Fresh {0} put in. {1}"), MidSentence(NewName), Medium->Description)
		: FText::Format(LOCTEXT("Swapped", "The {0} was swapped for {1}. {2}"), OldName, MidSentence(NewName), Medium->Description), Medium->PriceCoins));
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
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("SwappedHeater", "The {0} was swapped for the {1}, set to {2} °C. {3}"), OldName, MidSentence(NewName),
		Compact(Installed ? Installed->SetpointC : Model->DefaultSetpointC, 1), Model->Description), Model->PriceCoins));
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
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("SwappedLight", "The {0} was swapped for the {1}, on the same timer. {2}"), OldName, MidSentence(NewName), Model->Description),
		Model->PriceCoins));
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
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("SwappedAirPump", "The {0} was swapped for the {1}, in the same mode. {2}"), OldName, MidSentence(NewName), Model->Description),
		Model->PriceCoins));
	RefreshNow();
	return true;
}

bool AAquariaHUD::FindViewedFeeder(const FGuid& FeederId, const FText& NotFound, AAquariaTankActor*& OutTank, const FAquariaFeederState*& OutFeeder)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	OutTank = GetViewedTank();
	const FAquariaTankState* State = Simulation && OutTank && OutTank->IsRunningInSimulation() ? Simulation->FindTank(OutTank->GetActiveTankId()) : nullptr;
	OutFeeder = State ? State->FindFeeder(FeederId) : nullptr;
	if (!OutFeeder)
	{
		ShowFeedback(NotFound);
		return false;
	}
	return true;
}

bool AAquariaHUD::ApplyFeedingHours(const FGuid& FeederId, const TArray<double>& Hours, const FText& Done)
{
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const AAquariaTankActor* Tank = GetViewedTank();
	if (!Simulation || !Tank || !Simulation->SetFeederSchedule(Tank->GetActiveTankId(), FeederId, Hours))
	{
		ShowFeedback(LOCTEXT("FeedingTimesFailed", "The feeding times could not be set."));
		return false;
	}
	ShowFeedback(Done);
	RefreshNow();
	return true;
}

bool AAquariaHUD::MoveFeedingTime(const FGuid& FeederId, int32 Index, double DeltaHours)
{
	using namespace AquariaUIFormat;
	AAquariaTankActor* Tank = nullptr;
	const FAquariaFeederState* Feeder = nullptr;
	if (!FindViewedFeeder(FeederId, LOCTEXT("MoveFeedingNotFound", "That feeder is not in the aquarium in view."), Tank, Feeder))
	{
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId);
	if (!Feeder->FeedingHours.IsValidIndex(Index))
	{
		ShowFeedback(FText::Format(LOCTEXT("MoveFeedingNoTime", "{0} has no such feeding time."), Name));
		return false;
	}
	if (!FMath::IsFinite(DeltaHours) || FMath::IsNearlyZero(DeltaHours))
	{
		ShowFeedback(FText::Format(LOCTEXT("MoveFeedingNoStep", "{0}'s feeding time was not moved."), Name));
		return false;
	}
	const double From = Feeder->FeedingHours[Index];
	const double To = FMath::Fmod(FMath::Fmod(From + DeltaHours, 24.0) + 24.0, 24.0);
	const TArray<double> Hours = AquariaEquipmentView::MoveFeedingHour(Feeder->FeedingHours, Index, DeltaHours, Feeder->MaxFeedingsPerDay);
	if (Hours.IsEmpty())
	{
		ShowFeedback(FText::Format(LOCTEXT("MoveFeedingTooClose", "{0} cannot feed at {1}: its feedings must be at least {2} h apart."),
			Name, AquariaPlantView::HourText(To), Compact(FAquariaFeederSpec::MinFeedingGapHours, 1)));
		return false;
	}
	return ApplyFeedingHours(FeederId, Hours, FText::Format(LOCTEXT("MovedFeeding", "{0} now feeds at {1} (the {2} feeding moved to {3})."),
		Name, AquariaEquipmentView::FeedingTimesText(Hours), AquariaPlantView::HourText(From), AquariaPlantView::HourText(To)));
}

bool AAquariaHUD::AddFeedingTime(const FGuid& FeederId)
{
	using namespace AquariaUIFormat;
	AAquariaTankActor* Tank = nullptr;
	const FAquariaFeederState* Feeder = nullptr;
	if (!FindViewedFeeder(FeederId, LOCTEXT("AddFeedingNotFound", "That feeder is not in the aquarium in view."), Tank, Feeder))
	{
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId);
	if (Feeder->FeedingHours.Num() >= Feeder->MaxFeedingsPerDay)
	{
		ShowFeedback(FText::Format(LOCTEXT("AddFeedingMax", "{0} gives at most {1} {1}|plural(one=feeding,other=feedings) a day."), Name, Feeder->MaxFeedingsPerDay));
		return false;
	}
	double Hour = 0.0;
	if (!AquariaEquipmentView::FindFeedingToAdd(Feeder->FeedingHours, Feeder->MaxFeedingsPerDay, Hour))
	{
		ShowFeedback(FText::Format(LOCTEXT("AddFeedingNoRoom", "{0} has no free hour from 08:00 to 21:00 for another feeding: its feedings must be at least {1} h apart."),
			Name, Compact(FAquariaFeederSpec::MinFeedingGapHours, 1)));
		return false;
	}
	TArray<double> Hours = Feeder->FeedingHours;
	Hours.Add(Hour);
	Hours.Sort();
	const FText Daily = AquariaEquipmentView::FoodText(FMath::Max(Feeder->PortionMg, 0.0) * Hours.Num());
	return ApplyFeedingHours(FeederId, Hours, Hours.Num() == 1
		? FText::Format(LOCTEXT("AddedFirstFeeding", "{0} now feeds at {1}: {2} a day."), Name, AquariaPlantView::HourText(Hour), Daily)
		: FText::Format(LOCTEXT("AddedFeeding", "{0} now also feeds at {1}: {2} a day in {3} feedings."), Name, AquariaPlantView::HourText(Hour), Daily, Hours.Num()));
}

bool AAquariaHUD::RemoveFeedingTime(const FGuid& FeederId, int32 Index)
{
	AAquariaTankActor* Tank = nullptr;
	const FAquariaFeederState* Feeder = nullptr;
	if (!FindViewedFeeder(FeederId, LOCTEXT("RemoveFeedingNotFound", "That feeder is not in the aquarium in view."), Tank, Feeder))
	{
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId);
	if (!Feeder->FeedingHours.IsValidIndex(Index))
	{
		ShowFeedback(FText::Format(LOCTEXT("RemoveFeedingNoTime", "{0} has no such feeding time."), Name));
		return false;
	}
	const FText Time = AquariaPlantView::HourText(Feeder->FeedingHours[Index]);
	const TArray<double> Hours = AquariaEquipmentView::RemoveFeedingHour(Feeder->FeedingHours, Index);
	return ApplyFeedingHours(FeederId, Hours, Hours.IsEmpty()
		? FText::Format(LOCTEXT("RemovedLastFeeding", "{0} no longer feeds at {1} and has no feeding times left: it does not feed until you add one."), Name, Time)
		: FText::Format(LOCTEXT("RemovedFeeding", "{0} no longer feeds at {1}: it feeds at {2}."), Name, Time, AquariaEquipmentView::FeedingTimesText(Hours)));
}

bool AAquariaHUD::SetFeederPortion(const FGuid& FeederId, double PortionMg)
{
	using AquariaEquipmentView::FoodText;
	AAquariaTankActor* Tank = nullptr;
	const FAquariaFeederState* Feeder = nullptr;
	if (!FindViewedFeeder(FeederId, LOCTEXT("PortionNotFound", "That feeder is not in the aquarium in view."), Tank, Feeder))
	{
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId);
	if (!FMath::IsFinite(PortionMg) || PortionMg < Feeder->MinPortionMg - UE_KINDA_SMALL_NUMBER || PortionMg > Feeder->MaxPortionMg + UE_KINDA_SMALL_NUMBER)
	{
		ShowFeedback(FText::Format(LOCTEXT("PortionOffRange", "{0} drops from {1} to {2} a feeding."), Name, FoodText(Feeder->MinPortionMg), FoodText(Feeder->MaxPortionMg)));
		return false;
	}
	if (FMath::IsNearlyEqual(PortionMg, Feeder->PortionMg, UE_KINDA_SMALL_NUMBER))
	{
		ShowFeedback(FText::Format(LOCTEXT("PortionSame", "{0} already drops {1} a feeding."), Name, FoodText(PortionMg)));
		return false;
	}
	const double Before = Feeder->PortionMg;
	const int32 Feedings = Feeder->FeedingHours.Num();
	// As the equipment panel: the daily food is judged only while the feeder feeds.
	const bool bFeeds = Feeder->bPowered && Feedings > 0;
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (!Simulation->SetFeederPortion(Tank->GetActiveTankId(), FeederId, PortionMg))
	{
		ShowFeedback(FText::Format(LOCTEXT("PortionFailed", "{0}'s portion could not be set."), Name));
		return false;
	}
	FText Result = FText::Format(LOCTEXT("PortionSet", "{0} now drops {1} a feeding (was {2})."), Name, FoodText(PortionMg), FoodText(Before));
	if (const FAquariaTankState* State = Simulation->FindTank(Tank->GetActiveTankId()))
	{
		const double RationMg = FAquariaTankSimulator::GetDailyRationMg(*State, Simulation->GetTuning());
		const double DailyMg = PortionMg * Feedings;
		if (bFeeds && RationMg > 0.0 && DailyMg > AquariaEquipmentView::OverfeedingShare * RationMg)
		{
			Result = FText::Format(LOCTEXT("PortionOverfeeds", "{0} That is {1} a day, more than the fish eat ({2}): what they leave rots in the water."),
				Result, FoodText(DailyMg), FoodText(RationMg));
		}
	}
	ShowFeedback(Result);
	RefreshNow();
	return true;
}

bool AAquariaHUD::ToggleFeeder(const FGuid& FeederId)
{
	AAquariaTankActor* Tank = nullptr;
	const FAquariaFeederState* Feeder = nullptr;
	if (!FindViewedFeeder(FeederId, LOCTEXT("ToggleFeederNotFound", "That feeder is not in the aquarium in view."), Tank, Feeder))
	{
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId);
	const bool bOn = !Feeder->bPowered;
	const bool bNoTimes = Feeder->FeedingHours.IsEmpty();
	const bool bEmpty = !(Feeder->FoodInHopperMg > 0.0);
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (!Simulation->SetFeederPowered(Tank->GetActiveTankId(), FeederId, bOn))
	{
		ShowFeedback(FText::Format(LOCTEXT("ToggleFeederFailed", "{0} could not be switched."), Name));
		return false;
	}
	const FAquariaTankState* State = Simulation->FindTank(Tank->GetActiveTankId());
	const FAquariaFeederState* After = State ? State->FindFeeder(FeederId) : nullptr;
	const double HourOfDay = State ? FMath::Fmod(AquariaUnits::StartHourOfDay + State->SimTimeSeconds / AquariaUnits::SecondsPerHour, 24.0) : 0.0;
	ShowFeedback(!bOn ? FText::Format(LOCTEXT("FeederSwitchedOff", "{0} switched off: feed the fish by hand while it is off."), Name)
		: bNoTimes ? FText::Format(LOCTEXT("FeederSwitchedOnNoTimes", "{0} switched on, but it has no feeding times: add one."), Name)
		: bEmpty ? FText::Format(LOCTEXT("FeederSwitchedOnEmpty", "{0} switched on, but its hopper is empty: refill it, or it misses its feedings."), Name)
		: FText::Format(LOCTEXT("FeederSwitchedOn", "{0} switched on: its next feeding is at {1}."), Name,
			AquariaPlantView::HourText(After ? After->GetNextFeedingHour(HourOfDay) : 0.0)));
	RefreshNow();
	return true;
}

bool AAquariaHUD::RefillFeeder(const FGuid& FeederId)
{
	using AquariaEquipmentView::FoodText;
	AAquariaTankActor* Tank = nullptr;
	const FAquariaFeederState* Feeder = nullptr;
	if (!FindViewedFeeder(FeederId, LOCTEXT("RefillNotFound", "That feeder is not in the aquarium in view."), Tank, Feeder))
	{
		return false;
	}
	const FText Name = AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId);
	if (Feeder->FoodInHopperMg >= Feeder->HopperCapacityMg)
	{
		ShowFeedback(FText::Format(LOCTEXT("RefillFull", "{0}'s hopper is already full."), Name));
		return false;
	}
	const double CapacityMg = Feeder->HopperCapacityMg;
	// The food it adds is paid for (M18): supplies at the catalog's price a gram.
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	const FGuid TankId = Tank->GetActiveTankId();
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const double Price = Catalog ? Catalog->GetRefillCoins(CapacityMg - Feeder->FoodInHopperMg) : 0.0;
	const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Supplies, LOCTEXT("FeederFood", "Feeder food"), Price, TankId);
	double AddedMg = -1.0;
	const EAquariaPurchaseResult Paid = Simulation->Buy(Charge, [&]()
	{
		AddedMg = Simulation->RefillFeeder(TankId, FeederId);
		return AddedMg > 0.0;
	});
	if (Paid == EAquariaPurchaseResult::CannotAfford)
	{
		ShowFeedback(AquariaPriceView::ShortOfCoins(FText::Format(LOCTEXT("RefillWhat", "Food to fill {0}'s hopper"), Name), Price, Simulation->GetEconomy().Funds));
		return false;
	}
	if (Paid != EAquariaPurchaseResult::Done)
	{
		ShowFeedback(FText::Format(LOCTEXT("RefillFailed", "{0} could not be refilled."), Name));
		return false;
	}
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("Refilled", "{0}'s hopper refilled: {1} of food added, {2} in all. Food in the hopper keeps until it drops."),
		Name, FoodText(AddedMg), FoodText(CapacityMg)), Price));
	RefreshNow();
	return true;
}

bool AAquariaHUD::ReplaceFeeder(const FGuid& FeederId, FName ModelId)
{
	using namespace AquariaUIFormat;
	AAquariaTankActor* Tank = nullptr;
	const FAquariaFeederState* Feeder = nullptr;
	if (!FindViewedFeeder(FeederId, LOCTEXT("SwapFeederNotFound", "That feeder is not in the aquarium in view."), Tank, Feeder))
	{
		return false;
	}
	// The tank swaps its first feeder (the one its layout draws); the panel offers swaps on it only.
	const FAquariaTankState* State = Tank->GetSimulationState();
	if (!State || Feeder != &State->Feeders[0])
	{
		ShowFeedback(LOCTEXT("SwapFeederNotFirst", "Only the tank's first feeder can be swapped."));
		return false;
	}
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const UAquariaFeederDefinition* Model = Catalog ? Catalog->FindFeeder(ModelId) : nullptr;
	if (!Model)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapFeederUnknown", "{0} is not among this aquarium's equipment."), NameFromId(ModelId)));
		return false;
	}
	const FText NewName = Model->DisplayName.IsEmpty() ? NameFromId(ModelId) : Model->DisplayName;
	const FText OldName = MidSentence(AquariaEquipmentViewImplHud::FeederName(*Tank, Feeder->ModelId));
	if (Feeder->ModelId == ModelId)
	{
		ShowFeedback(FText::Format(LOCTEXT("SwapFeederSame", "That is the {0} already on the tank."), OldName));
		return false;
	}
	FText Reason;
	if (!Tank->ReplaceFeeder(ModelId, Reason))
	{
		ShowFeedback(Reason);
		return false;
	}
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("SwappedFeeder", "The {0} was swapped for the {1}, full, on the same times where it can. {2}"), OldName, MidSentence(NewName),
		Model->Description), Model->PriceCoins));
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
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("SwappedFilter", "The {0} was swapped for the {1}, with new media. {2}{3}"), OldName, MidSentence(NewName), Bacteria, Air),
		Model->PriceCoins));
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
	const FText AtLimit = FText::Format(LOCTEXT("BufferAtLimit", "No buffer added: the KH is already {0} dKH, as high as dosing takes it."), Number(KhBefore, 1));
	if (!(AquariaCarbonate::MaxBufferedKhDkh - State->Water.GetKhDkh() > 0.0))
	{
		// Said before any price: a dose would add nothing, so it is neither offered for sale nor paid.
		ShowFeedback(AtLimit);
		return false;
	}
	// A dose is paid for (M18): supplies at the catalog's price (in full, even when the limit lets it add less).
	const FGuid TankId = Tank->GetActiveTankId();
	const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog();
	const double Price = Catalog ? Catalog->BufferDoseCoins : 0.0;
	const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Supplies, LOCTEXT("BufferDose", "Buffer dose"), Price, TankId);
	double AddedDkh = 0.0;
	const EAquariaPurchaseResult Paid = Simulation->Buy(Charge, [&]()
	{
		AddedDkh = Simulation->AddBuffer(TankId);
		return AddedDkh > 0.0;
	});
	if (Paid == EAquariaPurchaseResult::CannotAfford)
	{
		ShowFeedback(AquariaPriceView::ShortOfCoins(LOCTEXT("BufferDoseWhat", "A dose of buffer"), Price, Simulation->GetEconomy().Funds));
		return false;
	}
	if (Paid != EAquariaPurchaseResult::Done)
	{
		ShowFeedback(LOCTEXT("BufferFailed", "No buffer added: the aquarium could not take it."));
		return false;
	}
	State = Simulation->FindTank(Tank->GetActiveTankId());
	const double KhAfter = State ? FAquariaWaterGuidance::GetTestKitKhDkh(State->Water) : KhBefore + AddedDkh;
	const double PhAfter = State ? State->Water.Ph : PhBefore;
	ShowFeedback(AquariaPriceView::WithPaid(FText::Format(LOCTEXT("BufferAdded", "Added buffer: KH {0} -> {1} dKH, pH {2} -> {3}. It steadies the pH but removes no ammonia, nitrite or nitrate; water changes do."),
		Number(KhBefore, 2), Number(KhAfter, 2), Number(PhBefore, 2), Number(PhAfter, 2)), Price));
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
	State.Help = HelpView;
	// The camera (M25): the view the View button turns to next, and the drift.
	const AAquariaPlayerController* CameraController = Cast<AAquariaPlayerController>(GetOwningPlayerController());
	const AAquariaCameraPawn* CameraPawn = CameraController ? CameraController->GetCameraPawn() : nullptr;
	const int32 ViewCount = static_cast<int32>(EAquariaCameraView::Count);
	const EAquariaCameraView ViewNow = CameraPawn ? CameraPawn->GetView() : EAquariaCameraView::Front;
	State.NextCameraView = AquariaHUDImpl::CameraViewName(static_cast<EAquariaCameraView>((static_cast<int32>(ViewNow) + 1) % ViewCount));
	State.bCameraDrifting = CameraPawn && CameraPawn->IsDrifting();
	// The player's settings (M24): how the HUD is drawn, and the Settings panel.
	const UAquariaSettingsSubsystem* SettingsSubsystem = GetSettingsSubsystem();
	const FAquariaSettings Settings = GetSettings();
	State.Display = AquariaHudTheme::MakeDisplay(Settings);
	FAquariaDisplayStatus Display;
	if (SettingsSubsystem)
	{
		Display.Screen = SettingsSubsystem->GetScreen();
		Display.bPending = SettingsSubsystem->IsDisplayPending();
		Display.SecondsLeft = SettingsSubsystem->GetDisplaySecondsLeft();
		Display.Kept = SettingsSubsystem->GetKeptDisplay();
		Display.bApplied = SettingsSubsystem->AppliesDisplay();
	}
	State.Settings = AquariaSettingsView::Build(Settings, SettingsSubsystem ? SettingsSubsystem->GetLoadNotes() : TArray<FString>(),
		SettingsSubsystem != nullptr, SettingsSubsystem && SettingsSubsystem->DidLastWriteFail(), AquariaGraphics::IsIntegratedGpu(), UAquariaSettingsSubsystem::AppliesGraphics(), Display);
	if (const UAquariaAutoSaveSubsystem* AutoSave = GetAutoSave())
	{
		const FDateTime NowUtc = FDateTime::UtcNow();
		// The local time's offset, to the minute (the two clocks are read a moment apart).
		const FTimespan Offset = FTimespan::FromMinutes(FMath::RoundToDouble((FDateTime::Now() - NowUtc).GetTotalMinutes()));
		State.Progress = AquariaProgressView::Build(AutoSave->GetStatus(), NowUtc, Offset);
	}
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
	FAquariaFinanceViewInput FinanceInput;
	FinanceInput.Economy = Simulation ? &Simulation->GetEconomy() : nullptr;
	FinanceInput.Tank = TankState;
	if (Simulation)
	{
		for (const FGuid& Id : Simulation->GetTankIds())
		{
			if (const FAquariaTankState* Each = Simulation->FindTank(Id))
			{
				FinanceInput.Tallies.Add(&Each->Care);
			}
		}
	}
	if (TankState)
	{
		State.bHasTank = true;
		State.TankName = FText::FromString(Tank->GetActorNameOrLabel());
		State.TankId = Tank->GetActiveTankId();
		State.Clock = FText::FromString(AquariaDebugText::FormatGameTime(TankState->SimTimeSeconds));

		WaterInput.Tank = TankState;
		WaterInput.Tuning = &Simulation->GetTuning();
		WaterInput.Guidance = &Simulation->GetWaterGuidance();
		WaterInput.History = WaterHistories.Find(Tank->GetActiveTankId());
		WaterInput.MediaCatalog = Tank->GetMediaCatalog();
		// Only species with fish in the tank set the temperature and pH targets.
		WaterInput.Species = GetLivingSpecies(*Tank, *TankState);
		// Prices (M18): the buttons show what they cost against the funds.
		WaterInput.Economy = FinanceInput.Economy;
		if (const UAquariaEquipmentCatalog* Catalog = Tank->GetEquipmentCatalog())
		{
			WaterInput.BufferDoseCoins = Catalog->BufferDoseCoins;
		}

		EquipmentInput.Tank = TankState;
		EquipmentInput.Tuning = &Simulation->GetTuning();
		EquipmentInput.Catalog = Tank->GetEquipmentCatalog();
		EquipmentInput.Species = WaterInput.Species;
		EquipmentInput.Economy = FinanceInput.Economy;
		EquipmentInput.Progression = Simulation ? &Simulation->GetProgression() : nullptr;
		EquipmentInput.Objectives = Simulation ? Simulation->GetObjectiveCatalog() : nullptr;
		for (const FAquariaHeaterState& Heater : TankState->Heaters)
		{
			EquipmentInput.HeaterModels.Add(Tank->FindHeaterDefinition(Heater.ModelId));
		}
		EquipmentInput.ItemsCrowdingHeater = Tank->GetItemsCrowdingHeater();
		// Why a model does not fit: in the installed part's place, or new in a tank with none (M22).
		if (EquipmentInput.Catalog)
		{
			for (const UAquariaHeaterDefinition* Model : EquipmentInput.Catalog->GetHeaters())
			{
				FText Reason;
				if ((TankState->Heaters.IsEmpty() || Model->GetEquipmentId() != TankState->Heaters[0].ModelId) && !Tank->CanFitHeater(*Model, Reason))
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
		if (EquipmentInput.Catalog)
		{
			for (const UAquariaLightDefinition* Model : EquipmentInput.Catalog->GetLights())
			{
				FText Reason;
				if ((TankState->Lights.IsEmpty() || Model->GetEquipmentId() != TankState->Lights[0].ModelId) && !Tank->CanFitLight(*Model, Reason))
				{
					EquipmentInput.LightFitProblems.Add(Model->GetEquipmentId(), Reason);
				}
			}
		}
		if (EquipmentInput.Catalog)
		{
			for (const UAquariaAirPumpDefinition* Model : EquipmentInput.Catalog->GetAirPumps())
			{
				FText Reason;
				if ((TankState->AirPumps.IsEmpty() || Model->GetEquipmentId() != TankState->AirPumps[0].ModelId) && !Tank->CanFitAirPump(*Model, Reason))
				{
					EquipmentInput.AirPumpFitProblems.Add(Model->GetEquipmentId(), Reason);
				}
			}
		}
		for (const FAquariaFeederState& Feeder : TankState->Feeders)
		{
			EquipmentInput.FeederModels.Add(Tank->FindFeederDefinition(Feeder.ModelId));
		}
		if (EquipmentInput.Catalog)
		{
			for (const UAquariaFeederDefinition* Model : EquipmentInput.Catalog->GetFeeders())
			{
				FText Reason;
				if ((TankState->Feeders.IsEmpty() || Model->GetEquipmentId() != TankState->Feeders[0].ModelId) && !Tank->CanFitFeeder(*Model, Reason))
				{
					EquipmentInput.FeederFitProblems.Add(Model->GetEquipmentId(), Reason);
				}
			}
		}

		FilterInput.Tank = TankState;
		FilterInput.Tuning = &Simulation->GetTuning();
		FilterInput.Guidance = &Simulation->GetWaterGuidance();
		FilterInput.LastReport = Simulation->FindLastReport(Tank->GetActiveTankId());
		FilterInput.StepSeconds = Simulation->GetClock().StepSeconds;
		FilterInput.TankName = State.TankName;
		FilterInput.MediaCatalog = Tank->GetMediaCatalog();
		FilterInput.Models.Add(Tank->GetInstalledFilterModel());
		FilterInput.EquipmentCatalog = Tank->GetEquipmentCatalog();
		FilterInput.Economy = FinanceInput.Economy;
		FilterInput.Progression = Simulation ? &Simulation->GetProgression() : nullptr;
		FilterInput.Objectives = Simulation ? Simulation->GetObjectiveCatalog() : nullptr;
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
	State.Finance = AquariaFinanceView::Build(FinanceInput);
	FAquariaObjectivesViewInput GoalsInput;
	// The catalog the simulation's objectives came from, whichever tank is in view (or none).
	GoalsInput.Catalog = Simulation ? Simulation->GetObjectiveCatalog() : nullptr;
	GoalsInput.Progression = Simulation ? &Simulation->GetProgression() : nullptr;
	GoalsInput.Economy = FinanceInput.Economy;
	if (TankState)
	{
		GoalsInput.Tank = TankState;
		GoalsInput.Tuning = &Simulation->GetTuning();
		GoalsInput.Guidance = &Simulation->GetWaterGuidance();
		GoalsInput.Species = Species;
	}
	State.Objectives = AquariaObjectivesView::Build(GoalsInput);

	// The encyclopedia lists the species catalog's species, or without one the tank's own.
	FAquariaEncyclopediaViewInput SpeciesInput;
	const UAquariaSpeciesCatalog* SpeciesCatalog = Tank ? Tank->GetSpeciesCatalog() : nullptr;
	SpeciesInput.Species = SpeciesCatalog ? SpeciesCatalog->GetSpecies() : Species;
	SpeciesInput.Progression = GoalsInput.Progression;
	SpeciesInput.Objectives = GoalsInput.Catalog;
	if (TankState)
	{
		SpeciesInput.Tank = TankState;
		SpeciesInput.Tuning = &Simulation->GetTuning();
		SpeciesInput.Guidance = &Simulation->GetWaterGuidance();
	}
	SpeciesInput.Economy = FinanceInput.Economy;
	SpeciesInput.Filter = SpeciesFilter;
	SpeciesInput.SelectedSpeciesId = SelectedSpecies;
	State.Encyclopedia = AquariaEncyclopediaView::Build(SpeciesInput);
	if (const UAquariaRoomSubsystem* Room = GetRoom(); Room && Simulation)
	{
		State.Room = AquariaRoomView::Build(AquariaRoomView::Gather(*Room, *Simulation, Tank));
	}
	State.Construction = AquariaConstructionView::Build(AquariaConstructionView::MakeInput(GetConstruction()));
	return State;
}

#undef LOCTEXT_NAMESPACE
