#include "WeatherRecords.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace DeadIronSim
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr int16_t Missing = -32768;
enum EVar { VLow, VMid, VHigh, VPrecip, VSnow, VAir, VDew, VU10, VV10, VU100, VV100, VGust, VPressure, VCount };
const double Scales[VCount] = {0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01};
const double Offsets[VCount] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000.0};

double Clamp(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
double Clamp01(double V) { return Clamp(V, 0.0, 1.0); }
double Lerp(double A, double B, double T) { return A + (B - A) * T; }

bool Leap(int Y) { return (Y % 4 == 0 && Y % 100 != 0) || Y % 400 == 0; }
int64_t DaysFromCivil(int Y, unsigned M, unsigned D)
{
	// (Howard Hinnant's days_from_civil: days since 1970-01-01)
	Y -= M <= 2;
	const int64_t Era = (Y >= 0 ? Y : Y - 399) / 400;
	const unsigned Yoe = (unsigned)(Y - Era * 400);
	const unsigned Doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1;
	const unsigned Doe = Yoe * 365 + Yoe / 4 - Yoe / 100 + Doy;
	return Era * 146097 + (int64_t)Doe - 719468;
}
void CivilFromDays(int64_t Z, int& Y, unsigned& M, unsigned& D)
{
	Z += 719468;
	const int64_t Era = (Z >= 0 ? Z : Z - 146096) / 146097;
	const unsigned Doe = (unsigned)(Z - Era * 146097);
	const unsigned Yoe = (Doe - Doe / 1460 + Doe / 36524 - Doe / 146096) / 365;
	const int64_t Yr = (int64_t)Yoe + Era * 400;
	const unsigned Doy = Doe - (365 * Yoe + Yoe / 4 - Yoe / 100);
	const unsigned Mp = (5 * Doy + 2) / 153;
	D = Doy - (153 * Mp + 2) / 5 + 1;
	M = Mp + (Mp < 10 ? 3 : -9);
	Y = (int)(Yr + (M <= 2));
}

double Humidity(double Air, double Dew)
{
	auto Es = [](double T) { return std::exp(17.625 * T / (243.04 + T)); };
	return Clamp(100.0 * Es(Dew) / Es(Air), 1.0, 100.0);
}
double FromDegrees(double U, double V)
{
	// (where the wind blows from: degrees from north, clockwise)
	double D = std::atan2(-U, -V) * 180.0 / Pi;
	return std::fmod(D + 360.0, 360.0);
}
} // namespace

bool FWeatherRecords::Load(const std::string& Path, std::string* Error)
{
	std::ifstream F(Path, std::ios::binary);
	if (!F)
	{
		if (Error) *Error = "no file " + Path;
		return false;
	}
	std::vector<uint8_t> Bytes((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());
	return LoadBytes(Bytes, Error);
}

bool FWeatherRecords::LoadBytes(const std::vector<uint8_t>& Bytes, std::string* Error)
{
	Hours = 0;
	const size_t Head = 4 + 2 + 2 + 8 + 8 + 2 + 2 + 4;
	if (Bytes.size() < Head || std::memcmp(Bytes.data(), "DIWR", 4) != 0)
	{
		if (Error) *Error = "not a records file";
		return false;
	}
	auto U16 = [&Bytes](size_t At) { return (uint16_t)(Bytes[At] | (Bytes[At + 1] << 8)); };
	auto U32 = [&Bytes](size_t At) { return (uint32_t)Bytes[At] | ((uint32_t)Bytes[At + 1] << 8) | ((uint32_t)Bytes[At + 2] << 16) | ((uint32_t)Bytes[At + 3] << 24); };
	auto F64 = [&Bytes](size_t At) { double D; std::memcpy(&D, &Bytes[At], 8); return D; };   // (little-endian machines only)
	const int Version = U16(4);
	VarCount = U16(6);
	if (Version != 1 || VarCount < VCount)
	{
		if (Error) *Error = "records version " + std::to_string(Version) + " with " + std::to_string(VarCount) + " variables";
		return false;
	}
	PlaceLat = F64(8);
	PlaceLon = F64(16);
	First = U16(24);
	YearCount = U16(26);
	const size_t N = U32(28);
	if (Bytes.size() < Head + N * VarCount * 2 || YearCount < 1)
	{
		if (Error) *Error = "records cut short";
		return false;
	}
	Data.resize(N * VarCount);
	std::memcpy(Data.data(), Bytes.data() + Head, N * VarCount * 2);
	Hours = N;
	return true;
}

void FWeatherRecords::FromHours(double BaseUnix, const std::vector<FRecordHour>& In)
{
	VarCount = VCount;
	First = 0;
	YearCount = 1;
	Base = BaseUnix;
	Data.assign(In.size() * VCount, Missing);
	auto Put = [this](size_t H, int V, double X) {
		const double Q = std::round((X - Offsets[V]) / Scales[V]);
		Data[H * VCount + V] = std::isfinite(Q) ? (int16_t)Clamp(Q, -32767.0, 32767.0) : Missing;
	};
	for (size_t H = 0; H < In.size(); ++H)
	{
		const FRecordHour& R = In[H];
		Put(H, VLow, R.Low * 100.0);
		Put(H, VMid, R.Mid * 100.0);
		Put(H, VHigh, R.High * 100.0);
		Put(H, VPrecip, R.Precip);
		Put(H, VSnow, R.SnowWater);
		Put(H, VAir, R.Air);
		Put(H, VDew, R.Dew);
		Put(H, VU10, R.U10);
		Put(H, VV10, R.V10);
		Put(H, VU100, R.U100);
		Put(H, VV100, R.V100);
		Put(H, VGust, R.Gust);
		Put(H, VPressure, R.Pressure);
	}
	Hours = In.size();
}

void FWeatherRecords::FromRaw16(double BaseUnix, const std::vector<int16_t>& In)
{
	VarCount = VCount;
	First = 0;
	YearCount = 1;
	Base = BaseUnix;
	Data = In;
	Hours = In.size() / VCount;
	Data.resize(Hours * VCount);
}

double FWeatherRecords::Raw(int64_t Index, int Var, double Fallback) const
{
	if (!Valid()) return Fallback;
	Index = std::max<int64_t>(0, std::min<int64_t>(Index, (int64_t)Hours - 1));
	const int16_t Q = Data[(size_t)Index * VarCount + Var];
	if (Q == Missing) return Fallback;
	return Q * Scales[Var] + Offsets[Var];
}

FRecordHour FWeatherRecords::At(int64_t I) const
{
	FRecordHour R;
	R.Low = Clamp01(Raw(I, VLow, 0.0) / 100.0);
	R.Mid = Clamp01(Raw(I, VMid, 0.0) / 100.0);
	R.High = Clamp01(Raw(I, VHigh, 0.0) / 100.0);
	R.Precip = std::max(0.0, Raw(I, VPrecip, 0.0));
	R.SnowWater = std::max(0.0, Raw(I, VSnow, 0.0));
	R.Air = Raw(I, VAir, 10.0);
	R.Dew = std::min(R.Air, Raw(I, VDew, R.Air - 2.0));
	R.U10 = Raw(I, VU10, 0.0);
	R.V10 = Raw(I, VV10, 0.0);
	R.U100 = Raw(I, VU100, R.U10 * 1.3);
	R.V100 = Raw(I, VV100, R.V10 * 1.3);
	R.Gust = Raw(I, VGust, 8.0);
	R.Pressure = Raw(I, VPressure, 1013.0);
	return R;
}

FRecordHour FWeatherRecords::AtIndex(double Index) const
{
	const double F = std::floor(Index);
	const double T = Index - F;
	const FRecordHour A = At((int64_t)F), B = At((int64_t)F + 1);
	FRecordHour R;
	R.Low = Lerp(A.Low, B.Low, T);
	R.Mid = Lerp(A.Mid, B.Mid, T);
	R.High = Lerp(A.High, B.High, T);
	R.Precip = Lerp(A.Precip, B.Precip, T);
	R.SnowWater = Lerp(A.SnowWater, B.SnowWater, T);
	R.Air = Lerp(A.Air, B.Air, T);
	R.Dew = Lerp(A.Dew, B.Dew, T);
	R.U10 = Lerp(A.U10, B.U10, T);
	R.V10 = Lerp(A.V10, B.V10, T);
	R.U100 = Lerp(A.U100, B.U100, T);
	R.V100 = Lerp(A.V100, B.V100, T);
	R.Gust = Lerp(A.Gust, B.Gust, T);
	R.Pressure = Lerp(A.Pressure, B.Pressure, T);
	return R;
}

double FWeatherRecords::IndexFor(double GameUnix, int YearOffset) const
{
	if (!Valid()) return 0.0;
	const int64_t Day = (int64_t)std::floor(GameUnix / 86400.0);
	const double HourOfDay = (GameUnix - Day * 86400.0) / 3600.0;
	int Y = 1970;
	unsigned M = 1, D = 1;
	CivilFromDays(Day, Y, M, D);
	const int Turn = (int)(((int64_t)Y + YearOffset) % YearCount + YearCount) % YearCount;
	const int RecYear = First + Turn;
	// The same date in the record year (29 February falls on the 28th in a year without one).
	if (M == 2 && D == 29 && !Leap(RecYear)) D = 28;
	const int64_t Doy = DaysFromCivil(RecYear, M, D) - DaysFromCivil(RecYear, 1, 1);
	const int64_t FromFirst = DaysFromCivil(RecYear, 1, 1) - DaysFromCivil(First, 1, 1);
	return double((FromFirst + Doy) * 24) + HourOfDay;
}

double FWeatherRecords::Showery(double Index) const
{
	const FRecordHour R = AtIndex(Index);
	if (R.Precip < 0.1) return 0.0;
	// Rain under broken low cloud is showers (a front's rain falls from a closed deck).
	const double ByCover = Clamp01((0.92 - R.Low) / 0.3);
	// Rain that comes and goes from hour to hour.
	const double Before = AtIndex(Index - 1.0).Precip, After = AtIndex(Index + 1.0).Precip;
	const double ByComing = std::min(Before, After) < 0.15 * R.Precip ? 0.6 : 0.0;
	// A warm afternoon's rain (the land heated): convective.
	int64_t Hour = ((int64_t)std::floor(Index)) % 24;
	const double ByHeat = (R.Air > 15.0 && Hour >= 11 && Hour <= 18) ? 0.6 : 0.0;
	return std::max(ByCover, std::max(ByComing, ByHeat));
}

FRegime FWeatherRecords::RegimeAt(double Index) const
{
	FRegime Out;
	TorqueWeather::State& S = Out.S;
	const FRecordHour R = AtIndex(Index);
	S.LowCloud = R.Low;
	S.MidCloud = R.Mid;
	S.HighCloud = R.High;
	S.Cloud = std::max(R.Low, R.Mid);
	S.Rain = R.Precip;
	S.Snow = 0.0;   // (what falls as snow is ColdSky's, by the air)
	S.Wind = std::sqrt(R.U10 * R.U10 + R.V10 * R.V10);
	S.WindFrom = FromDegrees(R.U10, R.V10);
	S.Gust = std::max(R.Gust, S.Wind);
	S.Air = R.Air;
	S.Humidity = Humidity(R.Air, R.Dew);
	S.CloudBase = Clamp(TorqueWeather::CloudBaseFrom(0.0, R.Air, R.Dew), 100.0, 3000.0);
	S.FreezingLevel = std::max(0.0, R.Air / 0.0065);
	// The wind aloft from the 100 m wind: stronger and veering with height.
	const double W100 = std::sqrt(R.U100 * R.U100 + R.V100 * R.V100);
	const double From100 = FromDegrees(R.U100, R.V100);
	S.Wind850 = W100 * 1.5;
	S.Wind850From = std::fmod(From100 + 10.0, 360.0);
	S.Wind700 = W100 * 1.9;
	S.Wind700From = std::fmod(From100 + 15.0, 360.0);
	S.Wind300 = W100 * 3.0;
	S.Wind300From = std::fmod(From100 + 25.0, 360.0);
	S.DirectSun = S.DiffuseSun = -1.0;
	Out.Showery = Showery(Index);
	S.Cape = Out.Showery * 900.0;
	if (Out.Showery > 0.5 && R.Precip > 2.5 && R.Air > 14.0) S.Cape = 1300.0;   // (a summer thunderstorm)
	// Visibility from the air's dampness, fog when saturated and still under low cloud, and the rain.
	S.Visibility = 40000.0 * (1.0 - 0.7 * Clamp01((S.Humidity - 80.0) / 20.0));
	const bool bFog = S.Humidity >= 97.0 && R.Low >= 0.9 && S.Wind < 4.0 && R.Precip < 0.1;
	if (bFog)
	{
		S.Visibility = 400.0;
		S.CloudBase = std::min(S.CloudBase, 150.0);
	}
	if (R.Precip >= 0.1) S.Visibility = std::min(S.Visibility, 30000.0 / (1.0 + R.Precip));
	if (bFog) S.Code = 45;
	else if (R.Precip >= 0.1) S.Code = Out.Showery > 0.5 ? (S.Cape >= 1000.0 ? 95 : 81) : (R.Precip > 4.0 ? 65 : R.Precip > 1.0 ? 63 : 61);
	else S.Code = R.Low > 0.85 ? 3 : (R.Low > 0.3 || R.Mid > 0.5) ? 2 : 1;
	return Out;
}

EWeatherKind FWeatherRecords::KindAt(double Index, bool* bStorm) const
{
	const FRegime G = RegimeAt(Index);
	if (bStorm) *bStorm = G.S.Cape >= 1000.0 && G.S.Rain >= 0.1;
	if (G.S.Code == 45) return EWeatherKind::Fog;
	if (G.S.Rain < 0.1) return EWeatherKind::Dry;
	if (G.Showery > 0.5) return G.S.Cape >= 1000.0 ? EWeatherKind::Heavy : EWeatherKind::Showers;
	return G.S.Rain >= 2.5 ? EWeatherKind::Heavy : EWeatherKind::Steady;
}

std::vector<FSpell> FWeatherRecords::Spells(double FromH, double ToH, const std::function<double(double)>& IndexAtH) const
{
	std::vector<FSpell> Out;
	if (!Valid() || !IndexAtH || ToH <= FromH) return Out;
	const double Step = 0.25;
	for (double H = FromH; H < ToH; H += Step)
	{
		const EWeatherKind K = KindAt(IndexAtH(H));
		if (!Out.empty() && Out.back().Kind == K) Out.back().To = H + Step;
		else Out.push_back({K, H, H + Step});
	}
	// Runs under an hour fold into the one before (a spell is at least an hour, as Dead Iron's are).
	std::vector<FSpell> Merged;
	for (const FSpell& S : Out)
	{
		if (!Merged.empty() && (S.To - S.From < 1.0 || Merged.back().Kind == S.Kind)) Merged.back().To = S.To;
		else Merged.push_back(S);
	}
	return Merged;
}

FWeatherRecords::FMonthMix FWeatherRecords::MonthMix(int Month) const
{
	FMonthMix Mix;
	if (!Valid()) return Mix;
	const int64_t Day0 = DaysFromCivil(First, 1, 1);
	double N = 0.0;
	for (size_t I = 0; I < Hours; ++I)
	{
		int Y = 0;
		unsigned M = 0, D = 0;
		CivilFromDays(Day0 + (int64_t)(I / 24), Y, M, D);
		if ((int)M != Month) continue;
		const FRecordHour R = At((int64_t)I);
		N += 1.0;
		if (R.Precip >= 0.1)
		{
			Mix.Wet += 1.0;
			if (R.Gust >= 20.0) Mix.Stormy += 1.0;
		}
		else if (R.Low >= 0.75 || R.Mid >= 0.75) Mix.Cloudy += 1.0;
		else Mix.Dry += 1.0;
	}
	if (N > 0.0)
	{
		Mix.Dry /= N;
		Mix.Cloudy /= N;
		Mix.Wet /= N;
		Mix.Stormy /= N;
	}
	return Mix;
}
} // namespace DeadIronSim
