// Docs/Avatar.md "In the cab". A seated driver's hands and feet (CabHands.h).
#include "Avatar/CabHands.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronAvatar
{
using DeadIronSim::CabControl;
using DeadIronSim::CabSeat;

V3 FCabHands::DirFromDesign(const DeadIronSim::V3& D) { return V3(-D.z, D.x, D.y); }

V3 FCabHands::FromDesign(const CabSeat& Seat, const DeadIronSim::V3& P) { return DirFromDesign(P - Seat.Eye) * 100.0; }

void FCabHands::Reach(const CabSeat& Seat, const std::string& Id, double Seconds)
{
	const CabControl* C = Seat.Find(Id);
	if (!C) return;
	// The hand on her side of it (his right for a lever right of his eye).
	const int Side = C->At.x >= Seat.Eye.x - 0.05 ? 1 : 0;
	Want[Side] = Id;
	ReachLeft[Side] = Seconds;
}

void FCabHands::Step(const CabSeat& Seat, const FCabControls& C, double Dt, FAvatarIn& In)
{
	In.bSeated = true;
	In.SeatBelowEye = CushionBelowEye;
	if (bFirst)
	{
		Last = C;
		bFirst = false;
	}
	// What changed since the last frame takes a hand to it.
	if (C.Gear != Last.Gear)
	{
		Reach(Seat, "gear", 0.9);
		ClutchLeft = 0.6;
	}
	if (C.Range != Last.Range) Reach(Seat, "range", 0.9);
	if (C.bFourWD != Last.bFourWD) Reach(Seat, "fourWD", 0.9);
	if (C.bDiffLock != Last.bDiffLock) Reach(Seat, "diffLock", 0.9);
	if (C.bHandbrake != Last.bHandbrake) Reach(Seat, "handbrake", 1.0);
	if (std::fabs(C.HandThrottle - Last.HandThrottle) > 1e-3) Reach(Seat, "handThrottle", 0.7);
	if (C.bMaster != Last.bMaster) Reach(Seat, "master", 0.7);
	if (C.bStop != Last.bStop) Reach(Seat, "stop", 0.7);
	if (C.bStarter) Reach(Seat, "starter", 0.3);
	Last = C;
	ClutchLeft = std::max(0.0, ClutchLeft - Dt);

	const bool bWheel = Seat.Wheel.bHas;
	const double Turn = std::max(-1.0, std::min(1.0, C.Steer)) * FullLock;
	for (int s = 0; s < 2; ++s)
	{
		ReachLeft[s] = std::max(0.0, ReachLeft[s] - Dt);
		FHandTarget& T = In.Hand[s];
		T.bOn = true;
		const CabControl* Ctl = ReachLeft[s] > 0.0 ? Seat.Find(Want[s]) : nullptr;
		if (!Ctl && !bWheel)
		{
			// A tracked vehicle: a hand on each lever (her handbrake left, her gear stick right).
			Ctl = Seat.Find(s ? "gear" : "handbrake");
		}
		if (Ctl)
		{
			Reaching[s] = Ctl->Id;
			const bool bSwitch = Ctl->Reach < 0.08;   // a dash switch or knob, not a lever's knob
			const V3 At = FromDesign(Seat, Ctl->At);
			if (bSwitch)
			{
				// Fingers on its face: the palm towards the dash, a little back from it.
				T.Fingers = V3(0.2, 0.0, 1.0).Normalized();
				T.Palm = V3(1.0, 0.0, 0.0);
				T.At = At + V3(-6.0, 0.0, -3.0);
				T.Grip = 0.55;
			}
			else
			{
				// A lever's knob, held from above.
				T.Fingers = V3(1.0, 0.0, -0.25).Normalized();
				T.Palm = V3(0.0, 0.0, -1.0);
				T.At = At + V3(0.0, 0.0, 3.5);
				T.Grip = 0.8;
			}
			continue;
		}
		Reaching[s] = "";
		if (!bWheel) continue;
		// On the rim: the hold goes round with the wheel, within the hand's own side.
		const double Sg = s ? 1.0 : -1.0;
		double A = (Hold[s] + Turn) * Sg;   // (measured round from twelve towards this hand's side)
		if (A > Far) Hold[s] -= Sg * Regrip;
		if (A < Near) Hold[s] += Sg * Regrip;
		if (std::fabs(Turn) < 0.12) Hold[s] = Sg * Home;   // (back to its home hold once she runs straight)
		A = Hold[s] + Turn;
		const DeadIronSim::CabWheel& W = Seat.Wheel;
		const DeadIronSim::V3 Rim = W.Rim(A);
		const DeadIronSim::V3 Out = (Rim - W.Centre).Normalized();   // from the hub out to the hand
		const DeadIronSim::V3 Face = W.Face();
		// The palm round the rim from outside it, the fingers through the wheel and curled back.
		const V3 RimB = FromDesign(Seat, Rim);
		const V3 OutB = DirFromDesign(Out), FaceB = DirFromDesign(Face);
		// (The rim across his fingers' roots, not under the middle of his palm: 0.4.0's fingers closed on
		// air in front of it. So the palm's middle sits back towards him off the rim.)
		T.At = RimB + OutB * 2.6 + FaceB * 3.5;
		T.Fingers = (-FaceB * 0.9 + -OutB * 0.25).Normalized();
		T.Palm = -OutB;
		T.Grip = 1.0;
	}
	// Feet: heels on the floor ahead of the seat, the right on a pedal.
	for (int s = 0; s < 2; ++s)
	{
		const double Sg = s ? 1.0 : -1.0;
		V3 F(0.0, Sg * 12.0, -(FloorBelowEye - 9.0));
		if (s == 1)
		{
			const double Br = std::max(0.0, std::min(1.0, C.Brake));
			const double Th = std::max(0.0, std::min(1.0, C.Throttle));
			F.y -= 8.0 * Br;
			F.x += 3.0 * std::max(Br, Th);
		}
		else
			F.x += ClutchLeft > 0.0 ? 5.0 : 0.0;
		In.Foot[s] = F;
	}
}
bool ReadSeatFloors(const std::string& Path, std::map<std::string, double>& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error) || !J.IsObject()) return false;
	for (const auto& [K, V] : J.O)
		if (V.IsNumber()) Out[K] = V.N;
	return !Out.empty();
}

namespace
{
bool ReadSection(const std::string& Path, const char* Key, std::map<std::string, double>& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error) || !J.IsObject()) return false;
	auto It = J.O.find(Key);
	if (It == J.O.end() || !It->second.IsObject()) return false;
	for (const auto& [K, V] : It->second.O)
		if (V.IsNumber()) Out[K] = V.N;
	return !Out.empty();
}
} // namespace

bool ReadSeatCushions(const std::string& Path, std::map<std::string, double>& Out, std::string* Error) { return ReadSection(Path, "cushion", Out, Error); }
bool ReadSeatEyeUps(const std::string& Path, std::map<std::string, double>& Out, std::string* Error) { return ReadSection(Path, "eyeUp", Out, Error); }
bool ReadSeatEyeForwards(const std::string& Path, std::map<std::string, double>& Out, std::string* Error) { return ReadSection(Path, "eyeForward", Out, Error); }

void RaiseSeatEyes(std::map<std::string, CabSeat>& Seats, const std::map<std::string, double>& Ups)
{
	for (auto& [Kind, Seat] : Seats)
		if (auto It = Ups.find(Kind); It != Ups.end())
		{
			// (Her passengers sit as high as her driver: Docs/Passengers.md.)
			Seat.Eye.y += It->second / 100.0;
			Seat.PassengerEye.y += It->second / 100.0;
			for (DeadIronSim::V3& R : Seat.Riders) R.y += It->second / 100.0;
		}
}

void AddLookSeats(std::map<std::string, CabSeat>& Seats, const std::map<std::string, double>& Ups)
{
	for (const auto& [Key, Up] : Ups)
	{
		const size_t At = Key.find('@');
		if (At == std::string::npos || Seats.count(Key)) continue;
		if (auto It = Seats.find(Key.substr(0, At)); It != Seats.end()) Seats[Key] = It->second;
	}
}

std::string SeatKey(const std::map<std::string, CabSeat>& Seats, const std::string& Kind, const std::string& Look)
{
	if (!Look.empty() && Look != "none")
		if (const std::string Key = Kind + "@" + Look; Seats.count(Key)) return Key;
	return Kind;
}

void MoveSeatEyesForward(std::map<std::string, CabSeat>& Seats, const std::map<std::string, double>& Forwards)
{
	for (auto& [Kind, Seat] : Seats)
		if (auto It = Forwards.find(Kind); It != Forwards.end()) Seat.Eye.z -= It->second / 100.0;   // (design -z is forward)
}

double SeatCushion(const std::map<std::string, double>& Cushions, const std::string& Kind)
{
	auto It = Cushions.find(Kind);
	return It != Cushions.end() ? It->second : 0.0;
}

double SeatFloor(const std::map<std::string, double>& Floors, const std::string& Kind)
{
	auto It = Floors.find(Kind);
	if (It != Floors.end()) return It->second;
	It = Floors.find("default");
	return It != Floors.end() ? It->second : 112.0;
}
} // namespace DeadIronAvatar
