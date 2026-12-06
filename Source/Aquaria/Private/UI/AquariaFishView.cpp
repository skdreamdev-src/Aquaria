#include "UI/AquariaFishView.h"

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

	/** One fish's needs judged against its tank. */
	struct FNeeds
	{
		EAquariaWaterBand Hunger = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Temperature = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Ph = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Social = EAquariaWaterBand::Unknown;
		EAquariaWaterBand Water = EAquariaWaterBand::Unknown;
		int32 SameSpecies = 0;
		int32 GroupMinimum = 1;

		EAquariaWaterBand Worst() const
		{
			EAquariaWaterBand Band = EAquariaWaterBand::Unknown;
			for (EAquariaWaterBand B : { Hunger, Temperature, Ph, Social, Water })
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
		FNeeds Needs;
		Needs.Hunger = FMath::IsFinite(Fish.Hunger)
			? (Fish.Hunger >= AquariaFishView::HungryLevel ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe)
			: EAquariaWaterBand::Unknown;
		for (const FAquariaFishState& Other : Tank.Fish)
		{
			Needs.SameSpecies += Other.SpeciesId == Fish.SpeciesId ? 1 : 0;
		}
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
		return Needs;
	}

	bool IsConcern(EAquariaWaterBand Band)
	{
		return Band == EAquariaWaterBand::Caution || Band == EAquariaWaterBand::Danger;
	}

	/** The most pressing need in a few words, for the list. */
	FText ShortStatus(const FNeeds& Needs)
	{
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
		return LOCTEXT("StatusWell", "Doing well");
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
		View.Name = LOCTEXT("NoFish", "No fish selected");
		return View;
	}

	const FAquariaTankState& Tank = *Input.Tank;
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
	View.HealthNote = LOCTEXT("HealthNote", "Health and stress are not simulated yet; the needs above are what will affect them.");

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

	// Profile.
	if (Definition)
	{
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
	else
	{
		View.Profile.Add({ LOCTEXT("DataLabel", "Data"), LOCTEXT("DataMissing", "No species data found for this fish.") });
	}

	// Suggestions, most urgent first.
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
		View.Suggestions.Add(FText::Format(LOCTEXT("SuggestPh", "The pH is {0}; this species tolerates {1}-{2}."),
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
	return View;
}

#undef LOCTEXT_NAMESPACE
