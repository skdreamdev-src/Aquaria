#include "AquariaCycling.h"

#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"

namespace AquariaCyclingImpl
{
	double Finite(double Value)
	{
		return FMath::IsFinite(Value) ? Value : 0.0;
	}

	/** Bacteria this little short of the need still count (maturities that round). */
	constexpr double Tolerance = 1e-9;

	bool HasGrownTo(double GroupMgNPerDay, double NeededMgNPerDay)
	{
		return NeededMgNPerDay > 0.0 && GroupMgNPerDay >= NeededMgNPerDay * (1.0 - Tolerance);
	}
}

bool FAquariaCycleStatus::HasAmmoniaBacteria() const
{
	return AquariaCyclingImpl::HasGrownTo(AmmoniaBacteriaMgNPerDay, NeededMgNPerDay);
}

bool FAquariaCycleStatus::HasNitriteBacteria() const
{
	return AquariaCyclingImpl::HasGrownTo(NitriteBacteriaMgNPerDay, NeededMgNPerDay);
}

double FAquariaCycleStatus::GetProgress() const
{
	if (Stage == EAquariaCycleStage::NoMedia || !(NeededMgNPerDay > 0.0))
	{
		return 0.0;
	}
	return HasGrown() ? 1.0 : FMath::Clamp(FMath::Min(AmmoniaBacteriaMgNPerDay, NitriteBacteriaMgNPerDay) / NeededMgNPerDay, 0.0, 1.0);
}

double FAquariaCycleStatus::GetRoomForWasteMgNPerDay() const
{
	return FMath::Max(0.0, ComfortableWasteMgNPerDay - FishWasteMgNPerDay);
}

FAquariaCycleStatus AquariaCycling::Assess(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance)
{
	using namespace AquariaCyclingImpl;
	FAquariaCycleStatus Status;
	double AmmoniaFlowing = 0.0;
	double NitriteFlowing = 0.0;
	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		// As the simulator: bacteria convert only what flows past them.
		const bool bFlowing = Filter.bPowered && Filter.CurrentFlowLph > 0.0;
		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			const double Capacity = FMath::Max(Finite(Slot.BioCapacityMgNPerDay), 0.0);
			const double Aob = Capacity * FMath::Clamp(Finite(Slot.AobMaturity), 0.0, 1.0);
			const double Nob = Capacity * FMath::Clamp(Finite(Slot.NobMaturity), 0.0, 1.0);
			Status.CapacityMgNPerDay += Capacity;
			Status.AmmoniaBacteriaMgNPerDay += Aob;
			Status.NitriteBacteriaMgNPerDay += Nob;
			Status.bFiltering |= bFlowing && Capacity > 0.0;
			if (bFlowing)
			{
				AmmoniaFlowing += Aob;
				NitriteFlowing += Nob;
			}
		}
	}
	Status.FishWasteMgNPerDay = GetFishWasteMgNPerDay(Tank, Tuning);
	if (!(Status.CapacityMgNPerDay > 0.0))
	{
		return Status;
	}
	// At a steady load the bacteria convert bacteria x environment x oxygen x C / (C + K) (the
	// simulator's nitrification), so the waste that holds a reading at Caution is that rate at the
	// Caution concentration, as nitrogen.
	const FAquariaWaterState& Water = Tank.Water;
	const double Environment = FAquariaFiltration::TemperatureFactor(Water.TemperatureC, Tuning) * FAquariaFiltration::PhFactor(Water.Ph, Tuning)
		* FAquariaFiltration::Saturation(Water.GetDissolvedOxygenMgPerL(), Tuning.OxygenHalfSaturationMgPerL);
	const double AmmoniaAtCaution = FAquariaFiltration::Saturation(Guidance.AmmoniaCautionMgPerL / AquariaUnits::NitrogenToAmmoniaNH3, Tuning.AmmoniaHalfSaturationMgNPerL);
	const double NitriteAtCaution = FAquariaFiltration::Saturation(Guidance.NitriteCautionMgPerL / AquariaUnits::NitrogenToNitriteNO2, Tuning.NitriteHalfSaturationMgNPerL);
	Status.ComfortableWasteMgNPerDay = FMath::Max(0.0, Finite(Environment * FMath::Min(AmmoniaFlowing * AmmoniaAtCaution, NitriteFlowing * NitriteAtCaution)));

	// The target, or what the media hold when less. With fish in, what takes their waste at the
	// Caution reading is enough: the bacteria settle to the waste they get, so a tank stocked lightly
	// keeps fewer than the target and is still cycled for its fish.
	double Needed = FMath::Min(Finite(Tuning.CycledBacteriaMgNPerDay), Finite(Tuning.CycledMaturity) * Status.CapacityMgNPerDay);
	if (Status.FishWasteMgNPerDay > 0.0 && NitriteAtCaution > 0.0)
	{
		Needed = FMath::Min(Needed, Finite(Status.FishWasteMgNPerDay / NitriteAtCaution));
	}
	Status.NeededMgNPerDay = FMath::Max(0.0, Needed);

	// Media that host nothing yet still need some bacteria (NeededMgNPerDay > 0 whenever there is capacity).
	if (!Status.HasAmmoniaBacteria())
	{
		Status.Stage = EAquariaCycleStage::Ammonia;
	}
	else if (!Status.HasNitriteBacteria())
	{
		Status.Stage = EAquariaCycleStage::Nitrite;
	}
	else
	{
		using G = FAquariaWaterGuidance;
		const bool bAmmoniaSafe = G::RateAbove(G::GetAmmoniaMgPerL(Water), Guidance.AmmoniaCautionMgPerL, Guidance.AmmoniaDangerMgPerL) == EAquariaWaterBand::Safe;
		const bool bNitriteSafe = G::RateAbove(G::GetNitriteMgPerL(Water), Guidance.NitriteCautionMgPerL, Guidance.NitriteDangerMgPerL) == EAquariaWaterBand::Safe;
		Status.Stage = bAmmoniaSafe && bNitriteSafe ? EAquariaCycleStage::Cycled : EAquariaCycleStage::CatchingUp;
	}
	return Status;
}

double AquariaCycling::GetFishWasteMgNPerDay(double BodyMassG, const FAquariaSimTuning& Tuning)
{
	if (!FMath::IsFinite(BodyMassG) || BodyMassG <= 0.0)
	{
		return 0.0;
	}
	const double EatenMgN = Tuning.DailyRationFractionOfBodyMass * BodyMassG * AquariaUnits::MilligramsPerGram * Tuning.FoodNitrogenFraction;
	const double Waste = EatenMgN * (1.0 - Tuning.AssimilatedNitrogenFraction) + Tuning.BasalExcretionMgNPerGramPerDay * BodyMassG;
	return FMath::IsFinite(Waste) ? FMath::Max(Waste, 0.0) : 0.0;
}

double AquariaCycling::GetFishWasteMgNPerDay(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning)
{
	double Waste = 0.0;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		Waste += GetFishWasteMgNPerDay(Fish.BodyMassG, Tuning);
	}
	return Waste;
}

int32 AquariaCycling::GetRoomForFish(const FAquariaCycleStatus& Status, double BodyMassG, const FAquariaSimTuning& Tuning)
{
	const double Each = GetFishWasteMgNPerDay(BodyMassG, Tuning);
	if (!(Each > 0.0))
	{
		return 0;
	}
	const double Room = Status.GetRoomForWasteMgNPerDay() / Each;
	return FMath::IsFinite(Room) ? static_cast<int32>(FMath::Clamp(FMath::FloorToDouble(Room), 0.0, static_cast<double>(TNumericLimits<int32>::Max()))) : 0;
}
