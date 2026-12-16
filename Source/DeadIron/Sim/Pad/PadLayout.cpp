#include "Pad/PadLayout.h"

#include <cmath>
#include <cstring>

namespace DeadIronPad
{
float Shape(float V, float Dead)
{
	const float A = std::fabs(V);
	if (A < Dead || Dead >= 1.f) return 0.f;
	const float Out = (std::fmin(A, 1.f) - Dead) / (1.f - Dead);
	return V < 0.f ? -Out : Out;
}

float Steer(float X, float Dead, float Curve)
{
	const float S = Shape(X, Dead);
	const float Out = std::pow(std::fabs(S), Curve);
	return S < 0.f ? -Out : Out;
}

float Trigger(float V)
{
	if (!(V > FTuning::TriggerDead)) return 0.f;
	return V > 1.f ? 1.f : V;
}

bool Runs(float X, float Y)
{
	const float SX = Shape(X), SY = Shape(Y);
	return std::sqrt(SX * SX + SY * SY) >= FTuning::RunStick;
}

const char* ButtonName(EButton B)
{
	switch (B)
	{
	case EButton::A: return "A";
	case EButton::B: return "B";
	case EButton::X: return "X";
	case EButton::Y: return "Y";
	case EButton::LB: return "LB";
	case EButton::RB: return "RB";
	case EButton::LT: return "LT";
	case EButton::RT: return "RT";
	case EButton::View: return "View";
	case EButton::Menu: return "Menu";
	case EButton::LS: return "Left stick click";
	case EButton::RS: return "Right stick click";
	case EButton::Up: return "D-pad up";
	case EButton::Down: return "D-pad down";
	case EButton::Left: return "D-pad left";
	case EButton::Right: return "D-pad right";
	default: return "";
	}
}

const std::vector<FBinding>& Layout()
{
	using B = EButton;
	static const std::vector<FBinding> L = {
		// On foot (promptBar.ts PAD_FOOT, App.ts).
		{"Work", Foot, B::A, false, true, true, "Use or pick up what you look at (held: keep working, push); carrying: put it down at the square"},
		{"Interact", Foot, B::A, false, false, true, "Open, undo, pick up what you look at"},
		{"Pack", Foot, B::B, false, false, true, "Put back what you carry"},
		{"Jump", Foot, B::X, false, false, true, "Jump"},
		{"Board", Foot, B::Y, false, false, true, "Get in (by a door)"},
		{"Crouch", Foot, B::RS, false, false, true, "Crouch, again to stand"},
		{"HotNext", Foot, B::RB, false, false, true, "Next tool on the hot bar"},
		{"HotPrev", Foot, B::LB, false, false, true, "Last tool on the hot bar (LB tapped)"},
		{"Help", Foot, B::Up, false, false, true, "Help (this manual), away again"},
		{"HoistUp", Foot, B::RT, false, true, true, "Hoist remote in hand: hook up (held)"},
		{"HoistDown", Foot, B::LT, false, true, true, "Hoist remote in hand: hook down (held)"},
		{"HoistLeft", Foot, B::LT, true, true, true, "Hoist remote in hand: trolley to your left (held)"},
		{"HoistRight", Foot, B::RT, true, true, true, "Hoist remote in hand: trolley to your right (held)"},
		{"CraneOut", Foot, B::Down, true, true, true, "The hoist remote in hand: bridge away (held); a truck crane's controls: boom out"},
		{"CraneIn", Foot, B::LS, true, true, true, "The hoist remote in hand: bridge toward you (held); a truck crane's controls: boom in"},
		{"Menu", Foot, B::Menu, false, false, true, "The menu"},
		// (Not Dead Iron's: this port's carrying, as Torque Shed, on buttons Dead Iron left free on foot.)
		{"Drop", Foot, B::A, true, false, true, "Put down what you carry, where the square shows"},
		{"AdjustUp", Foot, B::Right, false, false, true, "What you carry put down further off; a tool's setting up"},
		{"AdjustDown", Foot, B::Left, false, false, true, "What you carry put down nearer; a tool's setting down"},
		{"FootView", Foot, B::View, false, false, false, "The view from behind, on and off"},
		{"Tag", Foot, B::LS, false, false, false, "Tag what you look at, for everyone to see"},
		{"Map", Foot, B::Down, false, false, true, "The paper map and the CB radio"},
		// Not Dead Iron's (it had no second work, hook, foot winch or backpack): on buttons it left free
		// (the owner, 30 Nov 2026: everything reachable with a controller).
		{"AltWork", Foot, B::Y, true, true, true, "Second work: let the jack down, do a bolt back up (held), scrap a part"},
		{"Hook", Foot, B::RB, true, false, true, "Take, hook on or hand over the winch hook; hook a part on the crane"},
		{"WinchIn", Foot, B::RT, false, true, true, "At the winch's control box: wind in (held)"},
		{"WinchOut", Foot, B::LT, false, true, true, "At the winch's control box: pay out (held)"},
		{"Backpack", Foot, B::Up, true, false, true, "Backpack open / closed (D-pad left / right picks, A takes it)"},
		{"Hint", Foot, B::B, true, false, false, "Ask the old mechanic"},
		{"Lie", Foot, B::RS, true, false, true, "Lie down on your back (on a creeper you look at), again to get up"},
		// (Not Dead Iron's: pushing a vehicle by hand, the person 30 Nov 2026, on a pair Dead Iron left free on foot.)
		{"Push", Foot, B::Menu, true, false, true, "Push the vehicle you face (its handbrake off), again to stop"},
		{"Spray", Foot, B::RT, false, true, true, "Pressure washer gun in hand: spray (held)"},
		{"JetSuit", Foot, B::X, true, false, false, "Light up or shut down the jet suit"},
		// (Dead Iron's seat-hop, not ported, kept for the seat only: on foot LB + the D-pad's left and right
		// are the spray gun's colour, the person 1 Dec 2026.)
		{"TeleportPrev", Seat, B::Left, true, false, false, "Into the previous free seat"},
		{"TeleportNext", Seat, B::Right, true, false, false, "Into the next free seat"},
		{"ColourPrev", Foot, B::Left, true, false, true, "Spray gun in hand: previous colour"},
		{"ColourNext", Foot, B::Right, true, false, true, "Spray gun in hand: next colour"},
		// (15 Dec 2026, not Dead Iron's: a truck crane's boom up and down, on the spray gun's colour buttons.)
		{"CraneRaise", Foot, B::Right, true, true, true, "A truck crane's controls in hand: boom up (held)"},
		{"CraneLower", Foot, B::Left, true, true, true, "A truck crane's controls in hand: boom down (held)"},
		// (Not Dead Iron's: the build sheets, the person's Tab screen, 30 Nov 2026, on LB + View, free in both places.)
		{"Trucks", Both, B::View, true, false, true, "Your trucks: each one's upgrades and their wear"},
		{"Recover", Both, B::View, false, true, false, "Stuck: View and Menu held together for two seconds, back to the yard"},
		// In the seat (App.ts PAD_SEAT and driveFromSeat's combos).
		{"Handbrake", Seat, B::B, false, false, true, "Handbrake on / off"},
		{"GearUp", Seat, B::RB, false, false, true, "Gear up"},
		{"GearDown", Seat, B::LB, false, false, true, "Gear down (LB tapped)"},
		{"Range", Seat, B::Up, false, false, true, "High / low range"},
		{"FourWD", Seat, B::Left, false, false, true, "Four-wheel drive in / out"},
		{"DiffLock", Seat, B::Right, false, false, true, "Diff lock in / out"},
		{"Leave", Seat, B::Y, false, false, true, "Get out"},
		{"View", Seat, B::View, false, false, true, "The camera: in the cab / outside"},
		{"Help", Seat, B::Menu, false, false, true, "Help (this manual), away again"},
		{"Menu", Seat, B::Menu, true, false, true, "The menu"},
		{"Master", Seat, B::B, true, false, true, "Battery master switch"},
		{"Starter", Seat, B::A, true, true, true, "Starter (held)"},
		{"Stop", Seat, B::Y, true, false, true, "Engine stop"},
		{"HandThrottleUp", Seat, B::Up, true, false, true, "Hand throttle up"},
		{"HandThrottleDown", Seat, B::Down, true, false, true, "Hand throttle down"},
		{"SeatWork", Seat, B::A, false, true, true, "Press the switch, or take the lever, you look at"},
		{"WinchIn", Seat, B::X, false, true, false, "Winch in (held)"},
		{"WinchOut", Seat, B::Down, false, true, false, "Winch out (held)"},
		{"Lights", Seat, B::X, true, false, true, "Headlamps on / off"},
		{"Horn", Seat, B::RB, true, true, false, "Horn (held)"},
		{"AirDown", Seat, B::LS, true, false, false, "Tyres down (a big truck's AIR lever)"},
		{"AirUp", Seat, B::RS, true, false, false, "Tyres up (a big truck's AIR lever)"},
		{"Lean", Seat, B::LS, false, true, false, "Lean out of the window (held)"},
		{"LookAhead", Seat, B::RS, false, false, false, "Look straight ahead"},
		// The view from behind her (the person, 30 Nov 2026: "zoom in and zoom out on this view (up and down on
		// the Dpad)"): outside only, so the D-pad still works the range (and, when it comes, the winch) in the cab.
		{"CamCloser", Seat, B::Up, false, true, true, "Outside: the camera nearer (in the cab: high / low range)"},
		{"CamFurther", Seat, B::Down, false, true, true, "Outside: the camera further off"},
		// (No map button in the seat: the person, 30 Nov 2026, D-pad down outside is the zoom, "Map can be on the
		// keyboard as m key". Every seat button is Dead Iron's or kept; one can be set in Key bindings.)
	};
	return L;
}

bool Clashes(const FBinding& P, const FBinding& Q)
{
	if (&P == &Q || !(P.Where & Q.Where) || P.Button != Q.Button || P.bWithLB != Q.bWithLB || P.Button == EButton::None) return false;
	auto Is = [](const FBinding& X, const char* Id) { return std::strcmp(X.Id, Id) == 0; };
	// Dead Iron's one "use" button on foot.
	if ((Is(P, "Work") && Is(Q, "Interact")) || (Is(P, "Interact") && Is(Q, "Work"))) return false;
	// The winch's control box and the hoist remote in hand share the triggers: never both in use.
	if ((Is(P, "HoistUp") && Is(Q, "WinchIn")) || (Is(P, "WinchIn") && Is(Q, "HoistUp"))) return false;
	// The pressure washer's gun is a hand's tool too: it never sits in a hand with the remote or at the box.
	if ((Is(P, "Spray") && (Is(Q, "WinchIn") || Is(Q, "HoistUp"))) || (Is(Q, "Spray") && (Is(P, "WinchIn") || Is(P, "HoistUp")))) return false;
	if ((Is(P, "HoistDown") && Is(Q, "WinchOut")) || (Is(P, "WinchOut") && Is(Q, "HoistDown"))) return false;
	// The D-pad zooms the view from behind her and works the range and the winch in the cab: never both at once.
	if ((Is(P, "Range") && Is(Q, "CamCloser")) || (Is(P, "CamCloser") && Is(Q, "Range"))) return false;
	if ((Is(P, "WinchOut") && Is(Q, "CamFurther")) || (Is(P, "CamFurther") && Is(Q, "WinchOut"))) return false;
	// The spray gun and a truck crane's controls are never in a hand together.
	if ((Is(P, "ColourNext") && Is(Q, "CraneRaise")) || (Is(P, "CraneRaise") && Is(Q, "ColourNext"))) return false;
	if ((Is(P, "ColourPrev") && Is(Q, "CraneLower")) || (Is(P, "CraneLower") && Is(Q, "ColourPrev"))) return false;
	// Recover is View and Menu together, so it shares View with the cameras on purpose.
	if (Is(P, "Recover") || Is(Q, "Recover")) return false;
	return true;
}
} // namespace DeadIronPad
