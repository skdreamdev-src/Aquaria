#include "AquariaSimulation.h"
#include "AquariaSim.h"
#include "AquariaObjectives.h"
#include "AquariaStateValidation.h"
#include "AquariaStocking.h"
#include "AquariaTankSimulator.h"
#include "AquariaUnlocks.h"

namespace AquariaSimulationImpl
{
	/**
	 * An item put again (moved, turned or resized) keeps the tannins it has left and their release
	 * rate, which are simulation state; what is left scales with its size like a plant's mass
	 * (with the square of its scale).
	 * An item that became another definition takes what it is given.
	 */
	void KeepTannins(FAquariaScapeItemState& Item, const FAquariaScapeItemState& Old)
	{
		if (Item.DefinitionId == Old.DefinitionId)
		{
			Item.TanninRemainingMg = Old.TanninRemainingMg * (Old.Scale > 0.0 ? FMath::Square(Item.Scale / Old.Scale) : 1.0);
			Item.TanninReleasePerDay = Old.TanninReleasePerDay;
		}
	}
}

EAquariaPurchaseResult FAquariaSimulation::Buy(const FAquariaCharge& Charge, TFunctionRef<bool()> Action)
{
	if (!AquariaEconomy::IsValidCharge(Charge))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("Buy: '%s' has an invalid charge (%g coins, kind %d)."), *Charge.Label, Charge.Coins, static_cast<int32>(Charge.Kind));
		return EAquariaPurchaseResult::Failed;
	}
	const FAquariaTankState* Tank = Tanks.Find(Charge.TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("Buy: tank %s is not registered."), *Charge.TankId.ToString());
		return EAquariaPurchaseResult::Failed;
	}
	if (!AquariaEconomy::CanAfford(Economy, Charge.Coins))
	{
		return EAquariaPurchaseResult::CannotAfford;
	}
	if (!Action())
	{
		return EAquariaPurchaseResult::Failed;
	}
	// The action may have changed the tank map's storage: find the tank's time again.
	const FAquariaTankState* After = Tanks.Find(Charge.TankId);
	const double SimSeconds = After ? After->SimTimeSeconds : 0.0;
	const bool bPaid = AquariaEconomy::Spend(Economy, Charge, SimSeconds);
	ensureMsgf(bPaid, TEXT("Buy: the funds covered '%s' before it was done but not after."), *Charge.Label);
	return EAquariaPurchaseResult::Done;
}

EAquariaPurchaseResult FAquariaSimulation::BuyTank(const FAquariaCharge& Charge, FAquariaTankState&& NewTank)
{
	if (!AquariaEconomy::IsValidCharge(Charge))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("BuyTank: '%s' has an invalid charge (%g coins, kind %d)."), *Charge.Label, Charge.Coins, static_cast<int32>(Charge.Kind));
		return EAquariaPurchaseResult::Failed;
	}
	if (!NewTank.TankId.IsValid() || NewTank.TankId != Charge.TankId)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("BuyTank: the charge is for tank %s but the new tank is %s."), *Charge.TankId.ToString(), *NewTank.TankId.ToString());
		return EAquariaPurchaseResult::Failed;
	}
	if (Tanks.Contains(NewTank.TankId))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("BuyTank: tank %s is already registered."), *NewTank.TankId.ToString());
		return EAquariaPurchaseResult::Failed;
	}
	TArray<FString> Errors;
	if (!AquariaStateValidation::ValidateTank(NewTank, Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("BuyTank: %s"), *Error);
		}
		UE_LOG(LogAquariaSim, Warning, TEXT("BuyTank: the new tank %s is not a valid state; nothing was bought."), *NewTank.TankId.ToString());
		return EAquariaPurchaseResult::Failed;
	}
	if (!AquariaEconomy::CanAfford(Economy, Charge.Coins))
	{
		return EAquariaPurchaseResult::CannotAfford;
	}
	const double SimSeconds = NewTank.SimTimeSeconds;
	verify(AddTank(MoveTemp(NewTank)));
	const bool bPaid = AquariaEconomy::Spend(Economy, Charge, SimSeconds);
	ensureMsgf(bPaid, TEXT("BuyTank: the funds covered '%s' before it was added but not after."), *Charge.Label);
	return EAquariaPurchaseResult::Done;
}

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
	for (const TPair<FGuid, FAquariaTankState>& Pair : Tanks)
	{
		LastReports.Add(Pair.Key);
	}
	TArray<AquariaEconomy::FClosedDay> Closed;
	// Objectives are stepped in tank id order, so which tank completes a shared one is stable (M19).
	const TArray<FGuid> Ids = GetTankIds();
	TArray<FAquariaCareDay> TankDays;
	TArray<FAquariaObjectiveCompletion> Completed;
	// Every tank takes each step before the next, so the days that close in a step are paid
	// together: each at the reputation before any of them (the economy, M17).
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const double Reputation = Economy.Reputation;
		Closed.Reset();
		for (TPair<FGuid, FAquariaTankState>& Pair : Tanks)
		{
			FAquariaStepReport StepReport = FAquariaTankSimulator::Step(Pair.Value, Tuning, Clock.StepSeconds);
			AquariaEconomy::TallyStep(Pair.Value, Tuning, Guidance, Clock.StepSeconds, StepReport.Deaths.Num(), Reputation, StepReport.CareDays);
			for (const FAquariaCareDay& Day : StepReport.CareDays)
			{
				Closed.Add({ Day, Pair.Value.SimTimeSeconds });
			}
			LastReports.FindChecked(Pair.Key).Accumulate(StepReport);
		}
		if (!Closed.IsEmpty())
		{
			// The tanks' days share one day's move of the reputation, each by its stocked time (M23):
			// a new tank cycling empty dilutes no one's care, and one stocked for minutes barely does.
			// Tanks whose days close in other steps (clocks out of step) count as a whole day each.
			int32 OtherSharing = 0;
			for (const TPair<FGuid, FAquariaTankState>& Pair : Tanks)
			{
				const bool bClosedNow = Closed.ContainsByPredicate([&Pair](const AquariaEconomy::FClosedDay& Day) { return Day.Day.TankId == Pair.Key; });
				OtherSharing += !bClosedNow && AquariaEconomy::SharesReputation(Pair.Value) ? 1 : 0;
			}
			AquariaEconomy::PayDays(Economy, Closed, AquariaEconomy::GetReputationWeight(Closed, OtherSharing));
		}
		// Objectives opened by a completion in this pass count from the next step, whatever the tanks' order.
		const int32 CompletedBefore = Progression.Completed.Num();
		for (const FGuid& Id : Ids)
		{
			FAquariaTankState& Tank = Tanks.FindChecked(Id);
			TankDays.Reset();
			for (const AquariaEconomy::FClosedDay& Day : Closed)
			{
				if (Day.Day.TankId == Id)
				{
					TankDays.Add(Day.Day);
				}
			}
			Completed.Reset();
			AquariaObjectives::StepTank(Objectives, Tank, Tuning, Guidance, Clock.StepSeconds, TankDays, Economy, Progression, Completed, CompletedBefore);
			LastReports.FindChecked(Id).CompletedObjectives.Append(Completed);
		}
		// Unlocks follow the highest reputation reached, after the day's pay and the rewards (M20).
		AquariaUnlocks::NoteReputation(Progression, Economy.Reputation);
	}
}

bool FAquariaSimulation::SetObjectives(TArray<FAquariaObjectiveSpec> Specs)
{
	TArray<FString> Errors;
	if (!AquariaObjectives::ValidateSpecs(Specs, Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("SetObjectives: %s"), *Error);
		}
		UE_LOG(LogAquariaSim, Warning, TEXT("SetObjectives: the objectives are not valid; the current ones are kept."));
		return false;
	}
	Objectives = MoveTemp(Specs);
	return true;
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

double FAquariaSimulation::AddTankBuffer(const FGuid& TankId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("AddTankBuffer: tank %s is not registered."), *TankId.ToString());
		return INDEX_NONE;
	}
	return FAquariaTankSimulator::AddBuffer(*Tank, Tuning);
}

bool FAquariaSimulation::PutScapeItem(const FGuid& TankId, const FAquariaScapeItemState& Item, const FAquariaPlantSpec* Plant)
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
	AquariaStateValidation::ValidateScapeItem(Item, TEXT("PutScapeItem"), Errors);
	if (Plant)
	{
		Plant->Validate(TEXT("PutScapeItem plant"), Errors);
	}
	if (Errors.Num() > 0)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("%s"), *FString::Join(Errors, TEXT(" ")));
		return false;
	}
	FAquariaScapeItemState* Existing = Tank->ScapeItems.FindByPredicate([&Item](const FAquariaScapeItemState& Candidate) { return Candidate.ItemId == Item.ItemId; });
	if (!Existing && IsIdInUse(Item.ItemId))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("PutScapeItem: id %s is already used in this simulation; a new aquascape item needs a new id."), *Item.ItemId.ToString());
		return false;
	}
	if (Existing)
	{
		FAquariaScapeItemState Kept = Item;
		AquariaSimulationImpl::KeepTannins(Kept, *Existing);
		*Existing = Kept;
	}
	else
	{
		Tank->ScapeItems.Add(Item);
	}

	FAquariaPlantState* Living = Tank->FindPlant(Item.ItemId);
	if (!Plant)
	{
		FAquariaTankSimulator::RemovePlant(*Tank, Item.ItemId);
	}
	else if (Living)
	{
		FAquariaTankSimulator::UpdatePlant(*Tank, *Living, *Plant, Item.Scale);
	}
	else
	{
		FAquariaTankSimulator::AddPlant(*Tank, Item.ItemId, *Plant, Item.Scale, Tuning.NewPlantFullness);
	}
	return true;
}

bool FAquariaSimulation::CheckPlantSpecs(const TArray<FAquariaScapeItemState>& Items, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness, const TCHAR* Caller)
{
	TArray<FString> Errors;
	if (!FMath::IsFinite(NewPlantFullness) || NewPlantFullness <= 0.0)
	{
		Errors.Add(FString::Printf(TEXT("%s: the fullness of new plants must be greater than 0 (is %g)."), Caller, NewPlantFullness));
	}
	TSet<FName> Checked;
	for (const FAquariaScapeItemState& Item : Items)
	{
		const FAquariaPlantSpec* Spec = PlantSpecs.Find(Item.DefinitionId);
		if (Spec && !Checked.Contains(Item.DefinitionId))
		{
			Checked.Add(Item.DefinitionId);
			Spec->Validate(FString::Printf(TEXT("%s: plant %s"), Caller, *Item.DefinitionId.ToString()), Errors);
		}
	}
	if (Errors.Num() > 0)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("%s"), *FString::Join(Errors, TEXT(" ")));
		return false;
	}
	return true;
}

int32 FAquariaSimulation::SyncPlants(const FGuid& TankId, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness,
	const TSet<FName>& NotPlants, int32* OutAdded)
{
	if (OutAdded)
	{
		*OutAdded = 0;
	}
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SyncPlants: tank %s is not registered."), *TankId.ToString());
		return INDEX_NONE;
	}
	if (!CheckPlantSpecs(Tank->ScapeItems, PlantSpecs, NewPlantFullness, TEXT("SyncPlants")))
	{
		return INDEX_NONE;
	}
	int32 Added = 0;
	int32 Changed = 0;
	for (const FAquariaScapeItemState& Item : Tank->ScapeItems)
	{
		const FAquariaPlantSpec* Spec = PlantSpecs.Find(Item.DefinitionId);
		FAquariaPlantState* Living = Tank->FindPlant(Item.ItemId);
		if (!Spec)
		{
			if (Living && NotPlants.Contains(Item.DefinitionId))
			{
				FAquariaTankSimulator::RemovePlant(*Tank, Item.ItemId);
				++Changed;
			}
			continue;
		}
		if (Living)
		{
			const double FullMg = FMath::Max(Spec->FullDryMassMg, 0.0) * Item.Scale * Item.Scale;
			if (Living->Spec != *Spec || Living->FullDryMassMg != FullMg)
			{
				FAquariaTankSimulator::UpdatePlant(*Tank, *Living, *Spec, Item.Scale);
				++Changed;
			}
		}
		else
		{
			FAquariaTankSimulator::AddPlant(*Tank, Item.ItemId, *Spec, Item.Scale, NewPlantFullness);
			++Added;
			++Changed;
		}
	}
	if (OutAdded)
	{
		*OutAdded = Added;
	}
	return Changed;
}

double FAquariaSimulation::TrimPlant(const FGuid& TankId, const FGuid& ItemId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank || !Tank->FindPlant(ItemId))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("TrimPlant: tank %s has no plant %s."), *TankId.ToString(), *ItemId.ToString());
		return INDEX_NONE;
	}
	return FAquariaTankSimulator::TrimPlant(*Tank, Tuning, ItemId);
}

int32 FAquariaSimulation::TrimAllPlants(const FGuid& TankId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("TrimAllPlants: tank %s is not registered."), *TankId.ToString());
		return INDEX_NONE;
	}
	int32 Trimmed = 0;
	for (const FAquariaPlantState& Plant : Tank->Plants)
	{
		// Trimming changes the plant's mass only, never the list.
		Trimmed += FAquariaTankSimulator::TrimPlant(*Tank, Tuning, Plant.ItemId) > 0.0 ? 1 : 0;
	}
	return Trimmed;
}

double FAquariaSimulation::ScrubGlass(const FGuid& TankId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ScrubGlass: tank %s is not registered."), *TankId.ToString());
		return INDEX_NONE;
	}
	return FAquariaTankSimulator::ScrubGlass(*Tank, Tuning);
}

int32 FAquariaSimulation::RemoveDeadFish(const FGuid& TankId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveDeadFish: tank %s is not registered."), *TankId.ToString());
		return INDEX_NONE;
	}
	return FAquariaTankSimulator::RemoveDeadFish(*Tank);
}

TArray<FGuid> FAquariaSimulation::AddTankFish(const FGuid& TankId, FName SpeciesId, int32 Count)
{
	TArray<FGuid> Added;
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("AddTankFish: tank %s is not registered."), *TankId.ToString());
		return Added;
	}
	const FAquariaTankSpecies* Species = Tank->FindSpecies(SpeciesId);
	if (!Species)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("AddTankFish: tank %s has no values for species %s."), *TankId.ToString(), *SpeciesId.ToString());
		return Added;
	}
	if (Count < 1 || Count > AquariaStocking::GetRoomForFish(*Tank))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("AddTankFish: tank %s cannot take %d more fish (it holds %d of %d)."), *TankId.ToString(), Count,
			Tank->Fish.Num() + Tank->DeadFish.Num(), AquariaFishLimits::MaxFishPerTank);
		return Added;
	}
	const double BodyMassG = Species->Sim.AdultBodyMassG;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FGuid FishId = FGuid::NewGuid();
		while (IsIdInUse(FishId))
		{
			FishId = FGuid::NewGuid();
		}
		FAquariaTankSimulator::AddFish(*Tank, FishId, SpeciesId, BodyMassG, FAquariaFishState().Hunger);
		Added.Add(FishId);
	}
	return Added;
}

bool FAquariaSimulation::RemoveTankFish(const FGuid& TankId, const FGuid& FishId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveTankFish: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	const FAquariaFishState* Fish = Tank->FindFish(FishId);
	if (Fish && !AquariaStocking::CanRehome(*Fish, Tuning))
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveTankFish: fish %s is too weak to be rehomed (health %.2f, at least %.2f needed)."), *FishId.ToString(), Fish->Health, Tuning.FishRehomeMinHealth);
		return false;
	}
	return FAquariaTankSimulator::RemoveFish(*Tank, FishId);
}

int32 FAquariaSimulation::SetSpecies(const FGuid& TankId, const TArray<FAquariaTankSpecies>& Entries)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetSpecies: tank %s is not registered."), *TankId.ToString());
		return INDEX_NONE;
	}
	TSet<FName> Seen;
	for (const FAquariaTankSpecies& Entry : Entries)
	{
		TArray<FString> Errors;
		bool bRepeated = false;
		Seen.Add(Entry.SpeciesId, &bRepeated);
		if (!Entry.Validate(Errors) || bRepeated)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("SetSpecies: tank %s: species %s refused: %s"), *TankId.ToString(), *Entry.SpeciesId.ToString(),
				bRepeated ? TEXT("listed twice.") : *FString::Join(Errors, TEXT(" ")));
			return INDEX_NONE;
		}
	}
	return FAquariaTankSimulator::SetSpecies(*Tank, Entries);
}

bool FAquariaSimulation::IsIdInUse(const FGuid& Id, const FGuid& IgnoreScapeOfTank) const
{
	for (const TPair<FGuid, FAquariaTankState>& Pair : Tanks)
	{
		const FAquariaTankState& Tank = Pair.Value;
		if (Pair.Key == Id || Tank.TankId == Id
			|| Tank.Fish.ContainsByPredicate([&Id](const FAquariaFishState& Fish) { return Fish.FishId == Id; })
			|| Tank.DeadFish.ContainsByPredicate([&Id](const FAquariaDeadFish& Body) { return Body.FishId == Id; }))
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
		if (Tank.FindHeater(Id) || Tank.FindLight(Id) || Tank.FindAirPump(Id) || Tank.FindFeeder(Id))
		{
			return true;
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
	FAquariaTankSimulator::RemovePlant(*Tank, ItemId);
	return true;
}

bool FAquariaSimulation::SetScape(const FGuid& TankId, const TArray<FAquariaScapeItemState>& Items, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness)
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
	if (!CheckPlantSpecs(Items, PlantSpecs, NewPlantFullness, TEXT("SetScape")))
	{
		return false;
	}
	// Plants of items that leave the aquascape, or are no longer plants, go first.
	for (const FAquariaPlantState& Plant : TArray<FAquariaPlantState>(Tank->Plants))
	{
		const FAquariaScapeItemState* Item = Items.FindByPredicate([&Plant](const FAquariaScapeItemState& Candidate) { return Candidate.ItemId == Plant.ItemId; });
		if (!Item || !PlantSpecs.Contains(Item->DefinitionId))
		{
			FAquariaTankSimulator::RemovePlant(*Tank, Plant.ItemId);
		}
	}
	TArray<FAquariaScapeItemState> Kept = Items;
	for (FAquariaScapeItemState& Item : Kept)
	{
		if (const FAquariaScapeItemState* Old = Tank->FindScapeItem(Item.ItemId))
		{
			AquariaSimulationImpl::KeepTannins(Item, *Old);
		}
	}
	Tank->ScapeItems = MoveTemp(Kept);
	Tank->bScapeFromSetup = false;
	SyncPlants(TankId, PlantSpecs, NewPlantFullness);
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

bool FAquariaSimulation::ReplaceTankMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, const FAquariaMediaSlotSpec& Medium)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceTankMedia: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::ReplaceMedia(*Tank, Tuning, FilterId, SlotId, Medium);
}

bool FAquariaSimulation::ReplaceTankFilter(const FGuid& TankId, const FGuid& FilterId, const FAquariaFilterModelSpec& Model)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceTankFilter: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::ReplaceFilter(*Tank, Tuning, FilterId, Model);
}

bool FAquariaSimulation::SetClimate(const FGuid& TankId, const FAquariaRoomClimate& Room, double HeatLossWPerK)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetClimate: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	TArray<FString> Errors;
	Room.Validate(TEXT("SetClimate: the room"), Errors);
	if (!FMath::IsFinite(HeatLossWPerK) || HeatLossWPerK < 0.0 || HeatLossWPerK > AquariaStateValidation::MaxHeatLossWPerK)
	{
		Errors.Add(FString::Printf(TEXT("SetClimate: the heat loss must be within 0..%g W/K (is %g)."), AquariaStateValidation::MaxHeatLossWPerK, HeatLossWPerK));
	}
	if (!Errors.IsEmpty())
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("%s"), *Error);
		}
		return false;
	}
	if (Tank->Room == Room && Tank->HeatLossWPerK == HeatLossWPerK)
	{
		return false;
	}
	Tank->Room = Room;
	Tank->HeatLossWPerK = HeatLossWPerK;
	return true;
}

bool FAquariaSimulation::SetHeaters(const FGuid& TankId, const TArray<FAquariaHeaterState>& Heaters)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetHeaters: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	if (!Tank->bHeatersFromSetup)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetHeaters: tank %s already has its heaters; it takes its setup's only when its state has none yet."), *TankId.ToString());
		return false;
	}
	// The tank with the heaters, checked as a whole (models, setpoints, unique ids), then each id against the other tanks.
	FAquariaTankState Candidate = *Tank;
	Candidate.Heaters = Heaters;
	Candidate.bHeatersFromSetup = false;
	TArray<FString> Errors;
	AquariaStateValidation::ValidateTank(Candidate, Errors);
	for (const FAquariaHeaterState& Heater : Heaters)
	{
		if (IsIdInUse(Heater.HeaterId))
		{
			Errors.Add(FString::Printf(TEXT("heater id %s is already used in this simulation."), *Heater.HeaterId.ToString()));
		}
	}
	if (!Errors.IsEmpty())
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("SetHeaters: %s"), *Error);
		}
		return false;
	}
	Tank->Heaters = Heaters;
	Tank->bHeatersFromSetup = false;
	return true;
}

bool FAquariaSimulation::SetTankHeaterSetpoint(const FGuid& TankId, const FGuid& HeaterId, double SetpointC)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankHeaterSetpoint: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::SetHeaterSetpoint(*Tank, HeaterId, SetpointC);
}

bool FAquariaSimulation::SetTankHeaterPowered(const FGuid& TankId, const FGuid& HeaterId, bool bPowered)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankHeaterPowered: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::SetHeaterPowered(*Tank, HeaterId, bPowered);
}

bool FAquariaSimulation::ReplaceTankHeater(const FGuid& TankId, const FGuid& HeaterId, const FAquariaHeaterSpec& Model)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceTankHeater: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::ReplaceHeater(*Tank, HeaterId, Model);
}

namespace AquariaSimulationImpl
{
	/**
	 * After a light or air pump action that changed the tank: the tank's own action gave its
	 * air-driven filters (M14) their new air with default tuning; this redoes their flow with the
	 * host's, so the panels show what the next step will. Returns bChanged.
	 */
	bool RefreshAirDriven(FAquariaTankState& Tank, const FAquariaSimTuning& Tuning, bool bChanged)
	{
		if (bChanged)
		{
			FAquariaTankSimulator::UpdateAirDrivenFilters(Tank, FAquariaTankSimulator::GetLightLevel(Tank), Tuning);
		}
		return bChanged;
	}

	/**
	 * Gives a tank marked to take some equipment from its setup that equipment (lights or air
	 * pumps), checked as a whole tank (models, values, unique ids) and each id against the other
	 * tanks; clears the mark. Logs each refusal under Caller.
	 */
	template <typename StateType, typename IdGetter>
	bool SetFromSetup(TFunctionRef<bool(const FGuid&)> IsIdInUse, FAquariaTankState* Tank, const FGuid& TankId, TArray<StateType> FAquariaTankState::* List, bool FAquariaTankState::* FromSetup,
		const TArray<StateType>& Items, IdGetter GetId, const TCHAR* Caller, const TCHAR* What)
	{
		if (!Tank)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("%s: tank %s is not registered."), Caller, *TankId.ToString());
			return false;
		}
		if (!(Tank->*FromSetup))
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("%s: tank %s already has its %s; it takes its setup's only when its state has none yet."), Caller, *TankId.ToString(), What);
			return false;
		}
		FAquariaTankState Candidate = *Tank;
		Candidate.*List = Items;
		Candidate.*FromSetup = false;
		TArray<FString> Errors;
		AquariaStateValidation::ValidateTank(Candidate, Errors);
		for (const StateType& Item : Items)
		{
			if (IsIdInUse(GetId(Item)))
			{
				Errors.Add(FString::Printf(TEXT("id %s is already used in this simulation."), *GetId(Item).ToString()));
			}
		}
		if (!Errors.IsEmpty())
		{
			for (const FString& Error : Errors)
			{
				UE_LOG(LogAquariaSim, Warning, TEXT("%s: %s"), Caller, *Error);
			}
			return false;
		}
		Tank->*List = Items;
		Tank->*FromSetup = false;
		return true;
	}
}

bool FAquariaSimulation::SetLights(const FGuid& TankId, const TArray<FAquariaLightState>& Lights)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	const bool bSet = AquariaSimulationImpl::SetFromSetup([this](const FGuid& Id) { return IsIdInUse(Id); }, Tank, TankId, &FAquariaTankState::Lights, &FAquariaTankState::bLightsFromSetup, Lights,
		[](const FAquariaLightState& Light) { return Light.LightId; }, TEXT("SetLights"), TEXT("lights"));
	return bSet && AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, true);
}

bool FAquariaSimulation::SetAirPumps(const FGuid& TankId, const TArray<FAquariaAirPumpState>& AirPumps)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	const bool bSet = AquariaSimulationImpl::SetFromSetup([this](const FGuid& Id) { return IsIdInUse(Id); }, Tank, TankId, &FAquariaTankState::AirPumps, &FAquariaTankState::bAirPumpsFromSetup, AirPumps,
		[](const FAquariaAirPumpState& Pump) { return Pump.AirPumpId; }, TEXT("SetAirPumps"), TEXT("air pumps"));
	return bSet && AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, true);
}

bool FAquariaSimulation::SetTankLightSchedule(const FGuid& TankId, const FGuid& LightId, double OnHour, double OffHour)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankLightSchedule: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, FAquariaTankSimulator::SetLightSchedule(*Tank, LightId, OnHour, OffHour));
}

bool FAquariaSimulation::SetTankLightPowered(const FGuid& TankId, const FGuid& LightId, bool bPowered)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankLightPowered: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, FAquariaTankSimulator::SetLightPowered(*Tank, LightId, bPowered));
}

bool FAquariaSimulation::ReplaceTankLight(const FGuid& TankId, const FGuid& LightId, const FAquariaLightSpec& Model)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceTankLight: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, FAquariaTankSimulator::ReplaceLight(*Tank, LightId, Model));
}

bool FAquariaSimulation::SetTankAirPumpMode(const FGuid& TankId, const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankAirPumpMode: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, FAquariaTankSimulator::SetAirPumpMode(*Tank, AirPumpId, Mode));
}

bool FAquariaSimulation::ReplaceTankAirPump(const FGuid& TankId, const FGuid& AirPumpId, const FAquariaAirPumpSpec& Model)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceTankAirPump: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, FAquariaTankSimulator::ReplaceAirPump(*Tank, AirPumpId, Model));
}

bool FAquariaSimulation::SetFeeders(const FGuid& TankId, const TArray<FAquariaFeederState>& Feeders)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	return AquariaSimulationImpl::SetFromSetup([this](const FGuid& Id) { return IsIdInUse(Id); }, Tank, TankId, &FAquariaTankState::Feeders, &FAquariaTankState::bFeedersFromSetup, Feeders,
		[](const FAquariaFeederState& Feeder) { return Feeder.FeederId; }, TEXT("SetFeeders"), TEXT("feeders"));
}

bool FAquariaSimulation::SetTankFeederSchedule(const FGuid& TankId, const FGuid& FeederId, const TArray<double>& Hours)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankFeederSchedule: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::SetFeederSchedule(*Tank, FeederId, Hours);
}

bool FAquariaSimulation::SetTankFeederPortion(const FGuid& TankId, const FGuid& FeederId, double PortionMg)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankFeederPortion: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::SetFeederPortion(*Tank, FeederId, PortionMg);
}

bool FAquariaSimulation::SetTankFeederPowered(const FGuid& TankId, const FGuid& FeederId, bool bPowered)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("SetTankFeederPowered: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::SetFeederPowered(*Tank, FeederId, bPowered);
}

double FAquariaSimulation::RefillTankFeeder(const FGuid& TankId, const FGuid& FeederId)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RefillTankFeeder: tank %s is not registered."), *TankId.ToString());
		return -1.0;
	}
	return FAquariaTankSimulator::RefillFeeder(*Tank, FeederId);
}

bool FAquariaSimulation::ReplaceTankFeeder(const FGuid& TankId, const FGuid& FeederId, const FAquariaFeederSpec& Model)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ReplaceTankFeeder: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::ReplaceFeeder(*Tank, FeederId, Model);
}

bool FAquariaSimulation::InstallTankPart(const FGuid& TankId, const FGuid& PartId, TArray<FString> ModelErrors, TFunctionRef<void(FAquariaTankState&)> Install, const TCHAR* Caller)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("%s: tank %s is not registered."), Caller, *TankId.ToString());
		return false;
	}
	// The model is checked before Install, which would clamp its values into use.
	TArray<FString> Errors = MoveTemp(ModelErrors);
	if (!Errors.IsEmpty())
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("%s: %s"), Caller, *Error);
		}
		return false;
	}
	if (!PartId.IsValid())
	{
		Errors.Add(TEXT("the new part needs a valid id."));
	}
	else if (IsIdInUse(PartId))
	{
		Errors.Add(FString::Printf(TEXT("id %s is already used in this simulation."), *PartId.ToString()));
	}
	FAquariaTankState Candidate = *Tank;
	Install(Candidate);
	AquariaStateValidation::ValidateTank(Candidate, Errors);
	if (!Errors.IsEmpty())
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquariaSim, Warning, TEXT("%s: %s"), Caller, *Error);
		}
		return false;
	}
	*Tank = MoveTemp(Candidate);
	return AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, true);
}

bool FAquariaSimulation::InstallTankHeater(const FGuid& TankId, const FAquariaHeaterSpec& Model, const FGuid& HeaterId, double SetpointC)
{
	TArray<FString> ModelErrors;
	FAquariaTankSimulator::IsUsableHeater(Model, TEXT("The new heater"), ModelErrors);
	return InstallTankPart(TankId, HeaterId, MoveTemp(ModelErrors), [&](FAquariaTankState& Tank)
		{
			Tank.bHeatersFromSetup = false;
			FAquariaTankSimulator::InstallHeater(Tank, Model, HeaterId, SetpointC);
		}, TEXT("InstallTankHeater"));
}

bool FAquariaSimulation::InstallTankLight(const FGuid& TankId, const FAquariaLightSpec& Model, const FGuid& LightId, double OnHour, double OffHour)
{
	TArray<FString> ModelErrors;
	FAquariaTankSimulator::IsUsableLight(Model, TEXT("The new light"), ModelErrors);
	return InstallTankPart(TankId, LightId, MoveTemp(ModelErrors), [&](FAquariaTankState& Tank)
		{
			Tank.bLightsFromSetup = false;
			FAquariaTankSimulator::InstallLight(Tank, Model, LightId, OnHour, OffHour);
		}, TEXT("InstallTankLight"));
}

bool FAquariaSimulation::InstallTankAirPump(const FGuid& TankId, const FAquariaAirPumpSpec& Model, const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
{
	TArray<FString> ModelErrors;
	FAquariaTankSimulator::IsUsableAirPump(Model, TEXT("The new air pump"), ModelErrors);
	return InstallTankPart(TankId, AirPumpId, MoveTemp(ModelErrors), [&](FAquariaTankState& Tank)
		{
			Tank.bAirPumpsFromSetup = false;
			FAquariaTankSimulator::InstallAirPump(Tank, Model, AirPumpId, Mode);
		}, TEXT("InstallTankAirPump"));
}

bool FAquariaSimulation::InstallTankFeeder(const FGuid& TankId, const FAquariaFeederSpec& Model, const FGuid& FeederId, const TArray<double>& Hours, double PortionMg, bool bPowered)
{
	TArray<FString> ModelErrors;
	FAquariaTankSimulator::IsUsableFeeder(Model, TEXT("The new feeder"), ModelErrors);
	return InstallTankPart(TankId, FeederId, MoveTemp(ModelErrors), [&](FAquariaTankState& Tank)
		{
			Tank.bFeedersFromSetup = false;
			FAquariaTankSimulator::InstallFeeder(Tank, Model, FeederId, Hours, PortionMg, bPowered);
		}, TEXT("InstallTankFeeder"));
}

bool FAquariaSimulation::RemoveTankEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("RemoveTankEquipment: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return AquariaSimulationImpl::RefreshAirDriven(*Tank, Tuning, FAquariaTankSimulator::RemoveEquipment(*Tank, EquipmentId, OutKind));
}

bool FAquariaSimulation::ServiceTankEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("ServiceTankEquipment: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	return FAquariaTankSimulator::ServiceEquipment(*Tank, Tuning, EquipmentId, OutKind);
}

bool FAquariaSimulation::TakeEquipmentLives(const FGuid& TankId, TFunctionRef<double(EAquariaEquipmentKind, FName)> LifeOf)
{
	FAquariaTankState* Tank = Tanks.Find(TankId);
	if (!Tank)
	{
		UE_LOG(LogAquariaSim, Warning, TEXT("TakeEquipmentLives: tank %s is not registered."), *TankId.ToString());
		return false;
	}
	if (!Tank->bLivesFromModels)
	{
		return false;
	}
	const auto Hours = [&LifeOf](EAquariaEquipmentKind Kind, FName ModelId)
	{
		const double Life = LifeOf(Kind, ModelId);
		return FMath::IsFinite(Life) ? FMath::Clamp(Life, 0.0, AquariaWear::MaxLifeHours) : 0.0;
	};
	for (FAquariaFilterState& Filter : Tank->Filters)
	{
		Filter.PumpLifeHours = Filter.IsAirDriven() ? 0.0 : Hours(EAquariaEquipmentKind::Filter, Filter.ModelId);
	}
	for (FAquariaHeaterState& Heater : Tank->Heaters)
	{
		Heater.LifeHours = Hours(EAquariaEquipmentKind::Heater, Heater.ModelId);
	}
	for (FAquariaAirPumpState& Pump : Tank->AirPumps)
	{
		Pump.LifeHours = Hours(EAquariaEquipmentKind::AirPump, Pump.ModelId);
	}
	for (FAquariaFeederState& Feeder : Tank->Feeders)
	{
		const double Feedings = LifeOf(EAquariaEquipmentKind::Feeder, Feeder.ModelId);
		// Clamped before rounding: a huge value would not fit an int32.
		Feeder.LifeFeedings = FMath::IsFinite(Feedings) ? FMath::RoundToInt32(FMath::Clamp(Feedings, 0.0, static_cast<double>(AquariaWear::MaxLifeFeedings))) : 0;
	}
	Tank->bLivesFromModels = false;
	return true;
}

const FAquariaStepReport* FAquariaSimulation::FindLastReport(const FGuid& TankId) const
{
	return LastReports.Find(TankId);
}
