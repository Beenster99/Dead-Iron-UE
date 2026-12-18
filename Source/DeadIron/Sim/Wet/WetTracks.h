// WET TYRE TRACKS: the dark prints a wet tyre leaves on the far bank of a ford or out of a puddle,
// fading as the tyre dries along the ground and as the prints dry in the air. Plain C++17 (Docs/Wet.md).
//
// Only a look, so each machine keeps its own from the wheels it draws (no network). A square grid of
// `Size` x `Size` cells of `Cell` m round the viewer, addressed the way the rut picture is (cell (i, j)
// is texel (i mod Size, j mod Size), so it never shifts; cells coming into the window are wiped).
// Each cell keeps how dark the print was when laid (Amount) and the game clock when it was laid
// (Laid, hours, 0..24): the material fades it by the clock itself (WetFade), so nothing is ticked over
// the whole grid; the CPU only writes where a wet tyre goes.
//
// FTyreWet: a tyre's own wetness. Soaked by water over its contact patch (a ford or a puddle); then
// each metre it rolls on dry ground leaves some on the ground and keeps less.
#pragma once

#include <cstdint>
#include <vector>

#include "Ground/WornGround.h"

namespace DeadIronSim
{
struct FWetTracksConfig
{
	double Cell = 0.25;        // m
	int Size = 1024;           // cells a side (256 m: tread marks as far as the ruts are drawn)
	double TyreDryM = 30.0;    // m a tyre rolls on dry ground before its prints are a third as dark
	double Print = 0.85;       // a soaked tyre's print, 0..1
	double Least = 0.03;       // fainter than this is not laid
	double SoakDepth = 0.02;   // m of water over the patch that soaks a tyre
	double FadeHours = 0.4;    // game hours a print takes to fade to a third in ordinary weather
};
const FWetTracksConfig& WetTracksConfig();

struct FTyreWet
{
	double Wet = 0;
	bool bHas = false;
	double X = 0, Z = 0;   // where it last printed (m)
};

// The fade of a print laid Age game hours ago at drying rate DryRate (the material's own sum).
double WetFade(double Age, double DryRate, const FWetTracksConfig& C = WetTracksConfig());
// Game hours between two clock readings (0..24, laid then now), the clock wrapping at midnight.
double ClockAge(double Laid, double Now);

class FWetTracks
{
public:
	explicit FWetTracks(const FWetTracksConfig& C = WetTracksConfig());

	const FWetTracksConfig& Config() const { return Cfg; }
	int Size() const { return Cfg.Size; }

	// Moves the window to centre on the viewer (m). Cells that came into it are wiped and marked dirty.
	void Follow(double X, double Z);
	// The window's first cell (map index) in each direction.
	int OriginI() const { return Oi; }
	int OriginJ() const { return Oj; }

	// A tyre at (X, Z), Width m wide, WaterDepth m of water over it now, at game clock Now (hours 0..24).
	// Prints the ground from where it last was to here if it is wet and on dry ground.
	void Roll(FTyreWet& T, double X, double Z, double Width, double WaterDepth, double Now, double DryRate);

	// Lays a print of Amount over the cells within Half m of (X, Z), keeping what is darker.
	void Lay(double X, double Z, double Half, double Amount, double Now, double DryRate);

	// What is at map cell (I, J) now (0 outside the window).
	double At(int I, int J, double Now, double DryRate) const;

	// Texels changed since the last Take, as one bounding box in texture space (wrapped boxes are
	// whole rows/columns). False if none.
	bool TakeDirty(int& X0, int& Y0, int& X1, int& Y1);

	// The raw texel (Amount, Laid) for the upload.
	float AmountAt(int Tx, int Ty) const { return Amount[Ty * Cfg.Size + Tx]; }
	float LaidAt(int Tx, int Ty) const { return Laid[Ty * Cfg.Size + Tx]; }
	// Tread marks (Docs/Ground.md "Worn ways"): up to two tyre prints a texel, as codes (PrintCode), the top
	// (latest) in slot 0; 0 for none. A live tyre (laid by every tyre in contact, wet or dry, drawn where the rut
	// is pressed) covers the whole texel; the ways' old prints (WornGround.h PrintsAt, laid in every cell as it
	// comes into the window) carry their own edges, so two crossing tracks both show.
	float PrintAt(int Tx, int Ty, int Slot) const { return Prints[2 * (size_t(Ty) * Cfg.Size + Tx) + size_t(Slot)]; }
	// A live tyre at (X, Z) heading (Hx, Hz), its tread TreadHalf m either side of its middle: its print laid over
	// every cell within Half m, each with the tyre's own line and width (LivePattern), so the ground draws its lugs
	// only under the tyre. (18 Dec: a live print used to fill whole 25 cm cells, so its lugs were cut into the rut's
	// walls and the mud pushed up beside it, past the tyre's sides: fins of mud standing up round the wheels.)
	void Head(double X, double Z, double Half, double TreadHalf, double Hx, double Hz);
	// The pattern a live tyre's print carries (blocks, drawn only where the rut is pressed; WornGround.h's six
	// patterns are the ways' old prints). A code with Half 0 is a live print from before 0.20.2: the whole texel.
	static constexpr int LivePattern = 7;
	// The ways' old prints. Null for none. Not owned.
	void SetWorn(const IWornGround* InWorn);

	// A print's code, exact in a 32-bit float (the ground's material decodes it, Tools/ue_build_ground.py
	// RUT_COMMON): 1 + ((((Dir * 8 + Pattern) * 64 + Off) * 64 + Half) * 4 + Deep), Dir the heading in 5 degree
	// steps (0..71, from +x towards +z), Off the print's middle from the texel's middle along the heading's left
	// in 2 cm steps (+31), Half its half width in cm (0: an old live tyre's, the whole texel), Deep 0..3.
	static float PrintCode(double Hx, double Hz, double OffM, double HalfM, int Pattern, int Deep);
	struct FPrintBits
	{
		int Dir = 0, Pattern = 0, Off = 31, Half = 0, Deep = 0;
	};
	static bool DecodePrint(float Code, FPrintBits& Out);
	// Whether a print is a live tyre's (LivePattern, or an old whole-texel code).
	static bool IsLive(const FPrintBits& B) { return B.Half == 0 || B.Pattern == LivePattern; }

private:
	bool Inside(int I, int J) const { return I >= Oi && I < Oi + Cfg.Size && J >= Oj && J < Oj + Cfg.Size; }
	int Tex(int I) const { const int M = I % Cfg.Size; return M < 0 ? M + Cfg.Size : M; }
	void Wipe(int I0, int J0, int I1, int J1);
	void Dirty(int Tx, int Ty);
	void Fill(int I, int J, size_t K);
	const IWornGround* Worn = nullptr;

	FWetTracksConfig Cfg;
	int Oi = 0, Oj = 0;
	bool bPlaced = false;
	std::vector<float> Amount, Laid, Prints;
	int Dx0 = 1, Dy0 = 1, Dx1 = 0, Dy1 = 0;
};
} // namespace DeadIronSim
