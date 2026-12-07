#include "Lights/WorkLights.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronLights
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

double Wrap(double Deg)
{
	Deg = std::fmod(Deg + 180.0, 360.0);
	if (Deg < 0) Deg += 360.0;
	return Deg - 180.0;
}
} // namespace

const Kind* Table::Find(const std::string& Id) const
{
	// Ignoring case: a kind comes back through an FName, which keeps the case it was first made with anywhere in the
	// engine ("trolley" read back as "Trolley" in 0.4.0, and the trolley light never stood).
	const auto Same = [](const std::string& A, const std::string& B)
	{
		return A.size() == B.size() && std::equal(A.begin(), A.end(), B.begin(), [](char X, char Y) { return std::tolower((unsigned char)X) == std::tolower((unsigned char)Y); });
	};
	for (const Kind& K : Kinds)
		if (Same(K.Id, Id)) return &K;
	return nullptr;
}

bool ReadTable(const DeadIronSim::Json& J, Table& Out, std::string* Why)
{
	Out.Kinds.clear();
	const DeadIronSim::Json* Kinds = J.Get("kinds");
	if (!Kinds || !Kinds->IsObject() || Kinds->Size() == 0)
	{
		if (Why) *Why = "no \"kinds\"";
		return false;
	}
	for (const auto& It : Kinds->O)
	{
		const DeadIronSim::Json& R = It.second;
		Kind K;
		K.Id = It.first;
		K.Name = R.Str("name", It.first);
		K.About = R.Str("about");
		K.Lumens = R.Num("lumens");
		K.TemperatureK = R.Num("temperatureK", 5000);
		K.InnerCone = R.Num("innerCone", 30);
		K.OuterCone = R.Num("outerCone", 55);
		K.RadiusCm = R.Num("radiusCm", 1000);
		K.SourceRadiusCm = R.Num("sourceRadiusCm", 5);
		K.SourceLengthCm = R.Num("sourceLengthCm", 0);
		K.bShadows = R.Bool("shadows", true);
		K.TiltMin = R.Num("tiltMin", -60);
		K.TiltMax = R.Num("tiltMax", 30);
		K.TiltStart = R.Num("tiltStart", 0);
		K.TiltStep = R.Num("tiltStep", 5);
		K.HoldCm = R.Num("holdCm", 90);
		K.SlideMinCm = R.Num("slideMinCm", K.HoldCm);
		K.SlideMaxCm = R.Num("slideMaxCm", K.HoldCm);
		K.bUnderTrucks = R.Bool("underTrucks", false);
		K.HeightCm = R.Num("heightCm", 0);
		K.Watts = R.Num("watts", 0);
		K.MastMinCm = R.Num("mastMinCm", 0);
		K.MastMaxCm = R.Num("mastMaxCm", 0);
		K.MastStepCm = R.Num("mastStepCm", 5);
		K.PanMax = R.Num("panMax", 0);
		K.AimDegPerCount = R.Num("aimDegPerCount", 0.2);
		K.bPacks = R.Bool("packs", false);
		const auto Point = [&R](const char* Key, double* Out) {
			const DeadIronSim::Json* P = R.Get(Key);
			if (!P || !P->IsArray() || P->Size() != 3) return false;
			for (size_t i = 0; i < 3; i++) Out[i] = P->At(i);
			return true;
		};
		K.bSwitchBox = Point("switchCm", K.Switch);
		Point("hookCm", K.Hook);
		Point("knobCm", K.Knob);
		if (const DeadIronSim::Json* L = R.Get("lamps"); L && L->IsArray())
			for (const DeadIronSim::Json& P : L->A)
				if (P.IsArray() && P.Size() == 3) K.Lamps.push_back({P.At(0), P.At(1), P.At(2)});
		std::string Bad;
		if (K.Lumens <= 0) Bad = "no lumens";
		else if (!(K.InnerCone > 0 && K.InnerCone < K.OuterCone && K.OuterCone <= 89)) Bad = "cones out of order (0 < inner < outer <= 89)";
		else if (!(K.TiltMin <= K.TiltStart && K.TiltStart <= K.TiltMax)) Bad = "tiltStart outside tiltMin..tiltMax";
		else if (K.TiltStep <= 0) Bad = "tiltStep not above 0";
		else if (!(K.SlideMinCm <= K.HoldCm && K.HoldCm <= K.SlideMaxCm)) Bad = "holdCm outside slideMinCm..slideMaxCm";
		else if (K.HeightCm <= 0) Bad = "no heightCm";
		else if (K.Watts <= 0) Bad = "no watts";
		else if (K.TemperatureK < 1700 || K.TemperatureK > 12000) Bad = "temperatureK out of range";
		else if (K.MastMinCm > 0 || K.MastMaxCm < 0 || K.MastStepCm <= 0) Bad = "mast range must straddle 0, with a step above 0";
		else if (K.PanMax < 0 || K.PanMax > 180 || K.AimDegPerCount <= 0) Bad = "panMax or aimDegPerCount out of range";
		else if (K.HasMast() && !K.bSwitchBox) Bad = "a mast light needs its switchCm";
		if (!Bad.empty())
		{
			if (Why) *Why = K.Id + ": " + Bad;
			return false;
		}
		Out.Kinds.push_back(K);
	}
	return true;
}

std::vector<std::string> Budget(const Table& T)
{
	std::vector<std::string> Out;
	int Shadowed = 0;
	for (const Kind& K : T.Kinds)
	{
		if (K.bShadows) Shadowed += K.LampCount();
		if (K.RadiusCm > MostRadiusCm) Out.push_back(K.Id + " reaches " + std::to_string(int(K.RadiusCm)) + " cm (most " + std::to_string(int(MostRadiusCm)) + ")");
		if (K.Lumens > MostLumens) Out.push_back(K.Id + " is " + std::to_string(int(K.Lumens)) + " lm (most " + std::to_string(int(MostLumens)) + ")");
		if (K.RadiusCm < 100) Out.push_back(K.Id + " reaches under a metre");
	}
	if (Shadowed > MostShadowed) Out.push_back(std::to_string(Shadowed) + " lights cast shadows (most " + std::to_string(MostShadowed) + ")");
	return Out;
}

Pose HeldAt(const Pose& Pusher, double Reach)
{
	const double A = Pusher.Yaw * Pi / 180.0;
	return Pose{Pusher.X + Reach * std::cos(A), Pusher.Y + Reach * std::sin(A), Wrap(Pusher.Yaw)};
}

Pose Follow(const Pose& Now, const Pose& Want, double Dt)
{
	const double K = std::clamp(Dt * 8.0, 0.0, 1.0);
	const double R = std::clamp(Dt * 6.0, 0.0, 1.0);
	return Pose{Now.X + (Want.X - Now.X) * K, Now.Y + (Want.Y - Now.Y) * K, Wrap(Now.Yaw + Wrap(Want.Yaw - Now.Yaw) * R)};
}

double Tilt(const Kind& K, double Now, int Notches) { return std::clamp(Now + Notches * K.TiltStep, K.TiltMin, K.TiltMax); }

double Mast(const Kind& K, double Now, int Notches) { return std::clamp(Now + Notches * K.MastStepCm, K.MastMinCm, K.MastMaxCm); }

Aim Drag(const Kind& K, const Aim& Now, double Dx, double Dy)
{
	return Aim{std::clamp(Now.Pan + Dx * K.AimDegPerCount, -K.PanMax, K.PanMax), std::clamp(Now.Tilt + Dy * K.AimDegPerCount, K.TiltMin, K.TiltMax)};
}

EZone ZoneAt(const Kind& K, bool bOnHead, double SwitchCm, double KnobCm, double UpCm)
{
	if (!K.HasMast()) return bOnHead ? EZone::Lamps : EZone::Stand;
	if (bOnHead) return EZone::Lamps;
	if (K.bSwitchBox && SwitchCm <= SwitchNearCm) return EZone::Switch;
	if (K.bPacks && KnobCm <= KnobNearCm) return EZone::Knob;
	return UpCm >= MastFromCm ? EZone::Mast : EZone::Stand;
}

double Slide(const Kind& K, double Now, int Notches) { return std::clamp(Now + Notches * SlideStepCm, K.SlideMinCm, K.SlideMaxCm); }

bool FitsUnder(const Kind& K, double ClearanceCm) { return K.bUnderTrucks && K.HeightCm + 2.0 <= ClearanceCm; }

bool ClickSwitches(const Kind& K, bool bPower, bool bOnHead) { return bPower && bOnHead && !K.bUnderTrucks && !K.bSwitchBox; }

const std::vector<Spot>* Placed::Of(const std::string& Map) const
{
	auto It = Maps.find(Map);
	return It == Maps.end() ? nullptr : &It->second;
}

const ShedBox* Placed::ShedOf(const std::string& Map) const
{
	auto It = Sheds.find(Map);
	return It == Sheds.end() ? nullptr : &It->second;
}

const std::vector<SocketSpot>* Placed::SocketsOf(const std::string& Map) const
{
	auto It = Sockets.find(Map);
	return It == Sockets.end() ? nullptr : &It->second;
}

bool ReadPlaced(const DeadIronSim::Json& J, Placed& Out, std::string* Why)
{
	Out.Maps.clear();
	Out.Sheds.clear();
	Out.Sockets.clear();
	if (const DeadIronSim::Json* Sheds = J.Get("sheds"))
		for (const auto& It : Sheds->O)
		{
			const DeadIronSim::Json* At = It.second.Get("at");
			const DeadIronSim::Json* Box = It.second.Get("box");
			if (!At || !At->IsArray() || At->Size() != 3 || !Box || !Box->IsArray() || Box->Size() != 4)
			{
				if (Why) *Why = It.first + ": a shed needs \"at\" [x, y, z] and \"box\" [x0, y0, x1, y1]";
				return false;
			}
			ShedBox B;
			B.OX = At->At(0);
			B.OY = At->At(1);
			B.OZ = At->At(2);
			B.Yaw = It.second.Num("yaw");
			B.X0 = Box->At(0);
			B.Y0 = Box->At(1);
			B.X1 = Box->At(2);
			B.Y1 = Box->At(3);
			B.Floor = It.second.Num("floor");
			B.Roof = It.second.Num("roof", B.Floor + 500);
			const DeadIronSim::Json* FA = It.second.Get("floorAt");
			B.FloorX = FA && FA->IsArray() && FA->Size() == 2 ? FA->At(0) : (B.X0 + B.X1) / 2;
			B.FloorY = FA && FA->IsArray() && FA->Size() == 2 ? FA->At(1) : (B.Y0 + B.Y1) / 2;
			Out.Sheds[It.first] = B;
		}
	if (const DeadIronSim::Json* Socks = J.Get("sockets"))
		for (const auto& It : Socks->O)
		{
			std::vector<SocketSpot>& L = Out.Sockets[It.first];
			for (const DeadIronSim::Json& S : It.second.A)
			{
				const DeadIronSim::Json* At = S.Get("at");
				if (!At || !At->IsArray() || At->Size() != 3)
				{
					if (Why) *Why = It.first + ": a socket needs \"at\" [x, y, z]";
					return false;
				}
				L.push_back(SocketSpot{At->At(0), At->At(1), At->At(2), S.Num("yaw")});
			}
		}
	const DeadIronSim::Json* Maps = J.Get("maps");
	if (!Maps || !Maps->IsObject())
	{
		if (Why) *Why = "no \"maps\"";
		return false;
	}
	for (const auto& It : Maps->O)
	{
		if (!It.second.IsArray())
		{
			if (Why) *Why = It.first + " isn't a list";
			return false;
		}
		std::vector<Spot>& L = Out.Maps[It.first];
		for (const DeadIronSim::Json& S : It.second.A)
		{
			Spot P;
			P.Kind = S.Str("kind");
			const DeadIronSim::Json* At = S.Get("at");
			if (P.Kind.empty() || !At || !At->IsArray() || At->Size() != 3)
			{
				if (Why) *Why = It.first + ": a spot needs \"kind\" and \"at\" [x, y, z]";
				return false;
			}
			P.X = At->At(0);
			P.Y = At->At(1);
			P.Z = At->At(2);
			P.Yaw = S.Num("yaw");
			L.push_back(P);
		}
	}
	return true;
}
} // namespace DeadIronLights
