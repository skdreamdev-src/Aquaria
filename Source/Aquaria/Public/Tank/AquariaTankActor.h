#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "Tank/AquariaTankSetup.h"
#include "AquariaTankActor.generated.h"

class UAquariaFilterComponent;
class UAquariaFishSchoolComponent;
class UAquariaSimulationSubsystem;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
struct FAquariaFeedResult;
struct FAquariaTankState;

/**
 * One aquarium in the world, as seen by the player: placeholder glass, substrate, rocks, stand,
 * the compact filter and the fish school.
 *
 * The tank is a view of simulation state owned by UAquariaSimulationSubsystem. In BeginPlay it
 * validates its setup, acquires its state by TankId (building the starting state from Setup if
 * the simulation has none) and starts the fish school; in EndPlay it releases the state.
 * The tank-local frame is described on FAquariaTankGeometry.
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

	/** Rocks and in-water filter parts, tank-local cm: what fish swim around. */
	TArray<FAquariaSwimObstacle> BuildSwimObstacles() const;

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
	/** A save replaced the tank's state: the fish shown are rebuilt from it. */
	void HandleTankReplaced(const FGuid& ReplacedTankId);
	/** (Re)starts the visible fish from the live state's fish. */
	void StartFishSchool(const FAquariaTankState& State);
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

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> RockMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UAquariaFilterComponent> Filter;

	/** Canister, pipes and hoses, as cylinders (attached to Filter). */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> FilterPartsMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UAquariaFishSchoolComponent> FishSchool;

	/** Placeholder assets; hard references keep them cooked. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlassMaterial;

	FGuid ActiveTankId;
	bool bUsingSessionId = false;
	FDelegateHandle TankFedHandle;
	FDelegateHandle TankReplacedHandle;
	TArray<FString> ConfigurationErrors;
	TArray<FString> ConfigurationWarnings;
};
