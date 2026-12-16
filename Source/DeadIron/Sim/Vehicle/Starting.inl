// STARTING BY FEEL: PUMPING THE ACCELERATOR, FLOODING AND CLEARING IT (engine plan E5, 14 Dec 2026; Docs/Starting.md).
// Included by Engine.cpp, declared in EngineModel.h.
//
// A PETROL engine (the Scout): on a real carburettor each press of the accelerator squirts a little neat fuel into her.
// One hidden number, Systems.Wet, is the fuel standing in her cylinders and manifold, against what she needs to catch
// (Ignition.Pump.NeedCold cold, NeedWarm warm, 1 being a warm engine's):
//   - each stroke of the pedal down adds Shot (a full stroke); the pedal held while she cranks adds Hold a second;
//   - cranking draws fuel through the carburettor (Draw, ChokeDraw times as much with the choke out) and burns what is
//     there off (Burn x Wet), both at the speed she is turned (a flat battery turns her slower and does less);
//   - standing, it evaporates (Evap s);
//   - under Lean x need she is too thin: she turns and coughs and will not catch; between, she catches; over Flood x
//     need she is FLOODED: her plugs are wet, she will not fire, and what is there burns off only slowly (FloodBurn)
//     with no more drawn in. The person (12 Dec 2026): it is cleared by "turning the engine without the throttle down":
//     her foot right off and the starter turning. Touching the pedal while clearing adds fuel and sets her back.
//   - caught at last after a flood: rough, with a puff of black smoke (EvRichCatch).
// A healthy warm Scout still starts on the starter alone, so a new player is never stuck: two or three pumps (or the
// choke) is the cold-morning skill, and the battery is what a flood costs.
//
// A DIESEL does not flood this way: her pedal partly down while cranking from cold gives her the extra fuel she wants
// and she fires sooner (ColdThrottle.Help, at Upto of the pedal); more than RoughAbove and she catches rough and
// hunting, smoking white (Rough), until she warms.

namespace DeadIronSim
{
double MixtureNeed(const VehicleSpec& T, const TruckState& t)
{
	const auto& P = T.Engine.Ignition.Pump;
	const double Cold = T.Engine.Ignition.Choke.ColdBelow > 0 ? Clamp(1 - t.Engine.Warm / T.Engine.Ignition.Choke.ColdBelow, 0, 1) : 0;
	return P.NeedWarm + (P.NeedCold - P.NeedWarm) * Cold;
}

EMixture MixtureOf(const VehicleSpec& T, const TruckState& t)
{
	if (!T.Engine.Petrol || !T.Engine.Ignition.Pump.On) return EMixture::Right;
	const auto& P = T.Engine.Ignition.Pump;
	const double R = t.Systems.Wet / std::fmax(1e-6, MixtureNeed(T, t));
	return R < P.Lean ? EMixture::Lean : R > P.Flood ? EMixture::Flooded : EMixture::Right;
}

void StepMixture(const VehicleSpec& T, TruckState& t, double Dt)
{
	SystemsState& s = t.Systems;
	const double Pedal = Clamp(std::fmax(t.Throttle, t.HandThrottle), 0, 1);
	const double Down = std::fmax(0.0, Pedal - s.LastPedal);
	s.LastPedal = Pedal;
	if (!T.Engine.Petrol || !T.Engine.Ignition.Pump.On)
	{
		s.Wet = 0;
		return;
	}
	const auto& P = T.Engine.Ignition.Pump;
	EngineState& e = t.Engine;
	// (No fuel to her carburettor, no squirt: an empty tank, a blocked line.)
	const bool Fuelled = FuelArrives(T, s);
	if (e.Running)
	{
		// Running, she burns what was there within a few turns and draws as she needs: right.
		s.Wet += (MixtureNeed(T, t) - s.Wet) * std::fmin(1.0, Dt / 1.5);
		return;
	}
	if (Fuelled) s.Wet += P.Shot * Down;
	const double Turn = Clamp(std::fabs(e.Rpm) / std::fmax(1.0, P.CrankRef), 0, 1.5);
	const bool Flooded = MixtureOf(T, t) == EMixture::Flooded;
	if (Turn > 0.05)
	{
		// The choke: t.Stop on a petrol engine is her choke knob pulled out (ChokeWanted).
		const double Draw = Fuelled && !Flooded ? P.Draw * (t.Stop ? P.ChokeDraw : 1.0) : 0.0;
		const double Burn = Flooded ? P.FloodBurn : P.Burn;
		s.Wet += (Draw - Burn * s.Wet) * Turn * Dt;
		if (Fuelled && Pedal > 0.05) s.Wet += P.Hold * Pedal * Turn * Dt;
	}
	else s.Wet *= std::exp(-Dt / std::fmax(1.0, P.Evap));
	s.Wet = Clamp(s.Wet, 0, 20);
}

double ColdThrottleFire(const VehicleSpec& T, const TruckState& t)
{
	if (T.Engine.Petrol) return 1;
	const auto& C = T.Engine.ColdThrottle;
	const double Pedal = Clamp(std::fmax(t.Throttle, t.HandThrottle), 0, 1);
	if (Pedal <= 0.02 || Pedal > C.RoughAbove) return 1;
	return 1 - C.Help * Clamp(Pedal / std::fmax(0.01, C.Upto), 0, 1) * (1 - t.Engine.Warm);
}

double ColdThrottleRough(const VehicleSpec& T, const TruckState& t)
{
	if (T.Engine.Petrol) return 0;
	const auto& C = T.Engine.ColdThrottle;
	const double Pedal = Clamp(std::fmax(t.Throttle, t.HandThrottle), 0, 1);
	return Pedal > C.RoughAbove ? C.Rough * (1 - t.Engine.Warm) : 0;
}
} // namespace DeadIronSim
