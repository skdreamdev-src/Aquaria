#include "Data/AquariaSpeciesDefinition.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "AquariaEconomy.h"
#endif

#define LOCTEXT_NAMESPACE "AquariaSpeciesDefinition"

namespace AquariaSpeciesDefinitionImpl
{
	/**
	 * Condition factor bands (see GetConditionFactor). Outside the plausible band is a warning
	 * (eel-like fish are about 0.15..0.3, fancy goldfish and large discus about 4..6); outside
	 * the possible band is an error, almost always a unit slip in mass or length.
	 */
	constexpr double PlausibleConditionMin = 0.1;
	constexpr double PlausibleConditionMax = 8.0;
	constexpr double PossibleConditionMin = 0.02;
	constexpr double PossibleConditionMax = 30.0;

	bool IsWithin(double Value, double Min, double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}
}

double UAquariaSpeciesDefinition::GetConditionFactor() const
{
	return AdultLengthCm > 0.0 ? 100.0 * Sim.AdultBodyMassG / FMath::Pow(AdultLengthCm, 3.0) : 0.0;
}

bool UAquariaSpeciesDefinition::Validate(TArray<FString>& OutErrors) const
{
	TArray<FString> Warnings;
	return Validate(OutErrors, Warnings);
}

bool UAquariaSpeciesDefinition::Validate(TArray<FString>& OutErrors, TArray<FString>& OutWarnings) const
{
	using namespace AquariaSpeciesDefinitionImpl;

	const int32 ErrorsBefore = OutErrors.Num();
	auto Require = [&OutErrors](bool bCondition, FString&& Message)
	{
		if (!bCondition)
		{
			OutErrors.Add(MoveTemp(Message));
		}
	};

	Require(!SpeciesId.IsNone() && !SpeciesId.ToString().Contains(TEXT(" ")), TEXT("SpeciesId must be set and contain no spaces."));
	Require(!CommonName.IsEmpty(), TEXT("CommonName must be set."));
	Require(!ScientificName.IsEmpty(), TEXT("ScientificName must be set."));
	Require(IsWithin(AdultLengthCm, 0.5, 60.0), FString::Printf(TEXT("AdultLengthCm must be within 0.5..60 (is %g)."), AdultLengthCm));
	Sim.Validate(OutErrors);
	// The simulation's bound, so every species the content accepts makes a valid species table entry.
	Require(SocialGroupMinimum >= 1 && SocialGroupMinimum <= FAquariaTankSpecies::MaxSocialGroupMinimum,
		FString::Printf(TEXT("SocialGroupMinimum must be within 1..%d (is %d)."), FAquariaTankSpecies::MaxSocialGroupMinimum, SocialGroupMinimum));
	Require(!Habitat.IsEmpty(), TEXT("Habitat must be described."));
	Require(!CareNotes.IsEmpty(), TEXT("CareNotes must be written."));
	AquariaUnlocks::ValidateRule(Unlock, TEXT("Unlock"), OutErrors);
	Require(AquariaEconomy::IsValidPrice(PriceCoins), FString::Printf(TEXT("PriceCoins must be within 0..%g (is %d)."), AquariaEconomy::MaxPriceCoins, PriceCoins));

	Require(IsWithin(CruiseSpeedCmPerSec, 0.1, 200.0), FString::Printf(TEXT("CruiseSpeedCmPerSec must be within 0.1..200 (is %g)."), CruiseSpeedCmPerSec));
	Require(IsWithin(MaxSpeedCmPerSec, CruiseSpeedCmPerSec, 400.0), FString::Printf(TEXT("MaxSpeedCmPerSec must be at least CruiseSpeedCmPerSec and at most 400 (is %g)."), MaxSpeedCmPerSec));
	Require(IsWithin(TurnRateDegPerSec, 10.0, 1080.0), FString::Printf(TEXT("TurnRateDegPerSec must be within 10..1080 (is %g)."), TurnRateDegPerSec));
	Require(IsWithin(SchoolingWeight, 0.0, 1.0), FString::Printf(TEXT("SchoolingWeight must be within 0..1 (is %g)."), SchoolingWeight));
	Require(IsWithin(SwimHeightMinFraction, 0.0, 1.0) && IsWithin(SwimHeightMaxFraction, 0.0, 1.0) && SwimHeightMinFraction <= SwimHeightMaxFraction,
		FString::Printf(TEXT("Swim height fractions need 0 <= min <= max <= 1 (are %g..%g)."), SwimHeightMinFraction, SwimHeightMaxFraction));
	Require(IsWithin(WanderRadiusCm, 1.0, 1000.0), FString::Printf(TEXT("WanderRadiusCm must be within 1..1000 (is %g)."), WanderRadiusCm));
	Require(IsWithin(HoverTendency, 0.0, 1.0), FString::Printf(TEXT("HoverTendency must be within 0..1 (is %g)."), HoverTendency));
	Require(IsWithin(TailBeatHz, 0.0, 20.0), FString::Printf(TEXT("TailBeatHz must be within 0..20 (is %g)."), TailBeatHz));
	Require(IsWithin(TailSwingDeg, 0.0, 45.0), FString::Printf(TEXT("TailSwingDeg must be within 0..45 (is %g)."), TailSwingDeg));
	Require(IsWithin(BodyHeightRatio, 0.05, 0.6), FString::Printf(TEXT("BodyHeightRatio must be within 0.05..0.6 (is %g)."), BodyHeightRatio));
	Require(IsWithin(BodyWidthRatio, 0.05, 0.6), FString::Printf(TEXT("BodyWidthRatio must be within 0.05..0.6 (is %g)."), BodyWidthRatio));

	// Body mass against length, checked only when both are valid on their own.
	if (OutErrors.Num() == ErrorsBefore)
	{
		const double Condition = GetConditionFactor();
		if (!IsWithin(Condition, PossibleConditionMin, PossibleConditionMax))
		{
			OutErrors.Add(FString::Printf(TEXT("AdultBodyMassG %g g does not fit AdultLengthCm %g cm (condition factor %.3g, expected %g..%g): check the units."),
				Sim.AdultBodyMassG, AdultLengthCm, Condition, PossibleConditionMin, PossibleConditionMax));
		}
		else if (!IsWithin(Condition, PlausibleConditionMin, PlausibleConditionMax))
		{
			OutWarnings.Add(FString::Printf(TEXT("AdultBodyMassG %g g is unusual for AdultLengthCm %g cm (condition factor %.3g; most fish are %g..%g)."),
				Sim.AdultBodyMassG, AdultLengthCm, Condition, PlausibleConditionMin, PlausibleConditionMax));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

FAquariaSwimProfile UAquariaSpeciesDefinition::MakeSwimProfile() const
{
	FAquariaSwimProfile Profile;
	Profile.BodyLengthCm = AdultLengthCm;
	Profile.BodyHeightRatio = BodyHeightRatio;
	Profile.BodyWidthRatio = BodyWidthRatio;
	Profile.TailSwingDeg = TailSwingDeg;
	Profile.CruiseSpeedCmPerSec = CruiseSpeedCmPerSec;
	Profile.MaxSpeedCmPerSec = MaxSpeedCmPerSec;
	Profile.TurnRateDegPerSec = TurnRateDegPerSec;
	Profile.SchoolingWeight = SchoolingWeight;
	Profile.MinHeightFraction = SwimHeightMinFraction;
	Profile.MaxHeightFraction = SwimHeightMaxFraction;
	Profile.WanderRadiusCm = WanderRadiusCm;
	Profile.TailBeatHz = TailBeatHz;
	Profile.HoverTendency = HoverTendency;
	Profile.bFeedsFromSubstrate = bFeedsFromSubstrate;
	return Profile;
}

FAquariaTankSpecies UAquariaSpeciesDefinition::MakeTankSpecies() const
{
	FAquariaTankSpecies Entry;
	Entry.SpeciesId = SpeciesId;
	Entry.Sim = Sim;
	Entry.SocialGroupMinimum = SocialGroupMinimum;
	Entry.AdultLengthCm = AdultLengthCm;
	Entry.Aggression = GetAggression(Temperament);
	return Entry;
}

double UAquariaSpeciesDefinition::GetAggression(EAquariaTemperament InTemperament)
{
	switch (InTemperament)
	{
	case EAquariaTemperament::SemiAggressive:
		return 0.5;
	case EAquariaTemperament::Aggressive:
		return 1.0;
	case EAquariaTemperament::Peaceful:
	default:
		return 0.0;
	}
}

FText UAquariaSpeciesDefinition::GetSwimmingZoneLabel() const
{
	const double Min = SwimHeightMinFraction;
	const double Max = SwimHeightMaxFraction;
	if (Min <= 0.1 && Max >= 0.9)
	{
		return LOCTEXT("ZoneAll", "All levels");
	}
	if (Max <= 0.35)
	{
		return LOCTEXT("ZoneBottom", "Bottom");
	}
	if (Min >= 0.65)
	{
		return LOCTEXT("ZoneTop", "Top");
	}
	if (Min <= 0.15)
	{
		return LOCTEXT("ZoneBottomMiddle", "Bottom to middle");
	}
	if (Max >= 0.85)
	{
		return LOCTEXT("ZoneMiddleTop", "Middle to top");
	}
	return LOCTEXT("ZoneMiddle", "Middle");
}

#if WITH_EDITOR
EDataValidationResult UAquariaSpeciesDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	TArray<FString> Errors;
	TArray<FString> Warnings;
	if (!Validate(Errors, Warnings))
	{
		for (const FString& Error : Errors)
		{
			Context.AddError(FText::FromString(Error));
		}
		Result = EDataValidationResult::Invalid;
	}
	for (const FString& Warning : Warnings)
	{
		Context.AddWarning(FText::FromString(Warning));
	}
	if (DataStatus == EAquariaDataStatus::Placeholder)
	{
		Context.AddWarning(LOCTEXT("PlaceholderData", "Species values are development placeholders; research them before release."));
	}
	return Result;
}
#endif

const UAquariaSpeciesDefinition* UAquariaSpeciesCatalog::FindSpecies(FName InSpeciesId) const
{
	for (const UAquariaSpeciesDefinition* Definition : Species)
	{
		if (Definition && Definition->SpeciesId == InSpeciesId)
		{
			return Definition;
		}
	}
	return nullptr;
}

TArray<const UAquariaSpeciesDefinition*> UAquariaSpeciesCatalog::GetSpecies() const
{
	TArray<const UAquariaSpeciesDefinition*> Result;
	for (const UAquariaSpeciesDefinition* Definition : Species)
	{
		if (Definition)
		{
			Result.Add(Definition);
		}
	}
	return Result;
}

bool UAquariaSpeciesCatalog::Validate(TArray<FString>& OutErrors) const
{
	const int32 ErrorsBefore = OutErrors.Num();
	TSet<FName> Ids;
	for (int32 Index = 0; Index < Species.Num(); ++Index)
	{
		const UAquariaSpeciesDefinition* Definition = Species[Index];
		if (!Definition)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog species %d is missing."), Index));
			continue;
		}
		TArray<FString> Errors;
		if (!Definition->Validate(Errors))
		{
			for (const FString& Error : Errors)
			{
				OutErrors.Add(FString::Printf(TEXT("Catalog species %d (%s): %s"), Index, *Definition->SpeciesId.ToString(), *Error));
			}
		}
		bool bAlreadyThere = false;
		Ids.Add(Definition->SpeciesId, &bAlreadyThere);
		if (bAlreadyThere)
		{
			OutErrors.Add(FString::Printf(TEXT("Catalog species %d: %s is listed twice."), Index, *Definition->SpeciesId.ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

#if WITH_EDITOR
EDataValidationResult UAquariaSpeciesCatalog::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	Validate(Errors);
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	return Errors.IsEmpty() ? CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid) : EDataValidationResult::Invalid;
}
#endif

#undef LOCTEXT_NAMESPACE
