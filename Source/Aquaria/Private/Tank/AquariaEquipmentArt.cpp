#include "Tank/AquariaEquipmentArt.h"

#include "Tank/AquariaFeederLayout.h"
#include "Tank/AquariaHeaterLayout.h"
#include "Tank/AquariaLightAirLayout.h"

namespace AquariaEquipmentArtImpl
{
	const TCHAR* const Folder = TEXT("/Game/Aquaria/Art/Equipment");

	struct FArtEntry
	{
		const TCHAR* MeshName;
		const TCHAR* PartKey;
		EAquariaEquipmentDrawing Drawing;
	};

	/** In EAquariaPartArt's order, from CanisterBody (None has no entry). */
	const FArtEntry Entries[] = {
		{ TEXT("SM_EQ_CanisterBody"), TEXT("filter.canister.body"), EAquariaEquipmentDrawing::Filter },
		{ TEXT("SM_EQ_CanisterHead"), TEXT("filter.canister.head"), EAquariaEquipmentDrawing::Filter },
		{ TEXT("SM_EQ_Strainer"), TEXT("filter.strainer"), EAquariaEquipmentDrawing::Filter },
		{ TEXT("SM_EQ_InternalBody"), TEXT("filter.internal.body"), EAquariaEquipmentDrawing::Filter },
		{ TEXT("SM_EQ_Sponge"), TEXT("filter.sponge"), EAquariaEquipmentDrawing::Filter },
		{ TEXT("SM_EQ_HangOnBox"), TEXT("filter.hang_on.box"), EAquariaEquipmentDrawing::Filter },
		{ TEXT("SM_EQ_HeaterTube"), TEXT("heater.tube"), EAquariaEquipmentDrawing::Heater },
		{ TEXT("SM_EQ_HeaterHead"), TEXT("heater.head"), EAquariaEquipmentDrawing::Heater },
		{ TEXT("SM_EQ_LightBar"), TEXT("light.bar"), EAquariaEquipmentDrawing::Light },
		{ TEXT("SM_EQ_AirPumpBody"), TEXT("air_pump.body"), EAquariaEquipmentDrawing::AirPump },
		{ TEXT("SM_EQ_AirStone"), TEXT("air_pump.stone"), EAquariaEquipmentDrawing::AirPump },
		{ TEXT("SM_EQ_FeederDrum"), TEXT("feeder.drum"), EAquariaEquipmentDrawing::Feeder },
	};
	static_assert(UE_ARRAY_COUNT(Entries) == AquariaEquipmentArt::ArtCount - 1, "one entry for each art but None");

	const FArtEntry* Find(EAquariaPartArt Art)
	{
		const int32 Index = static_cast<int32>(Art) - 1;
		return Index >= 0 && Index < static_cast<int32>(UE_ARRAY_COUNT(Entries)) ? &Entries[Index] : nullptr;
	}
}

EAquariaPartArt AquariaEquipmentArt::ForHeater(EAquariaHeaterPart Part)
{
	switch (Part)
	{
	case EAquariaHeaterPart::Tube: return EAquariaPartArt::HeaterTube;
	case EAquariaHeaterPart::Head: return EAquariaPartArt::HeaterHead;
	default: return EAquariaPartArt::None;
	}
}

EAquariaPartArt AquariaEquipmentArt::ForLightAir(EAquariaLightAirPart Part)
{
	switch (Part)
	{
	case EAquariaLightAirPart::LightBar: return EAquariaPartArt::LightBar;
	case EAquariaLightAirPart::AirStone: return EAquariaPartArt::AirStone;
	case EAquariaLightAirPart::PumpBody: return EAquariaPartArt::AirPumpBody;
	default: return EAquariaPartArt::None;
	}
}

EAquariaPartArt AquariaEquipmentArt::ForFeeder(EAquariaFeederPart Part)
{
	return Part == EAquariaFeederPart::Drum ? EAquariaPartArt::FeederDrum : EAquariaPartArt::None;
}

EAquariaEquipmentDrawing AquariaEquipmentArt::GetDrawing(EAquariaPartArt Art)
{
	const AquariaEquipmentArtImpl::FArtEntry* Entry = AquariaEquipmentArtImpl::Find(Art);
	return Entry ? Entry->Drawing : EAquariaEquipmentDrawing::Filter;
}

FName AquariaEquipmentArt::GetMeshName(EAquariaPartArt Art)
{
	const AquariaEquipmentArtImpl::FArtEntry* Entry = AquariaEquipmentArtImpl::Find(Art);
	return Entry ? FName(Entry->MeshName) : NAME_None;
}

FSoftObjectPath AquariaEquipmentArt::GetMeshPath(EAquariaPartArt Art)
{
	const AquariaEquipmentArtImpl::FArtEntry* Entry = AquariaEquipmentArtImpl::Find(Art);
	return Entry ? FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), AquariaEquipmentArtImpl::Folder, Entry->MeshName, Entry->MeshName)) : FSoftObjectPath();
}

FString AquariaEquipmentArt::GetPartKey(EAquariaPartArt Art)
{
	const AquariaEquipmentArtImpl::FArtEntry* Entry = AquariaEquipmentArtImpl::Find(Art);
	return Entry ? FString(Entry->PartKey) : FString();
}
