#include "AquariaTankState.h"

double FAquariaTankState::GetSystemNitrogenMgN() const
{
	double Total = Water.GetNitrogenMgN();
	for (const FAquariaFishState& OneFish : Fish)
	{
		Total += OneFish.PendingExcretionMgN;
	}
	for (const FAquariaFilterState& Filter : Filters)
	{
		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			Total += Slot.DebrisOrganicNMgN + Slot.GetHeldAmmoniaMgN();
		}
	}
	for (const FAquariaPlantState& Plant : Plants)
	{
		Total += Plant.NitrogenMgN;
	}
	for (const FAquariaDeadFish& Body : DeadFish)
	{
		Total += Body.NitrogenMgN;
	}
	return Total + PlantLitterNMgN + AlgaeFilmNMgN;
}

FAquariaFilterState* FAquariaTankState::FindFilter(const FGuid& FilterId)
{
	return Filters.FindByPredicate([&FilterId](const FAquariaFilterState& Filter) { return Filter.FilterId == FilterId; });
}

const FAquariaFilterState* FAquariaTankState::FindFilter(const FGuid& FilterId) const
{
	return Filters.FindByPredicate([&FilterId](const FAquariaFilterState& Filter) { return Filter.FilterId == FilterId; });
}

void FAquariaStepReport::Accumulate(const FAquariaStepReport& Other)
{
	AmmoniaExcretedMgN += Other.AmmoniaExcretedMgN;
	AmmoniaFromDecayMgN += Other.AmmoniaFromDecayMgN;
	AmmoniaOxidizedMgN += Other.AmmoniaOxidizedMgN;
	NitriteOxidizedMgN += Other.NitriteOxidizedMgN;
	SolidsCapturedMg += Other.SolidsCapturedMg;
	DegradableDecayedMg += Other.DegradableDecayedMg;
	OxygenConsumedMg += Other.OxygenConsumedMg;
	OxygenExchangedMg += Other.OxygenExchangedMg;
	PlantAmmoniaUptakeMgN += Other.PlantAmmoniaUptakeMgN;
	PlantNitrateUptakeMgN += Other.PlantNitrateUptakeMgN;
	PlantGrowthMg += Other.PlantGrowthMg;
	PlantOxygenProducedMg += Other.PlantOxygenProducedMg;
	PlantLitterShedMg += Other.PlantLitterShedMg;
	AlgaeGrowthMg += Other.AlgaeGrowthMg;
	AlgaeNitrogenUptakeMgN += Other.AlgaeNitrogenUptakeMgN;
	AlgaeAmmoniaUptakeMgN += Other.AlgaeAmmoniaUptakeMgN;
	AlgaeNitrateUptakeMgN += Other.AlgaeNitrateUptakeMgN;
	AlgaeOxygenProducedMg += Other.AlgaeOxygenProducedMg;
	AlgaeDiedMg += Other.AlgaeDiedMg;
	AmmoniaFromDeadFishMgN += Other.AmmoniaFromDeadFishMgN;
	AlkalinityChangeMg += Other.AlkalinityChangeMg;
	CarbonDioxideRespiredMg += Other.CarbonDioxideRespiredMg;
	CarbonDioxideFixedMg += Other.CarbonDioxideFixedMg;
	CarbonDioxideExchangedMg += Other.CarbonDioxideExchangedMg;
	TanninReleasedMg += Other.TanninReleasedMg;
	DissolvedOrganicsFromDecayMg += Other.DissolvedOrganicsFromDecayMg;
	DissolvedOrganicsBrokenDownMg += Other.DissolvedOrganicsBrokenDownMg;
	DissolvedOrganicsAdsorbedMg += Other.DissolvedOrganicsAdsorbedMg;
	AmmoniaAdsorbedMgN += Other.AmmoniaAdsorbedMgN;
	HeaterEnergyWh += Other.HeaterEnergyWh;
	PumpHeatWh += Other.PumpHeatWh;
	HeatLostWh += Other.HeatLostWh;
	HeaterOnSeconds += Other.HeaterOnSeconds;
	LightEnergyWh += Other.LightEnergyWh;
	AirPumpEnergyWh += Other.AirPumpEnergyWh;
	AirPumpOnSeconds += Other.AirPumpOnSeconds;
	FeederFeedings.Append(Other.FeederFeedings);
	WearEvents.Append(Other.WearEvents);
	Deaths.Append(Other.Deaths);
	CareDays.Append(Other.CareDays);
	CompletedObjectives.Append(Other.CompletedObjectives);
	RottedAway.Append(Other.RottedAway);
	Steps += Other.Steps;
}
