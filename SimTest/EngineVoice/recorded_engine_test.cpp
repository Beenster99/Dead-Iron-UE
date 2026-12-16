// Every truck's engine from the person's own recordings (Sim/TruckSound/RecordedEngine, Tools/sound/make_recorded_engines.py):
// the plan from the real Data/Sounds/Engines/engines.json and its files, held to the person's rules (11 Dec 2026):
// every vehicle covered, louder up the revs, deeper for bigger engines, knock and tap behind, the battery-to-catch phase
// different each start and each kind.
#include "simtest.h"

#include "TruckSound/Pieces.h"
#include "TruckSound/RecordedEngine.h"
#include "Vehicle/SimJson.h"

#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace DeadIronSim;

namespace
{
double Rms(const std::vector<float>& S)
{
	double E = 0;
	for (float V : S) E += double(V) * V;
	return 10 * std::log10(E / std::max<size_t>(1, S.size()) + 1e-20);
}

// A kind's engine idle and governed revs, and its mass, from its sim file.
bool KindEngine(const std::string& Kind, double& Idle, double& Max, double& Mass)
{
	Json J;
	if (!Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", J)) return false;
	const Json* E = J.Get("engine");
	if (!E || !E->IsObject()) return false;
	Idle = E->Num("idleRpm", 0);
	Max = E->Num("maxRpm", 0);
	Mass = J.Num("mass", 0);
	return Idle > 0 && Max > Idle;
}
} // namespace

int main()
{
	std::string Err;
	SIMTEST_SECTION("The plan from the real Data/Sounds/Engines/engines.json");
	Json J;
	SIMTEST_CHECK(Json::ParseFile("Data/Sounds/Engines/engines.json", J, &Err), ("engines.json reads " + Err).c_str());
	std::vector<std::string> Errors;
	const RecordedEngines E = ReadRecordedEngines(J, &Errors);
	for (const std::string& Why : Errors) std::printf("  %s\n", Why.c_str());
	SIMTEST_CHECK(Errors.empty() && E.Valid(), "it reads with no errors");
	SIMTEST_CHECK(E.Sets.count("lr101") && E.Sets.count("scout"), "both of the person's recorded engines are sets: the LR101 and the Scout");
	SIMTEST_NEAR(E.CrankRpm, 165, 20, "a healthy crank is the engine model's (155-175 rpm on every kind)");

	SIMTEST_SECTION("Every set's files are there, 48 kHz, the lengths written");
	std::set<std::string> Names;
	for (const auto& [Name, S] : E.Sets)
	{
		for (const auto& L : S.Bed.Loops) Names.insert(L.Name);
		for (const auto& C : S.Cranks) Names.insert(C.Name);
		for (const auto& C : S.Catches) Names.insert(C.Name);
		Names.insert(S.Bed.Stop);
		Names.insert(S.Bed.Stall);
		SIMTEST_CHECK(S.Bed.Loops.size() == 4, (Name + ": its idle and three rev loops").c_str());
		SIMTEST_CHECK(S.Cranks.size() == 5, (Name + ": five crank speeds").c_str());
		SIMTEST_CHECK(S.Cranks.front().Speed <= 0.5, (Name + ": its slowest crank is a flat battery's (half speed or less)").c_str());
		std::set<std::string> When;
		for (const auto& C : S.Catches) When.insert(C.When);
		SIMTEST_CHECK(When.count("hot") && When.count("warm") && When.count("cold"), (Name + ": a hot, a warm and a cold catch").c_str());
		SIMTEST_CHECK(!S.Bed.Stop.empty() && !S.Bed.Stall.empty(), (Name + ": a stop and a stall").c_str());
		// The idle: a long take on the first sets (the person heard a short loop repeating, 11 Dec); on the sets made from
		// the person's own mixes (14 Dec) the loop THEY chose in the clip mixer, at least 1.5 s, played two-headed.
		const bool bTheirs = Name != "lr101" && Name != "scout";
		SIMTEST_CHECK(S.Bed.Loops.front().Seconds >= (bTheirs ? 1.5 : 5.0), (Name + ": the idle is a long take or the person's own chosen loop, not a short one heard repeating").c_str());
		// A catch is only its firing, blending straight into the idle: the person (15 Dec), "as soon as the engine has
		// caught please blend through to the idle - otherwise we get these ghost revs from the recording".
		if (bTheirs)
			for (const auto& C : S.Catches)
				SIMTEST_CHECK(C.Seconds <= 1.3, (C.Name + ": only the firing, none of the recording's own revs after it").c_str());
		// Louder up the revs (the person: "higher revs equals higher amplitude"), baked into the loops.
		std::vector<double> Level;
		for (const auto& L : S.Bed.Loops)
		{
			std::vector<float> W;
			double Rate = 0;
			if (ReadWav16("Data/Sounds/Engines/" + L.Name + ".wav", W, Rate)) Level.push_back(Rms(W));
		}
		bool bRising = Level.size() == S.Bed.Loops.size();
		for (size_t I = 1; bRising && I < Level.size(); ++I) bRising = Level[I] >= Level[I - 1] - 0.5;
		SIMTEST_CHECK(bRising, (Name + ": each rev loop is at least as loud as the one below").c_str());
		// (Plain RMS, bass and all: the maker levels by how loud it sounds, about +10 dB idle to top; by RMS the bassy idle
		// reads nearer, about +5.5.)
		SIMTEST_CHECK(Level.size() == 4 && Level.back() - Level.front() >= 5, (Name + ": the top loop is 5 dB (RMS) or more over the idle").c_str());
	}
	if (!E.Knock.Name.empty()) Names.insert(E.Knock.Name);
	if (!E.Tap.Name.empty()) Names.insert(E.Tap.Name);
	for (const std::string& N : Names)
	{
		std::vector<float> W;
		double Rate = 0;
		const bool bRead = ReadWav16("Data/Sounds/Engines/" + N + ".wav", W, Rate);
		SIMTEST_CHECK(bRead && Rate == 48000.0, ("there, 48 kHz: " + N).c_str());
	}
	for (const auto& [Name, S] : E.Sets)
	{
		for (const auto& L : S.Bed.Loops)
		{
			std::vector<float> W;
			double Rate = 0;
			SIMTEST_CHECK(ReadWav16("Data/Sounds/Engines/" + L.Name + ".wav", W, Rate) && std::fabs(W.size() / Rate - L.Seconds) < 0.05,
				("its length is the one written: " + L.Name).c_str());
		}
		for (const auto& C : S.Catches)
		{
			std::vector<float> W;
			double Rate = 0;
			SIMTEST_CHECK(ReadWav16("Data/Sounds/Engines/" + C.Name + ".wav", W, Rate) && std::fabs(W.size() / Rate - C.Seconds) < 0.05,
				("its length is the one written: " + C.Name).c_str());
		}
	}

	SIMTEST_SECTION("Knock and tap sit behind the engine");
	SIMTEST_CHECK(!E.Knock.Name.empty() && !E.Tap.Name.empty(), "a knock and a tap layer");
	SIMTEST_CHECK(E.Knock.Db <= -12 && E.Tap.Db <= -12, "both at least 12 dB under the engine");

	SIMTEST_SECTION("Every truck plays one, deeper the bigger it is, through every loop on the way up");
	struct MP { double Mass, Pitch; std::string Set; };
	std::vector<MP> MassPitch;
	for (const std::string& Kind : SimTest::KindsOf({"truck", "tracked", "swimmer"}))
	{
		const RecordedKind* K = E.KindOf(Kind);
		SIMTEST_CHECK(K != nullptr, ("it has a recorded engine: " + Kind).c_str());
		double Idle = 0, Max = 0, Mass = 0;
		if (!K || !KindEngine(Kind, Idle, Max, Mass)) continue;
		const RecordedSet& S = *E.SetOf(*K);
		MassPitch.push_back({Mass, K->Pitch, K->Set});
		const double AtIdle = SetRpm(S, Idle, Idle, Max), AtTop = SetRpm(S, Max, Idle, Max);
		SIMTEST_NEAR(AtIdle, S.IdleRpm, 1, ("at its idle, the recording's idle: " + Kind).c_str());
		SIMTEST_CHECK(AtTop > S.TopRpm(), ("at its governed top, past the top loop: " + Kind).c_str());
		SIMTEST_NEAR(LoopRate(S, *K, 0, AtIdle), K->Pitch, 1e-6, ("idling, the idle loop plays at its depth: " + Kind).c_str());
		const double TopRate = LoopRate(S, *K, S.Bed.Loops.size() - 1, AtTop, 0, 9);
		SIMTEST_CHECK(TopRate > 0.6 && TopRate <= 1.6, ("flat out, the top loop plays inside 0.6-1.6x: " + Kind).c_str());
		double Last = 0;
		bool bUp = true;
		for (double R = Idle; R <= Max; R += 25)
		{
			const double Now = SetRpm(S, R, Idle, Max);
			bUp = bUp && Now >= Last;
			Last = Now;
		}
		SIMTEST_CHECK(bUp, ("its revs only ever rise in the recording's terms: " + Kind).c_str());
	}
	bool bDeeper = true;
	for (const auto& A : MassPitch)
		for (const auto& B : MassPitch)
			if (A.Set == B.Set && A.Mass > B.Mass * 1.5 && A.Pitch > B.Pitch) bDeeper = false;   // (one set: pitch means the same)
	SIMTEST_CHECK(bDeeper && MassPitch.size() >= 2, "a truck half as heavy again never sounds higher than a lighter one on the same recordings");

	SIMTEST_SECTION("The battery-to-catch phase: crank by the model's speed, catch by her coolant, each start its own");
	const RecordedSet& L = E.Sets.at("lr101");
	std::vector<double> W;
	CrankWeights(L, 1.0, W);
	double Sum = 0;
	for (double V : W) Sum += V * V;
	SIMTEST_NEAR(Sum, 1.0, 1e-6, "a healthy crank's loops at equal power");
	CrankWeights(L, 80.0 / E.CrankRpm, W);
	SIMTEST_CHECK(W[0] > 0.5, "a flat battery's 80 rpm crank is mostly the slowest, labouring loop");
	CrankWeights(L, 130.0 / E.CrankRpm, W);
	SIMTEST_CHECK(W[0] < 0.1 && W.back() < 0.1, "a weak battery's 130 rpm is a middle speed");
	SIMTEST_CHECK(L.Catches[PickCatch(L, 5, 0.3)].When == "cold", "a frosty morning: the cold catch (its fast idle)");
	SIMTEST_CHECK(L.Catches[PickCatch(L, 45, 0.3)].When == "warm", "warm: the warm catch");
	SIMTEST_CHECK(L.Catches[PickCatch(L, 85, 0.3)].When == "hot", "hot: the quick hot catch");
	DeadIronV3::Rand R(7);
	const RecordedKind& A = *E.KindOf("ranger");
	std::set<long> Seen;
	double Lo = 9, Hi = 0;
	for (int I = 0; I < 50; ++I)
	{
		const StartJitter Jt = RollStart(A, R);
		Seen.insert(std::lround(Jt.Pitch * 10000));
		Lo = std::min(Lo, Jt.Pitch);
		Hi = std::max(Hi, Jt.Pitch);
		SIMTEST_CHECK(Jt.Gain > 0.88 && Jt.Gain < 1.13 && std::fabs(Jt.CrankPitch - 1) < 0.031, "a start differs only a little");
	}
	SIMTEST_CHECK(Seen.size() > 40 && Hi - Lo > 0.015, "fifty starts are fifty a little different");
	DeadIronV3::Rand R1(9), R2(9);
	const StartJitter Ja = RollStart(*E.KindOf("ranger"), R1), Jb = RollStart(*E.KindOf("colossus"), R2);
	SIMTEST_CHECK(Ja.Pitch != Jb.Pitch || Ja.CrankPitch != Jb.CrankPitch, "two kinds on one set lean their own ways");

	SIMTEST_SECTION("A bad file is told");
	Json Bad;
	Json::Parse(R"({"sets": {"x": {"idle_rpm": 800, "loops": [{"name": "a", "rpm": 900}, {"name": "b", "rpm": 800}]}}, "kinds": {"k": {"set": "x"}}})", Bad);
	std::vector<std::string> BadErr;
	const RecordedEngines E2 = ReadRecordedEngines(Bad, &BadErr);
	SIMTEST_CHECK(!E2.Valid() && BadErr.size() >= 2, "loops out of order: the set is left out, and so is its kind");
	return SimTest::Finish("recorded_engine_test");
}
