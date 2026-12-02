// Where a seated driver's hands and feet go (Docs/Avatar.md "In the cab"). Plain C++17: the avatar
// (Avatar/DIAvatarComponent) feeds it the truck's controls as every machine has them (her snapshot's
// FDITruckControls), SimTest/Avatar checks it on every kind's seat.
//
//   The wheel: hands low on the rim, going round with the steering (the rim's own wheel in the
//   cab is drawn fixed, so the hands turn it), each letting go and taking a new hold past a third of a
//   turn, as a driver shuffles the wheel. A tracked vehicle (no wheel): a hand on each of her levers.
//   A lever or switch that changes (gear, range, four-wheel drive, diff lock, handbrake, hand throttle,
//   master switch, stop knob, starter held) takes the nearer hand to it for a moment, then back.
//   Feet: the right on the throttle, across to the brake when braking; the left on the clutch, pressed
//   while a gear goes in.
//
// Out: FAvatarIn's hands and feet for a seated pose, relative to her driver's eye in his body frame (cm,
// x forward = her nose, y to his right, z up).
#pragma once

#include <map>
#include <string>

#include "Avatar/AvatarPose.h"
#include "Vehicle/Cab.h"

namespace DeadIronAvatar
{
// What every machine has of her controls (FDITruckControls).
struct FCabControls
{
	double Steer = 0.0;   // -1..1, + to her right
	double Throttle = 0.0, Brake = 0.0, HandThrottle = 0.0;
	int Gear = 0, Range = 1;
	bool bHandbrake = true, bFourWD = false, bDiffLock = false, bMaster = false, bStarter = false, bStop = false;
};

class FCabHands
{
public:
	// How far the wheel's hands go round at full lock (radians), and the hold's shuffle.
	static constexpr double FullLock = 1.95;
	// Each hand keeps to its own side of the rim, below the top (Dead Iron's wheel is far from the seat:
	// over the top is out of a man's reach): from Near to Far radians round from twelve, at quarter to
	// three when she runs straight; past either end it lets go and takes a new hold.
	// Low on the rim (0.4.0's quarter to three put his arms across her dash's switches from his own eyes):
	// at twenty past eight and twenty to four running straight.
	static constexpr double Near = 1.6, Home = 2.2, Far = 3.0, Regrip = 1.2;
	// Her cab floor under his heels, below his eye (cm): Data/Avatar/seats.json per kind, checked against
	// her model by SimTest/Avatar.
	double FloorBelowEye = 112.0;
	// Her seat's cushion below his eye (cm; 0 not known): Data/Avatar/seats.json "cushion", checked against
	// her model by SimTest/Avatar. He leans forward to sit on it (FAvatarIn::SeatBelowEye).
	double CushionBelowEye = 0.0;

	// Each frame: her seat, her controls now, the time step. Fills In.Hand[], In.Foot[].
	void Step(const DeadIronSim::CabSeat& Seat, const FCabControls& C, double Dt, FAvatarIn& In);
	// The control a hand is at now ("" for the wheel or its lever), per hand.
	std::string Reaching[2];

	// A design-frame point (m, relative to nothing) as his body frame relative to the eye (cm).
	static V3 FromDesign(const DeadIronSim::CabSeat& Seat, const DeadIronSim::V3& P);
	static V3 DirFromDesign(const DeadIronSim::V3& D);

private:
	bool bFirst = true;
	FCabControls Last;
	double Hold[2] = {-1.57, 1.57};   // each hand's hold on the rim, radians from twelve at no lock
	double ReachLeft[2] = {0, 0};
	std::string Want[2];
	double ClutchLeft = 0.0;
	void Reach(const DeadIronSim::CabSeat& Seat, const std::string& Id, double Seconds);
};
// Data/Avatar/seats.json: each kind's floor below the eye (cm); "default" for a kind not listed.
bool ReadSeatFloors(const std::string& Path, std::map<std::string, double>& Out, std::string* Error = nullptr);
double SeatFloor(const std::map<std::string, double>& Floors, const std::string& Kind);
// Data/Avatar/seats.json "eyeUp": how far a kind's driver's eye is raised over Dead Iron's (cm), so a man
// of the worker's size sits on her seat with his eye there (Dead Iron's eye had no body under it). The
// cab view's camera, her controls' clicks and his pose all use the raised eye (Vehicle/DITruck Cabs()).
bool ReadSeatEyeUps(const std::string& Path, std::map<std::string, double>& Out, std::string* Error = nullptr);
void RaiseSeatEyes(std::map<std::string, DeadIronSim::CabSeat>& Seats, const std::map<std::string, double>& Ups);
// A kind drawn in another look (the vehicle rebuild, Docs/VehicleRebuild.md: "scout@rebuild") has its own
// seat where seats.json lists "<kind>@<look>" (its eyeUp, floor, cushion): its seat starts as the kind's
// (cabs.json) and gets its own raise. Call before RaiseSeatEyes.
void AddLookSeats(std::map<std::string, DeadIronSim::CabSeat>& Seats, const std::map<std::string, double>& Ups);
// The key a truck's seat goes by: "<kind>@<look>" where that look has a seat of its own, else the kind.
std::string SeatKey(const std::map<std::string, DeadIronSim::CabSeat>& Seats, const std::string& Kind, const std::string& Look);
// "eyeForward": how far it is moved forward too (cm; - back), where her wheel would be in his lap (0.5.2:
// the wayfarer's thighs came up through her rim). Applied with eyeUp.
bool ReadSeatEyeForwards(const std::string& Path, std::map<std::string, double>& Out, std::string* Error = nullptr);
void MoveSeatEyesForward(std::map<std::string, DeadIronSim::CabSeat>& Seats, const std::map<std::string, double>& Forwards);
// Data/Avatar/seats.json "cushion": each kind's seat cushion below the eye (cm); 0 for a kind not listed.
bool ReadSeatCushions(const std::string& Path, std::map<std::string, double>& Out, std::string* Error = nullptr);
double SeatCushion(const std::map<std::string, double>& Cushions, const std::string& Kind);
} // namespace DeadIronAvatar
