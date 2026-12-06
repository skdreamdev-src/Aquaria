#include "UI/AquariaFishView.h"

#include "AquariaFishHealth.h"
#include "AquariaSimTuning.h"
#include "AquariaStocking.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Data/AquariaSpeciesDefinition.h"

#define LOCTEXT_NAMESPACE "AquariaFishView"

namespace AquariaFishViewImpl
{
	using namespace AquariaUIFormat;
	using G = FAquariaWaterGuidance;

	/** Below this hunger a fish counts as well fed. */
	constexpr double WellFedLevel = 0.35;
	/** Stress this far above or below its target counts as rising or easing. */
	constexpr double StressTrendMargin = 0.01;
	/** A health change smaller than this per day counts as steady. */
	constexpr double SteadyHealthPerDay = 0.005;
	/** Ammonia toxicity this far from 1 is worth explaining. */
	constexpr double NotableToxicityChange = 0.15;

	const FAquariaSimTuning& GetTuning(const FAquariaFishViewInput& Input)
	{
		static const FAquariaSimTuning Defaults;
		return Input.Tuning ? *Input.Tuning : Defaults;
	}

	const UAquariaSpeciesDefinition* FindSpecies(const FAquariaFishViewInput& Input, FName SpeciesId)
	{
		for (const UAquariaSpeciesDefinition* Definition : Input.Species)
		{
			if (Definition && Definition->SpeciesId == SpeciesId)
			{
				return Definition;
			}
		}
		return nullptr;
	}

	FText SpeciesName(const UAquariaSpeciesDefinition* Definition, FName SpeciesId)
	{
		return Definition && !Definition->CommonName.IsEmpty() ? Definition->CommonName : NameFromId(SpeciesId);
	}

	/** What the simulation judges a species by: the tank's table entry, else the content's values. */
	TOptional<FAquariaTankSpecies> GetTankSpecies(const FAquariaFishViewInput& Input, FName SpeciesId)
	{
		if (const FAquariaTankSpecies* Entry = Input.Tank ? Input.Tank->FindSpecies(SpeciesId) : nullptr)
		{
			return *Entry;
		}
		if (const UAquariaSpeciesDefinition* Definition = FindSpecies(Input, SpeciesId))
		{
			return Definition->MakeTankSpecies();
		}
		return TOptional<FAquariaTankSpecies>();
	}

	/** "Neon tetra 3": the fish's place among fish of its species, in the tank's order. */
	FText FishName(const FAquariaTankState& Tank, int32 FishIndex, const UAquariaSpeciesDefinition* Definition)
	{
		const FAquariaFishState& Fish = Tank.Fish[FishIndex];
		int32 Ordinal = 0;
		for (int32 Index = 0; Index <= FishIndex; ++Index)
		{
			Ordinal += Tank.Fish[Index].SpeciesId == Fish.SpeciesId ? 1 : 0;
		}
		return FText::Format(LOCTEXT("FishName", "{0} {1}"), SpeciesName(Definition, Fish.SpeciesId), FText::AsNumber(Ordinal));
	}

	/** "Neon tetra 1 (dead)": counted among the dead fish of its species. */
	FText DeadFishName(const FAquariaTankState& Tank, int32 DeadIndex, const UAquariaSpeciesDefinition* Definition)
	{
		const FAquariaDeadFish& Dead = Tank.DeadFish[DeadIndex];
		int32 Ordinal = 0;
		for (int32 Index = 0; Index <= DeadIndex; ++Index)
		{
			Ordinal += Tank.DeadFish[Index].SpeciesId == Dead.SpeciesId ? 1 : 0;
		}
		return FText::Format(LOCTEXT("DeadFishName", "{0} {1} (dead)"), SpeciesName(Definition, Dead.SpeciesId), FText::AsNumber(Ordinal));
	}

	EAquariaWaterBand HealthBand(double Health)
	{
		return !FMath::IsFinite(Health) ? EAquariaWaterBand::Unknown
			: Health >= AquariaFishView::HealthyLevel ? EAquariaWaterBand::Safe
			: Health >= AquariaFishView::PoorHealthLevel ? EAquariaWaterBand::Caution
			: EAquariaWaterBand::Danger;
	}

	/** Below the recovery threshold Safe (it recovers), up to the harm threshold Caution, above it Danger (it loses health). */
	EAquariaWaterBand StressBand(double Stress, const FAquariaSimTuning& Tuning)
	{
		return !FMath::IsFinite(Stress) ? EAquariaWaterBand::Unknown
			: Stress >= Tuning.FishStressHarmThreshold ? EAquariaWaterBand::Danger
			: Stress >= Tuning.FishStressRecoveryThreshold ? EAquariaWaterBand::Caution
			: EAquariaWaterBand::Safe;
	}

	/** One fish's needs judged against its tank. */
	struct FNeeds
	{
		EAquariaWaterBand Hunger = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Temperature = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Ph = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Social = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Water = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Health = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Stress = EAquariaWaterBand::Unknown;
		int32 SameSpecies = 0;
		int32 GroupMinimum = 1;
		FAquariaFishStressors Stressors;
		/** What harms it (the simulation's HarmCause, or its main stressor when that is unset). */
		EAquariaStressor HarmCause = EAquariaStressor::None;
		/** Its stressors are no longer harmful by themselves, but its stress, easing, still is. */
		bool bHarmEasing = false;

		EAquariaWaterBand Worst() const
		{
			EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
			for (EAquariaWaterBand B : { Hunger, Temperature, Ph, Social, Water, Health, Stress })
			{
				Band = G::Worst(Band, B);
			}
			return Band;
		}
	};

	FNeeds JudgeNeeds(const FAquariaFishViewInput& Input, const FAquariaFishState& Fish, const UAquariaSpeciesDefinition* Definition)
	{
		const FAquariaTankState& Tank = *Input.Tank;
		const FAquariaWaterState& Water = Tank.Water;
		const FAquariaSimTuning& Tuning = GetTuning(Input);
		FNeeds Needs;
		Needs.Hunger = FMath::IsFinite(Fish.Hunger)
			? (Fish.Hunger >= AquariaFishView::HungryLevel ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe)
			: EAquariaWaterBand::Unknown;
		Needs.SameSpecies = FAquariaFishHealth::CountLiving(Tank, Fish.SpeciesId);
		if (Definition)
		{
			Needs.GroupMinimum = FMath::Max(Definition->SocialGroupMinimum, 1);
			Needs.Social = Needs.GroupMinimum <= 1 ? EAquariaWaterBand::Unknown
				: Needs.SameSpecies >= Needs.GroupMinimum ? EAquariaWaterBand::Safe : EAquariaWaterBand::Caution;
		}
		if (Input.Guidance)
		{
			const FAquariaWaterGuidance& Guidance = *Input.Guidance;
			if (Definition)
			{
				Needs.Temperature = G::RateInRange(Water.TemperatureC, Definition->Sim.TemperatureC, Guidance.TemperatureMarginC);
				Needs.Ph = G::RateInRange(Water.Ph, Definition->Sim.Ph, Guidance.PhMargin);
			}
			EAquariaWaterBand Chemistry = G::RateAbove(G::GetAmmoniaMgPerL(Water), Guidance.AmmoniaCautionMgPerL, Guidance.AmmoniaDangerMgPerL);
			Chemistry = G::Worst(Chemistry, G::RateAbove(G::GetNitriteMgPerL(Water), Guidance.NitriteCautionMgPerL, Guidance.NitriteDangerMgPerL));
			Chemistry = G::Worst(Chemistry, G::RateAbove(G::GetNitrateMgPerL(Water), Guidance.NitrateCautionMgPerL, Guidance.NitrateDangerMgPerL));
			Chemistry = G::Worst(Chemistry, G::RateBelow(Water.GetDissolvedOxygenMgPerL(), Guidance.OxygenCautionMgPerL, Guidance.OxygenDangerMgPerL));
			Needs.Water = Chemistry;
		}
		Needs.Health = HealthBand(Fish.Health);
		Needs.Stress = StressBand(Fish.Stress, Tuning);
		Needs.Stressors = FAquariaFishHealth::EvaluateStressors(Tank, Fish, Tuning);
		Needs.HarmCause = Fish.HarmCause != EAquariaStressor::None ? Fish.HarmCause : Needs.Stressors.GetMain();
		Needs.bHarmEasing = Fish.HarmCause != EAquariaStressor::None && Fish.Stress >= Tuning.FishStressHarmThreshold
			&& Needs.Stressors.GetTotal() < Tuning.FishStressHarmThreshold;
		return Needs;
	}

	bool IsConcern(EAquariaWaterBand Band)
	{
		return Band == EAquariaWaterBand::Caution || Band == EAquariaWaterBand::Danger;
	}

	/** The most pressing problem in a few words, for the list. */
	FText ShortStatus(const FNeeds& Needs)
	{
		const EAquariaStressor Main = Needs.Stressors.GetMain();
		if (Needs.Stress == EAquariaWaterBand::Danger)
		{
			return Needs.HarmCause != EAquariaStressor::None
				? FText::Format(LOCTEXT("StatusLosingHealthCause", "Losing health: {0}"), AquariaFishView::StressorName(Needs.HarmCause))
				: LOCTEXT("StatusLosingHealth", "Losing health");
		}
		if (Needs.Water == EAquariaWaterBand::Danger)
		{
			return LOCTEXT("StatusWaterHarmful", "Water harmful");
		}
		if (IsConcern(Needs.Temperature))
		{
			return LOCTEXT("StatusTemperature", "Temperature unsuitable");
		}
		if (IsConcern(Needs.Ph))
		{
			return LOCTEXT("StatusPh", "pH unsuitable");
		}
		if (Needs.Stress == EAquariaWaterBand::Caution && Main != EAquariaStressor::None)
		{
			return FText::Format(LOCTEXT("StatusStressed", "Stressed: {0}"), AquariaFishView::StressorName(Main));
		}
		if (Needs.Water == EAquariaWaterBand::Caution)
		{
			return LOCTEXT("StatusWaterCaution", "Water needs attention");
		}
		if (IsConcern(Needs.Hunger))
		{
			return LOCTEXT("StatusHungry", "Hungry");
		}
		if (IsConcern(Needs.Social))
		{
			return LOCTEXT("StatusGroup", "Group too small");
		}
		if (IsConcern(Needs.Health))
		{
			return LOCTEXT("StatusRecovering", "Recovering");
		}
		return LOCTEXT("StatusWell", "Doing well");
	}

	/** What to do about a stressor, as the end of a sentence. */
	FText StressorAdvice(EAquariaStressor Stressor)
	{
		switch (Stressor)
		{
		case EAquariaStressor::Ammonia:     return LOCTEXT("AdviceAmmonia", "change some water now, and give the filter's bacteria time to establish (do not over-clean it)");
		case EAquariaStressor::Nitrite:     return LOCTEXT("AdviceNitrite", "change some water now: the filter's bacteria are not keeping up with the nitrite");
		case EAquariaStressor::Nitrate:     return LOCTEXT("AdviceNitrate", "change some water: nitrate builds up between water changes, and plants take some up");
		case EAquariaStressor::Oxygen:      return LOCTEXT("AdviceOxygen", "check the filter's flow: its stirring brings oxygen into the water");
		case EAquariaStressor::Temperature: return LOCTEXT("AdviceTemperature", "the water's temperature does not suit this species");
		case EAquariaStressor::Ph:          return LOCTEXT("AdvicePh", "the water's pH does not suit this species");
		case EAquariaStressor::Hunger:      return LOCTEXT("AdviceHunger", "feed the tank (F)");
		case EAquariaStressor::Group:       return LOCTEXT("AdviceGroup", "keep more of its kind together");
		case EAquariaStressor::Tankmates:   return LOCTEXT("AdviceTankmates", "keep it away from bigger, aggressive fish");
		default:                            return FText::GetEmpty();
		}
	}

	/** Tankmate species (living, not its own) that harass a fish of this species. */
	TArray<FText> HarassingSpecies(const FAquariaFishViewInput& Input, FName SpeciesId)
	{
		TArray<FText> Names;
		const TOptional<FAquariaTankSpecies> Own = GetTankSpecies(Input, SpeciesId);
		if (!Own.IsSet())
		{
			return Names;
		}
		TSet<FName> Seen;
		for (const FAquariaFishState& Other : Input.Tank->Fish)
		{
			if (Other.SpeciesId == SpeciesId || Seen.Contains(Other.SpeciesId))
			{
				continue;
			}
			Seen.Add(Other.SpeciesId);
			const TOptional<FAquariaTankSpecies> Mate = GetTankSpecies(Input, Other.SpeciesId);
			if (Mate.IsSet() && FAquariaFishHealth::GetHarassment(Own.GetValue(), Mate.GetValue()) > 0.0)
			{
				Names.Add(SpeciesName(FindSpecies(Input, Other.SpeciesId), Other.SpeciesId));
			}
		}
		return Names;
	}

	FText JoinNames(const TArray<FText>& Names)
	{
		FString Joined;
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			Joined += (Index > 0 ? TEXT(", ") : TEXT("")) + Names[Index].ToString();
		}
		return FText::FromString(Joined);
	}

	/** One cause of a fish's stress, with the reading behind it. */
	FAquariaFishFact StressorFact(const FAquariaFishViewInput& Input, const FAquariaFishState& Fish, EAquariaStressor Stressor, double Value)
	{
		const FAquariaTankState& Tank = *Input.Tank;
		const FAquariaWaterState& Water = Tank.Water;
		const FAquariaSimTuning& Tuning = GetTuning(Input);
		const TOptional<FAquariaTankSpecies> Species = GetTankSpecies(Input, Fish.SpeciesId);
		const FText Share = Percent(Value);
		FAquariaFishFact Fact;
		Fact.Label = FText::Format(LOCTEXT("StressorLabel", "Stress: {0}"), AquariaFishView::StressorTitle(Stressor));
		Fact.Band = StressBand(Value, Tuning);
		switch (Stressor)
		{
		case EAquariaStressor::Ammonia:
		{
			const double Factor = FAquariaFishHealth::GetAmmoniaToxicityFactor(Water.Ph, Water.TemperatureC);
			Fact.Value = FMath::Abs(Factor - 1.0) > NotableToxicityChange
				? FText::Format(LOCTEXT("StressAmmoniaFactor", "{0} · {1} mg/L of ammonia; at pH {2} and {3} °C it is {4}x as harmful as at pH {5} and {6} °C"),
					Share, Compact(G::GetAmmoniaMgPerL(Water), 2), Number(Water.Ph, 1), Number(Water.TemperatureC, 1), Compact(Factor, 1),
					Compact(FAquariaFishHealth::ReferencePh, 1), Compact(FAquariaFishHealth::ReferenceTemperatureC, 0))
				: FText::Format(LOCTEXT("StressAmmonia", "{0} · {1} mg/L of ammonia"), Share, Compact(G::GetAmmoniaMgPerL(Water), 2));
			break;
		}
		case EAquariaStressor::Nitrite:
			Fact.Value = FText::Format(LOCTEXT("StressNitrite", "{0} · {1} mg/L of nitrite"), Share, Compact(G::GetNitriteMgPerL(Water), 2));
			break;
		case EAquariaStressor::Nitrate:
			Fact.Value = FText::Format(LOCTEXT("StressNitrate", "{0} · {1} mg/L of nitrate"), Share, Compact(G::GetNitrateMgPerL(Water), 0));
			break;
		case EAquariaStressor::Oxygen:
			Fact.Value = FText::Format(LOCTEXT("StressOxygen", "{0} · only {1} mg/L of oxygen"), Share, Compact(Water.GetDissolvedOxygenMgPerL(), 1));
			break;
		case EAquariaStressor::Temperature:
			Fact.Value = Species.IsSet()
				? FText::Format(LOCTEXT("StressTemperature", "{0} · water {1} °C, outside its {2}-{3} °C"), Share, Number(Water.TemperatureC, 1),
					Compact(Species->Sim.TemperatureC.Min, 1), Compact(Species->Sim.TemperatureC.Max, 1))
				: Share;
			break;
		case EAquariaStressor::Ph:
			Fact.Value = Species.IsSet()
				? FText::Format(LOCTEXT("StressPh", "{0} · pH {1}, outside its {2}-{3}"), Share, Number(Water.Ph, 1), Compact(Species->Sim.Ph.Min, 1), Compact(Species->Sim.Ph.Max, 1))
				: Share;
			break;
		case EAquariaStressor::Hunger:
			Fact.Value = FText::Format(LOCTEXT("StressHunger", "{0} · hunger {1}"), Share, Percent(Fish.Hunger));
			break;
		case EAquariaStressor::Group:
			Fact.Value = Species.IsSet()
				? FText::Format(LOCTEXT("StressGroup", "{0} · {1} of its kind here, it needs {2}"), Share,
					FText::AsNumber(FAquariaFishHealth::CountLiving(Tank, Fish.SpeciesId)), FText::AsNumber(Species->SocialGroupMinimum))
				: Share;
			break;
		case EAquariaStressor::Tankmates:
		{
			const TArray<FText> Names = HarassingSpecies(Input, Fish.SpeciesId);
			Fact.Value = Names.IsEmpty() ? Share : FText::Format(LOCTEXT("StressTankmates", "{0} · harassed by {1}"), Share, JoinNames(Names));
			break;
		}
		default:
			Fact.Value = Share;
			break;
		}
		return Fact;
	}

	FText DietLabel(EAquariaDiet Diet)
	{
		switch (Diet)
		{
		case EAquariaDiet::Carnivore: return LOCTEXT("DietCarnivore", "Carnivore (mostly meaty food)");
		case EAquariaDiet::Herbivore: return LOCTEXT("DietHerbivore", "Herbivore (mostly plant food)");
		default:                      return LOCTEXT("DietOmnivore", "Omnivore (eats most foods)");
		}
	}

	FText TemperamentLabel(EAquariaTemperament Temperament)
	{
		switch (Temperament)
		{
		case EAquariaTemperament::SemiAggressive: return LOCTEXT("TemperamentSemi", "Semi-aggressive");
		case EAquariaTemperament::Aggressive:     return LOCTEXT("TemperamentAggressive", "Aggressive");
		default:                                  return LOCTEXT("TemperamentPeaceful", "Peaceful");
		}
	}

	FText DifficultyLabel(EAquariaCareDifficulty Difficulty)
	{
		switch (Difficulty)
		{
		case EAquariaCareDifficulty::Intermediate: return LOCTEXT("DifficultyIntermediate", "Intermediate");
		case EAquariaCareDifficulty::Advanced:     return LOCTEXT("DifficultyAdvanced", "Advanced");
		default:                                   return LOCTEXT("DifficultyBeginner", "Beginner");
		}
	}

	FText RangeText(const FAquariaToleranceRange& Range, const FText& Unit)
	{
		return FText::Format(LOCTEXT("RangeText", "tolerates {0}-{1}{3}, prefers {2}{3}"),
			Compact(Range.Min, 1), Compact(Range.Max, 1), Compact(Range.Preferred, 1), Unit);
	}

	void AddProfile(FAquariaFishDetailView& View, const UAquariaSpeciesDefinition* Definition)
	{
		if (!Definition)
		{
			View.Profile.Add({ LOCTEXT("DataLabel", "Data"), LOCTEXT("DataMissing", "No species data found for this fish.") });
			return;
		}
		View.Profile.Add({ LOCTEXT("DietLabel", "Diet"), DietLabel(Definition->Diet) });
		View.Profile.Add({ LOCTEXT("TemperamentLabel", "Temperament"), TemperamentLabel(Definition->Temperament) });
		const FText Zone = Definition->GetSwimmingZoneLabel();
		View.Profile.Add({ LOCTEXT("HabitatLabel", "Habitat"), Definition->Habitat.IsEmpty() ? Zone
			: FText::Format(LOCTEXT("HabitatValue", "{0} of the tank · {1}"), Zone, Definition->Habitat) });
		View.Profile.Add({ LOCTEXT("CareLabel", "Care level"), DifficultyLabel(Definition->CareDifficulty) });
		if (Definition->DataStatus == EAquariaDataStatus::Placeholder)
		{
			View.Profile.Add({ LOCTEXT("DataLabel", "Data"), LOCTEXT("DataPlaceholder", "Placeholder values, still to be checked against husbandry sources") });
		}
		View.CareNotes = Definition->CareNotes;
	}

	FText HealthNote(const FAquariaSimTuning& Tuning)
	{
		return FText::Format(LOCTEXT("HealthNote", "Stress comes from the water, hunger, a group too small and aggressive tankmates. Above {0} stress a fish loses health; below {1} it recovers. A fish with no health left dies, and its body rots into ammonia until it is taken out. (Simplified gameplay rules.)"),
			Percent(Tuning.FishStressHarmThreshold), Percent(Tuning.FishStressRecoveryThreshold));
	}

	void BuildDeadDetail(const FAquariaFishViewInput& Input, int32 DeadIndex, FAquariaFishDetailView& View)
	{
		const FAquariaTankState& Tank = *Input.Tank;
		const FAquariaSimTuning& Tuning = GetTuning(Input);
		const FAquariaDeadFish& Dead = Tank.DeadFish[DeadIndex];
		const UAquariaSpeciesDefinition* Definition = FindSpecies(Input, Dead.SpeciesId);
		const FText Species = SpeciesName(Definition, Dead.SpeciesId);
		View.bFound = true;
		View.bDead = true;
		View.Name = DeadFishName(Tank, DeadIndex, Definition);
		View.Species = Definition && !Definition->ScientificName.IsEmpty()
			? FText::Format(LOCTEXT("SpeciesWithScientific", "{0} · {1}"), Species, Definition->ScientificName)
			: Species;
		View.Identity = FText::Format(LOCTEXT("Identity", "Fish {0}"), FText::FromString(ShortId(Dead.FishId)));
		View.Band = EAquariaWaterBand::Danger;
		View.HealthNote = HealthNote(Tuning);

		View.Condition.Add({ LOCTEXT("DiedLabel", "Died"),
			FText::Format(LOCTEXT("DiedValue", "{0} ago, of {1}"), Duration(Tank.SimTimeSeconds - Dead.DiedAtSimSeconds), AquariaFishView::CauseOfDeath(Dead.Cause)),
			EAquariaWaterBand::Danger });
		const double FullMg = Dead.BodyMassG * 1000.0 * Tuning.FishBodyDryMassFraction;
		const double Left = FullMg > 0.0 ? FMath::Clamp(Dead.RemainingMg / FullMg, 0.0, 1.0) : 0.0;
		View.Condition.Add({ LOCTEXT("RemainsLabel", "Body"),
			FText::Format(LOCTEXT("RemainsValue", "{0} left, rotting into ammonia"), Percent(Left)),
			EAquariaWaterBand::Danger });

		View.Suggestions.Add(LOCTEXT("SuggestRemoveDead", "Take the dead fish out (Remove dead fish, in the fish panel): its body rots into ammonia and fouls the water."));
		const FText Advice = StressorAdvice(Dead.Cause);
		if (!Advice.IsEmpty())
		{
			View.Suggestions.Add(FText::Format(LOCTEXT("SuggestProtectOthers", "To protect the others: {0}."), Advice));
		}
		AddProfile(View, Definition);
	}
}

FText AquariaFishView::StressorName(EAquariaStressor Stressor)
{
	switch (Stressor)
	{
	case EAquariaStressor::Ammonia:     return LOCTEXT("NameAmmonia", "ammonia");
	case EAquariaStressor::Nitrite:     return LOCTEXT("NameNitrite", "nitrite");
	case EAquariaStressor::Nitrate:     return LOCTEXT("NameNitrate", "nitrate");
	case EAquariaStressor::Oxygen:      return LOCTEXT("NameOxygen", "low oxygen");
	case EAquariaStressor::Temperature: return LOCTEXT("NameTemperature", "temperature");
	case EAquariaStressor::Ph:          return LOCTEXT("NamePh", "pH");
	case EAquariaStressor::Hunger:      return LOCTEXT("NameHunger", "hunger");
	case EAquariaStressor::Group:       return LOCTEXT("NameGroup", "a group too small");
	case EAquariaStressor::Tankmates:   return LOCTEXT("NameTankmates", "aggressive tankmates");
	default:                            return LOCTEXT("NameNone", "nothing");
	}
}

FText AquariaFishView::StressorTitle(EAquariaStressor Stressor)
{
	switch (Stressor)
	{
	case EAquariaStressor::Ammonia:     return LOCTEXT("TitleAmmonia", "Ammonia");
	case EAquariaStressor::Nitrite:     return LOCTEXT("TitleNitrite", "Nitrite");
	case EAquariaStressor::Nitrate:     return LOCTEXT("TitleNitrate", "Nitrate");
	case EAquariaStressor::Oxygen:      return LOCTEXT("TitleOxygen", "Low oxygen");
	case EAquariaStressor::Temperature: return LOCTEXT("TitleTemperature", "Temperature");
	case EAquariaStressor::Ph:          return LOCTEXT("TitlePh", "pH");
	case EAquariaStressor::Hunger:      return LOCTEXT("TitleHunger", "Hunger");
	case EAquariaStressor::Group:       return LOCTEXT("TitleGroup", "Small group");
	case EAquariaStressor::Tankmates:   return LOCTEXT("TitleTankmates", "Tankmates");
	default:                            return LOCTEXT("TitleNone", "None");
	}
}

FText AquariaFishView::CauseOfDeath(EAquariaStressor Cause)
{
	switch (Cause)
	{
	case EAquariaStressor::Ammonia:     return LOCTEXT("CauseAmmonia", "ammonia poisoning");
	case EAquariaStressor::Nitrite:     return LOCTEXT("CauseNitrite", "nitrite poisoning");
	case EAquariaStressor::Nitrate:     return LOCTEXT("CauseNitrate", "nitrate poisoning");
	case EAquariaStressor::Oxygen:      return LOCTEXT("CauseOxygen", "lack of oxygen");
	case EAquariaStressor::Temperature: return LOCTEXT("CauseTemperature", "water too hot or too cold for it");
	case EAquariaStressor::Ph:          return LOCTEXT("CausePh", "water too acidic or too alkaline for it");
	case EAquariaStressor::Hunger:      return LOCTEXT("CauseHunger", "starvation");
	case EAquariaStressor::Group:       return LOCTEXT("CauseGroup", "the stress of living without its group");
	case EAquariaStressor::Tankmates:   return LOCTEXT("CauseTankmates", "harassment by its tankmates");
	default:                            return LOCTEXT("CauseUnknown", "unknown causes");
	}
}

TArray<FAquariaFishListEntry> AquariaFishView::BuildList(const FAquariaFishViewInput& Input)
{
	using namespace AquariaFishViewImpl;
	TArray<FAquariaFishListEntry> Entries;
	if (!Input.Tank)
	{
		return Entries;
	}
	const FAquariaTankState& Tank = *Input.Tank;
	for (int32 Index = 0; Index < Tank.Fish.Num(); ++Index)
	{
		const FAquariaFishState& Fish = Tank.Fish[Index];
		const UAquariaSpeciesDefinition* Definition = FindSpecies(Input, Fish.SpeciesId);
		const FNeeds Needs = JudgeNeeds(Input, Fish, Definition);
		FAquariaFishListEntry Entry;
		Entry.FishId = Fish.FishId;
		Entry.Name = FishName(Tank, Index, Definition);
		Entry.Status = ShortStatus(Needs);
		Entry.Band = Needs.Worst();
		Entries.Add(MoveTemp(Entry));
	}
	for (int32 Index = 0; Index < Tank.DeadFish.Num(); ++Index)
	{
		const FAquariaDeadFish& Dead = Tank.DeadFish[Index];
		FAquariaFishListEntry Entry;
		Entry.FishId = Dead.FishId;
		Entry.Name = DeadFishName(Tank, Index, FindSpecies(Input, Dead.SpeciesId));
		Entry.Status = LOCTEXT("StatusDead", "Dead");
		Entry.Band = EAquariaWaterBand::Danger;
		Entry.bDead = true;
		Entries.Add(MoveTemp(Entry));
	}
	return Entries;
}

FAquariaFishDetailView AquariaFishView::BuildDetail(const FAquariaFishViewInput& Input, const FGuid& FishId)
{
	using namespace AquariaFishViewImpl;
	FAquariaFishDetailView View;
	View.FishId = FishId;
	const int32 FishIndex = Input.Tank && FishId.IsValid()
		? Input.Tank->Fish.IndexOfByPredicate([&FishId](const FAquariaFishState& F) { return F.FishId == FishId; })
		: INDEX_NONE;
	if (FishIndex == INDEX_NONE)
	{
		const int32 DeadIndex = Input.Tank && FishId.IsValid()
			? Input.Tank->DeadFish.IndexOfByPredicate([&FishId](const FAquariaDeadFish& F) { return F.FishId == FishId; })
			: INDEX_NONE;
		if (DeadIndex != INDEX_NONE)
		{
			BuildDeadDetail(Input, DeadIndex, View);
			return View;
		}
		View.Name = LOCTEXT("NoFish", "No fish selected");
		return View;
	}

	const FAquariaTankState& Tank = *Input.Tank;
	const FAquariaSimTuning& Tuning = GetTuning(Input);
	const FAquariaFishState& Fish = Tank.Fish[FishIndex];
	const UAquariaSpeciesDefinition* Definition = FindSpecies(Input, Fish.SpeciesId);
	const FNeeds Needs = JudgeNeeds(Input, Fish, Definition);
	const FText Species = SpeciesName(Definition, Fish.SpeciesId);

	View.bFound = true;
	View.Name = FishName(Tank, FishIndex, Definition);
	View.Species = Definition && !Definition->ScientificName.IsEmpty()
		? FText::Format(LOCTEXT("SpeciesWithScientific", "{0} · {1}"), Species, Definition->ScientificName)
		: Species;
	View.Identity = FText::Format(LOCTEXT("Identity", "Fish {0}"), FText::FromString(ShortId(Fish.FishId)));
	View.Band = Needs.Worst();
	View.HealthNote = HealthNote(Tuning);
	View.bCanRehome = true;
	View.bRehomeEnabled = AquariaStocking::CanRehome(Fish, Tuning);
	View.RehomeTip = View.bRehomeEnabled
		? FText::Format(LOCTEXT("RehomeTip", "{0} leaves this aquarium for good, for a new home elsewhere. You get no coins back."), View.Name)
		: AquariaFishView::TooWeakToRehome(View.Name, Tuning);

	// Condition: health, stress and their causes, from the simulation's own rules.
	{
		const double ChangePerDay = FAquariaFishHealth::GetHealthChangePerDay(Fish.Stress, Tuning, FAquariaFishHealth::GetResilience(Fish.FishId, Tuning));
		FText HealthValue;
		if (ChangePerDay < -SteadyHealthPerDay)
		{
			const double DaysLeft = Fish.Health / -ChangePerDay;
			HealthValue = FText::Format(LOCTEXT("HealthFalling", "{0} · losing about {1} a day; at this stress it dies in about {2}"),
				Percent(Fish.Health), Percent(-ChangePerDay), Duration(DaysLeft * 86400.0));
		}
		else if (ChangePerDay > SteadyHealthPerDay && Fish.Health < 1.0)
		{
			HealthValue = FText::Format(LOCTEXT("HealthRising", "{0} · recovering about {1} a day"), Percent(Fish.Health), Percent(ChangePerDay));
		}
		else
		{
			HealthValue = FText::Format(LOCTEXT("HealthSteady", "{0} · steady"), Percent(Fish.Health));
		}
		View.Condition.Add({ LOCTEXT("HealthLabel", "Health"), HealthValue, Needs.Health });

		const double Target = Needs.Stressors.GetTotal();
		const FText Trend = Target > Fish.Stress + StressTrendMargin ? LOCTEXT("StressRising", ", rising")
			: Target < Fish.Stress - StressTrendMargin ? LOCTEXT("StressEasing", ", easing") : FText::GetEmpty();
		const FText StressWord = Needs.Stress == EAquariaWaterBand::Danger ? LOCTEXT("StressHigh", "high enough to harm it")
			: Needs.Stress == EAquariaWaterBand::Caution ? LOCTEXT("StressUneasy", "uneasy: too stressed to recover")
			: LOCTEXT("StressCalm", "calm");
		View.Condition.Add({ LOCTEXT("StressLabel", "Stress"), FText::Format(LOCTEXT("StressValue", "{0} · {1}{2}"), Percent(Fish.Stress), StressWord, Trend), Needs.Stress });

		TArray<TPair<EAquariaStressor, double>> Causes;
		for (const EAquariaStressor Stressor : FAquariaFishStressors::All())
		{
			const double Value = Needs.Stressors.Get(Stressor);
			if (Value >= AquariaFishView::ListedStressor)
			{
				Causes.Emplace(Stressor, Value);
			}
		}
		// Largest first; ties keep the display order.
		Causes.StableSort([](const TPair<EAquariaStressor, double>& A, const TPair<EAquariaStressor, double>& B) { return A.Value > B.Value; });
		for (int32 Index = 0; Index < FMath::Min(Causes.Num(), AquariaFishView::MaxListedStressors); ++Index)
		{
			View.Condition.Add(StressorFact(Input, Fish, Causes[Index].Key, Causes[Index].Value));
		}
		if (Causes.IsEmpty())
		{
			View.Condition.Add({ LOCTEXT("NoStressLabel", "Stress causes"), Needs.bHarmEasing
				? FText::Format(LOCTEXT("NoStressEasingValue", "None now: its stress from {0} is still easing"), StressorName(Needs.HarmCause))
				: LOCTEXT("NoStressValue", "None: its water, food, group and tankmates all suit it"), EAquariaWaterBand::Safe });
		}
	}

	// Temperature and pH as this species judges them, rounded so the number agrees with its band.
	FText ShownTemperature = Number(Tank.Water.TemperatureC, 1);
	FText ShownPh = Number(Tank.Water.Ph, 1);
	if (Definition && Input.Guidance)
	{
		const FAquariaWaterGuidance& Guidance = *Input.Guidance;
		ShownTemperature = NumberForBand(Tank.Water.TemperatureC, 1,
			[&](double Value) { return FAquariaWaterGuidance::RateInRange(Value, Definition->Sim.TemperatureC, Guidance.TemperatureMarginC); });
		ShownPh = NumberForBand(Tank.Water.Ph, 1,
			[&](double Value) { return FAquariaWaterGuidance::RateInRange(Value, Definition->Sim.Ph, Guidance.PhMargin); });
	}

	// Needs.
	{
		const FText HungerWord = Fish.Hunger >= AquariaFishView::HungryLevel ? LOCTEXT("Hungry", "hungry")
			: Fish.Hunger >= WellFedLevel ? LOCTEXT("Peckish", "peckish") : LOCTEXT("WellFed", "well fed");
		View.Needs.Add({ LOCTEXT("HungerLabel", "Hunger"), FText::Format(LOCTEXT("HungerValue", "{0} ({1})"), Percent(Fish.Hunger), HungerWord), Needs.Hunger });

		const FText Size = Definition
			? FText::Format(LOCTEXT("SizeValue", "{0} g · adults reach about {1} cm"), Compact(Fish.BodyMassG, 2), Compact(Definition->AdultLengthCm, 1))
			: FText::Format(LOCTEXT("SizeValueNoSpecies", "{0} g"), Compact(Fish.BodyMassG, 2));
		View.Needs.Add({ LOCTEXT("SizeLabel", "Size"), Size, EAquariaWaterBand::Unknown });

		if (Definition)
		{
			View.Needs.Add({ LOCTEXT("TemperatureLabel", "Temperature"),
				FText::Format(LOCTEXT("TemperatureValue", "Water {0} °C · {1}"), ShownTemperature, RangeText(Definition->Sim.TemperatureC, LOCTEXT("DegreesC", " °C"))),
				Needs.Temperature });
			View.Needs.Add({ LOCTEXT("PhLabel", "pH"),
				FText::Format(LOCTEXT("PhValue", "Water {0} · {1}"), ShownPh, RangeText(Definition->Sim.Ph, FText::GetEmpty())),
				Needs.Ph });
			View.Needs.Add({ LOCTEXT("GroupLabel", "Group"),
				Needs.GroupMinimum > 1
					? FText::Format(LOCTEXT("GroupValue", "{0} of its kind here · needs a group of {1} or more"), FText::AsNumber(Needs.SameSpecies), FText::AsNumber(Needs.GroupMinimum))
					: FText::Format(LOCTEXT("GroupValueSolo", "{0} of its kind here · does not need a group"), FText::AsNumber(Needs.SameSpecies)),
				Needs.Social });
		}
		View.Needs.Add({ LOCTEXT("WaterLabel", "Water quality"),
			Needs.Water == EAquariaWaterBand::Safe ? LOCTEXT("WaterGood", "Ammonia, nitrite, nitrate and oxygen are fine")
				: LOCTEXT("WaterConcern", "Needs attention: see the water panel"),
			Needs.Water });
	}

	AddProfile(View, Definition);

	// Suggestions, most urgent first.
	if (Needs.Stress == EAquariaWaterBand::Danger && Needs.bHarmEasing)
	{
		View.Suggestions.Add(FText::Format(LOCTEXT("SuggestHarmEasing", "Its stress from {0} is easing, but it keeps losing health until its stress falls below {1}. Keep its water as it is now."),
			StressorName(Needs.HarmCause), Percent(Tuning.FishStressHarmThreshold)));
	}
	else if (Needs.Stress == EAquariaWaterBand::Danger && Needs.HarmCause != EAquariaStressor::None)
	{
		View.Suggestions.Add(FText::Format(LOCTEXT("SuggestLosingHealth", "It is losing health, mostly from {0}: {1}."), StressorName(Needs.HarmCause), StressorAdvice(Needs.HarmCause)));
	}
	if (IsConcern(Needs.Water))
	{
		View.Suggestions.Add(LOCTEXT("SuggestWater", "The water needs attention: open the water panel for what to do."));
	}
	if (Definition && IsConcern(Needs.Temperature))
	{
		View.Suggestions.Add(FText::Format(LOCTEXT("SuggestTemperature", "The water is {0} °C; this species tolerates {1}-{2} °C."),
			ShownTemperature, Compact(Definition->Sim.TemperatureC.Min, 1), Compact(Definition->Sim.TemperatureC.Max, 1)));
	}
	if (Definition && IsConcern(Needs.Ph))
	{
		View.Suggestions.Add(FText::Format(LOCTEXT("SuggestPh", "The pH is {0}; this species tolerates {1}-{2}. The water panel says what moves it."),
			ShownPh, Compact(Definition->Sim.Ph.Min, 1), Compact(Definition->Sim.Ph.Max, 1)));
	}
	if (IsConcern(Needs.Hunger))
	{
		View.Suggestions.Add(LOCTEXT("SuggestFeed", "This fish is hungry: feed the tank (F)."));
	}
	if (IsConcern(Needs.Social))
	{
		View.Suggestions.Add(FText::Format(LOCTEXT("SuggestGroup", "This species feels secure in a group of {0} or more; the tank has {1}."),
			FText::AsNumber(Needs.GroupMinimum), FText::AsNumber(Needs.SameSpecies)));
	}
	if (Needs.Stressors.Tankmates >= AquariaFishView::ListedStressor)
	{
		const TArray<FText> Names = HarassingSpecies(Input, Fish.SpeciesId);
		View.Suggestions.Add(Names.IsEmpty() ? LOCTEXT("SuggestTankmates", "Aggressive tankmates harass it: keep it with peaceful fish of its size.")
			: FText::Format(LOCTEXT("SuggestTankmatesNamed", "{0} harass it: keep it with peaceful fish of its size."), JoinNames(Names)));
	}
	return View;
}

FText AquariaFishView::DietLabel(EAquariaDiet Diet)
{
	return AquariaFishViewImpl::DietLabel(Diet);
}

FText AquariaFishView::TemperamentLabel(EAquariaTemperament Temperament)
{
	return AquariaFishViewImpl::TemperamentLabel(Temperament);
}

FText AquariaFishView::DifficultyLabel(EAquariaCareDifficulty Difficulty)
{
	return AquariaFishViewImpl::DifficultyLabel(Difficulty);
}

FAquariaFishCompatibilityView AquariaFishView::BuildCompatibility(const FAquariaFishViewInput& Input)
{
	using namespace AquariaFishViewImpl;
	FAquariaFishCompatibilityView View;
	if (!Input.Tank || Input.Tank->Fish.IsEmpty())
	{
		View.Summary = LOCTEXT("CompatNoFish", "No living fish to compare.");
		return View;
	}
	const FAquariaTankState& Tank = *Input.Tank;
	const FAquariaSimTuning& Tuning = GetTuning(Input);

	// The living species, in the tank's order, with what the simulation judges them by.
	struct FKind
	{
		FName SpeciesId;
		FText Name;
		const UAquariaSpeciesDefinition* Definition = nullptr;
		TOptional<FAquariaTankSpecies> Spec;
		int32 Count = 0;
	};
	TArray<FKind> Kinds;
	for (const FAquariaFishState& Fish : Tank.Fish)
	{
		FKind* Kind = Kinds.FindByPredicate([&Fish](const FKind& K) { return K.SpeciesId == Fish.SpeciesId; });
		if (!Kind)
		{
			Kind = &Kinds.AddDefaulted_GetRef();
			Kind->SpeciesId = Fish.SpeciesId;
			Kind->Definition = FindSpecies(Input, Fish.SpeciesId);
			Kind->Name = SpeciesName(Kind->Definition, Fish.SpeciesId);
			Kind->Spec = GetTankSpecies(Input, Fish.SpeciesId);
		}
		++Kind->Count;
	}
	TArray<const FKind*> Known;
	for (const FKind& Kind : Kinds)
	{
		if (Kind.Spec.IsSet())
		{
			Known.Add(&Kind);
		}
	}

	// A range every species tolerates (temperature, pH).
	auto AddSharedRange = [&View, &Known](const FText& Label, double Water, const FText& Unit, int32 Decimals,
		TFunctionRef<const FAquariaToleranceRange&(const FAquariaTankSpecies&)> Range)
	{
		if (Known.IsEmpty())
		{
			return;
		}
		double Low = -TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Max();
		// The species that needs the most and the one that bears the least.
		const FKind* NeedsMost = nullptr;
		const FKind* BearsLeast = nullptr;
		for (const FKind* Kind : Known)
		{
			const FAquariaToleranceRange& R = Range(Kind->Spec.GetValue());
			if (R.Min > Low)
			{
				Low = R.Min;
				NeedsMost = Kind;
			}
			if (R.Max < High)
			{
				High = R.Max;
				BearsLeast = Kind;
			}
		}
		FAquariaFishFact Fact;
		Fact.Label = Label;
		if (Low > High)
		{
			Fact.Band = EAquariaWaterBand::Danger;
			Fact.Value = FText::Format(LOCTEXT("CompatRangeNone", "No level suits every species: {0} needs at least {1}{3}, {4} at most {2}{3}"),
				NeedsMost->Name, Compact(Low, Decimals), Compact(High, Decimals), Unit, BearsLeast->Name);
		}
		else
		{
			const bool bInside = Water >= Low && Water <= High;
			Fact.Band = bInside ? EAquariaWaterBand::Safe : EAquariaWaterBand::Caution;
			Fact.Value = FText::Format(Known.Num() > 1
					? LOCTEXT("CompatRangeShared", "All species tolerate {0}-{1}{3}; the water is {2}{3}")
					: LOCTEXT("CompatRangeOne", "It tolerates {0}-{1}{3}; the water is {2}{3}"),
				Compact(Low, Decimals), Compact(High, Decimals), Number(Water, Decimals), Unit);
		}
		View.Facts.Add(Fact);
	};
	AddSharedRange(LOCTEXT("CompatTemperature", "Temperature"), Tank.Water.TemperatureC, LOCTEXT("CompatDegrees", " °C"), 1,
		[](const FAquariaTankSpecies& Spec) -> const FAquariaToleranceRange& { return Spec.Sim.TemperatureC; });
	AddSharedRange(LOCTEXT("CompatPh", "pH"), Tank.Water.Ph, FText::GetEmpty(), 1,
		[](const FAquariaTankSpecies& Spec) -> const FAquariaToleranceRange& { return Spec.Sim.Ph; });

	// Groups.
	{
		FString Groups;
		bool bShort = false;
		for (const FKind* Kind : Known)
		{
			const int32 Minimum = Kind->Spec->SocialGroupMinimum;
			if (Minimum > 1)
			{
				Groups += (Groups.IsEmpty() ? TEXT("") : TEXT(", ")) + FText::Format(LOCTEXT("CompatGroupEntry", "{0} {1} of {2}"), Kind->Name, FText::AsNumber(Kind->Count), FText::AsNumber(Minimum)).ToString();
				bShort = bShort || Kind->Count < Minimum;
			}
		}
		View.Facts.Add({ LOCTEXT("CompatGroups", "Groups"),
			Groups.IsEmpty() ? LOCTEXT("CompatNoGroups", "No species here needs a group") : FText::FromString(Groups),
			Groups.IsEmpty() ? EAquariaWaterBand::Unknown : bShort ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe });
	}

	// Temperament and size: who harasses whom (the simulation's own rule).
	{
		FString Pairs;
		double Worst = 0.0;
		for (const FKind* Victim : Known)
		{
			for (const FKind* Bully : Known)
			{
				if (Victim == Bully)
				{
					continue;
				}
				const double Harassment = FAquariaFishHealth::GetHarassment(Victim->Spec.GetValue(), Bully->Spec.GetValue());
				if (Harassment > 0.0)
				{
					Pairs += (Pairs.IsEmpty() ? TEXT("") : TEXT("; ")) + FText::Format(LOCTEXT("CompatHarassPair", "{0} harass {1}"), Bully->Name, Victim->Name).ToString();
					Worst = FMath::Max(Worst, Harassment * Tuning.FishTankmateStressMax);
				}
			}
		}
		View.Facts.Add({ LOCTEXT("CompatTemperament", "Temperament"),
			Pairs.IsEmpty() ? (Known.Num() > 1 ? LOCTEXT("CompatPeaceful", "They leave each other alone") : LOCTEXT("CompatAlone", "No other species to clash with"))
				: FText::FromString(Pairs),
			Pairs.IsEmpty() ? EAquariaWaterBand::Safe : Worst >= Tuning.FishStressHarmThreshold ? EAquariaWaterBand::Danger : EAquariaWaterBand::Caution });
	}

	// Swimming zones: where each species lives in the tank (a plain fact).
	{
		FString Zones;
		for (const FKind& Kind : Kinds)
		{
			if (Kind.Definition)
			{
				Zones += (Zones.IsEmpty() ? TEXT("") : TEXT(", ")) + FText::Format(LOCTEXT("CompatZoneEntry", "{0}: {1}"), Kind.Name, Kind.Definition->GetSwimmingZoneLabel()).ToString();
			}
		}
		if (!Zones.IsEmpty())
		{
			View.Facts.Add({ LOCTEXT("CompatZones", "Swimming zones"), FText::FromString(Zones), EAquariaWaterBand::Unknown });
		}
	}

	for (const FAquariaFishFact& Fact : View.Facts)
	{
		View.Band = G::Worst(View.Band, Fact.Band);
	}
	View.Summary = View.Band == EAquariaWaterBand::Danger ? LOCTEXT("CompatSummaryDanger", "Some of these species cannot live well together")
		: View.Band == EAquariaWaterBand::Caution ? LOCTEXT("CompatSummaryCaution", "Some needs here are not met")
		: Known.Num() > 1 ? LOCTEXT("CompatSummaryGood", "These species suit each other and the tank")
		: LOCTEXT("CompatSummaryOne", "The tank suits its species");
	return View;
}

FAquariaFishSummaryView AquariaFishView::BuildSummary(const FAquariaFishViewInput& Input)
{
	using namespace AquariaFishViewImpl;
	FAquariaFishSummaryView Summary;
	if (!Input.Tank)
	{
		return Summary;
	}
	Summary.Living = Input.Tank->Fish.Num();
	Summary.Dead = Input.Tank->DeadFish.Num();
	Summary.Band = Summary.Living > 0 ? EAquariaWaterBand::Safe : EAquariaWaterBand::Unknown;
	for (const FAquariaFishListEntry& Entry : BuildList(Input))
	{
		if (!Entry.bDead)
		{
			Summary.NeedCare += IsConcern(Entry.Band) ? 1 : 0;
			Summary.Band = G::Worst(Summary.Band, Entry.Band);
		}
	}
	if (Summary.Dead > 0)
	{
		Summary.Band = EAquariaWaterBand::Danger;
		Summary.ChipLabel = FText::Format(LOCTEXT("ChipDead", "Fish {0} · {1} dead"), FText::AsNumber(Summary.Living), FText::AsNumber(Summary.Dead));
		Summary.DeadAdvice = Summary.Dead == 1
			? LOCTEXT("DeadAdviceOne", "A dead fish is in the tank: take it out before it rots into ammonia.")
			: FText::Format(LOCTEXT("DeadAdviceMany", "{0} dead fish are in the tank: take them out before they rot into ammonia."), FText::AsNumber(Summary.Dead));
		Summary.bCanRemoveDead = true;
	}
	else
	{
		Summary.ChipLabel = Summary.NeedCare > 0
			? FText::Format(LOCTEXT("ChipCare", "Fish {0} · {1} need care"), FText::AsNumber(Summary.Living), FText::AsNumber(Summary.NeedCare))
			: FText::Format(LOCTEXT("ChipFish", "Fish {0}"), FText::AsNumber(Summary.Living));
	}
	return Summary;
}

FText AquariaFishView::TooWeakToRehome(const FText& Name, const FAquariaSimTuning& Tuning)
{
	return FText::Format(LOCTEXT("TooWeakToRehome", "{0} is too weak to move: only a fish at {1} health or more can be rehomed. Nurse it back first."),
		Name, AquariaUIFormat::Percent(Tuning.FishRehomeMinHealth));
}

#undef LOCTEXT_NAMESPACE
