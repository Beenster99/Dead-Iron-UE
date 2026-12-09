// The workshop's plain C++: Dead Iron's parts register rules on the real export (Data/Vehicles), the
// paint and blast finish (Torque Shed's paint job plus blasting), and the spray/blast coverage (Torque
// Shed's spray job) on a test plate and on a real part's mesh.
#include <functional>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "simtest.h"
#include <cstdio>
#include <iterator>
#include <fstream>
#include "Workshop/Coverage.h"
#include "Workshop/Finish.h"
#include "Workshop/Threads.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Glb.h"
#include "Workshop/PartsRegister.h"
#include "Workshop/TorqueWrench.h"
#include "Workshop/WorkMap.h"
#include "Workshop/HoldPose.h"
#include "Workshop/FinePaint.h"

using namespace DeadIronWorkshop;
using DeadIronSim::V3;

namespace
{
// What Tools/vehicles/ancillaries.py cuts out of her engine's and her frame's meshes as parts of their own.
// (Her six glow plugs too, Docs/SparkPlugs.md: screwed into her head, out before the engine comes out.)
// (D3L, Docs/OilLeaks.md: her engine's pieces that seal oil come off it too, the rocker cover first.)
const char* const EngineFittings[] = {"injection", "fuelPump", "fuelFilter", "charging", "fan", "glow0", "glow1", "glow2", "glow3", "glow4", "glow5", "sumpPlug",
	"rockerCover", "cylinderHead", "oilFilter", "sump"};
const char* const Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "sixty", "thane"};

bool Has(const std::vector<std::string>& L, const std::string& S) { return std::find(L.begin(), L.end(), S) != L.end(); }

// The engine's smaller parts (Docs/EngineFaults.md: air filter, hoses, belt, pumps...) off her, every
// one that can come off now (a few passes: her plug leads before her plugs' cap, her belt before her pump).
int StripEngineParts(Teardown& T, const Register& R)
{
	int N = 0;
	for (int Pass = 0; Pass < 4; Pass++)
		for (const Place& P : R.Places)
			if (P.Maker == "engine_parts" && !T.IsGone(P.Id))
			{
				for (size_t I = 0; I < P.Bolts.size(); ++I) T.TurnBolt(P.Id, int(I), true, ToolFor(P));
				N += T.TakeOff(P.Id) == ERefusal::None;
			}
	return N;
}

// Everything that can come off her, off, by any means (all bolts out, bonnets open, every corner jacked
// and clear, a crane for the heavy ones), repeated until nothing more comes off. Returns the order.
std::vector<std::string> StripAll(Teardown& T)
{
	std::vector<std::string> Order;
	T.WheelLoad.assign(16, 0.0);
	for (int W = 0; W < 16; ++W) T.Jacked.insert(W);
	// (A tilt cab's own parts come off with it down, what is under it with it tipped: the Drover's.)
	for (bool bAny = true, bLast = true; bAny || bLast;)
	{
		bLast = bAny;
		T.bCabUp = !T.bCabUp;
		bAny = false;
		for (const Place& P : T.Reg->Places)
		{
			if (T.IsGone(P.Id)) continue;
			if (P.bHinged) T.SetOpen(P.Id, true);
			for (size_t I = 0; I < P.Bolts.size(); ++I) T.TurnBolt(P.Id, int(I), true, ToolFor(P));
			if (T.TakeOff(P.Id, true) == ERefusal::None)
			{
				Order.push_back(P.Id);
				bAny = true;
			}
		}
	}
	return Order;
}

void RegisterTests()
{
	SIMTEST_SECTION("Parts register: every kind reads");
	for (const char* K : Kinds)
	{
		Register R;
		std::string Err;
		const bool bOk = R.LoadFile(std::string("Data/Vehicles/") + K + "/vehicle.json", &Err);
		SIMTEST_CHECK(bOk, (std::string(K) + " vehicle.json reads " + Err).c_str());
		SIMTEST_CHECK(R.Kind == K, "its kind");
		SIMTEST_CHECK(!R.Shells.empty(), "it has a shell to paint");
		for (const Place& P : R.Places)
			for (const std::string& U : P.Under)
				if (!R.Find(U)) SIMTEST_CHECK(false, (std::string(K) + "." + P.Id + " under names a place it has").c_str());
	}

	SIMTEST_SECTION("The Drover's tilt cab (the person, 2026-12-07: climbing on top \"is a bit challenging, and daft\")");
	{
		Register D;
		SIMTEST_CHECK(D.LoadFile("Data/Vehicles/drover/vehicle.json"), "the Drover reads");
		SIMTEST_CHECK(D.bTiltCab && D.TiltDeg > 30.0 && D.TiltDeg < 70.0, "her cab tilts forward 30 to 70 degrees (vehicle.json tiltCab)");
		bool bCabPiece = false;
		for (const Fixed& F : D.Shells) bCabPiece = bCabPiece || F.Id == "cab";
		SIMTEST_CHECK(bCabPiece, "her cab floor, seats and dash are one piece of their own, `cab`, to turn with it");
		for (const char* Id : {"cabBack", "cabFront", "cabSideL", "cabSideR", "doorL", "doorR", "roof", "screenFrame", "mirrorL", "wiperL"})
			SIMTEST_CHECK(D.Find(Id) && D.Find(Id)->bCab, (std::string(Id) + " rides on her cab").c_str());
		SIMTEST_CHECK(D.Find("engine") && !D.Find("engine")->bCab && D.Find("grille") && !D.Find("grille")->bCab, "her engine and grille stay on the chassis");
		Teardown Tc;
		Tc.Start(D, 0.5);
		SIMTEST_CHECK(Tc.Reach(*D.Find("injection")) == ERefusal::BonnetShut, "cab down: her injection pump can't be got at");
		SIMTEST_CHECK(Tc.Reach(*D.Find("doorL")) == ERefusal::None || Tc.Reach(*D.Find("doorL")) == ERefusal::InTheWay, "cab down: her door is worked as ever");
		Tc.bCabUp = true;
		SIMTEST_CHECK(Tc.Reach(*D.Find("injection")) == ERefusal::None, "cab tipped: her injection pump is in reach");
		SIMTEST_CHECK(Tc.Reach(*D.Find("doorL")) == ERefusal::CabTipped, "cab tipped: her door waits till the cab is down");
		Register Rg;
		Rg.LoadFile("Data/Vehicles/ranger/vehicle.json");
		SIMTEST_CHECK(!Rg.bTiltCab, "a bonneted truck has no tilt cab");
	}

	Register R;
	R.LoadFile("Data/Vehicles/ranger/vehicle.json");
	SIMTEST_SECTION("Ranger: what she comes without");
	// (Her vehicle upgrades' places, Docs/VehicleUpgrades.md, are add-ons too: counted apart.)
	std::vector<std::string> Upgrades;
	for (const Place& P : R.Places)
		if (!P.Upgrade.empty()) Upgrades.push_back(P.Id);
	// (And the running gear's own parts, Docs/RunningGear.md: Tools/vehicles/running_parts.py's, each `swap`
	// "<family>_<size>": 6 at each of her 4 wheels, 2 half shafts, 2 track rod ends and 13 more; and her engine's
	// smaller parts, Docs/EngineFaults.md: Tools/vehicles/engine_parts.py's.)
	size_t Running = 0;
	for (const Place& P : R.Places)
		if (P.Swap.find('_') != std::string::npos) ++Running;
	int Small = 0;
	for (const Place& P : R.Places) Small += P.Maker == "engine_parts";
	SIMTEST_CHECK(Running == 41, "41 places of the running gear's parts");
	SIMTEST_CHECK(R.Places.size() - Upgrades.size() - Running - Small == 67, "67 places that come off (her running gear, her engine's four fittings, her fan, six glow plugs, her sump plug, the five pieces of her engine that seal oil and her two wipers among them)");
	// Her wipers (Docs/CabLightsWipers.md): one nut on each spindle, and each on the pane it wipes.
	for (const char* W : {"wiperL", "wiperR"})
	{
		const Place* P = nullptr;
		for (const Place& Q : R.Places)
			if (Q.Id == W) P = &Q;
		SIMTEST_CHECK(P && P->Bolts.size() == 1 && P->On.size() == 1 && P->On[0] == (std::string(W) == "wiperL" ? "screenL" : "screenR"), "her wiper on its spindle's one nut, on the pane it wipes");
	}
	SIMTEST_CHECK(Small == 17, "and her engine's 17 smaller parts (Docs/EngineFaults.md): air filter, hoses, belt, pumps, six injectors");
	const std::vector<std::string> Start = R.GoneAtStart();
	SIMTEST_CHECK(Has(Start, "snorkel") && Has(Start, "hoops") && Has(Start, "load") && Start.size() == 3 + Upgrades.size(), "snorkel (add-on), hoops and load (left off), and her upgrades");
	SIMTEST_NEAR(R.GoneMass(Start), 0.0, 1e-9, "her mass as she comes is her own");
	std::vector<std::string> WithSnorkel = {"hoops", "load"};
	WithSnorkel.insert(WithSnorkel.end(), Upgrades.begin(), Upgrades.end());
	SIMTEST_NEAR(R.GoneMass(WithSnorkel), -9.0, 1e-9, "a snorkel put on makes her 9 kg heavier");

	SIMTEST_SECTION("Ranger: the bolts a spanner lights up");
	{
		Teardown L;
		L.Start(R, 0.5);
		auto Marks = [&](ETool Tool, const char* Id, bool* AnyOut = nullptr)
		{
			int N = 0;
			for (const BoltMark& M : L.Workable(Tool))
				if (M.Place == Id)
				{
					++N;
					if (AnyOut && M.bOut) *AnyOut = true;
				}
			return N;
		};
		SIMTEST_CHECK(Marks(ETool::Spanner, "doorL") == 4, "all four of the door's bolts light up for the spanner");
		SIMTEST_CHECK(Marks(ETool::Screwdriver, "doorL") == 0, "none for the screwdriver");
		SIMTEST_CHECK(Marks(ETool::Spanner, "engine") == 0, "the engine's mounts don't: the bonnet top is over them");
		SIMTEST_CHECK(Marks(ETool::Spanner, "radiator") == 0, "nor the radiator's");
		SIMTEST_CHECK(L.CanTurn("engine", ETool::Spanner) == ERefusal::InTheWay, "the engine can't be got at yet");
		for (int I = 0; I < 4; ++I) L.TurnBolt("bonnetTop", I, true, ETool::Spanner);
		bool bOut = false;
		SIMTEST_CHECK(Marks(ETool::Spanner, "bonnetTop", &bOut) == 4 && bOut, "the bonnet top's bolts, out, still light up: to go back in");
		L.TakeOff("bonnetTop");
		SIMTEST_CHECK(Marks(ETool::Spanner, "bonnetTop") == 0, "nothing lit on a part that's off her");
		SIMTEST_CHECK(Marks(ETool::Spanner, "radiator") == 0, "the radiator's bolts not while her hoses are on it");
		L.SetOpen("bonnetL", true);
		for (const char* H : {"hoseTop", "hoseBottom"})
		{
			for (size_t I = 0; I < R.Find(H)->Bolts.size(); ++I) L.TurnBolt(H, int(I), true, ETool::Screwdriver);
			SIMTEST_CHECK(L.TakeOff(H) == ERefusal::None, (std::string(H) + " off").c_str());
		}
		L.SetOpen("bonnetL", false);
		SIMTEST_CHECK(Marks(ETool::Spanner, "radiator") == 4, "the radiator's bolts with the bonnet top and her hoses off");
		SIMTEST_CHECK(Marks(ETool::Spanner, "engine") == 0, "the engine's still not: her bonnet's shut");
		L.SetOpen("bonnetL", true);
		SIMTEST_CHECK(Marks(ETool::Spanner, "engine") == 0 && Marks(ETool::Spanner, "injection") == 3, "bonnet open: her engine's fittings light up, its own mounts not until they are off");
		StripEngineParts(L, R);
		for (const char* F : EngineFittings)
		{
			const Place* P = R.Find(F);
			for (size_t I = 0; I < P->Bolts.size(); ++I) L.TurnBolt(F, int(I), true, ETool::Spanner);
			L.TakeOff(F);
		}
		StripEngineParts(L, R);
		bOut = false;
		SIMTEST_CHECK(Marks(ETool::Spanner, "engine", &bOut) == 4 && !bOut, "her fittings off: the engine's four mounts light up, all in");
		int Screws = 0;
		bool bAllScrews = true;
		for (const BoltMark& M : L.Workable(ETool::Screwdriver))
		{
			++Screws;
			bAllScrews = bAllScrews && R.Find(M.Place)->Fixing == EFixing::Screws;
		}
		SIMTEST_CHECK(bAllScrews, "the screwdriver lights up only screws");
		SIMTEST_CHECK(L.Workable(ETool::None).empty(), "empty hands light nothing");
		(void)Screws;
	}

	SIMTEST_SECTION("Ranger: a door");
	Teardown T;
	T.Start(R, 0.5);
	SIMTEST_NEAR(T.BoltTime(), 1.75, 1e-9, "a bolt takes 1.75 s on a half-worn truck");
	SIMTEST_CHECK(T.CanTakeOff("cabSideL") == ERefusal::InTheWay, "her cab side won't come off with the door hung on it");
	SIMTEST_CHECK(T.CanTakeOff("doorL") == ERefusal::BoltsIn, "the door is bolted on");
	SIMTEST_CHECK(T.TurnBolt("doorL", 0, true, ETool::Screwdriver) == ERefusal::WrongTool, "not with the screwdriver");
	for (int I = 0; I < 3; ++I) SIMTEST_CHECK(T.TurnBolt("doorL", I, true, ETool::Spanner) == ERefusal::None, "a hinge bolt out");
	SIMTEST_CHECK(T.AnyLoose(), "a part on her has bolts out");
	SIMTEST_CHECK(T.CanTakeOff("doorL") == ERefusal::BoltsIn, "three of four out isn't enough");
	SIMTEST_CHECK(T.TurnBolt("doorL", 3, true, ETool::Spanner) == ERefusal::None, "the last bolt out");
	SIMTEST_CHECK(T.TakeOff("doorL") == ERefusal::None, "the door comes off");
	SIMTEST_NEAR(T.MassOff(), 28.0, 1e-9, "she is 28 kg lighter");
	std::vector<std::string> Way;
	SIMTEST_CHECK(T.CanTakeOff("cabSideL", false, &Way) == ERefusal::InTheWay && Has(Way, "mirrorL") && Has(Way, "roof") && !Has(Way, "doorL"),
		"her cab side still carries her mirror and roof");
	SIMTEST_CHECK(T.Fit("ranger", "doorL") == ERefusal::None, "the door goes back on");
	SIMTEST_CHECK(T.BoltsOut("doorL") == Teardown::AllOut(*R.Find("doorL")), "it goes on loose, every bolt out");
	for (int I = 0; I < 4; ++I) T.TurnBolt("doorL", I, false, ETool::Spanner);
	for (const char* W : {"wingL", "innerWingL"})
	{
		for (int I = 0; I < 3; ++I) T.TurnBolt(W, I, true, ETool::Spanner);
		SIMTEST_CHECK(T.TakeOff(W) == ERefusal::None, "a wing off, then the inner wing it hangs on");
	}
	SIMTEST_CHECK(T.CanFit("ranger", "wingL") == ERefusal::MountsGone, "the wing can't go back with nothing to hang on");
	SIMTEST_CHECK(T.Fit("scout", "innerWingL") == ERefusal::WrongKind, "a Scout's panel doesn't go on a Ranger");
	SIMTEST_CHECK(T.Fit("ranger", "innerWingL") == ERefusal::None, "inner wing back");
	for (int I = 0; I < 3; ++I) T.TurnBolt("innerWingL", I, false, ETool::Spanner);
	SIMTEST_CHECK(T.Fit("ranger", "wingL") == ERefusal::None, "then the wing on it");
	SIMTEST_CHECK(T.TurnBolt("innerWingL", 0, true, ETool::Spanner) == ERefusal::InTheWay, "the inner wing's bolts can't be got at under the wing");
	for (int I = 0; I < 3; ++I) T.TurnBolt("wingL", I, false, ETool::Spanner);
	SIMTEST_CHECK(!T.AnyLoose(), "all bolted up again");
	SIMTEST_NEAR(T.MassOff(), 0.0, 1e-9, "her own mass again");

	SIMTEST_SECTION("Ranger: engine and wheel");
	SIMTEST_CHECK(T.CanTakeOff("engine", true) == ERefusal::InTheWay, "the bonnet top is over the engine");
	for (int I = 0; I < 4; ++I) T.TurnBolt("bonnetTop", I, true, ETool::Spanner);
	// (Her bonnet top hangs on her grille and scuttle: neither is in its way.)
	SIMTEST_CHECK(T.TakeOff("bonnetTop") == ERefusal::None, "bonnet top off");
	std::vector<std::string> OnHer;
	int OnSmall = 0;
	if (T.CanTakeOff("engine", true, &OnHer) == ERefusal::InTheWay)
		for (const std::string& Id : OnHer) OnSmall += R.Find(Id)->Maker == "engine_parts";
	SIMTEST_CHECK(T.CanTakeOff("engine", true) == ERefusal::InTheWay && OnHer.size() - OnSmall == 15 && Has(OnHer, "sumpPlug") && Has(OnHer, "cylinderHead") && Has(OnHer, "sump") && Has(OnHer, "oilFilter") && Has(OnHer, "glow0") && Has(OnHer, "glow5") && Has(OnHer, "injection") && Has(OnHer, "fuelPump") && Has(OnHer, "fuelFilter") && Has(OnHer, "charging") && Has(OnHer, "fan"), "her injection pump, lift pump, fuel filter, dynamo, fan, glow plugs, sump plug, head, sump and oil filter are on her engine");
	SIMTEST_CHECK(T.CanTurn("injection", ETool::Spanner) == ERefusal::BonnetShut, "and they want her bonnet open");
	SIMTEST_CHECK(T.SetOpen("bonnetL", true), "the left side panel swung up");
	SIMTEST_CHECK(StripEngineParts(T, R) >= 10, "her engine's smaller parts off first (her water pump and belt wait for her fan)");
	double Fitted = 0;
	for (const char* F : EngineFittings)
	{
		const Place* P = R.Find(F);
		for (size_t I = 0; I < P->Bolts.size(); ++I) T.TurnBolt(F, int(I), true, ETool::Spanner);
		SIMTEST_CHECK(T.TakeOff(F) == ERefusal::None, (std::string(F) + " off by hand").c_str());
		Fitted += P->Mass;
	}
	SIMTEST_NEAR(Fitted, 28 + 2.5 + 1.5 + 12 + 5 + 6 * 0.04 + 0.08 + R.Find("rockerCover")->Mass + R.Find("cylinderHead")->Mass + R.Find("oilFilter")->Mass + R.Find("sump")->Mass, 1e-9,
		"49 kg of fittings (Dead Iron's catalogue weights), six glow plugs, her sump plug, and her rocker cover, head, oil filter and sump");
	StripEngineParts(T, R);
	SIMTEST_CHECK(T.CanFit("ranger", "charging") == ERefusal::None, "a fitting goes back while her engine is in");
	SIMTEST_CHECK(T.CanTakeOff("engine", true) == ERefusal::BoltsIn, "the engine mounts are still in");
	for (int I = 0; I < 4; ++I) T.TurnBolt("engine", I, true, ETool::Spanner);
	SIMTEST_CHECK(T.CanTakeOff("engine", false) == ERefusal::TooHeavy, "her block: not by hand");
	SIMTEST_CHECK(T.CanTakeOff("engine", true) == ERefusal::None, "on the crane's hook it comes out");
	for (int I = 0; I < 4; ++I) T.TurnBolt("wheel0", I, true, ETool::Spanner);
	SIMTEST_CHECK(T.CanTakeOff("wheel0") == ERefusal::NotJacked, "a wheel on the ground stays on");
	T.Jacked.insert(0);
	T.WheelLoad = {5000, 5000, 5000, 5000};
	SIMTEST_CHECK(T.CanTakeOff("wheel0") == ERefusal::NotJacked, "jacked but still carrying her");
	T.WheelLoad[0] = 50;
	SIMTEST_CHECK(T.TakeOff("wheel0") == ERefusal::None, "jacked clear, it comes off");

	SIMTEST_SECTION("Ranger: her running gear (Dead Iron UE: Tools/vehicles/running_gear.py)");
	{
		Teardown G;
		G.Start(R);
		G.WheelLoad.assign(4, 0.0);
		for (int W = 0; W < 4; ++W) G.Jacked.insert(W);
		auto Undo = [&](const char* Id) {
			const Place* P = R.Find(Id);
			for (size_t I = 0; I < P->Bolts.size(); ++I) G.TurnBolt(Id, int(I), true, ETool::Spanner);
		};
		auto DoUp = [&](const char* Id) {
			const Place* P = R.Find(Id);
			for (size_t I = 0; I < P->Bolts.size(); ++I) G.TurnBolt(Id, int(I), false, ETool::Spanner);
		};
		const Place* Axle = R.Find("axle1");
		SIMTEST_CHECK(Axle && Axle->Bolts.size() == 8 && Axle->bEye && Axle->Mass == 280, "her rear axle: eight U-bolt nuts, an eye for the hook, 280 kg");
		std::vector<std::string> Way;
		SIMTEST_CHECK(G.CanTurn("axle1", ETool::Spanner) == ERefusal::InTheWay, "her axle's nuts can't be got at with her wheels and shaft on it");
		SIMTEST_CHECK(G.CanTakeOff("axle1", true, &Way) == ERefusal::InTheWay && Way.size() == 3 && Has(Way, "wheel2") && Has(Way, "wheel3") && Has(Way, "shaft1"), "her wheels and her propeller shaft hang on her axle");
		SIMTEST_CHECK(G.CanTakeOff("spring2") == ERefusal::InTheWay, "and her axle hangs on her springs");
		Undo("wheel2"), Undo("wheel3"), Undo("shaft1");
		SIMTEST_CHECK(G.TakeOff("wheel2") == ERefusal::None && G.TakeOff("wheel3") == ERefusal::None, "her rear wheels off");
		SIMTEST_CHECK(G.TakeOff("shaft1") == ERefusal::None, "her rear propeller shaft off by hand (30 kg)");
		Undo("axle1");
		SIMTEST_CHECK(G.CanTakeOff("axle1", false) == ERefusal::TooHeavy, "her axle is not for hands");
		SIMTEST_CHECK(G.TakeOff("axle1", true) == ERefusal::None, "on the hook it comes out");
		Undo("spring2");
		SIMTEST_CHECK(G.TakeOff("spring2") == ERefusal::None, "then a spring, its two pins out");
		SIMTEST_NEAR(G.MassOff(), 95 * 2 + 30 + 280 + 45, 1e-9, "she is lighter by all of it");
		SIMTEST_CHECK(G.CanFit("ranger", "axle1", &Way) == ERefusal::MountsGone && Way.size() == 1 && Way[0] == "spring2", "her axle can't go back with a spring missing");
		SIMTEST_CHECK(G.CanFit("ranger", "wheel2") == ERefusal::MountsGone, "nor a wheel with no axle");
		SIMTEST_CHECK(G.CanFit("ranger", "shaft1") == ERefusal::MountsGone, "nor her shaft");
		SIMTEST_CHECK(G.Fit("ranger", "spring2") == ERefusal::None, "the spring back");
		DoUp("spring2");
		SIMTEST_CHECK(G.Fit("ranger", "axle0") == ERefusal::NotOff && G.Fit("ranger", "axle1") == ERefusal::None, "the axle back in its own place");
		DoUp("axle1");
		SIMTEST_CHECK(G.Fit("ranger", "shaft1") == ERefusal::None && G.Fit("ranger", "wheel2") == ERefusal::None && G.Fit("ranger", "wheel3") == ERefusal::None, "then her shaft and wheels");
		DoUp("shaft1"), DoUp("wheel2"), DoUp("wheel3");
		SIMTEST_CHECK(!G.AnyLoose() && G.MassOff() == 0, "all done up, her own weight again");
		// What still only turns: her fan goes with her engine's own fittings (stage SP3).
		const Place* Fan = R.Find("fan");
		SIMTEST_CHECK(Fan && Fan->bOpen && Fan->On.size() == 1 && Fan->On[0] == "engine", "her fan is a part bolted to her engine");
	}

	SIMTEST_SECTION("Every kind strips to her frame and goes back together");
	for (const char* K : Kinds)
	{
		Register Rk;
		Rk.LoadFile(std::string("Data/Vehicles/") + K + "/vehicle.json");
		Teardown Tk;
		Tk.Start(Rk);
		const std::vector<std::string> Order = StripAll(Tk);
		size_t Left = 0;
		for (const Place& P : Rk.Places) Left += Tk.IsGone(P.Id) ? 0 : 1;
		SIMTEST_CHECK(Left == 0, (std::string(K) + ": every part comes off").c_str());
		// Back on in the reverse order, bolts in.
		size_t Back = 0;
		for (auto It = Order.rbegin(); It != Order.rend(); ++It)
			if ((Tk.bCabUp = !Rk.Find(*It)->bCab, Tk.Fit(K, *It) == ERefusal::None))
			{
				++Back;
				const Place* P = Rk.Find(*It);
				for (size_t I = 0; I < P->Bolts.size(); ++I) Tk.TurnBolt(*It, int(I), false, ToolFor(*P));
			}
		SIMTEST_CHECK(Back == Order.size(), (std::string(K) + ": and all of it goes back on").c_str());
		SIMTEST_CHECK(!Tk.AnyLoose(), "every bolt back in");
	}
}

void FinishTests()
{
	SIMTEST_SECTION("Finish: blast, prime, paint, lacquer");
	PartFinish F;
	F.Rust = 0.6;
	F.Grime = 0.4;
	Job Prime{EAct::Prime, 0, "", 0, 0};
	SIMTEST_CHECK(!Check(F, Prime).empty(), "too rusty to prime");
	Job Paint{EAct::Paint, 0, "gloss"};
	SIMTEST_CHECK(Check(F, Paint).find("Blast") != std::string::npos, "too rusty to paint: blast it first");
	Job Blast{EAct::Blast, 0, "", 1.0, 0.0};
	SIMTEST_CHECK(Check(F, Blast).empty(), "it can be blasted");
	const std::string Said = Apply(F, Blast, "door");
	SIMTEST_CHECK(Said.find("Blasted the door") == 0, "says what it did");
	SIMTEST_NEAR(F.Rust, 0.0, 1e-9, "a good blast takes all the rust");
	SIMTEST_CHECK(F.bBlasted && F.Grime == 0, "bare and clean");
	Look L = LookOf(F, Factory());
	SIMTEST_NEAR(L.Bare, 1.0, 1e-9, "drawn as bare steel");
	SIMTEST_NEAR(L.Metallic, BareLook::Metallic, 1e-9, "metal");
	// (0.7.1: blasted steel drew black. It must show grey however little the shed gives it to reflect.)
	SIMTEST_CHECK(L.Metallic < 0.9 && BareLook::DiffuseFloor() >= 0.12, "never near-black: some of its light is scattered, not all reflection");
	SIMTEST_CHECK(BareLook::DiffuseFloor() >= 0.3, "a light grey, as the clip's blasted casting, not a dark grey-brown (build 21)");
	SIMTEST_CHECK(L.Roughness >= 0.55, "a dull blasted tooth, not a mirror");
	{
		// The work map's bare steel in M_DIVehiclePaint uses the same numbers.
		std::ifstream In("Tools/ue_build_workshop.py");
		const std::string Py((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
		char Rough[64], Metal[64];
		std::snprintf(Rough, sizeof(Rough), "rough = lerp(rough, %.1f, bareHere);", BareLook::Roughness);
		std::snprintf(Metal, sizeof(Metal), "metal = lerp(metal, %.1f, bareHere);", BareLook::Metallic);
		SIMTEST_CHECK(Py.find(Rough) != std::string::npos && Py.find(Metal) != std::string::npos, "the material's blasted areas are drawn the same (Tools/ue_build_workshop.py)");
		SIMTEST_CHECK(Py.find("R.Bloom(rf, BloomCut, fine) * saturate(oldHere + bareHere * Bare)") != std::string::npos,
			"steel just blasted mid-job shows no old rust over it: only flash rust once the whole part is bare");
	}
	PartFinish Flash = F;
	Weather(Flash, 3600, FinishTuning());
	SIMTEST_CHECK(Flash.Rust > 0.0 && Flash.Rust < 0.05, "left bare an hour it starts to flash-rust");
	Weather(F, 60, FinishTuning());
	SIMTEST_NEAR(F.Rust, 0.0, 1e-12, "but not in a minute");
	SIMTEST_CHECK(Check(F, Prime).empty(), "now it primes");
	Apply(F, Job{EAct::Prime, 0, "", 0.8}, "door");
	SIMTEST_NEAR(F.Primer, 0.8 + 0.1 * 1.0, 1e-9, "primer over a good blast keys better");
	SIMTEST_CHECK(F.bPrimerTop && !F.bBlasted, "in primer");
	SIMTEST_CHECK(!Check(F, Prime).empty(), "already in primer");
	SIMTEST_CHECK(!Check(F, Job{EAct::Coat, 0, "clear"}).empty(), "no lacquer straight on primer");
	Apply(F, Job{EAct::Paint, 0, "gloss", 0.85}, "door");
	SIMTEST_NEAR(F.PaintQ, 0.85 + 0.08 * 0.9, 1e-9, "the colour over primer comes out better");
	SIMTEST_CHECK(F.Colour == 0 && F.Finish == "gloss" && !F.bPrimerTop, "gloss red");
	SIMTEST_CHECK(!Check(F, Job{EAct::Paint, 0, "gloss"}).empty(), "already gloss red");
	L = LookOf(F, Factory());
	SIMTEST_NEAR(L.Colour.R, 0.78, 1e-9, "drawn red");
	SIMTEST_NEAR(L.Roughness, 0.12, 1e-9, "glossy");
	const double Before = F.PaintQ;
	Apply(F, Job{EAct::Coat, 0, "clear", 1.0}, "door");
	SIMTEST_NEAR(F.PaintQ, std::min(1.0, Before + 0.06), 1e-9, "lacquer lifts it");
	Apply(F, Job{EAct::Coat, 0, "clear", 1.0}, "door");
	SIMTEST_NEAR(F.PaintQ, std::min(1.0, Before + 0.06), 1e-9, "but only once");
	Apply(F, Job{EAct::Paint, 2, "matte", 0.9}, "door");
	L = LookOf(F, Factory());
	SIMTEST_NEAR(L.Roughness, 0.9, 1e-9, "matte orange soaks up the light");
	SIMTEST_CHECK(F.Coat.empty(), "fresh colour covers the lacquer");
	Apply(F, Job{EAct::Blast, 0, "", 0.5}, "door");
	SIMTEST_CHECK(F.bBlasted && F.Finish.empty() && F.PaintQ < 0, "blasting takes the paint back off");
	PartFinish Old;
	Old.Rust = 0.5;
	Apply(Old, Job{EAct::Blast, 0, "", 0.45}, "wing");
	SIMTEST_NEAR(Old.Rust, 0.25, 1e-9, "a poor blast leaves rust in the pits");
	SIMTEST_CHECK(!Check(Old, Paint).empty(), "too much to paint over: blast it again");
	Factory Army;
	Army.Colour = {0.1, 0.117, 0.063};
	L = LookOf(PartFinish(), Army);
	SIMTEST_NEAR(L.Colour.G, 0.117, 1e-9, "as she came she wears her own paint");
	SIMTEST_CHECK(JobWord(0.97) == "a perfect coat" && JobWord(0.6, 0.2) == "patchy, with runs", "Torque Shed's words");

	SIMTEST_SECTION("Finish: a blast finishes by itself at 90 % covered (the person, 0.13.0: it was 80 %)");
	SIMTEST_NEAR(AutoDoneShare(EAct::Blast), 0.9, 1e-12, "blasting finishes the part at 90 %");
	SIMTEST_NEAR(AutoDoneShare(EAct::Prime), 0.8, 1e-12, "priming finishes the part at 80 % (the person, 1 Dec 2026)");
	SIMTEST_NEAR(AutoDoneShare(EAct::Paint), 0.8, 1e-12, "painting finishes the part at 80 %");
	SIMTEST_CHECK(AutoDoneShare(EAct::Blast) > AutoDoneShare(EAct::Prime), "a blast goes further than a coat before it finishes by itself");
	SIMTEST_NEAR(AutoDoneQuality(EAct::Blast, 0.9, 0.9), 1.0, 1e-12, "a blast at the 90 % mark scores as whole");
	SIMTEST_NEAR(AutoDoneQuality(EAct::Blast, 0.85, 0.85), 0.85, 1e-12, "short of the mark it keeps its own score");
	SIMTEST_NEAR(AutoDoneQuality(EAct::Paint, 0.8, 0.8), 1.0, 1e-12, "a clean paint coat at the 80 % mark scores as whole");
	SIMTEST_NEAR(AutoDoneQuality(EAct::Prime, 0.8, 0.8), 1.0, 1e-12, "a clean primer coat at the mark scores as whole");
	SIMTEST_NEAR(AutoDoneQuality(EAct::Paint, 0.8, 0.64), 0.8, 1e-12, "a coat with runs keeps what they cost it");
	SIMTEST_NEAR(AutoDoneQuality(EAct::Paint, 0.79, 0.79), 0.79, 1e-12, "paint short of the mark keeps its own score");
	SIMTEST_NEAR(AutoDoneQuality(EAct::Coat, 0.9, 0.85), 0.85, 1e-12, "lacquer keeps its own score");
	PartFinish Rusty;
	Rusty.Rust = 0.7;
	Rusty.Grime = 0.5;
	Apply(Rusty, Job{EAct::Blast, 0, "", AutoDoneQuality(EAct::Blast, 0.9, 0.9)}, "wing");
	SIMTEST_NEAR(Rusty.Rust, 0.0, 1e-12, "finished at 90 % it leaves no rust behind");
	SIMTEST_CHECK(Rusty.bBlasted && Rusty.Grime == 0 && Check(Rusty, Job{EAct::Prime, 0, "", 0, 0}).empty(), "bare, clean and ready for primer");
}

// A flat steel plate in the part frame: 60 x 60 cm in x, z at y = 0, both faces.
// The torque wrench (the hot bar's "spanner"): its setting, its reading and beep, and bolts done up
// short of their torque left slack until it is pulled up right.
void TorqueTests()
{
	SIMTEST_SECTION("Torque wrench: setting, reading, beep, LEDs");
	TorqueWrench W;
	SIMTEST_NEAR(W.Target, 50.0, 1e-9, "it starts at 50 Nm");
	W.Up();
	SIMTEST_NEAR(W.Target, 55.0, 1e-9, "a notch up: 5 Nm");
	W.Down(2);
	SIMTEST_NEAR(W.Target, 45.0, 1e-9, "two notches down");
	W.Set(95.0);
	W.Up(2);
	SIMTEST_NEAR(W.Target, 110.0, 1e-9, "10 Nm a notch from 100");
	W.Down(2);
	SIMTEST_NEAR(W.Target, 95.0, 1e-9, "and back down the same notches");
	W.Down(100);
	SIMTEST_NEAR(W.Target, TorqueWrench::Least, 1e-9, "no lower than its range");
	W.Up(200);
	SIMTEST_NEAR(W.Target, TorqueWrench::Most, 1e-9, "no higher than its range");
	W.Set(50.0);
	int Up = 0;
	for (TorqueWrench U; U.Target < 450.0; ++Up) U.Up();
	SIMTEST_CHECK(Up == 45, "50 to a middling truck's wheel nuts' 450 Nm is 45 notches");
	SIMTEST_CHECK(TorqueWrench::Most >= 600.0, "it reaches a heavy truck's wheel nuts' 600 Nm");
	SIMTEST_CHECK(!W.Pull(0.0) && W.Lit() == 0 && W.Display() == "50", "not pulling: the LCD shows the target, no LEDs");
	SIMTEST_CHECK(!W.Pull(0.6) && W.Lit() == 1, "six tenths through the pull: still running down, one LED");
	SIMTEST_NEAR(W.Applied, 18.0, 1e-9, "18 Nm read");
	SIMTEST_CHECK(W.Display() == "18", "the LCD shows the reading");
	SIMTEST_CHECK(!W.Pull(0.9) && W.Lit() == 3, "nearly there: three green");
	SIMTEST_CHECK(W.Pull(1.0) && W.Lit() == 4, "at the target: it beeps, all four lit");
	SIMTEST_CHECK(!W.Pull(1.0), "it beeps once a pull");
	W.Release();
	SIMTEST_CHECK(W.Applied == 0.0 && W.Lit() == 0 && W.Pull(1.0), "let go and pulled again: a new beep");

	SIMTEST_SECTION("Wheel nuts: every road wheel of every machine");
	{
		// (The person, 1 Dec 2026: "please add bolts for all of the wheels".) Each kind's wheel nuts, as
		// real wheels of their size go.
		const struct { const char* Kind; double Nm; double Af; } Want[] = {
			{"boxtrailer", 90.0, 0.021}, {"scout", 130.0, 0.021}, {"wayfarer", 130.0, 0.021}, {"ranger", 450.0, 0.030},
			{"carrier", 450.0, 0.030}, {"surveyor", 450.0, 0.030}, {"drover", 600.0, 0.032}, {"colossus", 600.0, 0.032}};
		for (const auto& W : Want)
		{
			Register K;
			SIMTEST_CHECK(K.LoadFile(std::string("Data/Vehicles/") + W.Kind + "/vehicle.json"), (std::string(W.Kind) + ": loads").c_str());
			int Wheels = 0;
			for (const Place& P : K.Places)
			{
				if (P.Wheel < 0) continue;
				++Wheels;
				const std::string Of = std::string(W.Kind) + " " + P.Id;
				SIMTEST_CHECK(P.Fixing == EFixing::Bolts && P.Drawn == EDrawn::Wheel && P.Bolts.size() >= 4, (Of + ": nuts on at least 4 studs").c_str());
				SIMTEST_NEAR(SpecTorque(P), W.Nm, 1e-9, (Of + ": its nuts' torque").c_str());
				SIMTEST_NEAR(WheelNutOf(P).AcrossFlats, W.Af, 1e-9, (Of + ": its nuts' size").c_str());
				SIMTEST_CHECK(SpecTorque(P) <= TorqueWrench::Most, (Of + ": the wrench reaches it").c_str());
				Teardown Td;
				Td.Start(K, 0.5);
				for (int I = 0; I < int(P.Bolts.size()); ++I)
					SIMTEST_CHECK(Td.TurnBolt(P.Id, I, true, ETool::Spanner) == ERefusal::None, (Of + ": a nut undoes with the torque wrench").c_str());
				SIMTEST_CHECK(Td.Loose(P), (Of + ": all its nuts off, it is loose").c_str());
				// (The person, 0.8.0: "it seems like the wheels can be unbolted but not removed".) Off by hand
				// once its corner is jacked clear, and back on with its nuts to do up again.
				SIMTEST_CHECK(Td.CanTakeOff(P.Id, false) == ERefusal::NotJacked, (Of + ": on the floor, its nuts out, it stays on").c_str());
				Td.Jacked.insert(P.Wheel);
				Td.WheelLoad.assign(32, 1e9);
				SIMTEST_CHECK(Td.CanTakeOff(P.Id, false) == ERefusal::NotJacked, (Of + ": jacked, still carrying her, it stays on").c_str());
				Td.WheelLoad[size_t(P.Wheel)] = 0;
				SIMTEST_CHECK(P.Mass <= Td.Tune.HandMost, (Of + ": light enough to lift off by hand").c_str());
				SIMTEST_CHECK(Td.TakeOff(P.Id, false) == ERefusal::None && Td.IsGone(P.Id), (Of + ": jacked clear, it comes off by hand").c_str());
				SIMTEST_CHECK(Td.Fit(W.Kind, P.Id) == ERefusal::None && !Td.IsGone(P.Id), (Of + ": and goes back on").c_str());
				bool bIn = true;
				for (int I = 0; I < int(P.Bolts.size()); ++I) bIn &= Td.TurnBolt(P.Id, I, false, ETool::Spanner) == ERefusal::None;
				SIMTEST_CHECK(bIn && Td.BoltsOut(P.Id) == 0, (Of + ": its nuts do up again").c_str());
			}
			SIMTEST_CHECK(Wheels >= 4, (std::string(W.Kind) + ": four or more road wheels").c_str());
		}
	}

	SIMTEST_SECTION("Grilles: every machine's comes off, and what comes off first is said");
	{
		// (The person, 1 Dec 2026: "grille doesnt come off on the kintail (please check on other vehicles
		// too)". Its headlamps' screws come out first, with the screwdriver; the torque wrench showed nothing.)
		std::function<bool(Teardown&, const Register&, const std::string&, int)> Off = [&](Teardown& Td, const Register& K, const std::string& Id, int Depth) -> bool
		{
			if (Depth > 12) return false;
			const Place* P = K.Find(Id);
			if (!P || Td.IsGone(Id)) return P != nullptr;
			for (const std::string& W : Td.InTheWay(*P))
				if (!Off(Td, K, W, Depth + 1)) return false;
			for (int I = 0; I < int(P->Bolts.size()); ++I)
				if (!((Td.BoltsOut(Id) >> I) & 1u)) Td.TurnBolt(Id, I, true, ToolFor(*P));
			return Td.TakeOff(Id, P->Mass > 150.0) == ERefusal::None;
		};
		int Grilles = 0;
		for (const char* Kind : {"boxtrailer", "carrier", "colossus", "drover", "ranger", "scout", "surveyor", "wayfarer"})
		{
			Register K;
			K.LoadFile(std::string("Data/Vehicles/") + Kind + "/vehicle.json");
			for (const char* Id : {"grille", "front"})
			{
				const Place* G = K.Find(Id);
				if (!G) continue;
				++Grilles;
				const std::string Of = std::string(Kind) + " " + Id;
				Teardown Td;
				Td.Start(K, 0.5);
				const std::string Why = Td.WhyBlocked(Id);
				const bool bBlocked = Td.CanTurn(Id, ToolFor(*G)) != ERefusal::None;
				SIMTEST_CHECK(bBlocked == !Why.empty(), (Of + ": blocked exactly when it says why (" + Why + ")").c_str());
				if (bBlocked)
				{
					bool bGrey = false;
					for (const BoltMark& M : Td.Blocked(ToolFor(*G))) bGrey = bGrey || M.Place == Id;
					SIMTEST_CHECK(bGrey, (Of + ": its bolts are shown grey to the torque wrench").c_str());
				}
				SIMTEST_CHECK(Off(Td, K, Id, 0) && Td.IsGone(Id), (Of + ": comes off once what's in its way is off").c_str());
			}
		}
		SIMTEST_CHECK(Grilles >= 8, "a grille or front panel on every machine but the Sixty and the Thane");
		Register Wf;
		Wf.LoadFile("Data/Vehicles/wayfarer/vehicle.json");
		Teardown Td;
		Td.Start(Wf, 0.5);
		SIMTEST_CHECK(Td.WhyBlocked("grille") == "remove the left and right headlamps first (screwdriver)",
			("the Wayfarer's grille: " + Td.WhyBlocked("grille")).c_str());
	}

	SIMTEST_SECTION("A bonnet comes off with nothing else off her first: open, it lifts off its hinges");
	{
		// (The person, 3 Dec 2026: "A bonnet should be removable without the need to remove anything else".)
		int Bonnets = 0;
		for (const char* Root : {"Data/Vehicles/"})
			for (const char* Kind : {"carrier", "colossus", "drover", "ranger", "scout", "surveyor", "wayfarer", "thane", "sixty"})
			{
				Register K;
				if (!K.LoadFile(std::string(Root) + Kind + "/vehicle.json")) continue;
				for (const Place& P : K.Places)
				{
					if (!P.bHinged || (P.Drawn != EDrawn::Bonnet && P.Drawn != EDrawn::Lid)) continue;
					++Bonnets;
					const std::string Of = std::string(Root) + Kind + " " + P.Id;
					Teardown Td;
					Td.Start(K, 0.5);
					SIMTEST_CHECK(Td.CanTakeOff(P.Id, false) == ERefusal::BoltsIn, (Of + ": shut, it stays on").c_str());
					SIMTEST_CHECK(Td.SetOpen(P.Id, true), (Of + ": it opens").c_str());
					const size_t Was = Td.Gone.size();
					SIMTEST_CHECK(Td.TakeOff(P.Id, false) == ERefusal::None, (Of + ": open, it lifts off by hand, nothing else off").c_str());
					SIMTEST_CHECK(Td.Gone.size() == Was + 1, (Of + ": and nothing else came off").c_str());
					const ERefusal Back = Td.Fit(Kind, P.Id);
					SIMTEST_CHECK(Back == ERefusal::None && Td.BoltsOut(P.Id) == 0, (Of + ": it goes back on, its hinge bolts in (" + RefusalText(Back) + ")").c_str());
				}
			}
		SIMTEST_CHECK(Bonnets >= 10, ("hinged bonnets and lids found: " + std::to_string(Bonnets)).c_str());
	}

	SIMTEST_SECTION("A spark plug's lead comes off before the plug turns (Tools/plug_test.ps1's order)");
	{
		// (0.10.0 build 17's plug test turned plug 1 with its lead still on it: "Something's in the way".)
		Register Sc;
		Sc.LoadFile("Data/Vehicles/scout/vehicle.json");
		Teardown Td;
		Td.Start(Sc, 0.5);
		for (const Place& P : Sc.Places)
			if (P.bHinged) Td.SetOpen(P.Id, true);
		SIMTEST_CHECK(Td.CanTurn("plug1", ETool::Spanner) == ERefusal::InTheWay, "plug 1 won't turn with its lead on it");
		SIMTEST_CHECK(Td.WhyBlocked("plug1").find("lead") != std::string::npos, ("it says the lead: " + Td.WhyBlocked("plug1")).c_str());
		SIMTEST_CHECK(Td.TakeOff("lead1") == ERefusal::None, "the lead pulls off by hand");
		SIMTEST_CHECK(Td.CanTurn("plug1", ETool::Spanner) == ERefusal::None, "then plug 1 turns");
		SIMTEST_CHECK(Td.TurnBolt("plug1", 0, true, ETool::Spanner) == ERefusal::None && Td.TakeOff("plug1") == ERefusal::None, "and comes out");
		SIMTEST_CHECK(Td.CanFit("scout", "plug1") == ERefusal::None, "a plug goes back in its empty hole");
		Td.Fit("scout", "plug1");
		SIMTEST_CHECK(Td.TurnBolt("plug1", 0, false, ETool::Spanner) == ERefusal::None, "and screws down");
		SIMTEST_CHECK(Td.CanFit("scout", "lead1") == ERefusal::None, "then its lead goes back on");
		// (And the same test's Ranger: her bonnet halves open, nothing sits on glow plug 2.)
		Register Rg;
		Rg.LoadFile("Data/Vehicles/ranger/vehicle.json");
		Teardown Tr;
		Tr.Start(Rg, 0.5);
		for (const char* B : {"bonnetL", "bonnetR"})
			if (Rg.Find(B)) Tr.SetOpen(B, true);
		SIMTEST_CHECK(Tr.CanTurn("glow2", ETool::Spanner) == ERefusal::None, ("the Ranger's glow plug 2 turns: " + Tr.WhyBlocked("glow2")).c_str());
	}

	SIMTEST_SECTION("Which part first: taking off and fitting say what to do first, by name");
	{
		// (The person, 2 Dec 2026: "a grey ring tells me that the headlights have to come off before the
		// grille ... 'remove headlights first' would be more helpful. Please make sure that the tooltip
		// helps with the sequencing of removing (and adding) parts".)
		// A part as the line names it, its side left off (a pair is said once: "left and right headlamps").
		auto Thing = [&](const Teardown& Td, const std::string& Id) {
			std::string L = Td.Names({Id}).substr(4);
			for (const char* W : {"left ", "right "})
				if (L.rfind(W, 0) == 0) L = L.substr(std::string(W).size());
			return L;
		};
		// Each part named, or the first three and how many more.
		auto NamesAll = [&](const Teardown& Td, const std::string& Why, const std::vector<std::string>& Ids) {
			int Named = 0;
			for (const std::string& W : Ids) Named += Why.find(Thing(Td, W)) != std::string::npos;
			return Named == int(Ids.size()) || (Why.find(" more parts") != std::string::npos && Named >= 3);
		};
		auto NoHer = [](const std::string& S) { return (" " + S + " ").find(" her ") == std::string::npos && S.find("hers") == std::string::npos; };
		// Takes a part off with everything in its way off first (bonnet open, every corner jacked).
		std::function<bool(Teardown&, const Register&, const std::string&, int)> Off = [&](Teardown& Td, const Register& K, const std::string& Id, int Depth) -> bool
		{
			if (Depth > 16) return false;
			const Place* P = K.Find(Id);
			if (!P) return false;
			if (Td.IsGone(Id)) return true;
			for (const std::string& W : Td.InTheWay(*P))
				if (!Off(Td, K, W, Depth + 1)) return false;
			for (int I = 0; I < int(P->Bolts.size()); ++I)
				if (!((Td.BoltsOut(Id) >> I) & 1u)) Td.TurnBolt(Id, I, true, ToolFor(*P));
			return Td.TakeOff(Id, true) == ERefusal::None;
		};
		auto Fresh = [](Teardown& Td, const Register& K) {
			Td.Start(K, 0.5);
			for (int W = 0; W < 16; ++W) Td.Jacked.insert(W);
			for (const Place& Q : K.Places)
				if (Q.bHinged) Td.SetOpen(Q.Id, true);
		};
		int Kinds = 0, Removes = 0, Fits = 0;
		for (const char* Kind : {"boxtrailer", "carrier", "colossus", "drover", "ranger", "scout", "sixty", "surveyor", "thane", "wayfarer"})
		{
			Register K;
			if (!K.LoadFile(std::string("Data/Vehicles/") + Kind + "/vehicle.json")) continue;
			++Kinds;
			// Taking off: every part with something in its way names each of them, and the tool.
			Teardown Td;
			Td.Start(K, 0.5);
			for (const Place& P : K.Places)
			{
				if (Td.IsGone(P.Id)) continue;   // (off it already: an upgrade not bought, the other engine)
				std::vector<std::string> Way;
				const ERefusal R = Td.Reach(P, &Way);
				const std::string Why = Td.WhyBlocked(P.Id);
				const std::string Of = std::string(Kind) + " " + P.Id + ": \"" + Why + "\"";
				if (R == ERefusal::None)
				{
					SIMTEST_CHECK(Why.empty(), (Of + ": nothing said when nothing is in its way").c_str());
					continue;
				}
				SIMTEST_CHECK(Why.find(" first") != std::string::npos, (Of + ": says what to do first").c_str());
				SIMTEST_CHECK(NoHer(Why), (Of + ": the truck is 'it', not 'her'").c_str());
				if (R != ERefusal::InTheWay) continue;
				++Removes;
				SIMTEST_CHECK(Why.rfind("remove the ", 0) == 0, (Of + ": starts 'remove the'").c_str());
				SIMTEST_CHECK(NamesAll(Td, Why, Way), (Of + ": names what is in its way").c_str());
				// The first named can come off now (the next step), when any of them can.
				bool bAnyNow = false;
				for (const std::string& W : Way) bAnyNow = bAnyNow || Td.Reach(*K.Find(W)) == ERefusal::None;
				if (bAnyNow)
				{
					bool bFirstNow = false;
					for (const std::string& W : Way)
					{
						if (Td.Reach(*K.Find(W)) != ERefusal::None) continue;
						const std::string One = "remove " + Td.Names({W});
						const std::string Pair = "remove the left and right " + Thing(Td, W);
						bFirstNow = bFirstNow || Why.rfind(One, 0) == 0 || Why.rfind(Pair, 0) == 0;
					}
					SIMTEST_CHECK(bFirstNow, (Of + ": names one that can come off now first").c_str());
				}
				SIMTEST_CHECK(Why.find('(') != std::string::npos, (Of + ": and the tool they come off with").c_str());
			}
			// Fitting: a part put back with what it hangs on off is told to fit that first, by name.
			for (const Place& P : K.Places)
			{
				if (P.On.empty() || !K.Find(P.On[0])) continue;
				Teardown Tf;
				Fresh(Tf, K);
				if (!Off(Tf, K, P.On[0], 0) || !Tf.IsGone(P.Id)) continue;
				std::vector<std::string> B;
				const ERefusal R = Tf.CanFit(K.Kind, P.Id, &B);
				if (R != ERefusal::MountsGone) continue;
				++Fits;
				const std::string Why = Tf.FirstStep(R, B);
				const std::string Of = std::string(Kind) + " " + P.Id + ": \"" + Why + "\"";
				SIMTEST_CHECK(Why.rfind("fit the ", 0) == 0 && Why.find(" first") != std::string::npos, (Of + ": 'fit the ... first'").c_str());
				SIMTEST_CHECK(NamesAll(Tf, Why, B), (Of + ": names what it hangs on").c_str());
				SIMTEST_CHECK(NoHer(Why), (Of + ": the truck is 'it', not 'her'").c_str());
				// Fitting what it hangs on clears it (or moves on to the next step, never the same words).
				for (const std::string& M : B) Tf.Fit(K.Kind, M);
				std::vector<std::string> B2;
				const ERefusal R2 = Tf.CanFit(K.Kind, P.Id, &B2);
				SIMTEST_CHECK(R2 != ERefusal::MountsGone || Tf.FirstStep(R2, B2) != Why, (Of + ": fitting that clears it").c_str());
			}
		}
		SIMTEST_CHECK(Kinds >= 8, "every machine's register loads");
		SIMTEST_CHECK(Removes >= 20, ("parts with something in their way to take off: " + std::to_string(Removes)).c_str());
		SIMTEST_CHECK(Fits >= 20, ("parts told to fit what they hang on first: " + std::to_string(Fits)).c_str());

		// The Wayfarer's front, both ways.
		Register Wf;
		Wf.LoadFile("Data/Vehicles/wayfarer/vehicle.json");
		Teardown Td;
		Fresh(Td, Wf);
		SIMTEST_CHECK(Td.Names({"lampL", "lampR", "grille"}) == "the left and right headlamps and the grille panel", Td.Names({"lampL", "lampR", "grille"}).c_str());
		SIMTEST_CHECK(Off(Td, Wf, "grille", 0), "the Wayfarer's grille comes off");
		std::vector<std::string> B;
		const ERefusal R = Td.CanFit("wayfarer", "lampL", &B);
		SIMTEST_CHECK(R == ERefusal::MountsGone && Td.FirstStep(R, B) == "fit the grille panel first",
			("the Wayfarer's left headlamp with its grille off: " + Td.FirstStep(R, B)).c_str());
		SIMTEST_CHECK(Td.Fit("wayfarer", "grille") == ERefusal::None && Td.CanFit("wayfarer", "lampL") == ERefusal::None,
			"the grille back on, its headlamp goes on");
	}

	SIMTEST_SECTION("Mirrors: every cab's are bolted on and come off with the torque wrench");
	{
		// (The person, 1 Dec 2026: "mirrors should be bolted on" ... "and made as separate parts (3D blender
		// asset needed)": Tools/vehicles/blender/mirrors.py, Tools/vehicles/mirrors.py.)
		for (const char* Kind : {"carrier", "colossus", "drover", "ranger", "scout", "surveyor", "wayfarer"})
			for (const char* Id : {"mirrorL", "mirrorR"})
			{
				Register K;
				K.LoadFile(std::string("Data/Vehicles/") + Kind + "/vehicle.json");
				const Place* M = K.Find(Id);
				const std::string Of = std::string(Kind) + " " + Id;
				SIMTEST_CHECK(M != nullptr, (Of + ": a part of its own").c_str());
				if (!M) continue;
				SIMTEST_CHECK(M->Fixing == EFixing::Bolts && ToolFor(*M) == ETool::Spanner && M->Bolts.size() >= 2,
					(Of + ": bolted on (the torque wrench), two bolts or more").c_str());
				SIMTEST_CHECK(M->Maker == "mirrors" && M->bBoltOut, (Of + ": its Blender model, its bolts' heads facing out of its foot").c_str());
				SIMTEST_CHECK(SpecTorque(*M) > 0.0 && SpecTorque(*M) <= TorqueWrench::Most, (Of + ": a torque the wrench reaches").c_str());
				SIMTEST_CHECK(!M->On.empty(), (Of + ": hangs on her cab side, pillar or wing").c_str());
				Teardown Td;
				Td.Start(K, 0.5);
				SIMTEST_CHECK(Td.TakeOff(Id) == ERefusal::BoltsIn, (Of + ": doesn't come off with its bolts in").c_str());
				for (int I = 0; I < int(M->Bolts.size()); ++I)
					SIMTEST_CHECK(Td.TurnBolt(Id, I, true, ETool::Spanner) == ERefusal::None, (Of + ": a bolt undoes").c_str());
				SIMTEST_CHECK(Td.TakeOff(Id) == ERefusal::None, (Of + ": comes off once its bolts are out").c_str());
				if (!M->On.empty())
				{
					// What it stands on doesn't come off while it is on her.
					Teardown Td2;
					Td2.Start(K, 0.5);
					const std::vector<std::string> Way = Td2.InTheWay(*K.Find(M->On[0]));
					SIMTEST_CHECK(std::find(Way.begin(), Way.end(), std::string(Id)) != Way.end(), (Of + ": comes off before " + M->On[0]).c_str());
				}
			}
	}

	SIMTEST_SECTION("Torque wrench: bolts done up to their torque");
	Register R;
	R.LoadFile("Data/Vehicles/ranger/vehicle.json");
	SIMTEST_NEAR(SpecTorque(*R.Find("wheel0")), 450.0, 1e-9, "the Ranger's wheel nuts (M20) 450 Nm");
	SIMTEST_NEAR(SpecTorque(*R.Find("engine")), 120.0, 1e-9, "engine mounts 120 Nm");
	SIMTEST_NEAR(SpecTorque(*R.Find("doorL")), 50.0, 1e-9, "a door's hinge bolts (28 kg) 50 Nm");
	for (const Place& P : R.Places)
		if (P.Fixing != EFixing::Bolts) SIMTEST_CHECK(SpecTorque(P) == 0.0, (P.Id + ": screws or by hand, no torque").c_str());
	Teardown T;
	T.Start(R, 0.5);
	for (int I = 0; I < 4; ++I) T.TurnBolt("doorL", I, true, ETool::Spanner);
	SIMTEST_CHECK(T.TurnBolt("doorL", 0, false, ETool::Spanner, 30.0) == ERefusal::None, "a hinge bolt done up to 30 Nm");
	SIMTEST_CHECK(((T.BoltsOut("doorL") & 1u) == 0) && (T.SlackOf("doorL") & 1u), "it is in, but slack");
	SIMTEST_CHECK(T.TurnBolt("doorL", 1, false, ETool::Spanner, 45.0) == ERefusal::None && (T.SlackOf("doorL") & 2u) == 0, "45 Nm is near enough 50");
	T.TurnBolt("doorL", 2, false, ETool::Spanner, 200.0);
	T.TurnBolt("doorL", 3, false, ETool::Spanner);
	SIMTEST_CHECK(T.BoltsOut("doorL") == 0 && T.SlackOf("doorL") == 1u, "all in, one slack (over-tight does no harm)");
	SIMTEST_CHECK(T.AnyLoose(), "a slack bolt still rattles");
	bool bMarked = false;
	for (const BoltMark& M : T.Workable(ETool::Spanner))
		if (M.Place == "doorL" && M.Bolt == 0) bMarked = M.bSlack && !M.bOut;
	SIMTEST_CHECK(bMarked, "the wrench lights it as slack");
	SIMTEST_CHECK(T.Tighten("doorL", 0, 40.0) == ERefusal::None && T.SlackOf("doorL") == 1u, "pulled to 40: still short");
	SIMTEST_CHECK(T.Tighten("doorL", 0, 50.0) == ERefusal::None && T.SlackOf("doorL") == 0, "pulled to 50: done");
	SIMTEST_CHECK(!T.AnyLoose(), "nothing rattles");
	SIMTEST_CHECK(T.TurnBolt("doorL", 0, true, ETool::Spanner) == ERefusal::None && T.Tighten("doorL", 0, 50.0) == ERefusal::NoBolt, "a bolt that's out can't be pulled up");
	T.TurnBolt("doorL", 0, false, ETool::Spanner, 10.0);
	for (int I = 0; I < 4; ++I) T.TurnBolt("doorL", I, true, ETool::Spanner);
	SIMTEST_CHECK(T.TakeOff("doorL") == ERefusal::None && T.SlackOf("doorL") == 0, "off her, nothing slack is kept");
	SIMTEST_CHECK(T.Fit("ranger", "doorL") == ERefusal::None && T.SlackOf("doorL") == 0, "back on loose, not slack");
	SIMTEST_CHECK(T.Tighten("cabSideL", 0, 500.0) == ERefusal::InTheWay, "not one that can't be got at");
}

void Plate(std::vector<V3>& P, std::vector<V3>& N)
{
	const std::vector<V3> Pos = {V3(-30, 0, -30), V3(30, 0, -30), V3(30, 0, 30), V3(-30, 0, 30)};
	const std::vector<uint32_t> Idx = {0, 1, 2, 0, 2, 3};
	SampleTriangles(Pos, Idx, Spray::Cell, P, &N);
}

// Passes back and forth across the plate from Dist above it, at Speed cm/s, Rows apart, for Passes.
Stats Sweep(Coverage& C, double Dist, double Speed, double Rows, int Passes)
{
	const double Dt = 1.0 / 60.0;
	for (int Pass = 0; Pass < Passes; ++Pass)
		for (double Z = -30; Z <= 30; Z += Rows)
		{
			const double Dir = (int(std::lround((Z + 30) / Rows)) + Pass) % 2 ? -1 : 1;
			for (double X = -40; X <= 40; X += Speed * Dt)
			{
				const V3 At(X * Dir, 0, Z);
				const V3 Eye(At.x, Dist, At.z);
				C.Step(Dt, Eye, At - Eye, std::fabs(X) <= 31, At, true);
			}
		}
	return C.Measure();
}

void CoverageTests()
{
	SIMTEST_SECTION("Coverage: spraying a plate");
	std::vector<V3> P, N;
	Plate(P, N);
	SIMTEST_CHECK(P.size() > 800 && P.size() < 1000, "about one point per 4 cm2 (2 cm apart since the clip-style rework)");
	Coverage C;
	C.T = Tool::Gun();
	SIMTEST_CHECK(C.Setup(P, N), "set up");
	SIMTEST_CHECK(C.Measure().Seen == int(P.size()) * 2, "both faces of a sheet open both sides");
	SIMTEST_CHECK(C.FanAt(80).Zone == EZone::Good && C.FanAt(30).Zone == EZone::Close && C.FanAt(160).Zone == EZone::Far && C.FanAt(300).Zone == EZone::Out,
		"the gun's zones: close under 50, good to 130, then dry, then out of reach");
	V3 At, Nn;
	double Tt;
	SIMTEST_CHECK(C.SurfaceHit(V3(0, 80, 0), V3(0, -1, 0), C.HitWidth(), At, Nn, Tt) && std::fabs(Tt - 80) < 1 && Nn.y > 0.9, "aimed down, it meets the top face");
	Stats S = Sweep(C, 80, 90, 10, 1);
	// (Only the top face can be reached from above: half the points.)
	SIMTEST_NEAR(S.Covered, 0.5, 0.06, "steady half-overlapping passes at 80 cm cover the side facing you");
	SIMTEST_CHECK(S.Runs < 0.02f && S.Dry < 0.02f, "no runs, no dry spray");
	Coverage Close;
	Close.T = Tool::Gun();
	Close.Setup(P, N);
	S = Sweep(Close, 25, 25, 6, 2);
	SIMTEST_CHECK(S.Runs > 0.2f, "close and slow, it runs");
	Coverage Far;
	Far.T = Tool::Gun();
	Far.Setup(P, N);
	S = Sweep(Far, 175, 60, 8, 2);
	SIMTEST_CHECK(S.Dry > 0.2f, "too far off, it lands dry");
	SIMTEST_CHECK(Coverage::Quality(Far.Measure()) < Coverage::Quality(C.Measure()) || C.Measure().Covered < 0.6f, "dry spray scores worse");
	SIMTEST_CHECK(C.BytesA.size() == size_t(C.AtlasW) * C.AtlasH * 4 && C.DirtyHi >= C.DirtyLo, "the mask atlas is written for the GPU");

	SIMTEST_SECTION("Coverage: blasting a plate");
	Coverage B;
	B.T = Tool::Blaster();
	B.Setup(P, N);
	// (No distance game for the blaster: the person, 0.5.2, "remove mini game for sandblasting".)
	SIMTEST_CHECK(B.FanAt(12).Zone == EZone::Good && B.FanAt(35).Zone == EZone::Good && B.FanAt(75).Zone == EZone::Good, "the blaster has no too close or too far within its reach");
	SIMTEST_CHECK(B.FanAt(12).Dry == 0.0 && B.FanAt(75).Dry == 0.0, "and never lands dry");
	SIMTEST_NEAR(B.FanAt(12).Flow, B.FanAt(60).Flow, 1e-9, "it cuts the same close in as further off");
	// (The person, 1 Dec 2026: "sandblaster should work from further away".)
	SIMTEST_CHECK(B.FanAt(150).Zone == EZone::Good && B.FanAt(150).Flow == B.FanAt(60).Flow, "it cuts just the same from a metre and a half");
	SIMTEST_CHECK(B.FanAt(170).Flow > 0.9 * B.FanAt(60).Flow, "and from 1.7 m");
	// (0.11.0: parts held up to 2.4 m off: "I could not move the object far away from me to spray".)
	SIMTEST_CHECK(B.FanAt(240).Flow > 0.9 * B.FanAt(60).Flow, "and from 2.4 m, as far as a part is held");
	SIMTEST_CHECK(B.FanAt(320).Zone == EZone::Out && B.FanAt(320).Flow == 0.0, "past its reach (about 2.8 m) it doesn't get there");
	S = Sweep(B, 35, 40, 6, 1);
	SIMTEST_NEAR(S.Covered, 0.5, 0.08, "steady passes strip the side facing you");
	SIMTEST_CHECK(S.Runs < 0.05f, "without pitting");
	Coverage Pit;
	Pit.T = Tool::Blaster();
	Pit.Setup(P, N);
	S = Sweep(Pit, 12, 8, 4, 2);
	SIMTEST_CHECK(S.Runs < 0.01f && S.Covered > 0.3f, "held close and slow, it just strips it: no pitting");
	Coverage Off;
	Off.T = Tool::Blaster();
	Off.Setup(P, N);
	S = Sweep(Off, 80, 40, 6, 1);
	SIMTEST_CHECK(S.Covered > 0.3f && S.Dry < 0.01f, "further off it still strips it, nothing dry");

	// The clip-style rework (the person, 1 Dec 2026): one stroke system for blast, primer and colour.
	SIMTEST_SECTION("Coverage: priming and painting stroke by stroke");
	Coverage G;
	G.T = Tool::Sprayer();
	G.Setup(P, N);
	SIMTEST_CHECK(G.FanAt(15).Zone == EZone::Good && G.FanAt(60).Zone == EZone::Good && G.FanAt(150).Zone == EZone::Good, "no too close or too far within its reach");
	SIMTEST_CHECK(G.FanAt(15).Dry == 0.0 && G.FanAt(150).Dry == 0.0, "nothing lands dry");
	SIMTEST_NEAR(G.FanAt(20).Flow, G.FanAt(100).Flow, 1e-9, "it lays the same close in as further off");
	SIMTEST_CHECK(G.FanAt(240).Flow > 0.9 * G.FanAt(60).Flow && G.FanAt(320).Flow == 0.0, "as far as a part is held, and no further");
	SIMTEST_CHECK(G.FanAt(60).Radius > B.FanAt(60).Radius, "a fan a little wider than the blaster's");
	S = Sweep(G, 40, 40, 6, 1);
	SIMTEST_CHECK(S.Covered > 0.35f && S.Runs < 0.01f, "a pass covers the side facing you, without runs");
	const float OnePass = S.Coats;
	S = Sweep(G, 40, 40, 6, 1);
	SIMTEST_CHECK(S.Coats > OnePass * 1.6f && S.Runs < 0.01f, "each pass builds the coat up, and it never runs");
	{
		// Soft-edged strokes: one stroke across the middle, more in the middle of it than at its edges.
		Coverage One;
		One.T = Tool::Sprayer();
		One.Setup(P, N);
		for (double X = -40; X <= 40; X += 40.0 / 60.0) One.Step(1.0 / 60.0, V3(X, 40, 0), V3(0, -1, 0), std::fabs(X) <= 31, V3(X, 0, 0), true);
		float Mid = 0, Edge = 0;
		int NMid = 0, NEdge = 0;
		const std::vector<V3>& Sp = One.SurfacePoints();
		for (size_t I = 0; I < Sp.size(); ++I)
		{
			if (std::fabs(Sp[I].x) > 20) continue;
			if (std::fabs(Sp[I].z) < 3) { Mid += One.CoverAt(I); ++NMid; }
			else if (std::fabs(Sp[I].z) > 10 && std::fabs(Sp[I].z) < 14) { Edge += One.CoverAt(I); ++NEdge; }
		}
		SIMTEST_CHECK(NMid > 0 && NEdge > 0 && Mid / NMid > Edge / NEdge + 0.05f, "a stroke is soft at its edges");
		float Far = 0;
		for (size_t I = 0; I < Sp.size(); ++I)
			if (std::fabs(Sp[I].z) > 22) Far = std::max(Far, One.CoverAt(I));
		SIMTEST_CHECK(Far < 0.05f, "and lands only where it is pointed");
	}
}

// The fine work mask (Sim/Workshop/FinePaint, drawn by Workshop/DIWorkPaint and M_WorkBrush).
void FinePaintTests()
{
	using namespace DeadIronWorkshop::FinePaint;
	SIMTEST_SECTION("Fine paint: about a millimetre a texel");
	{
		// A door's paintable surface, both sides and its frame: about 3 m^2.
		const int R = ResFor(30000.0);
		SIMTEST_CHECK(R == MaxRes, "a door gets the finest mask");
		SIMTEST_CHECK(std::sqrt(30000.0 / 0.7) / R <= 0.11, "a texel of it is about a millimetre");
		SIMTEST_CHECK(ResFor(100.0) == MinRes, "a small bracket a small one");
	}
	// A 40 cm plate facing -y (towards a nozzle at y = -60), unwrapped onto the whole of 0..1.
	const std::vector<V3> Pos = {V3(0, 0, 0), V3(40, 0, 0), V3(40, 0, 40), V3(0, 0, 40)};
	const std::vector<V3> Nrm(4, V3(0, -1, 0));
	const std::vector<double> U = {0, 1, 1, 0}, Vv = {0, 0, 1, 1};
	const std::vector<uint32_t> Idx = {0, 1, 2, 0, 2, 3};
	const int Res = 400;   // a millimetre a texel
	const std::vector<Texel> Map = UvRaster(Pos, Nrm, U, Vv, Idx, Res);
	SIMTEST_SECTION("Fine paint: the part laid flat");
	{
		int On = 0;
		for (const Texel& T : Map) On += T.bOn;
		SIMTEST_CHECK(On == Res * Res, "every texel of a part filling its unwrap is on it");
		const Texel& Mid = Map[size_t(200) * Res + 200];
		SIMTEST_NEAR(Mid.P.x, 20.05, 0.11, "the middle texel is the plate's middle (x)");
		SIMTEST_NEAR(Mid.P.z, 20.05, 0.11, "and z");
		SIMTEST_CHECK(Mid.N.y < -0.99, "facing the way the plate faces");
		// Half a plate: the other half's texels are grown into for a few texels, then left off.
		const std::vector<uint32_t> Half = {0, 1, 2};
		const std::vector<Texel> H = UvRaster(Pos, Nrm, U, Vv, Half, Res);
		SIMTEST_CHECK(H[size_t(10) * Res + 380].bOn && !H[size_t(380) * Res + 10].bOn, "one triangle covers its half");
		bool bGrown = false;
		for (int D = 1; D <= Grow; ++D) bGrown = bGrown || H[size_t(200 + D) * Res + 200 - D].bOn;
		SIMTEST_CHECK(bGrown && !H[size_t(200 + Grow + 3) * Res + 200 - Grow - 3].bOn, "grown a few texels past its edge (no seams), no further");
	}
	SIMTEST_SECTION("Fine paint: a soft spot where the jet lands");
	{
		const Jet B = Blaster(V3(20, -60, 20), V3(0, 1, 0));
		auto At = [&](int X, int Y) { return Amount(B, Map[size_t(Y) * Res + X], 1.0 / 60, 1.0); };
		const double Mid = At(200, 200), Off2 = At(240, 200), Off4 = At(280, 200), Far = At(390, 200);
		SIMTEST_CHECK(Mid > Off2 && Off2 > Off4 && Off4 > 0.0, "most in the middle, less further out: a soft edge");
		SIMTEST_CHECK(Far == 0.0, "nothing far off the spot");
		const Jet Near = Blaster(V3(20, -25, 20), V3(0, 1, 0));
		SIMTEST_CHECK(Amount(Near, Map[size_t(200) * Res + 280], 1.0 / 60, 1.0) < Off4, "a tighter spot close in");
		const Jet Behind = Blaster(V3(20, 60, 20), V3(0, -1, 0));
		SIMTEST_CHECK(Amount(Behind, Map[size_t(200) * Res + 200], 1.0 / 60, 1.0) == 0.0, "nothing on a face turned away");
		double G0 = Amount(B, Map[size_t(200) * Res + 270], 1.0 / 60, 0.0), G1 = Amount(B, Map[size_t(200) * Res + 270], 1.0 / 60, 1.0);
		SIMTEST_CHECK(G0 < G1 * 0.8, "grainy towards its edge");
		SIMTEST_CHECK(Amount(B, Map[size_t(200) * Res + 200], 1.0 / 60, 0.0) > Mid * 0.95, "solid in the middle");
	}
	SIMTEST_SECTION("Fine paint: strokes");
	{
		// One slow pass of the blaster across the plate at 60 cm: a bare stripe with soft edges.
		std::vector<Layers> L(Map.size());
		for (int F = 0; F < 120; ++F)
		{
			const double X = 2 + 36.0 * F / 119.0;
			const Jet B = Blaster(V3(X, -60, 20), V3(0, 1, 0));
			for (size_t I = 0; I < Map.size(); ++I) L[I] = Lay(L[I], ELayer::Blast, Amount(B, Map[I], 1.0 / 60, 0.5));
		}
		auto Bare = [&](int Y) { return L[size_t(Y) * Res + 200].Bare; };
		SIMTEST_CHECK(Bare(200) > 0.95, "bare along the stroke's line");
		SIMTEST_CHECK(Bare(320) < 0.05, "untouched well away from it");
		int Soft = 0;
		for (int Y = 200; Y < 320; ++Y) Soft += Bare(Y) > 0.1 && Bare(Y) < 0.9;
		SIMTEST_CHECK(Soft >= 8 && Soft <= 60, "a soft edge of a few millimetres to a few centimetres, not a hard line or a blur");
		// Primer builds pass by pass.
		Layers P;
		const Jet G = Gun(V3(20, -40, 20), V3(0, 1, 0));
		const Texel& T = Map[size_t(200) * Res + 200];
		for (int F = 0; F < 10; ++F) P = Lay(P, ELayer::Prime, Amount(G, T, 1.0 / 60, 0.5));
		const double One = P.Primer;
		for (int F = 0; F < 30; ++F) P = Lay(P, ELayer::Prime, Amount(G, T, 1.0 / 60, 0.5));
		SIMTEST_CHECK(One > 0.1 && One < 0.6 && P.Primer > One + 0.2, "a short pass lays some, more passes more");
		// The blast takes primer and paint off as it goes back to steel.
		Layers W;
		W.Primer = 1;
		W.Paint = 1;
		W = Lay(W, ELayer::Blast, 0.3);
		SIMTEST_CHECK(W.Paint < 0.5 && W.Primer < 0.5 && W.Bare > 0.25, "blasting strips what was over it first");
	}
	SIMTEST_SECTION("Fine paint: the GPU brush (M_WorkBrush) does the same sums");
	{
		std::ifstream In("Tools/ue_build_workshop.py");
		const std::string Py((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
		auto Has = [&](const char* Fmt, double V) {
			char B[64];
			std::snprintf(B, sizeof(B), Fmt, V);
			return Py.find(B) != std::string::npos;
		};
		SIMTEST_CHECK(Has("BLAST_TAN = %.2f", BlastTan) && Has("GUN_TAN = %.2f", GunTan), "the same cones");
		SIMTEST_CHECK(Has("BLAST_RATE = %.1f", BlastRate) && Has("GUN_RATE = %.1f", GunRate) && Has("STRIP_RATE = %.1f", StripRate), "the same rates");
		SIMTEST_CHECK(Py.find("float sigma = max(0.5, along * Tan);") != std::string::npos && Py.find("if (r2 > 9.0) return prev;") != std::string::npos &&
						  Py.find("float edge = min(1.0, r2 / 4.0);") != std::string::npos,
			"the same soft spot");
		{
			char R[64];
			std::snprintf(R, sizeof(R), "along > %.1f ||", Blaster(V3(), V3(1, 0, 0)).Reach);
			SIMTEST_CHECK(Py.find(R) != std::string::npos, "the same reach");
		}
		SIMTEST_CHECK(Py.find("FineMask.SampleLevel(FineMaskSampler, UV3, 0)") != std::string::npos, "the part's material draws the fine mask by its UV 3");
		std::ifstream InV("Tools/vehicles/ue_import_vehicles.py");
		const std::string Vi((std::istreambuf_iterator<char>(InV)), std::istreambuf_iterator<char>());
		SIMTEST_CHECK(Vi.find("\"dst_lightmap_index\", 3)") != std::string::npos && Vi.find("\"allow_cpu_access\", True") != std::string::npos,
			"the parts are imported with that unwrap in UV 3, readable by the game");
	}
}

void HoldTests()
{
	using namespace HoldPose;
	SIMTEST_SECTION("Holding a part up to work on it");
	// A door: 8 cm thick, 90 long, 70 high, lying as on the truck (thin along y).
	const V3 Door(90, 8, 70);
	const Quat Q = StartTurn(Door);
	const V3 Thin = V3(0, 1, 0).Rotated(Q);
	SIMTEST_CHECK(std::fabs(std::fabs(Thin.x) - 1.0) < 1e-9, "a door comes up with its face to you");
	const Quat Flat = StartTurn(V3(100, 120, 6));
	SIMTEST_CHECK(std::fabs(std::fabs(V3(0, 0, 1).Rotated(Flat).x) - 1.0) < 1e-9, "a bonnet lying flat is stood up like a page");
	const Quat Face = StartTurn(V3(4, 50, 40));
	SIMTEST_CHECK(std::fabs(V3(1, 0, 0).Rotated(Face).x - 1.0) < 1e-9, "one already facing you stays as it is");
	// Framed close while held up (the clip's look), back to the player's own view after.
	SIMTEST_NEAR(FrameFov(90, 0), 90.0, 1e-9, "not held up: the player's own field of view");
	SIMTEST_CHECK(FrameFov(90, 1) >= 65.0 && FrameFov(90, 1) <= 75.0, "held up: a little narrower, the part filling more of it");
	SIMTEST_CHECK(FocusAt(MinDist) >= Gap && FocusAt(MinDist) < MinDist && FocusAt(MaxDist) < MaxDist, "focused on the part's near face");
	SIMTEST_CHECK(FrameEase >= 2.0 && FrameEase <= 6.0, "eased in and out, not snapped");
	SIMTEST_CHECK(DistFor(V3(10, 10, 10)) == MinDist, "a small part comes up close");
	SIMTEST_CHECK(DistFor(Door) > MinDist && DistFor(Door) < MaxDist, "a door a little further off");
	SIMTEST_CHECK(DistFor(V3(400, 200, 150)) == MaxDist, "never out of reach");
	SIMTEST_CHECK(MaxDist >= 220.0, "it goes well away from you to spray (0.11.0: \"I could not move the object far away from me\")");
	SIMTEST_CHECK(MaxDist + 30.0 < DeadIronWorkshop::FinePaint::Blaster(V3(), V3(1, 0, 0)).Reach, "held inside the blaster's reach");
	SIMTEST_CHECK(KeyTurn >= 180.0 && KeyTurn <= 360.0, "the arrow keys turn it briskly (0.13.0: quicker), still a steady pace");
	SIMTEST_CHECK(MouseTurn * 300.0 >= 180.0 && MouseTurnMost >= 40.0, "a sweep of the mouse turns it half round and more");
	SIMTEST_CHECK(Nearer(MinDist, -3) == MinDist && Nearer(MaxDist, 2) == MaxDist && Nearer(80, 1) == 80 + WheelStep, "the wheel brings it nearer or further, within reach");
	// Its middle where it is held, however it is turned.
	const V3 Mid(12, -3, 40);
	for (const Quat& T : {Q, Turned(Q, 90, 0), Turned(Q, 37, -120)})
	{
		const V3 At = OriginFor(Mid, T, 80, 160) + Mid.Rotated(T);
		SIMTEST_CHECK((At - V3(80, 0, 150)).Length() < 1e-9, "its middle held just under the eye, ahead, turned any way");
	}
	// Turning: the mouse across turns it about the up, up and down about the right; it turns right round.
	Quat T = Quat();
	for (int I = 0; I < 36; ++I) T = Turned(T, 10, 0);
	SIMTEST_CHECK(std::fabs(V3(1, 0, 0).Rotated(T).x - 1.0) < 1e-6, "a full turn across comes back round");
	const V3 Up = V3(0, 0, 1).Rotated(Turned(Quat(), 0, 90));
	SIMTEST_CHECK(std::fabs(std::fabs(Up.x) - 1.0) < 1e-9, "the mouse up tips it over towards or away from you");
	const V3 Side = V3(1, 0, 0).Rotated(Turned(Quat(), 90, 0));
	SIMTEST_CHECK(std::fabs(std::fabs(Side.y) - 1.0) < 1e-9, "the mouse across swings it round");
	// Looking about moves the aim over it, not the part; turn right away and it comes round with you.
	SIMTEST_NEAR(DragYaw(10, 35), 10.0, 1e-9, "looking 25 degrees across, the part stays where it is");
	SIMTEST_NEAR(DragYaw(10, -25), 10.0, 1e-9, "and the other way");
	SIMTEST_NEAR(DragYaw(10, 80), 40.0, 1e-9, "turned further, it comes round with you");
	SIMTEST_NEAR(DragYaw(170, -150), 170.0, 1e-9, "across the back of the compass too (40 degrees off)");
	SIMTEST_NEAR(DragYaw(170, -100), 220.0, 1e-9, "and past it");
	// The work cursor: the mouse moves the spray over the part, the view staying on it.
	double LY = 0, LP = 0;
	CursorLimits(FrameFov(90, 1), 16.0 / 9.0, LY, LP);
	const double HalfV = std::atan(std::tan(FrameFov(90, 1) * 0.5 * Pi / 180.0) * 9.0 / 16.0) * 180.0 / Pi;
	SIMTEST_CHECK(LY > 20.0 && LY < FrameFov(90, 1) * 0.5 && LP > 12.0 && LP < HalfV, "the cursor goes most of the way to the screen's edges, never off it");
	double CY = 0, CP = 0, OY = 0, OP = 0;
	MoveCursor(CY, CP, 10, -5, LY, LP, OY, OP);
	SIMTEST_CHECK(CY == 10 && CP == -5 && OY == 0 && OP == 0, "within the screen the mouse moves the cursor, not the view");
	MoveCursor(CY, CP, LY, 0, LY, LP, OY, OP);
	SIMTEST_NEAR(CY, LY, 1e-9, "pushed to the edge it stops there");
	SIMTEST_NEAR(OY, 10.0, 1e-9, "and what goes past turns the view");
	SIMTEST_CHECK(ViewPitch(80) < 0 && ViewPitch(80) > -10 && ViewPitch(MinDist) < ViewPitch(MaxDist), "the view settles a little down, onto the part's middle");
	SIMTEST_CHECK(CursorRate * 400 > 30 && CursorRate * 400 < 80, "a comfortable sweep of the mouse crosses the part");
	SIMTEST_CHECK(GunAside > 0 && GunDown > 0 && GunFollow > 0 && GunFollow <= 1, "the gun moved down and right, out of the way, pointing where the jet goes");
	Quat Many = Q;
	for (int I = 0; I < 5000; ++I) Many = Turned(Many, 3.7, -2.1);
	SIMTEST_NEAR(Many.x * Many.x + Many.y * Many.y + Many.z * Many.z + Many.w * Many.w, 1.0, 1e-9, "turned a long while, it stays the same shape");
}

void WorkMapTests()
{
	SIMTEST_SECTION("Work map: blasting, priming and painting that stays");
	const std::vector<V3> Pos = {V3(-30, 0, -30), V3(30, 0, -30), V3(30, 0, 30), V3(-30, 0, 30)};
	const std::vector<uint32_t> Idx = {0, 1, 2, 0, 2, 3};
	WorkMap M, M2;
	SIMTEST_CHECK(M.Setup(Pos, Idx) && M2.Setup(Pos, Idx), "set up on a plate");
	bool bSame = M.Size() == M2.Size();
	for (size_t I = 0; bSame && I < M.Size(); ++I) bSame = (M.Points[I] - M2.Points[I]).Length() < 1e-9;
	SIMTEST_CHECK(bSame, "every machine samples the same points");
	SIMTEST_CHECK(!M.Any() && M.Share(EAct::Blast) == 0, "nothing done yet");

	std::vector<uint32_t> All(M.Size());
	std::vector<uint8_t> Full(M.Size(), 255), Half(M.Size(), 128);
	for (size_t I = 0; I < All.size(); ++I) All[I] = uint32_t(I);
	SIMTEST_CHECK(M.Lay(EAct::Blast, All, Full) == int(M.Size()), "a full blast reaches every point");
	SIMTEST_NEAR(M.Share(EAct::Blast), 1.0, 1e-9, "bare all over");
	SIMTEST_CHECK(M.Lay(EAct::Prime, All, Full) > 0 && M.Share(EAct::Blast) == 0 && M.Share(EAct::Prime) > 0.99, "primer covers the bare steel");
	std::vector<uint32_t> Left;
	std::vector<uint8_t> LeftA;
	for (size_t I = 0; I < M.Size(); ++I)
		if (M.Points[I].x < 0) { Left.push_back(uint32_t(I)); LeftA.push_back(255); }
	M.Lay(EAct::Paint, Left, LeftA, 3, "gloss");
	SIMTEST_NEAR(M.Share(EAct::Paint), 0.5, 0.05, "paint where it was sprayed: the left half");
	SIMTEST_NEAR(M.Share(EAct::Prime), 0.5, 0.05, "primer still showing on the right");
	SIMTEST_CHECK(M.PaintColour == 3 && M.PaintFinish == "gloss", "the paint's colour and finish are kept");
	M.Lay(EAct::Blast, Left, LeftA);
	SIMTEST_NEAR(M.Share(EAct::Blast), 0.5, 0.05, "a blast strips the paint and primer back to steel where it cuts");
	SIMTEST_CHECK(M.Lay(EAct::Coat, All, Full) == 0, "lacquer doesn't change the map");
	WorkMap Light;
	Light.Setup(Pos, Idx);
	Light.Lay(EAct::Blast, All, Half);
	SIMTEST_CHECK(Light.Share(EAct::Blast) == 0 && Light.Any(), "a light pass shows but isn't done");
	Light.Lay(EAct::Blast, All, Half);
	SIMTEST_CHECK(Light.Share(EAct::Blast) == 0, "the same pass again adds nothing (it lays how far a point got, not more)");

	SIMTEST_SECTION("Work map: sent in chunks");
	const std::vector<V3> Big = {V3(-150, 0, -100), V3(150, 0, -100), V3(150, 0, 100), V3(-150, 0, 100)};
	WorkMap Host, Client;
	Host.Setup(Big, Idx);
	Client.Setup(Big, Idx);
	SIMTEST_CHECK(int(Host.Size()) <= WorkMap::MaxPoints && Host.Spacing > WorkMap::Cell, "a big panel is sampled coarser to stay under the cap");
	SIMTEST_CHECK(Host.Chunks() > 1, "and goes in several chunks");
	std::vector<uint32_t> Some;
	std::vector<uint8_t> SomeA;
	for (size_t I = 0; I < Host.Size(); I += 3) { Some.push_back(uint32_t(I)); SomeA.push_back(uint8_t(I % 251 + 1)); }
	Host.Lay(EAct::Prime, Some, SomeA);
	bool bFits = true;
	for (int C = 0; C < Host.Chunks(); ++C)
	{
		const std::vector<uint8_t> B = Host.ChunkBytes(C);
		bFits = bFits && B.size() <= 2048;
		Client.SetChunk(C, B.data(), B.size());
	}
	SIMTEST_CHECK(bFits, "each chunk fits one replicated array");
	SIMTEST_CHECK(Client.Primer == Host.Primer && Client.Bare == Host.Bare && Client.Paint == Host.Paint, "the client ends with the host's map");

	SIMTEST_SECTION("Work map: drawn for the material");
	WorkAtlas A;
	A.Build(M);
	SIMTEST_CHECK(A.Dims[0] <= WorkAtlas::MaxDim && A.Dims[1] <= WorkAtlas::MaxDim && A.Dims[2] <= WorkAtlas::MaxDim, "fits");
	SIMTEST_CHECK(A.Bytes.size() == size_t(A.W) * A.H * 4, "one BGRA image");
	const uint8_t* L = A.At(V3(-15, 0, 0));
	const uint8_t* R = A.At(V3(15, 0, 0));
	SIMTEST_CHECK(L && L[2] > 200 && L[3] == 255, "the stripped half reads bare");
	SIMTEST_CHECK(R && R[1] > 200 && R[2] < 50 && R[0] < 50, "the other half reads primer");
	SIMTEST_CHECK(!A.At(V3(0, 500, 0)), "nothing outside the part");

	SIMTEST_SECTION("Work map: a spray job lands on its points");
	std::vector<V3> P = M.Points, N = M.Normals;
	Coverage C;
	C.T = Tool::Blaster();
	SIMTEST_CHECK(C.Setup(P, N), "the job set up on the map's points");
	bool bSrc = true;
	for (size_t I = 0; I < C.SurfacePoints().size(); ++I)
		bSrc = bSrc && C.SourceOf()[I] >= 0 && size_t(C.SourceOf()[I]) < M.Size();
	SIMTEST_CHECK(bSrc && !C.SourceOf().empty(), "each of its points comes from one of the map's");
	SIMTEST_CHECK(C.CoverAt(0) == 0.0f, "nothing laid yet");
}

void MeshTests()
{
	SIMTEST_SECTION("A real part: the Ranger's driver's door");
	std::vector<GlbPrimitive> Prims;
	std::string Err;
	SIMTEST_CHECK(ReadGlb("Data/Vehicles/ranger/parts/doorL.glb", Prims, &Err), ("reads " + Err).c_str());
	// Every part of every kind, her engine's cut-out fittings among them (Tools/vehicles/ancillaries.py writes
	// those files, and her engine's and frame's again without them): each reads, with the triangles its entry says.
	{
		bool bAll = true;
		int Files = 0;
		for (const char* K : Kinds)
		{
			DeadIronSim::Json J;
			DeadIronSim::Json::ParseFile(std::string("Data/Vehicles/") + K + "/vehicle.json", J, nullptr);
			const DeadIronSim::Json* Parts = J.Get("parts");
			if (!Parts) continue;
			for (const DeadIronSim::Json& E : Parts->A)
			{
				std::vector<GlbPrimitive> Ps;
				std::string Why;
				size_t Tris = 0;
				const bool bRead = ReadGlb(std::string("Data/Vehicles/") + K + "/" + E.Str("file"), Ps, &Why);
				for (const GlbPrimitive& P : Ps) Tris += P.Idx.size() / 3;
				++Files;
				if (!bRead || (E.Get("triangles") && Tris != size_t(E.Num("triangles"))))
				{
					bAll = false;
					std::printf("  %s/%s: %s (%zu triangles read, %d listed)\n", K, E.Str("file").c_str(), Why.c_str(), Tris, int(E.Num("triangles")));
				}
			}
		}
		SIMTEST_CHECK(bAll && Files > 300, "every part's model of every kind reads, with the triangles its entry lists");
	}
	Register R;
	R.LoadFile("Data/Vehicles/ranger/vehicle.json");
	const Place* Door = R.Find("doorL");
	bool bPaint = false;
	V3 Lo(1e9, 1e9, 1e9), Hi(-1e9, -1e9, -1e9);
	std::vector<V3> Pts, Ns;
	for (const GlbPrimitive& G : Prims)
	{
		for (const V3& Q : G.Pos)
		{
			Lo = V3(std::fmin(Lo.x, Q.x), std::fmin(Lo.y, Q.y), std::fmin(Lo.z, Q.z));
			Hi = V3(std::fmax(Hi.x, Q.x), std::fmax(Hi.y, Q.y), std::fmax(Hi.z, Q.z));
		}
		if (G.Material.rfind("paint", 0) == 0)
		{
			bPaint = true;
			std::vector<V3> Cm(G.Pos.size());
			for (size_t I = 0; I < Cm.size(); ++I) Cm[I] = G.Pos[I] * 100.0;
			SampleTriangles(Cm, G.Idx, Spray::Cell, Pts, &Ns);
		}
	}
	SIMTEST_CHECK(bPaint, "it has painted surfaces named by tag");
	SIMTEST_NEAR(Lo.y + Door->Pivot.y, 1.13, 0.02, "its mesh sits on its pivot (bottom)");
	SIMTEST_NEAR(Hi.y + Door->Pivot.y, 2.56, 0.02, "its mesh sits on its pivot (top)");
	Coverage C;
	C.T = Tool::Gun();
	SIMTEST_CHECK(C.Setup(Pts, Ns), "its paint takes a spray job");
	SIMTEST_CHECK(C.Measure().Seen > 200, "with a few hundred points a spray can get to");
	SIMTEST_CHECK(C.Dims[0] <= Spray::MaxDim && C.Dims[1] <= Spray::MaxDim && C.Dims[2] <= Spray::MaxDim, "and a mask that fits");
}
} // namespace

// Her fixings' turns (the person, 1 Dec 2026): undone anticlockwise, done up clockwise, seen at the head.
void ThreadTests()
{
	SIMTEST_SECTION("Threads: anticlockwise to undo, clockwise to do up");
	SIMTEST_CHECK(ClockSense(EThreadWay::Undo) == -1 && ClockSense(EThreadWay::DoUp) == 1, "undo anticlockwise, do up clockwise");
	// How a turn looks to someone at its head, worked out from the frame itself: the fixing's way out (+z)
	// points at them, a mark on its head starts at the top of their view and is turned a little.
	// Unreal (left-handed): looking down -z, +x is up the screen and +y to the right.
	auto SeenUE = [](double Angle) {
		const double Mx = std::cos(Angle), My = std::sin(Angle);   // (the turn's formula is the same in any frame)
		const double Sx = My, Sy = Mx;                                // on their screen, y up
		const double Cross = 0.0 * Sy - 1.0 * Sx;                     // from (0, 1) to (Sx, Sy): > 0 anticlockwise
		return Cross < 0 ? 1 : -1;                                    // +1 clockwise
	};
	// Right-handed (glTF): looking down -z, +x is to the right and +y up the screen.
	auto SeenRH = [](double Angle) {
		const double Sx = std::cos(Angle), Sy = std::sin(Angle);
		const double Cross = 1.0 * Sy - 0.0 * Sx;                     // from (1, 0)
		return Cross > 0 ? -1 : 1;
	};
	SIMTEST_CHECK(SeenUE(TurnAngleUE(EThreadWay::Undo, 0.3)) == -1, "Unreal: undoing turns it anticlockwise as you look at it");
	SIMTEST_CHECK(SeenUE(TurnAngleUE(EThreadWay::DoUp, 0.3)) == 1, "Unreal: doing it up turns it clockwise");
	SIMTEST_CHECK(SeenRH(TurnAngleRH(EThreadWay::Undo, 0.3)) == -1, "glTF: undoing anticlockwise");
	SIMTEST_CHECK(SeenRH(TurnAngleRH(EThreadWay::DoUp, 0.3)) == 1, "glTF: doing up clockwise");
	SIMTEST_CHECK(TurnAngleUE(EThreadWay::Undo, -0.3) == TurnAngleUE(EThreadWay::Undo, 0.3), "the amount's sign doesn't change the way");
	// The progress ring (screen y down, from the top): one step of it.
	auto RingSeen = [](int Sense) {
		const double A = -1.5707963 + Sense * 0.2;                    // the angle the caller draws to
		const double X = std::cos(A), Y = std::sin(A);                // y down
		return X > 0 ? 1 : -1;                                        // gone right from the top: clockwise
	};
	SIMTEST_CHECK(RingSeen(RingSense(EThreadWay::Undo)) == -1 && RingSeen(RingSense(EThreadWay::DoUp)) == 1, "its ring fills the way it turns");
}

int main()
{
	ThreadTests();
	RegisterTests();
	TorqueTests();
	FinishTests();
	CoverageTests();
	HoldTests();
	FinePaintTests();
	WorkMapTests();
	MeshTests();
	SIMTEST_SECTION("Spark and glow plugs (Docs/SparkPlugs.md): any plug in any of her holes for one");
	{
		Register Sc, Rg, Co;
		Sc.LoadFile("Data/Vehicles/scout/vehicle.json");
		Rg.LoadFile("Data/Vehicles/ranger/vehicle.json");
		Co.LoadFile("Data/Vehicles/colossus/vehicle.json");
		int SPlugs = 0, RGlow = 0, CGlow = 0;
		for (const Place& P : Sc.Places) SPlugs += P.Swap == "plug";
		// (The Scout's own glow plugs and injection pump are her diesel conversion's, extras: Docs/DieselConversion.md.)
		const bool bScoutGlowExtra = !Sc.Find("glow0") || (Sc.Find("glow0")->bAddon && Sc.Find("glow0")->Fuel == "diesel");
		const bool bScoutPumpExtra = !Sc.Find("injection") || Sc.Find("injection")->bAddon;
		for (const Place& P : Rg.Places) RGlow += P.Swap == "glow";
		for (const Place& P : Co.Places) CGlow += P.Swap == "glow";
		SIMTEST_CHECK(SPlugs == 4 && RGlow == 6 && CGlow == 8 && bScoutGlowExtra && !Rg.Find("plug0"), "four spark plugs on the Scout, six glow plugs on the Ranger, eight on the Colossus");
		const Place* P2 = Sc.Find("plug2");
		SIMTEST_CHECK(P2 && P2->bOpen && P2->Bolts.size() == 1 && P2->On.size() == 1 && P2->On[0] == "engine" && P2->Mass < 0.1 && SpecTorque(*P2) > 0, "a plug: on her engine, bonnet open, one fixing (its hex) for the torque wrench");
		SIMTEST_CHECK(Sc.Find("carburettor") && bScoutPumpExtra, "the Scout's carburettor where a diesel's injection pump is");
		Teardown T;
		T.Start(Sc, 0.3);
		T.SetOpen("lid", true);   // (her one-piece bonnet)
		// (Its plug lead pulled off it first: Docs/EngineFaults.md.)
		if (const Place* Lead = Sc.Find("lead1"))
		{
			for (size_t I = 0; I < Lead->Bolts.size(); ++I) T.TurnBolt("lead1", int(I), true, ToolFor(*Lead));
			SIMTEST_CHECK(T.TakeOff("lead1") == ERefusal::None, "her plug lead pulled off");
		}
		SIMTEST_CHECK(T.TurnBolt("plug1", 0, true, ETool::Spanner) == ERefusal::None && T.TakeOff("plug1") == ERefusal::None, "a plug screwed out and lifted off");
		SIMTEST_CHECK(T.SwapInto("plug3") == "plug1" && T.SwapInto("plug1") == "plug1", "a loose plug of any hole goes in the empty one");
		SIMTEST_CHECK(T.CanFit("scout", "plug1") == ERefusal::None && T.CanFit("drover", "plug1") == ERefusal::None, "and from any kind (a plug is a plug)");
		const V3 Near = Sc.Find("plug1")->Pivot;
		SIMTEST_CHECK(T.SwapInto("plug0", &Near) == "plug1", "the nearest empty hole to where you look");
		SIMTEST_CHECK(T.Fit("scout", "plug1") == ERefusal::None && T.BoltsOut("plug1") == 1u && T.SwapInto("plug0").empty(), "in, loose, to be screwed down; every hole full now");
		SIMTEST_CHECK(T.SwapInto("doorL") == "doorL", "any other part goes only in its own place");
		Teardown E;
		E.Start(Rg, 0.3);
		SIMTEST_CHECK(E.CanTakeOff("engine", true) == ERefusal::InTheWay || E.CanTakeOff("engine", true) == ERefusal::BonnetShut, "the Ranger's engine doesn't come out with her plugs and fittings in");
	}

	return SimTest::Finish("workshop_test");
}
