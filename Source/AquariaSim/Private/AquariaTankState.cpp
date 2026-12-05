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
			Total += Slot.DebrisOrganicNMgN;
		}
	}
	return Total;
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
	Steps += Other.Steps;
}
