#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

enum class EAquariaHeaterPart : uint8;
enum class EAquariaLightAirPart : uint8;
enum class EAquariaFeederPart : uint8;

/**
 * The modelled mesh that draws one part of a piece of equipment (M41) in place of the cylinder its
 * layout places; None for a part that stays a cylinder (a hose, a pipe, a cable, an airline, the
 * feeder's clamp). Each mesh lies inside the engine cylinder it replaces
 * (Scripts/Art/Blender/MakeEquipment.py), so the layout's transform (ToCylinderTransform) sizes it
 * as it sized the cylinder: the swim obstacles, the fit checks and the saves do not change.
 */
enum class EAquariaPartArt : uint8
{
	None,
	CanisterBody,
	CanisterHead,
	/** A canister's or a hang-on-back's intake strainer. */
	Strainer,
	InternalBody,
	Sponge,
	HangOnBox,
	HeaterTube,
	HeaterHead,
	LightBar,
	AirPumpBody,
	AirStone,
	FeederDrum,
	Count
};

/** Which piece of equipment's drawing a part belongs to: drawing it again replaces all its parts. */
enum class EAquariaEquipmentDrawing : uint8
{
	Filter,
	Heater,
	Light,
	AirPump,
	Feeder,
	Count
};

namespace AquariaEquipmentArt
{
	inline constexpr int32 ArtCount = static_cast<int32>(EAquariaPartArt::Count);
	inline constexpr int32 DrawingCount = static_cast<int32>(EAquariaEquipmentDrawing::Count);

	AQUARIA_API EAquariaPartArt ForHeater(EAquariaHeaterPart Part);
	AQUARIA_API EAquariaPartArt ForLightAir(EAquariaLightAirPart Part);
	AQUARIA_API EAquariaPartArt ForFeeder(EAquariaFeederPart Part);

	/** The drawing an art belongs to (Filter for None: it has none). */
	AQUARIA_API EAquariaEquipmentDrawing GetDrawing(EAquariaPartArt Art);
	/** The mesh's asset name (SM_EQ_...); NAME_None for None. */
	AQUARIA_API FName GetMeshName(EAquariaPartArt Art);
	/** Where Scripts/Editor/ImportArt.py puts the mesh: /Game/Aquaria/Art/Equipment/<name>.<name>. Empty for None. */
	AQUARIA_API FSoftObjectPath GetMeshPath(EAquariaPartArt Art);
	/** The part its export record names (MakeEquipment.py's MESHES), such as "heater.tube"; empty for None. */
	AQUARIA_API FString GetPartKey(EAquariaPartArt Art);
}
