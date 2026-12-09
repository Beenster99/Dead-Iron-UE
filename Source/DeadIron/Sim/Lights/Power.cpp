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
	Out.GeneratorName = J->Str("generatorName", Out.GeneratorName);
	Out.RatedW = J->Num("ratedW", Out.RatedW);
	Out.TankL = J->Num("tankL", Out.TankL);
	Out.IdleLph = J->Num("idleLph", Out.IdleLph);
	Out.FullLph = J->Num("fullLph", Out.FullLph);
	Out.CableCm = J->Num("cableCm", Out.CableCm);
	Out.Outlets = int(J->Num("outlets", Out.Outlets));
	Out.SocketOutlets = int(J->Num("socketOutlets", Out.SocketOutlets));
	Out.PourLps = J->Num("pourLps", Out.PourLps);
	Out.StartSeconds = J->Num("startSeconds", Out.StartSeconds);
	Out.Fuel = J->Str("fuel", Out.Fuel);
	Out.OilKind = J->Str("oilKind", Out.OilKind);
	Out.WarmSeconds = J->Num("warmSeconds", Out.WarmSeconds);
	Out.CoolSeconds = J->Num("coolSeconds", Out.CoolSeconds);
	// The kinds: the small one from the numbers above, then each of "generators".
	Out.Kinds.clear();
	std::string Bad;
	const auto KindFrom = [&Bad](const DeadIronSim::Json& G, const std::string& Id, GenKind K) {
		K.Id = Id;
		K.Prop = G.Str(K.Prop.empty() ? "prop" : "generatorProp", K.Prop);
		K.Name = G.Str(K.Name.empty() ? "name" : "generatorName", K.Name.empty() ? Id + " generator" : K.Name);
		K.RatedW = G.Num("ratedW", K.RatedW);
		K.TankL = G.Num("tankL", K.TankL);
		K.IdleLph = G.Num("idleLph", K.IdleLph);
		K.FullLph = G.Num("fullLph", K.FullLph);
		K.Outlets = int(G.Num("outlets", K.Outlets));
		K.OilL = G.Num("oilL", K.OilL);
		K.OilMinL = G.Num("oilMinL", K.OilMinL);
		K.OilLph = G.Num("oilLph", K.OilLph);
		K.CatchCold = G.Num("catchCold", K.CatchCold);
		K.CatchWarm = G.Num("catchWarm", K.CatchWarm);
		K.CatchTry = G.Num("catchTry", K.CatchTry);
		if (const DeadIronSim::Json* Caps = G.Get("caps"); Caps && Caps->IsObject())
		{
			K.FuelCapR = Caps->Num("fuel", K.FuelCapR);
			K.OilCapR = Caps->Num("oil", K.OilCapR);
		}
		if (const DeadIronSim::Json* Pts = G.Get("points"); Pts && Pts->IsObject())
		{
			const auto Pt = [](const DeadIronSim::Json* A, GenPoint& To) {
				if (A && A->IsArray() && A->A.size() == 3) To = GenPoint{A->A[0].N, A->A[1].N, A->A[2].N};
				return A && A->IsArray() && A->A.size() == 3;
			};
			bool bAll = Pt(Pts->Get("switch"), K.Points.Switch) && Pt(Pts->Get("start"), K.Points.Start) && Pt(Pts->Get("fuel"), K.Points.Fuel)
				&& Pt(Pts->Get("oil"), K.Points.Oil);
			K.Points.Outlets.clear();
			if (const DeadIronSim::Json* Os = Pts->Get("outlets"); Os && Os->IsArray())
				for (const DeadIronSim::Json& O : Os->A)
				{
					GenPoint X;
					bAll = Pt(&O, X) && bAll;
					K.Points.Outlets.push_back(X);
				}
			if (Bad.empty() && (!bAll || int(K.Points.Outlets.size()) != K.Outlets))
				Bad = "generator " + Id + ": points need switch, start, fuel and oil, and one outlet point for each of its outlets";
		}
		if (Bad.empty() && !(K.RatedW > 0 && K.TankL > 0 && K.IdleLph > 0 && K.IdleLph <= K.FullLph))
			Bad = "generator " + Id + ": ratedW, tankL and burn (0 < idleLph <= fullLph) must be set";
		if (Bad.empty() && !(K.Outlets >= 1 && K.OilL > 0 && K.OilMinL > 0 && K.OilMinL < K.OilL && K.OilLph >= 0))
			Bad = "generator " + Id + ": outlets, oilL and oilMinL (0 < oilMinL < oilL) must be set";
		if (Bad.empty() && !(K.CatchCold > 0 && K.CatchCold <= K.CatchWarm && K.CatchWarm <= 1 && K.CatchTry > 0))
			Bad = "generator " + Id + ": catch chances out of order (0 < catchCold <= catchWarm <= 1, catchTry > 0)";
		return K;
	};
	{
		GenKind Small;
		Small.Prop = Out.GeneratorProp;
		Small.Name = Out.GeneratorName;
		Small.Outlets = int(J->Num("outlets", Out.Outlets));
		Small = KindFrom(*J, "small", Small);
		Out.Outlets = Small.Outlets;
		Out.Kinds.push_back(Small);
	}
	if (const DeadIronSim::Json* Gs = J->Get("generators"); Gs && Gs->IsObject())
		for (const auto& [Id, G] : Gs->O)
		{
			if (!G.IsObject()) continue;
			GenKind K;
			K.Prop.clear();
			K.Name.clear();
			K.RatedW = K.TankL = K.IdleLph = K.FullLph = 0;
			Out.Kinds.push_back(KindFrom(G, Id, K));
		}
	if (!Bad.empty())
	{
		// (A field generator's numbers missing: said above.)
	}
	else if (Out.GeneratorProp.empty()) Bad = "no generatorProp";
	else if (Out.RatedW <= 0) Bad = "ratedW not above 0";
	else if (Out.TankL <= 0) Bad = "tankL not above 0";
	else if (!(Out.IdleLph > 0 && Out.IdleLph <= Out.FullLph)) Bad = "burn out of order (0 < idleLph <= fullLph)";
	else if (Out.CableCm < 100) Bad = "cableCm under a metre";
	else if (Out.Outlets < 1) Bad = "no outlets";
	else if (Out.SocketOutlets < 1) Bad = "no socketOutlets";
	else if (Out.PourLps <= 0) Bad = "pourLps not above 0";
	else if (Out.StartSeconds < 0) Bad = "startSeconds below 0";
	else if (Out.Fuel.empty() || Out.OilKind.empty()) Bad = "no fuel or oilKind";
	else if (Out.WarmSeconds <= 0 || Out.CoolSeconds <= 0) Bad = "warmSeconds and coolSeconds must be above 0";
	if (!Bad.empty())
	{
		if (Why) *Why = "power: " + Bad;
		return false;
	}
	return true;
}

int Power::KindOfProp(const std::string& Prop) const
{
	for (size_t I = 0; I < Kinds.size(); ++I)
		if (!Prop.empty() && Kinds[I].Prop == Prop) return int(I);
	return -1;
}

int Power::KindById(const std::string& Id) const
{
	for (size_t I = 0; I < Kinds.size(); ++I)
		if (Kinds[I].Id == Id) return int(I);
	return -1;
}

const GenKind& Power::Kind(int I) const
{
	if (I >= 0 && size_t(I) < Kinds.size()) return Kinds[size_t(I)];
	if (!Kinds.empty()) return Kinds[0];
	static GenKind Small;
	Small = GenKind{};
	Small.Id = "small";
	Small.Prop = GeneratorProp;
	Small.Name = GeneratorName;
	Small.RatedW = RatedW;
	Small.TankL = TankL;
	Small.IdleLph = IdleLph;
	Small.FullLph = FullLph;
	Small.Outlets = Outlets;
	return Small;
}

double BurnLph(const GenKind& K, double LoadW)
{
	const double F = std::clamp(LoadW / K.RatedW, 0.0, 1.0);
	return K.IdleLph + (K.FullLph - K.IdleLph) * F;
}

double BurnLph(const Power& P, double LoadW) { return BurnLph(P.Kind(0), LoadW); }

EGenEvent Run(const Power& P, Generator& G, double LoadW, double Dt)
{
	const GenKind& K = P.Kind(G.Kind);
	if (!G.bRunning)
	{
		G.Warm = std::max(0.0, G.Warm - Dt / P.CoolSeconds);
		return EGenEvent::None;
	}
	if (!G.bSwitchOn)
	{
		G.bRunning = false;
		return EGenEvent::None;
	}
	if (LoadW > K.RatedW + 1e-6)
	{
		G.bRunning = false;
		return EGenEvent::Overloaded;
	}
	G.Warm = std::min(1.0, G.Warm + Dt / P.WarmSeconds);
	G.Tries = 0;
	G.OilL = std::max(0.0, G.OilL - K.OilLph * Dt / 3600.0);
	G.FuelL = std::max(0.0, G.FuelL - BurnLph(K, LoadW) * Dt / 3600.0);
	if (G.FuelL <= 0)
	{
		G.bRunning = false;
		return EGenEvent::RanDry;
	}
	if (G.OilL < K.OilMinL)
	{
		G.bRunning = false;
		return EGenEvent::LowOil;
	}
	return EGenEvent::None;
}

bool CanCrank(const Power& P, const Generator& G, std::string* Why)
{
	if (G.bRunning)
	{
		if (Why) *Why = "it's running";
		return false;
	}
	if (!G.bSwitchOn)
	{
		if (Why) *Why = "its engine switch is off: turn it on first";
		return false;
	}
	if (G.OilL < P.Kind(G.Kind).OilMinL)
	{
		if (Why) *Why = "the low-oil light comes on: top its sump up with engine oil";
		return false;
	}
	return true;
}

bool CanStart(const Power& P, const Generator& G, std::string* Why)
{
	if (!CanCrank(P, G, Why)) return false;
	if (G.FuelL <= 0.01)
	{
		if (Why) *Why = "its tank is empty: fill it with petrol";
		return false;
	}
	return true;
}

bool CanStart(const Generator& G, std::string* Why)
{
	static const Power Default;
	return CanStart(Default, G, Why);
}

double CatchChance(const Power& P, const Generator& G)
{
	if (G.FuelL <= 0.01 || !CanCrank(P, G)) return 0.0;
	const GenKind& K = P.Kind(G.Kind);
	const double W = std::clamp(G.Warm, 0.0, 1.0);
	return std::min(1.0, K.CatchCold + (K.CatchWarm - K.CatchCold) * W + K.CatchTry * std::max(0, G.Tries));
}

bool Crank(const Power& P, Generator& G, double Roll)
{
	if (!CanCrank(P, G)) return false;
	if (Roll < CatchChance(P, G))
	{
		G.bRunning = true;
		G.Tries = 0;
		return true;
	}
	if (G.FuelL > 0.01) ++G.Tries;
	return false;
}

double Pour(const Power& P, Generator& G, double CanL, double Dt)
{
	const double Moved = std::max(0.0, std::min({P.PourLps * Dt, CanL, P.Kind(G.Kind).TankL - G.FuelL}));
	G.FuelL += Moved;
	return Moved;
}

double PourOil(const Power& P, Generator& G, double CanL, double Dt)
{
	const double Moved = std::max(0.0, std::min({P.PourLps * Dt, CanL, P.Kind(G.Kind).OilL - G.OilL}));
	G.OilL += Moved;
	return Moved;
}

bool Reaches(const Power& P, double LX, double LY, double LZ, double TX, double TY, double TZ)
{
	const double D = std::sqrt((LX - TX) * (LX - TX) + (LY - TY) * (LY - TY) + (LZ - TZ) * (LZ - TZ));
	return D <= P.CableCm;
}

bool CanPlug(const Power& P, const std::vector<Lamp>& Lights, size_t Which, EPlugAt At, int Index, double TX, double TY, double TZ, std::string* Why, int GenOutlets)
{
	if (Which >= Lights.size() || (At != EPlugAt::Wall && At != EPlugAt::Generator) || Index < 0)
	{
		if (Why) *Why = "nothing to plug it into";
		return false;
	}
	const Lamp& L = Lights[Which];
	if (!Reaches(P, L.X, L.Y, L.Z, TX, TY, TZ))
	{
		if (Why) *Why = "the lead won't reach";
		return false;
	}
	int Used = 0;
	for (size_t I = 0; I < Lights.size(); ++I)
		if (I != Which && Lights[I].P.At == At && Lights[I].P.Index == Index) ++Used;
	const int Has = At == EPlugAt::Wall ? P.SocketOutlets : (GenOutlets > 0 ? GenOutlets : P.Outlets);
	if (Used >= Has)
	{
		if (Why) *Why = At == EPlugAt::Wall ? "both its sockets are in use" : "every outlet on it is in use";
		return false;
	}
	return true;
}

std::vector<Fed> Feed(const Power& P, const std::vector<Lamp>& Lights, const std::vector<WallSocket>& Sockets, const std::vector<Generator>& Gens)
{
	std::vector<Fed> Out(Lights.size());
	for (size_t I = 0; I < Lights.size(); ++I)
	{
		const Lamp& L = Lights[I];
		Fed& F = Out[I];
		if (L.P.At == EPlugAt::Wall)
		{
			if (L.P.Index < 0 || size_t(L.P.Index) >= Sockets.size()) F.bPulledOut = true;
			else
			{
				const WallSocket& S = Sockets[size_t(L.P.Index)];
				if (Reaches(P, L.X, L.Y, L.Z, S.X, S.Y, S.Z)) F.bPowered = true;
				else F.bPulledOut = true;
			}
		}
		else if (L.P.At == EPlugAt::Generator)
		{
			if (L.P.Index < 0 || size_t(L.P.Index) >= Gens.size()) F.bPulledOut = true;
			else
			{
				const Generator& G = Gens[size_t(L.P.Index)];
				if (Reaches(P, L.X, L.Y, L.Z, G.X, G.Y, G.Z))
				{
					F.Generator = L.P.Index;
					F.bPowered = G.bRunning;
				}
				else F.bPulledOut = true;
			}
		}
	}
	return Out;
}

std::vector<double> Loads(const std::vector<Lamp>& Lights, const std::vector<Fed>& F, size_t Gens)
{
	std::vector<double> Out(Gens, 0.0);
	for (size_t I = 0; I < Lights.size() && I < F.size(); ++I)
		if (F[I].Generator >= 0 && size_t(F[I].Generator) < Gens && F[I].bPowered && Lights[I].bOn) Out[size_t(F[I].Generator)] += Lights[I].Watts;
	return Out;
}

std::vector<int> Plugged(const std::vector<Fed>& F, size_t Gens)
{
	std::vector<int> Out(Gens, 0);
	for (const Fed& X : F)
		if (X.Generator >= 0 && size_t(X.Generator) < Gens) ++Out[size_t(X.Generator)];
	return Out;
}

void ShedBox::ToLevel(double LX, double LY, double LZ, double& X, double& Y, double& Z) const
{
	const double A = Yaw * 3.14159265358979323846 / 180.0;
	X = OX + LX * std::cos(A) - LY * std::sin(A);
	Y = OY + LX * std::sin(A) + LY * std::cos(A);
	Z = OZ + LZ;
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
