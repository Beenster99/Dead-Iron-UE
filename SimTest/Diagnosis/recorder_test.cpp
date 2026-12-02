// Tests fill themselves in (Docs/Diagnosis.md "The fault-finding board", stage D2): for every kind, every
// fault she can have and every symptom it shows under, a card worked as players would, doing each test the
// board asks on the truck itself: the multimeter on her terminals, a look in the bowl, at the starter, in the
// tank, round her tyres, the bleed screw open and the primer worked, and the key held with the meter on (the
// recorder, Sim/Diagnosis/Recorder.h, writes those answers); anything else is typed from what the test shows.
// Every written answer must be the one the solver's observer gives, every card must still be found, and the
// flat batteries on the Ranger must be found with no typed answer at all. Run from the repository root.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <random>
#include <set>
#include <string>

#include "Diagnosis/Chart.h"
#include "Diagnosis/Observe.h"
#include "Diagnosis/Recorder.h"
#include "Prompts/PromptPick.h"
#include <cctype>
#include "Fix/Faults.h"
#include "Fix/Service.h"
#include "Vehicle/EngineModel.h"
#include "simtest.h"
#include "charts_load.h"

using namespace DeadIronDiagnosis;

namespace
{
std::vector<std::string> Kinds()
{
	std::vector<std::string> Out;
	for (const auto& E : std::filesystem::directory_iterator("Data/Sim/Vehicles"))
	{
		const std::string N = E.path().filename().string();
		if (E.path().extension() == ".json" && N[0] != '_') Out.push_back(E.path().stem().string());
	}
	std::sort(Out.begin(), Out.end());
	return Out;
}

std::vector<std::string> UpgradesOf(const Suspect& S)
{
	std::vector<std::string> Out;
	for (const std::string& N : S.Needs)
		if (Lower(N).rfind("upgrade:", 0) == 0) Out.push_back(N.substr(8, N.find('|') == std::string::npos ? std::string::npos : N.find('|') - 8));   // (any-of: the first)
	return Out;
}

// A truck on the bench as the game finds one: stood (cold, stopped by the knob, in good order), then the fault dealt.
Bench Dealt(const BenchKind& K, const std::string& Fault, const std::vector<std::string>& Upgrades, uint32_t Seed)
{
	Bench B = K.New();
	B.Upgrades = Upgrades;
	std::mt19937 Rng(Seed);
	std::uniform_real_distribution<double> U(0, 1);
	auto R = [&]() { return U(Rng); };
	DeadIronFix::DealCondition(B.T, B.F, *B.Fix, "stuck", R);
	if (!Fault.empty())
		if (const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(Fault)) F->Deal(B.T, B.F, *B.Fix, R);
	B.T.Systems.Volts = DeadIronSim::RestVolts(*B.Spec, B.T.Systems);
	B.Run(1);
	return B;
}

// What a player doing the test the board asks writes onto the card, or nothing if it's a test the recorder
// doesn't see (typed by hand).
std::vector<Recorded> DoTest(const std::string& Check, const Bench& B0)
{
	if (Check == "volts-rest") return ReadAt("terminals", B0);
	if (Check == "bowl") return ReadAt("bowl", B0);
	if (Check == "starter-damp") return ReadAt("starter", B0);
	if (Check == "tank") return ReadAt("tank", B0);
	if (Check == "tyres-look") return ReadAt("tyres", B0);
	if (Check == "plug-look" || Check == "glow-test")
	{
		// Every plug out of her in turn, looked at in the hand.
		if (!B0.HasEngine()) return {};
		PlugWatch W;
		std::vector<Recorded> Out;
		for (int c = 0; c < B0.Spec->Engine.Cylinders && Out.empty(); c++)
		{
			const std::string Slot = Check == "plug-look" ? DeadIronSim::PlugPlace(c) : DeadIronSim::GlowPlace(c);
			W.Out(*B0.Spec, Slot, B0.T.FaultIn(Slot.c_str(), "fouled") > 0.5, B0.T.FaultIn(Slot.c_str(), "burnt") > 0.5, Out);
		}
		return Out;
	}
	if (Check == "bleed")
	{
		if (!B0.HasEngine() || B0.Petrol()) return {};
		Bench B = B0;
		B.F.bBonnetOpen = true;
		DeadIronFix::SetBleed(B.T, B.F, true);
		DeadIronFix::EBleed Last = DeadIronFix::EBleed::Nothing;
		for (int k = 0; k < 3; k++) Last = DeadIronFix::PrimerStroke(*B.Fix, B.T, B.F, 1);
		return {Bled(Last)};
	}
	if (Check == "crank" || Check == "smoke-crank" || Check == "volts-crank")
	{
		if (!B0.HasEngine()) return {};
		// The key held as a player holds it (the choke out on a cold petrol), the meter on her terminals.
		Bench B = B0;
		CrankWatch W;
		std::vector<Recorded> Out;
		B.T.Master = true;
		B.T.Gear = 0;
		B.T.Starter = true;
		B.T.Stop = B.Petrol() && B.ChokeOut();
		const double Dt = 1.0 / 60;
		for (int k = 0; k < 6 * 60 && !B.T.Engine.Running; k++)
		{
			B.Run(Dt);
			if (B.Petrol()) B.T.Stop = B.ChokeOut();
			W.Step(*B.Spec, *B.Fix, B.T, true, true, Dt, Out);
		}
		B.T.Starter = false;
		for (int k = 0; k < 10 * 60 && Out.empty(); k++)
		{
			if (B.Petrol()) B.T.Stop = B.ChokeOut();
			B.Run(Dt);
			W.Step(*B.Spec, *B.Fix, B.T, false, true, Dt, Out);
		}
		return Out;
	}
	if (B0.HasEngine())
	{
		// The engine's (D3): a test tool held on a part of her (Recorder.h PartTest), or her parts out in the hand.
		static const char* Tools[] = {"", "sparkTester", "timingLight", "oilGauge", "compressionTester", "listeningRod", "thermometer", "spanner", "feelerGauges", "multimeter"};
		static const char* Slots[] = {"lead0", "plug0", "glow0", "injector0", "coil", "distCap", "distributor", "engine", "fan", "oilPump", "oilFilter", "reliefValve",
									  "cylinderHead", "sump", "rockerCover", "waterPump", "exhaust", "hoseTop", "hoseBottom", "thermostat", "radiator", "fanBelt",
									  "intakeHose", "fuelLine", "points", "condenser"};
		for (const char* Tool : Tools)
			for (const char* Slot : Slots)
			{
				const char* Place = PartTest(Tool, Slot);
				if (!Place) continue;
				std::vector<Recorded> R = ReadAt(Place, B0);
				if (!R.empty() && R[0].Check == Check) return R;
			}
		EnginePartWatch W;
		std::vector<Recorded> Out;
		std::vector<std::string> Off = {"airFilter", "intakeHose", "tankGauze", "oilFilter", "reliefValve", "oilPump", "condenser", "carburettor", "distCap", "rotor"};
		for (int c = 0; c < B0.Spec->Engine.Cylinders; c++)
		{
			if (B0.Spec->HasSlot("leads")) Off.push_back("lead" + std::to_string(c));
			if (B0.Spec->HasSlot("injectors")) Off.push_back("injector" + std::to_string(c));
		}
		for (const std::string& Slot : Off)
		{
			const bool bRow = Slot.rfind("lead", 0) == 0 || Slot.rfind("injector", 0) == 0;
			if ((!bRow && !B0.Spec->HasSlot(Slot.c_str())) || B0.T.IsGone(Slot.c_str())) continue;
			std::vector<Recorded> R;
			W.Out(*B0.Spec, Slot, [&](const char* F) { return B0.T.FaultIn(Slot.c_str(), F); }, R);
			for (const Recorded& Rc : R)
				if (Rc.Check == Check) Out.push_back(Rc);
			if (!Out.empty()) return Out;
		}
	}
	return {};
}
} // namespace

int main()
{
	Charts C;
	std::vector<std::string> Errors;
	SIMTEST_CHECK(LoadCharts("Data/Diagnosis", C, Errors), "the charts load");
	SIMTEST_SECTION("Cards worked by doing the tests on the truck");
	int Cards = 0, Found = 0, ByTests = 0, Written = 0, Typed = 0, Disagree = 0;
	bool bFlatRanger = false;
	for (const std::string& KindId : Kinds())
	{
		BenchKind K;
		if (!K.Load(KindId)) continue;
		Vehicle V;
		V.Kind = KindId;
		V.Spec = &K.Spec;
		uint32_t Seed = 7;
		for (const Suspect& S : C.Suspects)
		{
			const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(S.Fault);
			if (!F || !F->bModelled) continue;
			Vehicle VS = V;
			VS.Upgrades = UpgradesOf(S);
			if (!C.SuspectApplies(S, VS)) continue;
			const Bench B = Dealt(K, S.Fault, VS.Upgrades, Seed++);
			for (const std::string& Sy : S.Symptoms)
			{
				const Symptom* SyP = C.SymptomById(Sy);
				if (!SyP || !NeedsHold(SyP->Needs, VS)) continue;
				Cards++;
				Card Kd;
				Kd.Symptom = Sy;
				int CardTyped = 0;
				CardView View;
				for (int Step = 0; Step < 40; Step++)
				{
					View = Evaluate(C, Kd, VS);
					if (View.State != ECardState::Asking || !View.Next) break;
					const Check& Ch = *View.Next;
					// The test done: every answer it writes goes on the card (one test can answer several).
					const std::vector<Recorded> R = DoTest(Ch.Id, B);
					bool bGot = false;
					for (const Recorded& Rc : R)
					{
						const Observer O = Observers().Find(Rc.Check);
						const std::string Want = O ? O(B) : std::string();
						if (Want != Rc.Answer)
						{
							Disagree++;
							std::printf("  %s %s: the test wrote %s=%s, the observer says %s\n", KindId.c_str(), S.Fault.c_str(), Rc.Check.c_str(), Rc.Answer.c_str(), Want.c_str());
						}
						Given G;
						G.Check = Rc.Check;
						G.Answer = Rc.Answer;
						G.Who = "test";
						G.bByTest = true;
						if (!Kd.AnswerTo(Rc.Check) || Rc.Check == Ch.Id) Kd.Give(G);
						Written++;
						if (Rc.Check == Ch.Id) bGot = true;
					}
					if (bGot) continue;
					const Observer O = Observers().Find(Ch.Id);
					const std::string A = O ? O(B) : std::string();
					if (A.empty())
					{
						Kd.Skip(Ch.Id);
						continue;
					}
					Given G;
					G.Check = Ch.Id;
					G.Answer = A;
					G.Who = "player";
					Kd.Give(G);
					CardTyped++;
					Typed++;
				}
				const bool bOk = View.State == ECardState::Found && View.Found == &S;
				if (bOk) Found++;
				else std::printf("  %s, %s from '%s': not found with the tests' answers (state %d, found %s)\n", KindId.c_str(), S.Fault.c_str(), Sy.c_str(), int(View.State), View.Found ? View.Found->Fault.c_str() : "-");
				if (bOk && CardTyped == 0) ByTests++;
				if (bOk && CardTyped == 0 && KindId == "ranger" && S.Fault == "flatBatteries") bFlatRanger = true;
			}
		}
	}
	std::printf("  %d cards: %d found, %d with no typed answer at all; %d answers written by tests, %d typed\n", Cards, Found, ByTests, Written, Typed);
	SIMTEST_CHECK(Disagree == 0, "every answer a test writes is the one the solver's observer gives");
	SIMTEST_CHECK(Found == Cards, "every card is still found with the tests writing their answers");
	SIMTEST_CHECK(bFlatRanger, "the Ranger's flat batteries are found with no typed answer");
	SIMTEST_CHECK(ByTests > 20, "plenty of cards are solved by the tests alone");

	SIMTEST_SECTION("The board says how each test writes itself in");
	{
		int Missing = 0, Strays = 0;
		std::set<std::string> Ids;
		for (const Check& Ch : C.Checks) Ids.insert(Ch.Id);
		for (const char* Id : {"volts-rest", "volts-crank", "crank", "smoke-crank", "tank", "bleed", "bowl", "starter-damp", "tyres-look", "plug-look", "glow-test", "bar-turn",
							   // (the engine's, D3)
							   "spark-coil", "timing-light", "oil-gauge", "compression", "listen-bottom", "listen-top", "listen-pump", "listen-exhaust",
							   "hose-feel", "radiator-bubbles", "belt-give", "hose-look", "intake-look", "crack-flow", "points-look", "condenser-test",
							   "air-filter-look", "gauze-look", "oil-filter-look", "relief-look", "oil-pump-look", "carb-strip", "dist-look", "lead-look",
							   "injector-bench"})
		{
			if (!TestOnHer(Id)) Missing++;
			if (!Ids.count(Id)) Strays++;
		}
		SIMTEST_CHECK(Missing == 0, "every check a test writes has its words for the board");
		SIMTEST_CHECK(Strays == 0, "and every one of them is a check on the charts");
		SIMTEST_CHECK(!TestOnHer("winch-slip"), "a check answered by hand has none");
	}

	SIMTEST_SECTION("Every step on the board can be done in the game");
	{
		// (The person, 2 Dec 2026: "there is no point in giving advice which cant then be enacted in the game".)
		// Each check is written in by a test the recorder sees (TestOnHer), by looking at a machine's part
		// (Fix/DIMachineLook), or answered by hand after working the winch or crane, which the game has.
		const std::set<std::string> Machine = {"track-lying", "track-sag", "sprocket-teeth", "hub-heat", "pto-shaft", "winch-drum", "cable-strands",
											   "ram-look", "legs-drop", "drawbar-play", "plug-pins", "air-hiss", "kit-fuse"};
		const std::set<std::string> ByHand = {"winch-slip", "crane-hold", "crane-lift"};
		std::string Undoable;
		for (const Check& Ch : C.Checks)
			if (!TestOnHer(Ch.Id) && !Machine.count(Ch.Id) && !ByHand.count(Ch.Id)) Undoable += " " + Ch.Id;
		SIMTEST_CHECK(Undoable.empty(), ("every check has a way to be done (none for:" + Undoable + ")").c_str());
		// Nothing asked for that the game hasn't got: a mate, a tape, a straight edge, a bar, a feel of the hand.
		std::string Asks;
		for (const Check& Ch : C.Checks)
		{
			std::string A = " " + Ch.Ask + " ";
			for (char& X : A) X = char(std::tolower((unsigned char)X));
			for (const char* Bad : {" a mate", " tape", "straight edge", " bar ", "rating plate", " feel "})
				if (A.find(Bad) != std::string::npos) Asks += " " + Ch.Id + "(" + Bad + ")";
		}
		SIMTEST_CHECK(Asks.empty(), ("no step asks for what the game hasn't got (" + Asks + ")").c_str());
		// The aimed tests name real checks, and each tool is one the board names for it (or bare hands).
		std::set<std::string> Ids;
		for (const Check& Ch : C.Checks) Ids.insert(Ch.Id);
		std::string Strays;
		for (const AimTest& A : AimTests())
		{
			std::string P = A.Place;
			SIMTEST_CHECK(P.rfind("check:", 0) == 0, ("an aimed test reads checks: " + P).c_str());
			P = P.substr(6) + ",";
			for (size_t At = 0, N; (N = P.find(',', At)) != std::string::npos; At = N + 1)
			{
				const std::string Id = P.substr(At, N - At);
				if (!Ids.count(Id) || !TestOnHer(Id.c_str())) Strays += " " + Id;
			}
		}
		SIMTEST_CHECK(Strays.empty(), ("every aimed test names a check with its words (" + Strays + ")").c_str());
		SIMTEST_CHECK(PartTest("torch", "sump") && std::string(PartTest("torch", "sump")) == "check:under,drip-where", "the torch under her sump");
		SIMTEST_CHECK(PartTest("", "trackRodEnd1") && std::string(PartTest("", "trackRodEnd1")) == "check:rod-ends", "a hand on a track rod end");
		SIMTEST_CHECK(!PartTest("torch", "trackRodEnd1"), "but not the torch there");
		BenchKind K;
		std::string Why;
		if (K.Load("ranger", &Why))
		{
			Bench B = K.New();
			std::vector<Recorded> R = ReadAt("check:under,drip-where", B);
			SIMTEST_CHECK(!R.empty(), "the torch's look reads an answer");
			for (const Recorded& Rc : R) SIMTEST_CHECK(Rc.Check == "under" || Rc.Check == "drip-where", ("only the checks it names: " + Rc.Check).c_str());
		}
	}

	SIMTEST_SECTION("The driving tests write themselves in when they're really done");
	{
		BenchKind K;
		std::string Why;
		SIMTEST_CHECK(K.Load("ranger", &Why), "the ranger loads");
		Bench B = K.New();
		DriveWatch W;
		std::vector<Recorded> Out;
		const double Dt = 1.0 / 30;
		auto Hold = [&](double For) { for (double t = 0; t < For; t += Dt) W.Step(B, Dt, Out); };
		auto Wrote = [&](const char* Id) {
			for (const Recorded& R : Out)
				if (R.Check == Id) return true;
			return false;
		};
		B.T.Engine.Running = true;
		B.T.Speed = 0;
		B.T.Handbrake = false;
		Hold(0.5);
		B.T.Handbrake = true;
		Hold(0.1);
		SIMTEST_CHECK(Wrote("handbrake-hold"), "the handbrake pulled on");
		B.T.Brake = 0.6;
		B.T.Gear = 1;
		Hold(1.0);
		SIMTEST_CHECK(!Wrote("in-gear"), "a second in gear isn't the test yet");
		Hold(1.5);
		SIMTEST_CHECK(Wrote("in-gear"), "held in gear on the brakes");
		B.T.Brake = 1.0;
		B.T.Gear = std::max(1, int(B.Spec->Gearbox.Gears.size()) - 2);
		B.T.Throttle = 1.0;
		Hold(2.5);
		SIMTEST_CHECK(Wrote("stall-test"), "the stall test");
		SIMTEST_CHECK(Wrote("pedal-feel"), "the pedal pushed hard, stood still");
		B.T.Throttle = 0;
		B.T.Brake = 0;
		B.T.Gear = 0;
		for (int k = 0; k < 6; k++)
		{
			B.T.Steer = (k % 2) ? 0.5 : -0.5;
			Hold(0.1);
		}
		SIMTEST_CHECK(Wrote("wheel-play"), "the steering wheel rocked to and fro");
		B.T.Handbrake = false;
		B.T.Gear = 1;
		B.T.Throttle = 0.4;
		Hold(2.5);
		SIMTEST_CHECK(Wrote("drive"), "driven off in first");
		B.T.Gear = 3;
		B.T.Speed = 6;
		B.T.Throttle = 0.8;
		Hold(0.2);
		B.T.Throttle = 0;
		Hold(0.1);
		SIMTEST_CHECK(Wrote("overrun"), "the throttle let off in third");
		const size_t Before = Out.size();
		B.T.Engine.Running = false;
		B.T.Gear = 0;
		B.T.Speed = 0;
		Hold(3);
		SIMTEST_CHECK(Out.size() == Before, "standing idle writes nothing more");
	}

	SIMTEST_SECTION("A tool and a part named in any case (a packaged game's names)");
	SIMTEST_CHECK(PartTest("Multimeter", "Condenser") && std::string(PartTest("Multimeter", "Condenser")) == "condenser", "the meter on her condenser, spelt with capitals");
	SIMTEST_CHECK(PartTest("SPARKTESTER", "Plug2") && std::string(PartTest("SPARKTESTER", "Plug2")) == "spark", "the spark tester on a plug, any case");
	SIMTEST_CHECK(!PartTest("multimeterx", "condenser") && !PartTest("multimeter", "condenserx"), "but not another name");

	SIMTEST_SECTION("The torque wrench on the crank pulley turns the engine by hand (no bar to buy)");
	{
		// (The person, 2 Dec 2026: "fault finder says put a bar on its crank - where is the bar and where is the crank".)
		SIMTEST_CHECK(PartTest("spanner", "fanBelt") && std::string(PartTest("spanner", "fanBelt")) == "crankturn", "the torque wrench on the fan belt's pulley");
		SIMTEST_CHECK(!PartTest("", "fanBelt") || std::string(PartTest("", "fanBelt")) != "crankturn", "a bare hand there feels the belt instead");
		int Seen = 0;
		for (const char* Kind : {"ranger", "scout", "colossus"})
		{
			BenchKind K;
			std::string Why;
			if (!K.Load(Kind, &Why)) continue;
			Bench B = K.New();
			std::vector<Recorded> R = ReadAt("crankturn", B);
			SIMTEST_CHECK(R.size() == 1 && R[0].Check == "bar-turn" && R[0].Answer == "turns", (std::string(Kind) + ": a sound engine turns").c_str());
			B.T.SetFault("engine", "seized", 1);
			R = ReadAt("crankturn", B);
			SIMTEST_CHECK(R.size() == 1 && R[0].Answer == "locked", (std::string(Kind) + ": a seized one won't budge").c_str());
			++Seen;
		}
		SIMTEST_CHECK(Seen == 3, "three kinds tried");
	}

	SIMTEST_SECTION("The board's words say \"it\" for the truck, as the board draws them (never she or her)");
	{
		// (The person's rule: a vehicle is "it". The charts keep their words; the panel and the chart draw them
		// through DeadIronPrompts::ItNotHer.)
		std::vector<std::string> Lines;
		for (const Symptom& S : C.Symptoms) Lines.insert(Lines.end(), {S.Title, S.Say});
		for (const Check& Ch : C.Checks)
		{
			Lines.insert(Lines.end(), {Ch.Ask, Ch.Why});
			if (const char* On = TestOnHer(Ch.Id)) Lines.push_back(On);
			for (const Answer& A : Ch.Answers) Lines.insert(Lines.end(), {A.Say, A.Short});
		}
		for (const Suspect& S : C.Suspects) Lines.insert(Lines.end(), {S.Name, S.Part});
		int Left = 0;
		std::string First;
		for (const std::string& L : Lines)
		{
			std::string W = " " + DeadIronPrompts::ItNotHer(L) + " ";
			for (char& Ch : W) Ch = char(std::isalpha((unsigned char)Ch) || Ch == '\'' ? std::tolower((unsigned char)Ch) : ' ');
			for (const char* Bad : {" she ", " her ", " hers ", " she's ", " herself "})
				if (W.find(Bad) != std::string::npos)
				{
					if (First.empty()) First = L;
					++Left;
				}
		}
		SIMTEST_CHECK(Left == 0, ("no she or her left once drawn (first: " + First + ")").c_str());
	}

	SIMTEST_SECTION("A tap of the key says nothing");
	{
		BenchKind K;
		K.Load("ranger");
		Bench B = Dealt(K, "flatBatteries", {}, 3);
		CrankWatch W;
		std::vector<Recorded> Out;
		B.T.Master = true;
		B.T.Starter = true;
		for (int k = 0; k < 30; k++)
		{
			B.Run(1.0 / 60);
			W.Step(*B.Spec, *B.Fix, B.T, true, false, 1.0 / 60, Out);
		}
		B.T.Starter = false;
		for (int k = 0; k < 300; k++)
		{
			B.Run(1.0 / 60);
			W.Step(*B.Spec, *B.Fix, B.T, false, false, 1.0 / 60, Out);
		}
		SIMTEST_CHECK(Out.empty(), "half a second on the key writes nothing");
	}
	return SimTest::Finish("recorder_test");
}
