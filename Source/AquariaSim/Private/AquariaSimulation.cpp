#include "AquariaSimulation.h"
#include "AquariaSim.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"

bool FAquariaSimulation::AddTank(FAquariaTankState&& Tank)
{
	if (!Tank.TankId.IsValid())
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("AddTank: the tank has no valid id; not registered."));
		return false;
	}
	if (Tanks.Contains(Tank.TankId))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("AddTank: tank %s is already registered."), *Tank.TankId.ToString());
		return false;
	}
	const FGuid TankId = Tank.TankId;
	Tanks.Add(TankId, MoveTemp(Tank));
	return true;
}

bool FAquariaSimulation::ReplaceTank(FAquariaTankState&& Tank)
{
	FAquariaTankState* Existing = Tank.TankId.IsValid() ? Tanks.Find(Tank.TankId) : nullptr;
	if (!Existing)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceTank: tank %s is not registered; nothing replaced."), *Tank.TankId.ToString());
		return false;
	}
	LastReports.Remove(Tank.TankId);
	*Existing = MoveTemp(Tank);
	return true;
}

const FAquariaTankState* FAquariaSimulation::FindOrAddTank(const FGuid& TankId, TFunctionRef<FAquariaTankState()> MakeInitial, bool& bOutAdded)
{
	bOutAdded = false;
	if (!TankId.IsValid())
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("FindOrAddTank: invalid tank id."));
		return nullptr;
	}
	if (const FAquariaTankState* Existing = Tanks.Find(TankId))
	{
		return Existing;
	}

	FAquariaTankState Initial = MakeInitial();
	if (Initial.TankId != TankId)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("FindOrAddTank: the initial state has id %s, expected %s; not registered."),
			*Initial.TankId.ToString(), *TankId.ToString());
		return nullptr;
	}
	bOutAdded = true;
	return &Tanks.Add(TankId, MoveTemp(Initial));
}

bool FAquariaSimulation::RemoveTank(const FGuid& TankId)
{
	LastReports.Remove(TankId);
	return Tanks.Remove(TankId) > 0;
}

const FAquariaTankState* FAquariaSimulation::FindTank(const FGuid& TankId) const
{
	return Tanks.Find(TankId);
}

bool FAquariaSimulation::ContainsTank(const FGuid& TankId) const
{
	return Tanks.Contains(TankId);
}

int32 FAquariaSimulation::GetTankCount() const
{
	return Tanks.Num();
}

TArray<FGuid> FAquariaSimulation::GetTankIds() const
{
	TArray<FGuid> Ids;
	Tanks.GetKeys(Ids);
	Ids.Sort();
	return Ids;
}

int32 FAquariaSimulation::AdvanceRealTime(double RealDeltaSeconds)
{
	const int32 Steps = Clock.Advance(RealDeltaSeconds);
	RunSteps(Steps);
	return Steps;
}

void FAquariaSimulation::RunSteps(int32 Steps)
{
	if (Steps <= 0 || !FMath::IsFinite(Clock.StepSeconds) || Clock.StepSeconds <= 0.0)
	{
		return;
	}
	LastReports.Reset();
	for (TPair<FGuid, FAquariaTankState>& Pair : Tanks)
	{
		FAquariaStepReport Report;
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Report.Accumulate(FAquariaTankSimulator::Step(Pair.Value, Tuning, Clock.StepSeconds));
		}
		LastReports.Add(Pair.Key, Report);
	}
}

bool FAquariaSimulation::FeedTank(const FGuid& TankId, double FoodMg, FAquariaFeedResult& OutResult)
{
	OutResult = FAquariaFeedResult();
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("FeedTank: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	FAquariaTankSimulator::Feed(*Tank, Tuning, FoodMg, &OutResult);
	return true;
}

bool FAquariaSimulation::ChangeTankWater(const FGuid& TankId, double Fraction)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ChangeTankWater: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	if (!FMath::IsFinite(Fraction) || Fraction <= 0.0 || Fraction > 1.0)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ChangeTankWater: %g is not a fraction within (0, 1]."), Fraction);
		return false;
	}
	FAquariaTankSimulator::ApplyWaterChange(*Tank, Tuning, Fraction);
	return true;
}

bool FAquariaSimulation::PutScapeItem(const FGuid& TankId, const FAquariaScapeItemState& Item)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("PutScapeItem: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	if (Tank->bScapeFromSetup)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("PutScapeItem: tank %s has not taken its aquascape from its setup yet."), *TankId.ToString());
		return false;
	}
	TArray<FString> Errors;
	if (!AquariaStateValidation::ValidateScapeItem(Item, TEXT("PutScapeItem"), Errors))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("%s"), *FString::Join(Errors, TEXT(" ")));
		return false;
	}
	if (FAquariaScapeItemState* Existing = Tank->ScapeItems.FindByPredicate([&Item](const FAquariaScapeItemState& Candidate) { return Candidate.ItemId == Item.ItemId; }))
	{
		*Existing = Item;
		return true;
	}
	if (IsIdInUse(Item.ItemId))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("PutScapeItem: id %s is already used in this simulation; a new aquascape item needs a new id."), *Item.ItemId.ToString());
		return false;
	}
	Tank->ScapeItems.Add(Item);
	return true;
}

bool FAquariaSimulation::IsIdInUse(const FGuid& Id, const FGuid& IgnoreScapeOfTank) const
{
	for (const TPair<FGuid, FAquariaTankState>& Pair : Tanks)
	{
		const FAquariaTankState& Tank = Pair.Value;
		if (Pair.Key == Id || Tank.TankId == Id
			|| Tank.Fish.ContainsByPredicate([&Id](const FAquariaFishState& Fish) { return Fish.FishId == Id; }))
		{
			return true;
		}
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			if (Filter.FilterId == Id || Filter.MediaSlots.ContainsByPredicate([&Id](const FAquariaMediaSlotState& Slot) { return Slot.SlotId == Id; }))
			{
				return true;
			}
		}
		if (Pair.Key != IgnoreScapeOfTank && Tank.ScapeItems.ContainsByPredicate([&Id](const FAquariaScapeItemState& Item) { return Item.ItemId == Id; }))
		{
			return true;
		}
	}
	return false;
}

bool FAquariaSimulation::RemoveScapeItem(const FGuid& TankId, const FGuid& ItemId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveScapeItem: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	if (Tank->ScapeItems.RemoveAll([&ItemId](const FAquariaScapeItemState& Item) { return Item.ItemId == ItemId; }) == 0)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveScapeItem: item %s not found in tank %s."), *ItemId.ToString(), *TankId.ToString());
		return false;
	}
	return true;
}

bool FAquariaSimulation::SetScape(const FGuid& TankId, const TArray<FAquariaScapeItemState>& Items)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetScape: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	TArray<FString> Errors;
	TSet<FGuid> Ids;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		AquariaStateValidation::ValidateScapeItem(Items[Index], FString::Printf(TEXT("SetScape item %d"), Index + 1), Errors);
		bool bAlreadyThere = false;
		Ids.Add(Items[Index].ItemId, &bAlreadyThere);
		if (bAlreadyThere)
		{
			Errors.Add(FString::Printf(TEXT("SetScape item %d: id %s is used more than once."), Index + 1, *Items[Index].ItemId.ToString()));
		}
		else if (Items[Index].ItemId.IsValid() && IsIdInUse(Items[Index].ItemId, TankId))
		{
			Errors.Add(FString::Printf(TEXT("SetScape item %d: id %s is already used in this simulation."), Index + 1, *Items[Index].ItemId.ToString()));
		}
	}
	if (Errors.Num() > 0)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("%s"), *FString::Join(Errors, TEXT(" ")));
		return false;
	}
	Tank->ScapeItems = Items;
	Tank->bScapeFromSetup = false;
	return true;
}

bool FAquariaSimulation::CleanTankMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("CleanTankMedia: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::CleanMedia(*Tank, Tuning, FilterId, SlotId, Method);
}

const FAquariaStepReport* FAquariaSimulation::FindLastReport(const FGuid& TankId) const
{
	return LastReports.Find(TankId);
}
