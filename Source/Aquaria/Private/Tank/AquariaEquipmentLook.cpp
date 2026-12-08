#include "Tank/AquariaEquipmentLook.h"

namespace AquariaEquipmentLookImpl
{
	FAquariaPartLook Look(const FLinearColor& Color, float Roughness, float Metallic = 0.0f)
	{
		FAquariaPartLook Result;
		// An albedo: 0..1, whatever a body's colour brightened (a heater's tube) comes to.
		Result.Color = FLinearColor(FMath::Clamp(Color.R, 0.0f, 1.0f), FMath::Clamp(Color.G, 0.0f, 1.0f), FMath::Clamp(Color.B, 0.0f, 1.0f), 1.0f);
		Result.Roughness = Roughness;
		Result.Metallic = Metallic;
		return Result;
	}

	/** A body's moulded plastic. */
	constexpr float BodyRoughness = 0.45f;
	/** Hoses and pipes: glossy, dark green-grey plastic. */
	const FLinearColor HoseColor(0.035f, 0.06f, 0.05f);
	constexpr float HoseRoughness = 0.15f;
	/** Power cables. */
	const FLinearColor CableColor(0.015f, 0.015f, 0.016f);
	constexpr float CableRoughness = 0.55f;
	/** A sponge filter's lift tube: clear plastic, drawn pale and glossy. */
	const FLinearColor ClearTubeColor(0.30f, 0.34f, 0.36f);
	constexpr float ClearTubeRoughness = 0.12f;
	/** A sponge: open foam. */
	constexpr float SpongeRoughness = 0.95f;
	/** A heater's glass tube: the body's colour seen through glossy glass. */
	constexpr float GlassBrightening = 1.4f;
	constexpr float GlassRoughness = 0.06f;
	/** A light bar: satin, anodised metal in the body's colour. */
	constexpr float BarRoughness = 0.35f;
	constexpr float BarMetallic = 0.5f;
	/** An air stone: grey and porous. */
	const FLinearColor StoneColor(0.22f, 0.24f, 0.27f);
	constexpr float StoneRoughness = 0.95f;
	/** An airline: pale silicone. */
	const FLinearColor AirLineColor(0.55f, 0.62f, 0.65f);
	constexpr float AirLineRoughness = 0.25f;
	/** A feeder's clamp. */
	const FLinearColor ClampColor(0.03f, 0.03f, 0.032f);
	constexpr float ClampRoughness = 0.5f;
	constexpr float DrumRoughness = 0.35f;
}

FAquariaPartLook AquariaEquipmentLook::ForFilter(EAquariaFilterType Type, EAquariaFilterPartGroup Group, const FLinearColor& Body)
{
	using namespace AquariaEquipmentLookImpl;

	switch (Group)
	{
	case EAquariaFilterPartGroup::Cable:
		return Look(CableColor, CableRoughness);
	case EAquariaFilterPartGroup::Intake:
	case EAquariaFilterPartGroup::Return:
		switch (Type)
		{
		case EAquariaFilterType::Internal:
			// The intake is the filter's body (its slots), the return its outlet.
			return Look(Body, BodyRoughness);
		case EAquariaFilterType::Sponge:
			return Group == EAquariaFilterPartGroup::Intake ? Look(Body, SpongeRoughness) : Look(ClearTubeColor, ClearTubeRoughness);
		case EAquariaFilterType::HangOnBack:
			// The intake tube dips into the water; the return is the box's waterfall lip.
			return Group == EAquariaFilterPartGroup::Intake ? Look(HoseColor, HoseRoughness) : Look(Body, BodyRoughness);
		default:
			return Look(HoseColor, HoseRoughness);
		}
	default:
		return Look(Body, BodyRoughness);
	}
}

FAquariaPartLook AquariaEquipmentLook::ForHeater(EAquariaHeaterPart Part, const FLinearColor& Body)
{
	using namespace AquariaEquipmentLookImpl;

	switch (Part)
	{
	case EAquariaHeaterPart::Tube:
		return Look(Body * GlassBrightening, GlassRoughness);
	case EAquariaHeaterPart::Cable:
		return Look(CableColor, CableRoughness);
	default:
		return Look(Body, BodyRoughness);
	}
}

FAquariaPartLook AquariaEquipmentLook::ForLightAir(EAquariaLightAirPart Part, const FLinearColor& Body)
{
	using namespace AquariaEquipmentLookImpl;

	switch (Part)
	{
	case EAquariaLightAirPart::LightBar:
		return Look(Body, BarRoughness, BarMetallic);
	case EAquariaLightAirPart::LightArm:
		return Look(ClampColor, ClampRoughness);  // dark plastic, as the feeder's clamp
	case EAquariaLightAirPart::AirStone:
		return Look(StoneColor, StoneRoughness);
	case EAquariaLightAirPart::AirLine:
		return Look(AirLineColor, AirLineRoughness);
	default:
		return Look(Body, BodyRoughness);
	}
}

FAquariaPartLook AquariaEquipmentLook::ForFeeder(EAquariaFeederPart Part, const FLinearColor& Body)
{
	using namespace AquariaEquipmentLookImpl;

	return Part == EAquariaFeederPart::Clamp ? Look(ClampColor, ClampRoughness) : Look(Body, DrumRoughness);
}

TArray<float> AquariaEquipmentLook::ToCustomData(const FAquariaPartLook& Look)
{
	return { Look.Color.R, Look.Color.G, Look.Color.B, Look.Roughness, Look.Metallic };
}
