#include "Workshop/PartsRegister.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronWorkshop
{
using DeadIronSim::Json;

namespace PartsRegisterDetail
{
V3 Vec(const Json* J)
{
	if (!J || !J->IsArray() || J->Size() < 3) return V3();
	return V3(J->At(0), J->At(1), J->At(2));
}

std::vector<std::string> Strings(const Json* J)
{
	std::vector<std::string> Out;
	if (!J || !J->IsArray()) return Out;
	for (const Json& E : J->A)
		if (E.T == Json::Type::String) Out.push_back(E.S);
	return Out;
}

std::vector<Surface> Surfaces(const Json* J)
{
	std::vector<Surface> Out;
	if (!J || !J->IsArray()) return Out;
	for (const Json& E : J->A)
	{
		Surface S;
		S.Tag = E.Str("tag");
		S.bPaintable = E.Bool("paintable");
		if (const Json* C = E.Get("color"))
			for (size_t I = 0; I < 3; ++I) S.Colour[I] = C->At(I, 0.5);
		S.Metallic = E.Num("metallic");
		S.Roughness = E.Num("roughness", 0.7);
		Out.push_back(S);
	}
	return Out;
}

bool Has(const std::vector<std::string>& L, const std::string& S) { return std::find(L.begin(), L.end(), S) != L.end(); }
} // namespace PartsRegisterDetail
using namespace PartsRegisterDetail;

bool Place::Paintable() const
{
	for (const Surface& S : Surfaces)
		if (S.bPaintable) return true;
	return false;
}

const char* RefusalText(ERefusal R)
{
	switch (R)
	{
	case ERefusal::None: return "";
	case ERefusal::NoSuchPart: return "That doesn't come off.";
	case ERefusal::AlreadyOff: return "It's already off.";
	case ERefusal::NotOff: return "There's one on there already.";
	case ERefusal::InTheWay: return "Something's in the way: remove that first.";
	case ERefusal::BonnetShut: return "Open the bonnet to get at it.";
	case ERefusal::CabTipped: return "Lower the cab to get at it.";
	case ERefusal::BoltsIn: return "It's still bolted on.";
	case ERefusal::NotJacked: return "Jack that corner up first.";
	case ERefusal::TooHeavy: return "Too heavy to lift by hand: it needs the crane.";
	case ERefusal::MountsGone: return "What it hangs on is off: fit that first.";
	case ERefusal::WrongKind: return "That doesn't go there.";
	case ERefusal::OverAllowance: return "More weight than its engine can carry.";
	case ERefusal::SlotTaken: return "It has one of those on already: remove that first.";
	case ERefusal::NoBolt: return "Nothing to turn there.";
	case ERefusal::WrongTool: return "Wrong tool for that.";
	case ERefusal::InsteadOn: return "It goes in instead of one that's still on: remove that first.";
	case ERefusal::WrongFuel: return "That's for the other fuel's engine: it won't go on this one.";
	}
	return "";
}

ETool ToolFor(const Place& P)
{
	return P.Fixing == EFixing::Bolts ? ETool::Spanner : (P.Fixing == EFixing::Screws ? ETool::Screwdriver : ETool::None);
}

bool Register::Load(const Json& J, std::string* Error)
{
	Places.clear();
	Shells.clear();
	Kind = J.Str("kind");
	UpgradeAllowanceKg = J.Num("upgradeAllowanceKg", -1);
	bTiltCab = false;
	if (const Json* Tilt = J.Get("tiltCab"))
	{
		bTiltCab = true;
		TiltAt = Vec(Tilt->Get("at"));
		TiltAxis = Vec(Tilt->Get("axis"));
		TiltDeg = Tilt->Num("deg");
	}
	const Json* Parts = J.Get("parts");
	if (!Parts || !Parts->IsArray())
	{
		if (Error) *Error = "no parts";
		return false;
	}
	for (const Json& E : Parts->A)
	{
		const std::string Group = E.Str("group");
		if (Group == "shell" || Group == "fixed")
		{
			Fixed F;
			F.bFrame = Group == "fixed";
			F.Id = E.Str("id");
			F.File = E.Str("file");
			F.Surfaces = Surfaces(E.Get("surfaces"));
			Shells.push_back(F);
			continue;
		}
		if (Group != "part") continue;
		Place P;
		P.Id = E.Str("id");
		P.Label = E.Str("label", P.Id);
		const std::string Fix = E.Str("fixing", "bolts");
		P.Fixing = Fix == "screws" ? EFixing::Screws : (Fix == "hand" ? EFixing::Hand : EFixing::Bolts);
		const std::string Drawn = E.Str("drawn", "body");
		P.Drawn = Drawn == "door" ? EDrawn::Door : Drawn == "bonnet" ? EDrawn::Bonnet : Drawn == "lid" ? EDrawn::Lid : Drawn == "wheel" ? EDrawn::Wheel : EDrawn::Body;
		const std::string Side = E.Str("side");
		P.Side = Side == "left" ? 0 : (Side == "right" ? 1 : -1);
		if (const Json* B = E.Get("bolts"))
			if (B->IsArray())
				for (const Json& V : B->A) P.Bolts.push_back(V3(V.At(0), V.At(1), V.At(2)));
		P.Grip = Vec(E.Get("grip"));
		P.bBoltOut = E.Get("boltOut") && E.Get("boltOut")->IsArray();
		P.BoltOut = Vec(E.Get("boltOut"));
		P.Pivot = Vec(E.Get("pivot"));
		P.Under = Strings(E.Get("under"));
		P.On = Strings(E.Get("on"));
		P.bOpen = E.Bool("open");
		P.bCab = E.Bool("cab");
		P.bBed = E.Bool("bed");
		P.HiddenBy = Strings(E.Get("hiddenBy"));
		P.Mass = E.Num("mass");
		P.Wheel = E.Get("wheel") && E.Get("wheel")->IsNumber() ? int(E.Num("wheel")) : -1;
		P.bEye = E.Get("eye") && E.Get("eye")->IsArray();
		P.Eye = Vec(E.Get("eye"));
		P.bAddon = E.Bool("addon");
		P.bLeftOff = E.Bool("leftOff");
		P.Upgrade = E.Str("upgrade");
		P.Ballast = E.Bool("ballast");
		P.Point = E.Str("point");
		P.Slot = E.Str("slot");
		P.Swap = E.Str("swap");
		P.Fuel = E.Str("fuel");
		P.Maker = E.Str("maker");
		P.Instead = Strings(E.Get("instead"));
		P.As = E.Str("as");
		P.bHinged = E.Get("hinge") && E.Get("hinge")->IsObject();
		if (P.bHinged)
		{
			P.HingeAxis = Vec(E.Get("hinge")->Get("axis"));
			P.OpenDeg = E.Get("hinge")->Num("openDeg");
			if (E.Get("hinge")->Get("at")) P.HingeAt = Vec(E.Get("hinge")->Get("at"));
		}
		P.File = E.Str("file");
		P.Surfaces = Surfaces(E.Get("surfaces"));
		Places.push_back(P);
	}
	return true;
}

bool Register::LoadFile(const std::string& Path, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Load(J, Error);
}

double Register::UpgradeMass(const std::vector<std::string>& Gone) const
{
	double M = 0;
	for (const Place& P : Places)
		if (!P.Upgrade.empty() && !P.Ballast && !Has(Gone, P.Id)) M += P.Mass;
	return M;
}

bool Register::IsEngine(const Place& P) const
{
	return P.Id == "engine" || Has(P.Instead, std::string("engine"));
}

std::vector<std::string> Register::Engines() const
{
	std::vector<std::string> Out;
	for (const Place& P : Places)
		if (IsEngine(P)) Out.push_back(P.Id);
	return Out;
}

std::string Register::EngineOn(const std::vector<std::string>& Gone) const
{
	for (const Place& P : Places)
		if (IsEngine(P) && !Has(Gone, P.Id)) return P.Id;
	return std::string();
}

std::string Register::FuelOn(const std::vector<std::string>& Gone) const
{
	const Place* E = Find(EngineOn(Gone));
	return E ? E->Fuel : std::string();
}

std::string Register::SimSlot(const std::string& Id) const
{
	const Place* P = Find(Id);
	return P && !P->As.empty() ? P->As : Id;
}

std::vector<std::string> Register::SimGone(const std::vector<std::string>& Gone) const
{
	const std::string Fuel = FuelOn(Gone);
	std::vector<std::string> Stood;
	for (const Place& Q : Places)
		if (!Q.As.empty() && !Has(Gone, Q.Id)) Stood.push_back(Q.As);
	std::vector<std::string> Out;
	for (const std::string& G : Gone)
	{
		if (Has(Stood, G)) continue;
		const Place* P = Find(G);
		if (P && !Fuel.empty() && !P->Fuel.empty() && P->Fuel != Fuel) continue;
		Out.push_back(G);
	}
	return Out;
}

const Place* Register::Find(const std::string& Id) const
{
	for (const Place& P : Places)
		if (P.Id == Id) return &P;
	return nullptr;
}

int Register::IndexOf(const std::string& Id) const
{
	for (size_t I = 0; I < Places.size(); ++I)
		if (Places[I].Id == Id) return int(I);
	return -1;
}

std::vector<std::string> Register::GoneAtStart() const
{
	std::vector<std::string> Out;
	for (const Place& P : Places)
		if (P.bAddon || P.bLeftOff) Out.push_back(P.Id);
	return Out;
}

double Register::GoneMass(const std::vector<std::string>& Gone) const
{
	double M = 0;
	for (const std::string& Id : Gone)
		if (const Place* P = Find(Id))
			if (!P->bAddon && !P->bLeftOff) M += P->Mass;
	for (const Place& P : Places)
		if ((P.bAddon || P.bLeftOff) && !Has(Gone, P.Id)) M -= P.Mass;
	return M;
}

void Teardown::Start(const Register& R, double InAge)
{
	Reg = &R;
	Age = InAge;
	Gone = R.GoneAtStart();
	Unbolted.clear();
	Slack.clear();
	Opened.clear();
	Jacked.clear();
	WheelLoad.clear();
	bCabUp = false;
}

bool Teardown::IsGone(const std::string& Id) const { return Has(Gone, Id); }

uint32_t Teardown::SlackOf(const std::string& Id) const
{
	const auto It = Slack.find(Id);
	return It == Slack.end() ? 0u : It->second;
}

double SpecTorque(const Place& P)
{
	if (P.Fixing != EFixing::Bolts || P.Bolts.empty()) return 0.0;
	if (P.Wheel >= 0) return WheelNutOf(P).Torque;
	if (P.bEye) return 120.0;
	if (P.Mass >= 40.0) return 90.0;
	if (P.Mass >= 10.0) return 50.0;
	return 25.0;
}

double StudCircle(const Place& P)
{
	if (P.Bolts.size() < 3) return 0.0;
	double Spread[3] = {0, 0, 0};
	for (int A = 0; A < 3; ++A)
	{
		double Lo = 1e9, Hi = -1e9;
		for (const V3& B : P.Bolts)
		{
			const double V = A == 0 ? B.x : (A == 1 ? B.y : B.z);
			Lo = std::min(Lo, V);
			Hi = std::max(Hi, V);
		}
		Spread[A] = Hi - Lo;
	}
	const int Ax = Spread[0] <= Spread[1] && Spread[0] <= Spread[2] ? 0 : (Spread[1] <= Spread[2] ? 1 : 2);
	double R = 0.0;
	for (const V3& B : P.Bolts)
		R += std::sqrt((Ax == 0 ? 0.0 : B.x * B.x) + (Ax == 1 ? 0.0 : B.y * B.y) + (Ax == 2 ? 0.0 : B.z * B.z));
	return R / double(P.Bolts.size());
}

const WheelNut& WheelNutOf(const Place& P)
{
	const double R = StudCircle(P);
	for (const WheelNut& N : WheelNuts)
		if (R <= N.UpTo) return N;
	return WheelNuts[sizeof(WheelNuts) / sizeof(WheelNuts[0]) - 1];
}

uint32_t Teardown::BoltsOut(const std::string& Id) const
{
	const auto It = Unbolted.find(Id);
	return It == Unbolted.end() ? 0u : It->second;
}

bool Teardown::Loose(const Place& P) const
{
	return P.Fixing == EFixing::Hand || (!P.Bolts.empty() && BoltsOut(P.Id) == AllOut(P));
}

bool Teardown::LiftsOffHinges(const Place& P) const
{
	return (P.Drawn == EDrawn::Bonnet || P.Drawn == EDrawn::Lid) && P.bHinged && IsOpen(P.Id);
}

bool Teardown::BonnetOpen() const
{
	if (!Reg) return false;
	bool bHasBonnet = false;
	for (const Place& P : Reg->Places)
		if (P.Drawn == EDrawn::Bonnet || P.Drawn == EDrawn::Lid)
		{
			bHasBonnet = true;
			if (IsOpen(P.Id)) return true;
		}
	return !bHasBonnet && bCabUp;
}

std::vector<std::string> Teardown::InTheWay(const Place& P) const
{
	std::vector<std::string> Out;
	for (const std::string& Id : P.Under)
		if (!IsGone(Id) && Reg && Reg->Find(Id)) Out.push_back(Id);
	if (Reg)
		for (const Place& Q : Reg->Places)
		{
			if (IsGone(Q.Id) || Has(Out, Q.Id)) continue;
			// (What hangs on a place it goes in instead of hangs on it too: the fan on either engine.)
			bool bOn = Has(Q.On, P.Id);
			for (const std::string& I : P.Instead) bOn = bOn || Has(Q.On, I);
			if (bOn) Out.push_back(Q.Id);
		}
	return Out;
}

std::vector<std::string> Teardown::MountsGone(const Place& P) const
{
	std::vector<std::string> Out;
	for (const std::string& Id : P.On)
	{
		if (!IsGone(Id) || !Reg || !Reg->Find(Id)) continue;
		// (Something on her in its place does as well: the diesel engine for the fan to hang on.)
		bool bStood = false;
		for (const Place& Q : Reg->Places) bStood = bStood || (Has(Q.Instead, Id) && !IsGone(Q.Id));
		if (!bStood) Out.push_back(Id);
	}
	return Out;
}

ERefusal Teardown::Reach(const Place& P, std::vector<std::string>* Blocking) const
{
	// (Dead Iron: a tipping cab is both bonnet sides open; the Drover's cab parts are not worked while up:
	// vehicle.json "cab", set by Tools/vehicles/rebuild/drover_tilt_cab.py.)
	if (P.bCab && bCabUp) return ERefusal::CabTipped;
	const std::vector<std::string> Way = InTheWay(P);
	if (!Way.empty())
	{
		if (Blocking) *Blocking = Way;
		return ERefusal::InTheWay;
	}
	if (P.bOpen && !BonnetOpen()) return ERefusal::BonnetShut;
	return ERefusal::None;
}

bool Teardown::WheelFree(const Place& P) const
{
	if (P.Wheel < 0) return true;
	if (!Jacked.count(P.Wheel)) return false;
	return size_t(P.Wheel) >= WheelLoad.size() || WheelLoad[size_t(P.Wheel)] < Tune.WheelFree;
}

double Teardown::BoltTime() const
{
	return Tune.BoltTime[0] + (Tune.BoltTime[1] - Tune.BoltTime[0]) * DeadIronSim::Clamp(Age, 0.0, 1.0);
}

ERefusal Teardown::CanTurn(const std::string& Id, ETool Tool) const
{
	const Place* P = Reg ? Reg->Find(Id) : nullptr;
	if (!P) return ERefusal::NoSuchPart;
	if (IsGone(Id)) return ERefusal::AlreadyOff;
	if (ToolFor(*P) == ETool::None || P->Bolts.empty()) return ERefusal::NoBolt;
	if (Tool != ToolFor(*P)) return ERefusal::WrongTool;
	return Reach(*P);
}

std::vector<BoltMark> Teardown::Workable(ETool Tool) const
{
	std::vector<BoltMark> Out;
	if (!Reg || Tool == ETool::None) return Out;
	for (const Place& P : Reg->Places)
	{
		if (CanTurn(P.Id, Tool) != ERefusal::None) continue;
		const uint32_t Mask = BoltsOut(P.Id);
		const uint32_t Short = SlackOf(P.Id);
		for (int I = 0; I < int(P.Bolts.size()) && I < 32; ++I) Out.push_back({P.Id, I, ((Mask >> I) & 1u) != 0, ((Short >> I) & 1u) != 0});
	}
	return Out;
}

std::vector<BoltMark> Teardown::Blocked(ETool Tool) const
{
	std::vector<BoltMark> Out;
	if (!Reg || Tool == ETool::None) return Out;
	for (const Place& P : Reg->Places)
	{
		if (IsGone(P.Id) || P.Bolts.empty() || ToolFor(P) != Tool) continue;
		const ERefusal R = CanTurn(P.Id, Tool);
		if (R != ERefusal::InTheWay && R != ERefusal::BonnetShut && R != ERefusal::CabTipped) continue;
		const uint32_t Mask = BoltsOut(P.Id);
		for (int I = 0; I < int(P.Bolts.size()) && I < 32; ++I)
			if (!((Mask >> I) & 1u)) Out.push_back({P.Id, I, false, false});
	}
	return Out;
}

std::string Teardown::Names(const std::vector<std::string>& Ids) const
{
	// Her labels, small first letter; a left and right pair of one thing said once: "the left and right
	// headlamps". (Only where the plural is plain: "Left windscreen half" stays as two.)
	std::vector<std::string> L;
	for (const std::string& Id : Ids)
	{
		const Place* Q = Reg ? Reg->Find(Id) : nullptr;
		std::string S = Q && !Q->Label.empty() ? Q->Label : Id;
		if (!S.empty()) S[0] = char(std::tolower((unsigned char)S[0]));
		// "Brake drum, front left" reads "front left brake drum"; "Headlamp bulb, left" "left headlamp bulb".
		const size_t Comma = S.find(", ");
		if (Comma != std::string::npos) S = S.substr(Comma + 2) + " " + S.substr(0, Comma);
		L.push_back(S);
	}
	auto Side = [](const std::string& S, const char* W) { return S.rfind(W, 0) == 0 ? S.substr(std::string(W).size()) : std::string(); };
	auto Plain = [](const std::string& X) {
		if (X.empty() || X.find(',') != std::string::npos) return false;
		const char E = X.back();
		return E != 's' && E != 'x' && E != 'f' && E != 'h' && E != 'y';
	};
	std::vector<std::string> Out;
	std::vector<int> Count;   // parts in each
	std::vector<bool> Used(L.size(), false);
	for (size_t I = 0; I < L.size(); ++I)
	{
		if (Used[I]) continue;
		Used[I] = true;
		const std::string X = Side(L[I], "left ");
		const std::string Y = Side(L[I], "right ");
		const std::string Thing = !X.empty() ? X : Y;
		bool bPair = false;
		if (Plain(Thing))
			for (size_t J = I + 1; J < L.size() && !bPair; ++J)
				if (!Used[J] && ((!X.empty() && Side(L[J], "right ") == X) || (!Y.empty() && Side(L[J], "left ") == Y)))
				{
					Used[J] = true;
					bPair = true;
				}
		Out.push_back(bPair ? "the left and right " + Thing + "s" : "the " + L[I]);
		Count.push_back(bPair ? 2 : 1);
	}
	// A long list (the engine's fittings) names the first three and counts the rest.
	int More = 0;
	if (Out.size() > 4)
	{
		for (size_t I = 3; I < Out.size(); ++I) More += Count[I];
		Out.resize(3);
	}
	std::string S;
	for (size_t I = 0; I < Out.size(); ++I)
	{
		if (I > 0) S += I + 1 == Out.size() && !More ? " and " : ", ";
		S += Out[I];
	}
	if (More) S += " and " + std::to_string(More) + " more parts";
	return S;
}

std::string Teardown::FirstStep(ERefusal R, const std::vector<std::string>& Blocking) const
{
	switch (R)
	{
	case ERefusal::CabTipped: return "lower the cab first";
	case ERefusal::BonnetShut: return "open the bonnet first";
	case ERefusal::MountsGone:
		return Blocking.empty() ? "" : "fit " + Names(Blocking) + " first";
	case ERefusal::InTheWay:
	case ERefusal::SlotTaken:
	case ERefusal::InsteadOn:
	{
		if (Blocking.empty()) return "";
		// Each tool once: "(screwdriver)", "(screwdriver, torque wrench)"; "(by hand)" if none takes one.
		bool bScrews = false, bBolts = false, bHand = false;
		for (const std::string& Id : Blocking)
		{
			const Place* Q = Reg ? Reg->Find(Id) : nullptr;
			const ETool T = Q ? ToolFor(*Q) : ETool::None;
			bScrews = bScrews || T == ETool::Screwdriver;
			bBolts = bBolts || T == ETool::Spanner;
			bHand = bHand || T == ETool::None;
		}
		// What can come off now named first, so the line starts with the next step.
		std::vector<std::string> Order;
		for (int Pass = 0; Pass < 2; ++Pass)
			for (const std::string& Id : Blocking)
			{
				const Place* Q = Reg ? Reg->Find(Id) : nullptr;
				const bool bNow = Q && Reach(*Q) == ERefusal::None;
				if (bNow == (Pass == 0)) Order.push_back(Id);
			}
		std::string Tools;
		if (bScrews) Tools += "screwdriver";
		if (bBolts) Tools += std::string(Tools.empty() ? "" : ", ") + "torque wrench";
		if (bHand && Tools.empty()) Tools = "by hand";
		return "remove " + Names(Order) + " first" + (Tools.empty() ? "" : " (" + Tools + ")");
	}
	default: return "";
	}
}

std::string Teardown::WhyBlocked(const std::string& Id) const
{
	const Place* P = Reg ? Reg->Find(Id) : nullptr;
	if (!P || IsGone(Id)) return "";
	std::vector<std::string> Way;
	return FirstStep(Reach(*P, &Way), Way);
}

namespace
{
void SetBit(std::map<std::string, uint32_t>& M, const std::string& Id, int I, bool bOn)
{
	const auto It = M.find(Id);
	const uint32_t Was = It == M.end() ? 0u : It->second;
	const uint32_t Now = bOn ? (Was | (1u << I)) : (Was & ~(1u << I));
	if (Now) M[Id] = Now;
	else if (It != M.end()) M.erase(It);
}
} // namespace

ERefusal Teardown::TurnBolt(const std::string& Id, int I, bool bOut, ETool Tool, double Nm)
{
	const ERefusal R = CanTurn(Id, Tool);
	if (R != ERefusal::None) return R;
	const Place* P = Reg->Find(Id);
	if (I < 0 || size_t(I) >= P->Bolts.size()) return ERefusal::NoBolt;
	const uint32_t Was = BoltsOut(Id);
	const uint32_t Now = bOut ? (Was | (1u << I)) : (Was & ~(1u << I));
	if (Now == Was) return ERefusal::NoBolt;
	if (Now) Unbolted[Id] = Now;
	else Unbolted.erase(Id);
	// (Out, or in to its torque: not slack. In short of it with the torque wrench: slack.)
	const bool bShort = !bOut && Tool == ETool::Spanner && Nm >= 0.0 && Nm < TorqueShort * SpecTorque(*P);
	SetBit(Slack, Id, I, bShort);
	return ERefusal::None;
}

ERefusal Teardown::Tighten(const std::string& Id, int I, double Nm)
{
	const ERefusal R = CanTurn(Id, ETool::Spanner);
	if (R != ERefusal::None) return R;
	const Place* P = Reg->Find(Id);
	if (I < 0 || size_t(I) >= P->Bolts.size() || ((BoltsOut(Id) >> I) & 1u)) return ERefusal::NoBolt;
	if (Nm >= TorqueShort * SpecTorque(*P)) SetBit(Slack, Id, I, false);
	return ERefusal::None;
}

ERefusal Teardown::CanTakeOff(const std::string& Id, bool bCrane, std::vector<std::string>* Blocking) const
{
	const Place* P = Reg ? Reg->Find(Id) : nullptr;
	if (!P) return ERefusal::NoSuchPart;
	if (IsGone(Id)) return ERefusal::AlreadyOff;
	const ERefusal R = Reach(*P, Blocking);
	if (R != ERefusal::None) return R;
	if (!Loose(*P) && !LiftsOffHinges(*P)) return ERefusal::BoltsIn;
	if (!WheelFree(*P)) return ERefusal::NotJacked;
	if (!bCrane && P->Mass > Tune.HandMost) return ERefusal::TooHeavy;
	return ERefusal::None;
}

ERefusal Teardown::TakeOff(const std::string& Id, bool bCrane)
{
	const ERefusal R = CanTakeOff(Id, bCrane);
	if (R != ERefusal::None) return R;
	Gone.push_back(Id);
	Unbolted.erase(Id);
	Slack.erase(Id);
	Opened.erase(Id);
	return ERefusal::None;
}

bool Teardown::Strip(const std::string& Id)
{
	if (!Reg || !Reg->Find(Id) || IsGone(Id)) return false;
	Gone.push_back(Id);
	Unbolted.erase(Id);
	Slack.erase(Id);
	Opened.erase(Id);
	return true;
}

ERefusal Teardown::CanFit(const std::string& FromKind, const std::string& Id, std::vector<std::string>* Blocking) const
{
	const Place* P = Reg ? Reg->Find(Id) : nullptr;
	if (!P) return ERefusal::NoSuchPart;
	// (A body part goes back only on her own kind's place. Catalogue parts that fit across kinds by
	// their tags, Dead Iron sim/catalogue.ts, are not ported yet. A vehicle upgrade goes on any kind
	// that has its place: the place is only there where her fitting point takes it.)
	// (A spark or glow plug, `swap`, goes in any of her holes for one, whatever kind it came off: Docs/SparkPlugs.md.)
	if (FromKind != Reg->Kind && P->Upgrade.empty() && P->Swap.empty()) return ERefusal::WrongKind;
	if (!IsGone(Id)) return ERefusal::NotOff;
	if (!P->Upgrade.empty() && !P->Ballast && Reg->UpgradeAllowanceKg >= 0 && Reg->UpgradeMass(Gone) + P->Mass > Reg->UpgradeAllowanceKg + 1e-9)
		return ERefusal::OverAllowance;
	if (!P->Slot.empty())
		for (const Place& Q : Reg->Places)
			if (&Q != P && Q.Slot == P->Slot && !IsGone(Q.Id))
			{
				if (Blocking) *Blocking = {Q.Id};
				return ERefusal::SlotTaken;
			}
	// (Docs/DieselConversion.md) One of a pair in one place at a time, and only the fuel her engine takes.
	for (const std::string& I : P->Instead)
		if (Reg->Find(I) && !IsGone(I))
		{
			if (Blocking) *Blocking = {I};
			return ERefusal::InsteadOn;
		}
	for (const Place& Q : Reg->Places)
		if (Has(Q.Instead, P->Id) && !IsGone(Q.Id))
		{
			if (Blocking) *Blocking = {Q.Id};
			return ERefusal::InsteadOn;
		}
	if (!P->Fuel.empty())
	{
		const std::string Fuel = Reg->FuelOn(Gone);
		if (!Fuel.empty() && Fuel != P->Fuel) return ERefusal::WrongFuel;
	}
	const ERefusal R = Reach(*P, Blocking);
	if (R != ERefusal::None) return R;
	if (P->Wheel >= 0 && !Jacked.count(P->Wheel)) return ERefusal::NotJacked;
	const std::vector<std::string> Missing = MountsGone(*P);
	if (!Missing.empty())
	{
		if (Blocking) *Blocking = Missing;
		return ERefusal::MountsGone;
	}
	return ERefusal::None;
}

ERefusal Teardown::Fit(const std::string& FromKind, const std::string& Id)
{
	const ERefusal R = CanFit(FromKind, Id);
	if (R != ERefusal::None) return R;
	Gone.erase(std::remove(Gone.begin(), Gone.end(), Id), Gone.end());
	const Place* P = Reg->Find(Id);
	// (A bonnet or lid drops back onto its hinges, their bolts in, as it lifted off: LiftsOffHinges.)
	const bool bHinges = P->bHinged && (P->Drawn == EDrawn::Bonnet || P->Drawn == EDrawn::Lid);
	if (bHinges) Unbolted.erase(Id);
	else if (P->Fixing != EFixing::Hand && !P->Bolts.empty()) Unbolted[Id] = AllOut(*P);
	Slack.erase(Id);
	return ERefusal::None;
}

std::string Teardown::SwapInto(const std::string& Id, const V3* Near) const
{
	const Place* P = Reg ? Reg->Find(Id) : nullptr;
	if (!P || P->Swap.empty()) return Id;
	if (!Near && IsGone(Id)) return Id;
	std::string Best;
	double BestD = 1e30;
	for (const Place& Q : Reg->Places)
	{
		if (Q.Swap != P->Swap || !IsGone(Q.Id)) continue;
		const double D = Near ? (Q.Pivot - *Near).Length() : double(&Q - &Reg->Places[0]);
		if (D < BestD)
		{
			BestD = D;
			Best = Q.Id;
		}
	}
	return Best;
}

bool Teardown::SetEngine(const std::string& EngineId)
{
	const Place* E = Reg ? Reg->Find(EngineId) : nullptr;
	if (!E || !Reg->IsEngine(*E)) return false;
	auto Off = [this](const std::string& Id) {
		if (!IsGone(Id)) Gone.push_back(Id);
		Unbolted.erase(Id);
		Slack.erase(Id);
		Opened.erase(Id);
	};
	auto On = [this](const std::string& Id) {
		Gone.erase(std::remove(Gone.begin(), Gone.end(), Id), Gone.end());
		Unbolted.erase(Id);
		Slack.erase(Id);
	};
	for (const Place& P : Reg->Places)
	{
		bool bWant = false;
		if (Reg->IsEngine(P)) bWant = P.Id == EngineId;
		else if (!P.Fuel.empty() && P.Upgrade.empty()) bWant = P.Fuel == E->Fuel;
		else continue;
		if (bWant) On(P.Id);
		else Off(P.Id);
	}
	return true;
}

bool Teardown::SetOpen(const std::string& Id, bool bOpen)
{
	const Place* P = Reg ? Reg->Find(Id) : nullptr;
	if (!P || !P->bHinged || IsGone(Id)) return false;
	const bool bWas = Opened.count(Id) > 0;
	if (bWas == bOpen) return false;
	if (bOpen) Opened.insert(Id);
	else Opened.erase(Id);
	return true;
}

bool Teardown::AnyLoose() const
{
	for (const auto& KV : Unbolted)
		if (KV.second && !IsGone(KV.first)) return true;
	for (const auto& KV : Slack)
		if (KV.second && !IsGone(KV.first)) return true;
	return false;
}
} // namespace DeadIronWorkshop
