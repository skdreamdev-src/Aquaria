#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AquariaSpeciesSpec.h"
#include "AquariaUnlocks.h"
#include "Data/AquariaDataTypes.h"
#include "Fish/AquariaFishSchoolSim.h"
#include "AquariaSpeciesDefinition.generated.h"

class UStaticMesh;

/**
 * One fish species: identity, care requirements, simulation inputs, movement style and
 * placeholder visuals. Generic code reads these values; no species is special-cased in code.
 * Created from Data/species.json by Scripts/Editor/ImportContent.py.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaSpeciesDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable id used by saves and simulation state, e.g. "species.neon_tetra". Never rename once shipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName SpeciesId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText CommonName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText ScientificName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	EAquariaDataStatus DataStatus = EAquariaDataStatus::Placeholder;

	/** Where the values come from and how far they have been checked. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = "true"))
	FText SourceNotes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care")
	EAquariaWaterType WaterType = EAquariaWaterType::Freshwater;

	/** Typical adult total length, cm. Also the length of the placeholder fish. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care", meta = (ClampMin = "0.5", ClampMax = "60"))
	double AdultLengthCm = 4.0;

	/** Simulation inputs: adult body mass and tolerated water ranges. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care")
	FAquariaSpeciesSimSpec Sim;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care")
	EAquariaDiet Diet = EAquariaDiet::Omnivore;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care")
	EAquariaTemperament Temperament = EAquariaTemperament::Peaceful;

	/** Smallest group the species should be kept in (1 = can be kept singly; at most FAquariaTankSpecies::MaxSocialGroupMinimum). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care", meta = (ClampMin = "1", ClampMax = "100"))
	int32 SocialGroupMinimum = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care")
	EAquariaCareDifficulty CareDifficulty = EAquariaCareDifficulty::Beginner;

	/** Natural habitat, shown to the player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care", meta = (MultiLine = "true"))
	FText Habitat;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Care", meta = (MultiLine = "true"))
	FText CareNotes;

	/**
	 * What the player must achieve before it is offered (the encyclopedia shows it either way) (M20; a placeholder): a reputation reached
	 * and objectives completed. Empty: offered from the start.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression")
	FAquariaUnlockRule Unlock;

	/** What one fish costs, whole coins (M21; a placeholder): paid when the player buys it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 PriceCoins = 0;

	/** Usual swimming speed, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.1"))
	double CruiseSpeedCmPerSec = 6.0;

	/** Burst speed (feeding), cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.1"))
	double MaxSpeedCmPerSec = 15.0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "10"))
	double TurnRateDegPerSec = 180.0;

	/** 0 = solitary, 1 = tight school with its own species. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0", ClampMax = "1"))
	double SchoolingWeight = 0.0;

	/**
	 * Preferred height band, as fractions of the swimmable height (0 = on the substrate,
	 * 1 = just below the surface). The swimming-zone label is derived from it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0", ClampMax = "1"))
	double SwimHeightMinFraction = 0.3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0", ClampMax = "1"))
	double SwimHeightMaxFraction = 0.8;

	/** How far a fish roams when it picks its next destination, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "1"))
	double WanderRadiusCm = 30.0;

	/** Chance (0..1) to pause, hovering or resting, after reaching a destination. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0", ClampMax = "1"))
	double HoverTendency = 0.0;

	/** Picks food up from the substrate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	bool bFeedsFromSubstrate = false;

	/** Tail beats per second at cruise speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation", meta = (ClampMin = "0", ClampMax = "20"))
	double TailBeatHz = 3.0;

	/** Tail swing amplitude, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation", meta = (ClampMin = "0", ClampMax = "45"))
	double TailSwingDeg = 20.0;

	/** The placeholder's body colour (a species without a Mesh). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor BodyColor = FLinearColor(0.6f, 0.6f, 0.6f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FLinearColor FinColor = FLinearColor(0.8f, 0.8f, 0.8f);

	/** Body height as a fraction of body length (placeholder shape). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "0.05", ClampMax = "0.6"))
	double BodyHeightRatio = 0.25;

	/** Body width as a fraction of body length (placeholder shape). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "0.05", ClampMax = "0.6"))
	double BodyWidthRatio = 0.15;

	/**
	 * The fish's art (M39): one mesh, made for a fish AquariaFishBodyPlan::ArtMeshLengthCm long
	 * within the placeholder's bounds (so the swim's clearances hold), drawn with M_AquariaFish.
	 * None, or a mesh that does not load: the placeholder sphere and cone in BodyColor and FinColor.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<UStaticMesh> Mesh;

	/** Appends a readable message for every invalid value. Returns true if the species is valid. */
	bool Validate(TArray<FString>& OutErrors) const;

	/**
	 * As Validate(OutErrors), and also appends warnings: values that are allowed but unusual
	 * enough to be worth a second look (e.g. a body mass that does not fit the length).
	 */
	bool Validate(TArray<FString>& OutErrors, TArray<FString>& OutWarnings) const;

	/**
	 * Fulton's condition factor K = 100 x mass (g) / length (cm)^3: how heavy the fish is for its
	 * length. Most fish are about 0.5..3; eel-like ones lower, very deep-bodied ones higher.
	 */
	double GetConditionFactor() const;

	/** Movement and body parameters for the fish school. */
	FAquariaSwimProfile MakeSwimProfile() const;

	/**
	 * What the simulation needs to judge this species' fish against their water and tankmates
	 * (FAquariaFishHealth): ranges, group size, length and aggression.
	 */
	FAquariaTankSpecies MakeTankSpecies() const;

	/**
	 * The simulation's aggression for a temperament (simplified gameplay values): peaceful 0,
	 * semi-aggressive 0.5, aggressive 1.
	 */
	static double GetAggression(EAquariaTemperament InTemperament);

	/** Swimming zone for display ("Bottom", "Middle", ...), derived from the height band. */
	FText GetSwimmingZoneLabel() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/**
 * Every species the game knows (M20), in the encyclopedia's order: the encyclopedia lists them,
 * locked or not. Created from Data/species.json by Scripts/Editor/ImportContent.py.
 */
UCLASS(BlueprintType)
class AQUARIA_API UAquariaSpeciesCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UAquariaSpeciesDefinition>> Species;

	/** The species with this id, or null. */
	const UAquariaSpeciesDefinition* FindSpecies(FName SpeciesId) const;

	/** The catalog's species, in catalog order (missing entries skipped). */
	TArray<const UAquariaSpeciesDefinition*> GetSpecies() const;

	/** Every species valid, none missing, no id twice. Appends one message per problem. */
	bool Validate(TArray<FString>& OutErrors) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
