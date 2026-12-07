#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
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
#include "UI/AquariaHudTheme.h"
#include "UI/AquariaObjectivesView.h"
#include "UI/AquariaPlantView.h"
#include "UI/AquariaRoomView.h"
#include "UI/AquariaSettingsView.h"
#include "UI/AquariaWaterView.h"

class SBox;
class SDPIScaler;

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
	Settings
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
		ResetSettings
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

	// SWidget: keeps the width the wrapping toolbar and strip are laid out against.
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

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
	TSharedRef<SWidget> BuildConstructionToolbar();
	TSharedRef<SWidget> BuildItemPanel();
	TSharedRef<SWidget> BuildPropertiesPanel();
	TSharedRef<SWidget> BuildActionButton(const FText& Label, const FText& Tooltip, const FAquariaHudAction& Action, bool bHighlighted = false, bool bEnabled = true);
	/** The toolbar's height at the last layout (0 while hidden). */
	float GetToolbarHeight() const;
	/** The width the toolbar wraps at: the screen's, less margins (one line before the first tick). */
	float GetToolbarWrapWidth() const;
	/** The width the status strip wraps at: Wanted, or less to stay clear of an open panel. */
	float GetStripWrapWidth(float Wanted) const;
	/** A worn part's condition and its service button (M16), for the filter and equipment cards. */
	TSharedRef<SWidget> BuildWearRow(const FAquariaWearView& Wear, const FGuid& EquipmentId);
	EActiveTimerReturnType HandleArmExpiry(double InCurrentTime, float InDeltaTime);

	FAquariaHudCallbacks Callbacks;
	FAquariaHudState State;
	FAquariaConfirmGate Confirm;
	TSharedPtr<SBox> StatusSlot;
	TSharedPtr<SBox> ToolbarSlot;
	TSharedPtr<SBox> PanelSlot;
	TSharedPtr<SBox> ItemsSlot;
	TSharedPtr<SBox> FeedbackSlot;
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
	/** Keys noted while the current part is built. */
	FString BuildKeys;
	int32 ReplacementCount = 0;
	TSharedPtr<FActiveTimerHandle> ArmExpiryTimer;
	TSharedPtr<FActiveTimerHandle> DeferredRebuildTimer;
};
