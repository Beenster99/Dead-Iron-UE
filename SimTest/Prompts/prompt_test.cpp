// The prompts' keys and buttons for the device in use (Sim/Prompts/PromptText, Docs/Prompts.md).
#include "simtest.h"
#include "Prompts/PromptPick.h"
#include "Prompts/PromptText.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using namespace DeadIronPrompts;
using DeadIronPad::EButton;

static std::string ReadFile(const std::string& Path)
{
	std::ifstream F(Path);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

// Unreal's EKeys names as FDIKeys::KeyName shows them.
static std::string Shown(const std::string& K)
{
	static const std::map<std::string, std::string> Names = {{"LeftMouseButton", "Left mouse"}, {"RightMouseButton", "Right mouse"},
		{"MouseScrollUp", "Wheel up"}, {"MouseScrollDown", "Wheel down"}, {"LeftShift", "Left Shift"}, {"LeftControl", "Left Ctrl"}, {"Comma", ","}, {"Period", "."},
		{"SpaceBar", "Space Bar"}, {"LeftBracket", "["}, {"RightBracket", "]"}, {"One", "1"}, {"Two", "2"}, {"Three", "3"}, {"Four", "4"},
		{"Five", "5"}, {"Six", "6"}, {"Seven", "7"}, {"Eight", "8"}, {"Nine", "9"}, {"Zero", "0"}};
	const auto It = Names.find(K);
	return It != Names.end() ? It->second : K;
}

static EButton Button(const std::string& K)
{
	static const std::map<std::string, EButton> Names = {{"Gamepad_FaceButton_Bottom", EButton::A}, {"Gamepad_FaceButton_Right", EButton::B},
		{"Gamepad_FaceButton_Left", EButton::X}, {"Gamepad_FaceButton_Top", EButton::Y}, {"Gamepad_LeftShoulder", EButton::LB},
		{"Gamepad_RightShoulder", EButton::RB}, {"Gamepad_LeftTrigger", EButton::LT}, {"Gamepad_RightTrigger", EButton::RT},
		{"Gamepad_Special_Left", EButton::View}, {"Gamepad_Special_Right", EButton::Menu}, {"Gamepad_LeftThumbstick", EButton::LS},
		{"Gamepad_RightThumbstick", EButton::RS}, {"Gamepad_DPad_Up", EButton::Up}, {"Gamepad_DPad_Down", EButton::Down},
		{"Gamepad_DPad_Left", EButton::Left}, {"Gamepad_DPad_Right", EButton::Right}};
	const auto It = Names.find(K);
	return It != Names.end() ? It->second : EButton::None;
}

// The game's actions with their default keys and pad buttons, read from Game/DIKeys.cpp's table.
static std::vector<FAction> GameActions()
{
	std::vector<FAction> Out;
	const std::string Src = ReadFile("Source/DeadIron/Game/DIKeys.cpp");
	const std::regex Row(
		"\\{TEXT\\(\"(\\w+)\"\\), TEXT\\(\"(?:[^\"\\\\]|\\\\.)*\"\\), (FD|F|D), \\w+, \\{(?:EKeys::(\\w+)|FKey\\(\\)), (?:EKeys::(\\w+)|FKey\\(\\))\\}, "
		"\\{(?:PAD_\\((\\w+)\\)|LB_\\((\\w+)\\)|NO_), (?:PAD_\\((\\w+)\\)|LB_\\((\\w+)\\)|NO_)\\}\\},");
	for (std::sregex_iterator It(Src.begin(), Src.end(), Row), End; It != End; ++It)
	{
		const std::smatch& M = *It;
		FAction A;
		A.Id = M[1].str();
		A.Where = M[2].str() == "FD" ? 3 : M[2].str() == "D" ? 2 : 1;
		for (int S = 0; S < 2; ++S)
		{
			A.Defaults[S] = M[3 + S].matched ? Shown(M[3 + S].str()) : std::string();
			A.Keys[S] = A.Defaults[S];
			const std::string Plain = M[5 + S * 2].str(), Lb = M[6 + S * 2].str();
			A.Pad[S] = Button(!Plain.empty() ? Plain : Lb);
			A.PadLB[S] = !Lb.empty();
		}
		Out.push_back(A);
	}
	Out.push_back(StickAction("Steer", 2, "A / D", "Left stick"));
	Out.push_back(StickAction("Walk", 1, "W A S D", "Left stick"));
	Out.push_back(StickAction("Look", 3, "Mouse", "Right stick"));
	return Out;
}

static std::vector<FAction> GActions;
static std::string On(EDevice D, bool bDriving, const std::string& Line)
{
	FContext C;
	C.Device = D;
	C.bDriving = bDriving;
	C.Actions = &GActions;
	return Resolve(Line, C);
}
static const EDevice Kb = EDevice::Keyboard, Xb = EDevice::Xbox, Ps = EDevice::PlayStation;

#define SAYS(Have, Want, What)                                                                         \
	do                                                                                                 \
	{                                                                                                  \
		const std::string H_ = (Have);                                                                 \
		if (H_ != (Want)) std::printf("       have \"%s\"\n       want \"%s\"\n", H_.c_str(), std::string(Want).c_str()); \
		SIMTEST_CHECK(H_ == (Want), What);                                                             \
	} while (0)

int main()
{
	GActions = GameActions();
	SIMTEST_SECTION("The game's actions, read from Game/DIKeys.cpp");
	SIMTEST_CHECK(GActions.size() > 60, "read the action table");

	SIMTEST_SECTION("The spray gun's colour keys");
	{
		SAYS(On(Kb, false, "{ColourPrev} {ColourNext}: colour"), ", .: colour", "the spray gun's colour keys: comma and full stop");
		SAYS(On(Xb, false, "{ColourPrev} {ColourNext}: colour"), "LB + D-pad left LB + D-pad right: colour", "and on a pad");
		const std::string Hands = ReadFile("Source/DeadIron/Workshop/DIWorkshopHands.cpp");
		SIMTEST_CHECK(Hands.find("Z X") == std::string::npos && Hands.find("{ColourPrev} {ColourNext}") != std::string::npos,
			"the spray gun's prompt names its bound keys, never a written-in Z X");
	}

	SIMTEST_SECTION("Tokens: the action's key, or its button on the pad in use");
	SAYS(On(Kb, false, "{Work}: pick up the jack"), "Left mouse: pick up the jack", "keyboard: the key bound to it");
	SAYS(On(Xb, false, "{Work}: pick up the jack"), "A: pick up the jack", "Xbox pad: its button");
	SAYS(On(Ps, false, "{Work}: pick up the jack"), "Cross: pick up the jack", "PlayStation pad: Sony's name for it");
	SAYS(On(Ps, false, "{Drop}: put it down"), "L1 + Cross: put it down", "an LB combo is two caps, L1 on a PlayStation pad");
	SAYS(On(Xb, true, "Hold {Starter} until she fires"), "Hold LB + A until it fires", "the starter is LB + A in the seat");
	SAYS(On(Ps, true, "{Leave}: get out"), "Triangle: get out", "Triangle gets out");
	SAYS(On(Ps, false, "{Help}: help"), "D-pad up: help", "help on foot is D-pad up");
	SAYS(On(Ps, true, "{Help}: help"), "Options: help", "help in the seat is the Options button (Menu)");
	SAYS(On(Xb, true, "{View}"), "View", "Xbox's View button");
	SAYS(On(Ps, true, "{View}"), "Create", "is the DualSense's Create");
	SAYS(On(Ps, true, "{Steer}: steer"), "Left stick: steer", "steering is the left stick on a pad");
	SAYS(On(Kb, true, "{Steer}: steer"), "A / D: steer", "and A / D on the keyboard");
	SAYS(On(Ps, false, "{Backpack}: backpack"), "L1 + D-pad up: backpack", "the backpack is LB + D-pad up");
	SAYS(On(Ps, false, "{Finish}: next finish"), "B: next finish", "no pad button: its key, the only way to do it");
	SAYS(On(Kb, false, "{NoSuchThing}"), "{NoSuchThing}", "an unknown token is left as written");

	SIMTEST_SECTION("Caps: what each is drawn as");
	{
		FContext C;
		C.Device = Ps;
		C.Actions = &GActions;
		const std::vector<FPiece> P = Parse("{Drop}: put it down", C);
		SIMTEST_CHECK(P.size() == 4 && P[0].bCap && P[0].Cap.Glyph == EGlyph::Shoulder && !P[1].bCap && P[1].Text == " + " && P[2].bCap &&
						  P[2].Cap.Glyph == EGlyph::Face && P[2].Cap.Button == EButton::A && P[3].Text == ": put it down",
			"L1, \"+\", the Cross face button, then the words");
		C.Device = Kb;
		const std::vector<FPiece> K = Parse("{Drop}: put it down", C);
		SIMTEST_CHECK(K.size() == 2 && K[0].bCap && K[0].Cap.Glyph == EGlyph::Key && K[0].Cap.Label == "G", "the keyboard's G as a key top");
		C.Device = Xb;
		const std::vector<FPiece> D = Parse("{AdjustUp}", C);
		SIMTEST_CHECK(D.size() == 1 && D[0].Cap.Glyph == EGlyph::DPad && D[0].Cap.Button == EButton::Right, "D-pad right as an arrow");
	}

	SIMTEST_SECTION("The keyboard names the prompts were written with follow the device too");
	SAYS(On(Ps, false, "Left mouse: pick up the jack (12 kg)"), "Cross: pick up the jack (12 kg)", "Left mouse is Work on foot");
	SAYS(On(Ps, false, "Hold left mouse: pour (2.0 l in the can)"), "Hold Cross: pour (2.0 l in the can)", "hold left mouse");
	SAYS(On(Kb, false, "Hold left mouse: pour"), "Hold Left mouse: pour", "on the keyboard it's still the left mouse");
	SAYS(On(Ps, false, "The jack under her: up 12 cm   Left mouse: pump it up   Right mouse: let it down"),
		"The jack under it: up 12 cm   Cross: pump it up   L1 + Triangle: let it down", "right mouse on foot is the second work, LB + Y");
	SAYS(On(Ps, false, "Carrying the jerry can (20 kg)   G: put it down   Q: in your pack"),
		"Carrying the jerry can (20 kg)   L1 + Cross: put it down   Circle: in your pack", "G and Q after two spaces");
	SAYS(On(Ps, false, "H: take the strap (2 on her)   \xC2\xB7   wheel: choose"), "L1 + R1: take the strap (2 on it)   \xC2\xB7   D-pad left / D-pad right: choose",
		"after a middle dot; the wheel is the D-pad's left and right");
	SAYS(On(Kb, false, "Mouse wheel: turn it on its hook"), "Wheel: turn it on its hook", "the mouse wheel on the keyboard");
	SAYS(On(Ps, false, "Mouse wheel: turn it on its hook"), "D-pad left / D-pad right: turn it on its hook", "and on a pad");
	SAYS(On(Ps, false, "The bench press: carry a bent part here and press E to lay it in"),
		"The bench press: carry a bent part here and press Cross to lay it in", "press E");
	SAYS(On(Ps, true, "Throttle   F1: all the controls"), "Throttle   Options: all the controls", "F1 in the seat is Options");
	SAYS(On(Ps, false, "Green: undo it (left mouse)   Amber: do it back up (right mouse)"),
		"Green: undo it (Cross)   Amber: do it back up (L1 + Triangle)", "in brackets");
	SAYS(On(Ps, true, "Gear lever   Left mouse: up / more   Right mouse: down / less"), "Gear lever   Cross: up / more   Right mouse: down / less",
		"in the seat, the left mouse is the cab's SeatWork");
	SAYS(On(Ps, false, "U: wind in   \xC2\xB7   Y: pay out"), "R2: wind in   \xC2\xB7   L2: pay out", "the winch at its box is on the triggers");

	SIMTEST_SECTION("Words that aren't keys are left alone");
	for (const char* Line : {"Stand the truck back on its wheels", "Job A: the bogged truck", "Fuel: 30%", "Pack 3.0 / 20 kg", "It's at 4 kg",
			 "Body hammer: look at a marked dent", "A wheel for corner 3", "The press: 40% bent", "Hold it still", "press on", "CB: a bearing on Tam"})
		SAYS(On(Ps, false, Line), Line, Line);

	SIMTEST_SECTION("A vehicle is \"it\" in every prompt (Prompts/PromptPick ItNotHer)");
	{
		struct FCase { const char* In; const char* Out; };
		const FCase Cases[] = {
			{"Her driver's door is on her left, beside the cab", "Its driver's door is on its left, beside the cab"},
			{"She turns over but won't fire: something is wrong with her.", "It turns over but won't fire: something is wrong with it."},
			{"Hold {Starter} (the starter) until she fires", "Hold {Starter} (the starter) until it fires"},
			{"She's running on her choke", "It's running on its choke"},
			{"jack her up at her left sill", "jack it up at its left sill"},
			{"tow her back to the shed", "tow it back to the shed"},
			{"her back bumper", "its back bumper"},
			{"start her first, then her first gear", "start it first, then its first gear"},
			{"keep her running at idle; her running gear", "keep it running at idle; its running gear"},
			{"let her cool", "let it cool"},
			{"the strap (2 on her)", "the strap (2 on it)"},
			{"under her:", "under it:"},
			{"stand her on herself", "stand it on itself"},
			{"the shed, the shelf, Shetland, other, there, hero", "the shed, the shelf, Shetland, other, there, hero"},
			{"{Her} stays a token", "{Her} stays a token"},
			// (The help's "What's wrong with it?" page: a link's topic id is a name, its words are words.)
			{"More: [[fix-at-her]] and [[fix-at-her|her engine]].", "More: [[fix-at-her]] and [[fix-at-her|its engine]]."},
			// (The fault-finding board's words, drawn through it: SDIDiagnosisPanel, SDIFlowChart.)
			{"THE RANGER: WHAT DOES SHE DO?", "THE RANGER: WHAT DOES IT DO?"},
			{"Pick what she does on the board to start her card", "Pick what it does on the board to start its card"},
			{"Fixed it: try her again", "Fixed it: try it again"},
			{"On her: Bonnet up: the torque wrench on her crank pulley's nut", "On it: Bonnet up: the torque wrench on its crank pulley's nut"},
			{"Open her manual at page 4", "Open its manual at page 4"},
			{"HER BATTERY", "ITS BATTERY"},
		};
		for (const FCase& C : Cases) SAYS(ItNotHer(C.In), C.Out, C.In);
		SAYS(On(Ps, false, "Her driver's door is on her left: stand there and press {Board}"), "Its driver's door is on its left: stand there and press Triangle",
			"what the box shows is said with \"it\", on a pad too");
	}

	SIMTEST_SECTION("Only what fits the moment: a tool in hand shows only its own keys (Prompts/PromptPick)");
	{
		const std::vector<FPickLine> L = {{"{Board}: get in the driving seat", EKind::Place}, {"The jack under its left sill   {Work}: pump it up", EKind::Work},
			{"{Map}: the CB set and the map", EKind::Place}, {"Done", EKind::Said}};
		auto Texts = [&L](const std::vector<size_t>& I) {
			std::string S;
			for (size_t i : I) S += (S.empty() ? "" : " | ") + L[i].Text;
			return S;
		};
		FPickState Hands;
		Hands.bHolding = true;
		SAYS(Texts(Pick(L, Hands, 6)), "The jack under its left sill   {Work}: pump it up | Done", "a tool in hand: no hints for where you stand");
		SAYS(Texts(Pick(L, FPickState(), 6)), "{Board}: get in the driving seat | The jack under its left sill   {Work}: pump it up | Done",
			"empty hands on foot at work: only a place hint that is a key to press here");
		const std::vector<FPickLine> Idle = {L[0], L[2], L[3]};
		std::string IdleSaid;
		for (size_t i : Pick(Idle, FPickState(), 6)) IdleSaid += (IdleSaid.empty() ? "" : " | ") + Idle[i].Text;
		SAYS(IdleSaid, "{Board}: get in the driving seat | {Map}: the CB set and the map | Done", "nothing to do with the hands: the place hints, in order");
		FPickState Seat;
		Seat.bDriving = true;
		SAYS(Texts(Pick(L, Seat, 6)), "The jack under its left sill   {Work}: pump it up | Done", "in the seat: no hints for where you'd stand");
		SAYS(Texts(Pick(L, FPickState(), 2)), "The jack under its left sill   {Work}: pump it up | Done", "too many: the place hints go first");
		std::vector<FPickLine> Many;
		for (int i = 0; i < 5; ++i) Many.push_back({"said " + std::to_string(i), EKind::Said});
		std::vector<size_t> Kept = Pick(Many, FPickState(), 6);
		SIMTEST_CHECK(Kept.size() == MostSaid && Kept.back() == 4 && Kept.front() == 5 - MostSaid, "only the newest of what was said back");
		std::vector<FPickLine> Work;
		for (int i = 0; i < 8; ++i) Work.push_back({"work " + std::to_string(i), EKind::Work});
		Kept = Pick(Work, FPickState(), 6);
		SIMTEST_CHECK(Kept.size() == 6 && Kept.front() == 2 && Kept.back() == 7, "too many lines from the hands: the newest kept");
	}

	SIMTEST_SECTION("The thing looked at, at the pointer: its name over what it is");
	{
		std::string N, A;
		SplitDescribed("Fuel lift pump: draws diesel from the tank to the injection pump", N, A);
		SAYS(N, "Fuel lift pump", "the name");
		SAYS(A, "draws diesel from the tank to the injection pump", "what it is");
		SplitDescribed("Wheel nut", N, A);
		SIMTEST_CHECK(N == "Wheel nut" && A.empty(), "a name alone");
	}

	SIMTEST_SECTION("Hints for where the player stands are said as such, so a tool in hand hides them");
	{
		// Every line of these, wherever it is said, must go through FDIPrompts::Place (not Add): they aren't about
		// anything in hand (the person, 1 Dec 2026, 0.8.0: "M: the CB set and the map" and the truck door's line
		// showed while doing something else).
		// (The CB set's "the CB set and the map" was one until 2026-12-09: it is now the set's click prompt, on what
		// the eyes are on, as the parts book's is, not a hint for where the player stands.)
		const char* PlaceWords[] = {"get in the driving seat", "driver's door is on"};
		int Found = 0;
		for (const auto& E : std::filesystem::recursive_directory_iterator("Source/DeadIron"))
		{
			if (!E.is_regular_file() || E.path().extension() != ".cpp" || E.path().string().find("Test") != std::string::npos) continue;
			std::ifstream In(E.path());
			std::string Ln;
			int N = 0;
			while (std::getline(In, Ln))
			{
				++N;
				for (const char* W : PlaceWords)
					if (Ln.find(W) != std::string::npos && Ln.find("TEXT(") != std::string::npos && Ln.find("//") == std::string::npos)
					{
						++Found;
						if (Ln.find("FDIPrompts::Place(") == std::string::npos)
						{
							std::printf("    %s:%d says \"%s\" but not through FDIPrompts::Place\n", E.path().string().c_str(), N, W);
							SIMTEST_CHECK(false, "a hint for where the player stands is put in the box as one");
						}
					}
			}
		}
		SIMTEST_CHECK(Found >= 2, "found the place hints in Source/");
	}

	SIMTEST_SECTION("A held thing whose own hands say its keys gets no carry line on top (the hoist's remote)");
	{
		// 0.9.0: with the hoist remote in hand the box said "Left mouse: put it down at the square" over the remote's
		// own "Left mouse: hook its back bumper". The kit's and the carry hands' lines leave out a thing that owns its prompt.
		const std::string Remote = ReadFile("Source/DeadIron/Hoist/DIHoistRemote.h");
		SIMTEST_CHECK(Remote.find("bool OwnsCarryPrompt() const override { return true; }") != std::string::npos, "the hoist remote owns its prompt");
		const std::string Kit = ReadFile("Source/DeadIron/Kit/DIKitComponent.cpp"), Carry = ReadFile("Source/DeadIron/Gear/DICarryHands.cpp");
		SIMTEST_CHECK(Kit.find("!Carried->OwnsCarryPrompt()") != std::string::npos, "the kit's carry line skips it");
		SIMTEST_CHECK(Carry.find("!I->OwnsCarryPrompt()") != std::string::npos, "the carry hands' truck-floor line skips it");
	}

	SIMTEST_SECTION("Rebinds are followed");
	{
		for (FAction& A : GActions)
			if (A.Id == "Interact") A.Keys[0] = "R";
		SAYS(On(Kb, false, "press E to lay it in"), "press R to lay it in", "the old prompt's E, rebound to R");
		SAYS(On(Kb, false, "{Interact}: open it"), "R: open it", "a token, rebound");
		for (FAction& A : GActions)
			if (A.Id == "Interact") A.Keys[0] = A.Defaults[0];
		for (FAction& A : GActions)
			if (A.Id == "Work") A.Pad[0] = EButton::RT;
		SAYS(On(Ps, false, "Left mouse: pick up"), "R2: pick up", "a pad button rebound");
		GActions = GameActions();
		for (FAction& A : GActions)
			if (A.Id == "Board") A.Keys[0].clear();
		SAYS(On(Kb, false, "{Board}: get in"), "not bound: get in", "an action with no key says so");
		GActions = GameActions();
	}

	SIMTEST_SECTION("Every prompt in Source/ on a pad has no mouse or click left in it");
	{
		namespace fs = std::filesystem;
		// The prompts' files: whatever adds to the band, or draws its own hints.
		const std::regex Literal("TEXT\\(\"((?:[^\"\\\\]|\\\\.)*)\"\\)");
		const std::regex Mouse("\\b([Mm]ouse|[Cc]lick)\\b");
		int Files = 0, Lines = 0;
		for (const fs::directory_entry& E : fs::recursive_directory_iterator("Source/DeadIron"))
		{
			const std::string Path = E.path().generic_string();
			if (!E.is_regular_file() || E.path().extension() != ".cpp") continue;
			// (Not the tests, the menus' key bindings page, the help screen, the Sim's plain code.)
			if (Path.find("Test") != std::string::npos || Path.find("/UI/DIMenus") != std::string::npos ||
				Path.find("/Help/") != std::string::npos || Path.find("/Sim/") != std::string::npos || Path.find("/Game/DIKeys") != std::string::npos)
				continue;
			const std::string Src = ReadFile(Path);
			if (Src.find("FDIPrompts") == std::string::npos && Src.find("SetPrompt") == std::string::npos) continue;
			++Files;
			std::istringstream In(Src);
			std::string L;
			int N = 0;
			while (std::getline(In, L))
			{
				++N;
				// (Logs and the setting names aren't prompts.)
				if (L.find("UE_LOG") != std::string::npos || L.find("Setting") != std::string::npos) continue;
				for (std::sregex_iterator It(L.begin(), L.end(), Literal), End; It != End; ++It)
				{
					const std::string S = (*It)[1].str();
					++Lines;
					for (bool bSeat : {false, true})
					{
						const std::string Out = On(Ps, bSeat, S);
						// (In the seat the right mouse, the cab lever the other way, has no pad button: the gears and hand
						// throttle have their own.)
						if (std::regex_search(Out, Mouse) && !(bSeat && Out.find("Right mouse") != std::string::npos))
						{
							std::printf("    %s:%d \"%s\" on a pad: \"%s\"\n", Path.c_str(), N, S.c_str(), Out.c_str());
							SIMTEST_CHECK(false, "a prompt still names the mouse on a pad");
						}
					}
				}
			}
		}
		std::printf("    %d files, %d strings\n", Files, Lines);
		SIMTEST_CHECK(Files > 8, "found the prompts' files");
	}
	return SimTest::Finish("prompt_test");
}
