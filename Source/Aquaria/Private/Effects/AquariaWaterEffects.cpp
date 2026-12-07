#include "Effects/AquariaWaterEffects.h"

#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"

namespace AquariaWaterEffectsImpl
{
	double Share(double Value, double IfNotANumber)
	{
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0, 1.0) : IfNotANumber;
	}
}

double AquariaWaterEffects::GetFlowShare(const FAquariaTankState& State)
{
	double FlowShare = 0.0;
	for (const FAquariaFilterState& Filter : State.Filters)
	{
		const bool bOwnPump = !Filter.IsAirDriven();
		const bool bStopped = !Filter.bPowered || (bOwnPump && Filter.HasPumpFailed());
		if (!bStopped && Filter.NominalFlowLph > 0.0 && FMath::IsFinite(Filter.CurrentFlowLph))
		{
			FlowShare = FMath::Max(FlowShare, FMath::Clamp(Filter.CurrentFlowLph / Filter.NominalFlowLph, 0.0, 1.0));
		}
	}
	return FlowShare;
}

double AquariaWaterEffects::GetAirflowLphNow(const FAquariaTankState& State)
{
	const double LightLevel = FAquariaTankSimulator::GetLightLevel(State);
	double AirLph = 0.0;
	for (const FAquariaAirPumpState& Pump : State.AirPumps)
	{
		if (Pump.RunsAtLightLevel(LightLevel))
		{
			AirLph += Pump.GetEffectiveAirflowLph();
		}
	}
	return AirLph;
}

double AquariaWaterEffects::GetBubbleRate(double AirflowLph)
{
	return FMath::IsFinite(AirflowLph) ? FMath::Clamp(AirflowLph * BubblesPerLph, 0.0, MaxBubbleRate) : 0.0;
}

FAquariaWaterEffectLevels AquariaWaterEffects::ComputeEffects(const FAquariaTankState& State, const FAquariaSimTuning& Tuning)
{
	using namespace AquariaWaterEffectsImpl;
	FAquariaWaterEffectLevels Levels;
	const double Flow = GetFlowShare(State);
	const double Bubbles = GetBubbleRate(GetAirflowLphNow(State));
	// Water that is not a number reads as clear and a light level that is not one as dark: the
	// step guards the state, this guards the drawing.
	const double ParticleClarity = Share(FAquariaTankSimulator::GetParticleClarityPercent(State.Water, Tuning) / 100.0, 1.0);
	const double Clarity = Share(FAquariaTankSimulator::GetClarityPercent(State.Water, Tuning) / 100.0, 1.0);
	const double Litres = FMath::IsFinite(State.Water.VolumeL) ? FMath::Max(State.Water.VolumeL, 0.0) : 0.0;
	const double PerLitre = FMath::Lerp(CloudyMotesPerLitre, ClearMotesPerLitre, ParticleClarity);
	Levels.Motes = static_cast<int32>(FMath::Clamp(FMath::RoundToDouble(Litres * PerLitre), 0.0, static_cast<double>(MaxMotes)));
	Levels.Circulation = static_cast<float>(Flow);
	Levels.BubbleRate = static_cast<float>(Bubbles);
	Levels.Caustics = static_cast<float>(Share(FAquariaTankSimulator::GetLightLevel(State), 0.0) * Clarity);
	Levels.SurfaceMotion = static_cast<float>(StillSurface + (1.0 - StillSurface) * FMath::Max(Flow, FMath::Min(Bubbles / BubblesForFullStir, 1.0)));
	return Levels;
}
