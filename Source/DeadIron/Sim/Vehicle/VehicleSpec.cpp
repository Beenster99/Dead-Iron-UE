#include "VehicleSpec.h"

#include <algorithm>
#include <cmath>

#include "SimJson.h"

namespace DeadIronSim
{
// (Named, not anonymous: Unreal builds several .cpp files as one, and anonymous namespaces would meet.)
namespace SpecDetail
{
V3 Vec(const Json* J)
{
	return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3();
}
const Json& Obj(const Json& J, const char* Key)
{
	static const Json Empty;
	const Json* C = J.Get(Key);
	return C ? *C : Empty;
}

// The full-fuel curve between its points (sim/systems.ts curveAt: no fall-off past the end).
double CurveAt(const std::vector<std::array<double, 2>>& C, double Rpm)
{
	if (Rpm <= C[0][0]) return C[0][1];
	for (size_t i = 1; i < C.size(); i++)
		if (Rpm <= C[i][0]) return C[i - 1][1] + ((C[i][1] - C[i - 1][1]) * (Rpm - C[i - 1][0])) / (C[i][0] - C[i - 1][0]);
	return C.back()[1];
}
} // namespace SpecDetail
using namespace SpecDetail;

bool VehicleSpec::HasSlot(const std::string& S) const
{
	return std::find(Slots.begin(), Slots.end(), S) != Slots.end();
}

bool VehicleSpec::FromJson(const Json& J, std::string* Error)
{
	auto Fail = [&](const char* What) {
		if (Error) *Error = What;
		return false;
	};
	if (!J.IsObject()) return Fail("not an object");
	Id = J.Str("id");
	Name = J.Str("name");
	Mass = J.Num("mass");
	Com = Vec(J.Get("com"));
	const Json& In = Obj(J, "inertia");
	InertiaPitch = In.Num("pitch");
	InertiaYaw = In.Num("yaw");
	InertiaRoll = In.Num("roll");
	const Json& Ax = Obj(J, "axles");
	Front = {Obj(Ax, "front").Num("z"), Obj(Ax, "front").Num("halfTrack")};
	Rear = {Obj(Ax, "rear").Num("z"), Obj(Ax, "rear").Num("halfTrack")};
	const Json* R2 = Ax.Get("rear2");
	HasRear2 = R2 && R2->IsObject();
	if (HasRear2) Rear2 = {R2->Num("z"), R2->Num("halfTrack")};
	Tracked = J.Get("track") && J.Get("track")->IsObject();
	if (Tracked)
	{
		const Json& Tr = *J.Get("track");
		auto& K = Track;
		K.Stations.clear();
		if (const Json* St = Tr.Get("stations"))
			for (const Json& Z : St->A) K.Stations.push_back(Z.N);
		if (K.Stations.size() < 2) return Fail("track.stations: two or more");
		K.HalfTrack = Tr.Num("halfTrack");
		K.Width = Tr.Num("width");
		K.Inertia = Tr.Num("inertia");
		K.SteerRatio = Tr.Num("steerRatio", 1);
		K.LeverCurve = Tr.Num("leverCurve", 2);
		K.SteerTorque = Tr.Num("steerTorque");
		K.TrainDrag = Tr.Num("trainDrag");
		K.OffRolling = Tr.Num("offRolling", 1);
		K.WalkOn = Tr.Num("walkOn", 1);
		K.WalkSteer = Tr.Num("walkSteer");
		K.WalkSpeed = Tr.Num("walkSpeed");
		K.ThrowScrub = Tr.Num("throwScrub");
		K.ThrowTime = Tr.Num("throwTime");
		K.WheelSeized = Tr.Num("wheelSeized");
		K.OilFrees = Tr.Num("oilFrees", 1);
		K.Spread = Tr.Num("spread", 1);
		K.SideMu = Tr.Num("sideMu", 1);
		K.Scrub = Tr.Num("scrub");
		K.Tear = Tr.Num("tear");
		K.Press = int(Tr.Num("press", 1));
		K.Brake = Tr.Num("brake");
		K.Hand = Tr.Num("hand");
	}
	Trailer = J.Get("trailer") && J.Get("trailer")->IsObject();

	const Json& Wh = Obj(J, "wheel");
	Wheel.Radius = Wh.Num("radius");
	Wheel.Width = Wh.Num("width");
	Wheel.Inertia = Wh.Num("inertia");

	const Json& Su = Obj(J, "suspension");
	Suspension.Sideways = Su.Num("sideways");
	Suspension.Lift = Su.Num("lift");
	Suspension.MaxLength = Su.Num("maxLength") + Suspension.Lift;
	Suspension.Hang = Su.Num("hang", 0) > 0 ? Su.Num("hang", 0) + Suspension.Lift : 0;
	Suspension.MinLength = Su.Num("minLength") + Suspension.Lift;
	Suspension.Front = {Obj(Su, "front").Num("stiffness"), Obj(Su, "front").Num("damping"), Obj(Su, "front").Num("second", 0), Obj(Su, "front").Num("secondFrom", 0), Obj(Su, "front").Num("antiRoll", 0), Obj(Su, "front").Num("antiRollDamping", 0)};
	Suspension.Rear = {Obj(Su, "rear").Num("stiffness"), Obj(Su, "rear").Num("damping"), Obj(Su, "rear").Num("second", 0), Obj(Su, "rear").Num("secondFrom", 0), Obj(Su, "rear").Num("antiRoll", 0), Obj(Su, "rear").Num("antiRollDamping", 0)};
	Suspension.BumpStiffness = Su.Num("bumpStiffness");
	Suspension.BumpDamping = Su.Num("bumpDamping");

	Steering.MaxDeg = Obj(J, "steering").Num("maxDeg");
	Steering.Rate = Obj(J, "steering").Num("rate");
	Steering.Rear = Obj(J, "steering").Num("rear", 0);

	const Json& E = Obj(J, "engine");
	Engine.TorqueCurve.clear();
	if (const Json* C = E.Get("torqueCurve"))
		for (const Json& P : C->A) Engine.TorqueCurve.push_back({P.At(0), P.At(1)});
	if (Engine.TorqueCurve.empty()) return Fail("engine.torqueCurve missing");
	Engine.IdleRpm = E.Num("idleRpm");
	Engine.MaxRpm = E.Num("maxRpm");
	Engine.DroopRpm = E.Num("droopRpm");
	Engine.StallRpm = E.Num("stallRpm");
	Engine.Inertia = E.Num("inertia");
	Engine.Friction = E.Num("friction");
	Engine.FrictionPerRpm = E.Num("frictionPerRpm");
	Engine.StoppedDrag = E.Num("stoppedDrag");
	Engine.ExhaustBrake = 0;
	if (const double Share = E.Num("exhaustBrake"))
		for (const auto& P : Engine.TorqueCurve) Engine.ExhaustBrake = std::fmax(Engine.ExhaustBrake, Share * P[1]);
	Engine.SeizedDrag = E.Num("seizedDrag");
	Engine.Cylinders = int(E.Num("cylinders", 6));
	Engine.Petrol = E.Str("fuel") == "petrol";
	Engine.Power = E.Num("power", 1);
	const Json& Tu = Obj(E, "turbo");
	Engine.Turbo = {Tu.Num("gain"), Tu.Num("spoolRpm"), Tu.Num("fullRpm", 1), Tu.Num("rise", 1), Tu.Num("fall", 1)};
	const Json& St = Obj(E, "starter");
	Engine.Starter = {St.Num("torque"), St.Num("freeRpm"), St.Num("fireRpm"), St.Num("fireTime")};
	const Json& Fs = Obj(E, "firstStart");
	Engine.FirstStart = {Fs.Num("warmTime", 1), Fs.Num("missCold"), Fs.Num("coolTime", 1)};
	const Json& Wo = Obj(E, "worn");
	Engine.Worn = {Wo.Num("dragLess"), Wo.Num("fireRise"), Wo.Num("power"), Wo.Num("missCold"), Wo.Num("oilUse")};
	Engine.OldSmoke.Lag = Obj(E, "oldSmoke").Num("lag", 0.5);
	const Json& Et = Obj(E, "ether");
	Engine.Ether = {Et.Num("fireRpm"), Et.Num("fireLess"), Et.Num("torque"), Et.Num("use"), Et.Num("evaporate"), Et.Num("knockAbove"), Et.Num("wear")};
	const Json& Dr = Obj(E, "drown");
	Engine.Drown = {Dr.Num("ingest"), Dr.Num("lockAt", 1), Dr.Num("bendRpm"), Dr.Num("bend"), Dr.Num("expel")};
	const Json& Ig = Obj(E, "ignition");
	const Json& IgS = Obj(Ig, "spark");
	Engine.Ignition.Spark = {IgS.Num("lowVolts", 20), IgS.Num("noVolts", 15), IgS.Num("fires", 0.35)};
	const Json& IgC = Obj(Ig, "choke");
	Engine.Ignition.Choke = {IgC.Num("coldBelow", 0.5), IgC.Num("coldFire", 2.4), IgC.Num("richSmoke", 0.5), IgC.Num("richMiss", 0.25), IgC.Num("coldEven", 0.3), IgC.Num("coldThin", 1.5)};
	const Json& Gl = Obj(E, "glow");
	Engine.Glow = {!Engine.Petrol && !Trailer && Gl.Bool("on", true), Gl.Num("coldFire", 2.2), Gl.Num("coldMiss", 0.5)};
	const Json& IgK = Obj(Ig, "carb");
	Engine.Ignition.Carb = {IgK.Num("refill", 0.3), IgK.Num("gumFill", 0.25), IgK.Num("gumMiss", 0.55), IgK.Num("gumClears", 1800)};
	{
		const Json& Pu = Obj(Ig, "pump");
		auto& P = Engine.Ignition.Pump;
		P.On = Pu.Bool("on", true);
		P.Shot = Pu.Num("shot", P.Shot), P.Hold = Pu.Num("hold", P.Hold), P.Draw = Pu.Num("draw", P.Draw), P.ChokeDraw = Pu.Num("chokeDraw", P.ChokeDraw);
		P.Burn = Pu.Num("burn", P.Burn), P.FloodBurn = Pu.Num("floodBurn", P.FloodBurn), P.CrankRef = Pu.Num("crankRef", P.CrankRef), P.Evap = Pu.Num("evap", P.Evap);
		P.NeedCold = Pu.Num("needCold", P.NeedCold), P.NeedWarm = Pu.Num("needWarm", P.NeedWarm), P.Lean = Pu.Num("lean", P.Lean), P.Flood = Pu.Num("flood", P.Flood);
		const Json& Ct = Obj(E, "coldThrottle");
		auto& C = Engine.ColdThrottle;
		C.Help = Ct.Num("help", C.Help), C.Upto = Ct.Num("upto", C.Upto), C.RoughAbove = Ct.Num("roughAbove", C.RoughAbove), C.Rough = Ct.Num("rough", C.Rough);
	}

	const Json& El = Obj(J, "electrics");
	Electrics.RestVolts0 = Obj(El, "restVolts").At(0);
	Electrics.RestVolts1 = Obj(El, "restVolts").At(1);
	Electrics.Internal = El.Num("internal");
	Electrics.InternalPower = El.Num("internalPower", 1);
	Electrics.DropOutVolts = El.Num("dropOutVolts");
	Electrics.ClickPeriod = El.Num("clickPeriod");
	Electrics.CrankDrain = El.Num("crankDrain");
	Electrics.ChargeRate = El.Num("chargeRate");
	Electrics.ChargeRpm = El.Num("chargeRpm");
	Electrics.ChargeVolts = El.Num("chargeVolts");
	const Json& La = Obj(J, "lamps");
	Lamps.Head = La.Num("head", 1);
	Lamps.Extra = La.Num("extra");
	Lamps.Work = La.Num("work");
	Lamps.Search = La.Num("search");
	Lamps.Beacons = La.Num("beacons");
	Lamps.Drain = La.Num("drain", 0.00008);
	const Json& Ho = Obj(J, "horn");
	Horn.Level = Ho.Num("level", 1);
	Horn.Pitch = Ho.Num("pitch", 1);
	Horn.Air = Ho.Num("air") > 0.5;
	HasAir = Obj(J, "air").Num("on") > 0.5;
	RadioBearing = Obj(J, "radio").Num("bearing", 1);
	RadioRange = Obj(J, "radio").Num("range", 0);

	const Json& Fu = Obj(J, "fuelSystem");
	FuelSystem.Capacity = Fu.Num("capacity");
	FuelSystem.Start = Fu.Num("start");
	FuelSystem.Line = Fu.Num("line", 1);
	FuelSystem.FireAt = Fu.Num("fireAt");
	FuelSystem.SolidAt = Fu.Num("solidAt", 1);
	FuelSystem.SelfPurge = Fu.Num("selfPurge");
	FuelSystem.DryDraw = Fu.Num("dryDraw");
	FuelSystem.Bsfc = Fu.Num("bsfc");
	FuelSystem.IdleBurn = Fu.Num("idleBurn");
	const Json& Fa = Obj(Fu, "air");
	FuelSystem.Air = {Fa.Num("missBase"), Fa.Num("missLoad"), Fa.Num("spell", 1)};
	const Json& Fw = Obj(Fu, "water");
	FuelSystem.Water = {Fw.Num("reach"), Fw.Num("drowned", 1), Fw.Num("missBase"), Fw.Num("missLoad"), Fw.Num("drain"), Fw.Num("drainFuel"), Fw.Num("drainAir")};

	const Json& K = Obj(J, "cooling");
	Cooling.Ambient = K.Num("ambient");
	Cooling.Heater = K.Num("heater");
	Cooling.Capacity = K.Num("capacity", 1);
	Cooling.SpeedUp = K.Num("speedUp", 1);
	Cooling.ShaftToCoolant = K.Num("shaftToCoolant");
	Cooling.FrictionToCoolant = K.Num("frictionToCoolant");
	Cooling.IdleHeat = K.Num("idleHeat");
	Cooling.DesignAmbient = Obj(K, "design").Num("ambient");
	Cooling.DesignTemp = Obj(K, "design").Num("temp", 1);
	Cooling.DesignRefKw = Obj(K, "design").Num("refKw", 1);
	Cooling.AirRamFull = Obj(K, "air").Num("ramFull", 1);
	Cooling.AirPower = Obj(K, "air").Num("power", 1);
	Cooling.LabourPower = Obj(K, "labour").Num("power");
	Cooling.LabourMost = Obj(K, "labour").Num("most", 1);
	Cooling.Worn = K.Num("worn");
	Cooling.WornShare = K.Num("wornShare");
	Cooling.OilShare = K.Num("oilShare");
	Cooling.OldOilFriction = K.Num("oldOilFriction");
	Cooling.Clogged = K.Num("clogged");
	Cooling.StoppedUa = K.Num("stoppedUa");
	Cooling.Radiator = K.Num("radiator", 1);
	Cooling.Thermostat0 = Obj(K, "thermostat").At(0);
	Cooling.Thermostat1 = Obj(K, "thermostat").At(1);
	Cooling.LevelPower = K.Num("levelPower", 1);
	Cooling.BoilAt = K.Num("boilAt");
	// (Her pressure cap: her water boils at BoilAt open to the air, but she only loses it once it lifts her cap.)
	Cooling.VentAt = K.Num("ventAt", Cooling.BoilAt);
	Cooling.BoilOff = K.Num("boilOff");
	Cooling.Derate0 = Obj(K, "derate").At(0);
	Cooling.Derate1 = Obj(K, "derate").At(1, 1);
	Cooling.DerateTo = K.Num("derateTo", 1);
	Cooling.SeizeAt = K.Num("seizeAt");
	Cooling.RestartBelow = K.Num("restartBelow");
	Cooling.LeakCold = Obj(K, "leak").Num("cold");
	Cooling.LeakHot = Obj(K, "leak").Num("hot");

	const Json& O = Obj(J, "oil");
	Oil.ReliefBar = O.Num("reliefBar");
	Oil.BarAtIdle = O.Num("barAtIdle");
	Oil.BuildTime = O.Num("buildTime", 1);
	Oil.HotThin = O.Num("hotThin");
	Oil.TempRise = O.Num("tempRise", 30);
	Oil.TempLag = O.Num("tempLag", 60);
	Oil.LowLevel = O.Num("lowLevel", 1);
	Oil.StarveBelow = O.Num("starveBelow");
	Oil.StarveHeat = O.Num("starveHeat");
	Oil.ScuffRate = O.Num("scuffRate");
	Oil.ScuffFriction = O.Num("scuffFriction");
	Oil.LeakStanding = Obj(O, "leak").Num("standing");
	Oil.LeakRunning = Obj(O, "leak").Num("running");

	const Json& Cl = Obj(J, "clutch");
	Clutch = {Cl.Num("capacity"), Cl.Num("takeUpTime", 1), Cl.Num("biteRpm"), Cl.Num("biteBand", 1), Cl.Num("releaseAboveIdle"), Cl.Num("throttleOn"), Cl.Num("brakeOut")};

	const Json& Gb = Obj(J, "gearbox");
	Gearbox.Gears.clear();
	if (const Json* G = Gb.Get("gears"))
		for (const Json& X : G->A) Gearbox.Gears.push_back(X.N);
	Gearbox.LowRange = Gb.Num("lowRange", 1);
	Gearbox.Axle = Gb.Num("axle", 1);
	Gearbox.ShiftTime = Gb.Num("shiftTime", 0);
	Gearbox.Synchro = Gb.Bool("synchro", true);
	Gearbox.NoSynchroWait = Gb.Num("noSynchroWait", 0.45);
	DiffLockFront = Obj(J, "diffLock").Bool("front");

	const Json& Br = Obj(J, "brakes");
	Brakes = {Br.Num("front"), Br.Num("rear"), Br.Num("hand"), Br.Num("seized"), Br.Num("freeAfter", 1), Obj(Br, "bite").At(0), Obj(Br, "bite").At(1, 1)};

	const Json& Ty = Obj(J, "tyre");
	Tyre = {Ty.Num("mu"), Ty.Num("slipPeak"), Ty.Num("anglePeak"), Ty.Num("lowSpeed", 1), Ty.Num("minSide"), Ty.Num("bristleStiffness"), Ty.Num("bristleRelax", 1), Ty.Num("rolling"),
			Ty.Num("flatDrop"), Ty.Num("flatGripLoss"), Ty.Num("flatDrag"), Ty.Num("footprint"), Ty.Num("rim")};
	Tyre.SoftLoss = Ty.Num("softLoss", 1);
	Tyre.HardGrip = Ty.Num("hardGrip", 1);
	Tyre.RearSpread = Ty.Num("rearSpread", 1);
	Tyre.RoadPsi = Ty.Num("roadPsi", 0);

	const Json& Ru = Obj(J, "running");
	Running.PerishedLeak = Ru.Num("perishedLeak");
	Running.Drum = Ru.Num("drum", 1);
	Running.DrumGrip = Ru.Num("drumGrip");
	const Json& Jk = Obj(Ru, "jack");
	Running.Jack = {Jk.Num("lift"), Jk.Num("lower"), Jk.Num("most"), Jk.Num("under"), Jk.Num("stiffness"), Jk.Num("damping"), Jk.Num("foot")};

	const Json& Bo = Obj(J, "body");
	Body.Points.clear();
	if (const Json* P = Bo.Get("points"))
		for (const Json& X : P->A) Body.Points.push_back(V3(X.At(0), X.At(1), X.At(2)));
	const Json& Rub = Obj(Bo, "rub");
	Body.RubEnds0 = Obj(Rub, "ends").At(0);
	Body.RubEnds1 = Obj(Rub, "ends").At(1);
	Body.RubHalf = Rub.Num("half");
	Body.RubSides = Rub.Num("sides");
	Body.RubLength = Rub.Num("length");
	Body.RubMid = Rub.Num("mid");
	Body.RubY = Rub.Num("y");
	Body.Stiffness = Bo.Num("stiffness");
	Body.Damping = Bo.Num("damping");
	Body.Mu = Bo.Num("mu");
	Body.Grip = Bo.Num("grip");
	const Json* Ae = Bo.Get("axleEnd");
	Body.HasAxleEnd = Ae && Ae->IsObject();
	if (Body.HasAxleEnd)
	{
		Body.AxleEndInboard = Ae->Num("inboard");
		Body.AxleEndTube = Ae->Num("tube");
	}
	Body.Posts.clear();
	if (const Json* Po = Bo.Get("posts"))
		for (const Json& X : Po->A) Body.Posts.push_back(X.N);
	Body.PostRadius = Bo.Num("postRadius");
	Drag = J.Num("drag");
	const Json& Wa = Obj(J, "water");
	Water.Float = Wa.Num("float");
	Water.Bottom = Wa.Num("bottom");
	Water.Top = Wa.Num("top");
	Water.Drag = Wa.Num("drag");
	Water.Bow = Wa.Num("bow");
	Water.BowDepth = Wa.Num("bowDepth", 1);
	Water.Vent = Wa.Num("vent");
	Water.HasExhaust = Wa.Get("exhaust") && Wa.Get("exhaust")->IsNumber();
	Water.Exhaust = Wa.Num("exhaust");
	Intake = Vec(J.Get("intake"));
	HasIntake = J.Get("intake") && J.Get("intake")->IsArray();
	const Json* Sn = J.Get("snorkel");
	HasSnorkel = Sn && Sn->IsObject();
	SnorkelHead = HasSnorkel ? Vec(Sn->Get("head")) : V3();

	const Json* Ct = J.Get("ctis");
	Ctis.On = Ct && Ct->IsObject();
	if (Ctis.On) Ctis = {true, Ct->Num("floor"), Ct->Num("deflate"), Ct->Num("inflate"), Ct->Num("ratedRpm", 1)};

	Slots.clear();
	if (const Json* Sl = J.Get("slots"))
		for (const auto& KV : Sl->O)
			if (!KV.second.IsNull()) Slots.push_back(KV.first);

	// Her cooling, sized for her own engine (sim/systems.ts coolingOf).
	{
		double RatedPower = 0, RatedRpm = Engine.MaxRpm;
		for (double Rpm = Engine.IdleRpm; Rpm <= Engine.MaxRpm; Rpm += 10)
		{
			const double P = CurveAt(Engine.TorqueCurve, Rpm) * Rpm * (Pi / 30);
			if (P > RatedPower)
			{
				RatedPower = P;
				RatedRpm = Rpm;
			}
		}
		const double Scale = RatedPower / (Cooling.DesignRefKw * 1000);
		const double IdleHeat = Cooling.IdleHeat * Scale;
		const double Friction = (Engine.Friction + Engine.FrictionPerRpm * RatedRpm) * RatedRpm * (Pi / 30);
		const double Heat = Cooling.ShaftToCoolant * RatedPower + Cooling.FrictionToCoolant * Friction + (IdleHeat * RatedRpm) / Engine.IdleRpm;
		Cool = {RatedRpm, RatedPower, Scale, Heat / (Cooling.DesignTemp - Cooling.DesignAmbient), Cooling.StoppedUa * Scale, Cooling.Capacity * Scale, IdleHeat};
		// (Her radiator's own share: 1 as she comes, so her curve's radiator; more with an upgrade.)
		Cool.Ua *= Cooling.Radiator;
	}
	return true;
}

bool VehicleSpec::LoadFile(const std::string& Path, VehicleSpec& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.FromJson(J, Error);
}

bool SimWorld::FromJson(const Json& J, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "not an object";
		return false;
	}
	const Json& M = Obj(J, "mud");
	Mud.MuLoss = M.Num("muLoss");
	Mud.SlipPeakSoft = M.Num("slipPeakSoft");
	Mud.AnglePeakSoft = M.Num("anglePeakSoft");
	Mud.StaticSink = M.Num("staticSink");
	Mud.MaxSink = M.Num("maxSink", 1);
	Mud.DigRate = M.Num("digRate");
	Mud.DigFrom = M.Num("digFrom");
	Mud.RecoverLength = M.Num("recoverLength", 1);
	Mud.DragSoft = M.Num("dragSoft");
	Mud.DragSink = M.Num("dragSink");
	Mud.DragSpeed = M.Num("dragSpeed");
	Mud.GiveFrom = M.Num("giveFrom", 0);
	Mud.GiveFull = M.Num("giveFull", 0);
	Mud.ChurnSoft = M.Num("churnSoft");
	Mud.ChurnSink = M.Num("churnSink");
	// Deep mud (Docs/Ground.md "Deep mud"; only where the dig map keeps it).
	Mud.DeepSink = M.Num("deepSink");
	Mud.DeepFrom = M.Num("deepFrom", 0.6);
	Mud.DeepHub = M.Num("deepHub", 0.85);
	Mud.BowPlough = M.Num("bowPlough");
	Mud.DeepBite = M.Num("deepBite", 0);
	Mud.DeepDrag = M.Num("deepDrag", 1);
	const Json& Tf = Obj(M, "turf");
	const Json& So = Obj(Tf, "soil");
	Mud.Turf = {Tf.Num("press"), Tf.Num("tear"), Tf.Num("rate"), Obj(So, "rate").At(0), Obj(So, "rate").At(1), So.Num("spinFrom"), So.Num("spinMost"), So.Num("wet", 1),
				Obj(So, "mud").At(0), Obj(So, "mud").At(1, 1), Obj(So, "deep").At(0), Obj(So, "deep").At(1), So.Num("wall"), So.Num("wallMost")};
	const Json& D = Obj(J, "dig");
	Dig = {D.Num("ahead"), D.Num("tread"), D.Num("churnFrom"), D.Num("churnFull", 1), D.Num("compact"), D.Num("compactDepth", 1), D.Num("hold"), D.Num("holdMax"), D.Num("from"), D.Num("slump"),
		   D.Num("workPerM"), D.Num("workSpin"), D.Num("workSoften"), D.Num("workWet", 1)};
	const Json& B = Obj(J, "bearingRef");
	BearingRefMass = B.Num("mass");
	BearingRefWheelWidth = B.Num("wheelWidth", 1);
	BearingRefWheelRadius = B.Num("wheelRadius", 1);
	StarterWorn = J.Num("starterWorn");
	OilSludge = Obj(J, "oilAge").Num("sludge");
	OilClog = Obj(J, "oilAge").Num("clog");
	OwnWear = J.Num("ownWear");
	TickRate = int(Obj(J, "tick").Num("rate", 60));
	Substeps = int(Obj(J, "tick").Num("substeps", 4));
	return true;
}

bool SimWorld::LoadFile(const std::string& Path, SimWorld& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.FromJson(J, Error);
}
} // namespace DeadIronSim
