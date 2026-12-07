// Her battery locker as drawn (Sim/Fix/Locker, Fix/UDIBatteryLocker; the person, 1 Dec 2026: "make the battery
// locker door open and shut so that I can see the battery and the terminals"), and the multimeter's screen
// ("the meter seems to show 12.6 v all the time and doesnt respond"): on every kind the batteries fit her
// locker, their free terminals can be seen from beside her with the door down, the door clears the ground,
// and the Blender models (Tools/fix/blender_battery_locker.py, Data/Tools/tools.json) are the sizes laid out.
#include "Fix/Charger.h"
#include "simtest.h"
#include "Fix/Locker.h"
#include "Vehicle/SimJson.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>

using namespace DeadIronFix;
using DeadIronSim::Json;
using DeadIronSim::V3;

namespace
{
// (The checks take a C string: built messages are kept here while they're printed.)
const char* M(const std::string& S)
{
	static std::string Keep;
	Keep = S;
	return Keep.c_str();
}

bool Inside(const V3& P, const V3& Lo, const V3& Hi, double Eps = 1e-6)
{
	return P.x >= Lo.x - Eps && P.x <= Hi.x + Eps && P.y >= Lo.y - Eps && P.y <= Hi.y + Eps && P.z >= Lo.z - Eps && P.z <= Hi.z + Eps;
}

double PyNum(const std::string& Text, const std::string& Name)
{
	// "NAME = 0.6" or "A, B = 0.1, 0.2" style: the value at Name's place.
	std::smatch M;
	const std::regex Line("(^|\\n)([A-Z_, ]+) = ([-0-9., ]+)[ ]*(#[^\\n]*)?\\n");
	for (auto It = std::sregex_iterator(Text.begin(), Text.end(), Line); It != std::sregex_iterator(); ++It)
	{
		std::string Names = (*It)[2], Values = (*It)[3];
		size_t I = 0;
		std::string N, V;
		while (true)
		{
			const size_t A = Names.find(','), B = Values.find(',');
			N = Names.substr(0, A), V = Values.substr(0, B);
			N.erase(0, N.find_first_not_of(' ')), N.erase(N.find_last_not_of(' ') + 1);
			if (N == Name) return std::stod(V);
			if (A == std::string::npos || B == std::string::npos) break;
			Names = Names.substr(A + 1), Values = Values.substr(B + 1);
			++I;
		}
	}
	return NAN;
}
} // namespace

int main()
{
	using namespace LockerModel;
	SIMTEST_SECTION("Every kind's locker holds her batteries, their terminals in sight");
	Json Works;
	std::string Err;
	if (!SIMTEST_CHECK(Json::ParseFile("Data/Fix/works.json", Works, &Err), M("Data/Fix/works.json reads " + Err))) return SimTest::Finish("locker_test");
	int Kinds = 0;
	for (const auto& KV : Works.O)
	{
		const Json* Box = KV.second.Get("locker");
		if (!Box || !Box->IsObject()) continue;
		++Kinds;
		const std::string K = KV.first;
		const V3 Lo(Box->Num("x0"), Box->Num("y0"), Box->Num("z0")), Hi(Box->Num("x1"), Box->Num("y1"), Box->Num("z1"));
		const LockerLayout L = LayoutOf(Lo, Hi);
		SIMTEST_CHECK(L.Scale >= 0.6 && L.Scale <= 1.0, M(K + ": her batteries drawn at a sensible size (" + std::to_string(L.Scale) + ")"));
		// The pair's corners all in the box.
		bool In = true;
		for (int c = 0; c < 8; ++c)
		{
			const V3 P(c & 1 ? PairX / 2 : -PairX / 2, c & 2 ? PairY : 0.0, c & 4 ? PairZ / 2 : -PairZ / 2);
			In = In && Inside(PairToDesign(L, P), Lo, Hi);
		}
		SIMTEST_CHECK(In, M(K + ": the battery pair fits inside her locker"));
		SIMTEST_CHECK(Inside(L.Plus, Lo, Hi) && Inside(L.Minus, Lo, Hi) && Inside(L.Terminals, Lo, Hi), M(K + ": her terminals are inside it"));
		SIMTEST_CHECK(Hi.y - L.Plus.y >= 0.03, M(K + ": room over the posts for the probes"));
		// The door on her outboard face, its hinge along the bottom.
		const double Out = L.Side > 0 ? Hi.x : Lo.x;
		SIMTEST_CHECK(std::fabs(std::fabs(Out) - std::max(std::fabs(Lo.x), std::fabs(Hi.x))) < 1e-9 && std::fabs(L.Hinge.x - Out) < 1e-9 && std::fabs(L.Hinge.y - Lo.y) < 1e-9, M(K + ": the door hangs on her outboard face, hinged at its foot"));
		// Open, its top edge (the box's height out from the hinge) clears the ground.
		const double Tip = Lo.y + (Hi.y - Lo.y) * std::cos(OpenDeg * 3.14159265358979 / 180.0);
		SIMTEST_CHECK(Tip > 0.05, M(K + ": the door dropped open clears the ground (" + std::to_string(Tip) + " m)"));
		// Stood beside her, 0.8 m out from the door, eyes at 1.65 m: the plus post is in sight under the box's top.
		for (const V3& Post : {L.Plus})
		{
			const V3 Eye(Out + L.Side * 0.8, 1.65, Post.z);
			const double U = (Out - Eye.x) / (Post.x - Eye.x);
			const double YAtFace = Eye.y + (Post.y - Eye.y) * U;
			SIMTEST_CHECK(YAtFace < Hi.y, M(K + ": the plus terminal can be seen through the open door from beside her"));
		}
		// On her left, outboard is -x.
		SIMTEST_CHECK((L.Plus.x - L.PairFoot.x) * L.Side > 0, M(K + ": the plus post is on the door's side of the pair"));
	}
	SIMTEST_CHECK(Kinds >= 9, M("every kind has a locker (" + std::to_string(Kinds) + ")"));
	{
		const LockerLayout Left = LayoutOf(V3(-1.16, 0.7, 0.3), V3(-0.56, 1.1, 0.9));
		SIMTEST_CHECK(Left.Side < 0 && std::fabs(Left.Hinge.x + 1.16) < 1e-9 && Left.Plus.x < Left.PairFoot.x, "a locker on her left opens to her left");
	}

	SIMTEST_SECTION("The door swings down and back up");
	double Open = 0;
	for (int i = 0; i < 100; ++i) Open = StepDoor(Open, true, SwingTime / 50.0);
	SIMTEST_NEAR(Open, 1.0, 1e-9, "opened, it gets all the way open");
	SIMTEST_NEAR(DoorDegrees(1.0), OpenDeg, 1e-9, "all the way open is 100 degrees, down past level");
	SIMTEST_NEAR(DoorDegrees(0.0), 0.0, 1e-9, "shut is shut");
	SIMTEST_CHECK(DoorDegrees(0.25) < DoorDegrees(0.5) && DoorDegrees(0.5) < DoorDegrees(0.75), "it swings steadily");
	for (int i = 0; i < 100; ++i) Open = StepDoor(Open, false, SwingTime / 50.0);
	SIMTEST_NEAR(Open, 0.0, 1e-9, "shut again");

	SIMTEST_SECTION("The multimeter's screen reads what it's on");
	SIMTEST_CHECK(MultimeterLcd(true, 24.63) == "24.6", "on her terminals it reads her volts (24.6)");
	SIMTEST_CHECK(MultimeterLcd(true, 11.98) == "12.0", "a flat pair (12.0)");
	SIMTEST_CHECK(MultimeterLcd(true, 25.4) != MultimeterLcd(true, 21.0), "it responds to her volts");
	SIMTEST_CHECK(MultimeterLcd(false, 24.6) == "0.0", "off her terminals: 0.0");
	SIMTEST_CHECK(MultimeterLcd(true, -3.0) == "0.0" && MultimeterLcd(true, 500.0) == "99.9", "kept on its screen");

	SIMTEST_SECTION("The Blender models are the sizes laid out");
	std::ifstream F("Tools/fix/blender_battery_locker.py");
	const std::string Py((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());
	SIMTEST_CHECK(!Py.empty(), "Tools/fix/blender_battery_locker.py reads");
	SIMTEST_NEAR(PyNum(Py, "BOX_X"), BoxX, 1e-9, "the box across");
	SIMTEST_NEAR(PyNum(Py, "BOX_Y"), BoxZ, 1e-9, "the box along her (Blender y)");
	SIMTEST_NEAR(PyNum(Py, "BOX_Z"), BoxY, 1e-9, "the box up (Blender z)");
	SIMTEST_NEAR(PyNum(Py, "PLUS_X"), PlusX, 1e-9, "the plus post across");
	SIMTEST_NEAR(PyNum(Py, "MINUS_X"), MinusX, 1e-9, "the minus post across");
	SIMTEST_NEAR(PyNum(Py, "POST_Y"), PostZ, 1e-9, "the posts along");
	SIMTEST_NEAR(PyNum(Py, "POST_Z"), PostY, 1e-9, "the posts' tops");
	Json Tools;
	if (SIMTEST_CHECK(Json::ParseFile("Data/Tools/tools.json", Tools, &Err), M("Data/Tools/tools.json reads " + Err)))
	{
		const Json* T = Tools.Get("tools");
		for (const char* Id : {"lockerBox", "lockerDoor", "lockerBatteries", "meterProbeRed", "meterProbeBlack"})
		{
			const Json* E = T ? T->Get(Id) : nullptr;
			SIMTEST_CHECK(E && E->Get("fitted"), M(std::string(Id) + " is made and marked fitted (Tools/fix/blender_battery_locker.py)"));
		}
		const Json* B = T ? T->Get("lockerBatteries") : nullptr;
		const Json* S = B && B->Get("sockets") ? B->Get("sockets")->Get("Plus") : nullptr;
		const Json* At = S ? S->Get("at") : nullptr;
		SIMTEST_CHECK(At && std::fabs(At->At(0) - PlusX) < 1e-6 && std::fabs(At->At(1) - PostZ) < 1e-6 && std::fabs(At->At(2) - PostY) < 1e-6,
			"the batteries' model has its Plus socket where the plus post is laid out");
		const Json* Bounds = B ? B->Get("bounds_blender_m") : nullptr;
		if (SIMTEST_CHECK(Bounds != nullptr, "the batteries' model's size is recorded"))
		{
			const Json *Lo = Bounds->Get("min"), *Hi = Bounds->Get("max");
			SIMTEST_CHECK(Hi->At(0) - Lo->At(0) <= PairX + 1e-3 && Hi->At(1) - Lo->At(1) <= PairZ + 1e-3 && Hi->At(2) - Lo->At(2) <= PairY + 0.05,
				"the batteries' model is no bigger than the pair laid out (with its leads)");
			// Placed in every kind's locker, the whole model (leads, bolts, nuts) inside its box.
			for (const auto& KV : Works.O)
			{
				const Json* Box = KV.second.Get("locker");
				if (!Box || !Box->IsObject()) continue;
				const V3 BLo(Box->Num("x0"), Box->Num("y0"), Box->Num("z0")), BHi(Box->Num("x1"), Box->Num("y1"), Box->Num("z1"));
				const LockerLayout L = LayoutOf(BLo, BHi);
				bool In = true;
				for (int c = 0; c < 8; ++c)
					// (Blender's x across, y along, z up: the pair's x, z, y.)
					In = In && Inside(PairToDesign(L, V3(c & 1 ? Hi->At(0) : Lo->At(0), c & 4 ? Hi->At(2) : Lo->At(2), c & 2 ? Hi->At(1) : Lo->At(1))), BLo, BHi);
				SIMTEST_CHECK(In, M(KV.first + ": the batteries' whole model sits inside her locker"));
			}
		}
		const Json* Meter = T ? T->Get("multimeter") : nullptr;
		SIMTEST_CHECK(Meter && Meter->Get("sockets") && Meter->Get("sockets")->Get("Lcd"), "the multimeter's model has its Lcd socket for the live reading");
	}
	std::ifstream HF("Tools/tools/blender_hand_tools.py");
	const std::string Hand((std::istreambuf_iterator<char>(HF)), std::istreambuf_iterator<char>());
	const size_t A = Hand.find("def build_multimeter"), Bm = Hand.find("\ndef ", A + 5);
	SIMTEST_CHECK(A != std::string::npos && Hand.substr(A, Bm - A).find("\"126\"") == std::string::npos,
		"no reading is baked into the multimeter's glass (it read 12.6 whatever it was on)");
	SIMTEST_SECTION("The battery charger (Sim/Fix/Charger.h)");
	SIMTEST_CHECK(PairCharge(0) == 100 && PairCharge(100) == 0 && PairAmount(PairCharge(37)) == 37, "a pair's kit amount is how flat it is: 0 a charged pair");
	SIMTEST_CHECK(Charged(20, false, true, 60) == 20, "switched off, nothing charges");
	SIMTEST_CHECK(Charged(20, true, false, 60) == 20, "with its clamps on nothing, nothing charges");
	SIMTEST_NEAR(Charged(20, true, true, 60), 20 + 100.0 * 60 / ChargerFullSeconds, 1e-9, "switched on and clamped, it charges at its rate");
	SIMTEST_CHECK(Charged(95, true, true, 600) == 100, "and stops when full");
	SIMTEST_CHECK(ChargerLcd(false, true, 50) == "OFF" && ChargerLcd(true, false, 50) == "- -", "its display: OFF, and - - with no battery on");
	SIMTEST_CHECK(ChargerLcd(true, true, 36.6) == "37%" && ChargerLcd(true, true, 99.8) == "FULL", "its display shows the state of charge");
	SIMTEST_CHECK(ChargerLcd(true, true, 10) != ChargerLcd(true, true, Charged(10, true, true, 30)), "and it moves as the pair charges");
	SIMTEST_CHECK(PairName(100) == "Charged batteries" && PairName(5) == "Flat batteries" && PairName(50) == "Batteries (50% charged)", "a pair is named by its charge");
	SIMTEST_CHECK(FitChargeMin > 50 && ChargerFullSeconds >= 60 && ChargerFullSeconds <= 300, "a flat pair takes one to five minutes, and a half-charged pair isn't worth fitting");

	return SimTest::Finish("locker_test");
}
