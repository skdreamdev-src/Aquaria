#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaPlantState.h"
#include "AquariaScapeState.h"
#include "AquariaUnlocks.h"
#include "Data/AquariaDataTypes.h"
#include "AquariaScapeItemDefinition.generated.h"

class UStaticMesh;

/** What kind of aquascape item a definition is. Plants root in the substrate; the others are hardscape. */
UENUM(BlueprintType)
enum class EAquariaScapeCategory : uint8
{
	Rock,
	Driftwood,
	Plant,
	Decoration
};

/**
 * The shape an item is measured with (its footprint, the fish's obstacles), and drawn with when it
 * has no art meshes. An art mesh is made inside the shape's 100 cm unit box (Meshes).
 */
UENUM(BlueprintType)
enum class EAquariaScapeShape : uint8
{
	/** A rounded stone: a sphere stretched to the base size. */
	Rounded,
	/** A block or slab. */
	Block,
	/** An upright cylinder (stems, posts). */
	Upright,
	/** A cylinder lying along the item's width (local Y): a branch. */
	Lying,
	/** A cone, point up (bushy plants). */
	Cone
};

/** Where in the tank a plant usually goes, from the front glass back. Advice shown to the player, not a rule. */
UENUM(BlueprintType)
enum class EAquariaPlantZone : uint8
{
	/** Not a plant. */
	None,
	Foreground,
	Midground,
	Background
};

/**
 * One aquascape item the player can place: identity, category, placeholder shape and size,
 * the sizes it may be scaled to, how deep it sits in the substrate and, for plants, how they
 * grow (PlantSpec). Created from Data/scape_items.json by Scripts/Editor/ImportContent.py.
 * Placement rules: AquariaScapePlacement.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaScapeItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable content id, such as "scape.river_stone". Saves refer to it: never change it once players have saves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName ItemId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaDataStatus DataStatus = EAquariaDataStatus::Placeholder;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaScapeCategory Category = EAquariaScapeCategory::Rock;

	/** What the item is and, for plants, how to keep it; shown in the construction panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText Description;

	/** For plants: where they usually go. None for everything else. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaPlantZone PlantZone = EAquariaPlantZone::None;

	/**
	 * What the player must achieve before it can be placed (M20; a placeholder): a reputation reached
	 * and objectives completed. Empty: placeable from the start.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression")
	FAquariaUnlockRule Unlock;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shape")
	EAquariaScapeShape Shape = EAquariaScapeShape::Rounded;

	/** Size at scale 1, cm: X depth, Y width, Z height (for Lying, Y is the length). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shape")
	FVector BaseSizeCm = FVector(10.0, 10.0, 8.0);

	/** Smallest and largest scale the player may give the item. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shape", meta = (ClampMin = "0.1", ClampMax = "10"))
	double MinScale = 0.5;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shape", meta = (ClampMin = "0.1", ClampMax = "10"))
	double MaxScale = 2.0;

	/** Share of the item's height set into the substrate, 0..0.5 (a stone sits in the sand, a carpet on it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shape", meta = (ClampMin = "0", ClampMax = "0.5"))
	double SinkFraction = 0.2;

	/** Colour of the placeholder shape, drawn when the item has no art meshes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shape")
	FLinearColor Color = FLinearColor(0.35f, 0.33f, 0.3f);

	/**
	 * The item's art (M37): variants of one look, made by Scripts/Art/Blender and imported by
	 * Scripts/Editor/ImportArt.py. Each is made inside the 100 cm unit box of Shape, centred, X depth,
	 * Y width, Z up (a Lying item along Z, like the engine's cylinder), and never outside the shape,
	 * so AquariaScapePlacement::GetShapeTransform sizes it as it sizes the shape and the obstacles
	 * measured from the shape still hold. A placed item shows the variant its id picks
	 * (AquariaScapePlacement::GetMeshVariant). Empty: the placeholder shape, in Color.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TArray<TSoftObjectPtr<UStaticMesh>> Meshes;

	/**
	 * Tannins a new item of scale 1 can release into the water, mg (driftwood; 0 for inert items).
	 * An item holds this times the square of its scale when placed; the simulation then releases
	 * them at TanninReleasePerDay, tinting the water (M11).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tannins", meta = (ClampMin = "0"))
	double TanninMg = 0.0;

	/**
	 * Release rate of the item's remaining tannins, per day, 0..1: a first-order rate constant, so
	 * 1 - e^(-rate x days) of what is left leaves in that time (0.03: about 3% a day; 1: 63% a day).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tannins", meta = (ClampMin = "0", ClampMax = "1"))
	double TanninReleasePerDay = 0.0;

	/** For plants: how the plant grows, copied into each planted item's simulation state. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plant", meta = (EditCondition = "Category == EAquariaScapeCategory::Plant", EditConditionHides))
	FAquariaPlantSpec PlantSpec;

	bool IsPlant() const { return Category == EAquariaScapeCategory::Plant; }

	/** PlantSpec for a plant, null for anything else. */
	const FAquariaPlantSpec* FindPlantSpec() const { return IsPlant() ? &PlantSpec : nullptr; }

	/** Rocks, driftwood and decorations: they stand on the substrate and may not overlap each other. */
	bool IsHardscape() const { return !IsPlant(); }

	/**
	 * Gives a newly placed item its tannins: TanninMg times the square of its scale, times
	 * RemainingFraction (1 for a new item; less for one soaked before it went in), and the release rate.
	 */
	void FillTannins(FAquariaScapeItemState& Item, double RemainingFraction = 1.0) const;

	/** Appends a readable message for every invalid value. Returns true if the definition is valid. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/** The aquascape items offered for a tank, in display order. */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaScapeCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaScapeItemDefinition>> Items;

	/** The item with this id, or null. */
	const UAquariaScapeItemDefinition* FindItem(FName ItemId) const;

	/** The plant spec of every plant in the catalog, by item id (what FAquariaSimulation's aquascape functions take). */
	TMap<FName, FAquariaPlantSpec> GetPlantSpecs() const;

	/** The ids of the items that are not plants (their plants, if a save has some, are removed when a tank syncs). */
	TSet<FName> GetNonPlantIds() const;

	/** Every item valid, none missing, no id twice. Appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
