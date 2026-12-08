#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Effects/AquariaWaterEffects.h"
#include "Effects/AquariaWaterMotion.h"
#include "AquariaWaterEffectsComponent.generated.h"

class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UTexture2D;
class UAquariaSettingsSubsystem;
struct FAquariaSettings;

/** Where an aquarium's water effects are, in the tank's own frame (cm). */
struct AQUARIA_API FAquariaWaterEffectsPlaces
{
	/** The water: the specks keep inside it, the bubbles burst at its top and the ripples light its bottom. */
	FBox Water = FBox(FVector::ZeroVector, FVector::ZeroVector);
	/** Where bubbles leave the air stone; none without an air pump. */
	bool bHasStone = false;
	FVector Stone = FVector::ZeroVector;
	/** The stone is in a sponge filter's lift tube (M14): the bubbles rise straight up inside it. */
	bool bStoneInTube = false;
	/** Which way the filter's flow runs along the top, along the tank's length: +1 toward +Y (a filter at the -Y end), -1 toward -Y. */
	double TopFlowDirection = 1.0;

	bool operator==(const FAquariaWaterEffectsPlaces& Other) const = default;
};

/**
 * An aquarium's water effects (M27): specks of suspended matter carried by the filter's flow,
 * bubbles rising from the air stone, and the light's ripples on the bottom. The tank actor gives it
 * the meshes and decal to draw with (SetTargets), its places, and its levels when its state
 * changes (ApplyLevels); the component follows the reduced-motion setting itself.
 *
 * It ticks only while started in a game world with specks or bubbles to move, and not while the
 * game is paused. Each tick moves them on (Advance) in fixed steps and redraws their instances.
 * The ripples and the plants' sway (M38) move in their materials, by the material's time: nothing
 * ticks for them. The sway is the world's, one value for every aquarium in it.
 */
UCLASS(ClassGroup = (Aquaria))
class AQUARIA_API UAquariaWaterEffectsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAquariaWaterEffectsComponent();

	/** How much of CausticsBrightness the ripples show at Caustics 1: the material's Strength. */
	static constexpr float CausticsOpacity = 0.35f;
	/**
	 * The light the ripples' brightest lines add at Strength 1 (M28): the material adds light rather
	 * than tinting what it falls on. Set on screen against the sand a planted light (30 cd) lights,
	 * so at Caustics 1 the brightest lines about double it. Halved in M40 with the sand's albedo
	 * (the sand's art reflects about half the light the placeholder's colour did).
	 */
	static constexpr float CausticsBrightness = 30.0f;
	/** The ripples' pattern repeats every this many cm. */
	static constexpr float CausticsTileCm = 24.0f;
	/** How fast they drift at full surface motion, cm/s. */
	static constexpr float CausticsDriftCmPerS = 1.5f;
	/** The ways the pattern's two copies drift, per tile of drift: the material's (Scripts/Editor/BuildEffects.py, FIRST_WAY and SECOND_WAY). */
	static const FVector2D CausticsFirstWay;
	static const FVector2D CausticsSecondWay;
	/** The ripples' colour: the light's, a little cool. */
	static const FLinearColor CausticsTint;
	static const FLinearColor MoteColor;

	/** The material the ripples are drawn with (Scripts/Editor/BuildEffects.py builds it). Without it, no ripples are drawn. */
	UPROPERTY(EditAnywhere, Category = "Aquaria|Effects")
	TSoftObjectPtr<UMaterialInterface> CausticsMaterial;

	/**
	 * The world's motion values (M38): the plant material (M_AquariaPlant) multiplies its sway by
	 * the collection's SwayParameter, which this sets to GetPlantSway. Scripts/Editor/ImportArt.py
	 * makes both. Without it the plants sway even under reduced motion (a warning says so).
	 */
	UPROPERTY(EditAnywhere, Category = "Aquaria|Effects")
	TSoftObjectPtr<UMaterialParameterCollection> MotionCollection;
	static const FName SwayParameter;

	/** The tank's components it draws with: set once, before StartEffects. */
	void SetTargets(UInstancedStaticMeshComponent* InMotes, UInstancedStaticMeshComponent* InBubbles, UDecalComponent* InCaustics);

	/** Starts the effects at Places with Levels, and follows the reduced-motion setting. Seed varies their randomness between aquariums. */
	void StartEffects(uint32 Seed, const FAquariaWaterEffectsPlaces& Places, const FAquariaWaterEffectLevels& InLevels);
	/** Clears the effects and stops ticking (the tank stopped). */
	void StopEffects();
	bool IsStarted() const { return bStarted; }

	/** Moves the effects (the tank's equipment or shape changed) and sets their levels: the specks in a new water start afresh, a running stream fills its new column at the new rate. */
	void PlaceEffects(const FAquariaWaterEffectsPlaces& Places, const FAquariaWaterEffectLevels& InLevels);
	void ApplyLevels(const FAquariaWaterEffectLevels& InLevels);
	const FAquariaWaterEffectLevels& GetLevels() const { return Levels; }
	const FAquariaWaterEffectsPlaces& GetPlaces() const { return Places; }

	/**
	 * The reduced-motion setting stills the ripples and the plants (M38); the specks and bubbles
	 * still move, as they show the flow and the air.
	 */
	void ApplySettings(const FAquariaSettings& Settings);
	bool IsMotionReduced() const { return bReducedMotion; }
	/** How much the plants sway: 0 under reduced motion, else 1 (MotionCollection's Sway, for the whole world). */
	float GetPlantSway() const { return bReducedMotion ? 0.0f : 1.0f; }

	/** Moves the specks and bubbles on by Seconds (at most AquariaWaterMotion::MaxAdvanceSeconds) and redraws them, between their last two steps: what each tick does. */
	void Advance(double Seconds);

	const FAquariaMoteField& GetMotes() const { return Motes; }
	const FAquariaBubbleStream& GetBubbles() const { return Bubbles; }
	UMaterialInstanceDynamic* GetCausticsInstance() const { return CausticsInstance; }
	UTexture2D* GetCausticsPattern() const { return CausticsPattern; }
	/** The ripples' material parameters now: their opacity and their drift (tiles a second). */
	float GetCausticsStrength() const;
	float GetCausticsSpeed() const;
	/**
	 * How far each copy of the pattern has drifted at world time Time, in tiles (X and Y the first
	 * copy's, Z and W the second's), as the material works it out: Time x the Speed set x the copy's
	 * way + the Offset set. The material's time is the world's, so a new speed alone would jump the
	 * pattern by Time x the change; the Offset is moved so the drift carries on from where it was.
	 */
	FVector4 GetCausticsDrift(double Time) const;
	const FVector4& GetCausticsOffset() const { return CausticsOffset; }

	// UActorComponent
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void DrawMotes();
	void DrawBubbles();
	void PlaceCaustics();
	void UpdateCaustics();
	void UpdateTicking();
	void UpdatePlantSway();
	void HandleSettingsChanged(const FAquariaSettings& Settings);

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> MotesMesh;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> BubblesMesh;
	UPROPERTY(Transient)
	TObjectPtr<UDecalComponent> CausticsDecal;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CausticsInstance;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CausticsPattern;
	/**
	 * MotionCollection, held while the component lives: the world's values of a collection that is
	 * unloaded are dropped, and one loaded again starts at its defaults (the plants would sway under
	 * reduced motion). A packaged game unloads it once no plant material holds it.
	 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> LoadedMotionCollection;

	FAquariaMoteField Motes;
	FAquariaBubbleStream Bubbles;
	FAquariaWaterEffectLevels Levels;
	FAquariaWaterEffectsPlaces Places;
	uint32 Seed = 1;
	bool bStarted = false;
	bool bReducedMotion = false;
	bool bWarnedNoMaterial = false;
	bool bWarnedNoMotion = false;
	/** The Speed and Offset parameters last set. */
	float SetSpeed = 0.0f;
	FVector4 CausticsOffset = FVector4(0.0, 0.0, 0.0, 0.0);
	TArray<FTransform> Scratch;
	/** What each mesh's instances were last drawn at: their previous transforms. */
	TArray<FTransform> DrawnMotes;
	TArray<FTransform> DrawnBubbles;
	TWeakObjectPtr<UAquariaSettingsSubsystem> BoundSettings;
	FDelegateHandle SettingsChangedHandle;
};
