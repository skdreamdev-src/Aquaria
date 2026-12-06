#include "AquariaWaterGuidance.h"

#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaWaterState.h"

namespace AquariaWaterGuidanceImpl
{
	/** Checks Caution < Danger (or Caution > Danger when bLowerIsWorse), both finite and >= 0. */
	void CheckPair(TArray<FString>& OutErrors, const TCHAR* Name, double Caution, double Danger, bool bLowerIsWorse)
	{
		if (!FMath::IsFinite(Caution) || !FMath::IsFinite(Danger) || Caution < 0.0 || Danger < 0.0)
		{
			OutErrors.Add(FString::Printf(TEXT("%s thresholds must be finite and >= 0 (caution %g, danger %g)"), Name, Caution, Danger));
		}
		else if (bLowerIsWorse ? !(Danger < Caution) : !(Caution < Danger))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: the danger threshold must be %s the caution threshold (caution %g, danger %g)"),
				Name, bLowerIsWorse ? TEXT("below") : TEXT("above"), Caution, Danger));
		}
	}

	void CheckMargin(TArray<FString>& OutErrors, const TCHAR* Name, double Margin)
	{
		if (!FMath::IsFinite(Margin) || Margin < 0.0)
		{
			OutErrors.Add(FString::Printf(TEXT("%s must be >= 0 (is %g)"), Name, Margin));
		}
	}

	void CheckRange(TArray<FString>& OutErrors, const TCHAR* Name, const FAquariaToleranceRange& Range)
	{
		if (!Range.IsValid())
		{
			OutErrors.Add(FString::Printf(TEXT("%s is invalid (min %g, preferred %g, max %g)"), Name, Range.Min, Range.Preferred, Range.Max));
		}
	}
}

bool FAquariaWaterGuidance::Validate(TArray<FString>& OutErrors) const
{
	using namespace AquariaWaterGuidanceImpl;
	const int32 ErrorsBefore = OutErrors.Num();
	CheckPair(OutErrors, TEXT("Ammonia"), AmmoniaCautionMgPerL, AmmoniaDangerMgPerL, false);
	CheckPair(OutErrors, TEXT("Nitrite"), NitriteCautionMgPerL, NitriteDangerMgPerL, false);
	CheckPair(OutErrors, TEXT("Nitrate"), NitrateCautionMgPerL, NitrateDangerMgPerL, false);
	CheckPair(OutErrors, TEXT("Oxygen"), OxygenCautionMgPerL, OxygenDangerMgPerL, true);
	CheckPair(OutErrors, TEXT("KH"), KhCautionDkh, KhDangerDkh, true);
	CheckMargin(OutErrors, TEXT("TemperatureMarginC"), TemperatureMarginC);
	CheckMargin(OutErrors, TEXT("PhMargin"), PhMargin);
	CheckRange(OutErrors, TEXT("DefaultTemperatureC"), DefaultTemperatureC);
	CheckRange(OutErrors, TEXT("DefaultPh"), DefaultPh);
	if (!FMath::IsFinite(ClarityHazyPercent) || ClarityHazyPercent < 0.0 || ClarityHazyPercent > 100.0)
	{
		OutErrors.Add(FString::Printf(TEXT("ClarityHazyPercent must be within 0..100 (is %g)"), ClarityHazyPercent));
	}
	return OutErrors.Num() == ErrorsBefore;
}

EAquariaWaterBand FAquariaWaterGuidance::RateAbove(double Value, double Caution, double Danger)
{
	if (!FMath::IsFinite(Value))
	{
		return EAquariaWaterBand::Unknown;
	}
	return Value >= Danger ? EAquariaWaterBand::Danger : Value >= Caution ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
}

EAquariaWaterBand FAquariaWaterGuidance::RateBelow(double Value, double Caution, double Danger)
{
	if (!FMath::IsFinite(Value))
	{
		return EAquariaWaterBand::Unknown;
	}
	return Value < Danger ? EAquariaWaterBand::Danger : Value < Caution ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
}

EAquariaWaterBand FAquariaWaterGuidance::RateInRange(double Value, const FAquariaToleranceRange& Range, double Margin)
{
	if (!FMath::IsFinite(Value) || !Range.IsValid())
	{
		return EAquariaWaterBand::Unknown;
	}
	if (Range.Contains(Value))
	{
		return EAquariaWaterBand::Safe;
	}
	const double Outside = Value < Range.Min ? Range.Min - Value : Value - Range.Max;
	return Outside <= FMath::Max(Margin, 0.0) ? EAquariaWaterBand::Caution : EAquariaWaterBand::Danger;
}

EAquariaWaterBand FAquariaWaterGuidance::Worst(EAquariaWaterBand A, EAquariaWaterBand B)
{
	return static_cast<uint8>(A) >= static_cast<uint8>(B) ? A : B;
}

double FAquariaWaterGuidance::GetAmmoniaMgPerL(const FAquariaWaterState& Water)
{
	return Water.GetAmmoniaMgNPerL() * AquariaUnits::NitrogenToAmmoniaNH3;
}

double FAquariaWaterGuidance::GetNitriteMgPerL(const FAquariaWaterState& Water)
{
	return Water.GetNitriteMgNPerL() * AquariaUnits::NitrogenToNitriteNO2;
}

double FAquariaWaterGuidance::GetNitrateMgPerL(const FAquariaWaterState& Water)
{
	return Water.GetNitrateMgNPerL() * AquariaUnits::NitrogenToNitrateNO3;
}

double FAquariaWaterGuidance::GetTestKitKhDkh(const FAquariaWaterState& Water)
{
	const double KhDkh = Water.GetKhDkh();
	return KhDkh < 0.0 ? 0.0 : KhDkh;
}

FAquariaWaterAssessment FAquariaWaterAssessment::AssessTank(const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, const FAquariaWaterGuidance& Guidance)
{
	TArray<const FAquariaSpeciesSimSpec*, TInlineAllocator<8>> Specs;
	for (const FAquariaTankSpecies& Entry : Tank.Species)
	{
		if (Tank.Fish.ContainsByPredicate([&Entry](const FAquariaFishState& Fish) { return Fish.SpeciesId == Entry.SpeciesId; }))
		{
			Specs.Add(&Entry.Sim);
		}
	}
	return Assess(Tank.Water, Tuning, Guidance, Specs);
}

FAquariaWaterAssessment FAquariaWaterAssessment::Assess(const FAquariaWaterState& Water, const FAquariaSimTuning& Tuning,
	const FAquariaWaterGuidance& Guidance, TConstArrayView<const FAquariaSpeciesSimSpec*> Species)
{
	using G = FAquariaWaterGuidance;
	FAquariaWaterAssessment Result;

	Result.Temperature = RateTemperature(Water.TemperatureC, Guidance, Species);
	Result.Ph = RatePh(Water.Ph, Guidance, Species);
	Result.Ammonia = G::RateAbove(G::GetAmmoniaMgPerL(Water), Guidance.AmmoniaCautionMgPerL, Guidance.AmmoniaDangerMgPerL);
	Result.Nitrite = G::RateAbove(G::GetNitriteMgPerL(Water), Guidance.NitriteCautionMgPerL, Guidance.NitriteDangerMgPerL);
	Result.Nitrate = G::RateAbove(G::GetNitrateMgPerL(Water), Guidance.NitrateCautionMgPerL, Guidance.NitrateDangerMgPerL);
	Result.Oxygen = G::RateBelow(Water.GetDissolvedOxygenMgPerL(), Guidance.OxygenCautionMgPerL, Guidance.OxygenDangerMgPerL);
	Result.Kh = G::RateBelow(G::GetTestKitKhDkh(Water), Guidance.KhCautionDkh, Guidance.KhDangerDkh);

	Result.Clarity = RateClarity(FAquariaTankSimulator::GetClarityPercent(Water, Tuning), Guidance);

	EAquariaWaterBand Chemistry = EAquariaWaterBand::Safe;
	bool bAnyUnknown = false;
	for (EAquariaWaterBand Band : { Result.Temperature, Result.Ph, Result.Ammonia, Result.Nitrite, Result.Nitrate, Result.Oxygen, Result.Kh })
	{
		bAnyUnknown |= Band == EAquariaWaterBand::Unknown;
		Chemistry = G::Worst(Chemistry, Band);
	}
	// A reading that cannot be judged makes the verdict unknown, unless another reading is already a concern.
	Result.Chemistry = bAnyUnknown && Chemistry == EAquariaWaterBand::Safe ? EAquariaWaterBand::Unknown : Chemistry;
	return Result;
}

namespace AquariaWaterGuidanceImpl
{
	/** The worst band of Value against each species' range, or against Default when there are no species. */
	template <typename GetRangeType>
	EAquariaWaterBand RateAgainstSpecies(double Value, const FAquariaToleranceRange& Default, double Margin,
		TConstArrayView<const FAquariaSpeciesSimSpec*> Species, GetRangeType&& GetRange)
	{
		using G = FAquariaWaterGuidance;
		bool bAnySpecies = false;
		EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
		for (const FAquariaSpeciesSimSpec* Spec : Species)
		{
			if (Spec)
			{
				bAnySpecies = true;
				Band = G::Worst(Band, G::RateInRange(Value, GetRange(*Spec), Margin));
			}
		}
		return bAnySpecies ? Band : G::RateInRange(Value, Default, Margin);
	}
}

EAquariaWaterBand FAquariaWaterAssessment::RateTemperature(double TemperatureC, const FAquariaWaterGuidance& Guidance, TConstArrayView<const FAquariaSpeciesSimSpec*> Species)
{
	return AquariaWaterGuidanceImpl::RateAgainstSpecies(TemperatureC, Guidance.DefaultTemperatureC, Guidance.TemperatureMarginC, Species,
		[](const FAquariaSpeciesSimSpec& Spec) -> const FAquariaToleranceRange& { return Spec.TemperatureC; });
}

EAquariaWaterBand FAquariaWaterAssessment::RatePh(double Ph, const FAquariaWaterGuidance& Guidance, TConstArrayView<const FAquariaSpeciesSimSpec*> Species)
{
	return AquariaWaterGuidanceImpl::RateAgainstSpecies(Ph, Guidance.DefaultPh, Guidance.PhMargin, Species,
		[](const FAquariaSpeciesSimSpec& Spec) -> const FAquariaToleranceRange& { return Spec.Ph; });
}

EAquariaWaterBand FAquariaWaterAssessment::RateClarity(double ClarityPercent, const FAquariaWaterGuidance& Guidance)
{
	return !FMath::IsFinite(ClarityPercent) ? EAquariaWaterBand::Unknown
		: ClarityPercent < Guidance.ClarityHazyPercent ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
}
