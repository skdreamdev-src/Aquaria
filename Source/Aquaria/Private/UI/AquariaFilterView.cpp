#include "UI/AquariaFilterView.h"

#include "AquariaCycling.h"
#include "AquariaEquipmentState.h"
#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Data/AquariaEquipmentDefinition.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "UI/AquariaUnlockView.h"

#define LOCTEXT_NAMESPACE "AquariaFilterView"

namespace AquariaFilterViewImpl
{
	using namespace AquariaUIFormat;

	/** Debris load from which mechanical media count as clogging (Caution), and as full (Danger). */
	constexpr double CloggingLoad = 0.5;
	constexpr double FullLoad = 0.8;

	/** Share of nominal flow below which flow counts as reduced (Caution), and as very low (Danger). */
	constexpr double ReducedFlow = 0.5;
	constexpr double VeryLowFlow = 0.25;

	/** Agitation from which a return counts as stirring the surface strongly, and below which gently (1 is a canister's nozzle). */
	constexpr double StrongAgitation = 1.5;
	constexpr double GentleAgitation = 0.75;

	const UAquariaFilterModelDefinition* FindModel(const FAquariaFiltrationViewInput& Input, FName ModelId)
	{
		for (const UAquariaFilterModelDefinition* Model : Input.Models)
		{
			if (Model && Model->Spec.ModelId == ModelId)
			{
				return Model;
			}
		}
		return Input.EquipmentCatalog ? Input.EquipmentCatalog->FindFilter(ModelId) : nullptr;
	}

	/** The air the running air pumps push now, shared by Count air-driven filters (as the simulation shares it). */
	double AirShareLph(const FAquariaTankState& Tank, int32 Count)
	{
		return Count > 0 ? FAquariaTankSimulator::GetRunningAirflowLph(Tank, FAquariaTankSimulator::GetLightLevel(Tank)) / Count : 0.0;
	}

	int32 CountAirDriven(const FAquariaTankState& Tank)
	{
		int32 Count = 0;
		for (const FAquariaFilterState& Filter : Tank.Filters)
		{
			Count += Filter.IsAirDriven() ? 1 : 0;
		}
		return Count;
	}

	/** Why an air-driven filter gets no air now, and how serious it is. */
	FText NoAirReason(const FAquariaTankState& Tank, EAquariaWaterBand& OutBand)
	{
		OutBand = EAquariaWaterBand::Danger;
		if (Tank.AirPumps.IsEmpty())
		{
			return LOCTEXT("NoAirNoPump", "No flow: it is driven by an air pump, and the tank has none.");
		}
		// Worn out (M16): every pump set to run has a diaphragm worn through.
		const bool bAnyWorkingOn = Tank.AirPumps.ContainsByPredicate([](const FAquariaAirPumpState& Pump) { return Pump.Mode != EAquariaAirPumpMode::Off && !Pump.HasFailed(); });
		const bool bAnyFailedOn = Tank.AirPumps.ContainsByPredicate([](const FAquariaAirPumpState& Pump) { return Pump.Mode != EAquariaAirPumpMode::Off && Pump.HasFailed(); });
		if (bAnyFailedOn && !bAnyWorkingOn)
		{
			return LOCTEXT("NoAirWorn", "No flow: the air pump that drives it has worn through its diaphragm and pushes no air. Fit a new one (Equipment panel).");
		}
		const bool bNightPump = Tank.AirPumps.ContainsByPredicate([](const FAquariaAirPumpState& Pump) { return Pump.Mode == EAquariaAirPumpMode::LightsOff; });
		if (bNightPump)
		{
			OutBand = EAquariaWaterBand::Caution;
			return LOCTEXT("NoAirNight", "No flow now: its air pump runs only while the lights are off, so it filters only at night.");
		}
		return LOCTEXT("NoAirOff", "No flow: the air pump that drives it is off.");
	}

	FText MediaName(const UAquariaFilterMediaCatalog* Catalog, FName MediaId)
	{
		const UAquariaFilterMediaDefinition* Medium = Catalog ? Catalog->FindMedium(MediaId) : nullptr;
		return Medium && !Medium->DisplayName.IsEmpty() ? Medium->DisplayName : NameFromId(MediaId);
	}

	FText TargetLabel(EAquariaChemicalTarget Target)
	{
		switch (Target)
		{
		case EAquariaChemicalTarget::DissolvedOrganics: return LOCTEXT("TargetOrganics", "dissolved organics (the yellow-brown tint)");
		case EAquariaChemicalTarget::Ammonia:           return LOCTEXT("TargetAmmonia", "ammonia");
		default:                                        return LOCTEXT("TargetNone", "nothing");
		}
	}

	/** Whether a medium holds bacteria that swapping it out would lose. */
	bool HasBacteria(const FAquariaMediaSlotState& Slot)
	{
		return Slot.BioCapacityMgNPerDay > 0.0 && FMath::Max(Slot.AobMaturity, Slot.NobMaturity) > 0.0;
	}

	/** Rate per game day of an amount the last report accumulated, or a negative value if unknown. */
	double PerDay(double Amount, const FAquariaStepReport* Report, double StepSeconds)
	{
		const double Seconds = Report ? Report->Steps * StepSeconds : 0.0;
		return Seconds > 0.0 && FMath::IsFinite(Amount) ? Amount / Seconds * AquariaUnits::SecondsPerDay : -1.0;
	}
}

const FAquariaFilterView* FAquariaFiltrationView::FindFilter(const FGuid& FilterId) const
{
	return Filters.FindByPredicate([&FilterId](const FAquariaFilterView& F) { return F.FilterId == FilterId; });
}

double AquariaFilterView::GetSlotLoad(const FAquariaMediaSlotState& Slot)
{
	return Slot.DebrisCapacityMg > 0.0 ? FMath::Clamp(Slot.GetDebrisMg() / Slot.DebrisCapacityMg, 0.0, 1.0) : 0.0;
}

FText AquariaFilterView::ProcessLabel(EAquariaFilterProcess Process)
{
	switch (Process)
	{
	case EAquariaFilterProcess::Biological: return LOCTEXT("ProcessBiological", "Biological");
	case EAquariaFilterProcess::Chemical:   return LOCTEXT("ProcessChemical", "Chemical");
	default:                                return LOCTEXT("ProcessMechanical", "Mechanical");
	}
}

TArray<FAquariaMediaActionView> AquariaFilterView::GetActions(EAquariaFilterProcess Process, const FAquariaSimTuning& Tuning)
{
	using namespace AquariaUIFormat;
	TArray<FAquariaMediaActionView> Actions;
	if (Process == EAquariaFilterProcess::Chemical)
	{
		// Chemical media are not rinsed: rinsing does not empty them (GetChemicalActions).
		return Actions;
	}

	FAquariaMediaActionView Gentle;
	Gentle.Method = EAquariaMediaCleaning::GentleRinseInTankWater;
	Gentle.Label = LOCTEXT("ActionGentle", "Rinse in tank water");
	Gentle.Consequence = FText::Format(LOCTEXT("ActionGentleConsequence", "Removes about {0} of the debris; about {1} of the bacteria are lost."),
		Percent(Tuning.GentleRinseDebrisRemoved), Percent(Tuning.GentleRinseBacteriaLoss));
	Actions.Add(Gentle);

	FAquariaMediaActionView Tap;
	Tap.Method = EAquariaMediaCleaning::RinseInTapWater;
	Tap.Label = LOCTEXT("ActionTap", "Rinse under tap water");
	Tap.Consequence = FText::Format(LOCTEXT("ActionTapConsequence", "Removes about {0} of the debris, but chlorinated tap water kills about {1} of the bacteria."),
		Percent(Tuning.TapWaterRinseDebrisRemoved), Percent(Tuning.TapWaterRinseBacteriaLoss));
	Tap.bNeedsConfirmation = true;
	Actions.Add(Tap);

	FAquariaMediaActionView Replace;
	Replace.Method = EAquariaMediaCleaning::Replace;
	Replace.Label = LOCTEXT("ActionReplace", "Replace with new media");
	Replace.Consequence = LOCTEXT("ActionReplaceConsequence", "No debris, but no bacteria either: they must regrow, and ammonia and nitrite can rise meanwhile.");
	Replace.bNeedsConfirmation = true;
	Actions.Add(Replace);
	return Actions;
}

TArray<FAquariaMediaSwapView> AquariaFilterView::GetSwaps(const FAquariaMediaSlotState& Slot, const UAquariaFilterMediaCatalog* Catalog)
{
	TArray<FAquariaMediaSwapView> Swaps;
	if (!Catalog)
	{
		return Swaps;
	}
	const bool bInert = Slot.Process == EAquariaFilterProcess::Chemical && !Slot.IsActiveChemical();
	for (const UAquariaFilterMediaDefinition* Medium : Catalog->GetMediaFor(Slot.Process))
	{
		const bool bSameKind = Medium->GetMediaId() == Slot.MediaId;
		if (bSameKind && !bInert)
		{
			continue;
		}
		FAquariaMediaSwapView Swap;
		Swap.MediaId = Medium->GetMediaId();
		Swap.Label = FText::Format(bSameKind ? LOCTEXT("SwapFresh", "Replace with fresh: {0}") : LOCTEXT("SwapFor", "Swap for: {0}"), AquariaFilterViewImpl::MediaName(Catalog, Medium->GetMediaId()));
		Swap.bNeedsConfirmation = AquariaFilterViewImpl::HasBacteria(Slot);
		const FText Loss = Slot.Process == EAquariaFilterProcess::Chemical
			? LOCTEXT("SwapLossChemical", "What the old medium holds leaves with it.")
			: Swap.bNeedsConfirmation
			? LOCTEXT("SwapLossBacteria", "The old medium's debris and bacteria go with it: the bacteria must regrow.")
			: LOCTEXT("SwapLossDebris", "The old medium's debris goes with it.");
		Swap.Consequence = Medium->Description.IsEmpty() ? Loss : FText::Format(LOCTEXT("SwapConsequence", "{0} {1}"), Medium->Description, Loss);
		Swaps.Add(MoveTemp(Swap));
	}
	return Swaps;
}

FText AquariaFilterView::FilterTypeLabel(EAquariaFilterType Type)
{
	switch (Type)
	{
	case EAquariaFilterType::HangOnBack: return LOCTEXT("TypeHangOnBack", "Hang-on-back filter");
	case EAquariaFilterType::Internal:   return LOCTEXT("TypeInternal", "Internal filter");
	case EAquariaFilterType::Sponge:     return LOCTEXT("TypeSponge", "Air-driven sponge filter");
	default:                             return LOCTEXT("TypeCanister", "Canister filter");
	}
}

FText AquariaFilterView::SurfaceText(double SurfaceAgitation)
{
	using namespace AquariaFilterViewImpl;
	const double Agitation = FMath::IsFinite(SurfaceAgitation) ? FMath::Max(SurfaceAgitation, 0.0) : 1.0;
	if (Agitation >= StrongAgitation)
	{
		return FText::Format(LOCTEXT("SurfaceStrong", "Stirs the surface strongly ({0} times a canister's nozzle per litre): more oxygen in, and more of the plants' CO2 out."),
			AquariaUIFormat::Number(Agitation, 1));
	}
	if (Agitation < GentleAgitation)
	{
		return LOCTEXT("SurfaceGentle", "Stirs the surface gently: it brings in less oxygen than a canister's nozzle, and leaves the plants more CO2.");
	}
	return LOCTEXT("SurfaceNormal", "Stirs the surface like a canister's nozzle, trading gas with the air as it moves the water.");
}

TArray<FAquariaFilterSwapView> AquariaFilterView::GetFilterSwaps(const FAquariaFilterState& Filter, const FAquariaTankState& Tank,
	const UAquariaEquipmentCatalog* Catalog, const TMap<FName, FText>& FitProblems)
{
	using namespace AquariaFilterViewImpl;
	using namespace AquariaUIFormat;
	TArray<FAquariaFilterSwapView> Swaps;
	if (!Catalog)
	{
		return Swaps;
	}
	const double VolumeL = Tank.Water.VolumeL;
	const int32 OtherAirDriven = CountAirDriven(Tank) - (Filter.IsAirDriven() ? 1 : 0);
	for (const UAquariaFilterModelDefinition* Model : Catalog->GetFilters())
	{
		if (Model->GetModelId() == Filter.ModelId)
		{
			continue;
		}
		FAquariaFilterSwapView Swap;
		Swap.ModelId = Model->GetModelId();
		Swap.Label = FText::Format(LOCTEXT("SwapFilterFor", "Swap for: {0}"), Model->DisplayName.IsEmpty() ? NameFromId(Swap.ModelId) : Model->DisplayName);
		if (const FText* Problem = FitProblems.Find(Swap.ModelId))
		{
			Swap.bFits = false;
			Swap.Consequence = *Problem;
			Swaps.Add(MoveTemp(Swap));
			continue;
		}
		const FAquariaFilterModelSpec& Spec = Model->Spec;
		TArray<FText> Parts;
		if (Spec.IsAirDriven())
		{
			const double Air = AirShareLph(Tank, OtherAirDriven + 1);
			Parts.Add(Tank.AirPumps.IsEmpty()
				? FText::Format(LOCTEXT("SwapAirNoPump", "{0}, driven by an air pump; this tank has none, so it would not flow."), FilterTypeLabel(Model->FilterType))
				: Air > 0.0
				? FText::Format(LOCTEXT("SwapAirNow", "{0}, driven by the air pump: with {1} L/h of air now it would move {2} L/h (up to {3})."),
					FilterTypeLabel(Model->FilterType), Number(Air, 0), Number(FMath::Min(Spec.NominalFlowLph, Spec.AirLiftWaterPerAir * Air), 0), Number(Spec.NominalFlowLph, 0))
				: FText::Format(LOCTEXT("SwapAirOff", "{0}, driven by the air pump, which is not running now: it moves water only while the pump runs (up to {1} L/h)."),
					FilterTypeLabel(Model->FilterType), Number(Spec.NominalFlowLph, 0)));
		}
		else
		{
			Parts.Add(FText::Format(LOCTEXT("SwapPumped", "{0}: {1} L/h, {2} W."), FilterTypeLabel(Model->FilterType), Number(Spec.NominalFlowLph, 0), Number(Spec.PowerW, 0)));
		}
		const FAquariaFilterSwapPreview Preview = FAquariaTankSimulator::PreviewFilterSwap(Filter, Spec);
		const double NewMaturity = FMath::Min(Preview.AobMaturity, Preview.NobMaturity);
		if (!(Preview.NewBioCapacityMgNPerDay > 0.0))
		{
			Parts.Add(LOCTEXT("SwapNoBio", "Its media host no bacteria: nothing would turn ammonia into nitrite and nitrate."));
		}
		else if (NewMaturity >= 0.999)
		{
			Parts.Add(FText::Format(LOCTEXT("SwapBioFull", "The bacteria move over with the media: fully mature at once, for {0} mg of ammonia nitrogen a day."),
				Number(Preview.NewWorkingCapacityMgNPerDay, 0)));
		}
		else if (NewMaturity > 0.0)
		{
			Parts.Add(FText::Format(LOCTEXT("SwapBioPart", "The bacteria move over with the media, {0} mature at first: ammonia and nitrite can rise while they grow."),
				Percent(NewMaturity)));
		}
		else
		{
			Parts.Add(LOCTEXT("SwapBioNone", "There are no bacteria to move over: ammonia and nitrite will rise while they grow."));
		}
		if (VolumeL > Spec.RatedTankVolumeL)
		{
			Parts.Add(FText::Format(LOCTEXT("SwapRated", "Rated for {0} L: small for this {1} L tank."), Number(Spec.RatedTankVolumeL, 0), Number(VolumeL, 0)));
		}
		Parts.Add(LOCTEXT("SwapLoss", "The old media's debris, and what its chemical media hold, go with the old filter."));
		Swap.Consequence = FText::Join(FText::FromString(TEXT(" ")), Parts);
		Swaps.Add(MoveTemp(Swap));
	}
	return Swaps;
}

TArray<FAquariaMediaActionView> AquariaFilterView::GetChemicalActions(const FAquariaMediaSlotState& Slot)
{
	TArray<FAquariaMediaActionView> Actions;
	if (!Slot.IsActiveChemical())
	{
		return Actions;
	}
	FAquariaMediaActionView Replace;
	Replace.Method = EAquariaMediaCleaning::Replace;
	Replace.Label = LOCTEXT("ActionReplaceChemical", "Replace with fresh media");
	Replace.Consequence = Slot.ChemicalTarget == EAquariaChemicalTarget::Ammonia
		? LOCTEXT("ActionReplaceZeoliteConsequence", "Fresh media takes up ammonia again; the ammonia the old media holds leaves with it.")
		: LOCTEXT("ActionReplaceCarbonConsequence", "Fresh media takes up dissolved organics again; what the old media holds leaves with it.");
	Replace.bNeedsConfirmation = AquariaFilterViewImpl::HasBacteria(Slot);
	Actions.Add(Replace);
	return Actions;
}

FAquariaFiltrationView AquariaFilterView::Build(const FAquariaFiltrationViewInput& Input)
{
	using namespace AquariaFilterViewImpl;

	FAquariaFiltrationView View;
	if (!Input.Tank || !Input.Tuning)
	{
		View.Empty = LOCTEXT("NoTank", "No running aquarium in view.");
		return View;
	}
	View.bHasTank = true;
	const FAquariaTankState& Tank = *Input.Tank;
	const FAquariaSimTuning& Tuning = *Input.Tuning;
	// The tank's cycle (M33) decides whether its bacteria are still establishing: they grow to the
	// waste they get, so a large filter on a light load cycles with most of its media unused.
	const FAquariaCycleStatus Cycle = AquariaCycling::Assess(Tank, Tuning, Input.Guidance ? *Input.Guidance : FAquariaWaterGuidance());
	const bool bCycling = Cycle.Stage == EAquariaCycleStage::Ammonia || Cycle.Stage == EAquariaCycleStage::Nitrite;
	const bool bCatchingUp = Cycle.Stage == EAquariaCycleStage::CatchingUp;

	if (Tank.Filters.IsEmpty())
	{
		View.Band = EAquariaWaterBand::Danger;
		View.Empty = LOCTEXT("NoFilter", "No filter installed: particles are not caught, and nothing turns ammonia into nitrite and nitrate.");
		return View;
	}

	bool bAnyMechanical = false;
	bool bAnyBiological = false;
	// The first chemical medium of each kind, for the effect lines (empty when there is none).
	FText OrganicsMedium;
	FText AmmoniaMedium;
	FText IdleChemicalMedium;
	EAquariaWaterBand Worst = EAquariaWaterBand::Safe;

	for (const FAquariaFilterState& Filter : Tank.Filters)
	{
		const UAquariaFilterModelDefinition* Model = FindModel(Input, Filter.ModelId);
		FAquariaFilterView Card;
		Card.FilterId = Filter.FilterId;
		Card.Title = Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : NameFromId(Filter.ModelId);
		const FText Type = Model ? FilterTypeLabel(Model->FilterType) : LOCTEXT("TypeUnknown", "Filter");
		Card.Subtitle = Input.TankName.IsEmpty() ? Type : FText::Format(LOCTEXT("Subtitle", "{0} · {1}"), Type, Input.TankName);
		Card.Notes = Model ? Model->MaintenanceNotes : FText::GetEmpty();

		const double FlowFraction = Filter.NominalFlowLph > 0.0 ? FMath::Clamp(Filter.CurrentFlowLph / Filter.NominalFlowLph, 0.0, 1.0) : 0.0;
		// Clogging and wear are judged against the flow its drive allows: an air-driven filter (M14)
		// on little air flows less than its maximum without being clogged (the drive line says why).
		const double DrivenFlow = FAquariaFiltration::GetDrivenFlowLph(Filter);
		const double KeptFraction = DrivenFlow > 0.0 ? FMath::Clamp(Filter.CurrentFlowLph / DrivenFlow, 0.0, 1.0) : 0.0;
		const double Load = FAquariaFiltration::GetMechanicalLoadFraction(Filter);
		const bool bHasBio = FAquariaFiltration::GetBioCapacityMgNPerDay(Filter) > 0.0;

		// The first chemical medium needing replacement: used up, or doing nothing at all.
		const FAquariaMediaSlotState* SpentChemical = Filter.MediaSlots.FindByPredicate([](const FAquariaMediaSlotState& Slot)
		{
			return Slot.Process == EAquariaFilterProcess::Chemical && (!Slot.IsActiveChemical() || Slot.GetChemicalSaturation() >= UsedUp);
		});
		const FText SpentName = SpentChemical ? MidSentence(MediaName(Input.MediaCatalog, SpentChemical->MediaId)) : FText::GetEmpty();
		const bool bSpentHasSwaps = SpentChemical && !AquariaFilterView::GetSwaps(*SpentChemical, Input.MediaCatalog).IsEmpty();

		Card.Flow = FText::Format(LOCTEXT("Flow", "{0} of {1} L/h ({2})"), Number(Filter.CurrentFlowLph, 0), Number(Filter.NominalFlowLph, 0), Percent(FlowFraction));
		Card.Turnover = Tank.Water.VolumeL > 0.0
			? FText::Format(LOCTEXT("Turnover", "Moves the tank's water {0} times per hour"), Number(Filter.CurrentFlowLph / Tank.Water.VolumeL, 1))
			: FText::GetEmpty();
		const bool bAirDriven = Filter.IsAirDriven();
		const bool bNoAir = bAirDriven && !(Filter.DrivingAirLph > 0.0);
		Card.Power = !Filter.bPowered ? LOCTEXT("PowerOff", "Off")
			: bAirDriven ? LOCTEXT("PowerAir", "None of its own: the air pump drives it")
			: FText::Format(LOCTEXT("Power", "{0} W · {1} kWh used"), Number(Filter.PowerW, 0), Number(Filter.EnergyUsedWh / 1000.0, 2));
		if (bAirDriven)
		{
			Card.Drive = bNoAir
				? FText::Format(LOCTEXT("DriveNoAir", "Air lift: no air from the air pump now, so no water rises (it lifts {0} L of water per litre of air, up to {1} L/h)."),
					Number(Filter.AirLiftWaterPerAir, 1), Number(Filter.NominalFlowLph, 0))
				: FText::Format(LOCTEXT("DriveAir", "Air lift: {0} L/h of air from the air pump lifts {1} L/h of water (up to {2} L/h)."),
					Number(Filter.DrivingAirLph, 0), Number(Filter.CurrentFlowLph, 0), Number(Filter.NominalFlowLph, 0));
		}
		Card.Surface = AquariaFilterView::SurfaceText(Filter.SurfaceAgitation);
		Card.Pump = AquariaWearView::ForFilterPump(Filter);
		AquariaWearView::ApplyServicePrice(Card.Pump, Model ? Model->ServiceCoins : 0.0, Input.Economy);
		const bool bPumpBroken = !bAirDriven && Filter.HasPumpFailed();

		// Status: the most serious problem decides.
		EAquariaWaterBand NoAirBand = EAquariaWaterBand::Danger;
		const FText NoAir = bNoAir ? NoAirReason(Tank, NoAirBand) : FText::GetEmpty();
		if (!Filter.bPowered)
		{
			Card.Band = EAquariaWaterBand::Danger;
			Card.Status = LOCTEXT("StatusOff", "Off: no flow and no filtration.");
		}
		else if (bPumpBroken)
		{
			// Worn out (M16): it still has power, but its impeller does not turn.
			Card.Band = EAquariaWaterBand::Danger;
			Card.Status = LOCTEXT("StatusPumpBroken", "Pump broken: its impeller wore out, so there is no flow and no filtration. Service the pump.");
		}
		else if (bNoAir)
		{
			// An air-driven filter without air (M14): no flow, so no filtration.
			Card.Band = NoAirBand;
			Card.Status = NoAir;
		}
		else if (KeptFraction < ReducedFlow)
		{
			Card.Band = KeptFraction < VeryLowFlow ? EAquariaWaterBand::Danger : EAquariaWaterBand::Caution;
			const FText Reduced = bAirDriven
				? FText::Format(LOCTEXT("ReducedOfAir", "{0} of what its air lifts"), Percent(KeptFraction))
				: Percent(KeptFraction);
			Card.Status = Load >= CloggingLoad
				? FText::Format(LOCTEXT("StatusClogged", "Flow reduced to {0}: mechanical media {1} clogged."), Reduced, Percent(Load))
				: !bAirDriven && AquariaWear::GetWornPumpFactor(Filter.PumpCondition) < 0.95
				? FText::Format(LOCTEXT("StatusPump", "Flow reduced to {0}: pump worn ({1} condition)."), Reduced, Percent(Filter.PumpCondition))
				: FText::Format(LOCTEXT("StatusLowFlow", "Flow reduced to {0}."), Reduced);
		}
		else if (Load >= FullLoad)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = FText::Format(LOCTEXT("StatusNearlyFull", "Mechanical media {0} full: flow will drop soon."), Percent(Load));
		}
		else if (Card.Pump.bWears && Card.Pump.Band == EAquariaWaterBand::Caution)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = FText::Format(LOCTEXT("StatusPumpWorn", "Running; the pump is worn ({0} condition): service it soon."), Percent(Card.Pump.Condition));
		}
		else if (bHasBio && bCycling)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = FText::Format(LOCTEXT("StatusMaturing", "Running; bacteria still establishing (the tank is {0} of the way to cycled)."), Percent(Cycle.GetProgress()));
		}
		else if (bHasBio && bCatchingUp)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = LOCTEXT("StatusCatchingUp", "Running; its bacteria are catching up with more waste than they had.");
		}
		else if (SpentChemical)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = SpentChemical->IsActiveChemical()
				? FText::Format(LOCTEXT("StatusChemicalUsedUp", "Running; the {0} is used up."), SpentName)
				: FText::Format(LOCTEXT("StatusChemicalIdle", "Running; the {0} does nothing."), SpentName);
		}
		else if (bAirDriven && DrivenFlow < ReducedFlow * Filter.NominalFlowLph)
		{
			// Not a fault: it filters what its air lifts. A stronger air pump would lift more.
			Card.Band = EAquariaWaterBand::Safe;
			Card.Status = FText::Format(LOCTEXT("StatusAirLimited", "Running on the air it gets: {0} of its {1} L/h. A stronger air pump would lift more."),
				Percent(FlowFraction), Number(Filter.NominalFlowLph, 0));
		}
		else
		{
			Card.Band = EAquariaWaterBand::Safe;
			Card.Status = LOCTEXT("StatusNormal", "Running normally.");
		}

		for (const FAquariaMediaSlotState& Slot : Filter.MediaSlots)
		{
			FAquariaMediaView Media;
			Media.SlotId = Slot.SlotId;
			Media.Name = MediaName(Input.MediaCatalog, Slot.MediaId);
			Media.Process = Slot.Process;
			Media.ProcessLabel = ProcessLabel(Slot.Process);
			Media.Actions = Slot.Process == EAquariaFilterProcess::Chemical ? GetChemicalActions(Slot) : GetActions(Slot.Process, Tuning);
			Media.Swaps = AquariaFilterView::GetSwaps(Slot, Input.MediaCatalog);
			// What each costs (M18): a replacement or a swap is a fresh medium at its price; rinsing is free.
			const UAquariaFilterMediaDefinition* Installed = Input.MediaCatalog ? Input.MediaCatalog->FindMedium(Slot.MediaId) : nullptr;
			for (FAquariaMediaActionView& Action : Media.Actions)
			{
				Action.Price = AquariaPriceView::Make(Action.Method == EAquariaMediaCleaning::Replace && Installed ? Installed->PriceCoins : 0.0, Input.Economy);
				Action.Label = AquariaPriceView::WithPrice(Action.Label, Action.Price);
				Action.Consequence = AquariaPriceView::TipWithPrice(Action.Consequence, Action.Price, Input.Economy);
			}
			for (FAquariaMediaSwapView& Swap : Media.Swaps)
			{
				const UAquariaFilterMediaDefinition* Medium = Input.MediaCatalog ? Input.MediaCatalog->FindMedium(Swap.MediaId) : nullptr;
				Swap.Price = AquariaPriceView::Make(Medium ? Medium->PriceCoins : 0.0, Input.Economy);
				Swap.Label = AquariaPriceView::WithPrice(Swap.Label, Swap.Price);
				Swap.Consequence = AquariaPriceView::TipWithPrice(Swap.Consequence, Swap.Price, Input.Economy);
				// A medium of another kind is offered once unlocked (M20); a fresh one of the installed kind always is.
				const FAquariaUnlockView Lock = Medium && Swap.MediaId != Slot.MediaId ? AquariaUnlockView::Make(Medium->Unlock, Input.Progression, Input.Objectives) : FAquariaUnlockView();
				if (!Lock.bUnlocked)
				{
					Swap.bLocked = true;
					Swap.Label = AquariaUnlockView::LockedLabel(Swap.Label);
					Swap.Consequence = FText::Format(LOCTEXT("LockedSwap", "{0}\n{1}"), Lock.Reason, Swap.Consequence);
				}
			}
			const double SlotMaturity = FMath::Clamp(FMath::Min(Slot.AobMaturity, Slot.NobMaturity), 0.0, 1.0);
			switch (Slot.Process)
			{
			case EAquariaFilterProcess::Mechanical:
			{
				bAnyMechanical = true;
				const double SlotLoad = GetSlotLoad(Slot);
				Media.Band = SlotLoad >= FullLoad ? EAquariaWaterBand::Danger : SlotLoad >= CloggingLoad ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
				Media.Condition = Slot.BioCapacityMgNPerDay > 0.0
					? FText::Format(LOCTEXT("MechanicalConditionBio", "{0} clogged · bacteria {1} mature"), Percent(SlotLoad), Percent(SlotMaturity))
					: FText::Format(LOCTEXT("MechanicalCondition", "{0} clogged"), Percent(SlotLoad));
				break;
			}
			case EAquariaFilterProcess::Biological:
				bAnyBiological = true;
				// A medium's share grown is a fact about it; whether that is enough is the tank's cycle.
				Media.Band = bCycling ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
				Media.Condition = FText::Format(LOCTEXT("BiologicalCondition", "Bacteria: ammonia stage {0}, nitrite stage {1} mature"),
					Percent(Slot.AobMaturity), Percent(Slot.NobMaturity));
				break;
			case EAquariaFilterProcess::Chemical:
			default:
			{
				FText Condition;
				if (!Slot.IsActiveChemical())
				{
					// A medium that targets nothing (one from a save made before chemical filtration).
					Media.Band = EAquariaWaterBand::Caution;
					Condition = LOCTEXT("ChemicalIdle", "Takes up nothing (a medium from before chemical filtration): replace it");
					IdleChemicalMedium = IdleChemicalMedium.IsEmpty() ? Media.Name : IdleChemicalMedium;
				}
				else
				{
					Media.Used = Slot.GetChemicalSaturation();
					const FText Target = TargetLabel(Slot.ChemicalTarget);
					if (Media.Used >= UsedUp)
					{
						Media.Band = EAquariaWaterBand::Caution;
						Condition = FText::Format(LOCTEXT("ChemicalUsedUp", "Used up: it no longer takes up {0}"), Target);
						IdleChemicalMedium = IdleChemicalMedium.IsEmpty() ? Media.Name : IdleChemicalMedium;
					}
					else
					{
						Media.Band = Media.Used >= NearlyUsedUp ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
						Condition = FText::Format(Media.Used >= NearlyUsedUp ? LOCTEXT("ChemicalNearlyUsedUp", "{0} used, replace it soon · takes up {1}") : LOCTEXT("ChemicalActive", "{0} used · takes up {1}"),
							Percent(Media.Used), Target);
						FText& Named = Slot.ChemicalTarget == EAquariaChemicalTarget::Ammonia ? AmmoniaMedium : OrganicsMedium;
						Named = Named.IsEmpty() ? Media.Name : Named;
					}
				}
				// Bacteria living on a chemical medium are simulated like any other.
				Media.Condition = Slot.BioCapacityMgNPerDay > 0.0
					? FText::Format(LOCTEXT("ChemicalConditionBio", "{0} · bacteria {1} mature"), Condition, Percent(SlotMaturity))
					: Condition;
				break;
			}
			}
			bAnyBiological |= Slot.BioCapacityMgNPerDay > 0.0;
			Card.Media.Add(MoveTemp(Media));
		}

		if (!Filter.bPowered)
		{
			Card.Maintenance = LOCTEXT("MaintenanceOff", "The filter has no power. Its bacteria starve without flow.");
		}
		else if (bPumpBroken)
		{
			Card.Maintenance = LOCTEXT("MaintenancePumpBroken", "Service the pump (below its flow): a new impeller restores full flow. Its bacteria starve without flow.");
		}
		else if (bNoAir)
		{
			Card.Maintenance = Tank.AirPumps.IsEmpty()
				? LOCTEXT("MaintenanceNoPump", "Without an air pump this filter does nothing: install an air pump (Equipment panel), or swap it for a filter with its own pump.")
				: LOCTEXT("MaintenanceNoAir", "Run the air pump (Equipment panel): a sponge filter filters only while air flows, and its bacteria starve without flow.");
		}
		else if (Load >= CloggingLoad)
		{
			Card.Maintenance = FText::Format(LOCTEXT("MaintenanceRinse", "The mechanical media is {0} clogged: rinse it in tank water to restore flow without losing many bacteria."), Percent(Load));
		}
		else if (SpentChemical)
		{
			// Replacing a chemical medium costs no bacteria (unless it holds some), so it is not held back while they establish.
			Card.Maintenance = !SpentChemical->IsActiveChemical()
				? (bSpentHasSwaps
					? FText::Format(LOCTEXT("MaintenanceChemicalIdle", "The {0} takes up nothing: replace it with a medium from the list."), SpentName)
					: FText::Format(LOCTEXT("MaintenanceChemicalIdleNoList", "The {0} takes up nothing, and this aquarium offers no medium to replace it with."), SpentName))
				: SpentChemical->ChemicalTarget == EAquariaChemicalTarget::Ammonia
				? FText::Format(LOCTEXT("MaintenanceZeoliteUsedUp", "The {0} is used up: replace it if ammonia is still high. In the end the filter's bacteria must handle the ammonia."), SpentName)
				: FText::Format(LOCTEXT("MaintenanceCarbonUsedUp", "The {0} is used up: replace it, or the yellow-brown tint returns."), SpentName);
		}
		else if (Card.Pump.bWears && Card.Pump.Band == EAquariaWaterBand::Caution)
		{
			// Servicing the pump touches no media, so it costs no bacteria.
			Card.Maintenance = LOCTEXT("MaintenancePumpWorn", "Service the pump soon, before its impeller wears out and the flow stops. It touches no media, so no bacteria are lost.");
		}
		else if (bHasBio && bCycling)
		{
			Card.Maintenance = LOCTEXT("MaintenanceWait", "Bacteria are still establishing: avoid cleaning or replacing media for now.");
		}
		else if (bHasBio && bCatchingUp)
		{
			Card.Maintenance = LOCTEXT("MaintenanceCatchingUp", "Its bacteria are catching up: avoid cleaning or replacing media until ammonia and nitrite read safe.");
		}
		else
		{
			Card.Maintenance = LOCTEXT("MaintenanceNone", "No maintenance needed now.");
		}

		// Swaps on the tank's first filter only: the one the tank draws and swaps.
		if (&Filter == &Tank.Filters[0])
		{
			Card.Swaps = AquariaFilterView::GetFilterSwaps(Filter, Tank, Input.EquipmentCatalog, Input.FilterFitProblems);
			for (FAquariaFilterSwapView& Swap : Card.Swaps)
			{
				const UAquariaFilterModelDefinition* SwapModel = Input.EquipmentCatalog ? Input.EquipmentCatalog->FindFilter(Swap.ModelId) : nullptr;
				Swap.Price = AquariaPriceView::Make(SwapModel ? SwapModel->PriceCoins : 0.0, Input.Economy);
				Swap.Label = AquariaPriceView::WithPrice(Swap.Label, Swap.Price);
				Swap.Consequence = AquariaPriceView::TipWithPrice(Swap.Consequence, Swap.Price, Input.Economy);
				const FAquariaUnlockView Lock = SwapModel ? AquariaUnlockView::Make(SwapModel->Unlock, Input.Progression, Input.Objectives) : FAquariaUnlockView();
				if (!Lock.bUnlocked)
				{
					Swap.bLocked = true;
					Swap.Label = AquariaUnlockView::LockedLabel(Swap.Label);
					Swap.Consequence = FText::Format(LOCTEXT("LockedFilterSwap", "{0}\n{1}"), Lock.Reason, Swap.Consequence);
				}
			}
		}

		Worst = FAquariaWaterGuidance::Worst(Worst, Card.Band);
		View.Filters.Add(MoveTemp(Card));
	}
	View.Band = Worst;

	// What filtration did to the water during the last simulated steps (all filters together).
	const FAquariaStepReport* Report = Input.LastReport;
	const double Captured = PerDay(Report ? Report->SolidsCapturedMg : 0.0, Report, Input.StepSeconds);
	const double Ammonia = PerDay(Report ? Report->AmmoniaOxidizedMgN : 0.0, Report, Input.StepSeconds);
	const double Nitrite = PerDay(Report ? Report->NitriteOxidizedMgN : 0.0, Report, Input.StepSeconds);
	if (bAnyMechanical)
	{
		View.Effects.Add(Captured >= 0.0
			? FText::Format(LOCTEXT("EffectMechanical", "Mechanical: catching {0} mg of particles a day, which keeps the water from clouding (floating algae pass through)."), Number(Captured, 0))
			: LOCTEXT("EffectMechanicalWaiting", "Mechanical: catches particles, which keeps the water from clouding (floating algae pass through)."));
	}
	if (bAnyBiological)
	{
		View.Effects.Add(Ammonia >= 0.0
			? FText::Format(LOCTEXT("EffectBiological", "Biological: bacteria turn {0} mg of ammonia nitrogen a day into nitrite, and {1} mg of nitrite nitrogen into nitrate."),
				Number(Ammonia, 1), Number(Nitrite, 1))
			: LOCTEXT("EffectBiologicalWaiting", "Biological: bacteria turn ammonia into nitrite, and nitrite into nitrate."));
		View.Effects.Add(LOCTEXT("EffectNitrate", "Nitrate stays in the water: water changes remove it, the filter does not."));
	}
	// The cycle (M33): how much the bacteria could convert, against what counts as cycled or what the fish make.
	if (Cycle.Stage != EAquariaCycleStage::NoMedia)
	{
		View.Effects.Add(bCycling
			? FText::Format(LOCTEXT("EffectCycling", "Cycle: {0} of the way. The bacteria grow to the waste they get: the tank counts as cycled once each group could convert {1} mg of nitrogen a day (now {2} and {3}), and ammonia and nitrite read safe."),
				Percent(Cycle.GetProgress()), Number(Cycle.NeededMgNPerDay, Cycle.NeededMgNPerDay < 10.0 ? 1 : 0), Number(Cycle.AmmoniaBacteriaMgNPerDay, 1), Number(Cycle.NitriteBacteriaMgNPerDay, 1))
			: FText::Format(LOCTEXT("EffectCycled", "Cycle: {0}. Its bacteria could convert {1} mg of ammonia nitrogen and {2} mg of nitrite nitrogen a day; its fish make about {3}. They grow to the waste they get, up to {4} on these media."),
				bCatchingUp ? LOCTEXT("CycleCatchingUp", "catching up with more waste") : LOCTEXT("CycleDone", "cycled"),
				Number(Cycle.AmmoniaBacteriaMgNPerDay, 0), Number(Cycle.NitriteBacteriaMgNPerDay, 0), Number(Cycle.FishWasteMgNPerDay, 1), Number(Cycle.CapacityMgNPerDay, 0)));
	}
	const double Organics = PerDay(Report ? Report->DissolvedOrganicsAdsorbedMg : 0.0, Report, Input.StepSeconds);
	const double HeldAmmonia = PerDay(Report ? Report->AmmoniaAdsorbedMgN : 0.0, Report, Input.StepSeconds);
	if (!OrganicsMedium.IsEmpty())
	{
		View.Effects.Add(Organics >= 0.0
			? FText::Format(LOCTEXT("EffectCarbon", "Chemical: the {0} takes up {1} mg of dissolved organics a day, which keeps the water from tinting yellow-brown."), MidSentence(OrganicsMedium), Number(Organics, 0))
			: FText::Format(LOCTEXT("EffectCarbonWaiting", "Chemical: the {0} takes up dissolved organics, which keeps the water from tinting yellow-brown."), MidSentence(OrganicsMedium)));
	}
	if (!AmmoniaMedium.IsEmpty())
	{
		View.Effects.Add(HeldAmmonia >= 0.0
			? FText::Format(LOCTEXT("EffectZeolite", "Chemical: the {0} takes up {1} mg of ammonia nitrogen a day until it is used up. The bacteria get that much less food, so they grow more slowly."), MidSentence(AmmoniaMedium), Number(HeldAmmonia, 1))
			: FText::Format(LOCTEXT("EffectZeoliteWaiting", "Chemical: the {0} takes up ammonia until it is used up. The bacteria get that much less food, so they grow more slowly."), MidSentence(AmmoniaMedium)));
	}
	if (!IdleChemicalMedium.IsEmpty() && OrganicsMedium.IsEmpty() && AmmoniaMedium.IsEmpty())
	{
		View.Effects.Add(FText::Format(LOCTEXT("EffectChemicalIdle", "Chemical: the {0} takes up nothing now."), MidSentence(IdleChemicalMedium)));
	}
	return View;
}

#undef LOCTEXT_NAMESPACE
