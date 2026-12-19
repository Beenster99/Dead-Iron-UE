#include "BikeData.h"

#include "../Vehicle/SimJson.h"

namespace TorqueSim
{
namespace
{
bool Fail(std::string* Error, const std::string& Why)
{
	if (Error) *Error = Why;
	return false;
}

void Num(const DeadIronSim::Json& J, const char* Key, double& Into)
{
	const DeadIronSim::Json* V = J.Get(Key);
	if (V && V->IsNumber()) Into = V->N;
}

bool List(const DeadIronSim::Json& J, const char* Key, std::vector<double>& Into)
{
	const DeadIronSim::Json* V = J.Get(Key);
	if (!V || !V->IsArray()) return false;
	Into.clear();
	for (size_t I = 0; I < V->A.size(); ++I) Into.push_back(V->At(I));
	return !Into.empty();
}

TyreParams Tyre(const DeadIronSim::Json* T)
{
	if (!T) return TyreModel::Make("dirt", "bias", 1.2, 0.75, 0.88, 100.0, 0.95, 0.88, 0.82);
	return TyreModel::Make("dirt", T->Str("construction", "bias"), T->Num("profile", 1.0), T->Num("stiffness", 1.0), T->Num("slide", 0.8),
		T->Num("widthMm", 100.0), T->Num("gripTarmac", 1.0), T->Num("gripGravel", 0.8), T->Num("gripGrass", 0.7));
}
} // namespace

bool BikeSpecFromJson(const DeadIronSim::Json& J, BikeSpec& S, std::string* Error)
{
	if (!J.IsObject()) return Fail(Error, "not an object");
	S = BikeSpec();
	Num(J, "bikeMass", S.BikeMass);
	Num(J, "riderMass", S.RiderMass);
	Num(J, "wheelbase", S.Wheelbase);
	Num(J, "comHeight", S.ComHeight);
	Num(J, "rakeDeg", S.RakeDeg);
	Num(J, "forkOffset", S.ForkOffset);
	Num(J, "seatHeight", S.SeatHeight);
	Num(J, "cdA", S.CdA);
	Num(J, "intakeHeight", S.IntakeHeight);
	double Lean = S.LeanClearance * 180.0 / Pi;
	Num(J, "leanClearanceDeg", Lean);
	S.LeanClearance = DegToRad(Lean);
	Num(J, "flick", S.Flick);
	Num(J, "barWidthMm", S.BarWidthMm);
	Num(J, "steerMass", S.SteerMass);
	Num(J, "steerInertia", S.SteerInertia);
	if (const DeadIronSim::Json* F = J.Get("front"))
	{
		Num(*F, "travel", S.FrontTravel);
		Num(*F, "spring", S.FrontSpring);
		Num(*F, "bump", S.FrontBump);
		Num(*F, "rebound", S.FrontRebound);
		Num(*F, "progression", S.FrontProgression);
		Num(*F, "preload", S.FrontPreload);
		Num(*F, "knee", S.FrontKnee);
	}
	if (const DeadIronSim::Json* R = J.Get("rear"))
	{
		Num(*R, "travel", S.RearTravel);
		Num(*R, "spring", S.RearSpring);
		Num(*R, "bump", S.RearBump);
		Num(*R, "rebound", S.RearRebound);
		Num(*R, "progression", S.RearProgression);
		Num(*R, "preload", S.RearPreload);
		Num(*R, "knee", S.RearKnee);
	}
	Num(J, "swingLength", S.SwingLength);
	Num(J, "swingDrop", S.SwingDrop);
	std::vector<double> Cs;
	if (List(J, "countershaft", Cs) && Cs.size() == 3) S.Countershaft = V3(Cs[0], Cs[1], Cs[2]);
	Num(J, "sprocketFront", S.SprocketRFront);
	Num(J, "sprocketRear", S.SprocketRRear);
	Num(J, "frontRadius", S.FrontRadius);
	Num(J, "rearRadius", S.RearRadius);
	Num(J, "frontInertia", S.FrontInertia);
	Num(J, "rearInertia", S.RearInertia);
	Num(J, "rolling", S.Rolling);
	S.TyreFront = Tyre(J.Get("tyreFront"));
	S.TyreRear = Tyre(J.Get("tyreRear"));
	if (const DeadIronSim::Json* H = J.Get("tyreHeat"))
		for (BikeHeatParts::TyrePart& T : S.Heat.Tyre)
		{
			Num(*H, "lo", T.Lo);
			Num(*H, "hi", T.Hi);
			Num(*H, "coldGrip", T.ColdGrip);
		}
	Num(J, "frontBrakeTorque", S.FrontBrakeTorque);
	Num(J, "rearBrakeTorque", S.RearBrakeTorque);
	const bool Abs = J.Bool("abs", true);
	S.AbsFront = S.AbsRear = Abs;
	S.TractionControl = J.Bool("tractionControl", true);
	const DeadIronSim::Json* E = J.Get("engine");
	if (!E || !E->IsObject()) return Fail(Error, "no engine");
	if (!List(*E, "rpm", S.TorqueRpm) || !List(*E, "nm", S.TorqueNm) || S.TorqueRpm.size() != S.TorqueNm.size() || S.TorqueRpm.size() < 2)
		return Fail(Error, "engine: rpm and nm must be lists of the same length");
	for (size_t I = 1; I < S.TorqueRpm.size(); ++I)
		if (S.TorqueRpm[I] <= S.TorqueRpm[I - 1]) return Fail(Error, "engine: rpm must rise");
	Num(*E, "idleRpm", S.IdleRpm);
	Num(*E, "redline", S.Redline);
	S.PeakTorque = 0.0;
	for (size_t I = 0; I < S.TorqueNm.size(); ++I)
		if (S.TorqueNm[I] > S.PeakTorque)
		{
			S.PeakTorque = S.TorqueNm[I];
			S.PeakTorqueRpm = S.TorqueRpm[I];
		}
	Num(*E, "primary", S.Primary);
	Num(*E, "finalDrive", S.FinalDrive);
	if (!List(*E, "gears", S.GearRatios)) return Fail(Error, "engine: no gears");
	Num(*E, "shiftTime", S.ShiftTime);
	Num(*E, "efficiency", S.DrivetrainEfficiency);
	Num(*E, "displacement", S.Heat.Displacement);
	S.Heat.Liquid = E->Bool("liquid", true);
	S.Heat.IdleRpm = S.IdleRpm;
	if (S.BikeMass <= 0.0 || S.Wheelbase <= 0.3 || S.FrontRadius <= 0.1 || S.RearRadius <= 0.1) return Fail(Error, "mass, wheelbase or wheels make no sense");
	S.Finish();
	return true;
}

bool LoadBikeSpec(const std::string& Path, BikeSpec& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	return BikeSpecFromJson(J, Out, Error);
}

double BikeTankLitres(const DeadIronSim::Json& J) { return J.Num("fuelLitres", 0.0); }
} // namespace TorqueSim
