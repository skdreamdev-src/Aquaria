#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "AquariaFilterComponent.generated.h"

class UAquariaFilterModelDefinition;
struct FAquariaTankGeometry;

/** Which run of the filter a placeholder part belongs to. */
enum class EAquariaFilterPartGroup : uint8
{
	/** The canister body and its pump head. */
	Canister,
	/** Intake strainer and pipe, and the hose to the canister. */
	Intake,
	/** Return nozzle and pipe, and the hose from the canister. */
	Return
};

/** One cylinder of the filter's placeholder visual, between two points (tank-local cm). */
struct AQUARIA_API FAquariaFilterPart
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	double RadiusCm = 1.0;
	EAquariaFilterPartGroup Group = EAquariaFilterPartGroup::Canister;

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
	/** Centre of the canister body, tank-local cm. */
	FVector CanisterCenter = FVector::ZeroVector;
};

/**
 * The tank's filter: which model it is, and where its compact placeholder visual goes (canister
 * on the stand's bottom shelf at the right, intake pipe at the back right, return pipe at the
 * back left, hoses behind the tank and into the pump head). The filter's state lives in the
 * simulation, under the id AquariaTankSetup::MakeFilterId(TankId).
 *
 * Only canister filters have a placeholder layout so far; other filter types are simulated but
 * not drawn (setup validation warns about it).
 */
UCLASS(ClassGroup = (Aquaria), meta = (BlueprintSpawnableComponent))
class AQUARIA_API UAquariaFilterComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Filter")
	TObjectPtr<UAquariaFilterModelDefinition> FilterModel;

	/** Whether ComputeLayout draws this model (only canisters so far). */
	static bool HasLayout(const UAquariaFilterModelDefinition* Model);

	/**
	 * Layout for a tank of this geometry; empty without a model or for a model HasLayout rejects.
	 * Pure, so tests can check it.
	 */
	static FAquariaFilterLayout ComputeLayout(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition* Model);

	/**
	 * Checks that the model's canister is wide enough to draw: its pump head takes the intake hose
	 * at its centre and the return hose beside it, a hose's width and a gap away, so a very narrow
	 * canister would draw the return hose outside its head. Appends a message naming the size
	 * needed; returns true if it is wide enough (always for models without a layout).
	 */
	static bool CheckCanisterSize(const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors);

	/** Narrowest canister (cm across: the smaller side of its footprint) whose pump head takes both hoses (see CheckCanisterSize). */
	static double GetMinCanisterAcrossCm();

	/**
	 * Checks that the model's canister fits the stand where ComputeLayout puts it: on the bottom
	 * shelf with its pump head under the top board, inside the back and side panels. Appends a
	 * message per problem naming the stand height or tank size needed; returns true if it fits
	 * (always for models without a layout).
	 */
	static bool CheckFitsStand(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors);

	/**
	 * Checks that the intake and return runs ComputeLayout draws fit the tank: the tank must be
	 * wide enough to keep them apart (the pipes stand a fixed distance from the side glass, so a
	 * narrow tank with thick pipes would draw them through each other), and the water deep enough
	 * to cover the intake strainer (which stands a fixed height above the substrate). Appends a
	 * message per problem; returns true if they fit (always for models without a layout).
	 */
	static bool CheckPipesFit(const FAquariaTankGeometry& Geometry, const UAquariaFilterModelDefinition& Model, TArray<FString>& OutErrors);

	/**
	 * Inside width (cm) the model's pipes ask for (see CheckPipesFit). A simplified build rule: it
	 * takes the intake strainer as level with the return nozzle, the closest they can come at any
	 * water level, so it keeps the runs apart everywhere but can ask for up to about 2 cm more than
	 * a particular water level needs.
	 */
	static double GetMinTankWidthForPipesCm(const UAquariaFilterModelDefinition& Model);

	/** Shallowest water above the substrate (cm) that covers the intake strainer (see CheckPipesFit). */
	static double GetMinWaterDepthForPipesCm(const UAquariaFilterModelDefinition& Model);
};
