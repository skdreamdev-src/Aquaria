#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Audio/AquariaSynth.h"
#include "AquariaEquipmentState.h"
#include "AquariaTankState.h"
#include "UI/AquariaAlgaeView.h"
#include "UI/AquariaConfirmGate.h"
#include "UI/AquariaConstructionView.h"
#include "UI/AquariaEncyclopediaView.h"
#include "UI/AquariaEquipmentView.h"
#include "UI/AquariaFilterView.h"
#include "UI/AquariaFinanceView.h"
#include "UI/AquariaFishView.h"
#include "UI/AquariaHelpView.h"
#include "UI/AquariaHudTheme.h"
#include "UI/AquariaObjectivesView.h"
#include "UI/AquariaPlantView.h"
#include "UI/AquariaRoomView.h"
#include "UI/AquariaProgressView.h"
#include "UI/AquariaSettingsView.h"
#include "UI/AquariaWaterView.h"

class SBox;
class SDPIScaler;
class FAquariaHudFocusMeta;

/** The detail panel shown at the side of the aquarium (one at a time). */
enum class EAquariaHudPanel : uint8
{
	None,
	Water,
	Filtration,
	Fish,
	Plants,
	Algae,
	/** The room, the heater and what keeping the water warm takes (M12). */
	Equipment,
	/** Coins, reputation and what each day earns (M17). */
	Finance,
	/** The objectives: what is open, how far each has come, and what is done (M19). */
	Goals,
	/** The species encyclopedia: care facts, what unlocks each, and how each would suit this aquarium (M20). */
	Species,
	/** The room's aquariums: viewing each, and buying more to set up beside them (M23). */
	Tanks,
	/** The player's settings: display, camera and messages (M24). Opened from the status strip or with O; not in the panel cycle. */
	Settings,
	/** How to begin, the controls and the words the game uses (M35). Opened from the status strip or with F1; not in the panel cycle. */
	Help
};

/** Everything the HUD widget shows. Built by AAquariaHUD from simulation state on events. */
struct AQUARIA_API FAquariaHudState
{
	bool bHasTank = false;
	FText TankName;
	/** The tank in view's id. When it changes, a pending confirmation is cancelled (M21): it was asked for another tank. */
	FGuid TankId;
	/** "Day 2, 05:30" */
	FText Clock;
	/** "1 game min/s" */
	FText Speed;
	bool bPaused = false;
	/** Index of the current speed among SpeedLabels, or INDEX_NONE. */
	int32 SpeedPreset = INDEX_NONE;
	/** One label per speed key: "1 min/s", ... */
	TArray<FText> SpeedLabels;

	FAquariaWaterView Water;
	FAquariaFiltrationView Filtration;
	FAquariaEquipmentView Equipment;
	TArray<FAquariaFishListEntry> FishList;
	/** The selected fish (bFound false when none is selected). */
	FAquariaFishDetailView FishDetail;
	/** How many fish, how many need care or died (the fish chip and the panel's headline). */
	FAquariaFishSummaryView FishSummary;
	/** How well the tank's species suit each other. */
	FAquariaFishCompatibilityView FishCompatibility;
	FAquariaPlantsView Plants;
	FAquariaAlgaeView Algae;
	/** Coins, reputation and today's care (the coins chip and the finance panel). */
	FAquariaFinanceView Finance;
	/** The objectives (the goals chip and the Goals panel). */
	FAquariaObjectivesView Objectives;
	/** The species encyclopedia (the Species panel). */
	FAquariaEncyclopediaView Encyclopedia;
	/** The room's aquariums and the ones it sells (the tank chip and the Tanks panel, M23). */
	FAquariaRoomView Room;
	/** Construction mode's panels (bActive false outside it). */
	FAquariaConstructionView Construction;
	/** How the widget is drawn: its scale, text size and palette (M24, from the player's settings). */
	FAquariaHudDisplay Display;
	/** The Settings panel (M24). */
	FAquariaSettingsView Settings;
	/** The Settings panel's card on keeping the aquarium: its saving and starting a new one (M34). */
	FAquariaProgressView Progress;
	/** The Help panel (M35). */
	FAquariaHelpView Help;

	EAquariaHudPanel Panel = EAquariaHudPanel::None;
	/** Showcase mode: every element hidden. */
	bool bHidden = false;
	/** The result of the player's last action (empty when there is none to show). */
	FText Feedback;
	/** Show Feedback even in showcase mode (saving and loading, whose outcome must be seen). */
	bool bFeedbackWhenHidden = false;
	/** Configuration problems of the tank in view (shown as alerts). */
	TArray<FText> Problems;
	/** The keys, in one short line. */
	FText ControlsHint;
	/** The camera view C and the View button turn to next, in words ("top", M25). */
	FText NextCameraView;
	/** The camera is drifting (M25): the Drift button is lit. */
	bool bCameraDrifting = false;
};

/** A request from the HUD widget: every click is turned into one of these and routed through SAquariaHud::HandleAction. */
struct AQUARIA_API FAquariaHudAction
{
	enum class EKind : uint8
	{
		OpenPanel,
		Feed,
		TogglePause,
		SetSpeed,
		HideUI,
		SelectFish,
		CleanMedia,
		ChangeWater,
		Save,
		Load,
		/** Enter or leave construction mode. */
		ToggleBuild,
		/** Take a new aquascape item of DefinitionId in hand. */
		PlaceItem,
		/** A construction command (turn, size, nudge, move, delete, undo, redo, cancel, snap). */
		BuildCommand,
		/** Trim the plant of aquascape item ItemId. */
		TrimPlant,
		/** Trim every plant large enough. */
		TrimAllPlants,
		/** Scrub the algae film off the glass. */
		ScrubGlass,
		/** Take the dead fish out of the tank. */
		RemoveDeadFish,
		/** Dose the water with buffer (raises the KH). */
		AddBuffer,
		/** Put medium DefinitionId (a media id) into filter FilterId's slot SlotId. */
		ReplaceMedia,
		/** Turn heater HeaterId's thermostat to SetpointC. */
		SetHeaterSetpoint,
		/** Switch heater HeaterId on or off. */
		ToggleHeater,
		/** Put a heater of model DefinitionId in heater HeaterId's place. */
		ReplaceHeater,
		/** Set light EquipmentId's timer to OnHour..OffHour. */
		SetLightTimer,
		/** Switch light EquipmentId on or off. */
		ToggleLight,
		/** Put a light of model DefinitionId in light EquipmentId's place. */
		ReplaceLight,
		/** Set air pump EquipmentId's mode to AirMode. */
		SetAirPumpMode,
		/** Put an air pump of model DefinitionId in air pump EquipmentId's place. */
		ReplaceAirPump,
		/** Put a filter of model DefinitionId in filter FilterId's place (M14). */
		ReplaceFilter,
		/** Move feeder EquipmentId's feeding FeedingIndex by DeltaHours (M15). */
		MoveFeedingTime,
		/** Add a feeding to feeder EquipmentId. */
		AddFeedingTime,
		/** Remove feeder EquipmentId's feeding FeedingIndex. */
		RemoveFeedingTime,
		/** Set feeder EquipmentId's portion to PortionMg. */
		SetFeederPortion,
		/** Switch feeder EquipmentId on or off. */
		ToggleFeeder,
		/** Fill feeder EquipmentId's hopper. */
		RefillFeeder,
		/** Put a feeder of model DefinitionId in feeder EquipmentId's place. */
		ReplaceFeeder,
		/** Service the worn part EquipmentId (a filter's pump, a heater, an air pump or a feeder: M16). */
		ServiceEquipment,
		/** Show species DefinitionId's facts in the encyclopedia (M20); the one shown again hides them. */
		SelectSpecies,
		/** List the species SpeciesFilter lets through. */
		SetSpeciesFilter,
		/** Buy Count fish of species DefinitionId for the aquarium in view (M21). */
		BuyFish,
		/** Rehome living fish FishId: it leaves the aquarium for good (M21). */
		RehomeFish,
		/** Buy and install a part of model DefinitionId, of kind EquipmentKind, in the aquarium in view, which has none of that kind (M22). */
		InstallEquipment,
		/** Take part EquipmentId (a heater, light, air pump or feeder) out of the aquarium in view (M22). */
		RemoveEquipment,
		/** Turn the camera to the room's aquarium TankId (M23). */
		ViewTank,
		/** Buy an aquarium of format DefinitionId and set it up in the room (M23). */
		BuyTank,
		/** Move setting Setting a step: Count > 0 up, < 0 down; a switch flips (M24). */
		ChangeSetting,
		/** Put every setting back to its default (M24). */
		ResetSettings,
		/** Turn the camera to its next view (M25). */
		NextCameraView,
		/** Start or stop the camera's drift (M25). */
		ToggleCameraDrift,
		/** Keep the display change waiting to be kept (M31). */
		KeepDisplay,
		/** Go back to the display last kept (M31). */
		RevertDisplay,
		/** Set the aquarium aside and start a new one (M34). */
		StartNewAquarium,
		/** Open the player guide in the system's text editor (M35). */
		OpenGuide
	};

	EKind Kind = EKind::OpenPanel;
	EAquariaHudPanel Panel = EAquariaHudPanel::None;
	int32 Speed = INDEX_NONE;
	FGuid FishId;
	FGuid FilterId;
	FGuid SlotId;
	EAquariaMediaCleaning Method = EAquariaMediaCleaning::GentleRinseInTankWater;
	double Fraction = 0.0;
	FName DefinitionId;
	EAquariaBuildCommand Command = EAquariaBuildCommand::Count;
	/** The aquascape item (TrimPlant). */
	FGuid ItemId;
	/** The heater (SetHeaterSetpoint, ToggleHeater, ReplaceHeater). */
	FGuid HeaterId;
	/** The thermostat setting to turn to, degC (SetHeaterSetpoint). */
	double SetpointC = 0.0;
	/** The light, air pump or feeder (SetLightTimer, ToggleLight, ReplaceLight, SetAirPumpMode, ReplaceAirPump, the feeder actions); any equipment (ServiceEquipment). */
	FGuid EquipmentId;
	/** The timer to set, hours of the day 0..24 (SetLightTimer). */
	double OnHour = 0.0;
	double OffHour = 0.0;
	/** The mode to set (SetAirPumpMode). */
	EAquariaAirPumpMode AirMode = EAquariaAirPumpMode::Off;
	/** The feeding (earliest first) to move or remove, and how far to move it, hours (MoveFeedingTime, RemoveFeedingTime). */
	int32 FeedingIndex = INDEX_NONE;
	double DeltaHours = 0.0;
	/** The portion to set, mg (SetFeederPortion). */
	double PortionMg = 0.0;
	/** The encyclopedia's filter to set (SetSpeciesFilter). */
	FAquariaEncyclopediaFilter SpeciesFilter;
	/** How many fish to buy (BuyFish). */
	int32 Count = 0;
	/** The kind of part to install (InstallEquipment). */
	EAquariaEquipmentKind EquipmentKind = EAquariaEquipmentKind::Filter;
	/** The aquarium to view (ViewTank). */
	FGuid TankId;
	/** The setting to change (ChangeSetting); Count gives the direction. */
	EAquariaSetting Setting = EAquariaSetting::Count;
	/** Destructive: the first request only asks for confirmation. */
	bool bNeedsConfirmation = false;

	/** Identifies the action for confirmation: the same action twice confirms it. */
	FString GetKey() const;

	static FAquariaHudAction MakeOpenPanel(EAquariaHudPanel Panel);
	static FAquariaHudAction MakeCleanMedia(const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method, bool bNeedsConfirmation);
	static FAquariaHudAction MakeReplaceMedia(const FGuid& FilterId, const FGuid& SlotId, FName MediaId, bool bNeedsConfirmation);
	static FAquariaHudAction MakeChangeWater(double Fraction);
	static FAquariaHudAction MakeToggleBuild();
	static FAquariaHudAction MakePlaceItem(FName DefinitionId);
	static FAquariaHudAction MakeBuildCommand(EAquariaBuildCommand Command);
	static FAquariaHudAction MakeTrimPlant(const FGuid& ItemId);
	static FAquariaHudAction MakeTrimAllPlants();
	static FAquariaHudAction MakeScrubGlass();
	static FAquariaHudAction MakeRemoveDeadFish();
	static FAquariaHudAction MakeAddBuffer();
	static FAquariaHudAction MakeSetHeaterSetpoint(const FGuid& HeaterId, double SetpointC);
	/** Switching a heater off asks for confirmation (bNeedsConfirmation): the water then cools toward the room. */
	static FAquariaHudAction MakeToggleHeater(const FGuid& HeaterId, bool bNeedsConfirmation);
	static FAquariaHudAction MakeReplaceHeater(const FGuid& HeaterId, FName ModelId);
	static FAquariaHudAction MakeSetLightTimer(const FGuid& LightId, double OnHour, double OffHour);
	/** Switching a light off asks for confirmation (bNeedsConfirmation): plants then stop growing. */
	static FAquariaHudAction MakeToggleLight(const FGuid& LightId, bool bNeedsConfirmation);
	static FAquariaHudAction MakeReplaceLight(const FGuid& LightId, FName ModelId);
	static FAquariaHudAction MakeSetAirPumpMode(const FGuid& AirPumpId, EAquariaAirPumpMode Mode);
	static FAquariaHudAction MakeReplaceAirPump(const FGuid& AirPumpId, FName ModelId);
	/** Swapping a filter replaces every medium, so it asks for confirmation (bNeedsConfirmation). */
	static FAquariaHudAction MakeReplaceFilter(const FGuid& FilterId, FName ModelId, bool bNeedsConfirmation);
	static FAquariaHudAction MakeMoveFeedingTime(const FGuid& FeederId, int32 FeedingIndex, double DeltaHours);
	static FAquariaHudAction MakeAddFeedingTime(const FGuid& FeederId);
	static FAquariaHudAction MakeRemoveFeedingTime(const FGuid& FeederId, int32 FeedingIndex);
	static FAquariaHudAction MakeSetFeederPortion(const FGuid& FeederId, double PortionMg);
	static FAquariaHudAction MakeToggleFeeder(const FGuid& FeederId);
	static FAquariaHudAction MakeRefillFeeder(const FGuid& FeederId);
	static FAquariaHudAction MakeReplaceFeeder(const FGuid& FeederId, FName ModelId);
	static FAquariaHudAction MakeServiceEquipment(const FGuid& EquipmentId);
	static FAquariaHudAction MakeSelectSpecies(FName SpeciesId);
	static FAquariaHudAction MakeSetSpeciesFilter(const FAquariaEncyclopediaFilter& Filter);
	/** Buying a species that would not suit the aquarium asks for confirmation (bNeedsConfirmation). */
	static FAquariaHudAction MakeBuyFish(FName SpeciesId, int32 Count, bool bNeedsConfirmation);
	/** Rehoming cannot be undone, so it asks for confirmation. */
	static FAquariaHudAction MakeRehomeFish(const FGuid& FishId);
	/** Installing a part is a purchase, like a swap: no confirmation. */
	static FAquariaHudAction MakeInstallEquipment(EAquariaEquipmentKind Kind, FName ModelId);
	/** Taking a part out cannot be undone and refunds nothing, so it asks for confirmation. */
	static FAquariaHudAction MakeRemoveEquipment(const FGuid& EquipmentId);
	static FAquariaHudAction MakeViewTank(const FGuid& TankId);
	/** An aquarium is the dearest purchase and is not refunded, so buying one asks for confirmation. */
	static FAquariaHudAction MakeBuyTank(FName FormatId);
	/** Direction > 0 up, < 0 down; a switch flips for either. */
	static FAquariaHudAction MakeChangeSetting(EAquariaSetting Setting, int32 Direction);
	/** Resetting undoes every setting at once, so it asks for confirmation. */
	static FAquariaHudAction MakeResetSettings();
	/** Keeping is itself the answer to a question: no confirmation. */
	static FAquariaHudAction MakeKeepDisplay();
	static FAquariaHudAction MakeRevertDisplay();
	/** Starting a new aquarium sets this one aside, so it asks for confirmation. */
	static FAquariaHudAction MakeStartNewAquarium();
};

/** What the HUD widget asks its owner to do. Unset functions are skipped. */
struct AQUARIA_API FAquariaHudCallbacks
{
	TFunction<void(EAquariaHudPanel)> OpenPanel;
	TFunction<void()> Feed;
	TFunction<void()> TogglePause;
	TFunction<void(int32)> SetSpeed;
	TFunction<void()> HideUI;
	TFunction<void(const FGuid&)> SelectFish;
	TFunction<void(const FGuid& /*FilterId*/, const FGuid& /*SlotId*/, EAquariaMediaCleaning)> CleanMedia;
	TFunction<void(const FGuid& /*FilterId*/, const FGuid& /*SlotId*/, FName /*MediaId*/)> ReplaceMedia;
	TFunction<void(double /*Fraction*/)> ChangeWater;
	TFunction<void()> Save;
	TFunction<void()> Load;
	TFunction<void()> ToggleBuild;
	TFunction<void(FName /*DefinitionId*/)> PlaceItem;
	TFunction<void(EAquariaBuildCommand)> BuildCommand;
	TFunction<void(const FGuid& /*ItemId*/)> TrimPlant;
	TFunction<void()> TrimAllPlants;
	TFunction<void()> ScrubGlass;
	TFunction<void()> RemoveDeadFish;
	TFunction<void()> AddBuffer;
	TFunction<void(const FGuid& /*HeaterId*/, double /*SetpointC*/)> SetHeaterSetpoint;
	TFunction<void(const FGuid& /*HeaterId*/)> ToggleHeater;
	TFunction<void(const FGuid& /*HeaterId*/, FName /*ModelId*/)> ReplaceHeater;
	TFunction<void(const FGuid& /*LightId*/, double /*OnHour*/, double /*OffHour*/)> SetLightTimer;
	TFunction<void(const FGuid& /*LightId*/)> ToggleLight;
	TFunction<void(const FGuid& /*LightId*/, FName /*ModelId*/)> ReplaceLight;
	TFunction<void(const FGuid& /*AirPumpId*/, EAquariaAirPumpMode)> SetAirPumpMode;
	TFunction<void(const FGuid& /*AirPumpId*/, FName /*ModelId*/)> ReplaceAirPump;
	TFunction<void(const FGuid& /*FilterId*/, FName /*ModelId*/)> ReplaceFilter;
	TFunction<void(const FGuid& /*FeederId*/, int32 /*FeedingIndex*/, double /*DeltaHours*/)> MoveFeedingTime;
	TFunction<void(const FGuid& /*FeederId*/)> AddFeedingTime;
	TFunction<void(const FGuid& /*FeederId*/, int32 /*FeedingIndex*/)> RemoveFeedingTime;
	TFunction<void(const FGuid& /*FeederId*/, double /*PortionMg*/)> SetFeederPortion;
	TFunction<void(const FGuid& /*FeederId*/)> ToggleFeeder;
	TFunction<void(const FGuid& /*FeederId*/)> RefillFeeder;
	TFunction<void(const FGuid& /*FeederId*/, FName /*ModelId*/)> ReplaceFeeder;
	TFunction<void(const FGuid& /*EquipmentId*/)> ServiceEquipment;
	TFunction<void(FName /*SpeciesId*/)> SelectSpecies;
	TFunction<void(const FAquariaEncyclopediaFilter&)> SetSpeciesFilter;
	TFunction<void(FName /*SpeciesId*/, int32 /*Count*/)> BuyFish;
	TFunction<void(const FGuid& /*FishId*/)> RehomeFish;
	TFunction<void(EAquariaEquipmentKind, FName /*ModelId*/)> InstallEquipment;
	TFunction<void(const FGuid& /*EquipmentId*/)> RemoveEquipment;
	TFunction<void(const FGuid& /*TankId*/)> ViewTank;
	TFunction<void(FName /*FormatId*/)> BuyTank;
	TFunction<void(EAquariaSetting, int32 /*Direction*/)> ChangeSetting;
	TFunction<void()> ResetSettings;
	TFunction<void()> NextCameraView;
	TFunction<void()> ToggleCameraDrift;
	TFunction<void()> KeepDisplay;
	TFunction<void()> RevertDisplay;
	TFunction<void()> StartNewAquarium;
	TFunction<void()> OpenGuide;
	/** A button's sound (M26): Click when one is used, Arm when one asks to be confirmed, Refuse when the keyboard presses one that cannot be used. */
	TFunction<void(EAquariaSynthCue)> PlaySound;
};

/**
 * The game's UI over the aquarium, in Slate (no assets needed, so it builds and tests headless):
 *  - a compact status strip (top left): the aquarium in view (M23), water, filter, fish and plant chips, and an algae chip
 *    and an equipment chip while they need attention, each opening its panel, then the clock and
 *    the tank light, and the coins chip (funds and reputation, opening the finance panel);
 *  - a toolbar (bottom): panels, construction, feeding, pause, speed, save, load and hide-UI;
 *  - one detail panel at a time on the right (water quality, filtration, equipment, fish, plants,
 *    algae, finance, goals, species or tanks), closed by default so the aquarium stays dominant;
 *  - in construction mode: the aquascape items on the left, the item in hand or selected on the
 *    right (unless a detail panel is open) and the construction toolbar in place of the toolbar;
 *  - a feedback line for the result of the last action.
 * Bands are shown with a word and a symbol as well as a colour. The widget does not poll: its
 * owner pushes a new state with SetState when the simulation reports a change.
 *
 * Keyboard navigation (M25): BeginKeyboardNavigation gives the HUD the keyboard. The widget itself
 * then holds Slate's focus (its buttons never take it, so a click never leaves Space pressing a
 * button) and keeps which button the keyboard is on by a stable id, so a part rebuilt under it
 * keeps the place. A ring marks that button and a line above the toolbar says what it does.
 */
class AQUARIA_API SAquariaHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAquariaHud)
		: _ConfirmDelaySeconds(0.4)
		{}
		/** Shortest time between the two clicks of a confirmation (a double-click does not confirm). */
		SLATE_ARGUMENT(double, ConfirmDelaySeconds)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, FAquariaHudCallbacks InCallbacks);

	/** Shows a new state, rebuilding what it shows. */
	void SetState(const FAquariaHudState& InState);
	const FAquariaHudState& GetState() const { return State; }

	/**
	 * Carries out a request as the matching click does. A request with bNeedsConfirmation only
	 * arms the action the first time (its button then asks for confirmation); the same request
	 * again within a few seconds carries it out. Returns true if the action was carried out.
	 */
	bool HandleAction(const FAquariaHudAction& Action);
	/** Asks the owner to play a button's sound (Callbacks.PlaySound). */
	void PlaySound(EAquariaSynthCue Cue) const;

	/** True while Action waits for its confirming second request. */
	bool IsArmed(const FAquariaHudAction& Action) const;

	/** Every text the widget shows now, in layout order (for tests). */
	TArray<FString> CollectTexts() const;

	/** How many times a part of the widget (status strip, toolbar, panel) was rebuilt rather than updated in place (for tests). */
	int32 GetReplacementCount() const { return ReplacementCount; }

	/** True while a rebuild waits for a mouse button held on the widget to be released (for tests). */
	bool IsRebuildDeferred() const { return DeferredRebuildTimer.IsValid(); }

	/** The scale the whole widget is drawn at (State.Display.UiScale, for tests). */
	float GetUiScale() const;

	/** The width the widget had at its last tick, in its own units inside the interface scale; 0 before the first. */
	float GetLogicalWidth() const;

	/** The toolbar's, status strip's and right panel's desired sizes at the last layout, inside the interface scale (for tests). */
	FVector2D GetToolbarSize() const;
	FVector2D GetStatusSize() const;
	FVector2D GetPanelSize() const;

	/**
	 * Gives the HUD the keyboard (M25: Enter in the game): the first button of the open panel, or of
	 * the toolbar, is focused. Tab and Shift+Tab, or the arrow keys, then move through every button in
	 * reading order (status strip, construction items, panel, toolbar, and round again); Enter or
	 * Space uses the one focused, as a click does; Esc gives the keyboard back to the game. Any other
	 * key still reaches the game (the camera keys, pause, hotkeys). Returns false when there is no
	 * button to focus (the UI is hidden).
	 */
	bool BeginKeyboardNavigation();

	/** Ends keyboard navigation; with bReturnFocusToGame the keyboard goes back to the game's viewport. */
	void EndKeyboardNavigation(bool bReturnFocusToGame = true);

	bool IsKeyboardNavigating() const { return bKeyboardNavigating; }

	/** Handles a key as OnKeyDown does while navigating (for tests too). Returns true if the key was the HUD's. */
	bool HandleNavigationKey(const FKeyEvent& KeyEvent);

	/** The button the keyboard is on: its id (stable within its part), its label and what it does; empty when not navigating. */
	FString GetFocusedControlId() const;
	FText GetFocusedControlLabel() const;
	FText GetFocusedControlDescription() const;

	/** Every button keyboard navigation reaches now, in order (for tests). */
	TArray<FString> GetFocusableControlIds() const;

	/** The scroll box the focused button is in (the panel's or the items'), or null (for tests). */
	TSharedPtr<class SScrollBox> GetFocusedScrollBox() const { return FocusedScroll.Pin(); }

	/** The button the focus ring went round at the last paint, in paint space, and the scroll box area it was clipped to; invalid rects when none (for tests). */
	FSlateRect GetLastFocusRing() const { return LastFocusRing; }
	FSlateRect GetLastFocusRingClip() const { return LastFocusRingClip; }

	// SWidget: keeps the width the wrapping toolbar and strip are laid out against.
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	// SWidget: keyboard navigation (M25).
	virtual bool SupportsKeyboardFocus() const override { return bKeyboardNavigating; }
	/** None: Slate's own focus rectangle would frame the whole screen; the HUD rings the button instead. */
	virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void OnFocusLost(const FFocusEvent& InFocusEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** ShownPanelId of the construction properties panel. */
	static constexpr int32 PropertiesPanelId = 100;

	/** What one part of the widget shows: its structure (layout, colours, buttons and their actions, tooltips) and its texts. */
	struct FPartSignature
	{
		FString Structure;
		FString Texts;
	};

	enum class EPartUpdate : uint8
	{
		Unchanged,
		UpdatedInPlace,
		Replaced,
		Deferred
	};

	void Rebuild();
	/**
	 * Shows Content in Slot. When only texts or trend lines changed, they are copied into the
	 * widgets already shown, so hover, tooltips, scrolling and a click in progress are kept. Other
	 * changes replace the slot's widgets, unless a mouse button is held on the widget: the
	 * replacement then waits, so a click is never lost to a refresh.
	 */
	EPartUpdate UpdatePart(const TSharedPtr<SBox>& Slot, const TSharedRef<SWidget>& Content, FPartSignature& InOut);
	/** Records what a button does (and how it looks) while a part is built, so its structure signature changes with it. */
	void NoteKey(const FString& Key);
	bool IsMouseCapturedWithin() const;
	EActiveTimerReturnType HandleDeferredRebuild(double InCurrentTime, float InDeltaTime);
	TSharedRef<SWidget> BuildStatusStrip();
	TSharedRef<SWidget> BuildToolbar();
	TSharedRef<SWidget> BuildPanel();
	TSharedRef<SWidget> BuildWaterPanel();
	TSharedRef<SWidget> BuildFiltrationPanel();
	TSharedRef<SWidget> BuildEquipmentPanel();
	TSharedRef<SWidget> BuildFishPanel();
	TSharedRef<SWidget> BuildPlantsPanel();
	TSharedRef<SWidget> BuildAlgaePanel();
	TSharedRef<SWidget> BuildFinancePanel();
	TSharedRef<SWidget> BuildGoalsPanel();
	TSharedRef<SWidget> BuildSpeciesPanel();
	TSharedRef<SWidget> BuildTanksPanel();
	TSharedRef<SWidget> BuildSettingsPanel();
	TSharedRef<SWidget> BuildHelpPanel();
	/** A display change waiting to be kept (M31): the question and its two answers, in the middle of the screen. */
	TSharedRef<SWidget> BuildDisplayQuestion();
	TSharedRef<SWidget> BuildConstructionToolbar();
	TSharedRef<SWidget> BuildItemPanel();
	TSharedRef<SWidget> BuildPropertiesPanel();
	/** FocusLabel: what keyboard navigation's line calls the button when its label alone says too little ("+"); empty: its label. */
	TSharedRef<SWidget> BuildActionButton(const FText& Label, const FText& Tooltip, const FAquariaHudAction& Action, bool bHighlighted = false, bool bEnabled = true,
		const FText& FocusLabel = FText::GetEmpty());
	/** The toolbar's height at the last layout (0 while hidden). */
	float GetToolbarHeight() const;
	/** The width the toolbar wraps at: the screen's, less margins (one line before the first tick). */
	float GetToolbarWrapWidth() const;
	/** The width the status strip wraps at: Wanted, or less to stay clear of an open panel. */
	float GetStripWrapWidth(float Wanted) const;
	/** A worn part's condition and its service button (M16), for the filter and equipment cards. */
	TSharedRef<SWidget> BuildWearRow(const FAquariaWearView& Wear, const FGuid& EquipmentId);
	EActiveTimerReturnType HandleArmExpiry(double InCurrentTime, float InDeltaTime);

	/** What keyboard navigation (M25) knows of a button: what it does, and the id it is kept by. */
	static TSharedRef<FAquariaHudFocusMeta> MakeFocusMeta(const FString& Id, const FText& Label, const FText& Description, const FAquariaHudAction& Action, bool bEnabled);

	/** The parts keyboard navigation goes through, in reading order. */
	enum class EFocusPart : uint8 { Status, Items, Panel, Toolbar, Display, Count };
	struct FFocusable
	{
		TSharedPtr<SWidget> Widget;
		TSharedPtr<FAquariaHudFocusMeta> Meta;
		/** The scroll box it is in: the panel's body or the items, not the panel's title row. */
		TSharedPtr<class SScrollBox> Scroll;
		/** The part's name, the button's own id and, if the part has two alike, which one. */
		FString Id;
		EFocusPart Part = EFocusPart::Count;
		int32 IndexInPart = INDEX_NONE;
	};
	TArray<FFocusable> CollectFocusables() const;
	/** Puts the keyboard on Control, scrolling it into view if asked. */
	void FocusControl(const FFocusable& Control, bool bScrollIntoView);
	/** After a rebuild: the same button again, else the one in its place, else the entry control. */
	void RestoreKeyboardFocus();
	/** Where the keyboard enters: the open panel's first button in its body (not its Close), else the toolbar's first. */
	const FFocusable* FindEntryControl(const TArray<FFocusable>& Controls) const;
	/** Moves the keyboard Direction buttons on (+1 next, -1 previous), wrapping. */
	void MoveKeyboardFocus(int32 Direction);
	/** The line that says what the focused button does (collapsed when not navigating). */
	void UpdateFocusHint();

	FAquariaHudCallbacks Callbacks;
	FAquariaHudState State;
	FAquariaConfirmGate Confirm;
	TSharedPtr<SBox> StatusSlot;
	TSharedPtr<SBox> ToolbarSlot;
	TSharedPtr<SBox> PanelSlot;
	TSharedPtr<SBox> ItemsSlot;
	TSharedPtr<SBox> FeedbackSlot;
	/** The display question (M31): shown whenever a change waits, the panel open or not, the interface hidden or not. */
	TSharedPtr<SBox> DisplaySlot;
	/** What the button the keyboard is on does (M25). */
	TSharedPtr<SBox> FocusHintSlot;
	/** Scales the whole widget (the interface size setting). */
	TSharedPtr<SDPIScaler> Scaler;
	float AppliedUiScale = 1.0f;
	/** The widget's width at its last tick (0 before the first). */
	float LastAllottedWidth = 0.0f;
	/** The right panel's width, as the text size sets it. */
	float PanelWidthNow = 400.0f;
	/** The display the parts were last built with: a change rebuilds them all (fonts are not in their signatures). */
	FAquariaHudDisplay BuiltDisplay;
	TSharedPtr<class SScrollBox> PanelScroll;
	TSharedPtr<class SScrollBox> ItemsScroll;
	/** What the right panel shows: a detail panel (its EAquariaHudPanel value), the properties panel (PropertiesPanelId) or nothing (INDEX_NONE). */
	int32 ShownPanelId = INDEX_NONE;
	FPartSignature StatusSignature;
	FPartSignature ToolbarSignature;
	FPartSignature PanelSignature;
	FPartSignature ItemsSignature;
	FPartSignature DisplaySignature;
	/** Keys noted while the current part is built. */
	FString BuildKeys;
	int32 ReplacementCount = 0;
	TSharedPtr<FActiveTimerHandle> ArmExpiryTimer;
	TSharedPtr<FActiveTimerHandle> DeferredRebuildTimer;

	bool bKeyboardNavigating = false;
	FString FocusedId;
	EFocusPart FocusedPart = EFocusPart::Count;
	int32 FocusedIndex = INDEX_NONE;
	TWeakPtr<SWidget> FocusedWidget;
	TWeakPtr<class SScrollBox> FocusedScroll;
	TSharedPtr<FAquariaHudFocusMeta> FocusedMeta;
	mutable FSlateRect LastFocusRing;
	mutable FSlateRect LastFocusRingClip;
	/**
	 * Frames the focused button is still brought into view for: a layout settles a frame or two
	 * after it changes (wrapped text learns its width, the toolbar rewraps), which can push the
	 * button out of view again after the scroll box's one-off scroll.
	 */
	int32 FocusScrollFrames = 0;
	/** The focus line shown, and the display it was built with (empty when hidden): an unchanged line is not rebuilt. */
	FString FocusHintText;
	FAquariaHudDisplay FocusHintDisplay;
};
