#include "AquariaFiltration.h"
#include "AquariaEquipmentState.h"
#include "AquariaFilterState.h"
#include "AquariaSimTuning.h"

double FAquariaFiltration::ComputeEffectiveFlowLph(const FAquariaFilterState& Filter, const FAquariaSimTuning& Tuning)
{
	return ComputeEffectiveFlowLph(Filter, Tuning, Filter.DrivingAirLph);
}

double FAquariaFiltration::GetDrivenFlowLph(const FAquariaFilterState& Filter)
{
	return GetDrivenFlowLph(Filter, Filter.DrivingAirLph);
}

double FAquariaFiltration::GetDrivenFlowLph(const FAquariaFilterState& Filter, double AirLph)
{
	const double Nominal = FMath::IsFinite(Filter.NominalFlowLph) ? FMath::Max(Filter.NominalFlowLph, 0.0) : 0.0;
	if (!Filter.IsAirDriven())
	{
		return Nominal;
	}
	const double Air = FMath::IsFinite(AirLph) ? FMath::Max(AirLph, 0.0) : 0.0;
	const double Lifted = Filter.AirLiftWaterPerAir * Air;
	return FMath::IsFinite(Lifted) ? FMath::Min(Nominal, Lifted) : 0.0;
}

double FAquariaFiltration::ComputeEffectiveFlowLph(const FAquariaFilterState& Filter, const FAquariaSimTuning& Tuning, double AirLph)
{
	if (!Filter.bPowered)
	{
		return 0.0;
	}
	const double Nominal = GetDrivenFlowLph(Filter, AirLph);
	const double PumpFactor = AquariaWear::GetWornPumpFactor(Filter.PumpCondition);
	const double Load = GetMechanicalLoadFraction(Filter);
	const double CloggingPenalty = FMath::Clamp(Tuning.MaxCloggingFlowLoss, 0.0, 1.0) * FMath::Pow(Load, FMath::Max(Tuning.CloggingFlowExponent, UE_SMALL_NUMBER));
	const double ResistanceFactor = FMath::Clamp(Filter.MediaResistanceFactor, 0.0, 1.0);
	const double Flow = Nominal * PumpFactor * (1.0 - CloggingPenalty) * ResistanceFactor;
	return FMath::IsFinite(Flow) ? FMath::Max(Flow, 0.0) : 0.0;
}

double FAquariaFiltration::GetMechanicalLoadFraction(const FAquariaFilterState& Filter)
{
	double Debris = 0.0;
	double Capacity = 0.0;
	for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
	{
		if (Slot.Process == EAquariaFilterProcess::Mechanical && Slot.DebrisCapacityMg > 0.0)
		{
			Debris += Slot.GetDebrisMg();
			Capacity += Slot.DebrisCapacityMg;
		}
	}
	return Capacity > 0.0 ? FMath::Clamp(Debris / Capacity, 0.0, 1.0) : 0.0;
}

double FAquariaFiltration::GetBioCapacityMgNPerDay(const FAquariaFilterState& Filter)
{
	double Capacity = 0.0;
	for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
	{
		Capacity += FMath::Max(Slot.BioCapacityMgNPerDay, 0.0);
	}
	return Capacity;
}

double FAquariaFiltration::GetBiologicalMaturity(const FAquariaFilterState& Filter)
{
	double Aob = 0.0;
	double Nob = 0.0;
	GetBacterialMaturity(Filter, Aob, Nob);
	return FMath::Min(Aob, Nob);
}

void FAquariaFiltration::GetBacterialMaturity(const FAquariaFilterState& Filter, double& OutAob, double& OutNob)
{
	double Capacity = 0.0;
	double Aob = 0.0;
	double Nob = 0.0;
	for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
	{
		const double SlotCapacity = FMath::Max(Slot.BioCapacityMgNPerDay, 0.0);
		Capacity += SlotCapacity;
		Aob += SlotCapacity * Slot.AobMaturity;
		Nob += SlotCapacity * Slot.NobMaturity;
	}
	OutAob = Capacity > 0.0 ? FMath::Clamp(Aob / Capacity, 0.0, 1.0) : 0.0;
	OutNob = Capacity > 0.0 ? FMath::Clamp(Nob / Capacity, 0.0, 1.0) : 0.0;
}

double FAquariaFiltration::TemperatureFactor(double TemperatureC, const FAquariaSimTuning& Tuning)
{
	if (!FMath::IsFinite(TemperatureC))
	{
		return 0.0;
	}
	const double Factor = FMath::Pow(Tuning.NitrificationTemperatureCoefficient, TemperatureC - Tuning.NitrificationReferenceTemperatureC);
	return FMath::Clamp(Factor, 0.05, 1.6);
}

double FAquariaFiltration::PhFactor(double Ph, const FAquariaSimTuning& Tuning)
{
	if (!FMath::IsFinite(Ph))
	{
		return 0.0;
	}
	if (Ph >= Tuning.NitrificationOptimalPhMin)
	{
		return 1.0;
	}
	if (Ph <= Tuning.NitrificationStoppedPh)
	{
		return 0.0;
	}
	if (Ph <= Tuning.NitrificationInhibitedPh)
	{
		// Below the inhibited pH the bacteria slow on to a stop.
		const double Span = Tuning.NitrificationInhibitedPh - Tuning.NitrificationStoppedPh;
		return Span > 0.0 ? Tuning.NitrificationLowPhFactor * (Ph - Tuning.NitrificationStoppedPh) / Span : 0.0;
	}
	const double Alpha = (Ph - Tuning.NitrificationInhibitedPh) / (Tuning.NitrificationOptimalPhMin - Tuning.NitrificationInhibitedPh);
	return FMath::Lerp(Tuning.NitrificationLowPhFactor, 1.0, Alpha);
}

double FAquariaFiltration::Saturation(double Concentration, double HalfSaturation)
{
	const double C = FMath::Max(Concentration, 0.0);
	const double K = FMath::Max(HalfSaturation, UE_SMALL_NUMBER);
	return C / (C + K);
}
