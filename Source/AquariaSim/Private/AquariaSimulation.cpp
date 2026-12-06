#include "AquariaSimulation.h"
#include "AquariaSim.h"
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

const FAquariaStepReport* FAquariaSimulation::FindLastReport(const FGuid& TankId) const
{
	return LastReports.Find(TankId);
}
