#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Audio/AquariaTankSounds.h"
#include "Data/AquariaScapeItemDefinition.h"
#include "Effects/AquariaWaterEffectsComponent.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "Scape/AquariaScapeHistory.h"
#include "Scape/AquariaScapePlacement.h"
#include "Tank/AquariaEquipmentArt.h"
#include "Tank/AquariaFeederLayout.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"
#include "Tank/AquariaTankSetup.h"
#include "AquariaTankActor.generated.h"

class UAquariaAirPumpDefinition;
class UAquariaFeederDefinition;
class UAquariaFilterComponent;
class UAquariaHeaterDefinition;
class UAquariaLightDefinition;
class URectLightComponent;
class USpotLightComponent;
class UDecalComponent;
class UAquariaFishSchoolComponent;
class UAquariaSimulationSubsystem;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
struct FAquariaFeedResult;
struct FAquariaPartLook;
struct FAquariaStepReport;
struct FAquariaTankState;
enum class EAquariaEquipmentKind : uint8;

/**
 * One aquarium in the world, as seen by the player: placeholder glass, substrate, aquascape,
 * stand, the compact filter and the fish school.
 *
 * The tank is a view of simulation state owned by UAquariaSimulationSubsystem. In BeginPlay it
 * validates its setup, acquires its state by TankId (building the starting state from Setup if
 * the simulation has none) and starts the fish school; in EndPlay it releases the state.
 * The tank-local frame is described on FAquariaTankGeometry.
 *
 * The aquascape lives in the state. The tank draws it (one placeholder shape per item, coloured
 * by its definition, plants as tall as they have grown), makes the fish swim around it, and
 * edits it for construction through PlaceScapeItem and RemoveScapeItem, which check
 * AquariaScapePlacement's rules and can be undone. It gives the simulation each plant's spec
 * from its definition when it is placed, and brings the state's plants in line with the catalog
 * when it starts and when a save is loaded. In the editor it previews Setup's starting aquascape.
 *
 * Heat (M12): it gives the state its setup's room and heat loss each time it starts or a save is
 * loaded, gives an older save the setup's heater, draws the installed heater (looked up by model
 * id in Setup.EquipmentCatalog), makes fish and the aquascape keep clear of it, and swaps it for
 * another model that fits.
 */
UCLASS()
class AQUARIA_API AAquariaTankActor : public AActor
{
	GENERATED_BODY()

public:
	AAquariaTankActor();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tank")
	FAquariaTankSetup Setup;

	/** Food added by one feeding, as a fraction of the fish's daily ration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tank|Feeding", meta = (ClampMin = "0.01", ClampMax = "2"))
	double FeedPortionFractionOfDailyRation = 0.25;

	/** Smallest feeding, mg dry mass (also what an empty tank receives). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tank|Feeding", meta = (ClampMin = "1", ClampMax = "1000"))
	double MinFeedPortionMg = 10.0;

	/**
	 * Stable identity of this tank (saves, simulation). A copy made in the editor (copy-paste,
	 * Ctrl+D, Alt-drag, a duplicated level) gets a new id. A tank moved by cut-paste or Move to
	 * Level keeps its id, unless the level it came from (or one it was moved out of before) was
	 * closed or removed before the cut was saved: that level's file still holds the tank, so the
	 * paste is a copy, until that file is loaded again and the tank it holds is cut there. A tank
	 * that undo brings back keeps its id, and so do PIE copies. A tank spawned by a Child Actor
	 * Component gets a new id each time it is spawned (see IsDataValid).
	 */
	UFUNCTION(BlueprintPure, Category = "Tank")
	FGuid GetTankId() const { return TankId; }

#if WITH_EDITOR
	/**
	 * Editor scripting: sets TankId from content data (Data/tank_setup.json), so the startup
	 * tank's identity is reproducible. Refused (returns false) for an invalid id, a class default
	 * object, an actor outside an editor world, or an id another tank in the same world uses.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tank|Editor", meta = (DevelopmentOnly))
	bool AssignTankIdFromData(const FGuid& NewTankId);
#endif

	/**
	 * For a tank the room spawns at runtime (M23, UAquariaRoomSubsystem): gives it the id of the
	 * tank it stands for (a bought tank, new or loaded), between SpawnActorDeferred and
	 * FinishSpawning. Refused (returns false) once it has begun play, outside a game world, for an
	 * invalid id, or for an id another tank in the world has. The tank's state must be in the
	 * simulation when it begins play (bought or loaded): it does not run otherwise, rather than build
	 * a fresh state out of step with the room's tanks or run under a temporary id. Its setup's warnings (a new tank has
	 * no heater or light) are then logged at Log verbosity, not as warnings: they describe the empty
	 * tank the player bought, not a content mistake; GetConfigurationWarnings still lists them.
	 */
	bool AssignSpawnedTankId(const FGuid& NewTankId);

	/** The id the tank uses in the simulation this session: TankId, or a temporary id if another tank already used it. */
	UFUNCTION(BlueprintPure, Category = "Tank")
	FGuid GetActiveTankId() const { return ActiveTankId; }

	UFUNCTION(BlueprintPure, Category = "Tank")
	bool IsRunningInSimulation() const { return ActiveTankId.IsValid(); }

	/** Current simulation state, or null when the tank is not running. Do not keep the pointer. */
	const FAquariaTankState* GetSimulationState() const;

	/** Feeds one portion (see GetFeedPortionMg). Returns false if the tank is not running. */
	UFUNCTION(BlueprintCallable, Category = "Tank")
	bool Feed();

	/** Food one feeding adds now, mg: FeedPortionFractionOfDailyRation x daily ration, at least MinFeedPortionMg. */
	double GetFeedPortionMg() const;

	/** Checks the setup and its content (species, filter), and warns about a scaled actor. */
	bool ValidateConfiguration(TArray<FString>& OutErrors, TArray<FString>& OutWarnings) const;

	/** Problems found when the tank started; errors keep it out of the simulation. Shown by the debug HUD. */
	const TArray<FString>& GetConfigurationErrors() const { return ConfigurationErrors; }
	const TArray<FString>& GetConfigurationWarnings() const { return ConfigurationWarnings; }

	/** Aquascape items, in-water filter parts and the heater, tank-local cm: what fish swim around. */
	TArray<FAquariaSwimObstacle> BuildSwimObstacles() const;

	/** The aquascape: the live state's while the tank runs, otherwise Setup's starting aquascape. */
	TArray<FAquariaScapeItemState> GetScapeItems() const;

	/** The items construction offers (Setup.ScapeCatalog), or null. */
	const UAquariaScapeCatalog* GetScapeCatalog() const { return Setup.ScapeCatalog; }

	/** Every species the game offers, for the encyclopedia (Setup.SpeciesCatalog), or null. */
	const UAquariaSpeciesCatalog* GetSpeciesCatalog() const { return Setup.SpeciesCatalog; }

	/**
	 * The species this tank knows, in order: the stocking's, then the species catalog's (M21), each
	 * once. The simulation has their values and the fish school draws them, so any can be bought.
	 */
	TArray<const UAquariaSpeciesDefinition*> GetKnownSpecies() const;

	/** The species this tank sells (M21): the species catalog's, or without one the stocking's; null for any other. */
	const UAquariaSpeciesDefinition* FindOfferedSpecies(FName SpeciesId) const;

	/**
	 * Buys Count fish of a species the tank offers (FindOfferedSpecies) (M21), at Count x its
	 * price, paid in full (a Purchase transaction); they join the tank healthy and half hungry.
	 * Returns false, changing nothing, with the reason in OutReason, if the tank is not running,
	 * the species is not offered or not unlocked, Count is below 1, the tank would hold more than
	 * AquariaFishLimits::MaxFishPerTank fish (living and dead), or the funds are short.
	 */
	bool BuyFish(FName SpeciesId, int32 Count, FText& OutReason);

	/**
	 * Rehomes a living fish (M21): it leaves the tank for good, with no refund (see
	 * FAquariaTankSimulator::RemoveFish). Returns false with the reason for a fish that is not
	 * living in this tank, or a tank that is not running.
	 */
	bool RehomeFish(const FGuid& FishId, FText& OutReason);

	/** The filter media the player can swap in (Setup.MediaCatalog), or null. */
	const UAquariaFilterMediaCatalog* GetMediaCatalog() const { return Setup.MediaCatalog; }

	/** The equipment the player can swap in (Setup.EquipmentCatalog), or null. */
	const UAquariaEquipmentCatalog* GetEquipmentCatalog() const { return Setup.EquipmentCatalog; }

	/** The objectives the game offers (M19), or null. */
	const UAquariaObjectiveCatalog* GetObjectiveCatalog() const { return Setup.ObjectiveCatalog; }

	/** The heater definition with this model id: the equipment catalog's, else Setup.HeaterModel if it is that model; or null. */
	const UAquariaHeaterDefinition* FindHeaterDefinition(FName ModelId) const;

	/**
	 * The heater drawn: the live state's first heater while the tank runs (null if it has none, or
	 * its model has no definition), otherwise Setup.HeaterModel.
	 */
	const UAquariaHeaterDefinition* GetInstalledHeaterModel() const;

	/** Where the installed heater stands (empty without one). */
	FAquariaHeaterLayout GetHeaterLayout() const;

	/**
	 * Whether a heater of this model could take the installed heater's place: it fits the water and
	 * the filter's pipes (AquariaHeaterLayout::CheckFits) and no aquascape item stands within
	 * AquariaHeaterLayout::ClearanceCm of where it would stand. OutReason says why not, for the player.
	 */
	bool CanFitHeater(const UAquariaHeaterDefinition& Model, FText& OutReason) const;

	/**
	 * The names of the aquascape items within AquariaHeaterLayout::ClearanceCm of the installed
	 * heater, one per item (empty when it stands clear). Placement keeps items clear of it, but an
	 * older save's item can stand where the setup's heater is installed on load.
	 */
	TArray<FText> GetItemsCrowdingHeater() const;

	/**
	 * Swaps the installed heater for one of this model (see FAquariaTankSimulator::ReplaceHeater:
	 * same id, switch and setpoint). Returns false, changing nothing, if the tank is not running or
	 * has no heater, the model is not in the equipment catalog, or it does not fit (OutReason says why).
	 */
	bool ReplaceHeater(FName ModelId, FText& OutReason);

	/** The light definition with this model id: the equipment catalog's, else Setup.LightModel if it is that model; or null. */
	const UAquariaLightDefinition* FindLightDefinition(FName ModelId) const;

	/** The light drawn: the live state's first light while the tank runs (null without one), otherwise Setup.LightModel. */
	const UAquariaLightDefinition* GetInstalledLightModel() const;

	/** Where the installed light lies (empty without one). */
	FAquariaLightLayout GetLightLayout() const;

	/** Whether a light of this model could take the installed light's place (AquariaLightLayout::CheckFits). OutReason says why not. */
	bool CanFitLight(const UAquariaLightDefinition& Model, FText& OutReason) const;

	/**
	 * Swaps the installed light for one of this model (FAquariaTankSimulator::ReplaceLight: same id,
	 * timer and switch). False, changing nothing, if the tank is not running or has no light, the
	 * model is not in the equipment catalog, or it does not fit (OutReason says why).
	 */
	bool ReplaceLight(FName ModelId, FText& OutReason);

	/** The air pump definition with this model id: the equipment catalog's, else Setup.AirPumpModel if it is that model; or null. */
	const UAquariaAirPumpDefinition* FindAirPumpDefinition(FName ModelId) const;

	/** The air pump drawn: the live state's first air pump while the tank runs (null without one), otherwise Setup.AirPumpModel. */
	const UAquariaAirPumpDefinition* GetInstalledAirPumpModel() const;

	/** Where the installed air pump, airline and stone go (empty without one). */
	FAquariaAirPumpLayout GetAirPumpLayout() const;

	/**
	 * Whether an air pump of this model could take the installed one's place: its stone fits
	 * beside the filter's pipes and the heater (AquariaAirPumpLayout::CheckFits) and no aquascape
	 * item stands within AquariaAirPumpLayout::ClearanceCm of it. OutReason says why not.
	 */
	bool CanFitAirPump(const UAquariaAirPumpDefinition& Model, FText& OutReason) const;

	/** The names of the aquascape items within AquariaAirPumpLayout::ClearanceCm of the installed air stone (an older save's items). */
	TArray<FText> GetItemsCrowdingAirStone() const;

	/**
	 * Swaps the installed air pump for one of this model (FAquariaTankSimulator::ReplaceAirPump:
	 * same id and mode). False, changing nothing, if refused (OutReason says why).
	 */
	bool ReplaceAirPump(FName ModelId, FText& OutReason);

	/** The feeder definition with this model id: the equipment catalog's, else Setup.FeederModel if it is that model; or null. */
	const UAquariaFeederDefinition* FindFeederDefinition(FName ModelId) const;

	/** The feeder drawn (M15): the live state's first feeder while the tank runs (null without one), otherwise Setup.FeederModel. */
	const UAquariaFeederDefinition* GetInstalledFeederModel() const;

	/** Where the installed feeder goes (empty without one). */
	FAquariaFeederLayout GetFeederLayout() const;

	/**
	 * Whether a feeder of this model could take the installed one's place: its drum fits on the back
	 * rim, AquariaFeederLayout::ClearanceCm from the light, the filter, the heater and the air pump
	 * (AquariaFeederLayout::GetFitProblems). OutReason says why not.
	 */
	bool CanFitFeeder(const UAquariaFeederDefinition& Model, FText& OutReason) const;

	/**
	 * Swaps the installed feeder for one of this model (FAquariaTankSimulator::ReplaceFeeder: same
	 * id, switch and schedule, filled). False, changing nothing, if refused (OutReason says why).
	 */
	bool ReplaceFeeder(FName ModelId, FText& OutReason);

	/** Where the installed feeder's food meets the water, tank-local cm; the hand-feeding point without a feeder. */
	FVector GetFeederDropPointLocal() const;

	/** The filter model with this model id: the equipment catalog's, else the filter component's starting model if it is that model; or null. */
	const UAquariaFilterModelDefinition* FindFilterDefinition(FName ModelId) const;

	/**
	 * The filter drawn (M14): the live state's first filter's model while the tank runs (null if
	 * the tank has none or its model is unknown), otherwise the filter component's starting model.
	 */
	const UAquariaFilterModelDefinition* GetInstalledFilterModel() const;

	/**
	 * What servicing one of the live tank's parts costs, whole coins (M18): its model's
	 * ServiceCoins, found as the panels find it (in the catalog, or the setup's starting model). 0
	 * for a part the tank does not have, a light, or a model neither knows.
	 */
	int32 GetServiceCoins(const FGuid& EquipmentId) const;

	/** Where the installed filter's parts go (empty without one). */
	FAquariaFilterLayout GetFilterLayout() const;

	/**
	 * Whether a filter of this model could take the installed one's place (M14): it fits the tank
	 * for its type (UAquariaFilterComponent::CheckFits), the installed heater and air pump still fit
	 * beside it, and no aquascape item stands in the way of its parts in the water. OutReason says
	 * why not.
	 */
	bool CanFitFilter(const UAquariaFilterModelDefinition& Model, FText& OutReason) const;

	/**
	 * Swaps the installed filter for one of this model (FAquariaTankSimulator::ReplaceFilter: same
	 * id and switch, new media, the bacteria moved over). False, changing nothing, if refused
	 * (OutReason says why).
	 */
	bool ReplaceFilter(FName ModelId, FText& OutReason);

	/**
	 * Buys and installs a new part (M22): a heater, light, air pump or feeder of a model the
	 * equipment catalog offers, in a tank with none of its kind (the layouts draw one of each), that
	 * fits beside the rest (CanFitHeater and the like), unlocked and paid for in full (a Purchase).
	 * It comes as its definition sets it: a heater at DefaultSetpointC, a light on its default
	 * timer, an air pump in AquariaEquipmentView::GetNewAirPumpMode, a feeder full and switched off
	 * at its default times and portion. A filter is never installed: every tank keeps its one, swapped
	 * with ReplaceFilter. Returns false, changing nothing, with the reason in OutReason, if refused.
	 */
	bool InstallEquipment(EAquariaEquipmentKind Kind, FName ModelId, FText& OutReason);

	/**
	 * Takes a heater, light, air pump or feeder out of the tank (M22), with no refund. Returns false,
	 * changing nothing, with the reason, for a filter (swapped, never removed), a part the running
	 * tank does not have, or a tank that is not running.
	 */
	bool RemoveEquipment(const FGuid& EquipmentId, FText& OutReason);

	/**
	 * The algae the tank is drawn with (placeholder look): how coated the glass and back panel are
	 * (the film's coverage) and how green the water surface is (1 - the clarity floating algae
	 * leave), each 0..1 in steps of 1/AlgaeLookSteps. Updated on simulation events, not per frame.
	 */
	double GetDrawnGlassAlgae() const { return DrawnGlassAlgae; }
	double GetDrawnGreenWater() const { return DrawnGreenWater; }

	/**
	 * How yellow-brown the water surface is drawn (placeholder look): 1 - the light that passes the
	 * dissolved organics' tint, 0..1 in steps of 1/AlgaeLookSteps. Updated with the algae look.
	 */
	double GetDrawnTint() const { return DrawnTint; }

	/** The algae look changes in steps this fine (so materials update only now and then). */
	static constexpr double AlgaeLookSteps = 50.0;

	/** What the placement rules need for this tank, with its current aquascape. */
	FAquariaScapeContext MakeScapeContext() const;

	/** Where Candidate would stand and what stops it (AquariaScapePlacement::Check). */
	FAquariaScapeCheck CheckScapeItem(const FAquariaScapeItemState& Candidate) const;

	/**
	 * Puts an item where the rules allow it, resting on the substrate: a new item (give it a new
	 * id, FGuid::NewGuid) or a move, turn or resize of a placed one (its id). Returns false,
	 * changing nothing, if OutCheck found problems; also if the tank is not running or the
	 * simulation refuses the item (a new id already in use), which OutCheck then reports as
	 * EAquariaScapeProblem::NotApplied with a reason. Can be undone.
	 */
	bool PlaceScapeItem(const FAquariaScapeItemState& Candidate, FAquariaScapeCheck& OutCheck);

	/** Removes an item. Returns false if the tank is not running or has no such item. Can be undone. */
	bool RemoveScapeItem(const FGuid& ItemId);

	bool CanUndoScape() const { return ScapeHistory.CanUndo(); }
	bool CanRedoScape() const { return ScapeHistory.CanRedo(); }

	/**
	 * Takes back the last aquascape edit. Returns false if there is none or the tank is not
	 * running. If the aquascape no longer fits the history (it was changed without this actor,
	 * or the item would now break a placement rule), nothing changes, the history is cleared and
	 * a warning is logged.
	 */
	bool UndoScape();

	/** Makes the last undone aquascape edit again, on the same terms as UndoScape. */
	bool RedoScape();

	const FAquariaScapeHistory& GetScapeHistory() const { return ScapeHistory; }

	/**
	 * The height a plant is drawn at, as a share of its placed height (see
	 * AquariaScapePlacement::GetGrowthHeightFactor); 1 for anything that isn't a growing plant.
	 */
	double GetDrawnHeightFactor(const FGuid& ItemId) const;

	/** The runtime meshes of the aquascape, one per art mesh or placeholder definition shown (tests, diagnostics). */
	const TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& GetScapeItemMeshes() const { return ScapeItemMeshes; }

	/**
	 * The key in GetScapeItemMeshes of the component drawing a definition's items: the item id for
	 * its placeholder shape (ArtVariant INDEX_NONE), "<id>#<variant>" for one of its art meshes.
	 * Text rather than an FName number, so ids that end in digits (scape.seiryu_45, scape.seiryu_60)
	 * never share a key.
	 */
	static FName GetScapePartName(FName ItemId, int32 ArtVariant = INDEX_NONE);

	/** The substrate (M40: the sand's material, M_AquariaSubstrate) and the backdrop on the back glass (M_AquariaBackdrop). */
	const UStaticMeshComponent* GetSubstrateMesh() const { return SubstrateMesh; }
	const UStaticMeshComponent* GetBackPanelMesh() const { return BackPanelMesh; }

	/** The heater's drawn parts (tube, head and cable), one instance per part. */
	const UInstancedStaticMeshComponent* GetHeaterPartsMesh() const { return HeaterPartsMesh; }

	/** The filter's drawn parts (M14: the installed model's). */
	const UInstancedStaticMeshComponent* GetFilterPartsMesh() const { return FilterPartsMesh; }

	/** The light bar's drawn parts. */
	const UInstancedStaticMeshComponent* GetLightPartsMesh() const { return LightPartsMesh; }

	/** The air pump's drawn parts (stone, airline, pump body). */
	const UInstancedStaticMeshComponent* GetAirPumpPartsMesh() const { return AirPumpPartsMesh; }

	/** The feeder's drawn parts (drum and clamp, M15). */
	const UInstancedStaticMeshComponent* GetFeederPartsMesh() const { return FeederPartsMesh; }

	/**
	 * The equipment's art (M41). In a game world a part with its own mesh (AquariaEquipmentArt: a
	 * canister, a heater's tube, the light bar...) is drawn by that mesh's component, made when first
	 * needed; the rest (hoses, pipes, cables, airlines), and any part whose mesh is missing, by the
	 * Get*PartsMesh cylinders. The component drawing an art; null until it is first drawn.
	 */
	const UInstancedStaticMeshComponent* GetEquipmentArtMesh(EAquariaPartArt Art) const;
	/** How each part of a piece of equipment was last drawn, in its layout's order: its art, or None for a cylinder. */
	const TArray<EAquariaPartArt>& GetDrawnPartArts(EAquariaEquipmentDrawing Drawing) const;
	/** The parts of a piece of equipment drawn, cylinders and art together. */
	int32 CountDrawnParts(EAquariaEquipmentDrawing Drawing) const;

	/** The bubbles rising from the air stone (M27, UAquariaWaterEffectsComponent). */
	const UInstancedStaticMeshComponent* GetBubblesMesh() const { return BubblesMesh; }
	/** The specks of suspended matter in the water (M27). */
	const UInstancedStaticMeshComponent* GetMotesMesh() const { return MotesMesh; }
	/** The light's ripples on the bottom (M27): a decal, shown while lit with its material. */
	const UDecalComponent* GetCausticsDecal() const { return CausticsDecal; }
	/** The water's effects (M27): started with the tank's simulation. */
	UAquariaWaterEffectsComponent* GetWaterEffects() const { return WaterEffects; }
	/** Where the water's effects are: the water, the air stone (in a sponge filter's lift tube or not), and the way the filter's flow runs along the top. */
	FAquariaWaterEffectsPlaces GetWaterEffectsPlaces() const;

	/** The light the bar casts into the tank, visible while the tank's lights are lit (placeholder look). */
	const URectLightComponent* GetTankLight() const { return TankLight; }

	/**
	 * The fill light (M40): along the top of the front glass, shining back and down into the tank,
	 * TankFillShare as bright as the tank's light and on with it. It stands in for the light the sand,
	 * the glass and the water bounce about, which this renderer does not work out, so the sides of
	 * fish and stones that face the viewer are not left dark. No shadows; it does not light the glass.
	 */
	const URectLightComponent* GetTankFillLight() const { return TankFillLight; }

	/**
	 * The room's light on this aquarium (after 1.1.0): a soft, warm, wide spot in front of it and above,
	 * shining down at its front, on day and night. The camera keeps only the viewed aquarium's on
	 * (SetRoomLightOn): each costs as much as the part of the screen it covers, and the viewed one's
	 * reaches the wall, the floor and the neighbours in view. On this machine's graphics, every
	 * aquarium's own took Low with four aquariums from 70 to 55 FPS. The map's own sun is a dim placeholder, so without it the
	 * stand, the frame, the equipment and the floor around the aquarium were black, and so was the
	 * whole aquarium while its light was off. It lights the stand's lighting channel too (the tank's
	 * own lights do not, M42). No shadows, and few highlights, so it adds no glare on the glass.
	 */
	const USpotLightComponent* GetRoomLight() const { return RoomLight; }

	/** Turns the room light on or off (on at first). The camera pawn calls it as its view moves. */
	void SetRoomLightOn(bool bOn);

	/**
	 * The room's wall behind the aquarium (after 1.1.0), which the room light shows: a warm grey
	 * plane facing the front, from the floor up, as wide as the aquarium's place in the room
	 * (AquariaRoom::GetSlotSpacingCm) and 4 m more on each side: the walls of neighbouring aquariums
	 * overlap (alike, so it does not show), and past the room light's reach the room fades into the dark.
	 * One-sided, so a camera behind it sees through it. On the stand's lighting channel: the tank's own
	 * lights do not reach it.
	 */
	const UStaticMeshComponent* GetRoomWallMesh() const { return RoomWallMesh; }

	/** The room's floor the aquarium stands on, from its wall to well in front of it, as wide; as the wall, lit by the room light only. */
	const UStaticMeshComponent* GetRoomFloorMesh() const { return RoomFloorMesh; }

	/** The room light's brightness, cd: some 30 lux on the aquarium's front, a fifth of what its own light gives its sand. */
	static const float RoomLightCandelas;
	/** The fill light's brightness as a share of the tank light's (M40). */
	static const float TankFillShare;
	/** How brightly the backdrop glows per unit of light level (M40, M_AquariaBackdrop's Glow). */
	static const float BackdropGlowPerLevel;
	/** How brightly the bubbles catch the light: in the dark, and more per unit of light level (M40, M_AquariaBubble's Brightness). */
	static const float BubbleBrightnessInDark;
	static const float BubbleBrightnessPerLevel;
	/**
	 * How brightly the sand's sides glow per unit of light level (M42, M_AquariaSubstrate's
	 * SideGlow): the light carried down through the sand behind the glass, which this renderer does
	 * not work out. Without it the faces seen through the glass, turned away from both of the tank's
	 * lights, read as a dark band under the aquarium.
	 */
	static const float SandSideGlowPerLevel;

	/** The light level the tank is drawn with (FAquariaTankSimulator::GetLightLevel when last drawn). */
	double GetDrawnLightLevel() const { return DrawnLightLevel; }

	/**
	 * A world-space ray in tank-local cm (the aquascape's and the fish's space). OutRay spans
	 * MaxDistanceCm of the world ray, so a parameter of 1 along it is MaxDistanceCm away. Returns
	 * false for a ray without a direction.
	 */
	bool WorldRayToLocal(const FVector& WorldOrigin, const FVector& WorldDirection, double MaxDistanceCm, FVector& OutOrigin, FVector& OutRay) const;

	/** Tank-local cm to world space. */
	FTransform GetTankLocalToWorld() const;

	/**
	 * Construction mode's markers, drawn only in game worlds with placeholder translucent shapes:
	 * the ghost of the item in hand (green where it may stand, red where it may not), a marker
	 * around the selected item, and an item hidden while its ghost is moved.
	 */
	void ShowScapeGhost(const FAquariaScapeItemState& Ghost, bool bValid);
	void HideScapeGhost();
	/** Marks an item as selected (an invalid id clears it). The marker follows the item's edits. */
	void SetSelectedScapeItem(const FGuid& ItemId);
	/** Hides an item while it is moved (an invalid id shows every item). It still blocks fish and placement. */
	void SetHiddenScapeItem(const FGuid& ItemId);
	const FGuid& GetSelectedScapeItem() const { return SelectedScapeItem; }
	const FGuid& GetHiddenScapeItem() const { return HiddenScapeItem; }
	/** The markers, or null before they were first needed (tests). */
	const UStaticMeshComponent* GetScapeGhostMesh() const { return ScapeGhostMesh; }
	const UStaticMeshComponent* GetScapeSelectionMesh() const { return ScapeSelectionMesh; }

	/** Where a feeding drops its food, tank-local cm. */
	FVector GetFeedingPointLocal() const;

	/** World-aligned box around the glass (without the stand); larger than the glass when the tank is turned. */
	FBox GetOuterBoxWorld() const;

	/** World-aligned box around the water above the substrate; larger than the water when the tank is turned. */
	FBox GetWaterBoxWorld() const;

	/** World Z of the room floor under the stand. */
	double GetFloorZWorld() const;

	/** Yaw (degrees) from which the tank is seen from the front. */
	double GetFrontYawDeg() const;

	UAquariaFishSchoolComponent* GetFishSchool() const { return FishSchool; }
	UAquariaFilterComponent* GetFilter() const { return Filter; }
	/** The aquarium's sound (M26), made when it starts in a game world; null before, and in the editor. */
	UAquariaTankSoundscape* GetSounds() const { return Sounds; }
	/** Where the aquarium's sounds come from: the water's centre, the filter's body, the air stone and the feeder's drum. */
	FAquariaTankSoundPlaces GetSoundPlaces() const;

	// AActor
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitProperties() override;
	virtual void PostActorCreated() override;
	virtual void PostLoad() override;
	using Super::PostDuplicate;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
	virtual void Destroyed() override;
#if WITH_EDITOR
	virtual void PostEditImport() override;
	virtual void PostEditUndo() override;
	virtual void PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation) override;
	/** Data validation (editor "Validate Data", the import script): the setup and its content. */
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Places the placeholder meshes from Setup and the filter model. */
	void UpdateLayout();
	void ApplyRuntimeMaterials();
	void StartSimulation();
	void StopSimulation(bool bRemoveState);
	void HandleTankFed(const FGuid& FedTankId, const FAquariaFeedResult& Result);
	/** A save replaced the tank's state: the fish and aquascape shown are rebuilt from it. */
	void HandleTankReplaced(const FGuid& ReplacedTankId);
	void HandleScapeChanged(const FGuid& ChangedTankId);
	/** Steps ran or the tank changed (a trim, a scrub): plants whose drawn height changed are redrawn, and the algae look follows the state. */
	void HandleTankStepped(const FGuid& SteppedTankId, const FAquariaStepReport& Report);
	void HandleTankChanged(const FGuid& ChangedTankId);
	/** Tints the glass, back panel and water surface by the state's algae when the drawn look changes by a step. */
	void UpdateAlgaeLook(const FAquariaTankState& State, bool bForce = false);
	/** A state that still takes its aquascape from the setup (an old save) gets Setup's starting aquascape. */
	void TakeScapeFromSetupIfNeeded();
	/** Gives every plant item of the state its definition's plant spec, planting those without a plant (older saves). */
	void SyncPlantsWithCatalog();
	/** Gives the state the known species' values (ranges, group size, aggression; GetKnownSpecies), so fish health follows the content. */
	void SyncSpeciesWithContent();

	/** Sends the setup's objectives to the simulation (M19): they are the game's, so the tank sends them once, when it starts. */
	void SendObjectives();
	/** Gives the state the setup's room and the heat loss of its geometry. */
	void SyncClimateWithSetup();
	/** A state that still takes its heaters from the setup (an old save) gets Setup's heater. */
	void TakeHeatersFromSetupIfNeeded();
	/** A state that still takes its lights or air pumps from the setup (an old save) gets Setup's. */
	void TakeLightsAndAirFromSetupIfNeeded();
	/** Draws the installed light's bar and the air pump's parts, and remembers which models it drew. */
	void DrawLightAndAir();
	/** Lights the tank and shows the bubbles as the state says, when they changed (or always with bForce). */
	void UpdateLightAndAirLook(const FAquariaTankState& State, bool bForce = false);
	/** The model ids of the light and air pump that should be drawn now (NAME_None for none). */
	FName GetInstalledLightModelId() const;
	FName GetInstalledAirPumpModelId() const;
	/** A state that still takes its feeders from the setup (an old save) gets Setup's (M15). */
	void TakeFeedersFromSetupIfNeeded();
	/** A state loaded from a save made before wear gives its equipment their models' lives (M16). */
	void TakeLivesFromModelsIfNeeded();
	/** Draws the installed feeder's parts and remembers which model it drew. */
	void DrawFeeder();
	/** The model id of the feeder that should be drawn now (NAME_None for none). */
	FName GetInstalledFeederModelId() const;
	/** True when the installed feeder (if any) keeps AquariaFeederLayout::ClearanceCm from these drawn parts of other equipment. */
	bool IsClearOfFeeder(const TArray<FAquariaSwimObstacle>& Parts) const;
	/** Draws the installed heater's placeholder parts and remembers which model it drew. */
	void DrawHeater();
	/** The names of the aquascape items within AquariaHeaterLayout::ClearanceCm of a heater with these obstacles. */
	TArray<FText> GetItemsCrowding(const TArray<FAquariaSwimObstacle>& HeaterObstacles) const;
	/** The model id of the heater that should be drawn now (NAME_None for none). */
	FName GetInstalledHeaterModelId() const;
	/** The model id of the filter that should be drawn now (NAME_None for none). */
	FName GetInstalledFilterModelId() const;

	/**
	 * Pays for a model the player swaps in (M18): runs Swap through the subsystem's Buy, as a
	 * purchase of PriceCoins named Name. False when the model is locked (M20: Unlock not met by the
	 * player's progression) or the funds are short (OutReason says so), or Swap failed (OutReason
	 * left empty, for the caller to explain).
	 */
	bool BuySwap(UAquariaSimulationSubsystem& Simulation, const FText& Name, int32 PriceCoins, const FAquariaUnlockRule& Unlock, TFunctionRef<bool()> Swap, FText& OutReason) const;
	/** Draws the installed filter's placeholder parts and remembers which model it drew (M14). */
	void DrawFilter();
	/**
	 * The first aquascape item within the filter clearance of these filter obstacles
	 * (AquariaScapePlacement's rule), with the run it blocks; false when none is.
	 */
	bool FindItemBlockingFilter(const FAquariaFilterLayout& Layout, FText& OutName, EAquariaFilterPartGroup& OutGroup) const;
	/** Draws the aquascape, gives the fish its obstacles and updates the selection marker. */
	void RefreshScape();
	/** Draws the aquascape's items only (plants at their grown height). */
	void DrawScapeItems();
	/** The drawn height factor of an item of the live state (1 without a growing plant). */
	double ComputeHeightFactor(const FAquariaTankState* State, const UAquariaScapeItemDefinition& Definition, const FAquariaScapeItemState& Item) const;
	/** The component drawing a definition's items: in ArtMesh (its variant Variant), or in the placeholder shape when ArtMesh is null (Variant is then ignored). */
	UInstancedStaticMeshComponent* FindOrAddScapeItemMesh(const UAquariaScapeItemDefinition& Definition, UStaticMesh* ArtMesh, int32 Variant);
	/** Makes a construction marker mesh on first use (null outside game worlds). */
	UStaticMeshComponent* FindOrAddScapeMarker(TObjectPtr<UStaticMeshComponent>& Marker, const TCHAR* Name);
	/** Draws the selection marker around the selected item, or hides it. */
	void UpdateSelectionMarker();
	UStaticMesh* GetShapeMesh(EAquariaScapeShape Shape) const;
	/**
	 * The art mesh an item with this id shows (M37), loaded on first use, with its variant; null,
	 * with OutVariant INDEX_NONE, when the definition has none or it cannot be loaded (warned once
	 * per mesh: the shape is drawn, for every variant alike).
	 */
	UStaticMesh* GetScapeArtMesh(const UAquariaScapeItemDefinition& Definition, const FGuid& ItemId, int32& OutVariant) const;
	/** What the construction ghost and the selection marker draw an item as: its art mesh, else its placeholder shape; a plant's shape (M38). */
	UStaticMesh* GetItemMesh(const UAquariaScapeItemDefinition& Definition, const FGuid& ItemId) const;
	/** UndoScape (bUndo) or RedoScape. */
	bool StepScapeHistory(bool bUndo);
	/** (Re)starts the visible fish from the live state's fish. */
	void StartFishSchool(const FAquariaTankState& State);
	/** Makes the aquarium's sound (once, in a game world) and starts it at the state's levels (M26). */
	void StartSounds(const FAquariaTankState& State);
	/** Starts the water's effects at the state's levels (M27). */
	void StartWaterEffects(const FAquariaTankState& State);
	/** Passes the water's effects the state's levels, and their places first if bPlace (M27). */
	void UpdateWaterEffects(const FAquariaTankState& State, bool bPlace);
	UAquariaSimulationSubsystem* GetSimulationSubsystem() const;

	/**
	 * Exported with the actor's text (copy-paste) so a cut-paste can keep it. PostEditImport
	 * decides whether a paste is the same tank, moved, or a new one; PostDuplicate gives every
	 * other copy except PIE's a new id. Not transacted: undo never brings back an old id. Not
	 * editable or shown in the Details panel (read it with GetTankId): editor commands that copy
	 * editable properties, such as Reset Instance Changes to Blueprint Default, would overwrite it.
	 * Templates (class defaults, archetypes) never carry one.
	 */
	UPROPERTY(NonTransactional)
	FGuid TankId;

#if WITH_EDITOR
	/**
	 * The id PostEditImport kept because the paste is this tank moved. The editor's paste
	 * (UUnrealEdEngine::PasteActors) imports each actor's text, which calls PostEditImport, then
	 * calls PostEditImport again and PostDuplicate once: the later calls see this id and keep the
	 * decision. Not a property, so no copy carries it. (The levels a moved tank was cut from are
	 * kept by its id in AquariaTankActor.cpp; see AquariaTankIdentity.)
	 */
	FGuid MovedTankId;
#endif

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> TankRoot;

	/** Bottom glass and rim, as cubes. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FrameMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SubstrateMesh;

	/** Opaque background on the back glass. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BackPanelMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> LeftGlassMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RightGlassMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WaterSurfaceMesh;

	/** Open-front cabinet under the tank, as cubes. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> StandMesh;

	/**
	 * Editor preview of Setup's starting aquascape, one component per placeholder shape (uncoloured).
	 * Empty in game worlds, where ScapeItemMeshes draw the live aquascape.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> ScapeRoundedPreview;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> ScapeBlockPreview;

	/** Upright and lying cylinders. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> ScapeCylinderPreview;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> ScapeConePreview;

	/**
	 * The live aquascape, made at play time: one component per art mesh shown (keyed
	 * "scape.river_stone#1" for that item's second mesh), and one per item definition drawn as its
	 * placeholder shape, in its colour (keyed by the id). GetScapePartName makes the keys.
	 */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> ScapeItemMeshes;

	/**
	 * Art meshes that could not be loaded: warned about once each, and not tried again (a load
	 * that fails looks for the package on disk each time, and the aquascape is redrawn on every
	 * edit). The placeholder shape is drawn instead.
	 */
	mutable TSet<FSoftObjectPath> MissingArt;

	/** Construction mode's ghost and selection marker, made at play time when first needed. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ScapeGhostMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ScapeSelectionMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UAquariaFilterComponent> Filter;

	/** Canister, pipes and hoses, as cylinders (attached to Filter). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FilterPartsMesh;

	/** The heater's tube, head and cable, as cylinders. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> HeaterPartsMesh;

	/** The light bar, as a cylinder across the top. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> LightPartsMesh;

	/** The air pump, airline and air stone, as cylinders. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> AirPumpPartsMesh;

	/** The automatic feeder's drum and clamp, as cylinders (M15). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FeederPartsMesh;

	/** Bubbles rising from the air stone while the pump runs (placeholder spheres, moved by WaterEffects). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> BubblesMesh;

	/** The equipment's art meshes (M41), indexed by EAquariaPartArt, made at play time when first drawn. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> EquipmentArtMeshes;

	/** GetDrawnPartArts, indexed by EAquariaEquipmentDrawing. */
	TArray<EAquariaPartArt> DrawnPartArts[AquariaEquipmentArt::DrawingCount];

	/** Specks of suspended matter in the water (placeholder spheres, moved by WaterEffects, M27). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> MotesMesh;

	/** The light's ripples on the bottom, projected down through the water (M27). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UDecalComponent> CausticsDecal;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UAquariaWaterEffectsComponent> WaterEffects;

	/** The light bar's light, shining down into the water. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<URectLightComponent> TankLight;

	/** See GetTankFillLight. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<URectLightComponent> TankFillLight;

	/** See GetRoomLight. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USpotLightComponent> RoomLight;

	/** See GetRoomWallMesh. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RoomWallMesh;

	/** See GetRoomFloorMesh. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RoomFloorMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UAquariaFishSchoolComponent> FishSchool;

	/** Made at run time in game worlds only, so levels and their saved files do not change (M26). */
	UPROPERTY(Transient)
	TObjectPtr<UAquariaTankSoundscape> Sounds;

	/** Placeholder assets; hard references keep them cooked. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> ConeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	/** The construction markers' see-through material (an engine debug material). */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> MarkerMaterial;

	/** The side glass's and the water surface's material (M28), built by Scripts/Editor/BuildEffects.py. */
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> GlassMaterial;
	bool bWarnedNoGlassMaterial = false;

	/**
	 * The tank's setting (M40), built by Scripts/Editor/BuildEffects.py: the substrate's sand, the
	 * backdrop, the bubbles and the equipment. A missing one is warned about once, and the part keeps
	 * its placeholder look.
	 */
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> SubstrateMaterial;
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> BackdropMaterial;
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> BubbleMaterial;
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> EquipmentMaterial;
	/** The setting's materials found missing, warned about once each and not looked for again. */
	TSet<FSoftObjectPath> MissingSettingMaterials;

	/** The setting material at Path, loaded; null (warned about once) if it is missing. */
	UMaterialInterface* LoadSettingMaterial(const TSoftObjectPtr<UMaterialInterface>& Material);
	/**
	 * Draws a piece of equipment's parts in their looks (AquariaEquipmentLook), in game worlds: the
	 * equipment material reads each instance's look; without it, the placeholder's material in Body.
	 */
	void DrawEquipmentLooks(UInstancedStaticMeshComponent* Mesh, const TArray<FAquariaPartLook>& Looks, const FLinearColor& Body);
	/**
	 * Draws a piece of equipment's parts (M41): each part with an art (Arts, in the parts' order) by
	 * its art mesh, the rest by Cylinders, all in their looks when the equipment has a model
	 * (bHasModel; without one every part is a cylinder, as before). The art meshes of this drawing
	 * that no part uses now are emptied (a filter swapped for another type).
	 */
	void DrawEquipmentParts(EAquariaEquipmentDrawing Drawing, UInstancedStaticMeshComponent* Cylinders, const TArray<FTransform>& Transforms,
		const TArray<FAquariaPartLook>& Looks, const TArray<EAquariaPartArt>& Arts, const FLinearColor& Body, bool bHasModel);
	/** The component drawing an art, made (in a game world, attached to Parent) when first needed; null when its mesh is missing (warned once). */
	UInstancedStaticMeshComponent* FindOrAddEquipmentArtMesh(EAquariaPartArt Art, USceneComponent* Parent);

	FGuid ActiveTankId;
	bool bUsingSessionId = false;
	/** Spawned by the room for a bought tank (AssignSpawnedTankId). */
	bool bSpawnedByRoom = false;
	FDelegateHandle TankFedHandle;
	FDelegateHandle TankReplacedHandle;
	FDelegateHandle ScapeChangedHandle;
	FDelegateHandle TankSteppedHandle;
	FDelegateHandle TankChangedHandle;
	/** The height factor each growing plant was last drawn with, by item id. */
	TMap<FGuid, double> DrawnHeightFactors;
	/** See GetDrawnGlassAlgae and GetDrawnGreenWater. */
	double DrawnGlassAlgae = 0.0;
	double DrawnGreenWater = 0.0;
	/** See GetDrawnTint. */
	double DrawnTint = 0.0;
	/** The heater model last drawn (NAME_None for none), so a swap or a load redraws it. */
	FName DrawnHeaterModelId;
	/** The filter model last drawn, so a swap or a load redraws it (and the air pump's airline, which may go into it). */
	FName DrawnFilterModelId;
	/** The light and air pump models last drawn, so a swap or a load redraws them. */
	FName DrawnLightModelId;
	FName DrawnAirPumpModelId;
	/** The feeder model last drawn, so a swap or a load redraws it. */
	FName DrawnFeederModelId;
	/** See GetDrawnLightLevel. */
	double DrawnLightLevel = -1.0;
	FAquariaScapeHistory ScapeHistory;
	/** How many unknown aquascape items the last warning was logged for, so it is logged once per change. */
	int32 LoggedUnknownScapeItems = 0;
	FGuid SelectedScapeItem;
	FGuid HiddenScapeItem;
	/** The ghost's colour as last set (0 none, 1 valid, 2 invalid), so it is not set again every frame. */
	uint8 GhostLook = 0;
	TArray<FString> ConfigurationErrors;
	TArray<FString> ConfigurationWarnings;
};
