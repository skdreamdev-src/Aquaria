#include "UI/AquariaFilterView.h"

#include "AquariaFiltration.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankState.h"
#include "Data/AquariaFilterMediaDefinition.h"
#include "Data/AquariaFilterModelDefinition.h"

#define LOCTEXT_NAMESPACE "AquariaFilterView"

namespace AquariaFilterViewImpl
{
	using namespace AquariaUIFormat;

	/** Debris load from which mechanical media count as clogging (Caution), and as full (Danger). */
	constexpr double CloggingLoad = 0.5;
	constexpr double FullLoad = 0.8;

	/** Bacterial maturity below which media count as still establishing. */
	constexpr double EstablishedMaturity = 0.5;

	/** Share of nominal flow below which flow counts as reduced (Caution), and as very low (Danger). */
	constexpr double ReducedFlow = 0.5;
	constexpr double VeryLowFlow = 0.25;

	FText FilterTypeLabel(EAquariaFilterType Type)
	{
		switch (Type)
		{
		case EAquariaFilterType::HangOnBack: return LOCTEXT("TypeHangOnBack", "Hang-on-back filter");
		case EAquariaFilterType::Internal:   return LOCTEXT("TypeInternal", "Internal filter");
		default:                             return LOCTEXT("TypeCanister", "Canister filter");
		}
	}

	const UAquariaFilterModelDefinition* FindModel(const TArray<const UAquariaFilterModelDefinition*>& Models, FName ModelId)
	{
		for (const UAquariaFilterModelDefinition* Model : Models)
		{
			if (Model && Model->Spec.ModelId == ModelId)
			{
				return Model;
			}
		}
		return nullptr;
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
		const UAquariaFilterModelDefinition* Model = FindModel(Input.Models, Filter.ModelId);
		FAquariaFilterView Card;
		Card.FilterId = Filter.FilterId;
		Card.Title = Model && !Model->DisplayName.IsEmpty() ? Model->DisplayName : NameFromId(Filter.ModelId);
		const FText Type = Model ? FilterTypeLabel(Model->FilterType) : LOCTEXT("TypeUnknown", "Filter");
		Card.Subtitle = Input.TankName.IsEmpty() ? Type : FText::Format(LOCTEXT("Subtitle", "{0} · {1}"), Type, Input.TankName);
		Card.Notes = Model ? Model->MaintenanceNotes : FText::GetEmpty();

		const double FlowFraction = Filter.NominalFlowLph > 0.0 ? FMath::Clamp(Filter.CurrentFlowLph / Filter.NominalFlowLph, 0.0, 1.0) : 0.0;
		const double Load = FAquariaFiltration::GetMechanicalLoadFraction(Filter);
		const bool bHasBio = FAquariaFiltration::GetBioCapacityMgNPerDay(Filter) > 0.0;
		const double Maturity = FAquariaFiltration::GetBiologicalMaturity(Filter);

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
		Card.Power = Filter.bPowered
			? FText::Format(LOCTEXT("Power", "{0} W · {1} kWh used"), Number(Filter.PowerW, 0), Number(Filter.EnergyUsedWh / 1000.0, 2))
			: LOCTEXT("PowerOff", "Off");

		// Status: the most serious problem decides.
		if (!Filter.bPowered)
		{
			Card.Band = EAquariaWaterBand::Danger;
			Card.Status = LOCTEXT("StatusOff", "Off: no flow and no filtration.");
		}
		else if (FlowFraction < ReducedFlow)
		{
			Card.Band = FlowFraction < VeryLowFlow ? EAquariaWaterBand::Danger : EAquariaWaterBand::Caution;
			Card.Status = Load >= CloggingLoad
				? FText::Format(LOCTEXT("StatusClogged", "Flow reduced to {0}: mechanical media {1} clogged."), Percent(FlowFraction), Percent(Load))
				: Filter.PumpCondition < 0.8
				? FText::Format(LOCTEXT("StatusPump", "Flow reduced to {0}: pump worn ({1} condition)."), Percent(FlowFraction), Percent(Filter.PumpCondition))
				: FText::Format(LOCTEXT("StatusLowFlow", "Flow reduced to {0}."), Percent(FlowFraction));
		}
		else if (Load >= FullLoad)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = FText::Format(LOCTEXT("StatusNearlyFull", "Mechanical media {0} full: flow will drop soon."), Percent(Load));
		}
		else if (bHasBio && Maturity < EstablishedMaturity)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = FText::Format(LOCTEXT("StatusMaturing", "Running; bacteria still establishing ({0} mature)."), Percent(Maturity));
		}
		else if (SpentChemical)
		{
			Card.Band = EAquariaWaterBand::Caution;
			Card.Status = SpentChemical->IsActiveChemical()
				? FText::Format(LOCTEXT("StatusChemicalUsedUp", "Running; the {0} is used up."), SpentName)
				: FText::Format(LOCTEXT("StatusChemicalIdle", "Running; the {0} does nothing."), SpentName);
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
				Media.Band = SlotMaturity < EstablishedMaturity ? EAquariaWaterBand::Caution : EAquariaWaterBand::Safe;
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
		else if (bHasBio && Maturity < EstablishedMaturity)
		{
			Card.Maintenance = LOCTEXT("MaintenanceWait", "Bacteria are still establishing: avoid cleaning or replacing media for now.");
		}
		else
		{
			Card.Maintenance = LOCTEXT("MaintenanceNone", "No maintenance needed now.");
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
