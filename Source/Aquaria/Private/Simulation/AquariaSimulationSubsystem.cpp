#include "Simulation/AquariaSimulationSubsystem.h"

#include "Aquaria.h"
#include "AquariaObjectives.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"
#include "AquariaUnlocks.h"
#include "Data/AquariaObjectiveDefinition.h"
#include "Engine/World.h"
#include "GeneralProjectSettings.h"
#include "Save/AquariaSaveCodec.h"

bool UAquariaSimulationSubsystem::SupportsWorldType(EWorldType::Type WorldType)
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UAquariaSimulationSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return SupportsWorldType(WorldType);
}

void UAquariaSimulationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	TArray<FString> Errors;
	if (!Simulation.Tuning.Validate(Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquaria, Error, TEXT("Simulation tuning: %s"), *Error);
		}
	}
	Errors.Reset();
	if (!Simulation.Guidance.Validate(Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquaria, Error, TEXT("Water guidance: %s"), *Error);
		}
	}
}

void UAquariaSimulationSubsystem::Deinitialize()
{
	OnTankFed.Clear();
	OnTankStepped.Clear();
	OnTankChanged.Clear();
	OnClockChanged.Clear();
	OnTankReplaced.Clear();
	OnScapeChanged.Clear();
	Owners.Reset();
	UnsavedTanks.Reset();
	Super::Deinitialize();
}

void UAquariaSimulationSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AdvanceRealTime(DeltaTime);
}

TStatId UAquariaSimulationSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAquariaSimulationSubsystem, STATGROUP_Tickables);
}

bool UAquariaSimulationSubsystem::IsTickable() const
{
	return Simulation.GetTankCount() > 0;
}

const FAquariaTankState* UAquariaSimulationSubsystem::AcquireTank(const FGuid& TankId, const UObject* Owner, TFunctionRef<FAquariaTankState()> MakeInitial, bool bSaved)
{
	if (!TankId.IsValid() || !Owner)
	{
		UE_LOG(LogAquaria, Error, TEXT("AcquireTank needs a valid tank id and an owner (id %s, owner %s)."), *TankId.ToString(), *GetNameSafe(Owner));
		return nullptr;
	}
	if (const TWeakObjectPtr<const UObject>* Existing = Owners.Find(TankId))
	{
		if (Existing->IsValid() && Existing->Get() != Owner)
		{
			UE_LOG(LogAquaria, Error, TEXT("Tank id %s is already used by %s; %s cannot use it too."), *TankId.ToString(), *GetNameSafe(Existing->Get()), *GetNameSafe(Owner));
			return nullptr;
		}
	}

	bool bAdded = false;
	const FAquariaTankState* State = Simulation.FindOrAddTank(TankId, MakeInitial, bAdded);
	if (!State)
	{
		return nullptr;
	}
	Owners.Add(TankId, Owner);
	if (bSaved)
	{
		UnsavedTanks.Remove(TankId);
	}
	else
	{
		UnsavedTanks.Add(TankId);
	}
	OnTankChanged.Broadcast(TankId);
	// Adding a tank may have moved the others: look the state up again after the broadcast.
	return Simulation.FindTank(TankId);
}

bool UAquariaSimulationSubsystem::ReleaseTank(const FGuid& TankId, const UObject* Owner, bool bRemoveState)
{
	const TWeakObjectPtr<const UObject>* Existing = Owners.Find(TankId);
	if (!Existing || !Owner || (Existing->IsValid() && Existing->Get() != Owner))
	{
		return false;
	}
	Owners.Remove(TankId);
	if (bRemoveState)
	{
		Simulation.RemoveTank(TankId);
		UnsavedTanks.Remove(TankId);
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::RemoveUnownedTank(const FGuid& TankId)
{
	const TWeakObjectPtr<const UObject>* Existing = Owners.Find(TankId);
	if (!Simulation.ContainsTank(TankId) || (Existing && Existing->IsValid()))
	{
		return false;
	}
	Owners.Remove(TankId);
	Simulation.RemoveTank(TankId);
	UnsavedTanks.Remove(TankId);
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::IsTankSaved(const FGuid& TankId) const
{
	return Simulation.ContainsTank(TankId) && !UnsavedTanks.Contains(TankId);
}

FAquariaSaveData UAquariaSimulationSubsystem::CaptureSaveData() const
{
	FAquariaSaveData Data;
	Data.SchemaVersion = AquariaSave::CurrentSchemaVersion;
	Data.SavedAtUtc = FDateTime::UtcNow();
	Data.GameVersion = GetDefault<UGeneralProjectSettings>()->ProjectVersion;
	if (const UWorld* World = GetWorld())
	{
		Data.MapName = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	}
	Data.TimeScale = Simulation.Clock.TimeScale;
	Data.bPaused = Simulation.Clock.bPaused;
	Data.AccumulatedSeconds = Simulation.Clock.AccumulatedSeconds;
	Data.Economy = Simulation.Economy;
	Data.Progression = Simulation.Progression;
	for (const FGuid& TankId : Simulation.GetTankIds())
	{
		if (!UnsavedTanks.Contains(TankId))
		{
			Data.Tanks.Add(*Simulation.FindTank(TankId));
		}
	}
	return Data;
}

bool UAquariaSimulationSubsystem::ApplySaveData(const FAquariaSaveData& Data, FAquariaLoadReport& OutReport)
{
	// Check everything before changing anything: a load either happens completely or not at all.
	TSet<FGuid> SavedIds;
	for (const FAquariaTankState& Tank : Data.Tanks)
	{
		AquariaStateValidation::ValidateTank(Tank, OutReport.Errors);
		bool bDuplicate = false;
		SavedIds.Add(Tank.TankId, &bDuplicate);
		if (bDuplicate)
		{
			OutReport.Errors.Add(FString::Printf(TEXT("Tank %s is in the save more than once."), *Tank.TankId.ToString()));
		}
		if (UnsavedTanks.Contains(Tank.TankId))
		{
			OutReport.Errors.Add(FString::Printf(TEXT("Tank %s runs under a temporary id in this world and cannot be loaded into."), *Tank.TankId.ToString()));
		}
	}
	if (!FMath::IsFinite(Data.TimeScale) || Data.TimeScale <= 0.0)
	{
		OutReport.Errors.Add(FString::Printf(TEXT("The saved time scale %g is not a positive number."), Data.TimeScale));
	}
	if (!FMath::IsFinite(Data.AccumulatedSeconds) || Data.AccumulatedSeconds < 0.0)
	{
		OutReport.Errors.Add(FString::Printf(TEXT("The saved clock remainder %g s is not a number of at least 0."), Data.AccumulatedSeconds));
	}
	AquariaEconomy::Validate(Data.Economy, OutReport.Errors);
	AquariaObjectives::ValidateProgression(Data.Progression, OutReport.Errors);
	if (OutReport.Errors.Num() > 0)
	{
		for (const FString& Error : OutReport.Errors)
		{
			UE_LOG(LogAquaria, Warning, TEXT("Load refused: %s"), *Error);
		}
		return false;
	}

	TArray<FGuid> Loaded;
	for (const FAquariaTankState& Tank : Data.Tanks)
	{
		FAquariaTankState Copy = Tank;
		if (Simulation.ContainsTank(Tank.TankId))
		{
			Simulation.ReplaceTank(MoveTemp(Copy));
			OutReport.ReplacedTanks.Add(Tank.TankId);
		}
		else
		{
			Simulation.AddTank(MoveTemp(Copy));
			OutReport.AddedTanks.Add(Tank.TankId);
		}
		Loaded.Add(Tank.TankId);
	}
	for (const FGuid& TankId : Simulation.GetTankIds())
	{
		if (!SavedIds.Contains(TankId))
		{
			OutReport.KeptTanks.Add(TankId);
		}
	}

	// The remainder is always less than one step, whatever the step length was when it was saved.
	Simulation.Clock.TimeScale = Data.TimeScale;
	Simulation.Clock.bPaused = Data.bPaused;
	Simulation.Clock.AccumulatedSeconds = FMath::Clamp(Data.AccumulatedSeconds, 0.0, FMath::Max(Simulation.Clock.StepSeconds, 0.0) * (1.0 - UE_DOUBLE_KINDA_SMALL_NUMBER));
	// The economy is the player's, not a tank's: the save's replaces the world's (M17).
	Simulation.Economy = Data.Economy;
	// So is the progression (M19). Its peak is never below the reputation it was saved with (M20).
	Simulation.Progression = Data.Progression;
	AquariaUnlocks::NoteReputation(Simulation.Progression, Simulation.Economy.Reputation);

	for (const FGuid& TankId : Loaded)
	{
		OnTankReplaced.Broadcast(TankId);
		OnTankChanged.Broadcast(TankId);
	}
	OnClockChanged.Broadcast();
	UE_LOG(LogAquaria, Log, TEXT("Loaded %d tank(s): %d replaced, %d added; %d kept their state."), Loaded.Num(), OutReport.ReplacedTanks.Num(), OutReport.AddedTanks.Num(), OutReport.KeptTanks.Num());
	return true;
}

const FAquariaTankState* UAquariaSimulationSubsystem::FindTank(const FGuid& TankId) const
{
	return Simulation.FindTank(TankId);
}

const FAquariaStepReport* UAquariaSimulationSubsystem::FindLastReport(const FGuid& TankId) const
{
	return Simulation.FindLastReport(TankId);
}

const UObject* UAquariaSimulationSubsystem::FindTankOwner(const FGuid& TankId) const
{
	const TWeakObjectPtr<const UObject>* Existing = Owners.Find(TankId);
	return Existing ? Existing->Get() : nullptr;
}

int32 UAquariaSimulationSubsystem::GetTankCount() const
{
	return Simulation.GetTankCount();
}

TArray<FGuid> UAquariaSimulationSubsystem::GetTankIds() const
{
	return Simulation.GetTankIds();
}

bool UAquariaSimulationSubsystem::FeedTank(const FGuid& TankId, double FoodMg, FAquariaFeedResult& OutResult)
{
	OutResult = FAquariaFeedResult();
	if (!FMath::IsFinite(FoodMg) || FoodMg <= 0.0)
	{
		UE_LOG(LogAquaria, Warning, TEXT("Feeding tank %s ignored: %g mg is not a positive amount."), *TankId.ToString(), FoodMg);
		return false;
	}
	if (!Simulation.FeedTank(TankId, FoodMg, OutResult))
	{
		return false;
	}
	OnTankFed.Broadcast(TankId, OutResult);
	OnTankChanged.Broadcast(TankId);
	return true;
}

double UAquariaSimulationSubsystem::GetDailyRationMg(const FGuid& TankId) const
{
	const FAquariaTankState* Tank = Simulation.FindTank(TankId);
	return Tank ? FAquariaTankSimulator::GetDailyRationMg(*Tank, Simulation.Tuning) : 0.0;
}

bool UAquariaSimulationSubsystem::ChangeWater(const FGuid& TankId, double Fraction)
{
	if (!Simulation.ChangeTankWater(TankId, Fraction))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

double UAquariaSimulationSubsystem::AddBuffer(const FGuid& TankId)
{
	const double AddedDkh = Simulation.AddTankBuffer(TankId);
	if (AddedDkh > 0.0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return AddedDkh;
}

bool UAquariaSimulationSubsystem::PutScapeItem(const FGuid& TankId, const FAquariaScapeItemState& Item, const FAquariaPlantSpec* Plant)
{
	if (!Simulation.PutScapeItem(TankId, Item, Plant))
	{
		return false;
	}
	OnScapeChanged.Broadcast(TankId);
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::RemoveScapeItem(const FGuid& TankId, const FGuid& ItemId)
{
	if (!Simulation.RemoveScapeItem(TankId, ItemId))
	{
		return false;
	}
	OnScapeChanged.Broadcast(TankId);
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetScape(const FGuid& TankId, const TArray<FAquariaScapeItemState>& Items, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness)
{
	if (!Simulation.SetScape(TankId, Items, PlantSpecs, NewPlantFullness))
	{
		return false;
	}
	OnScapeChanged.Broadcast(TankId);
	OnTankChanged.Broadcast(TankId);
	return true;
}

int32 UAquariaSimulationSubsystem::SyncPlants(const FGuid& TankId, const TMap<FName, FAquariaPlantSpec>& PlantSpecs, double NewPlantFullness,
	const TSet<FName>& NotPlants, int32* OutAdded)
{
	const int32 Changed = Simulation.SyncPlants(TankId, PlantSpecs, NewPlantFullness, NotPlants, OutAdded);
	if (Changed > 0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return Changed;
}

double UAquariaSimulationSubsystem::TrimPlant(const FGuid& TankId, const FGuid& ItemId)
{
	const double CutMg = Simulation.TrimPlant(TankId, ItemId);
	if (CutMg > 0.0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return CutMg;
}

int32 UAquariaSimulationSubsystem::TrimAllPlants(const FGuid& TankId)
{
	const int32 Trimmed = Simulation.TrimAllPlants(TankId);
	if (Trimmed > 0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return Trimmed;
}

double UAquariaSimulationSubsystem::ScrubGlass(const FGuid& TankId)
{
	const double LooseMg = Simulation.ScrubGlass(TankId);
	if (LooseMg > 0.0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return LooseMg;
}

int32 UAquariaSimulationSubsystem::RemoveDeadFish(const FGuid& TankId)
{
	const int32 Removed = Simulation.RemoveDeadFish(TankId);
	if (Removed > 0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return Removed;
}

TArray<FGuid> UAquariaSimulationSubsystem::AddTankFish(const FGuid& TankId, FName SpeciesId, int32 Count)
{
	TArray<FGuid> Added = Simulation.AddTankFish(TankId, SpeciesId, Count);
	if (!Added.IsEmpty())
	{
		OnTankChanged.Broadcast(TankId);
	}
	return Added;
}

bool UAquariaSimulationSubsystem::RemoveTankFish(const FGuid& TankId, const FGuid& FishId)
{
	const bool bRemoved = Simulation.RemoveTankFish(TankId, FishId);
	if (bRemoved)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return bRemoved;
}

int32 UAquariaSimulationSubsystem::SetSpecies(const FGuid& TankId, const TArray<FAquariaTankSpecies>& Entries)
{
	const int32 Changed = Simulation.SetSpecies(TankId, Entries);
	if (Changed > 0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return Changed;
}

bool UAquariaSimulationSubsystem::SetClimate(const FGuid& TankId, const FAquariaRoomClimate& Room, double HeatLossWPerK)
{
	if (!Simulation.SetClimate(TankId, Room, HeatLossWPerK))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetHeaters(const FGuid& TankId, const TArray<FAquariaHeaterState>& Heaters)
{
	if (!Simulation.SetHeaters(TankId, Heaters))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetHeaterSetpoint(const FGuid& TankId, const FGuid& HeaterId, double SetpointC)
{
	if (!Simulation.SetTankHeaterSetpoint(TankId, HeaterId, SetpointC))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetHeaterPowered(const FGuid& TankId, const FGuid& HeaterId, bool bPowered)
{
	if (!Simulation.SetTankHeaterPowered(TankId, HeaterId, bPowered))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::ReplaceHeater(const FGuid& TankId, const FGuid& HeaterId, const FAquariaHeaterSpec& Model)
{
	if (!Simulation.ReplaceTankHeater(TankId, HeaterId, Model))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetLights(const FGuid& TankId, const TArray<FAquariaLightState>& Lights)
{
	if (!Simulation.SetLights(TankId, Lights))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetAirPumps(const FGuid& TankId, const TArray<FAquariaAirPumpState>& AirPumps)
{
	if (!Simulation.SetAirPumps(TankId, AirPumps))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetFeeders(const FGuid& TankId, const TArray<FAquariaFeederState>& Feeders)
{
	if (!Simulation.SetFeeders(TankId, Feeders))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetFeederSchedule(const FGuid& TankId, const FGuid& FeederId, const TArray<double>& Hours)
{
	if (!Simulation.SetTankFeederSchedule(TankId, FeederId, Hours))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetFeederPortion(const FGuid& TankId, const FGuid& FeederId, double PortionMg)
{
	if (!Simulation.SetTankFeederPortion(TankId, FeederId, PortionMg))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetFeederPowered(const FGuid& TankId, const FGuid& FeederId, bool bPowered)
{
	if (!Simulation.SetTankFeederPowered(TankId, FeederId, bPowered))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

double UAquariaSimulationSubsystem::RefillFeeder(const FGuid& TankId, const FGuid& FeederId)
{
	const double Added = Simulation.RefillTankFeeder(TankId, FeederId);
	if (Added >= 0.0)
	{
		OnTankChanged.Broadcast(TankId);
	}
	return Added;
}

bool UAquariaSimulationSubsystem::ReplaceFeeder(const FGuid& TankId, const FGuid& FeederId, const FAquariaFeederSpec& Model)
{
	if (!Simulation.ReplaceTankFeeder(TankId, FeederId, Model))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::InstallHeater(const FGuid& TankId, const FAquariaHeaterSpec& Model, const FGuid& HeaterId, double SetpointC)
{
	if (!Simulation.InstallTankHeater(TankId, Model, HeaterId, SetpointC))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::InstallLight(const FGuid& TankId, const FAquariaLightSpec& Model, const FGuid& LightId, double OnHour, double OffHour)
{
	if (!Simulation.InstallTankLight(TankId, Model, LightId, OnHour, OffHour))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::InstallAirPump(const FGuid& TankId, const FAquariaAirPumpSpec& Model, const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
{
	if (!Simulation.InstallTankAirPump(TankId, Model, AirPumpId, Mode))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::InstallFeeder(const FGuid& TankId, const FAquariaFeederSpec& Model, const FGuid& FeederId, const TArray<double>& Hours, double PortionMg, bool bPowered)
{
	if (!Simulation.InstallTankFeeder(TankId, Model, FeederId, Hours, PortionMg, bPowered))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::RemoveEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind)
{
	if (!Simulation.RemoveTankEquipment(TankId, EquipmentId, OutKind))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::ServiceEquipment(const FGuid& TankId, const FGuid& EquipmentId, EAquariaEquipmentKind* OutKind)
{
	if (!Simulation.ServiceTankEquipment(TankId, EquipmentId, OutKind))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::TakeEquipmentLives(const FGuid& TankId, TFunctionRef<double(EAquariaEquipmentKind, FName)> LifeOf)
{
	if (!Simulation.TakeEquipmentLives(TankId, LifeOf))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetLightSchedule(const FGuid& TankId, const FGuid& LightId, double OnHour, double OffHour)
{
	if (!Simulation.SetTankLightSchedule(TankId, LightId, OnHour, OffHour))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetLightPowered(const FGuid& TankId, const FGuid& LightId, bool bPowered)
{
	if (!Simulation.SetTankLightPowered(TankId, LightId, bPowered))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::ReplaceLight(const FGuid& TankId, const FGuid& LightId, const FAquariaLightSpec& Model)
{
	if (!Simulation.ReplaceTankLight(TankId, LightId, Model))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::SetAirPumpMode(const FGuid& TankId, const FGuid& AirPumpId, EAquariaAirPumpMode Mode)
{
	if (!Simulation.SetTankAirPumpMode(TankId, AirPumpId, Mode))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::ReplaceAirPump(const FGuid& TankId, const FGuid& AirPumpId, const FAquariaAirPumpSpec& Model)
{
	if (!Simulation.ReplaceTankAirPump(TankId, AirPumpId, Model))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::ReplaceFilter(const FGuid& TankId, const FGuid& FilterId, const FAquariaFilterModelSpec& Model)
{
	if (!Simulation.ReplaceTankFilter(TankId, FilterId, Model))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::CleanFilterMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method)
{
	if (!Simulation.CleanTankMedia(TankId, FilterId, SlotId, Method))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

bool UAquariaSimulationSubsystem::ReplaceFilterMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, const FAquariaMediaSlotSpec& Medium)
{
	if (!Simulation.ReplaceTankMedia(TankId, FilterId, SlotId, Medium))
	{
		return false;
	}
	OnTankChanged.Broadcast(TankId);
	return true;
}

int32 UAquariaSimulationSubsystem::AdvanceRealTime(double RealDeltaSeconds)
{
	const int32 Steps = Simulation.AdvanceRealTime(RealDeltaSeconds);
	if (Steps > 0)
	{
		BroadcastSteppedTanks();
	}
	return Steps;
}

void UAquariaSimulationSubsystem::RunSteps(int32 Steps)
{
	if (Steps <= 0)
	{
		return;
	}
	Simulation.RunSteps(Steps);
	BroadcastSteppedTanks();
}

void UAquariaSimulationSubsystem::BroadcastSteppedTanks()
{
	if (!OnTankStepped.IsBound())
	{
		return;
	}
	// Listeners may add or remove tanks: iterate over a copy of the ids and look each up again.
	for (const FGuid& TankId : Simulation.GetTankIds())
	{
		if (const FAquariaStepReport* Report = Simulation.FindLastReport(TankId))
		{
			const FAquariaStepReport ReportCopy = *Report;
			OnTankStepped.Broadcast(TankId, ReportCopy);
		}
	}
}

void UAquariaSimulationSubsystem::SetPaused(bool bPaused)
{
	if (Simulation.Clock.bPaused != bPaused)
	{
		Simulation.Clock.bPaused = bPaused;
		OnClockChanged.Broadcast();
	}
}

bool UAquariaSimulationSubsystem::IsPaused() const
{
	return Simulation.Clock.bPaused;
}

void UAquariaSimulationSubsystem::SetTimeScale(double TimeScale)
{
	if (!FMath::IsFinite(TimeScale) || TimeScale <= 0.0)
	{
		UE_LOG(LogAquaria, Warning, TEXT("Ignored invalid simulation time scale %g."), TimeScale);
		return;
	}
	if (Simulation.Clock.TimeScale != TimeScale)
	{
		Simulation.Clock.TimeScale = TimeScale;
		OnClockChanged.Broadcast();
	}
}

double UAquariaSimulationSubsystem::GetTimeScale() const
{
	return Simulation.Clock.TimeScale;
}

const FAquariaSimClock& UAquariaSimulationSubsystem::GetClock() const
{
	return Simulation.Clock;
}

const FAquariaSimTuning& UAquariaSimulationSubsystem::GetTuning() const
{
	return Simulation.Tuning;
}

const FAquariaWaterGuidance& UAquariaSimulationSubsystem::GetWaterGuidance() const
{
	return Simulation.Guidance;
}

const FAquariaEconomyState& UAquariaSimulationSubsystem::GetEconomy() const
{
	return Simulation.Economy;
}

const FAquariaProgressionState& UAquariaSimulationSubsystem::GetProgression() const
{
	return Simulation.Progression;
}

bool UAquariaSimulationSubsystem::SetObjectives(TArray<FAquariaObjectiveSpec> Specs)
{
	if (!Simulation.SetObjectives(MoveTemp(Specs)))
	{
		return false;
	}
	ObjectiveCatalog.Reset();
	return true;
}

bool UAquariaSimulationSubsystem::SetObjectiveCatalog(const UAquariaObjectiveCatalog& Catalog)
{
	if (!Simulation.SetObjectives(Catalog.GetSpecs()))
	{
		return false;
	}
	ObjectiveCatalog = &Catalog;
	return true;
}

const TArray<FAquariaObjectiveSpec>& UAquariaSimulationSubsystem::GetObjectives() const
{
	return Simulation.GetObjectives();
}

const UAquariaObjectiveCatalog* UAquariaSimulationSubsystem::GetObjectiveCatalog() const
{
	return ObjectiveCatalog.Get();
}

EAquariaPurchaseResult UAquariaSimulationSubsystem::BuyTank(const FAquariaCharge& Charge, FAquariaTankState&& NewTank)
{
	const EAquariaPurchaseResult Result = Simulation.BuyTank(Charge, MoveTemp(NewTank));
	if (Result == EAquariaPurchaseResult::Done)
	{
		OnTankChanged.Broadcast(Charge.TankId);
	}
	return Result;
}

EAquariaPurchaseResult UAquariaSimulationSubsystem::Buy(const FAquariaCharge& Charge, TFunctionRef<bool()> Action)
{
	const EAquariaPurchaseResult Result = Simulation.Buy(Charge, Action);
	if (Result == EAquariaPurchaseResult::Done && Charge.Coins > 0.0)
	{
		OnTankChanged.Broadcast(Charge.TankId);
	}
	return Result;
}
