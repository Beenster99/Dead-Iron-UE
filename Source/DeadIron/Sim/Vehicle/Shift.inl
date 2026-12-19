// GEAR CHANGES WITH A REAL PAUSE AND THE PLAYER'S OWN CLUTCH (engine plan E4 and E6, 14 Dec 2026; Docs/Clutch.md).
// Included by Engine.cpp, declared in EngineModel.h.
//
// The plan: "Clutch down. Drive is cut. The engine is free, so with the foot lifted its revs fall at the rate its
// flywheel and friction allow. Out of gear, pause, into gear. Clutch up. The clutch bites and drags the engine to the
// speed the new gear needs. Pickup." Nothing here is a sound: the revs fall and pick up because the engine model does,
// and the recordings follow her revs (Fix/DIEngineAudio). The only sounds it asks for are its events: a gear going in
// (EvGearIn) and a gear grinding (EvCrunch).
//
// TruckState::Gear is the LEVER (the controls set it every frame); Shift.InMesh is the gear the gearbox is really in,
// which is what the driveline turns (Truck.cpp) and the clutch reads (StepClutch).
//
// Three ways to drive (Settings, Docs/Clutch.md):
//   - AUTOMATIC CLUTCH (the default; ClutchManual false): the player only moves the lever. The change is made for
//     them, as a good driver makes it: foot lifted and clutch down over the first quarter of her ShiftTime, out of
//     gear and through the gate for the middle half (longer on a gearbox without synchromesh: its shafts must slow,
//     NoSynchroWait of ShiftTime), into the new gear, and the clutch let up over the last quarter as the foot goes back
//     down. She coasts all the while, so a slow change on a steep hill or in deep mud can cost the climb.
//   - CLUTCH BUTTON and FULL PEDAL (ClutchManual true): the player's clutch. Out of gear is always possible; into a gear
//     needs the clutch down (or the revs matched to the road, as a double-declutch gives), and on a gearbox without
//     synchromesh time out of gear first. Pushed at with the clutch up and the revs wrong, it grinds and stays out.
//     With the button let go (ClutchPedal < 0) the automatic clutch takes the drive up gently; with a pedal the
//     player's foot is the clutch, so letting it up too fast in a high gear stalls her, and holding it at the bite
//     slips it.

namespace DeadIronSim
{
namespace ShiftDetail
{
// Out of gear and back in by the player's clutch: how far down it must be for a gear to go in (its grip).
constexpr double FreeBelow = 0.35;
// A synchromesh gearbox takes this long to bring a gear in with the clutch down, s.
constexpr double SynchroTime = 0.15;
// With the clutch up, a gear goes in clean when the engine is within this share of the speed the gear needs.
constexpr double Matched = 0.12;
// The engine turning slower than this: nothing spins to grind (a stopped engine, a truck standing).
constexpr double StillRpm = 60;
// A grind sounds again this long after the last while it is still being pushed at.
constexpr double GrindEvery = 0.45;
// The player's pedal: the plate starts to bite at this much of its travel up from the floor, and is fully in at the top.
constexpr double PedalBiteFrom = 0.65, PedalBiteTo = 0.3;
constexpr double PedalFollow = 0.04;   // s: the plate follows the foot
// (15 Dec 2026) A change up, foot down, takes this share of the truck's ShiftTime (a change down the whole of it).
constexpr double UpPace = 0.6;
// (18 Dec 2026) The blip on a change down: full throttle while the revs are this share or more short of what the new
// gear needs, easing to none as they reach it; never past this share of her governed top.
constexpr double BlipBand = 0.25, BlipTop = 0.92;
} // namespace ShiftDetail

double GearInputRpm(const VehicleSpec& T, const TruckState& t, int Gear)
{
	const auto& Gb = T.Gearbox;
	const int i = Gear + 1;
	const double g = i >= 0 && i < int(Gb.Gears.size()) ? Gb.Gears[size_t(i)] : 0;
	const double Ratio = g * (RunningGear::RangeIn(t) >= 1 ? 1 : Gb.LowRange) * Gb.Axle;
	// (Her driven wheels' speed: the rear ones, or every road wheel on tracks; good enough to judge a gear by.)
	double W = 0;
	int N = 0;
	for (size_t k = T.Tracked ? 0 : 2; k < t.Wheels.size(); k++) W += t.Wheels[k].Omega, N++;
	return N ? ToRpm(W / N * Ratio) : 0;
}

void StepShift(const VehicleSpec& T, TruckState& t, double dt)
{
	using namespace ShiftDetail;
	ShiftState& s = t.Shift;
	const auto& G = T.Gearbox;
	const int Want = t.Gear;
	s.Grind = std::fmax(0.0, s.Grind - dt);
	s.Gap = s.InMesh == 0 ? s.Gap + dt : 0;
	s.Holding = false;
	s.Lift = 0;
	s.Blip = 0;
	auto GoIn = [&](int Gear, bool Heard = true) {
		if (s.InMesh == Gear) return;
		s.InMesh = Gear;
		s.Gap = 0;
		if (Gear != 0 && Heard) t.Events |= EvGearIn;
		t.Engine.Locked = false;
	};
	auto Grind = [&] {
		if (s.Grind > 0) return;
		t.Events |= EvCrunch;
		s.Grind = GrindEvery;
	};

	// A kind with no pause (a trailer, a test's own tuning, Dead Iron's): the gearbox is where the lever is (and its
	// clunk is the lever's, played as the lever moves: TruckSound/DITruckSound).
	if (G.ShiftTime <= 0 || T.Trailer)
	{
		s.At = -1;
		GoIn(Want, false);
		return;
	}

	if (t.ClutchManual)
	{
		s.At = -1;
		if (s.InMesh == Want) return;
		// Out of gear: always (the lever comes out of mesh; under load it is hard, but the player is pulling it).
		if (s.InMesh != 0) GoIn(0);
		if (Want == 0) return;
		const double Rpm = std::fabs(t.Engine.Rpm);
		const bool Free = t.Engine.Clutch < FreeBelow || Rpm < StillRpm;
		const double Need = std::fabs(GearInputRpm(T, t, Want));
		const bool Still = Rpm < StillRpm && Need < StillRpm;
		const bool Match = std::fabs(Rpm - Need) <= Matched * std::fmax(Need, T.Engine.IdleRpm);
		const double Wait = G.Synchro ? SynchroTime : G.NoSynchroWait * G.ShiftTime;
		if (Still) GoIn(Want);
		else if (Free)
		{
			// Clutch down: a synchro brings it in at once; without one the shafts must slow first (pushed at, it grinds).
			if (s.Gap >= Wait) GoIn(Want);
			else if (!G.Synchro) Grind();
		}
		else if (Match) GoIn(Want);   // (clutch up but the revs matched: a double-declutch, clean)
		else Grind();
		return;
	}

	// The automatic clutch makes the change for her.
	if (s.At < 0)
	{
		if (s.InMesh == Want) return;
		s.At = 0;
		s.From = s.InMesh;
	}
	// (The lever moved again before the new gear went in: aim for where it is now. After, a fresh change.)
	s.At += dt;
	s.Rejoin = false;
	const bool Either = s.From == 0 || Want == 0;
	// (A change up while pulling is made briskly, as a driver does to keep the truck's way on a climb: the revs only have
	// to fall, and on a crash box a double-declutch lets the engine slow the shafts. A change down, which needs the revs
	// raised, takes the truck's full time.)
	const double Pace = s.From > 0 && Want > s.From ? UpPace : 1.0;
	const double D = G.ShiftTime * (Either ? 0.5 : 1.0) * Pace;
	const double OutEnd = s.From == 0 ? 0.0 : 0.25 * D;
	double InAt = Want == 0 ? OutEnd : s.From == 0 ? 0.35 * D : 0.75 * D;
	if (!G.Synchro && s.From != 0 && Want != 0) InAt = std::fmax(InAt, OutEnd + G.NoSynchroWait * G.ShiftTime * Pace);
	const double End = Want == 0 ? InAt : InAt + 0.25 * D;
	// (A change from one gear to the next: once the new gear is in, the clutch comes up over the change's own last
	// part, as a driver's foot does with the truck already rolling, not over a pull-away's slow take-up; Docs/Clutch.md.)
	const bool Between = s.From != 0 && Want != 0;
	if (s.At < OutEnd)
	{
		// Clutch going down, her foot coming off.
		s.Holding = true;
		s.Lift = s.At / OutEnd;
	}
	else if (s.At < InAt)
	{
		GoIn(0);
		// (Out of neutral the clutch is already where neutral left it, ready: the pause is only the lever finding
		// the gear, her foot off meanwhile, and the clutch's own take-up does the rest, as before; between gears it
		// is held down.)
		s.Holding = s.From != 0;
		s.Lift = 1;
		// (18 Dec 2026, the person: "when you drop down a gear I don't get a sound response") A change down: with the
		// clutch out, the revs are brought up to the lower gear's (a blip), so the change down is heard rising, not
		// sinking, and the clutch then takes up with little to drag.
		if (Between && s.From > 0 && Want > 0 && Want < s.From && t.Engine.Running)
		{
			const double Need = std::fmin(std::fabs(GearInputRpm(T, t, Want)), BlipTop * T.Engine.MaxRpm);
			const double Rpm = std::fabs(t.Engine.Rpm);
			if (Need > T.Engine.IdleRpm) s.Blip = Clamp((Need - Rpm) / (BlipBand * Need), 0, 1);
		}
	}
	else
	{
		if (s.InMesh != Want && s.InMesh != 0)
		{
			// (Moved again after the last gear went in: start a fresh change from it.)
			s.At = 0;
			s.From = s.InMesh;
			s.Holding = true;
			return;
		}
		GoIn(Want);
		if (Between)
		{
			s.Rejoin = true;
			s.RejoinTime = End - InAt;
		}
		if (s.At < End)
		{
			// Into gear; the clutch comes up (StepClutch's own take-up) as her foot goes back down.
			s.Lift = 1 - (s.At - InAt) / std::fmax(1e-6, End - InAt);
		}
		else s.At = -1;
	}
}

bool LuggedDead(const VehicleSpec& T, const TruckState& t, double Rpm)
{
	// (E6) The player's clutch let up too fast, or her held in too high a gear: the drive drags her revs down
	// past where she can keep firing (half her idle with her foot off, less with it down), and she stalls.
	// (Dead Iron's governor fought on down to its stall speed; with the automatic clutch she never gets here.)
	if (!t.ClutchManual || t.Shift.InMesh == 0 || t.Engine.Clutch < 0.5) return false;
	const double Foot = Clamp(std::fmax(t.Throttle, t.HandThrottle), 0, 1);
	return Rpm < T.Engine.IdleRpm * (0.5 - 0.2 * Foot);
}

double ShiftThrottle(const TruckState& t, double Throttle)
{
	return std::fmax(Throttle * (1 - Clamp(t.Shift.Lift, 0, 1)), Clamp(t.Shift.Blip, 0, 1));
}

// The player's pedal: how far in the plate is (0 out .. 1 in) for her foot (0 up .. 1 down).
double PedalEngage(double Pedal)
{
	using namespace ShiftDetail;
	return Clamp((PedalBiteFrom - Clamp(Pedal, 0, 1)) / (PedalBiteFrom - PedalBiteTo), 0, 1);
}
} // namespace DeadIronSim
