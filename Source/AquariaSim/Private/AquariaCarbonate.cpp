#include "AquariaCarbonate.h"

#include "AquariaSimUnits.h"
#include "AquariaWaterState.h"

namespace AquariaCarbonateImpl
{
	using namespace AquariaUnits;

	constexpr double MinPh = 0.0;
	constexpr double MaxPh = 14.0;
	/** Enough halvings of 0..14 to reach the precision of a double. */
	constexpr int32 BisectionSteps = 64;

	/** Alkalinity, mg/L as CaCO3 -> equivalents per litre. */
	double ToEquivalentsPerL(double AlkalinityMgPerL)
	{
		return (FMath::IsFinite(AlkalinityMgPerL) ? AlkalinityMgPerL : 0.0) / (MgCaCO3PerMilliequivalent * 1000.0);
	}

	/** Inorganic carbon, mg/L as CO2 -> mol/L (not below 0). */
	double ToMolesPerL(double CarbonMgPerL)
	{
		return FMath::Max(FMath::IsFinite(CarbonMgPerL) ? CarbonMgPerL : 0.0, 0.0) / (MolarMassCO2 * 1000.0);
	}

	/** Equivalents of alkalinity each mole of inorganic carbon carries at [H+] = H: ([HCO3-] + 2 [CO3--]) / total. */
	double CarbonAlkalinityShare(double H, const AquariaCarbonate::FConstants& K)
	{
		const double Denominator = H * H + K.K1 * H + K.K1 * K.K2;
		return Denominator > 0.0 ? (K.K1 * H + 2.0 * K.K1 * K.K2) / Denominator : 0.0;
	}
}

AquariaCarbonate::FConstants AquariaCarbonate::GetConstants(double TemperatureC)
{
	// Plummer and Busenberg (1982) for K1, K2 and Henry's constant; Harned and Owen form for Kw.
	const double T = FMath::Clamp(FMath::IsFinite(TemperatureC) ? TemperatureC : 25.0, 0.0, 40.0) + 273.15;
	const double LogT = FMath::LogX(10.0, T);
	FConstants K;
	K.K1 = FMath::Pow(10.0, -356.3094 - 0.06091964 * T + 21834.37 / T + 126.8339 * LogT - 1684915.0 / (T * T));
	K.K2 = FMath::Pow(10.0, -107.8871 - 0.03252849 * T + 5151.79 / T + 38.92561 * LogT - 563713.9 / (T * T));
	K.Kw = FMath::Pow(10.0, -(4470.99 / T - 6.0875 + 0.01706 * T));
	K.Henry = FMath::Pow(10.0, 108.3865 + 0.01985076 * T - 6919.53 / T - 40.45154 * LogT + 669365.0 / (T * T));
	return K;
}

double AquariaCarbonate::SolvePh(double AlkalinityMgPerL, double InorganicCarbonMgPerL, double TemperatureC)
{
	using namespace AquariaCarbonateImpl;
	const FConstants K = GetConstants(TemperatureC);
	const double Alkalinity = ToEquivalentsPerL(AlkalinityMgPerL);
	const double Carbon = ToMolesPerL(InorganicCarbonMgPerL);

	// The bases the water holds at a pH, less its alkalinity: rises with the pH, 0 at the answer.
	auto Excess = [&](double Ph)
	{
		const double H = FMath::Pow(10.0, -Ph);
		return Carbon * CarbonAlkalinityShare(H, K) + K.Kw / H - H - Alkalinity;
	};
	double Low = MinPh;
	double High = MaxPh;
	if (Excess(High) <= 0.0)
	{
		return High;
	}
	if (Excess(Low) >= 0.0)
	{
		return Low;
	}
	for (int32 Step = 0; Step < BisectionSteps; ++Step)
	{
		const double Mid = 0.5 * (Low + High);
		if (Excess(Mid) > 0.0)
		{
			High = Mid;
		}
		else
		{
			Low = Mid;
		}
	}
	return 0.5 * (Low + High);
}

double AquariaCarbonate::FreeCarbonDioxideShare(double Ph, double TemperatureC)
{
	const FConstants K = GetConstants(TemperatureC);
	const double H = FMath::Pow(10.0, -FMath::Clamp(FMath::IsFinite(Ph) ? Ph : 7.0, AquariaCarbonateImpl::MinPh, AquariaCarbonateImpl::MaxPh));
	const double Denominator = H * H + K.K1 * H + K.K1 * K.K2;
	return Denominator > 0.0 ? FMath::Clamp(H * H / Denominator, 0.0, 1.0) : 0.0;
}

double AquariaCarbonate::InorganicCarbonForPh(double AlkalinityMgPerL, double Ph, double TemperatureC)
{
	using namespace AquariaCarbonateImpl;
	if (!FMath::IsFinite(Ph))
	{
		return 0.0;
	}
	const FConstants K = GetConstants(TemperatureC);
	const double H = FMath::Pow(10.0, -FMath::Clamp(Ph, MinPh, MaxPh));
	const double Share = CarbonAlkalinityShare(H, K);
	const double Carbon = Share > 0.0 ? (ToEquivalentsPerL(AlkalinityMgPerL) - K.Kw / H + H) / Share : 0.0;
	return FMath::Max(Carbon, 0.0) * AquariaUnits::MolarMassCO2 * 1000.0;
}

double AquariaCarbonate::FreeCarbonDioxideForKhAndPh(double KhDkh, double Ph, double TemperatureC)
{
	const double AlkalinityMgPerL = (FMath::IsFinite(KhDkh) ? KhDkh : 0.0) * AquariaUnits::MgCaCO3PerLPerDkh;
	return InorganicCarbonForPh(AlkalinityMgPerL, Ph, TemperatureC) * FreeCarbonDioxideShare(Ph, TemperatureC);
}

double AquariaCarbonate::AirEquilibriumMgPerL(double TemperatureC, double AirCarbonDioxidePpm)
{
	const double Ppm = FMath::Max(FMath::IsFinite(AirCarbonDioxidePpm) ? AirCarbonDioxidePpm : 0.0, 0.0);
	return GetConstants(TemperatureC).Henry * Ppm * 1.0e-6 * AquariaUnits::MolarMassCO2 * 1000.0;
}

double AquariaCarbonate::GetFreeCarbonDioxideMgPerL(const FAquariaWaterState& Water)
{
	return FMath::Max(Water.GetInorganicCarbonMgPerL(), 0.0) * FreeCarbonDioxideShare(GetEquilibriumPh(Water), Water.TemperatureC);
}

double AquariaCarbonate::GetEquilibriumPh(const FAquariaWaterState& Water)
{
	return SolvePh(Water.GetAlkalinityMgPerL(), Water.GetInorganicCarbonMgPerL(), Water.TemperatureC);
}

void AquariaCarbonate::UpdatePh(FAquariaWaterState& Water)
{
	Water.Ph = GetEquilibriumPh(Water);
}

void AquariaCarbonate::SetKhAndPh(FAquariaWaterState& Water, double KhDkh, double Ph)
{
	const double AlkalinityMgPerL = (FMath::IsFinite(KhDkh) ? KhDkh : 0.0) * AquariaUnits::MgCaCO3PerLPerDkh;
	const double VolumeL = FMath::Max(Water.VolumeL, 0.0);
	Water.AlkalinityMgCaCO3 = AlkalinityMgPerL * VolumeL;
	Water.InorganicCarbonMgCO2 = InorganicCarbonForPh(AlkalinityMgPerL, Ph, Water.TemperatureC) * VolumeL;
	UpdatePh(Water);
}
