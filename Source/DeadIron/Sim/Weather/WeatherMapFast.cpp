#include "WeatherMapFast.h"

#include <algorithm>
#include <cmath>

namespace DIWeatherMap
{
namespace
{
constexpr double DegToRad = 3.14159265358979323846 / 180.0;
double Clamp01(double V) { return V < 0.0 ? 0.0 : V > 1.0 ? 1.0 : V; }
double Smooth(double T) { T = Clamp01(T); return T * T * (3.0 - 2.0 * T); }
double Lerp(double A, double B, double T) { return A + (B - A) * T; }

// What the map needs of a place's weather.
struct Four { double Rain = 0.0, Mid = 0.0, Low = 0.0, Cape = 0.0; };
Four Mix(const Four& A, const Four& B, double T)
{
	return { Lerp(A.Rain, B.Rain, T), Lerp(A.Mid, B.Mid, T), Lerp(A.Low, B.Low, T), Lerp(A.Cape, B.Cape, T) };
}

// One grid sampled as TorqueWeather::GridAt samples it, with the per-call work done once.
struct Sampler
{
	const TorqueWeather::Grid* G = nullptr;
	double Half = 0.0, DriftE = 0.0, DriftN = 0.0, T = 0.0;
	const std::vector<TorqueWeather::State>* From = nullptr;
	const std::vector<TorqueWeather::State>* To = nullptr;
	bool bDrift = true;

	void Init(const TorqueWeather::Grid& In, double DriftSeconds)
	{
		G = &In;
		double Ex = 0.0, Ny = 0.0;
		for (const TorqueWeather::State& P : In.Points)
		{
			const double ToDir = (P.WindFrom + 180.0) * DegToRad;
			Ex += std::sin(ToDir) * P.Wind;
			Ny += std::cos(ToDir) * P.Wind;
		}
		Ex /= static_cast<double>(In.Points.size());
		Ny /= static_cast<double>(In.Points.size());
		Half = (In.N - 1) * 0.5;
		DriftE = Ex * std::max(DriftSeconds, 0.0);
		DriftN = Ny * std::max(DriftSeconds, 0.0);
		const double Most = Half * In.StepM, Len = std::sqrt(DriftE * DriftE + DriftN * DriftN);
		if (Len > Most) { DriftE *= Most / Len; DriftN *= Most / Len; }
		int Hour = -1;
		TorqueWeather::AheadStep(In, DriftSeconds, Hour, T);
		bDrift = Hour < 0;
		From = bDrift ? &In.Points : &TorqueWeather::GridHour(In, Hour);
		To = T > 0.0 ? &TorqueWeather::GridHour(In, Hour + 1) : nullptr;
	}
	Four Points(const std::vector<TorqueWeather::State>& Pts, double Col, double Row) const
	{
		const int N = G->N;
		const int C0 = std::min((int)Col, N - 2), R0 = std::min((int)Row, N - 2);
		const double Tx = Col - C0, Ty = Row - R0;
		const TorqueWeather::State& A = Pts[static_cast<size_t>(R0 * N + C0)];
		const TorqueWeather::State& B = Pts[static_cast<size_t>(R0 * N + C0 + 1)];
		const TorqueWeather::State& C = Pts[static_cast<size_t>((R0 + 1) * N + C0)];
		const TorqueWeather::State& D = Pts[static_cast<size_t>((R0 + 1) * N + C0 + 1)];
		auto M = [Tx, Ty](double a, double b, double c, double d) { return Lerp(Lerp(a, b, Tx), Lerp(c, d, Tx), Ty); };
		return { M(A.Rain, B.Rain, C.Rain, D.Rain), M(A.MidCloud, B.MidCloud, C.MidCloud, D.MidCloud),
			M(A.LowCloud, B.LowCloud, C.LowCloud, D.LowCloud), M(A.Cape, B.Cape, C.Cape, D.Cape) };
	}
	double ColOf(double E) const { return std::min(std::max(E / G->StepM + Half, 0.0), (double)(G->N - 1)); }
	double RowOf(double Nm) const { return std::min(std::max(Half - Nm / G->StepM, 0.0), (double)(G->N - 1)); }
	// East, North: metres from the grid's centre (TorqueWeather::MetresBetween(G.Lat, G.Lon, ...)).
	Four At(double East, double North) const
	{
		const Four F = bDrift ? Points(*From, ColOf(East - DriftE), RowOf(North - DriftN)) : Points(*From, ColOf(East), RowOf(North));
		if (T <= 0.0 || !To) return F;
		return Mix(F, Points(*To, ColOf(East), RowOf(North)), T);
	}
};

struct Painter
{
	bool bNear = false, bWide = false;
	Sampler Near, Wide;
	double NearHalfM = 0.0, NearStepM = 1.0;

	explicit Painter(const TorqueSky::MapGrids& G)
	{
		bNear = G.Near && G.Near->Valid();
		bWide = G.Wide && G.Wide->Valid();
		if (bNear) { Near.Init(*G.Near, G.NearDriftS); NearHalfM = (G.Near->N - 1) * 0.5 * G.Near->StepM; NearStepM = G.Near->StepM; }
		if (bWide) Wide.Init(*G.Wide, G.WideDriftS);
	}
	// As TorqueSky::MapWeatherAt.
	Four At(double Lat, double Lon) const
	{
		double E = 0.0, N = 0.0;
		if (!bNear)
		{
			TorqueWeather::MetresBetween(Wide.G->Lat, Wide.G->Lon, Lat, Lon, E, N);
			return Wide.At(E, N);
		}
		TorqueWeather::MetresBetween(Near.G->Lat, Near.G->Lon, Lat, Lon, E, N);
		const Four Close = Near.At(E, N);
		if (!bWide) return Close;
		const double Out = std::max(std::fabs(E), std::fabs(N));
		const double W = 1.0 - Smooth((Out - (NearHalfM - NearStepM)) / std::max(NearStepM, 1.0));
		if (W >= 1.0) return Close;
		double WE = 0.0, WN = 0.0;
		TorqueWeather::MetresBetween(Wide.G->Lat, Wide.G->Lon, Lat, Lon, WE, WN);
		const Four Far = Wide.At(WE, WN);
		return W <= 0.0 ? Far : Mix(Far, Close, W);
	}
};
}

TorqueSky::WeatherMap Paint(const TorqueSky::MapGrids& G, double Lat, double Lon, const TorqueSky::Looks& L)
{
	TorqueSky::WeatherMap M;
	if (!G.Any()) return M;
	const Painter P(G);
	M.Px = std::clamp(static_cast<int>(L.MapPx), 8, 256);
	M.SizeM = std::max(L.MapSizeM, 1000.0);
	M.Bgra.assign(static_cast<size_t>(M.Px) * M.Px * 4, 0);
	auto Byte = [](double V) { return static_cast<unsigned char>(std::lround(Clamp01(V) * 255.0)); };
	const double RainMm = std::max(L.MapRainMm, 0.1);
	for (int Row = 0; Row < M.Px; ++Row)
		for (int Col = 0; Col < M.Px; ++Col)
		{
			const double East = ((Col + 0.5) / M.Px - 0.5) * M.SizeM;
			const double North = (0.5 - (Row + 0.5) / M.Px) * M.SizeM;
			double PLat = 0.0, PLon = 0.0;
			TorqueWeather::Offset(Lat, Lon, East, North, PLat, PLon);
			const Four W = P.At(PLat, PLon);
			unsigned char* T = &M.Bgra[(static_cast<size_t>(Row) * M.Px + Col) * 4];
			T[0] = Byte(W.Rain / RainMm);
			T[1] = Byte(W.Mid);
			T[2] = Byte(W.Low);
			T[3] = Byte(W.Cape / 2000.0);
		}
	const Four Here = P.At(Lat, Lon);
	M.HereLow = Clamp01(Here.Low);
	M.HereMid = Clamp01(Here.Mid);
	return M;
}

void TowersOnlyWhereItRains(std::vector<unsigned char>& Bgra, int Px, double RainMm, double MapRainMm)
{
	if (Px <= 0 || (int)Bgra.size() != Px * Px * 4) return;
	const double Full = std::max(RainMm, 0.01) / std::max(MapRainMm, 0.1) * 255.0;
	std::vector<unsigned char> Wet(static_cast<size_t>(Px) * Px, 0);
	for (int Row = 0; Row < Px; ++Row)
		for (int Col = 0; Col < Px; ++Col)
		{
			// (the wettest of the texel and its neighbours: a tower stands a little wider than its rain)
			unsigned char Most = 0;
			for (int DR = -1; DR <= 1; ++DR)
				for (int DC = -1; DC <= 1; ++DC)
				{
					const int R = std::clamp(Row + DR, 0, Px - 1), C = std::clamp(Col + DC, 0, Px - 1);
					Most = std::max(Most, Bgra[(static_cast<size_t>(R) * Px + C) * 4]);
				}
			Wet[static_cast<size_t>(Row) * Px + Col] = Most;
		}
	for (size_t I = 0; I < Wet.size(); ++I)
	{
		const double K = Smooth(Wet[I] / Full);
		Bgra[I * 4 + 3] = static_cast<unsigned char>(std::lround(Bgra[I * 4 + 3] * K));
	}
}
}
