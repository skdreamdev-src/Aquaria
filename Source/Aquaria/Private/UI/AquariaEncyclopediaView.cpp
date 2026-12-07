#include "UI/AquariaEncyclopediaView.h"

#include "AquariaCycling.h"
#include "AquariaFishHealth.h"
#include "AquariaSimTuning.h"
#include "AquariaStocking.h"
#include "AquariaTankState.h"
#include "Data/AquariaSpeciesDefinition.h"
#include "UI/AquariaUnlockView.h"
#include "UI/AquariaPriceView.h"

#define LOCTEXT_NAMESPACE "AquariaEncyclopediaView"

namespace AquariaEncyclopediaViewImpl
{
	using namespace AquariaUIFormat;
	using G = FAquariaWaterGuidance;

	/** Adult length bounds of the size filter, cm. */
	constexpr double SmallBelowCm = 5.0;
	constexpr double LargeFromCm = 10.0;

	template <typename EnumType>
	TOptional<EnumType> NextOf(const TOptional<EnumType>& Current, EnumType Last)
	{
		if (!Current.IsSet())
		{
			return EnumType(0);
		}
		if (Current.GetValue() == Last)
		{
			return TOptional<EnumType>();
		}
		return EnumType(static_cast<uint8>(Current.GetValue()) + 1);
	}

	FText RangeText(const FAquariaToleranceRange& Range, const FText& Unit, int32 Decimals)
	{
		return FText::Format(LOCTEXT("Range", "{0}-{1}{3} (best {2}{3})"), Compact(Range.Min, Decimals), Compact(Range.Max, Decimals), Compact(Range.Preferred, Decimals), Unit);
	}

	FText WaterTypeLabel(EAquariaWaterType Type)
	{
		switch (Type)
		{
		case EAquariaWaterType::Brackish: return LOCTEXT("Brackish", "Brackish");
		case EAquariaWaterType::Marine:   return LOCTEXT("Marine", "Marine");
		default:                          return LOCTEXT("Freshwater", "Freshwater");
		}
	}

	FText SpeciesName(const UAquariaSpeciesDefinition* Definition, FName SpeciesId)
	{
		return Definition && !Definition->CommonName.IsEmpty() ? Definition->CommonName : NameFromId(SpeciesId);
	}

	/** A stocking load as a percentage, past 100% when overstocked: 1.3 -> "130%". */
	FText LoadPercent(double Load)
	{
		return FText::Format(LOCTEXT("LoadPercent", "{0}%"), Number(100.0 * (FMath::IsFinite(Load) ? FMath::Max(Load, 0.0) : 0.0), 0));
	}

	/** A living species of the tank in view: its simulation values and how many live. */
	struct FTankmate
	{
		FName SpeciesId;
		FText Name;
		const FAquariaTankSpecies* Spec = nullptr;
		int32 Count = 0;
	};

	void AddFacts(FAquariaSpeciesEntryView& Entry, const UAquariaSpeciesDefinition& Species)
	{
		const FAquariaSpeciesSimSpec& Sim = Species.Sim;
		Entry.Facts.Add({ LOCTEXT("SizeLabel", "Adult size"), FText::Format(LOCTEXT("SizeValue", "{0} cm"), Compact(Species.AdultLengthCm, 1)) });
		Entry.Facts.Add({ LOCTEXT("DietLabel", "Diet"), AquariaFishView::DietLabel(Species.Diet) });
		Entry.Facts.Add({ LOCTEXT("TemperamentLabel", "Temperament"), AquariaFishView::TemperamentLabel(Species.Temperament) });
		Entry.Facts.Add({ LOCTEXT("GroupLabel", "Group"), Species.SocialGroupMinimum > 1
			? FText::Format(LOCTEXT("GroupValue", "{0} or more together"), FText::AsNumber(Species.SocialGroupMinimum))
			: LOCTEXT("GroupAlone", "Can be kept alone") });
		Entry.Facts.Add({ LOCTEXT("CareLabel", "Care level"), AquariaFishView::DifficultyLabel(Species.CareDifficulty) });
		Entry.Facts.Add({ LOCTEXT("ZoneLabel", "Swims"), Species.GetSwimmingZoneLabel() });
		Entry.Facts.Add({ LOCTEXT("TemperatureLabel", "Temperature"), RangeText(Sim.TemperatureC, LOCTEXT("DegreesUnit", " °C"), 1) });
		Entry.Facts.Add({ LOCTEXT("PhLabel", "pH"), RangeText(Sim.Ph, FText::GetEmpty(), 1) });
		Entry.Facts.Add({ LOCTEXT("WaterLabel", "Water"), WaterTypeLabel(Species.WaterType) });
	}

	/** Above this many, the bacteria fact says "many more" rather than a count. */
	constexpr int32 ManyFish = 99;

	/**
	 * The tank's cycle (M33) for one more of a species: whether its filter's bacteria are ready,
	 * and how many more of it they take.
	 */
	FAquariaFishFact BacteriaFact(const FAquariaCycleStatus& Cycle, const UAquariaSpeciesDefinition& Species, const FAquariaSimTuning& Tuning, bool bHasFish)
	{
		FAquariaFishFact Fact;
		Fact.Label = LOCTEXT("FitBacteria", "Filter bacteria");
		// A filter that is not running: its bacteria convert nothing, whatever their stage.
		if (Cycle.Stage != EAquariaCycleStage::NoMedia && !Cycle.bFiltering)
		{
			Fact.Value = LOCTEXT("FitBacteriaStopped", "Its filter is not running: nothing converts its waste now (Filtration panel)");
			Fact.Band = EAquariaWaterBand::Danger;
			return Fact;
		}
		switch (Cycle.Stage)
		{
		case EAquariaCycleStage::NoMedia:
			Fact.Value = LOCTEXT("FitBacteriaNone", "No filter media for bacteria: nothing would turn its waste into nitrate");
			Fact.Band = EAquariaWaterBand::Danger;
			break;
		case EAquariaCycleStage::Ammonia:
		case EAquariaCycleStage::Nitrite:
			Fact.Value = FText::Format(LOCTEXT("FitBacteriaCycling", "Still cycling ({0} of the way): ammonia and nitrite would harm it (Tanks panel)"), Percent(Cycle.GetProgress()));
			Fact.Band = EAquariaWaterBand::Danger;
			break;
		case EAquariaCycleStage::CatchingUp:
			Fact.Value = LOCTEXT("FitBacteriaCatchingUp", "Catching up with the waste: ammonia or nitrite reads high now");
			Fact.Band = EAquariaWaterBand::Caution;
			break;
		case EAquariaCycleStage::Cycled:
		default:
		{
			// Bacteria grow to the waste they get: with fish in, they grow to them; an empty tank's
			// grow to its food, so a fish too large for them needs smaller ones first, or more food.
			const int32 Room = AquariaCycling::GetRoomForFish(Cycle, Species.Sim.AdultBodyMassG, Tuning);
			Fact.Value = Room > ManyFish ? LOCTEXT("FitBacteriaMany", "Take the waste of many more of these now")
				: Room > 0 ? FText::Format(LOCTEXT("FitBacteriaRoom", "Take the waste of about {0} more of these now"), FText::AsNumber(Room))
				: bHasFish ? LOCTEXT("FitBacteriaFull", "Take no more waste now: wait until they grow to the fish here")
				: LOCTEXT("FitBacteriaTooLarge", "Take less than one of these now: start with smaller fish, or feed the tank more for a while so they grow");
			Fact.Band = Room > 0 ? EAquariaWaterBand::Safe : EAquariaWaterBand::Caution;
			break;
		}
		}
		return Fact;
	}

	/**
	 * The species' fit in the tank in view: the water now, tankmates both ways (the simulation's
	 * rules), its group, the stocking and the filter's bacteria (the tank's cycle, M33). Returns the
	 * fit without the stocking and the bacteria, the species' own verdict, for the buy buttons
	 * (which judge those for what they buy).
	 */
	EAquariaWaterBand AddFit(FAquariaSpeciesEntryView& Entry, const UAquariaSpeciesDefinition& Species, const FAquariaTankState& Tank, TConstArrayView<FTankmate> Tankmates, const FAquariaSimTuning& Tuning,
		const FAquariaCycleStatus& Cycle)
	{
		const FAquariaTankSpecies Candidate = Species.MakeTankSpecies();
		const FAquariaWaterState& Water = Tank.Water;

		// Simplified: every aquarium holds fresh water.
		if (Species.WaterType != EAquariaWaterType::Freshwater)
		{
			Entry.FitFacts.Add({ LOCTEXT("FitWaterType", "Water type"),
				FText::Format(LOCTEXT("FitWaterTypeValue", "{0}: this aquarium holds fresh water"), WaterTypeLabel(Species.WaterType)), EAquariaWaterBand::Danger });
		}

		const bool bWarmEnough = Candidate.Sim.TemperatureC.Contains(Water.TemperatureC);
		Entry.FitFacts.Add({ LOCTEXT("FitTemperature", "Temperature"),
			FText::Format(LOCTEXT("FitTemperatureValue", "{0} °C here (needs {1}-{2} °C)"), Compact(Water.TemperatureC, 1), Compact(Candidate.Sim.TemperatureC.Min, 1), Compact(Candidate.Sim.TemperatureC.Max, 1)),
			bWarmEnough ? EAquariaWaterBand::Safe : EAquariaWaterBand::Danger });

		const bool bPhInRange = Candidate.Sim.Ph.Contains(Water.Ph);
		Entry.FitFacts.Add({ LOCTEXT("FitPh", "pH"),
			FText::Format(LOCTEXT("FitPhValue", "{0} here (needs {1}-{2})"), Compact(Water.Ph, 1), Compact(Candidate.Sim.Ph.Min, 1), Compact(Candidate.Sim.Ph.Max, 1)),
			bPhInRange ? EAquariaWaterBand::Safe : EAquariaWaterBand::Danger });

		// Tankmates: who would harass whom, judged as the fish panel does.
		{
			TArray<FString> Pairs;
			double Worst = 0.0;
			for (const FTankmate& Mate : Tankmates)
			{
				if (!Mate.Spec || Mate.SpeciesId == Species.SpeciesId)
				{
					continue;
				}
				const double Suffers = FAquariaFishHealth::GetHarassment(Candidate, *Mate.Spec);
				const double Gives = FAquariaFishHealth::GetHarassment(*Mate.Spec, Candidate);
				if (Suffers > 0.0)
				{
					Pairs.Add(FText::Format(LOCTEXT("FitHarassedBy", "{0} would harass it"), Mate.Name).ToString());
				}
				if (Gives > 0.0)
				{
					Pairs.Add(FText::Format(LOCTEXT("FitHarasses", "it would harass the {0}"), Mate.Name).ToString());
				}
				Worst = FMath::Max(Worst, FMath::Max(Suffers, Gives) * Tuning.FishTankmateStressMax);
			}
			const bool bNoMates = !Tankmates.ContainsByPredicate([&Species](const FTankmate& Mate) { return Mate.SpeciesId != Species.SpeciesId; });
			Entry.FitFacts.Add({ LOCTEXT("FitTankmates", "Tankmates"),
				!Pairs.IsEmpty() ? FText::FromString(FString::Join(Pairs, TEXT("; ")))
				: bNoMates ? LOCTEXT("FitNoMates", "No other fish here")
				: LOCTEXT("FitPeaceful", "Gets along with the fish here"),
				Pairs.IsEmpty() ? EAquariaWaterBand::Safe : Worst >= Tuning.FishStressHarmThreshold ? EAquariaWaterBand::Danger : EAquariaWaterBand::Caution });
		}

		// Its group: how many it needs, and how many already live here.
		if (Species.SocialGroupMinimum > 1)
		{
			Entry.FitFacts.Add({ LOCTEXT("FitGroup", "Group"),
				Entry.InTank > 0
					? FText::Format(LOCTEXT("FitGroupHere", "{0} live here; it needs {1} or more"), FText::AsNumber(Entry.InTank), FText::AsNumber(Species.SocialGroupMinimum))
					: FText::Format(LOCTEXT("FitGroupNew", "Needs {0} or more together"), FText::AsNumber(Species.SocialGroupMinimum)),
				Entry.InTank > 0 && Entry.InTank < Species.SocialGroupMinimum ? EAquariaWaterBand::Caution : EAquariaWaterBand::Unknown });
		}

		EAquariaWaterBand WithoutStocking = EAquariaWaterBand::Unknown;
		for (const FAquariaFishFact& Fact : Entry.FitFacts)
		{
			WithoutStocking = G::Worst(WithoutStocking, Fact.Band);
		}

		// Stocking (M21): how full the aquarium would be with one more, by the rule of thumb.
		Entry.Fit = WithoutStocking;
		if (AquariaStocking::GetCapacityCm(Tank, Tuning) > 0.0)
		{
			const double After = AquariaStocking::GetLoad(Tank, Tuning, Species.AdultLengthCm);
			FAquariaFishFact& Stocking = Entry.FitFacts.Add_GetRef({ LOCTEXT("FitStocking", "Stocking"),
				FText::Format(LOCTEXT("FitStockingValue", "{0} stocked now, {1} with one more"), LoadPercent(AquariaStocking::GetLoad(Tank, Tuning)), LoadPercent(After)),
				AquariaStocking::GetBand(After) });
			Entry.Fit = G::Worst(Entry.Fit, Stocking.Band);
		}
		const FAquariaFishFact& Bacteria = Entry.FitFacts.Add_GetRef(BacteriaFact(Cycle, Species, Tuning, !Tank.Fish.IsEmpty()));
		Entry.Fit = G::Worst(Entry.Fit, Bacteria.Band);
		Entry.FitSummary = Entry.Fit == EAquariaWaterBand::Danger ? LOCTEXT("FitDanger", "Unsuitable for this aquarium now")
			: Entry.Fit == EAquariaWaterBand::Caution ? LOCTEXT("FitCaution", "Possible here, with care")
			: LOCTEXT("FitSafe", "Suits this aquarium");
		Entry.FitLabel = Entry.Fit == EAquariaWaterBand::Danger ? LOCTEXT("FitDangerWord", "Unsuitable")
			: Entry.Fit == EAquariaWaterBand::Caution ? LOCTEXT("FitCautionWord", "With care")
			: LOCTEXT("FitSafeWord", "Suits");
		return WithoutStocking;
	}

	/**
	 * The buy buttons (M21): one fish, and the rest of its group for a schooling species short of
	 * it. Each says how stocked the aquarium would be, and asks for confirmation when the species
	 * would not suit it (SpeciesFit, AddFit's verdict without the stocking), the purchase would
	 * overstock it, or its filter's bacteria are not ready for them (M33: not cycled, catching up,
	 * or more waste than they take now). Runs after AddFit.
	 */
	void AddBuys(FAquariaSpeciesEntryView& Entry, const UAquariaSpeciesDefinition& Species, EAquariaWaterBand SpeciesFit, const FAquariaTankState& Tank, const FAquariaSimTuning& Tuning,
		const FAquariaCycleStatus& Cycle, const FAquariaEconomyState* Economy, const FAquariaUnlockView& Lock)
	{
		const FAquariaPriceView Each = AquariaPriceView::Make(Species.PriceCoins, Economy);
		Entry.PriceLine = Species.PriceCoins > 0 ? FText::Format(LOCTEXT("PriceEach", "{0} a fish"), Each.Text) : Each.Text;

		TArray<int32, TInlineAllocator<2>> Counts;
		Counts.Add(1);
		const int32 ToCompleteGroup = Species.SocialGroupMinimum - Entry.InTank;
		if (ToCompleteGroup > 1)
		{
			Counts.Add(ToCompleteGroup);
		}
		const int32 Room = AquariaStocking::GetRoomForFish(Tank);
		const bool bHasCapacity = AquariaStocking::GetCapacityCm(Tank, Tuning) > 0.0;
		const int32 BacteriaRoom = AquariaCycling::GetRoomForFish(Cycle, Species.Sim.AdultBodyMassG, Tuning);
		const FText Name = MidSentence(Entry.CommonName);
		for (const int32 Count : Counts)
		{
			FAquariaSpeciesBuyView& Buy = Entry.Buys.AddDefaulted_GetRef();
			Buy.Count = Count;
			Buy.Price = AquariaPriceView::Make(static_cast<double>(Species.PriceCoins) * Count, Economy);
			FText Label = Count == 1 ? LOCTEXT("BuyOne", "Buy one") : FText::Format(LOCTEXT("BuyGroup", "Buy {0} for a group"), FText::AsNumber(Count));
			Label = AquariaPriceView::WithPrice(Label, Buy.Price);

			const double After = AquariaStocking::GetLoad(Tank, Tuning, Species.AdultLengthCm * Count);
			const bool bOverstocks = bHasCapacity && AquariaStocking::GetBand(After) == EAquariaWaterBand::Danger;
			const bool bUnsuitable = SpeciesFit == EAquariaWaterBand::Danger;
			FText Tip = bHasCapacity
				? FText::Format(LOCTEXT("BuyTip", "Adds {0} {1} to this aquarium, which would then be {2} stocked."), FText::AsNumber(Count), Name, LoadPercent(After))
				: FText::Format(LOCTEXT("BuyTipNoCapacity", "Adds {0} {1} to this aquarium."), FText::AsNumber(Count), Name);
			if (bUnsuitable)
			{
				Tip = FText::Format(LOCTEXT("BuyUnsuitable", "{0}\nThis species is unsuitable for this aquarium now: see the reasons above."), Tip);
			}
			if (bOverstocks)
			{
				Tip = FText::Format(LOCTEXT("BuyOverstocks", "{0}\nThat overstocks it: expect its water to foul faster than it can be kept clean."), Tip);
			}
			// The filter's bacteria (M33): fish wait until the tank has cycled, and come a few at a time.
			bool bBacteriaNotReady = true;
			if (Cycle.Stage != EAquariaCycleStage::NoMedia && !Cycle.bFiltering)
			{
				Tip = FText::Format(LOCTEXT("BuyFilterStopped", "{0}\nIts filter is not running: nothing would turn their waste into nitrate until it runs again."), Tip);
			}
			else switch (Cycle.Stage)
			{
			case EAquariaCycleStage::NoMedia:
				Tip = FText::Format(LOCTEXT("BuyNoBacteria", "{0}\nIts filter has no media for bacteria: nothing would turn their waste into nitrate."), Tip);
				break;
			case EAquariaCycleStage::Ammonia:
			case EAquariaCycleStage::Nitrite:
				Tip = FText::Format(LOCTEXT("BuyNotCycled", "{0}\nIts filter has not cycled yet ({1} of the way): they would meet ammonia and nitrite while its bacteria grow (Tanks panel)."), Tip, Percent(Cycle.GetProgress()));
				break;
			case EAquariaCycleStage::CatchingUp:
				Tip = FText::Format(LOCTEXT("BuyCatchingUp", "{0}\nAmmonia or nitrite reads high now: its bacteria are still catching up with the waste."), Tip);
				break;
			case EAquariaCycleStage::Cycled:
			default:
				bBacteriaNotReady = Count > BacteriaRoom;
				if (bBacteriaNotReady)
				{
					Tip = BacteriaRoom > 0
						? FText::Format(LOCTEXT("BuyTooMuchWaste", "{0}\nIts bacteria take the waste of about {1} more of these now: {2} would raise ammonia and nitrite for a week or two while they grow. Fewer at a time is gentler."),
							Tip, FText::AsNumber(BacteriaRoom), FText::AsNumber(Count))
						: FText::Format(LOCTEXT("BuyNoMoreWaste", "{0}\nIts bacteria take no more waste now: these would raise ammonia and nitrite for a week or two while they grow."), Tip);
				}
				break;
			}
			Buy.bNeedsConfirmation = bUnsuitable || bOverstocks || bBacteriaNotReady;

			const bool bWithinPriceLimit = AquariaEconomy::IsValidPrice(Buy.Price.Coins);
			if (!bWithinPriceLimit)
			{
				Tip = AquariaEncyclopediaView::OverPriceLimitReason();
			}
			if (Count > Room)
			{
				Tip = AquariaEncyclopediaView::NoRoomReason(Room);
			}
			if (!Lock.bUnlocked)
			{
				Label = AquariaUnlockView::LockedLabel(Label);
				Tip = FText::Format(LOCTEXT("BuyLocked", "{0}\n{1}"), Lock.Reason, Tip);
			}
			Buy.Label = Label;
			Buy.Tooltip = AquariaPriceView::TipWithPrice(Tip, Buy.Price, Economy);
			Buy.bEnabled = Lock.bUnlocked && Count <= Room && Buy.Price.bAffordable && bWithinPriceLimit;
		}
	}
}

bool FAquariaEncyclopediaFilter::IsEmpty() const
{
	return !Difficulty.IsSet() && !Temperament.IsSet() && Zone == EAquariaSwimZoneFilter::Any && Size == EAquariaSpeciesSizeFilter::Any && !bSuitsTankOnly && !bUnlockedOnly;
}

FAquariaEncyclopediaFilter FAquariaEncyclopediaFilter::NextDifficulty() const
{
	FAquariaEncyclopediaFilter Next = *this;
	Next.Difficulty = AquariaEncyclopediaViewImpl::NextOf(Difficulty, EAquariaCareDifficulty::Advanced);
	return Next;
}

FAquariaEncyclopediaFilter FAquariaEncyclopediaFilter::NextTemperament() const
{
	FAquariaEncyclopediaFilter Next = *this;
	Next.Temperament = AquariaEncyclopediaViewImpl::NextOf(Temperament, EAquariaTemperament::Aggressive);
	return Next;
}

FAquariaEncyclopediaFilter FAquariaEncyclopediaFilter::NextZone() const
{
	FAquariaEncyclopediaFilter Next = *this;
	Next.Zone = Zone == EAquariaSwimZoneFilter::Top ? EAquariaSwimZoneFilter::Any : EAquariaSwimZoneFilter(static_cast<uint8>(Zone) + 1);
	return Next;
}

FAquariaEncyclopediaFilter FAquariaEncyclopediaFilter::NextSize() const
{
	FAquariaEncyclopediaFilter Next = *this;
	Next.Size = Size == EAquariaSpeciesSizeFilter::Large ? EAquariaSpeciesSizeFilter::Any : EAquariaSpeciesSizeFilter(static_cast<uint8>(Size) + 1);
	return Next;
}

FString FAquariaEncyclopediaFilter::GetKey() const
{
	return FString::Printf(TEXT("d%s t%s z%d s%d f%d u%d"),
		Difficulty.IsSet() ? *FString::FromInt(static_cast<int32>(Difficulty.GetValue())) : TEXT("-"),
		Temperament.IsSet() ? *FString::FromInt(static_cast<int32>(Temperament.GetValue())) : TEXT("-"),
		static_cast<int32>(Zone), static_cast<int32>(Size), bSuitsTankOnly ? 1 : 0, bUnlockedOnly ? 1 : 0);
}

FText AquariaEncyclopediaView::NoRoomReason(int32 Room)
{
	return Room > 0
		? FText::Format(LOCTEXT("NoRoom", "This aquarium holds at most {0} fish, living and dead: it has room for {1} more."), FText::AsNumber(AquariaFishLimits::MaxFishPerTank), FText::AsNumber(Room))
		: FText::Format(LOCTEXT("Full", "This aquarium holds at most {0} fish, living and dead, and is full."), FText::AsNumber(AquariaFishLimits::MaxFishPerTank));
}

FText AquariaEncyclopediaView::OverPriceLimitReason()
{
	return FText::Format(LOCTEXT("OverPriceLimit", "That costs more than one purchase can ({0} at most): buy fewer."),
		AquariaPriceView::Make(AquariaEconomy::MaxPriceCoins, nullptr).Text);
}

bool AquariaEncyclopediaView::MatchesZone(const UAquariaSpeciesDefinition& Species, EAquariaSwimZoneFilter Zone)
{
	const double Low = Species.SwimHeightMinFraction;
	const double High = Species.SwimHeightMaxFraction;
	switch (Zone)
	{
	case EAquariaSwimZoneFilter::Bottom: return Low < 0.25;
	case EAquariaSwimZoneFilter::Middle: return Low < 0.65 && High > 0.35;
	case EAquariaSwimZoneFilter::Top:    return High > 0.75;
	default:                             return true;
	}
}

bool AquariaEncyclopediaView::MatchesSize(const UAquariaSpeciesDefinition& Species, EAquariaSpeciesSizeFilter Size)
{
	using namespace AquariaEncyclopediaViewImpl;
	const double Length = Species.AdultLengthCm;
	switch (Size)
	{
	case EAquariaSpeciesSizeFilter::Small:  return Length < SmallBelowCm;
	case EAquariaSpeciesSizeFilter::Medium: return Length >= SmallBelowCm && Length < LargeFromCm;
	case EAquariaSpeciesSizeFilter::Large:  return Length >= LargeFromCm;
	default:                                return true;
	}
}

FAquariaEncyclopediaView AquariaEncyclopediaView::Build(const FAquariaEncyclopediaViewInput& Input)
{
	using namespace AquariaEncyclopediaViewImpl;
	FAquariaEncyclopediaView View;
	const FAquariaEncyclopediaFilter& Filter = Input.Filter;
	View.Filter = Filter;
	const FAquariaSimTuning DefaultTuning;
	const FAquariaSimTuning& Tuning = Input.Tuning ? *Input.Tuning : DefaultTuning;
	const FAquariaCycleStatus Cycle = Input.Tank ? AquariaCycling::Assess(*Input.Tank, Tuning, Input.Guidance ? *Input.Guidance : FAquariaWaterGuidance()) : FAquariaCycleStatus();

	View.DifficultyLabel = Filter.Difficulty.IsSet()
		? FText::Format(LOCTEXT("FilterDifficulty", "Care: {0}"), AquariaFishView::DifficultyLabel(Filter.Difficulty.GetValue()))
		: LOCTEXT("FilterDifficultyAny", "Care: any");
	View.TemperamentLabel = Filter.Temperament.IsSet()
		? FText::Format(LOCTEXT("FilterTemperament", "Temperament: {0}"), AquariaFishView::TemperamentLabel(Filter.Temperament.GetValue()))
		: LOCTEXT("FilterTemperamentAny", "Temperament: any");
	switch (Filter.Zone)
	{
	case EAquariaSwimZoneFilter::Bottom: View.ZoneLabel = LOCTEXT("FilterZoneBottom", "Swims: bottom"); break;
	case EAquariaSwimZoneFilter::Middle: View.ZoneLabel = LOCTEXT("FilterZoneMiddle", "Swims: middle"); break;
	case EAquariaSwimZoneFilter::Top:    View.ZoneLabel = LOCTEXT("FilterZoneTop", "Swims: top"); break;
	default:                             View.ZoneLabel = LOCTEXT("FilterZoneAny", "Swims: anywhere"); break;
	}
	switch (Filter.Size)
	{
	case EAquariaSpeciesSizeFilter::Small:  View.SizeLabel = FText::Format(LOCTEXT("FilterSizeSmall", "Size: under {0} cm"), Compact(SmallBelowCm, 0)); break;
	case EAquariaSpeciesSizeFilter::Medium: View.SizeLabel = FText::Format(LOCTEXT("FilterSizeMedium", "Size: {0}-{1} cm"), Compact(SmallBelowCm, 0), Compact(LargeFromCm, 0)); break;
	case EAquariaSpeciesSizeFilter::Large:  View.SizeLabel = FText::Format(LOCTEXT("FilterSizeLarge", "Size: {0} cm or more"), Compact(LargeFromCm, 0)); break;
	default:                                View.SizeLabel = LOCTEXT("FilterSizeAny", "Size: any"); break;
	}

	// The living species of the tank in view, in the tank's order.
	TArray<FTankmate> Tankmates;
	if (Input.Tank)
	{
		View.bHasTank = true;
		for (const FAquariaFishState& Fish : Input.Tank->Fish)
		{
			FTankmate* Mate = Tankmates.FindByPredicate([&Fish](const FTankmate& M) { return M.SpeciesId == Fish.SpeciesId; });
			if (!Mate)
			{
				Mate = &Tankmates.AddDefaulted_GetRef();
				Mate->SpeciesId = Fish.SpeciesId;
				Mate->Spec = Input.Tank->FindSpecies(Fish.SpeciesId);
				const UAquariaSpeciesDefinition* const* Known = Input.Species.FindByPredicate([&Fish](const UAquariaSpeciesDefinition* S) { return S && S->SpeciesId == Fish.SpeciesId; });
				Mate->Name = SpeciesName(Known ? *Known : nullptr, Fish.SpeciesId);
			}
			++Mate->Count;
		}
	}

	TSet<FName> Seen;
	bool bAnyPlaceholder = false;
	for (const UAquariaSpeciesDefinition* Species : Input.Species)
	{
		if (!Species || Seen.Contains(Species->SpeciesId))
		{
			continue;
		}
		Seen.Add(Species->SpeciesId);
		++View.TotalCount;
		bAnyPlaceholder |= Species->DataStatus == EAquariaDataStatus::Placeholder;

		FAquariaSpeciesEntryView Entry;
		Entry.SpeciesId = Species->SpeciesId;
		Entry.CommonName = SpeciesName(Species, Species->SpeciesId);
		Entry.ScientificName = Species->ScientificName;
		Entry.Summary = FText::Format(LOCTEXT("EntrySummary", "{0} cm · {1} · {2} · {3}"), Compact(Species->AdultLengthCm, 1),
			AquariaFishView::TemperamentLabel(Species->Temperament), AquariaFishView::DifficultyLabel(Species->CareDifficulty), Species->GetSwimmingZoneLabel());
		const FAquariaUnlockView Lock = AquariaUnlockView::Make(Species->Unlock, Input.Progression, Input.Objectives);
		Entry.bUnlocked = Lock.bUnlocked;
		Entry.LockedReason = Lock.Reason;
		Entry.Requirement = Lock.Requirement;
		View.UnlockedCount += Entry.bUnlocked ? 1 : 0;
		if (const FTankmate* Mate = Tankmates.FindByPredicate([Species](const FTankmate& M) { return M.SpeciesId == Species->SpeciesId; }))
		{
			Entry.InTank = Mate->Count;
		}
		if (Input.Tank)
		{
			const EAquariaWaterBand SpeciesFit = AddFit(Entry, *Species, *Input.Tank, Tankmates, Tuning, Cycle);
			AddBuys(Entry, *Species, SpeciesFit, *Input.Tank, Tuning, Cycle, Input.Economy, Lock);
		}
		else
		{
			Entry.FitSummary = LOCTEXT("FitNoTank", "No aquarium in view to compare with");
		}

		// The filter.
		if ((Filter.Difficulty.IsSet() && Species->CareDifficulty != Filter.Difficulty.GetValue())
			|| (Filter.Temperament.IsSet() && Species->Temperament != Filter.Temperament.GetValue())
			|| !MatchesZone(*Species, Filter.Zone) || !MatchesSize(*Species, Filter.Size)
			|| (Filter.bUnlockedOnly && !Entry.bUnlocked)
			|| (Filter.bSuitsTankOnly && (!Input.Tank || Entry.Fit == EAquariaWaterBand::Danger)))
		{
			continue;
		}
		Entry.bSelected = Species->SpeciesId == Input.SelectedSpeciesId;
		if (Entry.bSelected)
		{
			AddFacts(Entry, *Species);
			Entry.Habitat = Species->Habitat;
			Entry.CareNotes = Species->CareNotes;
			Entry.bPlaceholder = Species->DataStatus == EAquariaDataStatus::Placeholder;
		}
		View.Entries.Add(MoveTemp(Entry));
	}

	View.bHasSpecies = View.TotalCount > 0;
	if (!View.bHasSpecies)
	{
		View.Summary = LOCTEXT("NoSpecies", "No species to show.");
		return View;
	}
	View.Summary = FText::Format(LOCTEXT("Summary", "{0} species · {1} unlocked"), FText::AsNumber(View.TotalCount), FText::AsNumber(View.UnlockedCount));
	if (!Filter.IsEmpty())
	{
		View.Shown = FText::Format(LOCTEXT("Shown", "Showing {0} of {1}"), FText::AsNumber(View.Entries.Num()), FText::AsNumber(View.TotalCount));
	}
	if (View.Entries.IsEmpty())
	{
		View.Empty = LOCTEXT("Empty", "No species match these filters.");
	}
	View.Notes.Add(LOCTEXT("NoteFit", "Each species is compared with the aquarium in view: its water now and the fish living in it, by the rules the fish's health follows."));
	View.Notes.Add(LOCTEXT("NoteUnlock", "Locked species unlock with reputation and goals. Reputation counts once reached: a later slip does not lock them again."));
	if (View.bHasTank)
	{
		View.Notes.Add(FText::Format(LOCTEXT("NoteStocking", "Stocking is a rule of thumb: about {0} cm of adult fish per litre of water, simplified. It ignores filtration and plants: the fish feel the water itself, which more fish foul faster."),
			Compact(Tuning.StockingCapacityCmPerL, 2)));
	}
	if (bAnyPlaceholder)
	{
		View.Notes.Add(LOCTEXT("NotePlaceholder", "Some species' values are placeholders, still to be checked against husbandry sources."));
	}
	return View;
}

#undef LOCTEXT_NAMESPACE
