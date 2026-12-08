#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "AquariaFishSchoolComponent.generated.h"

class UAquariaSpeciesDefinition;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
struct FAquariaFeedResult;
struct FAquariaTankState;

/** What a fish school starts from. Bounds, obstacles and positions are in the component's space (tank-local cm). */
struct AQUARIA_API FAquariaFishSchoolSetup
{
	FBox SwimBounds = FBox(ForceInit);
	FBox FoodArea = FBox(ForceInit);
	/** One entry per swim profile. */
	TArray<const UAquariaSpeciesDefinition*> Species;
	TArray<FAquariaSwimObstacle> Obstacles;
	/** (FishId, index into Species) for every fish. */
	TArray<TPair<FGuid, int32>> Fish;
	/** (FishId, index into Species) for every dead fish still in the tank: shown lying on the bottom. */
	TArray<TPair<FGuid, int32>> DeadFish;
	uint32 Seed = 0;
};

/**
 * Shows a tank's fish and visual food: runs FAquariaFishSchoolSim every frame and draws each
 * species as instanced meshes. A species with art (UAquariaSpeciesDefinition::Mesh, M39) is one
 * mesh per fish, bent by its material from each instance's custom data (the tail phase and swing,
 * AquariaFishBodyPlan's ArtCustomData*); one without is the placeholder, a sphere body and a cone
 * tail fin per fish (AquariaFishBodyPlan). Presentation only; fish keep swimming while the
 * simulation is paused.
 */
UCLASS(ClassGroup = (Aquaria), meta = (BlueprintSpawnableComponent))
class AQUARIA_API UAquariaFishSchoolComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UAquariaFishSchoolComponent();

	/** Food mass shown as one visual pellet, mg. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feeding", meta = (ClampMin = "0.5", ClampMax = "100"))
	double FoodMgPerPellet = 5.0;

	/** How widely a feeding is scattered on the surface, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feeding", meta = (ClampMin = "0", ClampMax = "40"))
	double FoodSpreadCm = 6.0;

	/** Starts (or restarts) the school. Species entries that are null get no fish. */
	void StartSchool(const FAquariaFishSchoolSetup& Setup);

	/** Removes all fish, pellets and their meshes. */
	void StopSchool();

	/**
	 * Replaces what the fish swim around (the aquascape changed) without restarting the school
	 * (see FAquariaFishSchoolSim::SetObstacles). Returns how many fish had to move; nothing
	 * happens while the school is not running.
	 */
	int32 SetObstacles(const TArray<FAquariaSwimObstacle>& Obstacles);

	bool IsRunning() const { return bRunning; }

	/**
	 * Shows a feeding decided by the simulation (see MakeFeedingPellets): each fish chases and
	 * eats the pellets of its own meal; the uneaten share sinks, settles and fades as waste.
	 * Pellets that do not fit in the tank yet drop as room frees up. Pellets that find no room even
	 * to wait are not shown (the food is still simulated): the school's stats count them
	 * (FStats::PelletsSkipped), and the first time in a run it is logged, once (M32: feeding fast,
	 * at the game's fastest speed, would otherwise log at every feeding).
	 * Returns the number of pellets the feeding is shown as (dropped now or queued).
	 */
	int32 ShowFeeding(const FAquariaFeedResult& Result, const FVector& DropPointLocal);

	/**
	 * Brings the shown fish in line with the simulation's tank: a fish that died there is shown
	 * dead (FAquariaFishSchoolSim::SetFishDead), one no longer in the tank at all (taken out,
	 * rehomed, rotted away) is hidden, a living fish the school does not have yet (bought, M21)
	 * joins at a free spot in its height band, and every living fish swims with the vigor of its
	 * health and stress (GetVigor). Returns how many fish died, were hidden or joined.
	 * OutNotJoined counts new fish of a species the school draws that found no place: hidden
	 * fish keep theirs, so the school is then full and should be started again from the tank.
	 */
	int32 SyncWithTank(const FAquariaTankState& State, int32* OutNotJoined = nullptr);

	/** How lively a fish swims, 0..1: its health, slowed further by stress (simplified presentation). */
	static double GetVigor(double Health, double Stress);

	/**
	 * A feeding as pellets: ceil(FoodMg / MgPerPellet) pellets (at most MaxPellets; beyond that
	 * each pellet stands for more food), of which the eaten share (rounded to whole pellets) is
	 * split between the fish in proportion to their meals; the rest is waste.
	 * InOutRoundingCredits carries the split's rounding from one feeding to the next, per fish
	 * (see FAquariaFishSchoolSim::AllocatePellets). InOutEatenCredit carries the rounding of the
	 * eaten count, in pellets: what was eaten so far minus the meal pellets shown, always within
	 * half a pellet, so the meal pellets shown over many feedings follow the food the simulation
	 * says was eaten (small feedings show a meal pellet every few feedings instead of never). A
	 * feeding in which no fish ate (no finite meal above 0 mg) shows no meal pellets and leaves
	 * it unchanged, whatever eaten amount it reports; a value that is not a number counts as
	 * nothing. Pure apart from the credits, so tests can check it.
	 */
	static FAquariaFishSchoolSim::FFeedingPellets MakeFeedingPellets(const FAquariaFeedResult& Result, double MgPerPellet, int32 MaxPellets,
		TMap<FGuid, double>* InOutRoundingCredits = nullptr, double* InOutEatenCredit = nullptr);

	const FAquariaFishSchoolSim& GetSchool() const { return School; }

	/** Direct access for tests and debugging tools. */
	FAquariaFishSchoolSim& GetMutableSchool() { return School; }

	/**
	 * The fish a world-space ray hits first (see FAquariaFishSchoolSim::FindFishAlongRay), for
	 * picking with the mouse; an invalid id if it hits none or the school is not running.
	 */
	FGuid FindFishAlongWorldRay(const FVector& WorldOrigin, const FVector& WorldDirection, double MaxDistanceCm) const;

	int32 GetSpeciesCount() const { return Species.Num(); }
	const UAquariaSpeciesDefinition* GetSpecies(int32 SpeciesIndex) const;
	/** Whether a species is drawn with its art mesh (M39) rather than the placeholder. */
	bool IsDrawnWithArt(int32 SpeciesIndex) const { return DrawnWithArt.IsValidIndex(SpeciesIndex) && DrawnWithArt[SpeciesIndex]; }
	/** A species' fish: its art mesh's instances, or the placeholder's bodies. */
	const UInstancedStaticMeshComponent* GetBodyInstances(int32 SpeciesIndex) const;
	/** The placeholder's tail fins; none for a species drawn with its art. */
	const UInstancedStaticMeshComponent* GetTailInstances(int32 SpeciesIndex) const;
	const UInstancedStaticMeshComponent* GetPelletInstances() const { return PelletInstances; }

	/** Pellet instances visible after the last update. */
	int32 GetShownPelletCount() const { return ShownPellets; }

	/** How often the pellet instances were rewritten (diagnostics: zero while there is no food). */
	int64 GetPelletInstanceUpdates() const { return PelletInstanceUpdates; }

	/** Moves the meshes to the school's current state. Returns false if an instance update failed. */
	bool UpdateInstanceTransforms();

	// UActorComponent
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Placeholder meshes and material; hard references keep them cooked. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> BodyMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> TailMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> PelletMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

private:
	/** Color: tints the placeholder's shape material; null keeps the mesh's own material (the art). */
	UInstancedStaticMeshComponent* CreateInstances(const TCHAR* BaseName, int32 Index, UStaticMesh* Mesh, const FLinearColor* Color, int32 Count, int32 CustomDataFloats = 0);
	void DestroyInstances();
	/** A species' art mesh, loaded; null if it has none or it does not load (said once per mesh). */
	UStaticMesh* LoadArtMesh(const UAquariaSpeciesDefinition& Definition);
	/** Writes an art species' custom data (its fish's tail phase and swing, now and at the last frame). */
	bool UpdateArtCustomData(UInstancedStaticMeshComponent& Instances, const TArray<int32>& Members, const AquariaFishBodyPlan::FShape& Shape, bool bNewFrame);

	FAquariaFishSchoolSim School;

	UPROPERTY(Transient)
	TArray<TObjectPtr<const UAquariaSpeciesDefinition>> Species;

	/** Fish indices (into School.GetFish()) of each species, in instance order. */
	TArray<TArray<int32>> FishBySpecies;

	/** Pellet rounding carried between feedings, per fish id (see MakeFeedingPellets). */
	TMap<FGuid, double> PelletRoundingCredits;

	/** The eaten count's rounding carried between feedings, pellets (see MakeFeedingPellets). */
	double EatenPelletCredit = 0.0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BodyInstances;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> TailInstances;

	/** Per species: drawn with its art mesh (BodyInstances holds it; TailInstances none). */
	TArray<bool> DrawnWithArt;

	/** Art meshes that did not load, said once each (kept across restarts of the school). */
	TSet<FSoftObjectPath> MissingArt;

	/** Scratch for an art species' custom data. */
	TArray<float> ArtCustomData;

	/** The frame the art's custom data was last written in: a new frame makes this frame's values the last's. */
	uint64 LastArtFrame = 0;
	bool bWroteArt = false;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PelletInstances;

	TArray<FTransform> BodyTransforms;
	TArray<FTransform> TailTransforms;
	TArray<FTransform> PelletTransforms;
	/** Pellet instances shown by the last update; only those and the current pellets are rewritten. */
	int32 ShownPellets = 0;
	int64 PelletInstanceUpdates = 0;
	/** Whether this run has logged pellets not shown (it does once). */
	bool bLoggedSkippedPellets = false;
	bool bRunning = false;
	bool bReportedUpdateFailure = false;
};
