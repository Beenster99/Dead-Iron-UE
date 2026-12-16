#include "Compass/HandCompass.h"

#include <algorithm>
#include <cmath>

namespace DeadIronCompass
{
double BearingOfYaw(double Yaw)
{
	double B = std::fmod(Yaw + 90.0, 360.0);
	if (B < 0.0) B += 360.0;
	return B >= 360.0 ? 0.0 : B;
}

double Wrap180(double Deg)
{
	double D = std::fmod(Deg, 360.0);
	if (D <= -180.0) D += 360.0;
	else if (D > 180.0) D -= 360.0;
	return D;
}

void FCardSwing::Step(double Want, double Dt)
{
	if (!bSet)
	{
		Angle = Wrap180(Want + StartOff);
		Rate = 0.0;
		bSet = true;
	}
	if (!(Dt > 0.0)) return;
	// (In small steps, so a slow frame doesn't throw it: semi-implicit, steady for any frame rate.)
	const double DtMax = 1.0 / 240.0;
	double Left = std::min(Dt, 0.25);
	while (Left > 1e-9)
	{
		const double H = std::min(Left, DtMax);
		const double Off = Wrap180(Want - Angle);   // the short way round
		Rate += (Omega * Omega * Off - 2.0 * Zeta * Omega * Rate) * H;
		Angle = Wrap180(Angle + Rate * H);
		Left -= H;
	}
}

void FRaise::Step(bool bHeld, double Dt)
{
	if (!(Dt > 0.0)) return;
	Up = bHeld ? std::min(1.0, Up + Dt / UpTime) : std::max(0.0, Up - Dt / DownTime);
}

double FRaise::Eased() const
{
	const double U = std::clamp(Up, 0.0, 1.0);
	return U * U * (3.0 - 2.0 * U);
}

namespace
{
double Mix(double A, double B, double T) { return A + (B - A) * T; }
FHeld Between(const FHeld& A, const FHeld& B, double T)
{
	FHeld H;
	H.X = Mix(A.X, B.X, T), H.Y = Mix(A.Y, B.Y, T), H.Z = Mix(A.Z, B.Z, T);
	H.Pitch = Mix(A.Pitch, B.Pitch, T), H.Yaw = Mix(A.Yaw, B.Yaw, T), H.Roll = Mix(A.Roll, B.Roll, T);
	return H;
}
} // namespace

FHeld InView(double Up, double Fov)
{
	// Up: 26 cm ahead, 6 cm left of the middle, 7.5 cm down, its face tipped 58 degrees back to you, so the
	// whole card is in view in the cab's narrower view too (80 degrees wide) and fills about a quarter of its height.
	// Down: dropped below the view's bottom edge and lying flatter, as a hand lowers it.
	const FHeld Down{24.0, -9.0, -40.0, 20.0, 0.0, 0.0};
	const FHeld Raised{26.0, -6.0, -7.5, 58.0, 0.0, 0.0};
	FHeld H = Between(Down, Raised, std::clamp(Up, 0.0, 1.0));
	// (A point's place on the screen is its y / x and z / x over the view's tan(Fov / 2): x scaled with 1 / tan(Fov / 2)
	// keeps it, and its size, as at 80 degrees.)
	const double Pi = 3.14159265358979323846;
	const double F = std::clamp(Fov, 30.0, 150.0) * 0.5 * Pi / 180.0;
	const double K = std::tan(40.0 * Pi / 180.0) / std::tan(F);
	H.X = std::max(MinAhead, H.X * K);
	return H;
}

FHeld InFront(double Up)
{
	// In front of his chest, a forearm out from it, his face tipped down to it.
	const FHeld Down{22.0, -14.0, -70.0, 0.0, 0.0, 0.0};
	const FHeld Raised{32.0, -6.0, -26.0, 45.0, 0.0, 0.0};
	return Between(Down, Raised, std::clamp(Up, 0.0, 1.0));
}
} // namespace DeadIronCompass
