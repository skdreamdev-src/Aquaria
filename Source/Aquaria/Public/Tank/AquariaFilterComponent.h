#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "Tank/AquariaEquipmentArt.h"
#include "AquariaFilterComponent.generated.h"

class UAquariaFilterModelDefinition;
struct FAquariaTankGeometry;

/** Which run of the filter a placeholder part belongs to. */
enum class EAquariaFilterPartGroup : uint8
{
	/** The canister body and its pump head, on the stand's shelf. */
	Canister,
	/**
	 * Where the water goes in: a canister's intake strainer, pipe and hose; a hang-on-back's intake
	 * tube; an internal filter's body (its intake slots); a sponge filter's sponge.
	 */
	Intake,
	/**
	 * Where the water comes back: a canister's return nozzle, pipe and hose; a hang-on-back's
	 * waterfall lip; an internal filter's outlet; a sponge filter's lift tube and elbow.
	 */
	Return,
	/** A hang-on-back filter's box, behind the back glass at the rim (M14). */
	HangOnBody,
	/** An internal filter's power cable, up the back glass, over the rim and down behind the tank (M14). */
	Cable
};

/** One cylinder of the filter's placeholder visual, between two points (tank-local cm). */
struct AQUARIA_API FAquariaFilterPart
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	double RadiusCm = 1.0;
	EAquariaFilterPartGroup Group = EAquariaFilterPartGroup::Canister;
	/** The mesh that draws it in a game world (M41): the canister, a strainer, a sponge...; None for a cylinder (a hose, a pipe). */
	EAquariaPartArt Art = EAquariaPartArt::None;

	/** Instance transform for the engine cylinder (/Engine/BasicShapes/Cylinder: 100 cm long along Z, radius 50, pivot at its centre). */
	FTransform ToCylinderTransform() const;
};

/** Where the filter's parts go in one tank. */
struct AQUARIA_API FAquariaFilterLayout
{
	TArray<FAquariaFilterPart> Parts;
	/** Parts inside the water that fish must swim around. */
	TArray<FAquariaSwimObstacle> Obstacles;
	/** Which run each obstacle belongs to (same order as Obstacles), so messages can name it. */
	TArray<EAquariaFilterPartGroup> ObstacleGroups;
	/** Centre of the filter's body, tank-local cm: the canister, the internal filter, the hang-on-back's box or the sponge. */
	FVector CanisterCenter = FVector::ZeroVector;
	/**
	 * An air-driven filter (a sponge filter, M14) takes the air pump's airline at AirInlet, the top
	 * of its lift tube above the water: the air pump drives it instead of feeding an air stone.
	 */
	bool bTakesAir = false;
	FVector AirInlet = FVector::ZeroVector;
	/**
	 * What the intake and return runs are called in messages ("the filter's intake pipe", "the
	 * sponge filter's lift tube") and where they stand ("back right"). Empty in a layout built by
	 * hand: GetRunName and GetRunWhere then give the canister's names.
	 */
	FText IntakeName;
	FText IntakeWhere;
	FText ReturnName;
	FText ReturnWhere;

	/** IntakeName for Intake, ReturnName for Return (the canister's names when unset), "the filter" otherwise. */
	FText GetRunName(EAquariaFilterPartGroup Group) const;
	/** IntakeWhere or ReturnWhere (the canister's when unset), empty otherwise. */
	FText GetRunWhere(EAquariaFilterPartGroup Group) const;
};

/**
 * The tank's filter: which model the tank was set up with, and where a filter's compact
 * placeholder visual goes. Each type has its own layout (M14):
 *  - a canister on the stand's bottom shelf at the right, its intake pipe at the back right, its
 *    return pipe at the back left, hoses behind the tank and into the pump head;
 *  - an internal filter against the back glass at the back right, its top just under the surface,
 *    its outlet pointing forward, its power cable over the rim;
 *  - a hang-on-back filter's box behind the back glass at the right, hanging on the rim, its intake
 *    tube down into the water and its waterfall lip back over the rim;
 *  - an air-driven sponge filter on the substrate at the back right, its lift tube rising to the
 *    surface, where the air pump's airline goes in (the pump then feeds no air stone).
 * The filter's state lives in the simulation, under the id AquariaTankSetup::MakeFilterId(TankId);
 * the installed model is the state's (a swap changes it), drawn by the tank actor.
 */
UCLASS(ClassGroup = (Aquaria), meta = (BlueprintSpawnableComponent))
class AQUARIA_API UAquariaFilterComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** The model the tank is set up with (the starting filter; a swap installs another, AAquariaTankActor::ReplaceFilter). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	TObjectPtr<UAquariaFilterModelDefinition> FilterModel;

	/** Whether ComputeLayout draws this model: every model of a known type. */
	static bool HasLayout(const UAquariaFilterModelDefinition* Model);

	/** Whether the model is a canister (the stand, canister-size and pipe checks apply only to canisters). */
	static bool IsCanister(const UAquariaFilterModelDefinition* Model);

	/**
	 * Layout for a tank of this geometry; empty without a model. Pure, so tests can check it.
	 */
	static FAquariaFilterLayout ComputeLayout(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition* Model);

	/**
	 * Every check that the model fits the tank where ComputeLayout puts it, for its type: for a
	 * canister CheckCanisterSize, CheckFitsStand and CheckPipesFit; for the other types their own
	 * (water deep enough, room across and front to back). Appends a message per problem naming the
	 * size needed; returns true if it fits. Equipment that stands beside it (heater, air pump) is
	 * checked by their layouts.
	 */
	static bool CheckFits(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors);

	/**
	 * Shallowest water above the substrate (cm) the model needs where ComputeLayout puts it: a
	 * canister's or hang-on-back's intake strainer covered, an internal filter under the surface
	 * and above the substrate, a sponge filter's lift tube reaching the surface. 0 without a layout.
	 */
	static double GetMinWaterDepthCm(const UAquariaFilterModelDefinition& Model);

	/**
	 * Checks that the model's canister is wide enough to draw: its pump head takes the intake hose
	 * at its centre and the return hose beside it, a hose's width and a gap away, so a very narrow
	 * canister would draw the return hose outside its head. Appends a message naming the size
	 * needed; returns true if it is wide enough (always for models that are not canisters).
	 */
	static bool CheckCanisterSize(const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors);

	/** Narrowest canister (cm across: the smaller side of its footprint) whose pump head takes both hoses (see CheckCanisterSize). */
	static double GetMinCanisterAcrossCm();

	/**
	 * Checks that the model's canister fits the stand where ComputeLayout puts it: on the bottom
	 * shelf with its pump head under the top board, inside the back and side panels. Appends a
	 * message per problem naming the stand height or tank size needed; returns true if it fits
	 * (always for models that are not canisters: the others do not go in the stand).
	 */
	static bool CheckFitsStand(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors);

	/**
	 * Checks that a canister's intake and return runs fit the tank: the tank must be wide enough to
	 * keep them apart (the pipes stand a fixed distance from the side glass, so a narrow tank with
	 * thick pipes would draw them through each other), and the water deep enough to cover the
	 * intake strainer (which stands a fixed height above the substrate). Appends a message per
	 * problem; returns true if they fit (always for models that are not canisters: CheckFits checks
	 * the others).
	 */
	static bool CheckPipesFit(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors);

	/**
	 * Inside width (cm) a canister's pipes ask for (see CheckPipesFit); 0 for other models. A
	 * simplified build rule: it takes the intake strainer as level with the return nozzle, the
	 * closest they can come at any water level, so it keeps the runs apart everywhere but can ask
	 * for up to about 2 cm more than a particular water level needs.
	 */
	static double GetMinTankWidthForPipesCm(const UAquariaFilterModelDefinition& Model);

	/** Shallowest water above the substrate (cm) that covers a canister's intake strainer (see CheckPipesFit); 0 for other models. */
	static double GetMinWaterDepthForPipesCm(const UAquariaFilterModelDefinition& Model);
};
