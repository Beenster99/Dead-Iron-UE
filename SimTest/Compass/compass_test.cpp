// The hand compass (Source/DeadIron/Sim/Compass/HandCompass.h, Compass/DIHandCompass, Docs/Ping.md):
//   1. Bearings are the paper map's: Unreal's -Y is north, a yaw of 0 is east.
//   2. The card swings round to north: a little past and back (under a fifth), within 2 degrees in 1.6 s, the short
//      way round across north, and the same at 30 and 144 frames a second.
//   3. Turning with it in hand (a truck going round a bend, the player looking about), the card keeps up.
//   4. Up in under a third of a second, down quicker.
//   5. Held up, all of it is in view (the cab's 80 degree view and the walker's 90, 16:10 to 21:9), beyond the near
//      plane, its face turned to the eye; put down, none of it is.
//   6. The key (K, rebindable; the diff lock moved to G so K does one thing in the seat), the two models (case and
//      card, fitted, not held tools) and the help topic.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "simtest.h"
#include "Compass/HandCompass.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronCompass;
using DeadIronSim::Json;

namespace
{
char Buf[512];
const char* Say(const char* Fmt, ...) __attribute__((format(printf, 1, 2)));
const char* Say(const char* Fmt, ...)
{
	va_list A;
	va_start(A, Fmt);
	std::vsnprintf(Buf, sizeof Buf, Fmt, A);
	va_end(A);
	return Buf;
}

std::string ReadFile(const char* Path)
{
	std::ifstream F(Path);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

constexpr double Pi = 3.14159265358979323846;
double Rad(double D) { return D * Pi / 180.0; }
double Deg(double R) { return R * 180.0 / Pi; }

struct FSwingRun
{
	double Overshoot = 0.0;   // furthest past north, as a share of the start's offset
	double Settled = -1.0;    // s until it stays within 2 degrees
	double Final = 0.0;
	double NearestZero = 1e9; // closest it came to bearing 0 in the case (for the short-way check)
};

FSwingRun Swing(double Want, double Fps, double For = 4.0)
{
	FCardSwing C;
	FSwingRun R;
	const double Dt = 1.0 / Fps;
	C.Step(Want, 0.0);
	const double Start = Wrap180(C.Angle - Want);
	for (double T = 0.0; T < For; T += Dt)
	{
		C.Step(Want, Dt);
		const double Off = Wrap180(C.Angle - Want);
		if (Off * Start < 0.0) R.Overshoot = std::max(R.Overshoot, std::fabs(Off) / std::fabs(Start));
		if (std::fabs(Off) > 2.0) R.Settled = -1.0;
		else if (R.Settled < 0.0) R.Settled = T + Dt;
		R.NearestZero = std::min(R.NearestZero, std::fabs(Wrap180(C.Angle)));
	}
	R.Final = C.Angle;
	return R;
}

// The compass's rim in the frame H is given in: points round its edge, its face tipped by Pitch (nose up tips the
// face back toward -x, to the eye).
void Rim(const FHeld& H, double Out[][3], int N)
{
	const double P = Rad(H.Pitch);
	const double Ax[3] = {std::cos(P), 0.0, std::sin(P)};   // its x (north, the lubber mark)
	const double Ay[3] = {0.0, 1.0, 0.0};
	for (int i = 0; i < N; ++i)
	{
		const double A = 2.0 * Pi * i / N;
		for (int k = 0; k < 3; ++k)
			Out[i][k] = (k == 0 ? H.X : k == 1 ? H.Y : H.Z) + Radius * (std::cos(A) * Ax[k] + std::sin(A) * Ay[k]);
	}
}

// How far inside a view's edges a point is (degrees: + inside the nearest edge, - outside it). Fov the field of view
// setting (degrees), Aspect the screen's width / height. The game keeps the view's height (Config/DefaultEngine.ini
// AspectRatio_MaintainYFOV): its height is the setting's at 16:9 and a wider screen sees more at the sides.
double Inside(const double P[3], double Fov, double Aspect)
{
	if (P[0] <= 0.0) return -90.0;
	const double TV = std::tan(Rad(Fov * 0.5)) / (16.0 / 9.0), TH = TV * Aspect;
	const double H = Deg(std::atan(TH)) - Deg(std::atan(std::fabs(P[1]) / P[0]));
	const double V = Deg(std::atan(TV)) - Deg(std::atan(std::fabs(P[2]) / P[0]));
	return std::min(H, V);
}
} // namespace

int main()
{
	SIMTEST_SECTION("1. Bearings as the paper map's");
	SIMTEST_NEAR(BearingOfYaw(-90.0), 0.0, 1e-9, "Unreal's -Y is north (000)");
	SIMTEST_NEAR(BearingOfYaw(0.0), 90.0, 1e-9, "+X is east (090)");
	SIMTEST_NEAR(BearingOfYaw(90.0), 180.0, 1e-9, "+Y is south (180)");
	SIMTEST_NEAR(BearingOfYaw(180.0), 270.0, 1e-9, "-X is west (270)");
	SIMTEST_NEAR(BearingOfYaw(-450.0), 0.0, 1e-9, "any number of turns");
	SIMTEST_NEAR(Wrap180(350.0), -10.0, 1e-9, "the short way round: 350 is 10 to the left");
	SIMTEST_NEAR(Wrap180(-190.0), 170.0, 1e-9, "and -190 is 170 to the right");

	SIMTEST_SECTION("2. The card swings round to north");
	for (const double Fps : {30.0, 60.0, 144.0})
	{
		const FSwingRun R = Swing(120.0, Fps);
		SIMTEST_CHECK(R.Overshoot > 0.02 && R.Overshoot < 0.2, Say("at %.0f fps it goes a little past and back (%.0f%% of its start's offset)", Fps, R.Overshoot * 100.0));
		SIMTEST_CHECK(R.Settled > 0.3 && R.Settled < 1.6, Say("at %.0f fps it is within 2 degrees in %.2f s", Fps, R.Settled));
		SIMTEST_NEAR(Wrap180(R.Final - 120.0), 0.0, 0.05, Say("at %.0f fps it comes to rest on north", Fps));
	}
	{
		const FSwingRun A = Swing(120.0, 30.0, 0.7), B = Swing(120.0, 144.0, 0.7);
		SIMTEST_CHECK(std::fabs(Wrap180(A.Final - B.Final)) < 1.0, Say("the same swing at 30 and 144 fps (%.2f and %.2f degrees at 0.7 s)", A.Final, B.Final));
	}
	{
		// North at 170 in the case, the card starting at -155 (170 + 35): it goes on through 180, not back past 0.
		const FSwingRun R = Swing(170.0, 60.0);
		SIMTEST_CHECK(R.NearestZero > 120.0, Say("across 180 it goes the short way (it came no nearer 0 than %.0f degrees)", R.NearestZero));
		FCardSwing C;
		C.Step(0.0, 1.0 / 60.0);
		SIMTEST_NEAR(Wrap180(C.Angle), FCardSwing::StartOff, 1.0, "brought up, it starts a little off north, so it is seen to swing");
		C.Step(0.0, 0.0);
		C.Step(0.0, -1.0);
		SIMTEST_CHECK(std::isfinite(C.Angle) && std::isfinite(C.Rate), "no time (or a backwards clock) does no harm");
		C.Step(0.0, 5.0);
		SIMTEST_CHECK(std::isfinite(C.Angle) && std::fabs(C.Rate) < 1e4, Say("a five-second hitch doesn't throw it (%.1f degrees, %.1f deg/s)", C.Angle, C.Rate));
	}

	SIMTEST_SECTION("3. Turning with it in hand, the card keeps up");
	{
		// A truck going round a bend at 30 degrees a second for 3 s, then straight: north moves round the case.
		FCardSwing C;
		double Want = 0.0, Worst = 0.0, After = 0.0;
		const double Dt = 1.0 / 60.0;
		for (int i = 0; i < 60; ++i) C.Step(Want, Dt);
		for (int i = 0; i < 60 * 3; ++i)
		{
			Want = Wrap180(Want - 30.0 * Dt);
			C.Step(Want, Dt);
			if (i > 60) Worst = std::max(Worst, std::fabs(Wrap180(C.Angle - Want)));
		}
		for (int i = 0; i < 90; ++i) C.Step(Want, Dt);
		After = std::fabs(Wrap180(C.Angle - Want));
		// (A damped card lags a steady turn by 2 Zeta / Omega seconds' worth of it: a sixth of a second, 5 degrees here.)
		SIMTEST_CHECK(Worst < 6.0, Say("round a bend it lags north by at most %.1f degrees", Worst));
		SIMTEST_CHECK(After < 0.5, Say("out of the bend it is on north again in 1.5 s (%.2f degrees off)", After));
	}

	SIMTEST_SECTION("4. Up and down");
	{
		FRaise R;
		double T = 0.0;
		while (!R.Ready() && T < 2.0)
		{
			R.Step(true, 1.0 / 60.0);
			T += 1.0 / 60.0;
		}
		SIMTEST_CHECK(T < 0.34, Say("held, it is up in %.2f s", T));
		SIMTEST_NEAR(R.Eased(), 1.0, 1e-9, "and still there while held");
		T = 0.0;
		while (R.Shown() && T < 2.0)
		{
			R.Step(false, 1.0 / 60.0);
			T += 1.0 / 60.0;
		}
		SIMTEST_CHECK(T < 0.27, Say("let go, it is away in %.2f s", T));
		R.Up = 0.5;
		SIMTEST_CHECK(R.Eased() > 0.45 && R.Eased() < 0.55, "eased: half way is about half way");
	}

	SIMTEST_SECTION("5. Held up it is all in view, put down none of it");
	{
		const int N = 48;
		double Pts[N][3];
		for (const double Fov : {50.0, 80.0, 90.0, 100.0, 130.0})
			for (const double Aspect : {16.0 / 9.0, 21.0 / 9.0, 16.0 / 10.0, 4.0 / 3.0})
			{
				Rim(InView(1.0, Fov), Pts, N);
				double Worst = 1e9;
				for (int i = 0; i < N; ++i) Worst = std::min(Worst, Inside(Pts[i], Fov, Aspect));
				SIMTEST_CHECK(Worst > 1.0, Say("up, its whole rim is in a %.0f degree view at %.2f:1 (%.1f degrees in from the nearest edge)", Fov, Aspect, Worst));
			}
		for (const double Fov : {50.0, 80.0, 130.0})
		{
			Rim(InView(1.0, Fov), Pts, N);
			double Nearest = 1e9;
			for (int i = 0; i < N; ++i) Nearest = std::min(Nearest, Pts[i][0]);
			SIMTEST_CHECK(Nearest > 14.0, Say("at %.0f degrees, beyond the near clip plane (10 cm) with room (%.1f cm)", Fov, Nearest));
		}
		{
			// The same size on the screen at 50, 80 and 90 degrees (at 130 it is held as near as it can be, so smaller).
			auto Size = [](double Fov) { const FHeld H = InView(1.0, Fov); return std::atan(Radius / H.X) / std::tan(Fov * 0.5 * Pi / 180.0); };
			SIMTEST_CHECK(std::fabs(Size(50.0) / Size(80.0) - 1.0) < 0.05 && std::fabs(Size(90.0) / Size(80.0) - 1.0) < 0.05,
						  Say("the same size on the screen whatever the field of view (%.2f, 1, %.2f)", Size(50.0) / Size(80.0), Size(90.0) / Size(80.0)));
		}
		// Its face to the eye: its +z (tipped by Pitch) against the line from it back to the eye.
		const FHeld U = InView(1.0);
		const double Nz[3] = {-std::sin(Rad(U.Pitch)), 0.0, std::cos(Rad(U.Pitch))};
		const double L = std::sqrt(U.X * U.X + U.Y * U.Y + U.Z * U.Z);
		const double Face = -(Nz[0] * U.X + Nz[1] * U.Y + Nz[2] * U.Z) / L;
		SIMTEST_CHECK(Face > std::cos(Rad(25.0)), Say("its face is turned to the eye (%.0f degrees off square)", Deg(std::acos(Face))));
		// How big it looks: across, as a share of the cab view's height.
		const double Across = 2.0 * Deg(std::atan(Radius / L)), VFov = 2.0 * Deg(std::atan(std::tan(Rad(40.0)) * 9.0 / 16.0));
		SIMTEST_CHECK(Across / VFov > 0.2 && Across / VFov < 0.45, Say("big enough to read, not in the way: %.0f%% of the cab view's height", 100.0 * Across / VFov));
		SIMTEST_CHECK(U.Y < 0.0, "in the left hand: left of the middle");
		double Best = -1e9;
		for (const double Fov : {50.0, 80.0, 90.0, 100.0, 130.0})
		{
			Rim(InView(0.0, Fov), Pts, N);
			for (int i = 0; i < N; ++i) Best = std::max(Best, Inside(Pts[i], Fov, 4.0 / 3.0));
		}
		SIMTEST_CHECK(Best < 0.0, Say("put down, none of it is in view (its nearest point %.1f degrees below the edge)", -Best));
		const FHeld O = InFront(1.0);
		SIMTEST_CHECK(O.X > 20.0 && O.Z < -15.0 && O.Pitch > 20.0, "as the others see you: held out in front of your chest, its face up to you");
	}

	SIMTEST_SECTION("6. The key, the models and the help");
	{
		const std::string Keys = ReadFile("Source/DeadIron/Game/DIKeys.cpp");
		SIMTEST_CHECK(Keys.find("{TEXT(\"Compass\"), ") != std::string::npos && Keys.find("FD, Anywhere, {EKeys::K, FKey()}") != std::string::npos,
					  "Compass is K by default, on foot and driving, rebindable in Settings > Controller > Key bindings");
		size_t K = 0;
		for (size_t At = Keys.find("{EKeys::K, FKey()}"); At != std::string::npos; At = Keys.find("{EKeys::K, FKey()}", At + 1)) ++K;
		for (size_t At = Keys.find(", EKeys::K}"); At != std::string::npos; At = Keys.find(", EKeys::K}", At + 1)) ++K;
		SIMTEST_CHECK(K == 1, Say("K is on nothing else (%zu bindings): the diff lock moved to G", K));
		SIMTEST_CHECK(Keys.find("{TEXT(\"DiffLock\"), TEXT(\"Diff lock in / out\"), D, Driving, {EKeys::G, FKey()}") != std::string::npos, "the diff lock is G");
		const std::string Header = ReadFile("Source/DeadIron/Game/DIKeys.h");
		SIMTEST_CHECK(Header.find("CraneRaise, CraneLower,") < Header.find("Compass,"), "added last, so saved bindings keep their places");

		Json T;
		SIMTEST_CHECK(Json::ParseFile("Data/Tools/tools.json", T), "Data/Tools/tools.json reads");
		const Json* Tools = T.Get("tools");
		for (const char* Id : {"compassCase", "compassCard"})
		{
			const Json* R = Tools ? Tools->Get(Id) : nullptr;
			SIMTEST_CHECK(R && R->Bool("fitted"), Say("%s is modelled (Tools/tools/blender_hand_tools.py), not a held tool", Id));
			const std::string Glb = std::string("Data/Tools/") + Id + "/" + Id + "_LOD0.glb";
			SIMTEST_CHECK(!ReadFile(Glb.c_str()).empty(), Say("%s is there", Glb.c_str()));
		}
		if (const Json* C = Tools ? Tools->Get("compassCase") : nullptr)
			if (const Json* B = C->Get("bounds_blender_m"))
				if (const Json* Hi = B->Get("max"))
					if (Hi->A.size() == 3)
						SIMTEST_NEAR(Hi->A[1].N * 100.0, Radius, 0.15, "the case is as wide as the view's sums take it to be");
		if (const Json* C = Tools ? Tools->Get("compassCard") : nullptr)
			if (const Json* B = C->Get("bounds_blender_m"))
			{
				const Json* Lo = B->Get("min");
				const Json* Hi = B->Get("max");
				if (Lo && Hi && Lo->A.size() == 3 && Hi->A.size() == 3)
					SIMTEST_CHECK(std::fabs(Lo->A[0].N + Hi->A[0].N) < 0.002 && std::fabs(Lo->A[1].N + Hi->A[1].N) < 0.002,
								  "the card turns about its own middle (centred on the case's)");
			}

		const std::string Topic = ReadFile("Data/Help/Topics/ping.md");
		SIMTEST_CHECK(Topic.find("keys: Middle Mouse Button, K") != std::string::npos && Topic.find("Hold **K**") != std::string::npos,
					  "the F1 topic says to hold K for the compass");
		const std::string Drive = ReadFile("Data/Help/Topics/driving.md");
		SIMTEST_CHECK(Drive.find("| **G** | Diff lock |") != std::string::npos && Drive.find("| **K** | Diff lock |") == std::string::npos,
					  "the driving topic has the diff lock on G");
	}
	return SimTest::Finish("compass_test");
}
