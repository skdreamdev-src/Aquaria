#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Effects/AquariaWaterEffects.h"
#include "Settings/AquariaSettings.h"
#include "AquariaTankSounds.generated.h"

struct FAquariaTankState;
class UAquariaSettingsSubsystem;
class UAquariaSynthComponent;

/** One aquarium's sound sources (M26), each where its sound comes from. */
enum class EAquariaTankVoice : uint8
{
	/** The water's wash, and food from the player's hand landing: at the water's centre. */
	Water,
	/** The filter's motor and the water running back from it: at the filter's body. */
	Filter,
	/** The air stone's bubbles: at the stone. */
	Air,
	/** An automatic feeder's drum turning and its food landing: at the drum. */
	Feeder,
	Count
};

/** What an aquarium sounds like now (M26): the levels of its sources' layers, from its state. */
struct AQUARIA_API FAquariaTankSoundLevels
{
	/** The water's wash, 0..1: AquariaTankSounds::StillWater with no flow, louder as the filter moves it. */
	float Water = 0.0f;
	/** A filter motor running (1) or not (0): a filter on its own pump, powered and not failed. */
	float Hum = 0.0f;
	/** How worn the running motor sounds, 0..1 (AquariaTankSounds::RoughBelowCondition). */
	float Roughness = 0.0f;
	/** The water running back, 0..1: the filter's flow as a share of its rated flow. */
	float Trickle = 0.0f;
	/** Bubbles a second from the air pumps that run at the light of now, as worn (AquariaTankSounds::BubblesPerLph); a failed pump pushes none. */
	float BubbleRate = 0.0f;

	bool operator==(const FAquariaTankSoundLevels& Other) const = default;
};

/** Where an aquarium's sources are, in the tank's own frame (cm). A source without its equipment waits silent at the water's centre. */
struct AQUARIA_API FAquariaTankSoundPlaces
{
	FVector Water = FVector::ZeroVector;
	FVector Filter = FVector::ZeroVector;
	FVector Air = FVector::ZeroVector;
	FVector Feeder = FVector::ZeroVector;

	FVector Get(EAquariaTankVoice Voice) const;
};

/**
 * How an aquarium's state sounds (M26). Simplified for the game, not measured: the levels are
 * chosen to be heard and told apart, quietly.
 */
namespace AquariaTankSounds
{
	/** The water's level with nothing moving it: an aquarium is never silent. */
	inline constexpr float StillWater = 0.5f;
	/** A pump sounds worn below this condition, more so until it fails (the wear warning comes at AquariaWear::ServiceSoonCondition). */
	inline constexpr double RoughBelowCondition = 0.5;
	/** Bubbles heard a second per litre of air an hour (a 60 L/h pump: 12 a second): the bubbles seen (M27). */
	inline constexpr double BubblesPerLph = AquariaWaterEffects::BubblesPerLph;
	/** Within this distance an aquarium's sounds play in full... */
	inline constexpr float InnerRadiusCm = 300.0f;
	/** ...and fade to nothing over this much further, so the next aquarium is heard faintly. */
	inline constexpr float FalloffCm = 900.0f;

	AQUARIA_API FAquariaTankSoundLevels ComputeLevels(const FAquariaTankState& State);

	/** Which volume a source follows: the water and the bubbles the ambience's, the filter and the feeder the equipment's. */
	AQUARIA_API EAquariaSoundCategory GetCategory(EAquariaTankVoice Voice);
}

/**
 * One aquarium's sound (M26): a source per EAquariaTankVoice, attached to the tank, made when the
 * tank starts in a game world. The tank actor passes it its levels (ApplyLevels) when its state
 * changes, its places when its equipment is redrawn, and its feedings; the soundscape follows the
 * player's sound settings itself. It is never ticked.
 */
UCLASS(ClassGroup = (Aquaria))
class AQUARIA_API UAquariaTankSoundscape : public USceneComponent
{
	GENERATED_BODY()

public:
	UAquariaTankSoundscape();

	/** Makes the sources (once), places and starts them, and follows the sound settings. Seed varies their noise between aquariums. */
	void StartSounds(uint32 Seed, const FAquariaTankSoundPlaces& Places);
	/** Stops the sources and the settings' updates (the tank stopped). */
	void StopSounds();
	bool IsStarted() const { return bStarted; }

	void PlaceVoices(const FAquariaTankSoundPlaces& Places);
	void ApplyLevels(const FAquariaTankSoundLevels& InLevels);
	const FAquariaTankSoundLevels& GetLevels() const { return Levels; }

	/** Food from the player's hand lands on the water. */
	void PlayHandFeeding();
	/** The feeder turned Count times in a batch of steps (Count above FAquariaSynth::MaxTriggersPerCall sounds as that many). */
	void PlayFeederFeedings(int32 Count);

	/** Sets each source's volume from Settings (AquariaSettings::GetSoundVolume). */
	void ApplySettings(const FAquariaSettings& Settings);

	UAquariaSynthComponent* GetVoice(EAquariaTankVoice Voice) const;

protected:
	/** Stops the sources when the tank leaves play. Not on unregistering: the sources then stop and start again themselves. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleSettingsChanged(const FAquariaSettings& Settings);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAquariaSynthComponent>> Voices;

	FAquariaTankSoundLevels Levels;
	bool bStarted = false;
	TWeakObjectPtr<UAquariaSettingsSubsystem> BoundSettings;
	FDelegateHandle SettingsChangedHandle;
};
