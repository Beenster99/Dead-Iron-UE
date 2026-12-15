#include "Avatar/ToolGrip.h"

#include <cctype>
#include <cmath>

#include "Avatar/AvatarBody.h"
#include "Vehicle/SimJson.h"

namespace DeadIronAvatar
{
namespace
{
constexpr double Deg = 3.14159265358979323846 / 180.0;
// Blender's frame (m; X working end, Y left, Z top) to the socket's (cm; Y right).
V3 Socket(const DeadIronSim::Json* A, double Scale)
{
	if (!A || A->Size() < 3) return V3();
	return V3(A->At(0) * Scale, -A->At(1) * Scale, A->At(2) * Scale);
}
} // namespace

bool ReadToolHolds(const std::string& Path, std::map<std::string, FToolHold>& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	const DeadIronSim::Json* Tools = J.Get("tools");
	if (!Tools || !Tools->IsObject())
	{
		if (Error) *Error = "no \"tools\"";
		return false;
	}
	for (const auto& KV : Tools->O)
	{
		const DeadIronSim::Json* H = KV.second.Get("hold");
		if (!H || !H->IsObject()) continue;
		FToolHold T;
		T.Mid = Socket(H->Get("mid"), 100.0);
		T.Along = Socket(H->Get("along"), 1.0).Normalized();
		T.PalmSide = Socket(H->Get("palm"), 1.0).Normalized();
		T.Half = H->Num("half") * 100.0;
		T.Wide = H->Num("wide") * 100.0;
		T.Round = H->Num("round") * 100.0;
		T.Slide = H->Num("slide") * 100.0;
		T.Trigger = H->Num("trigger") * 100.0;
		T.Loose = H->Num("loose", 0.004) * 100.0;
		Out[KV.first] = T;
	}
	return true;
}

FToolView ToolView(const std::string& Kind, bool bFirstPerson)
{
	// (Any case: Unreal's names keep the case they were first made with.)
	std::string K = Kind;
	for (char& C : K) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
	// (Placed for a 1.75 m man (BodyScale 0.97); where he is smaller the tool comes in with his reach.)
	auto V = [](double P, double Y, double R, double X, double Yy, double Z) {
		FToolView O;
		O.Pitch = P, O.Yaw = Y, O.Roll = R, O.At = V3(X, Yy, Z) * (BodyScale / ToolsMadeFor);
		return O;
	};
	if (!bFirstPerson)
	{
		// (From his capsule's middle, 90 cm up: his body is smaller about his feet, so the place is too.)
		auto Side = [](double P, double Y, double R, double X, double Yy, double Z) {
			const double K = BodyScale / ToolsMadeFor;
			FToolView O;
			O.Pitch = P, O.Yaw = Y, O.Roll = R, O.At = V3(X * K, Yy * K, (90.0 + Z) * K - 90.0);
			return O;
		};
		// (At his right side, below his capsule's middle (90 cm up): the big ones hang from his hand at
		// his arm's reach, 80 cm up (0.6.0's were 50 cm up, out of reach: grip_test).)
		if (K == "ram") return Side(0, 0, 0, 5, 28, -10);
		if (K == "jack") return Side(-50, -30, -40, 15, 20, 0);
		if (K == "booster" || K == "batteries") return Side(-50, -30, -40, 15, 20, 0);
		if (K == "clipboard") return Side(-50, -30, -40, 15, 20, 0);   // (by its carry handle, hanging at his side)
		if (K == "headgasketset") return Side(-50, -30, -40, 15, 20, 0);   // (by its strap handle, the same)
		// (These hang tipped forward, close in, so his hand reaches round them: grip_test.)
		if (K == "pump") return Side(-40, 0, 0, 15, 30, -10);
		if (K == "kineticrope") return Side(-50, 30, -40, 15, 20, 0);
		if (K == "multimeter") return Side(-40, 0, -40, 15, 20, 0);
		if (K == "plank") return Side(-40, 0, -40, 15, 20, -10);
		if (K == "strap" || K == "ratchetstrap") return Side(-40, 30, -40, 15, 20, 0);
		if (K == "plankbroken") return Side(-50, 0, -40, 15, 20, 0);
		if (K == "shovel") return Side(-50, -30, -20, 25, 20, 0);
		return Side(-50, -30, -20, 15, 20, 0);
	}
	// Seen from your own eyes a tool is held low and right, pointing ahead and a touch in; the big ones
	// are carried in front, low and right, where you can see them (0.2.0's hung 80 cm under the eye).
	// (The torque wrench held by its handle, its panel tipped toward your eye so its LCD can be read.)
	if (K == "spanner") return V(-10, -20, -25, 26, 12, -19);
	if (K == "screwdriver") return V(8, -12, 0, 36, 16, -16);
	if (K == "multimeter") return V(40, -20, 20, 36, 13, -14);   // (build 30: at 26 cm ahead and 22 down it hung under the frame; grip_test checks it in view)
	if (K == "plank") return V(-15, -20, 0, 34, 18, -18);
	if (K == "kineticrope") return V(-30, -20, 0, 26, 11, -24);   // (by its edge, its face toward you)
	if (K == "strap" || K == "ratchetstrap") return V(-30, -20, 0, 30, 14, -24);   // (both by their roll)
	if (K == "oilcan") return V(0, -10, 0, 36, 17, -15);
	if (K == "filler") return V(-25, -10, 0, 38, 16, -18);
	if (K == "sander") return V(-15, -10, 0, 38, 16, -20);   // (the filler's sanding stage: palm on its dome, the pad down and ahead)
	if (K == "hammer") return V(15, -14, 0, 38, 18, -16);   // (up and ready, its face ahead)
	if (K == "ram") return V(-10, -15, 0, 50, 22, -26);
	// (0.6.0's 62 cm ahead was past his reach; 0.7.0's 32 cm down hung it under the frame: grip_test.)
	if (K == "jack") return V(-12, -18, 0, 50, 24, -25);
	if (K == "shovel") return V(-28, -14, 0, 40, 28, -38);   // (by the middle of its shaft, blade ahead and down)
	if (K == "pump") return V(-10, -15, 0, 48, 20, -24);
	if (K == "blaster" || K == "primergun" || K == "spraygun") return V(0, -6, 0, 34, 18, -22);
	if (K == "impactwrench") return V(0, -6, 0, 34, 17, -21);   // (0.13.0: held like the guns, its socket ahead)
	// (Modelled 2026-11-30: the booster by its handle and the pair of batteries by their rope handles, low
	// ahead like the jack; the plate by an edge; the torch shining ahead; the dispersant like the oil can.)
	if (K == "booster") return V(-10, -15, 0, 46, 24, -30);
	if (K == "batteries") return V(-10, -10, 0, 46, 18, -32);
	if (K == "clipboard") return V(-10, -10, 0, 46, 18, -32);   // (by its carry handle, low ahead, its card up)
	if (K == "plate") return V(-15, -20, 70, 32, 18, -20);
	if (K == "torch") return V(-4, -8, 0, 34, 16, -17);
	if (K == "compass") return V(0, -10, 0, 30, 12, -20);   // (flat in the palm, low ahead: its card read from above)
	if (K == "dispersant") return V(0, -10, 0, 36, 17, -15);
	// (The engine's test tools, fault-finding stage D3: held like the torch, round a ribbed grip, what you read
	// at the back toward your eye; the feeler gauges like the torch too, round their flat holder.)
	if (K == "oilgauge" || K == "sparktester" || K == "timinglight" || K == "compressiontester" || K == "listeningrod" ||
		K == "thermometer" || K == "feelergauges")
		return V(-4, -8, 0, 34, 16, -17);
	// (Modelled 2026-12-01, Docs/OilLeaks.md: the degreaser like the dispersant, the rag bunched in the fist,
	// the copper washer's box flat, its print up to read; the gaskets' tubes and the head gasket set's box.)
	if (K == "degreaser") return V(0, -10, 0, 36, 17, -15);
	if (K == "rag") return V(-10, -10, 0, 34, 16, -18);
	if (K == "copperwasher") return V(-25, -10, 0, 34, 15, -18);
	if (K == "rockergasket" || K == "sumpgasket") return V(-4, -8, 0, 34, 16, -17);   // (their tubes like the torch)
	if (K == "headgasketset") return V(-10, -10, 0, 46, 18, -32);   // (by its strap handle, low ahead)
	return V(-10, 0, 10, 45, 20, -22);
}

Quat RotatorTurn(double Pitch, double Yaw, double Roll)
{
	// FRotator::Quaternion.
	const double SP = std::sin(Pitch * Deg * 0.5), CP = std::cos(Pitch * Deg * 0.5);
	const double SY = std::sin(Yaw * Deg * 0.5), CY = std::cos(Yaw * Deg * 0.5);
	const double SR = std::sin(Roll * Deg * 0.5), CR = std::cos(Roll * Deg * 0.5);
	return Quat(CR * SP * SY - SR * CP * CY, -CR * SP * CY - SR * CP * SY, CR * CP * SY - SR * SP * CY, CR * CP * CY + SR * SP * SY);
}

FHandTarget HoldTarget(const FToolHold& H, const Quat& Turn, const V3& At)
{
	FHandTarget T;
	T.bOn = true;
	const V3 Along = Rotate(Turn, H.Along).Normalized();
	const V3 Side = Across(Rotate(Turn, H.PalmSide), Along, V3(0, 0, 1));
	// (Across, the slide's way: Blender's frame is right-handed and the socket's left-handed, so its
	// Along x PalmSide is the socket's PalmSide x Along.)
	const V3 Cross = Side.Cross(Along);
	T.Mid = At + Rotate(Turn, H.Mid);
	T.Along = Along;
	T.Palm = -Side;
	T.At = T.Mid + Cross * H.Slide;
	T.Half = H.Half;
	T.Wide = H.Wide;
	T.Round = H.Round;
	T.Grip = 1.0;
	T.Fore = H.Trigger;
	T.ForeDir = Rotate(Turn, V3(1, 0, 0));
	T.Fingers = Cross;   // (the poser works out the real way from the thumb's side)
	return T;
}
} // namespace DeadIronAvatar
