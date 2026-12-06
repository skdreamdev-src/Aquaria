#include "UI/AquariaPlantView.h"

#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Data/AquariaScapeItemDefinition.h"

#define LOCTEXT_NAMESPACE "AquariaPlantView"

namespace AquariaPlantViewImpl
{
	using namespace AquariaUIFormat;
	using G = FAquariaWaterGuidance;

	FText PlantName(const FAquariaPlantViewInput& Input, FName DefinitionId)
	{
		const UAquariaScapeItemDefinition* Definition = Input.Catalog ? Input.Catalog->FindItem(DefinitionId) : nullptr;
		return Definition && !Definition->DisplayName.IsEmpty() ? Definition->DisplayName : NameFromId(DefinitionId);
	}

	/** A share as a whole percent, not clamped: 1.3 -> "130%" (Percent stops at 100%). */
	FText SizePercent(double Fraction)
	{
		return FText::Format(LOCTEXT("SizePercent", "{0}%"), FText::AsNumber(FMath::RoundToInt32(FMath::Max(Fraction, 0.0) * 100.0)));
	}

	/**
	 * What holds a growing plant back most, as the end of "held back most by ...". Light is
	 * judged against a light level of 1, the slice's light (LightShare), not against unlimited
	 * light: a plant always grows slower than in endless light, which is not something to fix.
	 * Below that level, untinted, the light itself is weak: a brighter one helps (M13).
	 */
	FText LimitName(double LightShare, const FAquariaPlantGrowthFactors& Factors, bool bTinted)
	{
		// Not a status of its own: plants in a tank without added CO2 use it faster than the surface
		// brings it in while the light is on, which is normal and nothing the player can fix.
		if (Factors.Carbon < Factors.Nitrogen && Factors.Carbon <= LightShare && Factors.Carbon <= Factors.Temperature)
		{
			return LOCTEXT("LimitCarbon", "the little CO2 in the water, as in any tank without added CO2");
		}
		if (Factors.Nitrogen <= LightShare && Factors.Nitrogen <= Factors.Temperature)
		{
			return LOCTEXT("LimitNitrogen", "too little nitrogen in the water");
		}
		return LightShare > Factors.Temperature ? LOCTEXT("LimitTemperature", "the temperature")
			: bTinted ? LOCTEXT("LimitLightTinted", "the light, dimmed by the yellow-brown tint in the water (the water panel's clarity says how to clear it)")
			: LOCTEXT("LimitLight", "a weak light (a brighter light helps: Equipment panel)");
	}

	/** Below this share of light passing the water's tint, the plant panel names the tint. */
	constexpr double TintedLightTransmission = 0.9;

	FAquariaPlantEntryView BuildEntry(const FAquariaPlantViewInput& Input, const FAquariaPlantState& Plant, const FText& Name)
	{
		const FAquariaTankState& Tank = *Input.Tank;
		const FAquariaSimTuning& Tuning = *Input.Tuning;
		const FAquariaPlantGrowthFactors Factors = FAquariaTankSimulator::GetPlantGrowthFactors(Tank, Plant, Tuning);
		const double Fullness = Plant.GetFullness();
		const double AgeDays = (Tank.SimTimeSeconds - Plant.PlantedAtSimSeconds) / AquariaUnits::SecondsPerDay;
		const bool bLightOn = FAquariaTankSimulator::GetLightLevel(Tank) > 0.0;
		const double TemperatureC = Tank.Water.TemperatureC;
		const bool bCold = TemperatureC < Plant.Spec.MinTemperatureC;

		FAquariaPlantEntryView Entry;
		Entry.ItemId = Plant.ItemId;
		Entry.Name = Name;
		Entry.Size = Fullness < 1.0
			? FText::Format(LOCTEXT("SizeGrowing", "{0} grown"), SizePercent(Fullness))
			: FText::Format(LOCTEXT("SizeFull", "{0} of full size"), SizePercent(Fullness));
		Entry.bCanTrim = FAquariaTankSimulator::CanTrimPlant(Plant, Tuning);

		// Status: the most pressing state first.
		Entry.Band = EAquariaWaterBand::Safe;
		if (Fullness > AquariaPlantView::OvergrownFullness)
		{
			Entry.Status = LOCTEXT("StatusOvergrown", "Overgrown: shedding leaves");
			Entry.Band = EAquariaWaterBand::Caution;
		}
		else if (Factors.Temperature <= 0.0)
		{
			Entry.Status = bCold ? LOCTEXT("StatusTooColdToGrow", "Too cold to grow") : LOCTEXT("StatusTooWarmToGrow", "Too warm to grow");
			Entry.Band = EAquariaWaterBand::Caution;
		}
		else if (Factors.Temperature < 1.0)
		{
			Entry.Status = bCold ? LOCTEXT("StatusTooCold", "Too cold: growing slowly") : LOCTEXT("StatusTooWarm", "Too warm: growing slowly");
			Entry.Band = EAquariaWaterBand::Caution;
		}
		else if (Factors.Nitrogen < AquariaPlantView::ShortOfNitrogenFactor)
		{
			Entry.Status = LOCTEXT("StatusShortOfNitrogen", "Short of nitrogen");
			Entry.Band = EAquariaWaterBand::Caution;
		}
		else if (bLightOn && Factors.Light < AquariaPlantView::LowLightFactor)
		{
			Entry.Status = LOCTEXT("StatusLowLight", "Wants more light");
			Entry.Band = EAquariaWaterBand::Caution;
		}
		else if (AgeDays < AquariaPlantView::NewPlantDays && Fullness < 1.0)
		{
			Entry.Status = LOCTEXT("StatusNew", "Newly planted: settling in");
		}
		else if (!bLightOn)
		{
			Entry.Status = LOCTEXT("StatusResting", "Resting: the light is off");
		}
		else if (Fullness < AquariaPlantView::FullGrownFullness)
		{
			Entry.Status = LOCTEXT("StatusGrowing", "Growing");
		}
		else
		{
			Entry.Status = LOCTEXT("StatusFullGrown", "Full grown");
		}

		// Detail: how fast it grows and what holds it back. The rate is against a light level of 1
		// (the slice's light; brighter lights count as 1), leaving out size (every plant slows as it
		// fills in, which is not something to fix either).
		const double FullLight = FAquariaTankSimulator::GetPlantLightFactor(1.0, Plant.Spec);
		const double LightShare = FullLight > 0.0 ? FMath::Min(Factors.Light / FullLight, 1.0) : 0.0;
		const double Rate = LightShare * Factors.Temperature * Factors.Nitrogen * Factors.Carbon;
		const bool bTinted = FAquariaTankSimulator::GetTintTransmission(Tank.Water, Tuning) < TintedLightTransmission;
		if (Factors.Temperature <= 0.0)
		{
			Entry.Detail = FText::Format(LOCTEXT("DetailNoTemperature", "The water is {0} °C; it grows from {1} to {2} °C."),
				Compact(TemperatureC, 1), Compact(Plant.Spec.MinTemperatureC, 1), Compact(Plant.Spec.MaxTemperatureC, 1));
		}
		else if (!bLightOn)
		{
			Entry.Detail = LOCTEXT("DetailNight", "It grows only while the light is on; at night it uses a little oxygen.");
		}
		else if (Factors.Light < AquariaPlantView::LowLightFactor)
		{
			Entry.Detail = FText::Format(bTinted
				? LOCTEXT("DetailLowLightTinted", "Too little light reaches it to grow well: the yellow-brown tint in the water dims the light (the water panel's clarity says how to clear it). It grows at {0} of its best rate here.")
				: LOCTEXT("DetailLowLight", "It needs a brighter light than this tank's to grow well; it grows at {0} of its best rate here."),
				Percent(Factors.Light * Factors.Temperature * Factors.Nitrogen * Factors.Carbon));
		}
		else if (Rate >= 0.95)
		{
			Entry.Detail = LOCTEXT("DetailBest", "Growing as fast as it can at this size under this light.");
		}
		else
		{
			Entry.Detail = FText::Format(LOCTEXT("DetailRate", "Growing at {0} of its best rate, held back most by {1}."), Percent(Rate), LimitName(LightShare, Factors, bTinted));
		}
		if (Fullness > AquariaPlantView::OvergrownFullness)
		{
			Entry.Detail = FText::Format(LOCTEXT("DetailOvergrown", "{0} Trim it: overgrown plants drop leaves that rot into ammonia."), Entry.Detail);
		}
		else if (Fullness > 1.0)
		{
			// The simulation sheds extra leaves from full size on; the panel only asks for a trim
			// once that is worth doing.
			Entry.Detail = FText::Format(LOCTEXT("DetailPastFull", "{0} Past full size it drops a few extra leaves."), Entry.Detail);
		}
		return Entry;
	}
}

FText AquariaPlantView::HourText(double HourOfDay)
{
	const int32 Minutes = FMath::RoundToInt32(FMath::Fmod(FMath::Fmod(HourOfDay, 24.0) + 24.0, 24.0) * 60.0) % (24 * 60);
	return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60));
}

FText AquariaPlantView::LightSchedule(const FAquariaTankState& Tank)
{
	const double HoursOn = FAquariaTankSimulator::GetLightHoursPerDay(Tank);
	if (!(HoursOn > 0.0))
	{
		return LOCTEXT("LightNever", "Light off all day");
	}
	if (HoursOn >= 24.0)
	{
		return LOCTEXT("LightAlways", "Light on all day");
	}
	// The tank turns dark or lit only at some powered light's timer hour: the first of those,
	// going forward from now, at which it does.
	const double Now = AquariaUnits::HourOfDay(Tank.SimTimeSeconds);
	const bool bLit = FAquariaTankSimulator::GetLightLevelAt(Tank, Now) > 0.0;
	double NextChange = -1.0;
	double NextDistance = TNumericLimits<double>::Max();
	for (const FAquariaLightState& Light : Tank.Lights)
	{
		if (!Light.bPowered)
		{
			continue;
		}
		for (const double Hour : { Light.OnHour, Light.OffHour })
		{
			const double Candidate = FMath::Fmod(FMath::Fmod(Hour, 24.0) + 24.0, 24.0);
			double Distance = FMath::Fmod(Candidate - Now + 24.0, 24.0);
			Distance = Distance > 0.0 ? Distance : 24.0;
			if (Distance < NextDistance && (FAquariaTankSimulator::GetLightLevelAt(Tank, Candidate) > 0.0) != bLit)
			{
				NextDistance = Distance;
				NextChange = Candidate;
			}
		}
	}
	if (NextChange < 0.0)
	{
		return bLit ? LOCTEXT("LightAlways", "Light on all day") : LOCTEXT("LightNever", "Light off all day");
	}
	return FText::Format(bLit ? LOCTEXT("LightOnUntil", "Light on until {0}") : LOCTEXT("LightOffUntil", "Light off until {0}"), HourText(NextChange));
}

FAquariaPlantsView AquariaPlantView::Build(const FAquariaPlantViewInput& Input)
{
	using namespace AquariaPlantViewImpl;
	FAquariaPlantsView View;
	if (!Input.Tank || !Input.Tuning)
	{
		View.Summary = LOCTEXT("NoTank", "No running aquarium in view.");
		return View;
	}
	const FAquariaTankState& Tank = *Input.Tank;
	const FAquariaSimTuning& Tuning = *Input.Tuning;
	View.bHasTank = true;
	View.bLightOn = FAquariaTankSimulator::GetLightLevel(Tank) > 0.0;
	View.Light = LightSchedule(Tank);

	// In the aquascape's order, numbered among plants of the same kind: "Vallisneria 2".
	TMap<FName, int32> Ordinals;
	for (const FAquariaScapeItemState& Item : Tank.ScapeItems)
	{
		const FAquariaPlantState* Plant = Tank.FindPlant(Item.ItemId);
		if (!Plant)
		{
			continue;
		}
		const int32 Ordinal = ++Ordinals.FindOrAdd(Item.DefinitionId);
		const FText Name = FText::Format(LOCTEXT("PlantName", "{0} {1}"), PlantName(Input, Item.DefinitionId), FText::AsNumber(Ordinal));
		FAquariaPlantEntryView& Entry = View.Plants.Add_GetRef(BuildEntry(Input, *Plant, Name));
		View.Band = G::Worst(View.Band, Entry.Band);
		View.bCanTrimAny |= Entry.bCanTrim;
	}

	int32 Overgrown = 0;
	int32 NeedCare = 0;
	for (const FAquariaPlantEntryView& Entry : View.Plants)
	{
		const FAquariaPlantState* Plant = Tank.FindPlant(Entry.ItemId);
		const bool bOvergrown = Plant && Plant->GetFullness() > OvergrownFullness;
		Overgrown += bOvergrown ? 1 : 0;
		NeedCare += !bOvergrown && Entry.Band != EAquariaWaterBand::Safe ? 1 : 0;
	}
	const FText Count = FText::Format(LOCTEXT("PlantCount", "{0} {0}|plural(one=plant,other=plants)"), FText::AsNumber(View.Plants.Num()));
	if (View.Plants.IsEmpty())
	{
		View.Summary = LOCTEXT("NoPlants", "No plants in this tank. Plants are placed in construction mode (B).");
	}
	else if (Overgrown > 0 && NeedCare > 0)
	{
		View.Summary = FText::Format(LOCTEXT("SummaryBoth", "{0} · {1} overgrown, {2} need care"), Count, FText::AsNumber(Overgrown), FText::AsNumber(NeedCare));
	}
	else if (Overgrown > 0)
	{
		View.Summary = FText::Format(LOCTEXT("SummaryOvergrown", "{0} · {1} overgrown: trim them"), Count, FText::AsNumber(Overgrown));
	}
	else if (NeedCare > 0)
	{
		View.Summary = FText::Format(LOCTEXT("SummaryCare", "{0} · {1} need care"), Count, FText::AsNumber(NeedCare));
	}
	else
	{
		View.Summary = FText::Format(LOCTEXT("SummaryWell", "{0}, all doing well"), Count);
	}

	if (!View.Plants.IsEmpty())
	{
		View.Effects.Add(LOCTEXT("EffectUptake", "While the light is on, growing plants take nitrogen from the water, ammonia first and then nitrate, and give off oxygen."));
		View.Effects.Add(LOCTEXT("EffectNight", "At night they only breathe, using a little oxygen."));
		View.Effects.Add(LOCTEXT("EffectTrim", "Trimming takes the nitrogen the cuttings hold out of the tank. Untrimmed plants overgrow and drop more leaves."));
	}
	if (Tank.PlantLitterMg >= 1.0)
	{
		View.Effects.Add(FText::Format(LOCTEXT("EffectLitter", "Fallen leaves rotting on the substrate: {0} g, slowly becoming ammonia."), Compact(Tank.PlantLitterMg / 1000.0, 2)));
	}
	return View;
}

#undef LOCTEXT_NAMESPACE
