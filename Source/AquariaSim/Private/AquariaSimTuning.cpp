#include "AquariaSimTuning.h"

#include "AquariaCarbonate.h"
#include "AquariaStateValidation.h"

namespace AquariaSimTuningValidation
{
	void CheckFraction(TArray<FString>& OutErrors, const TCHAR* Name, double Value)
	{
		if (!FMath::IsFinite(Value) || Value < 0.0 || Value > 1.0)
		{
			OutErrors.Add(FString::Printf(TEXT("%s must be within 0..1 (is %g)"), Name, Value));
		}
	}

	void CheckNonNegative(TArray<FString>& OutErrors, const TCHAR* Name, double Value)
	{
		if (!FMath::IsFinite(Value) || Value < 0.0)
		{
			OutErrors.Add(FString::Printf(TEXT("%s must be >= 0 (is %g)"), Name, Value));
		}
	}

	void CheckPositive(TArray<FString>& OutErrors, const TCHAR* Name, double Value)
	{
		if (!FMath::IsFinite(Value) || Value <= 0.0)
		{
			OutErrors.Add(FString::Printf(TEXT("%s must be > 0 (is %g)"), Name, Value));
		}
	}
}

bool FAquariaSimTuning::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaSimTuningValidation;
	const int32 ErrorsBefore = OutErrors.Num();

	CheckFraction(OutErrors, TEXT("FoodNitrogenFraction"), FoodNitrogenFraction);
	CheckFraction(OutErrors, TEXT("FoodInertFraction"), FoodInertFraction);
	CheckFraction(OutErrors, TEXT("FecesDryMassFraction"), FecesDryMassFraction);
	CheckFraction(OutErrors, TEXT("FecesInertFraction"), FecesInertFraction);
	CheckFraction(OutErrors, TEXT("AssimilatedNitrogenFraction"), AssimilatedNitrogenFraction);
	CheckFraction(OutErrors, TEXT("FecalNitrogenFraction"), FecalNitrogenFraction);
	if (AssimilatedNitrogenFraction + FecalNitrogenFraction > 1.0)
	{
		OutErrors.Add(FString::Printf(TEXT("AssimilatedNitrogenFraction + FecalNitrogenFraction must be <= 1 (is %g)"),
			AssimilatedNitrogenFraction + FecalNitrogenFraction));
	}
	CheckPositive(OutErrors, TEXT("ExcretionTimeConstantHours"), ExcretionTimeConstantHours);
	CheckNonNegative(OutErrors, TEXT("BasalExcretionMgNPerGramPerDay"), BasalExcretionMgNPerGramPerDay);
	CheckPositive(OutErrors, TEXT("DailyRationFractionOfBodyMass"), DailyRationFractionOfBodyMass);
	CheckNonNegative(OutErrors, TEXT("HungerRisePerDay"), HungerRisePerDay);
	CheckNonNegative(OutErrors, TEXT("FishOxygenUseMgPerGramPerHour"), FishOxygenUseMgPerGramPerHour);

	CheckNonNegative(OutErrors, TEXT("OrganicDecayPerDay"), OrganicDecayPerDay);
	CheckNonNegative(OutErrors, TEXT("DecayOxygenUseMgPerMg"), DecayOxygenUseMgPerMg);
	CheckFraction(OutErrors, TEXT("DecayDissolvedOrganicsFraction"), DecayDissolvedOrganicsFraction);
	CheckNonNegative(OutErrors, TEXT("DissolvedOrganicsBreakdownPerDay"), DissolvedOrganicsBreakdownPerDay);
	CheckPositive(OutErrors, TEXT("TintScaleMgPerL"), TintScaleMgPerL);

	CheckFraction(OutErrors, TEXT("CloggedCaptureEfficiencyLoss"), CloggedCaptureEfficiencyLoss);
	CheckFraction(OutErrors, TEXT("MaxCloggingFlowLoss"), MaxCloggingFlowLoss);
	CheckPositive(OutErrors, TEXT("CloggingFlowExponent"), CloggingFlowExponent);

	CheckPositive(OutErrors, TEXT("AmmoniaHalfSaturationMgNPerL"), AmmoniaHalfSaturationMgNPerL);
	CheckPositive(OutErrors, TEXT("NitriteHalfSaturationMgNPerL"), NitriteHalfSaturationMgNPerL);
	CheckPositive(OutErrors, TEXT("OxygenHalfSaturationMgPerL"), OxygenHalfSaturationMgPerL);
	CheckNonNegative(OutErrors, TEXT("AobGrowthPerDay"), AobGrowthPerDay);
	CheckNonNegative(OutErrors, TEXT("NobGrowthPerDay"), NobGrowthPerDay);
	CheckFraction(OutErrors, TEXT("MaturitySeed"), MaturitySeed);
	CheckNonNegative(OutErrors, TEXT("StarvationDecayPerDay"), StarvationDecayPerDay);
	CheckPositive(OutErrors, TEXT("NitrificationTemperatureCoefficient"), NitrificationTemperatureCoefficient);
	CheckFraction(OutErrors, TEXT("NitrificationLowPhFactor"), NitrificationLowPhFactor);
	if (!(NitrificationInhibitedPh < NitrificationOptimalPhMin))
	{
		OutErrors.Add(TEXT("NitrificationInhibitedPh must be lower than NitrificationOptimalPhMin"));
	}
	if (!(NitrificationStoppedPh < NitrificationInhibitedPh))
	{
		OutErrors.Add(TEXT("NitrificationStoppedPh must be lower than NitrificationInhibitedPh"));
	}

	CheckPositive(OutErrors, TEXT("CycledBacteriaMgNPerDay"), CycledBacteriaMgNPerDay);
	if (!FMath::IsFinite(CycledMaturity) || CycledMaturity <= 0.0 || CycledMaturity > 1.0)
	{
		OutErrors.Add(FString::Printf(TEXT("CycledMaturity must be within (0, 1] (is %g)"), CycledMaturity));
	}
	CheckNonNegative(OutErrors, TEXT("CyclingFoodMgPerDay"), CyclingFoodMgPerDay);

	CheckFraction(OutErrors, TEXT("GentleRinseDebrisRemoved"), GentleRinseDebrisRemoved);
	CheckFraction(OutErrors, TEXT("GentleRinseBacteriaLoss"), GentleRinseBacteriaLoss);
	CheckFraction(OutErrors, TEXT("TapWaterRinseDebrisRemoved"), TapWaterRinseDebrisRemoved);
	CheckFraction(OutErrors, TEXT("TapWaterRinseBacteriaLoss"), TapWaterRinseBacteriaLoss);
	CheckNonNegative(OutErrors, TEXT("SourceWaterNitrateMgNPerL"), SourceWaterNitrateMgNPerL);

	auto CheckWithin = [&OutErrors](const TCHAR* Name, double Value, double Min, double Max)
	{
		if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
		{
			OutErrors.Add(FString::Printf(TEXT("%s must be within %g..%g (is %g)"), Name, Min, Max, Value));
		}
	};
	CheckWithin(TEXT("SourceWaterKhDkh"), SourceWaterKhDkh, 0.0, AquariaCarbonate::MaxBufferedKhDkh);
	CheckWithin(TEXT("SourceWaterPh"), SourceWaterPh, 4.0, 10.0);
	if (FMath::IsWithinInclusive(SourceWaterKhDkh, 0.0, AquariaCarbonate::MaxBufferedKhDkh) && FMath::IsWithinInclusive(SourceWaterPh, 4.0, 10.0))
	{
		// Each is believable alone; together they can describe water no tap delivers.
		const double FreeCarbonDioxide = AquariaCarbonate::FreeCarbonDioxideForKhAndPh(SourceWaterKhDkh, SourceWaterPh, 25.0);
		if (FreeCarbonDioxide > AquariaCarbonate::MaxPlausibleFreeCarbonDioxideMgPerL)
		{
			OutErrors.Add(FString::Printf(TEXT("SourceWaterKhDkh %g at SourceWaterPh %g needs %.0f mg/L of free CO2; real water holds at most about %g (raise the pH or lower the KH)"),
				SourceWaterKhDkh, SourceWaterPh, FreeCarbonDioxide, AquariaCarbonate::MaxPlausibleFreeCarbonDioxideMgPerL));
		}
	}
	CheckWithin(TEXT("AirCarbonDioxidePpm"), AirCarbonDioxidePpm, 0.0, 10000.0);
	CheckNonNegative(OutErrors, TEXT("CarbonDioxideExchangeRatio"), CarbonDioxideExchangeRatio);
	CheckWithin(TEXT("RespiratoryQuotient"), RespiratoryQuotient, 0.5, 1.5);
	CheckWithin(TEXT("BufferDoseDkh"), BufferDoseDkh, 0.01, 5.0);

	CheckNonNegative(OutErrors, TEXT("BaseReaerationPerHour"), BaseReaerationPerHour);
	CheckNonNegative(OutErrors, TEXT("FlowReaerationPerTurnover"), FlowReaerationPerTurnover);
	CheckNonNegative(OutErrors, TEXT("AirReaerationPerAirTurnover"), AirReaerationPerAirTurnover);
	CheckPositive(OutErrors, TEXT("ClaritySolidsScaleMgPerL"), ClaritySolidsScaleMgPerL);
	CheckPositive(OutErrors, TEXT("ClarityAlgaeScaleMgPerL"), ClarityAlgaeScaleMgPerL);

	CheckPositive(OutErrors, TEXT("PlantNitrogenHalfSaturationMgNPerL"), PlantNitrogenHalfSaturationMgNPerL);
	CheckPositive(OutErrors, TEXT("PlantCarbonDioxideHalfSaturationMgPerL"), PlantCarbonDioxideHalfSaturationMgPerL);
	if (!FMath::IsFinite(PlantMaxFullness) || PlantMaxFullness <= 1.0 || PlantMaxFullness > AquariaStateValidation::MaxPlantFullness)
	{
		// A plant may never grow larger than a valid saved state allows.
		OutErrors.Add(FString::Printf(TEXT("PlantMaxFullness must be > 1 and at most %g (is %g)"), AquariaStateValidation::MaxPlantFullness, PlantMaxFullness));
	}
	CheckNonNegative(OutErrors, TEXT("PlantLeafTurnoverPerDay"), PlantLeafTurnoverPerDay);
	CheckNonNegative(OutErrors, TEXT("PlantOvergrowthSheddingPerDay"), PlantOvergrowthSheddingPerDay);
	CheckNonNegative(OutErrors, TEXT("PlantLitterDecayPerDay"), PlantLitterDecayPerDay);
	CheckNonNegative(OutErrors, TEXT("PlantOxygenPerDryMassMg"), PlantOxygenPerDryMassMg);
	CheckNonNegative(OutErrors, TEXT("PlantRespirationMgO2PerGramPerHour"), PlantRespirationMgO2PerGramPerHour);
	CheckPositive(OutErrors, TEXT("PlantTemperatureFalloffC"), PlantTemperatureFalloffC);
	if (!FMath::IsFinite(NewPlantFullness) || NewPlantFullness <= 0.0 || NewPlantFullness > PlantMaxFullness)
	{
		OutErrors.Add(FString::Printf(TEXT("NewPlantFullness must be > 0 and at most PlantMaxFullness (is %g)"), NewPlantFullness));
	}
	if (!FMath::IsFinite(TrimTargetFullness) || TrimTargetFullness <= 0.0 || TrimTargetFullness > PlantMaxFullness)
	{
		OutErrors.Add(FString::Printf(TEXT("TrimTargetFullness must be > 0 and at most PlantMaxFullness (is %g)"), TrimTargetFullness));
	}

	CheckPositive(OutErrors, TEXT("AlgaeLightHalfSaturation"), AlgaeLightHalfSaturation);
	CheckPositive(OutErrors, TEXT("AlgaePlantHalfSuppressionMgPerL"), AlgaePlantHalfSuppressionMgPerL);
	CheckFraction(OutErrors, TEXT("AlgaeNitrogenFraction"), AlgaeNitrogenFraction);
	CheckNonNegative(OutErrors, TEXT("AlgaeOxygenPerDryMassMg"), AlgaeOxygenPerDryMassMg);
	CheckNonNegative(OutErrors, TEXT("AlgaeRespirationMgO2PerGramPerHour"), AlgaeRespirationMgO2PerGramPerHour);
	CheckNonNegative(OutErrors, TEXT("AlgaeFilmMaxGrowthPerDay"), AlgaeFilmMaxGrowthPerDay);
	CheckPositive(OutErrors, TEXT("AlgaeFilmNitrogenHalfSaturationMgNPerL"), AlgaeFilmNitrogenHalfSaturationMgNPerL);
	CheckNonNegative(OutErrors, TEXT("AlgaeFilmLossPerDay"), AlgaeFilmLossPerDay);
	CheckPositive(OutErrors, TEXT("AlgaeFilmCapacityMgPerL"), AlgaeFilmCapacityMgPerL);
	CheckFraction(OutErrors, TEXT("AlgaeFilmSeedFraction"), AlgaeFilmSeedFraction);
	CheckFraction(OutErrors, TEXT("AlgaeScrubRemovedFraction"), AlgaeScrubRemovedFraction);
	CheckNonNegative(OutErrors, TEXT("AlgaeGreenMaxGrowthPerDay"), AlgaeGreenMaxGrowthPerDay);
	CheckPositive(OutErrors, TEXT("AlgaeGreenNitrogenHalfSaturationMgNPerL"), AlgaeGreenNitrogenHalfSaturationMgNPerL);
	CheckNonNegative(OutErrors, TEXT("AlgaeGreenLossPerDay"), AlgaeGreenLossPerDay);
	CheckPositive(OutErrors, TEXT("AlgaeGreenCapacityMgPerL"), AlgaeGreenCapacityMgPerL);
	CheckFraction(OutErrors, TEXT("AlgaeGreenSeedFraction"), AlgaeGreenSeedFraction);

	// Fish health: each stress ramp must run from its start to a distinct full level, in its direction.
	auto CheckRamp = [&OutErrors](const TCHAR* StartName, double Start, const TCHAR* FullName, double Full, bool bRising)
	{
		CheckNonNegative(OutErrors, StartName, Start);
		CheckNonNegative(OutErrors, FullName, Full);
		if (FMath::IsFinite(Start) && FMath::IsFinite(Full) && (bRising ? Full <= Start : Full >= Start))
		{
			OutErrors.Add(FString::Printf(TEXT("%s must be %s %s (%g vs %g)"), FullName, bRising ? TEXT("above") : TEXT("below"), StartName, Full, Start));
		}
	};
	CheckRamp(TEXT("FishAmmoniaStressStartMgPerL"), FishAmmoniaStressStartMgPerL, TEXT("FishAmmoniaStressFullMgPerL"), FishAmmoniaStressFullMgPerL, true);
	CheckRamp(TEXT("FishNitriteStressStartMgPerL"), FishNitriteStressStartMgPerL, TEXT("FishNitriteStressFullMgPerL"), FishNitriteStressFullMgPerL, true);
	CheckRamp(TEXT("FishNitrateStressStartMgPerL"), FishNitrateStressStartMgPerL, TEXT("FishNitrateStressFullMgPerL"), FishNitrateStressFullMgPerL, true);
	CheckRamp(TEXT("FishOxygenStressStartMgPerL"), FishOxygenStressStartMgPerL, TEXT("FishOxygenStressFullMgPerL"), FishOxygenStressFullMgPerL, false);
	CheckPositive(OutErrors, TEXT("FishTemperatureStressSpanC"), FishTemperatureStressSpanC);
	CheckPositive(OutErrors, TEXT("FishPhStressSpan"), FishPhStressSpan);
	CheckFraction(OutErrors, TEXT("FishHungerStressStart"), FishHungerStressStart);
	if (FMath::IsFinite(FishHungerStressStart) && FishHungerStressStart >= 1.0)
	{
		OutErrors.Add(FString::Printf(TEXT("FishHungerStressStart must be below 1 (is %g)"), FishHungerStressStart));
	}
	CheckFraction(OutErrors, TEXT("FishHungerStressMax"), FishHungerStressMax);
	CheckFraction(OutErrors, TEXT("FishGroupStressMax"), FishGroupStressMax);
	CheckFraction(OutErrors, TEXT("FishTankmateStressMax"), FishTankmateStressMax);
	CheckPositive(OutErrors, TEXT("StockingCapacityCmPerL"), StockingCapacityCmPerL);
	CheckFraction(OutErrors, TEXT("FishRehomeMinHealth"), FishRehomeMinHealth);
	CheckPositive(OutErrors, TEXT("FishStressRiseHours"), FishStressRiseHours);
	CheckPositive(OutErrors, TEXT("FishStressFallHours"), FishStressFallHours);
	CheckFraction(OutErrors, TEXT("FishStressHarmThreshold"), FishStressHarmThreshold);
	CheckFraction(OutErrors, TEXT("FishStressRecoveryThreshold"), FishStressRecoveryThreshold);
	if (FMath::IsFinite(FishStressHarmThreshold) && FMath::IsFinite(FishStressRecoveryThreshold)
		&& !(FishStressRecoveryThreshold > 0.0 && FishStressRecoveryThreshold <= FishStressHarmThreshold && FishStressHarmThreshold < 1.0))
	{
		OutErrors.Add(FString::Printf(TEXT("Fish stress thresholds must satisfy 0 < FishStressRecoveryThreshold <= FishStressHarmThreshold < 1 (are %g and %g)"),
			FishStressRecoveryThreshold, FishStressHarmThreshold));
	}
	CheckNonNegative(OutErrors, TEXT("FishHealthLossPerDay"), FishHealthLossPerDay);
	CheckNonNegative(OutErrors, TEXT("FishHealthRecoveryPerDay"), FishHealthRecoveryPerDay);
	if (!FMath::IsFinite(FishResilienceSpread) || FishResilienceSpread < 0.0 || FishResilienceSpread > 0.9)
	{
		OutErrors.Add(FString::Printf(TEXT("FishResilienceSpread must be within 0..0.9 (is %g)"), FishResilienceSpread));
	}
	CheckFraction(OutErrors, TEXT("FishBodyDryMassFraction"), FishBodyDryMassFraction);
	CheckFraction(OutErrors, TEXT("FishBodyNitrogenFraction"), FishBodyNitrogenFraction);
	CheckNonNegative(OutErrors, TEXT("DeadFishDecayPerDay"), DeadFishDecayPerDay);
	CheckFraction(OutErrors, TEXT("DeadFishGoneFraction"), DeadFishGoneFraction);

	CheckPositive(OutErrors, TEXT("WaterHeatCapacityJPerLK"), WaterHeatCapacityJPerLK);
	CheckNonNegative(OutErrors, TEXT("GlassHeatLossWPerM2K"), GlassHeatLossWPerM2K);
	CheckNonNegative(OutErrors, TEXT("SurfaceHeatLossWPerM2K"), SurfaceHeatLossWPerM2K);
	CheckNonNegative(OutErrors, TEXT("FloorHeatLossWPerM2K"), FloorHeatLossWPerM2K);
	CheckFraction(OutErrors, TEXT("PumpHeatToWaterFraction"), PumpHeatToWaterFraction);

	return OutErrors.Num() == ErrorsBefore;
}
