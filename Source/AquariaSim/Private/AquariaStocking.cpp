#include "AquariaStocking.h"

#include "AquariaSimTuning.h"
#include "AquariaTankState.h"

double AquariaStocking::GetAdultLengthCm(const FAquariaTankState& Tank)
{
	double LengthCm = 0.0;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		const FAquariaTankSpecies* Species = Tank.FindSpecies(Fish.SpeciesId);
		if (Species && FMath::IsFinite(Species->AdultLengthCm) && Species->AdultLengthCm > 0.0)
		{
			LengthCm += Species->AdultLengthCm;
		}
	}
	return LengthCm;
}

double AquariaStocking::GetCapacityCm(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	const double VolumeL = Tank.Water.VolumeL;
	const double PerL = Tuning.StockingCapacityCmPerL;
	return FMath::IsFinite(VolumeL) && VolumeL > 0.0 && FMath::IsFinite(PerL) && PerL > 0.0 ? VolumeL * PerL : 0.0;
}

double AquariaStocking::GetLoad(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, double ExtraCm)
{
	const double CapacityCm = GetCapacityCm(Tank, Tuning);
	const double LengthCm = GetAdultLengthCm(Tank) + (FMath::IsFinite(ExtraCm) ? FMath::Max(ExtraCm, 0.0) : 0.0);
	return CapacityCm > 0.0 ? LengthCm / CapacityCm : 0.0;
}

EAquariaWaterBand AquariaStocking::GetBand(double Load)
{
	if (!FMath::IsFinite(Load))
	{
		return EAquariaWaterBand::Unknown;
	}
	return Load <= ComfortableLoad ? EAquariaWaterBand::Safe : Load <= 1.0 ? EAquariaWaterBand::Caution : EAquariaWaterBand::Danger;
}

int32 AquariaStocking::GetRoomForFish(const FAquariaTankState& Tank)
{
	return FMath::Max(0, AquariaFishLimits::MaxFishPerTank - Tank.Fish.Num() - Tank.DeadFish.Num());
}

bool AquariaStocking::CanRehome(const FAquariaFishState& Fish, const FAquariaSimTuning& Tuning)
{
	return FMath::IsFinite(Fish.Health) && Fish.Health >= Tuning.FishRehomeMinHealth;
}
