// The engine crane's hydraulics and linkage, in plain C++17 with no Unreal types (SimTest/Crane).
//
// The crane (Tools/crane/blender_engine_crane.py, Docs/Crane.md) is drawn in its own "crane frame":
// metres, x towards the boom's tip, z up, the floor at z = 0, y across. Everything that moves turns in
// the x-z plane, so this works in two dimensions (X, Z):
//
//   * the boom turns about its pin on the mast (BoomPivot); 0 degrees is level as modelled, + raises it,
//   * the ram's foot is pinned on the brace (RamBase) and its rod's top under the boom (RamTopOnBoom,
//     in the boom's own frame): the ram's length sets the boom's angle,
//   * the pump handle is worked a stroke at a time: each push down drives StrokeMetres of oil into the
//     ram (none once the boom is at the top, or with more on the hook than the crane is rated for),
//   * the release button on the handle's grip bleeds the ram back slowly (a little faster under load),
//   * the tackle hangs straight down from the boom's tip (TipOnBoom); a part's lifting eye is held
//     HookBelowTip under the tip.
//
// Data/Crane/crane.json (written by the Blender script) has the same geometry; SimTest/Crane checks
// the two agree, so the model and the game can't drift apart.
#pragma once

namespace DeadIronWorkshop
{
struct CraneV2
{
	double X = 0, Z = 0;
};

struct CraneGeometry
{
	CraneV2 BoomPivot{0.07, 1.46};
	CraneV2 RamBase{0.30, 0.52};
	CraneV2 RamTopOnBoom{0.45, -0.09};
	CraneV2 TipOnBoom{1.73, -0.075};
	double MinDeg = -15.0, MaxDeg = 60.0;   // the boom's travel from level
	double HookBelowTip = 0.70;             // tip pin to a hung part's eye
	double PumpRestDeg = 28.0;              // the handle's rise above level at rest (as modelled)
	double PumpStrokeDeg = 42.0;            // how far down a full stroke takes it
	double BodyLength = 0.70, RodLength = 0.66;
	double MassKg = 68.0;
	// Not moved by the rig, but drawn by the game from the same numbers (crane frame, m).
	double PumpPivot[3] = {0.3238, 0.075, 0.6120};   // the pump handle's pivot at rest (on the ram body)
	double PushGrip[3] = {-0.27, 0.0, 1.02};         // the middle of the push handle's crossbar
	double Castors[4][2] = {{0.05, 0.36}, {0.05, -0.36}, {1.45, 0.515}, {1.45, -0.515}};
	double CastorTop = 0.0975;                       // the castors' swivels (top plates) are this high
	double CastorTrail = 0.035;                      // wheel axle behind the swivel axis
	double WheelRadius = 0.0375;
};

struct CraneTuning
{
	double StrokeMetres = 0.020;   // ram per full stroke of the handle
	double StrokeSeconds = 0.8;    // one stroke, handle held
	double LowerEmpty = 0.020;     // m/s of ram let back by the release with nothing on the hook
	double LowerPerTonne = 0.020;  // and more for each tonne on it
	double LowerMost = 0.035;
	double RatedKg = 1000.0;       // with the extension out (a 2 t crane's rating at its longest)
};

class CraneRig
{
public:
	explicit CraneRig(const CraneGeometry& G = CraneGeometry(), const CraneTuning& T = CraneTuning());

	const CraneGeometry& Geometry() const { return G; }
	const CraneTuning& Tuning() const { return Tune; }

	// The linkage.
	CraneV2 RamTopAt(double BoomDeg) const;
	double RamAt(double BoomDeg) const;          // ram length (foot pin to top pin), m
	double BoomAt(double Ram) const;             // the inverse (clamped to the travel)
	CraneV2 TipAt(double BoomDeg) const;
	CraneV2 HookAt(double BoomDeg) const;
	double RamMin() const { return RamAt(G.MinDeg); }
	double RamMax() const { return RamAt(G.MaxDeg); }

	// The state.
	void SetBoom(double Deg);
	void SetRam(double Metres);
	double Ram() const { return RamLen; }
	double Boom() const { return BoomDeg; }
	CraneV2 Tip() const { return TipAt(BoomDeg); }
	CraneV2 Hook() const { return HookAt(BoomDeg); }
	// How far the ram (body and rod) has turned about its foot from as modelled, degrees (+ the same way as the boom).
	double RamTurnDeg() const;
	// How far below its rest the pump handle is, degrees (0 .. PumpStrokeDeg).
	double PumpDeg() const;
	bool AtTop() const { return RamLen >= RamMax() - 1e-6; }
	bool AtBottom() const { return RamLen <= RamMin() + 1e-6; }

	// One step: the handle pumped (held), the release button held, kg on the hook. Pumping and the
	// release don't go together: the button wins. Returns true when a stroke's push down finished
	// (for its sound).
	bool Step(double Dt, bool bPump, bool bRelease, double LoadKg);
	int Strokes() const { return StrokeCount; }
	bool Overloaded(double LoadKg) const { return LoadKg > Tune.RatedKg; }
	double LowerRate(double LoadKg) const;       // m/s of ram with the button held

	// The stroke's phase: 0 handle up at rest, 0..0.5 going down (oil in), 0.5..1 back up.
	double Phase() const { return StrokePhase; }
	void SetPhase(double P) { StrokePhase = P; }

private:
	CraneGeometry G;
	CraneTuning Tune;
	double RamLen = 0, BoomDeg = 0, StrokePhase = 0;
	int StrokeCount = 0;
};
} // namespace DeadIronWorkshop
