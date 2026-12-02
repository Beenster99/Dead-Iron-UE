#include "Fix/Diagnosis.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "Fix/Faults.h"

namespace DeadIronFix
{
void AddEngineDiagnoses(std::vector<Diagnosis>& L);
// (D4: the running gear's diagnoses, GearDiagnosis.inl at the end of this file.)
namespace GearDiagnosisDetail
{
void AddGearDiagnoses(std::vector<Diagnosis>& L);
} // namespace GearDiagnosisDetail

namespace
{
#include "Fix/MachineDiagnosis.inl"

std::vector<Diagnosis> MakeDiagnoses()
{
	std::vector<Diagnosis> L;
	// ---- what stops her turning over ----
	L.push_back({"drownedEngine", "Drowned engine", "diagnose-engine", 10,
		"After deep water: a knock, she stopped dead, and now the starter only clunks; nothing turns.",
		"Water got into her cylinders through the air intake. The engine is hydraulically locked.",
		{"Open the bonnet and take the torque wrench (2) to her injectors' pipe nuts to crack them.",
			"Get in and turn her over: water spurts from the injectors. Keep turning until fuel or air comes instead.",
			"Do the pipe nuts up again with the torque wrench (2), then start her. (A petrol engine, the Scout: screw her spark plugs out instead, and back in after.)"}});
	L.push_back({"seizedEngine", "Seized engine", "diagnose-engine", 11,
		"The starter clunks in and strains, the volts dip and hold, nothing turns. In gear her wheels won't roll.",
		"Her engine has seized solid. Nothing at the roadside frees it.",
		{"Tow or winch her back to the shed.",
			"Order a new engine for her from the parts book.",
			"Take off the engine's fittings, then lift the old engine out with the engine crane and the new one in."}});
	L.push_back({"flatBatteries", "Flat batteries", "diagnose-electrics", 20,
		"A click, or a slow groan; she never cranks properly, and the cab's volts collapse as you try.",
		"Her batteries are worn out and nearly flat.",
		{"Open her battery locker and put the multimeter (5) on the terminals: well under 24 V.",
			"Clamp the booster pack's leads on her terminals and start her, or fit a charged pair of batteries (from the bench or the parts book).",
			"A booster start only gets her going: fit the charged pair before a long drive."}});
	L.push_back({"seizedStarter", "Seized starter", "diagnose-electrics", 21,
		"One clunk when you press the starter, the volts sag and stay down, and nothing turns.",
		"Her starter motor has seized. Her batteries are fine.",
		{"Check the multimeter (5) on her batteries reads about 24 V or more, so it isn't them.",
			"Order a new starter motor for her from the parts book (engine fittings).",
			"Bonnet open: undo the old starter's bolts with the torque wrench (2), lift it off, fit the new one and do its bolts up."}});
	L.push_back({"weakStarter", "Worn starter", "diagnose-electrics", 22,
		"She turns over too slowly to fire, though the volts hardly dip.",
		"Her starter motor's brushes are worn out.",
		{"Check the multimeter (5) on her batteries reads 24 V or more while you crank: it does, so the batteries are fine.",
			"Order a new starter motor for her from the parts book (engine fittings).",
			"Bonnet open: undo the old starter with the torque wrench (2) and fit the new one."}});
	L.push_back({"dampStarter", "Damp starter", "diagnose-electrics", 23,
		"After a ford: a slow, weak starter, and her batteries keep running down.",
		"Her starter and dynamo are wet. Beads of water sit on both.",
		{"Open the bonnet and look at the starter and dynamo: beads of water.",
			"Take the water dispersant and hold Left mouse at them until they read dry.",
			"If her batteries are down too, use the booster pack to start her."}});
	// ---- her plugs (Dead Iron UE: each a part of its own, Docs/SparkPlugs.md) ----
	L.push_back({"fouledPlugs", "Fouled spark plugs", "diagnose-electrics", 24,
		"A petrol engine (the Scout) cranks well with the ignition on, smells of petrol, and won't fire, or coughs on one cylinder.",
		"Her spark plugs are fouled with oil and soot: the spark won't jump them.",
		{"Bonnet open: screw a plug out with the torque wrench (2) and look at it: black and oily.",
			"Order new spark plugs from the parts book (one for each fouled plug).",
			"Take each fouled plug out (a click lifts it into your hand), put a new one in its hole and screw it down with the torque wrench (2)."}});
	L.push_back({"burntGlowPlugs", "Burnt-out glow plugs", "diagnose-electrics", 25,
		"A diesel from cold cranks and cranks with white smoke and won't fire; warm, or on starting spray, she goes.",
		"Her glow plugs are burnt out: nothing warms her cylinders for a cold start.",
		{"Starting spray in her air intake gets her going today.",
			"Order new glow plugs from the parts book, one per cylinder.",
			"Bonnet open: screw each old glow plug out with the torque wrench (2), put a new one in and screw it down."}});
	// ---- what stops her firing ----
	L.push_back({"emptyTank", "Dry tank", "diagnose-fuel", 30,
		"She cranks strongly but never fires, and there is no smoke at all.",
		"Her tank is dry (the fuel gauge's sender sticks, so don't trust the gauge).",
		{"Take her fuel cap off and pour in diesel from a jerry can.",
			"A tank run dry lets air into the line: bleed her too (Air in the fuel line)."}});
	L.push_back({"airInLine", "Air in the fuel line", "diagnose-fuel", 31,
		"She cranks strongly but never fires, and there is no smoke.",
		"Her fuel line, filter and pump are full of air.",
		{"Bonnet open: crack the bleed screw with the torque wrench (2).",
			"Hold Left mouse at the primer to pump it until solid fuel comes out of the bleed screw (about 13 strokes), not air.",
			"Do the bleed screw up again, then start her."}});
	L.push_back({"waterInFilter", "Water in the fuel filter", "diagnose-fuel", 32,
		"She cranks with white smoke and won't fire, or runs rough and dies.",
		"There's water in her fuel filter's glass bowl.",
		{"Bonnet open: look at the filter's glass bowl: a layer of water under the fuel.",
			"Open the drain tap under the bowl with your hands and let it run until fuel comes instead of water, then shut it.",
			"The tap lets air in: bleed her at the bleed screw and primer (Air in the fuel line)."}});
	L.push_back({"seizedStop", "Seized stop lever", "diagnose-fuel", 33,
		"She cranks strongly with no smoke, though fuel reaches the pump. The cab's stop knob won't move the lever.",
		"The stop lever on her injection pump has rusted solid at stop.",
		{"Bonnet open: the bleed screw gives solid fuel at once, so it isn't air.",
			"Put penetrating oil (6) on the stop lever on the side of her injection pump.",
			"Hold Left mouse at the lever to work it by hand until it frees (about 8 goes)."}});
	L.push_back({"lowCompression", "Worn engine", "diagnose-engine", 40,
		"She spins over freely but won't fire cold; once going she's weak, with blue-grey smoke.",
		"Her engine is worn and low on compression.",
		{"Keep cranking: she may catch once she warms. Keep an eye on her oil, she burns it.",
			"The cure is a new engine from the parts book, put in with the engine crane."}});
	// ---- what she does on the move ----
	L.push_back({"strippedGearbox", "Stripped gearbox", "diagnose-running-gear", 50,
		"The lever goes into gear and the engine revs, but nothing drives.",
		"Her gearbox's teeth are stripped.",
		{"Tow her back to the shed.",
			"Order a new gearbox for her from the parts book.",
			"Lift the old gearbox out and the new one in with the engine crane."}});
	L.push_back({"stuckBrakes", "Brakes rusted on", "diagnose-running-gear", 51,
		"She drags and the engine labours to move her, as if the handbrake were on.",
		"Her rear brakes have rusted on.",
		{"Check the handbrake is off.",
			"Drive her gently forward and back a few times: the brakes wear free."}});
	L.push_back({"slackHandbrake", "Slack handbrake", "diagnose-running-gear", 52,
		"The handbrake lever comes right up and she still rolls away on a slope.",
		"Her handbrake doesn't hold.",
		{"Never leave her on a slope: park on the flat, in gear.",
			"The cure is a new rear axle from the parts book (jack her up, wheels off, axle off and on)."}});
	L.push_back({"flatTyre", "Flat tyre", "diagnose-running-gear", 53,
		"She sits low on one corner, drags and steers heavily.",
		"Wheel {wheel}'s tyre is down flat.",
		{"Take the foot pump (7) to wheel {wheel} and hold Left mouse until the tyre is up."}});
	L.push_back({"perishedTyre", "Perished tyre", "diagnose-running-gear", 54,
		"A tyre goes down again soon after it's pumped up.",
		"Wheel {wheel}'s tyre is perished and leaks.",
		{"Pump it up with the foot pump (7) to get her home.",
			"Order a new wheel and tyre for wheel {wheel} from the parts book.",
			"Jack her up at that wheel (4), undo the wheel nuts with the torque wrench (2), lift the old wheel off and fit the new one."}});
	L.push_back({"missingTyre", "Missing tyre", "diagnose-running-gear", 55,
		"She's on a bare rim: low, noisy, and she steers badly.",
		"Wheel {wheel} has no tyre on it.",
		{"Order a new wheel and tyre for wheel {wheel} from the parts book.",
			"Jack her up at that wheel (4), undo the wheel nuts with the torque wrench (2) and swap the wheel."}});
	L.push_back({"brokenWheel", "Broken wheel", "diagnose-running-gear", 56,
		"A tyre that never holds air, on a rim that's cracked and buckled.",
		"Wheel {wheel} is broken: the rim won't hold air.",
		{"The foot pump does nothing here.",
			"Order a new wheel and tyre for wheel {wheel} from the parts book.",
			"Jack her up at that wheel (4), undo the wheel nuts with the torque wrench (2) and swap the wheel."}});
	// ---- what she loses ----
	L.push_back({"radiatorLeak", "Leaking radiator", "diagnose-engine", 60,
		"Water drips from under her nose; the water gauge climbs and she steams once she's hot.",
		"Her radiator leaks.",
		{"Top her water up (radiator cap off, pour from a can of water) to get her home, and watch the water gauge.",
			"Order a new radiator for her from the parts book and swap it in the shed."}});
	L.push_back({"oilLeak", "Oil leak", "diagnose-engine", 61,
		"Oil drips from under her engine; the dipstick shows less after every run.",
		"Her engine weeps oil (her engine is one piece: a Thane or a Sixty).",
		{"Keep her topped up: oil cap off, pour from a can of engine oil, check the dipstick.",
			"The cure is a new engine from the parts book, put in with the engine crane."}});
	// ---- the six oil leaks you can trace (Docs/OilLeaks.md) ----
	L.push_back({"sumpPlugLeak", "Sump plug weeping", "diagnose-oil-leaks", 62,
		"One neat spot of oil on the sump plug and a drip straight under it; the rest of her dry.",
		"Her sump plug weeps: it is loose, or its copper washer is flat.",
		{"Put a tub under the plug. Undo it with the torque wrench and do it back up (a loose one is then dry).",
			"Still weeping: drain her, fit a new copper washer from the parts book as the plug goes back in (have it in your kit), and refill."}});
	L.push_back({"oilFilterLeak", "Oil filter weeping", "diagnose-oil-leaks", 63,
		"The oil filter and the block under it wet after a run, dry after a night standing.",
		"Her oil filter weeps at its seal: loose, or the seal is perished.",
		{"Take the filter off by hand and screw it back on firmly (a loose one is then dry).",
			"Still weeping: order a new oil filter from the parts book and fit that."}});
	L.push_back({"rockerCoverLeak", "Rocker cover gasket", "diagnose-oil-leaks", 64,
		"The top of her engine is wet; a streak runs down the side of the block to the back of the sump.",
		"Her rocker cover gasket leaks.",
		{"Have a rocker cover gasket from the parts book in your kit.",
			"Bonnet up, undo the rocker cover's nuts with the torque wrench, lift it off and put it back on: the new gasket goes on with it. Nuts back to torque."}});
	L.push_back({"sumpGasketLeak", "Sump gasket", "diagnose-oil-leaks", 65,
		"A wet band right round the top edge of the sump, drips along its lower edges, the plug itself dry.",
		"Her sump gasket leaks.",
		{"Drain her oil into a tub (sump plug out).",
			"Have a sump gasket in your kit. Undo the sump's bolts from under her, drop it and put it back: the new gasket goes on with it.",
			"Plug back in, refill with engine oil to the dipstick's mark."}});
	L.push_back({"rearSealLeak", "Rear crankshaft seal", "diagnose-oil-leaks", 66,
		"Oil drips from the bottom of the bellhousing, between engine and gearbox; her clutch begins to slip.",
		"Her rear crankshaft seal leaks.",
		{"Take the gearbox out (the engine crane or hoist by its eye).",
			"Pull the old seal off the back of the engine by hand and fit a new rear seal from the parts book.",
			"If her clutch slips, its plate is soaked: a new one (or a new gearbox) goes in before the gearbox goes back."}});
	L.push_back({"headGasketLeak", "Head gasket (oil side)", "diagnose-oil-leaks", 67,
		"A wet line along the joint of head and block, brown sludge under the radiator cap, murky water.",
		"Her head gasket leaks on its oil side.",
		{"Have a head gasket set from the parts book in your kit.",
			"Rocker cover off, then the head's bolts with the torque wrench, and lift the head with the crane or hoist by its eye.",
			"Lower it back on: the new gasket goes in. Head bolts back to torque, rocker cover back on.",
			"Drain and refill her water to clear the sludge."}});
	// (D3: the engine faults of the fault-finding stage, EngineDiagnosis.inl.)
	AddEngineDiagnoses(L);
	// (D4) Charging and lamps, clutch and gearbox, axles, brakes, steering and suspension.
	GearDiagnosisDetail::AddGearDiagnoses(L);
	// (D5) Special machines: tracks, winch and PTO, cranes and legs, trailers, fitted kit.
	AddMachineDiagnoses(L);
	std::stable_sort(L.begin(), L.end(), [](const Diagnosis& A, const Diagnosis& B) { return A.Order < B.Order; });
	return L;
}

std::string FillIn(std::string S, const std::string& From, const std::string& To)
{
	for (size_t At = S.find(From); At != std::string::npos; At = S.find(From, At + To.size())) S.replace(At, From.size(), To);
	return S;
}

std::string PercentOf(double V) { return std::to_string(int(std::lround(std::clamp(V, 0.0, 1.0) * 100))); }
} // namespace

const std::vector<Diagnosis>& Diagnoses()
{
	static const std::vector<Diagnosis> L = MakeDiagnoses();
	return L;
}

const Diagnosis* DiagnosisOf(const std::string& Fault)
{
	for (const Diagnosis& D : Diagnoses())
		if (Fault == D.Fault) return &D;
	return nullptr;
}

int WheelNumber(const char* Slot)
{
	if (!Slot || std::strncmp(Slot, "wheel", 5) != 0 || !Slot[5]) return 0;
	for (const char* C = Slot + 5; *C; ++C)
		if (*C < '0' || *C > '9') return 0;
	return std::atoi(Slot + 5) + 1;
}

bool HasTrouble(const HerLook& Her)
{
	for (const std::string& F : Her.Faults)
		if (DiagnosisOf(F)) return true;
	return Her.Water < LowWater || Her.Oil < LowOil;
}

std::string HerFaultsTopic(const HerLook& Her)
{
	const std::string Name = Her.Name.empty() ? std::string("This truck") : "The " + Her.Name;
	std::string T;
	T += "---\n";
	T += std::string("id: ") + HerFaultsId + "\n";
	T += std::string("title: ") + HerFaultsTitle + "\n";
	T += "section: Diagnosing faults\n";
	T += "order: 0\n";
	T += "keywords: cheat, hint, hints, what's wrong, whats wrong, her faults, this truck, diagnose, diagnosis\n";
	T += "---\n";
	// Her faults with a diagnosis, in the order to see to them.
	std::vector<const Diagnosis*> Found;
	for (const std::string& F : Her.Faults)
		if (const Diagnosis* D = DiagnosisOf(F))
			if (std::find(Found.begin(), Found.end(), D) == Found.end()) Found.push_back(D);
	std::stable_sort(Found.begin(), Found.end(), [](const Diagnosis* A, const Diagnosis* B) { return A->Order < B->Order; });
	const bool bLowWater = Her.Water < LowWater, bLowOil = Her.Oil < LowOil;
	if (Found.empty() && !bLowWater && !bLowOil)
	{
		T += Name + " has nothing wrong with her that the game knows of: no fault, and her water and oil are up.\n\n";
		if (!Her.bRunning)
		{
			if (Her.bMasterOff) T += "- Her master switch is off: turn it on before you try the starter.\n";
			if (Her.bPetrol) T += "- She's a petrol engine: from cold pull her choke out (the stop knob) to start her, and push it in once she's warm.\n";
			else if (Her.bStopPulled) T += "- Her stop knob is pulled out: push it in, or she will never fire.\n";
			T += "- Hold the starter until she fires ([[driving]]).\n\n";
		}
		T += "To learn how to find faults for yourself, see [[diagnose]].\n";
		return T;
	}
	T += Name + ", as she is right now. **This page gives the game away:** if you'd rather find it yourself, go by "
		"[[diagnose]] and [[diagnose-sounds]] instead.\n\n";
	if (Found.size() > 1) T += "See to them in this order: what stops her starting first.\n\n";
	int N = 0;
	for (const Diagnosis* D : Found)
	{
		const FaultDef* F = FaultById(D->Fault);
		const int Wheel = F ? WheelNumber(F->Slot) : 0;
		const std::string W = Wheel ? std::to_string(Wheel) : std::string("one");
		T += "## " + std::to_string(++N) + ". " + D->Name + "\n";
		T += std::string("What she does: ") + D->Symptom + "\n\n";
		T += "> " + FillIn(D->Cheat, "{wheel}", W) + "\n\n";
		int Step = 0;
		for (const char* S : D->Steps) T += std::to_string(++Step) + ". " + FillIn(S, "{wheel}", W) + "\n";
		T += std::string("\nMore: [[") + D->Topic + "]].\n\n";
	}
	if (bLowWater || bLowOil)
	{
		T += "## " + std::to_string(++N) + ". Low on " + (bLowWater && bLowOil ? "water and oil" : bLowWater ? "water" : "oil") + "\n";
		if (bLowWater)
			T += "- Her radiator is about " + PercentOf(Her.Water) + " % full. Bonnet open, radiator cap off, pour from a **can of water** until it's full, cap back on. Low, she overheats on the drive.\n";
		if (bLowOil)
			T += "- Her dipstick shows about " + PercentOf(Her.Oil) + " %. Bonnet open, oil cap off, pour from a **can of engine oil**, check the dipstick, cap back on.\n";
		T += "\nMore: [[fix-at-her]].\n";
	}
	return T;
}
} // namespace DeadIronFix

// The engine faults of fault-finding stage D3 (generated by Tools/fix/engine_diagnosis.py).
#include "Fix/EngineDiagnosis.inl"
// (D4) The running gear's diagnoses (Docs/RunningGear.md).
#include "Fix/GearDiagnosis.inl"
