#include "BikeSoil.h"

#include <algorithm>
#include <cstdlib>

namespace TorqueSim
{
DirtTable DirtTable::FromJson(const DeadIronSim::Json& J)
{
	DirtTable D;
	auto Read = [](const DeadIronSim::Json& O, DirtFeel& F) {
		F.Bite = O.Num("bite", F.Bite);
		F.SoftLoss = O.Num("softLoss", F.SoftLoss);
		F.Peak = O.Num("peak", F.Peak);
	};
	if (const DeadIronSim::Json* Ty = J.Get("tyre"))
	{
		D.Drag = Ty->Num("drag", D.Drag);
		D.Churn = Ty->Num("churn", D.Churn);
		D.Bearing = Ty->Num("bearing", D.Bearing);
		D.MaxSink = Ty->Num("maxSink", D.MaxSink);
	}
	if (const DeadIronSim::Json* Def = J.Get("default")) Read(*Def, D.Default);
	if (const DeadIronSim::Json* T = J.Get("types"))
		for (const auto& Pair : T->O)
		{
			const int Id = std::atoi(Pair.first.c_str());
			if (Id < 0 || Id > 63) continue;
			if (D.Types.size() <= size_t(Id)) D.Types.resize(size_t(Id) + 1, D.Default);
			Read(Pair.second, D.Types[size_t(Id)]);
		}
	return D;
}

void BikeSoil::Step(const DeadIronSim::SimWorld& World, const DeadIronSim::ITerrain& T, DeadIronSim::IDig* Dig, const DirtTable& Dirt,
	const SoilIn& In, SoilOut& Out)
{
	if (OwnFrom != &World || OwnMax != Dirt.MaxSink)
	{
		Own = World;
		// (No deeper in deep bog than elsewhere: MudContact::MaxSinkAt. MaxSink itself is left be: the mud's drag and
		// churn are reckoned against it.)
		if (Dirt.MaxSink > 0.0) Own.Mud.DeepSink = 0.0;
		OwnFrom = &World;
		OwnMax = Dirt.MaxSink;
	}
	const DeadIronSim::SimWorld& W = Own;
	namespace MC = DeadIronSim::MudContact;
	MC::FWheel Wh;
	Wh.Point = DeadIronSim::V3(In.Point.x, In.Point.y, In.Point.z);
	Wh.F = DeadIronSim::V3(In.Forward.x, In.Forward.y, In.Forward.z);
	Wh.S = DeadIronSim::V3(In.Side.x, In.Side.y, In.Side.z);
	Wh.Vx = In.VLong;
	Wh.Vy = In.VLat;
	Wh.Load = In.Load;
	Wh.Radius = In.Radius;
	Wh.Omega = In.Omega;
	Wh.Slip = In.Omega * In.Radius - In.VLong;
	Wh.Spread = 1.0;
	// (A bike tyre settles fully into soft ground at its own standing load: a narrow tyre on a light machine presses
	// the ground about as hard as a truck's.)
	Wh.Bearing = std::max(In.StaticLoad * Dirt.Bearing, 100.0);
	Wh.HalfWidth = In.HalfWidth;
	Wh.Grass = T.Surface(In.Point.x, In.Point.z) == DeadIronSim::SurfaceGrass;
	MC::FState& St = Mud[In.Wheel & 1];
	MC::FContact C;
	MC::Read(W, T, Dig, Wh, St, C);
	const DirtFeel& D = Dirt.For(T.GroundType(In.Point.x, In.Point.z));
	// Its grip: a knobbly loses less of it to soft ground than a plain tread (MudContact's own sum, base 1).
	Out.Grip = D.Bite * MC::Grip(W, 1.0, D.SoftLoss, 1.0, 1.0, 1.0, C.Soft);
	MC::Peaks(W, Dig, Wh, In.KappaPeak, In.AlphaPeak, St, C);
	Out.PeakSlip = D.Peak * C.SlipPeak / std::max(In.KappaPeak, 1e-3);
	Out.PeakAngle = C.AnglePeak / std::max(In.AlphaPeak, 1e-3);
	Out.Churn = Dirt.Churn * MC::Churn(W, Wh, 0.0, 1.0, C);   // (its own rolling is the bike sim's)
	Out.Drag = Dirt.Drag * MC::Drag(W, Wh, 1.0, C);
	Out.Hold = MC::Hold(W, Wh, C);
	// And it sinks, digs in when it spins, and leaves its rut (the trucks feel it too).
	static const MC::FTrack NoTrack{};
	const double Cap = Dirt.MaxSink > 0.0 ? Dirt.MaxSink : 1e9;
	St.Sink = std::min(St.Sink, Cap);
	MC::Sink(W, NoTrack, Dig, Wh, C, In.Dt, St);
	St.Sink = std::min(St.Sink, Cap);
	// (What it stands in that the ground's height doesn't already carry: the ride height has the ruts' floor in it.)
	const double Pressed = Dig ? std::max(0.0, -Dig->HeightAt(In.Point.x, In.Point.z)) : 0.0;
	Out.Sink = std::max(0.0, St.Sink - Pressed);
	Out.Soft = C.Soft;
}
} // namespace TorqueSim
