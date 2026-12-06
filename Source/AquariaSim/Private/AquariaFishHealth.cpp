#include "AquariaFishHealth.h"

#include "AquariaSimTuning.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Misc/Crc.h"

namespace AquariaFishHealthImpl
{
	/** 0 at Start, rising linearly to 1 at Full (Full > Start); not-a-number gives 0. */
	double RampUp(double Value, double Start, double Full)
	{
		if (!FMath::IsFinite(Value) || !(Full > Start))
		{
			return 0.0;
		}
		return FMath::Clamp((Value - Start) / (Full - Start), 0.0, 1.0);
	}

	/** 0 at Start, rising linearly to 1 as Value falls to Full (Full < Start); not-a-number gives 0. */
	double RampDown(double Value, double Start, double Full)
	{
		if (!FMath::IsFinite(Value) || !(Full < Start))
		{
			return 0.0;
		}
		return FMath::Clamp((Start - Value) / (Start - Full), 0.0, 1.0);
	}

	/** How far outside a tolerated range Value lies, as a share of Span (0 inside the range). */
	double OutsideRange(double Value, const FAquariaToleranceRange& Range, double Span)
	{
		if (!FMath::IsFinite(Value) || !Range.IsValid() || !(Span > 0.0))
		{
			return 0.0;
		}
		const double Distance = FMath::Max3(Range.Min - Value, Value - Range.Max, 0.0);
		return FMath::Clamp(Distance / Span, 0.0, 1.0);
	}

	/** Share of total ammonia that is free ammonia (NH3). */
	double FreeAmmoniaFraction(double Ph, double TemperatureC)
	{
		const double Kelvin = TemperatureC + 273.15;
		const double PKa = 0.09018 + 2729.92 / Kelvin;
		return 1.0 / (1.0 + FMath::Pow(10.0, PKa - Ph));
	}
}

const TArray<EAquariaStressor>& FAquariaFishStressors::All()
{
	static const TArray<EAquariaStressor> Stressors = {
		EAquariaStressor::Ammonia, EAquariaStressor::Nitrite, EAquariaStressor::Nitrate, EAquariaStressor::Oxygen,
		EAquariaStressor::Temperature, EAquariaStressor::Ph, EAquariaStressor::Hunger, EAquariaStressor::Group, EAquariaStressor::Tankmates };
	return Stressors;
}

double FAquariaFishStressors::Get(EAquariaStressor Stressor) const
{
	switch (Stressor)
	{
	case EAquariaStressor::Ammonia:     return Ammonia;
	case EAquariaStressor::Nitrite:     return Nitrite;
	case EAquariaStressor::Nitrate:     return Nitrate;
	case EAquariaStressor::Oxygen:      return Oxygen;
	case EAquariaStressor::Temperature: return Temperature;
	case EAquariaStressor::Ph:          return Ph;
	case EAquariaStressor::Hunger:      return Hunger;
	case EAquariaStressor::Group:       return Group;
	case EAquariaStressor::Tankmates:   return Tankmates;
	default:                            return 0.0;
	}
}

double FAquariaFishStressors::GetTotal() const
{
	double Calm = 1.0;
	for (const EAquariaStressor Stressor : All())
	{
		Calm *= 1.0 - FMath::Clamp(Get(Stressor), 0.0, 1.0);
	}
	return 1.0 - Calm;
}

EAquariaStressor FAquariaFishStressors::GetMain() const
{
	EAquariaStressor Main = EAquariaStressor::None;
	double Largest = 0.0;
	for (const EAquariaStressor Stressor : All())
	{
		if (Get(Stressor) > Largest)
		{
			Largest = Get(Stressor);
			Main = Stressor;
		}
	}
	return Main;
}

double FAquariaFishHealth::GetAmmoniaToxicityFactor(double Ph, double TemperatureC)
{
	using namespace AquariaFishHealthImpl;
	if (!FMath::IsFinite(Ph) || !FMath::IsFinite(TemperatureC))
	{
		return 1.0;
	}
	return FreeAmmoniaFraction(FMath::Clamp(Ph, 4.0, 10.0), FMath::Clamp(TemperatureC, 0.0, 40.0))
		/ FreeAmmoniaFraction(ReferencePh, ReferenceTemperatureC);
}

int32 FAquariaFishHealth::CountLiving(const FAquariaTankState& Tank, FName SpeciesId)
{
	int32 Count = 0;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		Count += Fish.SpeciesId == SpeciesId ? 1 : 0;
	}
	return Count;
}

double FAquariaFishHealth::GetHarassment(const FAquariaTankSpecies& Fish, const FAquariaTankSpecies& Tankmate)
{
	if (!(Fish.AdultLengthCm > 0.0) || !FMath::IsFinite(Tankmate.AdultLengthCm) || !FMath::IsFinite(Tankmate.Aggression))
	{
		return 0.0;
	}
	// In full from a tankmate the fish's size or larger, to nothing from one half its length or smaller.
	const double SizeFactor = FMath::Clamp((Tankmate.AdultLengthCm / Fish.AdultLengthCm - 0.5) / 0.5, 0.0, 1.0);
	return FMath::Clamp(Tankmate.Aggression, 0.0, 1.0) * SizeFactor;
}

FAquariaFishStressors FAquariaFishHealth::EvaluateStressors(const FAquariaTankState& Tank, const FAquariaFishState& Fish, const FAquariaSimTuning& Tuning)
{
	using namespace AquariaFishHealthImpl;
	using G = FAquariaWaterGuidance;
	const FAquariaWaterState& Water = Tank.Water;
	FAquariaFishStressors S;

	const double EffectiveAmmonia = G::GetAmmoniaMgPerL(Water) * GetAmmoniaToxicityFactor(Water.Ph, Water.TemperatureC);
	S.Ammonia = RampUp(EffectiveAmmonia, Tuning.FishAmmoniaStressStartMgPerL, Tuning.FishAmmoniaStressFullMgPerL);
	S.Nitrite = RampUp(G::GetNitriteMgPerL(Water), Tuning.FishNitriteStressStartMgPerL, Tuning.FishNitriteStressFullMgPerL);
	S.Nitrate = RampUp(G::GetNitrateMgPerL(Water), Tuning.FishNitrateStressStartMgPerL, Tuning.FishNitrateStressFullMgPerL);
	S.Oxygen = RampDown(Water.GetDissolvedOxygenMgPerL(), Tuning.FishOxygenStressStartMgPerL, Tuning.FishOxygenStressFullMgPerL);
	S.Hunger = FMath::Clamp(Tuning.FishHungerStressMax, 0.0, 1.0) * RampUp(Fish.Hunger, Tuning.FishHungerStressStart, 1.0);

	if (const FAquariaTankSpecies* Species = Tank.FindSpecies(Fish.SpeciesId))
	{
		S.Temperature = OutsideRange(Water.TemperatureC, Species->Sim.TemperatureC, Tuning.FishTemperatureStressSpanC);
		S.Ph = OutsideRange(Water.Ph, Species->Sim.Ph, Tuning.FishPhStressSpan);
		if (Species->SocialGroupMinimum > 1)
		{
			const double Share = double(CountLiving(Tank, Fish.SpeciesId)) / double(Species->SocialGroupMinimum);
			S.Group = FMath::Clamp(Tuning.FishGroupStressMax, 0.0, 1.0) * FMath::Clamp(1.0 - Share, 0.0, 1.0);
		}
		double Worst = 0.0;
		for (const FAquariaTankSpecies& Other : Tank.Species)
		{
			if (Other.SpeciesId != Fish.SpeciesId && CountLiving(Tank, Other.SpeciesId) > 0)
			{
				Worst = FMath::Max(Worst, GetHarassment(*Species, Other));
			}
		}
		S.Tankmates = FMath::Clamp(Tuning.FishTankmateStressMax, 0.0, 1.0) * Worst;
	}
	return S;
}

double FAquariaFishHealth::GetResilience(const FGuid& FishId, const FAquariaSimTuning& Tuning)
{
	if (!FishId.IsValid())
	{
		return 1.0;
	}
	const uint32 Parts[4] = { FishId.A, FishId.B, FishId.C, FishId.D };
	const uint32 Hash = FCrc::MemCrc32(Parts, sizeof(Parts));
	const double Unit = double(Hash % 10001u) / 10000.0; // 0..1
	const double Spread = FMath::IsFinite(Tuning.FishResilienceSpread) ? FMath::Clamp(Tuning.FishResilienceSpread, 0.0, 0.9) : 0.0;
	return 1.0 + Spread * (2.0 * Unit - 1.0);
}

double FAquariaFishHealth::GetHealthChangePerDay(double Stress, const FAquariaSimTuning& Tuning, double Resilience)
{
	if (!FMath::IsFinite(Stress))
	{
		return 0.0;
	}
	const double Harm = Tuning.FishStressHarmThreshold;
	const double Recovery = Tuning.FishStressRecoveryThreshold;
	if (Stress > Harm && Harm < 1.0)
	{
		const double Sturdiness = FMath::IsFinite(Resilience) && Resilience > 0.0 ? Resilience : 1.0;
		return -FMath::Max(Tuning.FishHealthLossPerDay, 0.0) * FMath::Clamp((Stress - Harm) / (1.0 - Harm), 0.0, 1.0) / Sturdiness;
	}
	if (Stress < Recovery && Recovery > 0.0)
	{
		return FMath::Max(Tuning.FishHealthRecoveryPerDay, 0.0) * FMath::Clamp(1.0 - Stress / Recovery, 0.0, 1.0);
	}
	return 0.0;
}
