// The prompts' keys and buttons for the device in use (Sim/Prompts/PromptText, Docs/Prompts.md).
#include "simtest.h"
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

	SIMTEST_SECTION("Tokens: the action's key, or its button on the pad in use");
	SAYS(On(Kb, false, "{Work}: pick up the jack"), "Left mouse: pick up the jack", "keyboard: the key bound to it");
	SAYS(On(Xb, false, "{Work}: pick up the jack"), "A: pick up the jack", "Xbox pad: its button");
	SAYS(On(Ps, false, "{Work}: pick up the jack"), "Cross: pick up the jack", "PlayStation pad: Sony's name for it");
	SAYS(On(Ps, false, "{Drop}: put it down"), "L1 + Cross: put it down", "an LB combo is two caps, L1 on a PlayStation pad");
	SAYS(On(Xb, true, "Hold {Starter} until she fires"), "Hold LB + A until she fires", "the starter is LB + A in the seat");
	SAYS(On(Ps, true, "{Leave}: get out"), "Triangle: get out", "Triangle gets out");
	SAYS(On(Ps, false, "{Help}: help"), "D-pad up: help", "help on foot is D-pad up");
	SAYS(On(Ps, true, "{Help}: help"), "Options: help", "help in the seat is the Options button (Menu)");
	SAYS(On(Xb, true, "{View}"), "View", "Xbox's View button");
	SAYS(On(Ps, true, "{View}"), "Create", "is the DualSense's Create");
	SAYS(On(Ps, true, "{Steer}: steer"), "Left stick: steer", "steering is the left stick on a pad");
	SAYS(On(Kb, true, "{Steer}: steer"), "A / D: steer", "and A / D on the keyboard");
	SAYS(On(Ps, false, "{Backpack}: backpack"), "L1 + D-pad up: backpack", "the backpack is LB + D-pad up");
	SAYS(On(Ps, false, "{ColourNext}: next colour"), ".: next colour", "no pad button: its key, the only way to do it");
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
		"The jack under her: up 12 cm   Cross: pump it up   L1 + Triangle: let it down", "right mouse on foot is the second work, LB + Y");
	SAYS(On(Ps, false, "Carrying the jerry can (20 kg)   G: put it down   Q: in your pack"),
		"Carrying the jerry can (20 kg)   L1 + Cross: put it down   Circle: in your pack", "G and Q after two spaces");
	SAYS(On(Ps, false, "H: take the strap (2 on her)   \xC2\xB7   wheel: choose"), "L1 + R1: take the strap (2 on her)   \xC2\xB7   D-pad left / D-pad right: choose",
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
	for (const char* Line : {"Stand the truck back on her wheels", "Job A: the bogged truck", "Fuel: 30%", "Pack 3.0 / 20 kg", "She's at 4 kg",
			 "Body hammer: look at a marked dent", "A wheel for corner 3", "The press: 40% bent", "Hold it still", "press on", "CB: a bearing on Tam"})
		SAYS(On(Ps, false, Line), Line, Line);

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
