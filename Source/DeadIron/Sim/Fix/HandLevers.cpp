// Her hand levers outside the cab as drawn turning (HandLevers.h).
#include "Fix/HandLevers.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace DeadIronFix
{
using DeadIronSim::V3;

HandLeverShape PrimerShape()
{
	// (Dead Iron liveParts.ts: length 0.15, max 0.95, lying along -x.)
	HandLeverShape S;
	S.Length = 0.15;
	S.Max = 0.95;
	S.Base = 0;
	return S;
}

HandLeverShape StopShape()
{
	// (Length 0.13, max 0.9, turned up by 1.1 rad first: up is run, swung down is stop.)
	HandLeverShape S;
	S.Length = 0.13;
	S.Max = 0.9;
	S.Base = -1.1;
	return S;
}

double PrimerSwing(double Since, double Beat)
{
	if (Since < 0 || Beat <= 0 || Since >= Beat) return 0;
	const double U = Since / Beat;
	if (U < 0.4) return U / 0.4;
	return 1 - (U - 0.4) / 0.6;
}

double StopSwing(double Lies, bool Seized, double Free, double Phase)
{
	const double At = std::clamp(Lies, 0.0, 1.0);
	if (Phase < 0) return Seized ? 1.0 : At;
	// Worked: rocked back and forth a couple of times a second. Seized, it gives only a little, more as it
	// frees (Dead Iron's 0.04 + 0.1 * free, made a little more so it is seen from a stride off); free, it
	// swings well over toward the other end and back to where she has it.
	const double Rock = 0.5 - 0.5 * std::cos(Phase * 2 * DeadIronSim::Pi * 2.2);
	if (Seized) return 1 - (0.1 + 0.15 * std::clamp(Free, 0.0, 1.0)) * Rock;
	return At + (At < 0.5 ? 1.0 : -1.0) * 0.4 * Rock;
}

V3 ArmDir(const HandLeverShape& S, double Swing)
{
	// The arm along -x, turned about z by Base and then by its swing.
	const double A = S.Base + std::clamp(Swing, 0.0, 1.0) * S.Max;
	return V3(-std::cos(A), -std::sin(A), 0);
}

double WinchBoxTilt(int Lever)
{
	return Lever > 0 ? WinchBoxThrow : (Lever < 0 ? -WinchBoxThrow : 0.0);
}

double EaseTo(double From, double To, double Rate, double Dt)
{
	if (Dt <= 0) return From;
	return To + (From - To) * std::exp(-Rate * Dt);
}

EBoxFace BoxFaceOf(const char* Name)
{
	if (!Name) return EBoxFace::None;
	if (!std::strcmp(Name, "fore")) return EBoxFace::Fore;
	if (!std::strcmp(Name, "aft")) return EBoxFace::Aft;
	if (!std::strcmp(Name, "left")) return EBoxFace::Left;
	if (!std::strcmp(Name, "right")) return EBoxFace::Right;
	return EBoxFace::None;
}

V3 BoxOutward(EBoxFace F)
{
	switch (F)
	{
	case EBoxFace::Fore: return V3(0, 0, -1);
	case EBoxFace::Aft: return V3(0, 0, 1);
	case EBoxFace::Left: return V3(-1, 0, 0);
	case EBoxFace::Right: return V3(1, 0, 0);
	default: return V3(0, 0, 0);
	}
}

V3 WinchBoxWindIn(EBoxFace F, double BoxZ, double CabZ)
{
	if (F == EBoxFace::Fore || F == EBoxFace::Aft) return BoxOutward(F) * -1.0;
	return V3(0, 0, CabZ < BoxZ ? -1.0 : 1.0);
}
} // namespace DeadIronFix
