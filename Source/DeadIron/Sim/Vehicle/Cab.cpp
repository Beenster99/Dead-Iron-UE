// Docs/CabView.md. A kind's driving seat (Cab.h).
#include "Vehicle/Cab.h"

#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace
{
V3 Vec(const Json* J, const V3& Fallback = V3())
{
	if (!J || !J->IsArray() || J->Size() < 3) return Fallback;
	return V3(J->At(0), J->At(1), J->At(2));
}
} // namespace

bool ReadCabs(const Json& File, std::map<std::string, CabSeat>& Out)
{
	if (!File.IsObject()) return false;
	for (const auto& [Kind, K] : File.O)
	{
		if (!K.IsObject() || !K.Get("eye")) continue; // (the note)
		CabSeat S;
		S.Eye = Vec(K.Get("eye"));
		S.PassengerEye = Vec(K.Get("passengerEye"), V3(-S.Eye.x, S.Eye.y, S.Eye.z));
		S.Riders.push_back(S.PassengerEye);
		if (const Json* R = K.Get("rearSeats"); R && R->IsArray())
			for (const Json& E : R->A) S.Riders.push_back(Vec(&E));
		S.RearDoorZ = K.Num("rearDoorZ", 0.0);
		if (const Json* W = K.Get("steering"); W && W->IsObject())
		{
			S.Wheel.bHas = true;
			S.Wheel.Centre = Vec(W->Get("centre"));
			S.Wheel.Tilt = W->Num("tilt");
			S.Wheel.Radius = W->Num("radius", S.Wheel.Radius);
		}
		if (const Json* C = K.Get("controls"); C && C->IsArray())
			for (const Json& E : C->A)
			{
				CabControl Ctl;
				Ctl.Id = E.Str("id");
				Ctl.Label = E.Str("label");
				Ctl.At = Vec(E.Get("at"));
				Ctl.Reach = E.Num("reach", Ctl.Reach);
				Ctl.bByFeel = E.Bool("byFeel", false);
				if (!Ctl.Id.empty()) S.Controls.push_back(Ctl);
			}
		Out[Kind] = S;
	}
	return !Out.empty();
}

V3 CabWheel::Face() const { return V3(0.0, -std::sin(Tilt), std::cos(Tilt)); }
V3 CabWheel::Twelve() const { return V3(0.0, std::cos(Tilt), std::sin(Tilt)); }
V3 CabWheel::Rim(double Clock) const { return Centre + Twelve() * (Radius * std::cos(Clock)) + V3(1.0, 0.0, 0.0) * (Radius * std::sin(Clock)); }

const CabControl* CabSeat::Find(const std::string& Id) const
{
	for (const CabControl& C : Controls)
		if (C.Id == Id) return &C;
	return nullptr;
}

bool ReadCabsFile(const std::string& Path, std::map<std::string, CabSeat>& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return ReadCabs(J, Out);
}

const CabControl* PickCabControl(const CabSeat& Seat, const V3& From, const V3& Dir, double MaxDist)
{
	const CabControl* Best = nullptr;
	double BestOff = 0.0;
	for (const CabControl& C : Seat.Controls)
	{
		const V3 To = C.At - From;
		double Along = To.Dot(Dir);
		double Miss = (To - Dir * Along).Length();
		if (C.bShaft)
		{
			// The nearest the look passes to its shaft, pivot to knob (a lever is taken by its knob where it
			// stands now, or its shaft, never by where its neighbour's knob would be).
			// (Closest points of the look's line and the shaft's segment.)
			const V3 Seg = C.At - C.Base;
			const V3 W = C.Base - From;
			const double A = Seg.Dot(Seg), B = Seg.Dot(Dir), D = Seg.Dot(W), E = Dir.Dot(W);
			const double Den = A - B * B;   // (Dir is unit)
			double S = Den > 1e-12 ? (B * E - D) / Den : 0.0;
			S = S < 0.0 ? 0.0 : (S > 1.0 ? 1.0 : S);
			const V3 P = C.Base + Seg * S;
			Along = (P - From).Dot(Dir);
			Miss = ((P - From) - Dir * Along).Length();
		}
		if (Along <= 0.0 || Along > MaxDist) continue;
		// How far the ray passes from it, as a share of its reach (a big lever's knob and a small
		// switch are each taken by a look at them, the nearer miss winning).
		const double Off = Miss / C.Reach;
		if (Off > 1.0) continue;
		if (!Best || Off < BestOff)
		{
			Best = &C;
			BestOff = Off;
		}
	}
	return Best;
}
} // namespace DeadIronSim
