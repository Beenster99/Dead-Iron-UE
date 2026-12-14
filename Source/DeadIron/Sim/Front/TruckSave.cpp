#include "Front/TruckSave.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include <vector>

#include "Fix/Service.h"
#include "Vehicle/Truck.h"
#include "Workshop/Finish.h"
#include "Workshop/PartsRegister.h"

namespace DeadIronSave
{
namespace
{
// A word on a line: spaces, '%' and line ends written as %20, %25, %0A; an empty one as a lone "%".
std::string Esc(const std::string& S)
{
	if (S.empty()) return "%";
	std::string O;
	for (const char C : S)
	{
		if (C == ' ') O += "%20";
		else if (C == '%') O += "%25";
		else if (C == '\n') O += "%0A";
		else if (C == '\r') O += "%0D";
		else if (C == '\t') O += "%09";
		else O += C;
	}
	return O;
}

std::string Unesc(const std::string& S)
{
	if (S == "%") return std::string();
	std::string O;
	for (size_t I = 0; I < S.size(); ++I)
	{
		if (S[I] == '%' && I + 2 < S.size())
		{
			const int V = (int)std::strtol(S.substr(I + 1, 2).c_str(), nullptr, 16);
			O += (char)V;
			I += 2;
		}
		else O += S[I];
	}
	return O;
}

std::string Num(double V)
{
	char B[40];
	std::snprintf(B, sizeof(B), "%.17g", V);
	return B;
}

struct Writer
{
	std::ostringstream O;
	Writer& Key(const char* K)
	{
		O << K;
		return *this;
	}
	Writer& D(double V)
	{
		O << ' ' << Num(V);
		return *this;
	}
	Writer& I(long long V)
	{
		O << ' ' << V;
		return *this;
	}
	Writer& B(bool V)
	{
		O << ' ' << (V ? 1 : 0);
		return *this;
	}
	Writer& S(const std::string& V)
	{
		O << ' ' << Esc(V);
		return *this;
	}
	void End() { O << '\n'; }
};

// One line read: its words after the key.
struct Line
{
	std::vector<std::string> W;
	size_t N = 0;
	bool More() const { return N < W.size(); }
	double D() { return N < W.size() ? std::strtod(W[N++].c_str(), nullptr) : 0.0; }
	long long I() { return N < W.size() ? std::strtoll(W[N++].c_str(), nullptr, 10) : 0; }
	unsigned long long U() { return N < W.size() ? std::strtoull(W[N++].c_str(), nullptr, 10) : 0; }
	bool B() { return I() != 0; }
	std::string S() { return N < W.size() ? Unesc(W[N++]) : std::string(); }
};

using Readers = std::map<std::string, std::function<void(Line&)>>;

bool Read(const std::string& Text, const Readers& R)
{
	bool bAny = false;
	std::istringstream In(Text);
	std::string Row;
	while (std::getline(In, Row))
	{
		if (!Row.empty() && Row.back() == '\r') Row.pop_back();
		std::istringstream Ws(Row);
		std::string Key, W;
		if (!(Ws >> Key)) continue;
		const auto It = R.find(Key);
		if (It == R.end()) continue;
		Line L;
		while (Ws >> W) L.W.push_back(W);
		It->second(L);
		bAny = true;
	}
	return bAny;
}

void V3Out(Writer& W, const DeadIronSim::V3& V) { W.D(V.x).D(V.y).D(V.z); }
DeadIronSim::V3 V3In(Line& L)
{
	DeadIronSim::V3 V;
	V.x = L.D();
	V.y = L.D();
	V.z = L.D();
	return V;
}
} // namespace

// ----- her sim -----

std::string SaveTruck(const DeadIronSim::TruckState& S)
{
	Writer W;
	W.Key("variant").S(S.Variant).End();
	W.Key("controls").B(S.Handbrake).D(S.HandPull).I(S.Gear).I(S.Range).B(S.FourWD).B(S.DiffLock).B(S.Master).B(S.Stop).End();
	W.Key("switches").B(S.Lights).B(S.WorkLights).B(S.Heater).B(S.Blade).B(S.Spade).End();
	W.Key("slack").B(S.Slack[0]).B(S.Slack[1]).End();
	W.Key("engine").D(S.Engine.Warm).End();
	const DeadIronSim::SystemsState& Y = S.Systems;
	W.Key("battery").D(Y.Charge).D(Y.Health).B(Y.Boost).End();
	W.Key("fuel").D(Y.Tank).D(Y.Primed).B(Y.BleedOpen).D(Y.StopLever).B(Y.StopSeized).B(Y.FilterOff).D(Y.Ether).B(Y.Cracked).B(Y.DrainOpen).End();
	W.Key("oil").D(Y.OilLevel).D(Y.OilAge).D(Y.FilterAge).D(Y.OilTemp).End();
	W.Key("water").D(Y.Coolant).D(Y.Temp).D(Y.CoolantAge).D(Y.OilInCoolant).End();
	W.Key("air").D(S.Run.Air).End();   // (V3 M7b: her brake reservoir's air)
	W.Key("wheels").I((long long)S.Wheels.size());
	for (const DeadIronSim::WheelState& Wh : S.Wheels) W.D(Wh.Pressure).D(Wh.Seized);
	W.End();
	W.Key("ownwear").D(S.OwnWear).End();
	for (const DeadIronSim::FittedPart& P : S.Fit)
	{
		W.Key("fit").S(P.Slot).D(P.Wear).I((long long)P.Faults.size());
		for (const DeadIronSim::FittedPart::Fault& F : P.Faults) W.S(F.Name).D(F.Amount);
		W.End();
	}
	return W.O.str();
}

bool LoadTruck(const std::string& Text, DeadIronSim::TruckState& S)
{
	bool bFitSeen = false;
	Readers R;
	R["variant"] = [&](Line& L) { S.Variant = L.S(); };
	R["controls"] = [&](Line& L) {
		S.Handbrake = L.B();
		S.HandPull = L.D();
		S.Gear = (int)L.I();
		S.Range = (int)L.I();
		S.FourWD = L.B();
		S.DiffLock = L.B();
		S.Master = L.B();
		S.Stop = L.B();
	};
	R["switches"] = [&](Line& L) {
		S.Lights = L.B();
		S.WorkLights = L.B();
		S.Heater = L.B();
		S.Blade = L.B();
		S.Spade = L.B();
	};
	R["slack"] = [&](Line& L) {
		S.Slack[0] = L.B();
		S.Slack[1] = L.B();
	};
	R["engine"] = [&](Line& L) { S.Engine.Warm = L.D(); };
	DeadIronSim::SystemsState& Y = S.Systems;
	R["battery"] = [&](Line& L) {
		Y.Charge = L.D();
		Y.Health = L.D();
		Y.Boost = L.B();
	};
	R["fuel"] = [&](Line& L) {
		Y.Tank = L.D();
		Y.Primed = L.D();
		Y.BleedOpen = L.B();
		Y.StopLever = L.D();
		Y.StopSeized = L.B();
		Y.FilterOff = L.B();
		Y.Ether = L.D();
		Y.Cracked = L.B();
		Y.DrainOpen = L.B();
	};
	R["oil"] = [&](Line& L) {
		Y.OilLevel = L.D();
		Y.OilAge = L.D();
		Y.FilterAge = L.D();
		Y.OilTemp = L.D();
	};
	R["water"] = [&](Line& L) {
		Y.Coolant = L.D();
		Y.Temp = L.D();
		Y.CoolantAge = L.D();
		Y.OilInCoolant = L.D();
	};
	R["air"] = [&](Line& L) { S.Run.Air = L.D(); };
	R["wheels"] = [&](Line& L) {
		const long long N = L.I();
		for (long long I = 0; I < N; ++I)
		{
			const double P = L.D(), Sz = L.D();
			// (Only the wheels she has: a save from another build's kind keeps the rest as stood.)
			if (I < (long long)S.Wheels.size())
			{
				S.Wheels[(size_t)I].Pressure = P;
				S.Wheels[(size_t)I].Seized = Sz;
			}
		}
	};
	R["ownwear"] = [&](Line& L) { S.OwnWear = L.D(); };
	R["fit"] = [&](Line& L) {
		// (Her slots as saved replace what her dealing put in them: the first line clears them.)
		if (!bFitSeen) S.Fit.clear();
		bFitSeen = true;
		DeadIronSim::FittedPart P;
		P.Slot = L.S();
		P.Wear = L.D();
		const long long N = L.I();
		for (long long I = 0; I < N && L.More(); ++I)
		{
			DeadIronSim::FittedPart::Fault F;
			F.Name = L.S();
			F.Amount = L.D();
			P.Faults.push_back(F);
		}
		S.Fit.push_back(P);
	};
	const bool bAny = Read(Text, R);
	// (A save whose truck had nothing in her slots but her own: none fitted now either.)
	if (bAny && !bFitSeen && Text.find("ownwear") != std::string::npos) S.Fit.clear();
	return bAny;
}

// ----- her teardown -----

std::string SaveTeardown(const DeadIronWorkshop::Teardown& T)
{
	Writer W;
	W.Key("age").D(T.Age).End();
	W.Key("cabup").B(T.bCabUp).End();
	W.Key("gone").I((long long)T.Gone.size());
	for (const std::string& G : T.Gone) W.S(G);
	W.End();
	for (const auto& U : T.Unbolted)
		if (U.second) W.Key("out").S(U.first).I(U.second).End();
	for (const auto& U : T.Slack)
		if (U.second) W.Key("slackbolts").S(U.first).I(U.second).End();
	W.Key("open").I((long long)T.Opened.size());
	for (const std::string& O : T.Opened) W.S(O);
	W.End();
	return W.O.str();
}

bool LoadTeardown(const std::string& Text, DeadIronWorkshop::Teardown& T)
{
	bool bOut = false, bSlack = false;
	Readers R;
	R["age"] = [&](Line& L) { T.Age = L.D(); };
	R["cabup"] = [&](Line& L) { T.bCabUp = L.B(); };
	R["gone"] = [&](Line& L) {
		T.Gone.clear();
		const long long N = L.I();
		for (long long I = 0; I < N && L.More(); ++I) T.Gone.push_back(L.S());
	};
	R["out"] = [&](Line& L) {
		if (!bOut) T.Unbolted.clear();
		bOut = true;
		const std::string P = L.S();
		T.Unbolted[P] = (uint32_t)L.U();
	};
	R["slackbolts"] = [&](Line& L) {
		if (!bSlack) T.Slack.clear();
		bSlack = true;
		const std::string P = L.S();
		T.Slack[P] = (uint32_t)L.U();
	};
	R["open"] = [&](Line& L) {
		T.Opened.clear();
		const long long N = L.I();
		for (long long I = 0; I < N && L.More(); ++I) T.Opened.insert(L.S());
	};
	const bool bAny = Read(Text, R);
	// (No bolt out or slack in the save: none now, whatever her start left.)
	if (bAny && !bOut) T.Unbolted.clear();
	if (bAny && !bSlack) T.Slack.clear();
	return bAny;
}

// ----- a part's finish -----

std::string SaveFinish(const DeadIronWorkshop::PartFinish& F)
{
	Writer W;
	W.Key("surface").D(F.Rust).D(F.Grime).B(F.bBlasted).D(F.BlastQ).D(F.Bare).End();
	W.Key("paint").I(F.Colour).S(F.Finish).D(F.PaintQ).D(F.Primer).B(F.bPrimerTop).S(F.Coat).D(F.CoatQ).End();
	W.Key("body").D(F.Holes).D(F.Filled).D(F.Sanded).D(F.Bend).End();
	for (const DeadIronCondition::PartDent& D : F.Dents)
	{
		W.Key("dent");
		V3Out(W, D.At);
		V3Out(W, D.Into);
		W.D(D.R).D(D.Depth).I(D.Seed).D(D.Chip).D(D.Since).End();
	}
	for (const DeadIronWeld::PartPlate& P : F.Plates)
	{
		W.Key("plate");
		V3Out(W, P.C);
		V3Out(W, P.N);
		V3Out(W, P.U);
		W.D(P.HalfU).D(P.HalfV).I(P.Welded).I(P.Sig);
		V3Out(W, P.Seed);
		W.End();
	}
	return W.O.str();
}

bool LoadFinish(const std::string& Text, DeadIronWorkshop::PartFinish& F)
{
	bool bDents = false, bPlates = false;
	Readers R;
	R["surface"] = [&](Line& L) {
		F.Rust = L.D();
		F.Grime = L.D();
		F.bBlasted = L.B();
		F.BlastQ = L.D();
		F.Bare = L.D();
	};
	R["paint"] = [&](Line& L) {
		F.Colour = (int)L.I();
		F.Finish = L.S();
		F.PaintQ = L.D();
		F.Primer = L.D();
		F.bPrimerTop = L.B();
		F.Coat = L.S();
		F.CoatQ = L.D();
	};
	R["body"] = [&](Line& L) {
		F.Holes = L.D();
		F.Filled = L.D();
		F.Sanded = L.D();
		F.Bend = L.D();
	};
	R["dent"] = [&](Line& L) {
		if (!bDents) F.Dents.clear();
		bDents = true;
		DeadIronCondition::PartDent D;
		D.At = V3In(L);
		D.Into = V3In(L);
		D.R = L.D();
		D.Depth = L.D();
		D.Seed = (int)L.I();
		D.Chip = L.D();
		D.Since = L.D();
		F.Dents.push_back(D);
	};
	R["plate"] = [&](Line& L) {
		if (!bPlates) F.Plates.clear();
		bPlates = true;
		DeadIronWeld::PartPlate P;
		P.C = V3In(L);
		P.N = V3In(L);
		P.U = V3In(L);
		P.HalfU = L.D();
		P.HalfV = L.D();
		P.Welded = (uint32_t)L.U();
		P.Sig = (int)L.I();
		P.Seed = V3In(L);
		F.Plates.push_back(P);
	};
	const bool bAny = Read(Text, R);
	if (bAny && !bDents) F.Dents.clear();
	if (bAny && !bPlates) F.Plates.clear();
	return bAny;
}

// ----- her fixing -----

std::string SaveFix(const DeadIronFix::FixState& F)
{
	Writer W;
	W.Key("bleed").I(F.BleedStrokes).D(F.BleedFlow).End();
	W.Key("stop").B(F.bStopOiled).D(F.StopFree).End();
	W.Key("sender").D(F.FuelSender).End();
	W.Key("caps").B(F.bFuelCap).B(F.bRadCap).B(F.bOilCap).B(F.bLocker).B(F.bDipstick).End();
	W.Key("leads").B(F.bBooster).B(F.bBatteriesOut).B(F.bBonnetOpen).End();
	W.Key("plugs").B(F.bRadTap).B(F.bGearPlug).B(F.bAxlePlug).B(F.bBrakeCap).End();
	return W.O.str();
}

bool LoadFix(const std::string& Text, DeadIronFix::FixState& F)
{
	Readers R;
	R["bleed"] = [&](Line& L) {
		F.BleedStrokes = (int)L.I();
		F.BleedFlow = L.D();
	};
	R["stop"] = [&](Line& L) {
		F.bStopOiled = L.B();
		F.StopFree = L.D();
	};
	R["sender"] = [&](Line& L) { F.FuelSender = L.D(); };
	R["caps"] = [&](Line& L) {
		F.bFuelCap = L.B();
		F.bRadCap = L.B();
		F.bOilCap = L.B();
		F.bLocker = L.B();
		F.bDipstick = L.B();
	};
	R["leads"] = [&](Line& L) {
		F.bBooster = L.B();
		F.bBatteriesOut = L.B();
		F.bBonnetOpen = L.B();
	};
	R["plugs"] = [&](Line& L) {
		F.bRadTap = L.B();
		F.bGearPlug = L.B();
		F.bAxlePlug = L.B();
		F.bBrakeCap = L.B();
	};
	return Read(Text, R);
}
} // namespace DeadIronSave
