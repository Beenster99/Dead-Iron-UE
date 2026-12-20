#include "Wreck/JobSheet.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "Vehicle/Ground.h"
#include "Vehicle/SimJson.h"

namespace DeadIronWreck
{
namespace
{
const double G = 9.81;
const double Pi = 3.14159265358979323846;
// Ground types (Tools/map/ground_types.py, Docs/GroundTypes.md).
const int TypeBog = 4, TypeBoulder = 6, TypeCrag = 7, TypeBurn = 8, TypeWater = 13;

#if defined(__GNUC__) || defined(__clang__)
std::string Say(const char* Fmt, ...) __attribute__((format(printf, 1, 2)));   // (MSVC has no such check)
#endif
std::string Say(const char* Fmt, ...)
{
	char Buf[320];
	va_list A;
	va_start(A, Fmt);
	std::vsnprintf(Buf, sizeof Buf, Fmt, A);
	va_end(A);
	return Buf;
}

const Hauler* KindOf(const std::vector<Hauler>& Fleet, const std::string& Kind)
{
	for (const Hauler& H : Fleet)
		if (H.Kind == Kind) return &H;
	return nullptr;
}
} // namespace

bool ReadHauler(const std::string& Path, const std::string& Kind, Hauler& Out, std::string* Error)
{
	using DeadIronSim::Json;
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	Out = Hauler();
	Out.Kind = Kind;
	Out.Name = J.Str("name", Kind);
	Out.Mass = J.Num("mass");
	if (const Json* W = J.Get("winch"); W && W->IsObject()) Out.WinchPull = W->Num("pull");
	if (const Json* D = J.Get("deck"); D && D->IsObject())
	{
		Out.bDeck = true;
		Out.DeckCapacity = D->Num("capacity", 8000);
		Out.DeckStop = D->Num("stop", 2.15);
		Out.DeckTail = D->Num("tail", 7.3);
		Out.DeckOverhang = D->Num("overhang", 0.4);
	}
	Out.bTrailer = J.Get("trailer") && J.Get("trailer")->IsObject();
	Out.bTracked = J.Bool("tracked");
	// Its length behind its leading axle, the shorter way round (nose first: its tail behind the front axle; tail
	// first: its nose behind the middle of its rear axles).
	const Json* Ax = J.Get("axles");
	const Json* Body = J.Get("body");
	const Json* Rub = Body ? Body->Get("rub") : nullptr;
	const Json* Ends = Rub ? Rub->Get("ends") : nullptr;
	if (Ax && Ends)
	{
		const Json* F = Ax->Get("front");
		const Json* R = Ax->Get("rear");
		const Json* R2 = Ax->Get("rear2");
		const double Fz = F ? F->Num("z") : 0.0;
		const double Rz = R ? (R2 && R2->IsObject() ? (R->Num("z") + R2->Num("z")) / 2 : R->Num("z")) : 0.0;
		Out.Behind = std::min(Ends->At(1) - Fz, Rz - Ends->At(0));
	}
	return true;
}

bool DeckTakes(const Hauler& Lorry, const Hauler& Truck, double MassNow, std::string* Why)
{
	auto No = [&](const std::string& W) {
		if (Why) *Why = W;
		return false;
	};
	if (!Lorry.bDeck) return No("no deck");
	if (Truck.bTracked) return No("it runs on tracks");
	const double M = MassNow > 0 ? MassNow : Truck.Mass;
	if (M > Lorry.DeckCapacity + 1e-6) return No(Say("too heavy for its deck (%.1f t; it takes %.1f t)", M / 1000, Lorry.DeckCapacity / 1000));
	if (Lorry.DeckStop + Truck.Behind - (Lorry.DeckTail + Lorry.DeckOverhang) > 1e-6)
		return No(Say("too long for its deck (%.1f m past its tail)", Lorry.DeckStop + Truck.Behind - Lorry.DeckTail));
	return true;
}

void JobTuning::Read(const DeadIronSim::Json& J)
{
	Step = J.Num("step", Step);
	RollK = J.Num("rollK", RollK);
	SlideK = J.Num("slideK", SlideK);
	SoftK = J.Num("softK", SoftK);
	SinkK = J.Num("sinkK", SinkK);
	Spare = J.Num("spare", Spare);
	Block = J.Num("block", Block);
	PlanksFrom = J.Num("planksFrom", PlanksFrom);
	PlankLength = J.Num("plankLength", PlankLength);
	BogSoft = J.Num("bogSoft", BogSoft);
	SteepDeg = J.Num("steepDeg", SteepDeg);
	TooSteepDeg = J.Num("tooSteepDeg", TooSteepDeg);
	BankM = J.Num("bankM", BankM);
	AnchorWithin = J.Num("anchorWithin", AnchorWithin);
	OnSideDeg = J.Num("onSideDeg", OnSideDeg);
	MostWay = J.Num("mostWay", MostWay);
}

bool JobTuning::LoadFile(const std::string& Path, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	Read(J);
	return true;
}

JobSheet MakeJobSheet(const JobSite& Site, const std::vector<Hauler>& Fleet, const DeadIronSim::ITerrain* Ground, const JobTuning& T)
{
	JobSheet S;
	const Hauler* Me = KindOf(Fleet, Site.Kind);
	const double Mass = Site.MassNow > 0 ? Site.MassNow : (Me ? Me->Mass : 0.0);

	// ---- The way in: from the track's nearest point to it, in steps.
	double Soft = 0.0;
	if (Ground)
	{
		Soft = std::clamp(Ground->Softness(Site.X, Site.Z), 0.0, 1.0);
		if (Site.bWay)
		{
			const double Dx = Site.X - Site.WayX, Dz = Site.Z - Site.WayZ;
			const double Len = std::min(std::sqrt(Dx * Dx + Dz * Dz), T.MostWay);
			S.OffTrackM = Len;
			S.BelowTrackM = Ground->Height(Site.WayX, Site.WayZ) - Ground->Height(Site.X, Site.Z);
			const int N = std::max(1, int(std::ceil(Len / T.Step)));
			const double Ux = Len > 0 ? Dx / std::sqrt(Dx * Dx + Dz * Dz) : 0, Uz = Len > 0 ? Dz / std::sqrt(Dx * Dx + Dz * Dz) : 0;
			double Hw = Ground->Height(Site.WayX, Site.WayZ);
			for (int I = 1; I <= N; ++I)
			{
				const double D = Len * I / N, X = Site.WayX + Ux * D, Z = Site.WayZ + Uz * D, H = Ground->Height(X, Z);
				const double Seg = Len / N;
				S.SteepestDeg = std::max(S.SteepestDeg, std::atan2(std::fabs(H - Hw), Seg) * 180.0 / Pi);
				Hw = H;
				const int Ty = Ground->GroundType(X, Z);
				if (Ty == TypeBog || Ground->Softness(X, Z) >= T.BogSoft) S.BogM += Seg;
				if (Ty == TypeBurn) S.bBurn = true;
				if (Ty == TypeWater) S.bWater = true;
				if (Ty == TypeBoulder || Ty == TypeCrag) S.bRock = true;
			}
		}
		std::vector<DeadIronSim::Obstacle> Near;
		Ground->ObstaclesNear(Site.X, Site.Z, T.AnchorWithin, Near);
		for (const DeadIronSim::Obstacle& O : Near)
			if (O.R >= 0.1) ++S.Anchors;
	}

	// ---- The pull: its drag over the ground (rolling or dragged, soft, sunk) and its weight up the bank, the whole
	// way to the track at the steepest pitch on the way.
	const bool bRolls = Site.bWheelsTurn && Site.WheelsOff == 0 && Site.L != Lie::Fire;
	const bool bOnSide = std::fabs(Site.RollDeg) >= T.OnSideDeg;
	double Share = (bRolls && !bOnSide ? T.RollK : T.SlideK) + T.SoftK * Soft + T.SinkK * std::max(Site.SinkM, 0.0);
	const double Pitch = (S.BelowTrackM > 0.5 ? S.SteepestDeg : 0.0) * Pi / 180.0;
	S.PullN = Mass * G * (Share * std::cos(Pitch) + std::sin(Pitch));

	// ---- Who carries it home.
	if (Me)
		for (const Hauler& H : Fleet)
			if (H.bDeck && H.Kind != Site.Kind && DeckTakes(H, *Me, Mass)) S.CarryKinds.push_back(H.Kind);
	// (Best first: the smallest deck that takes it, so the big lorry isn't sent for a little one.)
	std::sort(S.CarryKinds.begin(), S.CarryKinds.end(), [&](const std::string& A, const std::string& B) {
		return KindOf(Fleet, A)->DeckCapacity < KindOf(Fleet, B)->DeckCapacity;
	});
	if (!S.CarryKinds.empty())
	{
		const Hauler* H = KindOf(Fleet, S.CarryKinds[0]);
		S.CarryOn = H->bTrailer ? Say("on the %s, towed", H->Name.c_str()) : Say("on the %s", H->Name.c_str());
		if (bRolls && !bOnSide) S.CarryOn += Say(", or tow it home on its own wheels");
	}
	else if (bRolls && !bOnSide)
		S.CarryOn = "tow it home on its own wheels (no deck takes it)";
	else
		S.CarryOn = "no deck takes it and it won't roll: drag it to the track on the winch, then get its wheels turning";

	// ---- Whose winch is up to it: the lightest kind (it gets in and out easiest) whose pull is enough, alone or
	// through a snatch block.
	std::vector<const Hauler*> Winches;
	for (const Hauler& H : Fleet)
		if (H.WinchPull > 0 && !H.bTrailer && H.Kind != Site.Kind) Winches.push_back(&H);
	std::sort(Winches.begin(), Winches.end(), [](const Hauler* A, const Hauler* B) { return A->Mass < B->Mass; });
	const double Need = S.PullN * T.Spare;
	const Hauler *Straight = nullptr, *Doubled = nullptr;
	for (const Hauler* H : Winches)
	{
		if (!Straight && H->WinchPull >= Need) Straight = H;
		if (!Doubled && H->WinchPull * T.Block >= Need) Doubled = H;
		if (H->WinchPull >= Need) S.WinchKinds.push_back(H->Kind);
	}
	if (Straight && Doubled && Doubled != Straight && Doubled->Mass < Straight->Mass)
	{
		S.WinchWith = Say("the %s's winch through a snatch block (or the %s's straight)", Doubled->Name.c_str(), Straight->Name.c_str());
		S.Kit.push_back("snatch block");
	}
	else if (Straight)
		S.WinchWith = Say("the %s's winch", Straight->Name.c_str());
	else if (Doubled)
	{
		S.WinchWith = Say("the %s's winch through a snatch block", Doubled->Name.c_str());
		S.Kit.push_back("snatch block");
	}
	else
		S.WinchWith = "no one winch is up to it: two winches, or a block and a second truck as anchor";

	// ---- The kit.
	if (Site.bLog) S.Kit.push_back("tree strap for the fallen tree across it (winch it off first)");
	if (S.BelowTrackM >= T.BankM || S.SteepestDeg >= T.TooSteepDeg || !Site.bWay || Site.L == Lie::Trees)
		S.Kit.push_back(S.Anchors > 0 ? "tree strap and block (pull round from the trees or rocks by it)" : "ground anchor or a second truck (nothing near it to anchor to)");
	if (S.BogM >= T.PlanksFrom)
	{
		// (A pair under the wheels that drive, or two pairs leapfrogged over a long stretch.)
		S.Planks = S.BogM > 4 * T.PlankLength ? 4 : 2;
		S.Kit.push_back(Say("planks (%d, leapfrogged), for %.0f m of bog on the way in", S.Planks, S.BogM));
	}
	if (Site.SinkM > 0.1 || Site.L == Lie::Buried) S.Kit.push_back(Say("shovel: it is sunk %.0f cm, dig it out before you pull", Site.SinkM * 100));
	if (bOnSide) S.Kit.push_back("lifting bag to stand it on its wheels");
	S.Kit.push_back("kinetic rope and ratchet straps");
	if (Site.PartsApart > 0) S.Kit.push_back(Say("room on the deck or a trailer for %d pieces lying round it", Site.PartsApart));

	// ---- The way in.
	if (Site.bWay)
	{
		S.WayIn.push_back(S.OffTrackM < 15 ? Say("right by the track") : Say("%.0f m off the track", S.OffTrackM));
		if (S.BelowTrackM >= T.BankM) S.WayIn.push_back(Say("%.0f m below the track: down a bank", S.BelowTrackM));
		else if (S.BelowTrackM <= -T.BankM) S.WayIn.push_back(Say("%.0f m above the track", -S.BelowTrackM));
		if (S.SteepestDeg >= T.TooSteepDeg) S.WayIn.push_back(Say("too steep to drive (%.0f deg): winch it up", S.SteepestDeg));
		else if (S.SteepestDeg >= T.SteepDeg) S.WayIn.push_back(Say("steep in places (%.0f deg)", S.SteepestDeg));
		if (S.BogM > 0.5) S.WayIn.push_back(Say("%.0f m of bog", S.BogM));
		if (S.bBurn) S.WayIn.push_back("crosses a burn");
		if (S.bWater) S.WayIn.push_back("open water on the way");
		if (S.bRock) S.WayIn.push_back("rocky");
	}
	else
		S.WayIn.push_back("no track near it");

	// ---- Its lie.
	switch (Site.L)
	{
	case Lie::Barn: S.Notes.push_back("in a shed: it comes out of the open front only"); break;
	case Lie::Trees: S.Notes.push_back("in the trees: a straight pull may not be there"); break;
	case Lie::Buried: S.Notes.push_back("sunk to its axles"); break;
	case Lie::Sections: S.Notes.push_back("someone has had a go at it: pieces lie round about"); break;
	case Lie::Fire: S.Notes.push_back("burnt out: no tyres, it won't roll"); break;
	case Lie::Flood: S.Notes.push_back("flooded: its engine is full of water, don't try to start it"); break;
	default: break;
	}
	if (Site.Job == "edge") S.Notes.push_back("over the edge");
	if (Site.WheelsOff > 0) S.Notes.push_back(Say("%d wheel%s off", Site.WheelsOff, Site.WheelsOff == 1 ? "" : "s"));
	else if (!Site.bWheelsTurn && Site.L != Lie::Fire) S.Notes.push_back("its wheels won't turn");
	if (bOnSide) S.Notes.push_back("on its side");
	return S;
}

std::vector<std::string> JobSheetLines(const JobSheet& S)
{
	std::vector<std::string> L;
	L.push_back("Job sheet");
	L.push_back("Carry: " + S.CarryOn);
	L.push_back(Say("Winch: %s (pull %.1f t)", S.WinchWith.c_str(), S.PullN / 1000.0 / G));
	for (const std::string& K : S.Kit) L.push_back("Bring: " + K);
	std::string W;
	for (const std::string& X : S.WayIn) W += (W.empty() ? "" : ", ") + X;
	if (!W.empty()) L.push_back("Way in: " + W);
	for (const std::string& N : S.Notes) L.push_back("Note: " + N);
	return L;
}
} // namespace DeadIronWreck
