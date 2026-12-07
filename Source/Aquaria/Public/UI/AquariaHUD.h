#pragma once

#include "CoreMinimal.h"
#include "AquariaCycling.h"
#include "UI/AquariaConfirmGate.h"
#include "UI/AquariaDebugHUD.h"
#include "UI/AquariaWaterHistory.h"
#include "UI/SAquariaHud.h"
#include "AquariaHUD.generated.h"

enum class EAquariaCameraView : uint8;
class AAquariaTankActor;
struct FAquariaAutoSaveEvent;
class UAquariaAutoSaveSubsystem;
class UAquariaConstructionComponent;
class UAquariaRoomSubsystem;
class UAquariaSettingsSubsystem;
class UAquariaSpeciesDefinition;
class UAquariaSynthComponent;
class UAquariaSimulationSubsystem;
class UGameViewportClient;

/**
 * The game's HUD: hosts the Slate UI (SAquariaHud: status strip, toolbar, water-quality,
 * filtration, fish and plants panels) over the aquarium, and keeps the M2 debug overlay behind F3
 * (hidden by default).
 *
 * The UI is event-driven: simulation events (steps, feeding, maintenance, clock) mark it out of
 * date, and a timer rebuilds it at most every RefreshIntervalSeconds of real time while it is out
 * of date, so a fast simulation does not rebuild widgets every frame. The HUD also records each
 * tank's recent water readings for the trends (presentation only, never saved).
 *
 * Player actions from the panels (water changes, media cleaning, trimming, the heater) go to the simulation subsystem;
 * feeding, pause, speed and construction go through the player controller, as their keys do.
 * Construction mode (the controller's UAquariaConstructionComponent) marks the UI out of date when
 * it changes, and its messages (what a command did, why an item can't stand somewhere) are shown
 * as feedback.
 */
UCLASS()
class AQUARIA_API AAquariaHUD : public AAquariaDebugHUD
{
	GENERATED_BODY()

public:
	AAquariaHUD();

	/** Real seconds between UI rebuilds while something changed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI", meta = (ClampMin = "0.05", ClampMax = "2"))
	float RefreshIntervalSeconds = 0.25f;

	/** Real seconds the result of an action stays on screen; the player's message time setting replaces it (M24). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI", meta = (ClampMin = "1", ClampMax = "60"))
	float FeedbackSeconds = 8.0f;

	/** Opens a detail panel (None closes it). */
	void OpenPanel(EAquariaHudPanel Panel);

	/** Opens the next panel: none, water, filtration, equipment, fish, plants, algae, finance, goals, species, tanks, none. */
	void CyclePanel();

	/** The settings key (O, M24): opens the Settings panel, showing a hidden UI, or closes it when it is open. */
	void ToggleSettingsPanel();

	/** The help key (F1, M35): opens the Help panel, showing a hidden UI, or closes it when it is open. */
	void ToggleHelpPanel();

	/** Opens the player guide in the system's text editor (the Help panel's button). False if it cannot. */
	bool OpenGuide();

	/** What the Help panel shows, built once at BeginPlay (M35). */
	const FAquariaHelpView& GetHelpView() const { return HelpView; }

	/**
	 * Tests: the player guide at Path (empty: none), opened with Opener instead of the system's
	 * editor. Without an opener, OpenGuide opens nothing under automated tests.
	 */
	void SetGuideForTest(const FString& Path, TFunction<bool(const FString&)> Opener);

	/** Says which view the camera turned to (C or the View button, M25). */
	void ShowCameraView(EAquariaCameraView View);

	/** Says that the camera's drift started or stopped (V or the Drift button, M25). */
	void ShowCameraDrift(bool bDrifting);

	/** The camera's view or drift changed: the toolbar shows them at the next refresh. */
	void NotifyCameraChanged() { MarkUIDirty(); }

	/**
	 * Gives the keyboard to the HUD's buttons (Enter, M25): see SAquariaHud::BeginKeyboardNavigation.
	 * Returns false without a widget, or when the UI is hidden (which it says).
	 */
	bool BeginKeyboardNavigation();

	EAquariaHudPanel GetPanel() const { return Panel; }

	/** Hides or shows the whole UI (showcase mode). */
	void SetUIHidden(bool bHide);
	void ToggleUIHidden() { SetUIHidden(!bUIHidden); }
	bool IsUIHidden() const { return bUIHidden; }

	/** Shows one fish's needs in the fish panel (opening it). An invalid id clears the selection. */
	void SelectFish(const FGuid& FishId);
	const FGuid& GetSelectedFish() const { return SelectedFish; }

	/**
	 * Shows one species' facts in the encyclopedia (opening the Species panel, M20); the species
	 * already shown, or None, hides them.
	 */
	void SelectSpecies(FName SpeciesId);
	FName GetSelectedSpecies() const { return SelectedSpecies; }

	/** Lists only the species Filter lets through in the encyclopedia. */
	void SetSpeciesFilter(const FAquariaEncyclopediaFilter& Filter);
	const FAquariaEncyclopediaFilter& GetSpeciesFilter() const { return SpeciesFilter; }

	/**
	 * Buys Count fish of species SpeciesId for the viewed tank (M21; AAquariaTankActor::BuyFish) and
	 * says what was paid. Returns false, saying why, if none were bought: no running tank, a species
	 * it does not offer or that is locked, no room, or funds that fall short.
	 */
	bool BuyFish(FName SpeciesId, int32 Count);

	/** Rehomes living fish FishId of the viewed tank (M21): it leaves for good, with no refund. Returns false, saying why, if not. */
	bool RehomeFish(const FGuid& FishId);

	/**
	 * Buys and installs a part of model ModelId from the viewed tank's equipment catalog, in a tank
	 * with none of its kind (M22; AAquariaTankActor::InstallEquipment), paying its price, and says how
	 * it came set. Returns false, saying why, if nothing was installed.
	 */
	bool InstallEquipment(EAquariaEquipmentKind Kind, FName ModelId);

	/**
	 * Takes a heater, light, air pump or feeder out of the viewed tank (M22; AAquariaTankActor::RemoveEquipment),
	 * with no refund, and says what follows. Returns false, saying why, if nothing was taken out.
	 */
	bool RemoveEquipment(const FGuid& EquipmentId);

	/**
	 * Buys an aquarium of format FormatId from the room (M23; UAquariaRoomSubsystem::BuyTank), turns
	 * the camera to it and says what comes next. Returns false, saying why, if none was bought.
	 */
	bool BuyTank(FName FormatId);

	/** Turns the camera to the room's aquarium TankId (M23). Returns false, saying why, if it is not in the room. */
	bool ViewTank(const FGuid& TankId);

	/**
	 * Moves one of the player's settings a step (M24; UAquariaSettingsSubsystem::StepSetting). The
	 * HUD and the camera follow at once. Returns false if nothing changed (at the end of its range;
	 * without a settings subsystem it also says why).
	 */
	bool ChangeSetting(EAquariaSetting Setting, int32 Direction);

	/** Puts every setting back to its default (M24). Returns false if they already were. */
	bool ResetSettings();

	/** Keeps the display change waiting to be kept (M31). Returns false, saying so, if none waits. */
	bool KeepDisplay();

	/** Goes back to the display last kept (M31). Returns false, saying so, if no change waits. */
	bool RevertDisplay();

	/**
	 * Sets the aquarium aside and starts a new one (M34; the Settings panel asks first). Returns
	 * false, saying why, if it could not; on success the map opens again.
	 */
	bool StartNewAquarium();

	/** The player's settings: the settings subsystem's, or the defaults without one. */
	FAquariaSettings GetSettings() const;

	/** Cleans or replaces a medium of the viewed tank's filter (a fresh one is paid for, M18). Returns false if nothing was done. */
	bool CleanMedia(const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method);

	/**
	 * Puts medium MediaId from the viewed tank's media catalog into one slot of its filter (the
	 * filter panel's swaps), paying its price (M18). Returns false, saying why, if nothing was done.
	 */
	bool ReplaceMedia(const FGuid& FilterId, const FGuid& SlotId, FName MediaId);

	/** Replaces Fraction (0..1] of the viewed tank's water. Returns false if nothing was done. */
	bool ChangeWater(double Fraction);

	/** Doses the viewed tank's water with buffer (raises its KH), paying for the dose (M18). Returns false if nothing was added. */
	bool AddBuffer();

	/** Trims the plant of an aquascape item of the viewed tank. Returns false if nothing was cut. */
	bool TrimPlant(const FGuid& ItemId);

	/** Trims every plant of the viewed tank that can be trimmed. Returns how many were. */
	int32 TrimAllPlants();

	/** Scrubs the algae film off the viewed tank's glass. Returns false if nothing came loose. */
	bool ScrubGlass();

	/** Takes the dead fish out of the viewed tank. Returns how many were taken out. */
	int32 RemoveDeadFish();

	/**
	 * Turns a heater of the viewed tank to SetpointC. Returns false, saying why, if the heater is
	 * not there or the setting is off its dial (nothing is clamped silently).
	 */
	bool SetHeaterSetpoint(const FGuid& HeaterId, double SetpointC);

	/** Switches a heater of the viewed tank on or off. Returns false, saying why, if nothing was done. */
	bool ToggleHeater(const FGuid& HeaterId);

	/**
	 * Puts a heater of model ModelId from the viewed tank's equipment catalog in a heater's place
	 * (the equipment panel's swaps; only those that fit), paying its price (M18). Returns false, saying
	 * why, if nothing was done.
	 */
	bool ReplaceHeater(const FGuid& HeaterId, FName ModelId);

	/**
	 * Sets a light's timer of the viewed tank to on at OnHour, off at OffHour (hours of the day,
	 * 0..24; over midnight when OffHour is earlier). Refused, saying why, if the light is not there,
	 * an hour is off the clock or both are the same hour (a light never on: switch it off instead).
	 */
	bool SetLightTimer(const FGuid& LightId, double OnHour, double OffHour);

	/** Switches a light of the viewed tank on or off. Returns false, saying why, if nothing was done. */
	bool ToggleLight(const FGuid& LightId);

	/** Puts a light of model ModelId from the equipment catalog in the tank's first light's place (as ReplaceHeater). */
	bool ReplaceLight(const FGuid& LightId, FName ModelId);

	/** Sets an air pump's mode (off, always, while the lights are off). Returns false, saying why, if nothing was done. */
	bool SetAirPumpMode(const FGuid& AirPumpId, EAquariaAirPumpMode Mode);

	/** Puts an air pump of model ModelId from the equipment catalog in the tank's first air pump's place (as ReplaceHeater). */
	bool ReplaceAirPump(const FGuid& AirPumpId, FName ModelId);

	/**
	 * Puts a filter of model ModelId from the equipment catalog in the tank's first filter's place
	 * (M14; AAquariaTankActor::ReplaceFilter: new media, the bacteria moved over) and says what
	 * moved over. Returns false, saying why, if nothing was done.
	 */
	bool ReplaceFilter(const FGuid& FilterId, FName ModelId);

	/**
	 * Moves the feeding at Index (earliest first) of a feeder of the viewed tank by DeltaHours
	 * (M15; the panel's earlier / later, wrapped onto the clock). Refused, saying why, if the
	 * feeder or the feeding is not there or the times would come too close together.
	 */
	bool MoveFeedingTime(const FGuid& FeederId, int32 Index, double DeltaHours);

	/** Adds a feeding to a feeder of the viewed tank at the hour the panel offers (AquariaEquipmentView::FindFeedingToAdd). Refused, saying why, if none is free. */
	bool AddFeedingTime(const FGuid& FeederId);

	/** Removes the feeding at Index (earliest first) from a feeder of the viewed tank. Returns false, saying why, if nothing was done. */
	bool RemoveFeedingTime(const FGuid& FeederId, int32 Index);

	/** Sets the food a feeder of the viewed tank drops a feeding, mg. Refused, saying why, if it is off the model's range. */
	bool SetFeederPortion(const FGuid& FeederId, double PortionMg);

	/** Switches a feeder of the viewed tank on or off. Returns false, saying why, if nothing was done. */
	bool ToggleFeeder(const FGuid& FeederId);

	/** Fills a feeder's hopper, paying for the food it adds (M18). Returns false, saying why, if nothing was done (already full, or the funds fall short). */
	bool RefillFeeder(const FGuid& FeederId);

	/** Puts a feeder of model ModelId from the equipment catalog in the tank's first feeder's place (as ReplaceHeater). */
	bool ReplaceFeeder(const FGuid& FeederId, FName ModelId);

	/**
	 * Services a worn part of the viewed tank (M16): a filter's own pump, a heater, an air pump's
	 * diaphragm or a feeder's drum, as new again, paying its model's service price (M18). Returns
	 * false, saying why, if nothing was done: an unknown id, a light or an air-driven filter
	 * (neither wears), a part still as new (AquariaWearView::AsNewCondition), or funds that fall short.
	 */
	bool ServiceEquipment(const FGuid& EquipmentId);

	/**
	 * Saves the world into the quick slot and shows the result. Returns false if nothing was
	 * saved. A save on disk that this session neither made nor loaded holds progress it has not
	 * seen: the first request then only says so, and a second within a few seconds saves.
	 */
	bool SaveGame();

	/** Loads the quick slot and shows the result (the toolbar asks to confirm first). Returns false if nothing was loaded. */
	bool LoadGame();

	/**
	 * The quick-load key: the first press only says what would be loaded; a second press within
	 * a few seconds loads it. Returns true if this press loaded the save.
	 */
	bool RequestLoadByKey();

	/** Shows the result of an action for FeedbackSeconds; with bEvenWhenUIHidden also in showcase mode. It replaces any message. */
	void ShowFeedback(const FText& Text, bool bEvenWhenUIHidden = false);

	/** How many problems the feedback line shows at once (the latest ones). */
	static constexpr int32 MaxProblemLines = 3;

	/** Rebuilds the UI state now and shows it (the timer does this when something changed). */
	void RefreshNow();

	/** The state the UI showed at the last refresh. */
	const FAquariaHudState& GetHudState() const { return HudState; }

	/** The interface's sound (M26): its buttons and its problem and report chimes. Made at BeginPlay, even without Slate. */
	UAquariaSynthComponent* GetUiSound() const { return UiSound; }

	/** The Slate UI, or null where Slate is not running. */
	TSharedPtr<SAquariaHud> GetHudWidget() const { return HudWidget; }

	/** Whether the UI was added to a game viewport (not in headless tests). */
	bool IsWidgetInViewport() const { return WidgetViewport.IsValid(); }

	/** Recent water readings of a tank, or null if none were recorded. */
	const FAquariaWaterHistory* FindWaterHistory(const FGuid& TankId) const { return WaterHistories.Find(TankId); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UAquariaSimulationSubsystem* GetSimulation() const;
	UAquariaRoomSubsystem* GetRoom() const;
	UAquariaSettingsSubsystem* GetSettingsSubsystem() const;
	UAquariaAutoSaveSubsystem* GetAutoSave() const;
	/** What the automatic saving did (M34): its message, if it has one for the player. */
	void HandleAutoSave(const FAquariaAutoSaveEvent& Event);
	/** Takes the settings that are not drawn (the message time), and rebuilds the HUD with them. */
	void HandleSettingsChanged(const FAquariaSettings& Settings);
	/** A display change went back by itself, not kept in time (M31): say so. */
	void HandleDisplayReverted(const FAquariaDisplayPlan& Kept);
	/** The owning player controller's construction mode, or null. */
	UAquariaConstructionComponent* GetConstruction() const;
	void HandleConstructionMessage(const FText& Message);
	FAquariaHudState BuildHudState() const;
	/** The species with living fish in the viewed tank (they set the temperature and pH targets). */
	TArray<const UAquariaSpeciesDefinition*> GetLivingSpecies(const AAquariaTankActor& Tank, const FAquariaTankState& State) const;
	void MarkUIDirty() { bUIDirty = true; }
	void HandleRefreshTimer();
	void HandleUIStepped(const FGuid& TankId, const FAquariaStepReport& Report);
	void HandleUIChanged(const FGuid& TankId);
	void HandleUIFed(const FGuid& TankId, const FAquariaFeedResult& Result);
	void HandleUIReplaced(const FGuid& TankId);
	/**
	 * A report the player did not ask for (M24): a day's pay, a goal, unlocks, a feeding, wear. It
	 * waits while a problem is on screen (the panels keep it), and replaces anything else.
	 */
	void ShowReport(const FText& Text);
	/**
	 * A problem (M24): a death, a part that failed, a missed feeding, in any aquarium of the room.
	 * Never left out: it joins a problem still on screen, the latest MaxProblemLines shown.
	 */
	void ShowProblem(const FText& Text);
	/** Whether the feedback line shows a problem, shown less than FeedbackSeconds ago. */
	bool IsProblemShowing() const;
	/** The tank actor running TankId: the one in view, or another of the room's; null if none. */
	const AAquariaTankActor* FindRunningTank(const FGuid& TankId) const;
	/** Message, about Tank when it is not in view: says which aquarium of the room it is. */
	FText InOtherTank(const AAquariaTankActor& Tank, const FText& Message) const;
	/** Says what a tank's feeders did in a batch of steps (the last feeding, a missed one first): a missed one in any tank, a given one only in view. */
	void ShowFeederFeedings(const FGuid& TankId, const FAquariaStepReport& Report);
	/** The viewed running tank and its feeder FeederId; false, saying so with NotFound, if it is not there. */
	bool FindViewedFeeder(const FGuid& FeederId, const FText& NotFound, AAquariaTankActor*& OutTank, const FAquariaFeederState*& OutFeeder);
	/** Gives a feeder of the viewed tank these feeding hours and says Done; false, saying why, if refused. */
	bool ApplyFeedingHours(const FGuid& FeederId, const TArray<double>& Hours, const FText& Done);
	/** Says what wore out, or soon will, in a tank during a batch of steps (the most serious, a failure first): a failure in any tank, wear only in view. */
	void ShowWearEvents(const FGuid& TankId, const FAquariaStepReport& Report);
	/** Says which fish of a tank (in view or not) died in a batch of steps, and what to do. */
	void ShowDeaths(const FGuid& TankId, const FAquariaStepReport& Report);
	/** Says what the day that just ended paid (M17), for the tank in view. */
	void ShowCareDays(const FGuid& TankId, const FAquariaStepReport& Report);
	/** Says which objectives were just completed and what they paid (M19), whichever tank completed them: they are the player's. */
	void ShowCompletedObjectives(const FAquariaStepReport& Report);
	/**
	 * Notes which of the viewed tank's offers are unlocked (M20) and, if bAnnounce, says those
	 * unlocked since it last looked, after any message this step already showed (bAppend). The
	 * first look, a load and another tank in view only note them.
	 */
	void NoteUnlocks(bool bAnnounce, bool bAppend);
	/**
	 * Notes a tank's cycle (M33) and, if bAnnounce, says when it has just cycled (from still
	 * cycling to cycled since last noted), after any message this step already showed (bAppend).
	 * The first look and a load only note it.
	 */
	void NoteCycle(const FGuid& TankId, bool bAnnounce, bool bAppend);
	/** Says, once at the start, that a saved game can be loaded. */
	void ShowSaveHint();
	/** Opens Which (Settings, Help), showing a hidden UI, or closes it when it is open and shown. */
	void TogglePanelShown(EAquariaHudPanel Which);
	void RecordWater(const FGuid& TankId);
	void CreateHudWidget();
	void RemoveHudWidget();
	/** Makes and starts the interface's sound at the interface volume (M26). */
	void StartUiSound();
	void PlayUiSound(EAquariaSynthCue Cue);
	/**
	 * A message shown chimes (M26): once for a step's messages, when they are all said
	 * (HandleUIStepped), for the most pressing of them (a problem over a report); at once otherwise.
	 */
	void Chime(EAquariaSynthCue Cue);
	/** Plays the chime waiting, if the player can see the message: not while the interface is hidden, unless it was shown even so. */
	void FlushChime();

	/** Unspatialized, and heard while the game is paused (bIsUISound). */
	UPROPERTY(Transient)
	TObjectPtr<UAquariaSynthComponent> UiSound;

	TSharedPtr<SAquariaHud> HudWidget;
	TWeakObjectPtr<UGameViewportClient> WidgetViewport;
	FAquariaHudState HudState;
	EAquariaHudPanel Panel = EAquariaHudPanel::None;
	bool bUIHidden = false;
	/** The Help panel's content (M35): it does not change while the game runs. */
	FAquariaHelpView HelpView;
	/** Opens the player guide; null for the system's editor (SetGuideForTest). */
	TFunction<bool(const FString&)> GuideOpenerForTest;
	FGuid SelectedFish;
	FName SelectedSpecies;
	FAquariaEncyclopediaFilter SpeciesFilter;
	/** The viewed tank's offers unlocked when last noted, and that tank (none: not noted yet). */
	TSet<FName> UnlockedOffers;
	TWeakObjectPtr<const AAquariaTankActor> UnlocksNotedFor;
	/** Each running tank's cycle stage when last noted, by its simulation id (absent: not noted yet). */
	TMap<FGuid, EAquariaCycleStage> NotedCycles;
	FText Feedback;
	/** How many messages were shown (to tell whether a step showed one). */
	int32 FeedbackCount = 0;
	bool bFeedbackWhenHidden = false;
	double FeedbackShownAtSeconds = 0.0;
	/** The chime of the messages a step said, played when the step's are all said. */
	TOptional<EAquariaSynthCue> PendingChime;
	/** HandleUIStepped is saying a step's messages. */
	bool bSayingStep = false;
	/** The problems the feedback line shows, oldest first; empty when it shows something else. */
	TArray<FText> ShownProblems;
	bool bUIDirty = true;
	TMap<FGuid, FAquariaWaterHistory> WaterHistories;
	FTimerHandle RefreshTimer;
	FDelegateHandle UISteppedHandle;
	FDelegateHandle UIChangedHandle;
	FDelegateHandle UIFedHandle;
	FDelegateHandle UIClockHandle;
	FDelegateHandle UIReplacedHandle;
	FDelegateHandle RoomChangedHandle;
	TWeakObjectPtr<UAquariaAutoSaveSubsystem> BoundAutoSave;
	FDelegateHandle AutoSaveHandle;
	FDelegateHandle AutoSaveStatusHandle;
	TWeakObjectPtr<UAquariaSettingsSubsystem> BoundSettings;
	FDelegateHandle SettingsChangedHandle;
	FDelegateHandle DisplayRevertedHandle;
	/** The seconds a waiting display change had left when the HUD was last built (M31): the panel's count follows. */
	int32 ShownDisplaySeconds = 0;
	TWeakObjectPtr<UAquariaConstructionComponent> BoundConstruction;
	FDelegateHandle ConstructionChangedHandle;
	FDelegateHandle ConstructionMessageHandle;
	FAquariaConfirmGate LoadKeyGate;
	FAquariaConfirmGate SaveGate;
};
