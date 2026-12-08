#pragma once

#include "CoreMinimal.h"
#include "Data/AquariaDataTypes.h"
#include "Tank/AquariaFeederLayout.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"

/**
 * How one drawn part of a piece of equipment looks (M40): its colour and its finish. The parts are
 * still cylinders between the layouts' points; M_AquariaEquipment draws each in its own look, from
 * the instance's custom data (AquariaEquipmentLook::ToCustomData).
 */
struct AQUARIA_API FAquariaPartLook
{
	/** Linear base colour. */
	FLinearColor Color = FLinearColor::Black;
	float Roughness = 0.5f;
	float Metallic = 0.0f;

	bool operator==(const FAquariaPartLook& Other) const
	{
		return Color == Other.Color && Roughness == Other.Roughness && Metallic == Other.Metallic;
	}
};

/**
 * Each part's look. A model's body takes its BodyColor (the data's); the rest are the same for
 * every model of a kind: hoses and pipes in glossy, dark green-grey plastic, cables in black, an
 * airline in pale silicone, an air stone grey and porous, a heater's tube glossy as glass and its
 * head matte, a light bar in satin metal. Art choices, kept dark and quiet: the equipment should
 * sit back from the aquarium.
 */
namespace AquariaEquipmentLook
{
	/** The custom data an instance carries: R, G, B (linear), roughness, metallic. */
	inline constexpr int32 CustomDataCount = 5;
	inline constexpr int32 CustomDataRoughness = 3;
	inline constexpr int32 CustomDataMetallic = 4;

	AQUARIA_API FAquariaPartLook ForFilter(EAquariaFilterType Type, EAquariaFilterPartGroup Group, const FLinearColor& Body);
	AQUARIA_API FAquariaPartLook ForHeater(EAquariaHeaterPart Part, const FLinearColor& Body);
	AQUARIA_API FAquariaPartLook ForLightAir(EAquariaLightAirPart Part, const FLinearColor& Body);
	AQUARIA_API FAquariaPartLook ForFeeder(EAquariaFeederPart Part, const FLinearColor& Body);

	/** The look as an instance's custom data (CustomDataCount floats). */
	AQUARIA_API TArray<float> ToCustomData(const FAquariaPartLook& Look);
}
