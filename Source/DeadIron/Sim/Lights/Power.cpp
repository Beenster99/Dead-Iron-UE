#include "Lights/Power.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronLights
{
bool ReadPower(const DeadIronSim::Json& Root, Power& Out, std::string* Why)
{
	const DeadIronSim::Json* J = Root.Get("power");
	if (!J || !J->IsObject())
	{
		if (Why) *Why = "no \"power\"";
		return false;
	}
	Out = Power{};
	Out.GeneratorProp = J->Str("generatorProp", Out.GeneratorProp);
	Out.RatedW = J->Num("ratedW", Out.RatedW);
	Out.TankL = J->Num("tankL", Out.TankL);
	Out.IdleLph = J->Num("idleLph", Out.IdleLph);
	Out.FullLph = J->Num("fullLph", Out.FullLph);
	Out.CableCm = J->Num("cableCm", Out.CableCm);
	Out.Outlets = int(J->Num("outlets", Out.Outlets));
	Out.PourLps = J->Num("pourLps", Out.PourLps);
	Out.StartSeconds = J->Num("startSeconds", Out.StartSeconds);
	std::string Bad;
	if (Out.GeneratorProp.empty()) Bad = "no generatorProp";
	else if (Out.RatedW <= 0) Bad = "ratedW not above 0";
	else if (Out.TankL <= 0) Bad = "tankL not above 0";
	else if (!(Out.IdleLph > 0 && Out.IdleLph <= Out.FullLph)) Bad = "burn out of order (0 < idleLph <= fullLph)";
	else if (Out.CableCm < 100) Bad = "cableCm under a metre";
	else if (Out.Outlets < 1) Bad = "no outlets";
	else if (Out.PourLps <= 0) Bad = "pourLps not above 0";
	else if (Out.StartSeconds < 0) Bad = "startSeconds below 0";
	if (!Bad.empty())
	{
		if (Why) *Why = "power: " + Bad;
		return false;
	}
	return true;
}

double BurnLph(const Power& P, double LoadW)
{
	const double F = std::clamp(LoadW / P.RatedW, 0.0, 1.0);
	return P.IdleLph + (P.FullLph - P.IdleLph) * F;
}

EGenEvent Run(const Power& P, Generator& G, double LoadW, double Dt)
{
	if (!G.bRunning) return EGenEvent::None;
	if (LoadW > P.RatedW + 1e-6)
	{
		G.bRunning = false;
		return EGenEvent::Overloaded;
	}
	G.FuelL = std::max(0.0, G.FuelL - BurnLph(P, LoadW) * Dt / 3600.0);
	if (G.FuelL <= 0)
	{
		G.bRunning = false;
		return EGenEvent::RanDry;
	}
	return EGenEvent::None;
}

bool CanStart(const Generator& G, std::string* Why)
{
	if (G.bRunning)
	{
		if (Why) *Why = "it's running";
		return false;
	}
	if (G.FuelL <= 0.01)
	{
		if (Why) *Why = "its tank is empty: fill it from a jerry can";
		return false;
	}
	return true;
}

double Pour(const Power& P, Generator& G, double CanL, double Dt)
{
	const double Moved = std::max(0.0, std::min({P.PourLps * Dt, CanL, P.TankL - G.FuelL}));
	G.FuelL += Moved;
	return Moved;
}

std::vector<int> Feed(const Power& P, const std::vector<Lamp>& Lights, const std::vector<Generator>& Gens)
{
	std::vector<int> Out(Lights.size(), FeedNone);
	std::vector<int> Used(Gens.size(), 0);
	for (size_t I = 0; I < Lights.size(); ++I)
	{
		const Lamp& L = Lights[I];
		if (L.bInShed)
		{
			Out[I] = FeedMains;
			continue;
		}
		int Best = FeedNone;
		double BestD = P.CableCm;
		for (size_t G = 0; G < Gens.size(); ++G)
		{
			if (!Gens[G].bRunning || Used[G] >= P.Outlets) continue;
			const double D = std::sqrt((L.X - Gens[G].X) * (L.X - Gens[G].X) + (L.Y - Gens[G].Y) * (L.Y - Gens[G].Y) + (L.Z - Gens[G].Z) * (L.Z - Gens[G].Z));
			if (D <= BestD)
			{
				BestD = D;
				Best = int(G);
			}
		}
		if (Best >= 0) ++Used[size_t(Best)];
		Out[I] = Best;
	}
	return Out;
}

std::vector<double> Loads(const std::vector<Lamp>& Lights, const std::vector<int>& Fed, size_t Gens)
{
	std::vector<double> Out(Gens, 0.0);
	for (size_t I = 0; I < Lights.size() && I < Fed.size(); ++I)
		if (Fed[I] >= 0 && size_t(Fed[I]) < Gens && Lights[I].bOn) Out[size_t(Fed[I])] += Lights[I].Watts;
	return Out;
}

bool ShedBox::Inside(double X, double Y, double Z) const
{
	const double A = -Yaw * 3.14159265358979323846 / 180.0;
	const double DX = X - OX, DY = Y - OY;
	const double LX = DX * std::cos(A) - DY * std::sin(A);
	const double LY = DX * std::sin(A) + DY * std::cos(A);
	const double LZ = Z - OZ;
	return LX >= X0 && LX <= X1 && LY >= Y0 && LY <= Y1 && LZ >= Floor - 100.0 && LZ <= Roof;
}
} // namespace DeadIronLights
