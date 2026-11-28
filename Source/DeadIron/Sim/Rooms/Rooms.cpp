#include "Rooms/Rooms.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Vehicle/SimJson.h"

namespace DeadIronRooms
{
using DeadIronSim::Json;
using DeadIronWorkshop::EAct;

namespace
{
V3 Vec(const Json* J, const V3& Fallback = V3())
{
	if (!J || !J->IsArray() || J->Size() < 3) return Fallback;
	return V3(J->At(0), J->At(1), J->At(2));
}

Box BoxOf(const Json* J)
{
	Box B;
	if (!J || !J->IsArray() || J->Size() < 6) return B;
	B.Lo = V3(J->At(0), J->At(1), J->At(2));
	B.Hi = V3(J->At(3), J->At(4), J->At(5));
	return B;
}

double Clamp01(double V) { return std::fmin(1.0, std::fmax(0.0, V)); }
} // namespace

const char* RoomName(ERoom R)
{
	switch (R)
	{
	case ERoom::Blast: return "the blast room";
	case ERoom::Paint: return "the paint room";
	default: return "the shed";
	}
}

std::vector<Room> ReadRooms(const std::string& Text, std::string* OutError)
{
	std::vector<Room> Out;
	Json J;
	if (!Json::Parse(Text, J, OutError)) return Out;
	const Json* Rs = J.Get("rooms");
	if (!Rs || !Rs->IsArray())
	{
		if (OutError) *OutError = "no rooms list";
		return Out;
	}
	for (const Json& R : Rs->A)
	{
		Room Rm;
		Rm.Id = R.Str("id");
		const std::string Kind = R.Str("kind");
		Rm.Kind = Kind == "blast" ? ERoom::Blast : (Kind == "paint" ? ERoom::Paint : ERoom::None);
		Rm.Inside = BoxOf(R.Get("inside"));
		Rm.Door = BoxOf(R.Get("door"));
		Rm.Lamp = Vec(R.Get("lamp"));
		if (const Json* Hs = R.Get("hooks"))
			for (const Json& H : Hs->A)
			{
				Hook K;
				K.Kind = H.Str("kind") == "wall" ? EHook::Wall : EHook::Wire;
				K.At = Vec(H.Get("at"));
				K.Out = Vec(H.Get("out"), V3(0, -1, 0)).Normalized();
				K.MaxKg = H.Num("kg", K.Kind == EHook::Wall ? Tuning().WallKg : Tuning().WireKg);
				Rm.Hooks.push_back(K);
			}
		if (Rm.Kind != ERoom::None && !Rm.Id.empty()) Out.push_back(Rm);
	}
	return Out;
}

// ---- Hangers ----

Hangers::Hangers(const Room& R, const Tuning& InT) : Of(R), T(InT)
{
	On.assign(R.Hooks.size(), -1);
	Kg.assign(R.Hooks.size(), 0.0);
	Half.assign(R.Hooks.size(), 0.0);
}

int Hangers::Nearest(const V3& Eye, const V3& Dir, bool bFree) const
{
	int Best = -1;
	double BestOff = T.HookWidth;
	for (int I = 0; I < Count(); ++I)
	{
		if (bFree && On[size_t(I)] >= 0) continue;
		const V3 P = Of.Hooks[size_t(I)].At - Eye;
		const double Along = P.Dot(Dir);
		if (Along < 10.0 || Along > T.Reach) continue;
		const double Off = (P - Dir * Along).Length();
		if (Off < BestOff)
		{
			BestOff = Off;
			Best = I;
		}
	}
	return Best;
}

double Hangers::WireLoad() const
{
	double L = 0;
	for (size_t I = 0; I < On.size(); ++I)
		if (On[I] >= 0 && Of.Hooks[I].Kind == EHook::Wire) L += Kg[I];
	return L;
}

double Hangers::Sag() const
{
	// A tensioned wire: a centimetre unloaded, about five at its full load.
	return 1.0 + 4.0 * Clamp01(WireLoad() / T.WireLoadKg);
}

std::string Hangers::Refusal(int I, double Mass, double HalfWidth, const std::string& What) const
{
	if (I < 0 || I >= Count()) return "Point at a hook";
	if (On[size_t(I)] >= 0) return "Something's already on that hook";
	const Hook& H = Of.Hooks[size_t(I)];
	char Buf[160];
	if (Mass > H.MaxKg)
	{
		std::snprintf(Buf, sizeof(Buf), "The %s is %.0f kg: a %s takes %.0f kg at most", What.c_str(), Mass,
			H.Kind == EHook::Wire ? "hook on the wire" : "wall hook", H.MaxKg);
		return Buf;
	}
	if (H.Kind == EHook::Wire && WireLoad() + Mass > T.WireLoadKg)
	{
		std::snprintf(Buf, sizeof(Buf), "The wire's carrying %.0f kg already: the %s would be too much for it", WireLoad(), What.c_str());
		return Buf;
	}
	// What hangs either side mustn't touch it.
	for (int J = 0; J < Count(); ++J)
	{
		if (J == I || On[size_t(J)] < 0 || Of.Hooks[size_t(J)].Kind != H.Kind) continue;
		const double D = (Of.Hooks[size_t(J)].At - H.At).Length();
		if (D < HalfWidth + Half[size_t(J)] + T.Gap) return "Too close to what's on the next hook: use one further along";
	}
	return std::string();
}

bool Hangers::Hang(int I, int Part, double Mass, double HalfWidth)
{
	if (I < 0 || I >= Count() || On[size_t(I)] >= 0 || Part < 0) return false;
	Unhang(Part);
	On[size_t(I)] = Part;
	Kg[size_t(I)] = Mass;
	Half[size_t(I)] = HalfWidth;
	return true;
}

bool Hangers::Unhang(int Part)
{
	const int I = HookOf(Part);
	if (I < 0) return false;
	On[size_t(I)] = -1;
	Kg[size_t(I)] = 0;
	Half[size_t(I)] = 0;
	return true;
}

int Hangers::HookOf(int Part) const
{
	if (Part < 0) return -1;
	for (int I = 0; I < Count(); ++I)
		if (On[size_t(I)] == Part) return I;
	return -1;
}

// ---- Air ----

void Air::Step(double Dt, ERoom Kind, int Blasting, int Spraying, const Tuning& T)
{
	if (Dt <= 0) return;
	// Dust: the blasters put it in (less of it stays in the open shed, it drifts out); the extractor
	// takes it out all the while, slowly in the blast room, faster in the open.
	const double Settle = Kind == ERoom::Blast ? T.DustSettle : T.DustSettle * 4.0;
	Dust = Clamp01(Dust + Dt * (Blasting * T.DustPerJet * (Kind == ERoom::Blast ? 1.0 : 0.35) - Settle));
	// Overspray: the paint room's fan pulls it out fast, anywhere else it hangs about.
	const double Clear = Kind == ERoom::Paint ? T.MistClear : T.MistOpen;
	Mist = Clamp01(Mist + Dt * (Spraying * T.MistPerJet - Clear * 3.0 * Mist));
	if (Mist < 1e-4) Mist = 0;
	if (Dust < 1e-4) Dust = 0;
}

// ---- Jobs in rooms ----

std::string Check(ERoom Room, EAct Act)
{
	if (Room == ERoom::Paint && Act == EAct::Blast) return "Not in the paint room: the grit would get into everything. Blast it next door.";
	return std::string();
}

std::string Adjust(ERoom Room, const Air& InAir, DeadIronWorkshop::Job& J, const Tuning& T)
{
	const bool bBlast = J.Act == EAct::Blast;
	if (Room == ERoom::Blast && bBlast)
	{
		J.bBooth = true;
		return "in the blast room";
	}
	if (!bBlast && InAir.Dust > T.DirtyAir)
	{
		// Grit settling into the wet coat: worse the thicker the dust.
		const double Loss = T.DirtyLoss * Clamp01((InAir.Dust - T.DirtyAir) / (1.0 - T.DirtyAir) * 1.5);
		if (J.Quality > 0) J.Quality = std::fmax(0.05, J.Quality - Loss);
		J.bBooth = false;
		return "grit settled in the wet paint";
	}
	if (Room == ERoom::Paint && !bBlast)
	{
		J.bBooth = true;
		return "in the paint booth";
	}
	return std::string();
}

HangPose PoseOf(const V3& Lo, const V3& Hi)
{
	HangPose P;
	const double E[3] = {Hi.x - Lo.x, Hi.y - Lo.y, Hi.z - Lo.z};
	// Thinnest faces out; of the other two its own up stays up unless up is the thin one (a panel
	// lying flat), then the shorter of the two goes up (it hangs by its long edge).
	P.Thin = 0;
	for (int K = 1; K < 3; ++K)
		if (E[K] < E[P.Thin]) P.Thin = K;
	int A = (P.Thin + 1) % 3, B = (P.Thin + 2) % 3;
	if (P.Thin != 2)
	{
		P.Up = 2;
		P.Along = A == 2 ? B : A;
	}
	else
	{
		P.Up = E[A] <= E[B] ? A : B;
		P.Along = P.Up == A ? B : A;
	}
	const double Mid[3] = {(Lo.x + Hi.x) / 2, (Lo.y + Hi.y) / 2, (Lo.z + Hi.z) / 2};
	double Top[3] = {Mid[0], Mid[1], Mid[2]};
	Top[P.Up] = P.Up == 0 ? Hi.x : (P.Up == 1 ? Hi.y : Hi.z);
	P.Top = V3(Top[0], Top[1], Top[2]);
	P.HalfAlong = E[P.Along] / 2;
	P.Drop = E[P.Up];
	return P;
}
} // namespace DeadIronRooms
