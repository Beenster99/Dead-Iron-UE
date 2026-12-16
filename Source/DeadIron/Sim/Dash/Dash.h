// The truck's instruments and the driving HUD, plain C++17 (no Unreal types): what each dial reads and
// how its needle stands, the faces painted as Dead Iron paints them (src/view/truck/dials.ts: black
// faces, cream figures, green / amber / red bands), where the faces, needles and warning lamps sit on
// each kind's dash (from Data/Fix/works.json's "dash", Dead Iron's own layout), and the HUD's line of
// what she is in (gear, high or low, 2WD / 4WD / 6WD, diff lock, handbrake). Dash/ draws them in the
// cab and on the HUD; SimTest/Dash checks them (Docs/Dash.md).
//
// Her design frame: metres, x right, y up from the ground, -z forward, origin midway between her axles.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronDash
{
using DeadIronSim::V3;

// The five dials, in the order Data/Fix/works.json lists them (and the HUD draws them), then the
// speedometer every cab has in front of its driver (the person, 15 Dec 2026: "add a speedometer to all
// vehicles, inside the cab and on the HUD too"; Dead Iron had none, so its place is dash.json's).
enum EDial : int { Oil = 0, Water = 1, Volts = 2, Fuel = 3, Revs = 4, Speed = 5, DialCount = 6, WorksDials = 5,
	// (V4 vehicle upgrades: gauges bolted to her cab console, each its own face in the picture's third row.)
	Tilt = 6, OilTemp = 7, Wade = 8,
	// (V3 M7b) the Surveyor III's brake air pressure gauge, the fourth row's first face.
	Air = 9, AllDials = 10 };
// The three warning lamps over the first three small dials (Sim/Fix GaugeReadings' bits 1, 2, 4).
enum ELamp : int { LampOil = 0, LampTemp = 1, LampCharge = 2, LampCount = 3 };

// A kind's dial scales (Dead Iron CONFIG.truck.dash, and a kind's own `dash` where it has one).
struct DialTuning
{
	double RevMax = 3000, RevGreenLo = 900, RevGreenHi = 1900, RevAmber = 2300, RevRed = 2550;
	double TempWarn = 98, OilWarn = 1.0, BoilAt = 106;
	// The lamps' middles above the small dials' (m up the dash) and their jewels' radius.
	double LampLift = 0.085, LampRadius = 0.014;
	// The speedometer: the top of its scale (mph), and its middle on the dash: across at SpeedoX (m, her
	// design x, in front of the driver) and SpeedoUp up the dash's face from the rev counter's middle.
	// Its radius is the rev counter's. (Places found clear of the wheel's rim and spokes from her seat:
	// Docs/Dash.md "The speedometer".)
	double SpeedMax = 60, SpeedoX = -0.5, SpeedoUp = 0.0;
};

// Where the faces and needles stand out from the dash's face, from Data/Fix/works.json's points (which are
// 4 mm out): the face 13 mm out, clear of the bezels' fronts (8 mm) and of the still needles the truck's
// model has (9.5 to 11.5 mm); the needle's middle 14.5 mm out, 1.5 mm proud of its face.
struct DashTuning
{
	DialTuning Default;
	std::map<std::string, DialTuning> Kinds;
	double FaceOut = 0.009, NeedleOut = 0.0105;
	double Ease = 5.0;               // the needles' swing: share of the way per second (Dead Iron's dt * 5)
	double PanelLit = 1.0;           // how bright the faces glow with the master switch on (the panel lamps)
	const DialTuning& For(const std::string& Kind) const;
	bool Read(const DeadIronSim::Json& J);
};
bool ReadDashFile(const std::string& Path, DashTuning& Out, std::string* Error = nullptr);

// One dial's scale: its name, what it counts in, the figures round it, its marks and coloured bands
// (shares of the scale, 0 at the needle's left stop .. 1 at its right).
struct Band
{
	double From = 0, To = 0;
	uint32_t Rgb = 0;   // 0xRRGGBB
};
struct DialScale
{
	EDial Id = Oil;
	std::string Name, Unit;
	std::vector<std::pair<double, std::string>> Figures;
	int Marks = 8;
	std::vector<Band> Bands;
};
std::vector<DialScale> Scales(const DialTuning& T);
// (V4) The upgrade gauges' scales: tilt (degrees she leans, her right side down to the right: 40 either
// way), oil temperature (deg C 40..160) and wading depth (m of water at her deepest wheel, 0..2); and (V3 M7b)
// the Surveyor III's brake air (lb/sq in 0..150, red under her low-air warning).
std::vector<DialScale> GaugeScales();

// What a dial reads as a share of its scale (0..1): oil bar 0..6, water deg C 40..120, volts 16..32,
// fuel 0..1, revs 0..RevMax, speed mph 0..SpeedMax.
double Share(EDial D, double Reading, const DialTuning& T);
// The needle at a share of its scale points this many radians anticlockwise from straight up, as the
// driver sees it: 120 degrees either side of the top (dials.ts).
inline double NeedleAngle(double Share) { return 2.1 - 4.2 * DeadIronSim::Clamp(Share, 0.0, 1.0); }
// A needle eased toward where it should read (it swings rather than jumps).
double Ease(double Now, double Want, double Dt, double Rate = 5.0);
// What the speedometer reads (mph): as a real one does off its cable from the transfer box, the back
// axle's turning (driven always), not the ground going by: spinning in mud it reads high, sliding on locked
// wheels it reads nothing, and backwards it reads the same. Spin per wheel (rad/s), Front per wheel (her
// front axle's, left out while a back one is there), the tyres' radius (m).
double SpeedoMph(const std::vector<double>& Spin, const std::vector<bool>& Front, double Radius);
constexpr double MphPerMs = 2.2369362920544;

// ---- the faces as one picture ----
// The five faces and a warning lamp's jewel, each a square Tile pixels across, three to a row, two rows
// (oil, water, volts / fuel, revs, jewel). RGBA, top row of pixels first; outside each round face clear.
struct Atlas
{
	int Tile = 256;
	int Width() const { return Tile * 3; }
	int Height() const { return Tile * 4; }
	std::vector<uint8_t> Rgba;
	// (Four rows: the five dials and the jewel, then the V4 gauges: Tilt, OilTemp and Wade are tiles 6..8,
	// then the V3 air gauge, tile 9, the speedometer, tile 10, and the speedometer's bezel, solid, tile 11.)
	// Where a tile is in the picture's 0..1 (u right, v down).
	void TileUv(int Index, double& U0, double& V0, double& U1, double& V1) const;
	uint32_t Pixel(int X, int Y) const;   // 0xRRGGBBAA
};
constexpr int JewelTile = 5, SpeedTile = 10, BezelTile = 11;
// A dial's tile in the picture (its own number but the speedometer's).
inline int TileOf(EDial D) { return D == Speed ? SpeedTile : int(D); }
void Paint(const DialTuning& T, Atlas& Out, int Tile = 256);
// A picture at half its size (each pixel the mean of four; for the texture's smaller mips). W and H even.
void HalfSize(const std::vector<uint8_t>& In, int W, int H, std::vector<uint8_t>& Out);

// ---- where they are on her dash ----
// One dial or lamp: its middle on the face, its radius, and the dash's directions (unit): Right (x),
// Up (along the dash's face, its twelve o'clock) and Out (towards the driver).
struct DashSpot
{
	V3 Middle;
	double Radius = 0.05;
	int Tile = 0;
};
struct DashLayout
{
	bool bHas = false;
	V3 Right{1, 0, 0}, Up{0, 1, 0}, Out{0, 0, 1};
	DashSpot Faces[DialCount];
	DashSpot Lamps[LampCount];
	V3 Pivot[DialCount];   // each needle's pivot (its face's middle, NeedleOut proud)
	double NeedleLength[DialCount] = {};
	double FaceDepth = 0.013;   // how far the faces stand out of the dash's own face (m)
};
// From a kind's entry in Data/Fix/works.json ("dash": oil, water, volts, fuel, rev, radius, revRadius, tilt).
bool LayoutFrom(const DeadIronSim::Json& WorksKind, const DashTuning& Tuning, const DialTuning& Kind, DashLayout& Out);
// The faces and lamps as quads (4 corners each, anticlockwise from the bottom left as the driver sees
// them, with their picture's u, v): what Dash/ hands its mesh.
struct Quad
{
	V3 P[4];
	double U[4], V[4];
	bool bLamp = false;
	bool bBezel = false;   // (the speedometer's bezel: a ring round its face and back into the dash)
	int Index = 0;   // the dial, or the lamp
};
// Then the speedometer's bezel (the trucks' models have a bezel for the other five, not for it): a lip
// round its face 2 mm proud of it and a drum back into the dash, each BezelSides quads, bBezel.
constexpr int BezelSides = 32;
std::vector<Quad> Quads(const DashLayout& L, const Atlas& A);
// The needle's tip at a share, in her design frame (tests and the cab check).
V3 NeedleTip(const DashLayout& L, EDial D, double Share);

// (V4) A gauge an upgrade bolts to her cab console (vehicle.json "gauges", made by the tool): which, its
// face's middle (design frame), radius, and its directions as the driver sees it.
struct GaugeSpot
{
	EDial Id = Tilt;
	V3 Middle;
	double Radius = 0.022;
	V3 Right{1, 0, 0}, Up{0, 1, 0}, Out{0, 0, 1};
};
// Turns a gauge's face to look along Out (design frame, towards the driver), its twelve o'clock as near
// straight up as that allows (a dash panel leaning back).
void FaceAlong(GaugeSpot& G, const V3& Out);
// "tilt", "oilTemp", "wade", "air" (else false).
bool GaugeOf(const std::string& Name, EDial& Out);
// Its face as a quad (the same corners and u, v as a dash's), its needle's pivot and length.
Quad GaugeQuad(const GaugeSpot& G, const Atlas& A, const DashTuning& T);
V3 GaugePivot(const GaugeSpot& G, const DashTuning& T);
inline double GaugeNeedleLength(const GaugeSpot& G) { return G.Radius * 0.86; }

// ---- the HUD's line ----
struct DriveIn
{
	int Gear = 0;          // -1 reverse, 0 neutral, 1.. forward
	int Range = 1;         // 1 high, 0 low
	bool bFourWD = false;  // her front axle engaged
	bool bDiffLock = false;
	bool bHandbrake = true;
	int Wheels = 4;        // her wheels (4 or 6); a tracked vehicle has 0
	bool bTracked = false;
	bool bHasRange = true; // a transfer box (all Dead Iron's trucks)
	int Mph = -1;          // the speedometer's reading, whole mph (none under 0)
};
// "R", "N", "1"..
std::string GearName(int Gear);
// How many of her wheels the engine drives, as a driver says it: "2WD", "4WD", "6WD" (the rear wheels
// always, her front pair with the front axle in: Sim/Vehicle/Truck.cpp's driveline); "TRACKS".
std::string DriveName(int Wheels, bool bFourWD, bool bTracked);
// The HUD's cells, left to right: what each says and whether it wants the driver's eye (amber).
struct Cell
{
	std::string Label;   // small, above: "SPEED", "GEAR", "RATIO", "DRIVE", "DIFF", "HANDBRAKE"
	std::string Value;   // big: "23 MPH", "2", "LOW", "6WD", "LOCKED", "ON"
	bool bWarn = false;
};
std::vector<Cell> Cells(const DriveIn& In);
} // namespace DeadIronDash
