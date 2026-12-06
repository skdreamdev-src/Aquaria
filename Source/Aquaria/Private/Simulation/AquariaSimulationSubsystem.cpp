#include "Simulation/AquariaSimulationSubsystem.h"

#include "Aquaria.h"
#include "AquariaTankSimulator.h"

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
	Owners.Reset();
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

const FAquariaTankState* UAquariaSimulationSubsystem::AcquireTank(const FGuid& TankId, const UObject* Owner, TFunctionRef<FAquariaTankState()> MakeInitial)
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
	}
	OnTankChanged.Broadcast(TankId);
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

bool UAquariaSimulationSubsystem::CleanFilterMedia(const FGuid& TankId, const FGuid& FilterId, const FGuid& SlotId, EAquariaMediaCleaning Method)
{
	if (!Simulation.CleanTankMedia(TankId, FilterId, SlotId, Method))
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
