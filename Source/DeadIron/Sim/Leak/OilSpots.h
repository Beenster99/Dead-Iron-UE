// Oil sprayed on a part (the penetrating oil can, Kit/DIOilSquirt; Docs/OilLeaks.md "Oil you spray"), plain
// C++17 with no Unreal types. Real oil on rusty steel reads by two things, not by its colour: it WETS the rust
// (the rust goes dark and its colour deepens, as wet earth does) and it SHINES (a thin film is mirror-smooth,
// so the lamps and the sky show in it). Both last different times: the gloss goes as the film soaks into the
// rust and thins (a few minutes), the darkening stays far longer (oiled rust stays dark for the best part of an
// hour).
//
// Each spot is a capsule in the part's own frame: its top where the jet met the part, its foot down the part
// (the oil runs by gravity on a steep face; on a flat top it only spreads). It grows with the oil put on it:
// area = millilitres x SpreadCm2PerMl, and on a steep face the extra runs down, up to MaxRunCm. A part keeps
// MaxSpots spots; a hit near one adds to it, else it starts a new one, replacing the driest.
#pragma once

#include <array>

namespace DeadIronLeak
{
struct OilSpot
{
	double Ax = 0, Ay = 0, Az = 0;   // where the jet met it (part frame, cm)
	double Bx = 0, By = 0, Bz = 0;   // the foot of its run (== A on a flat top)
	double Radius = 0;               // cm, half its width
	double Ml = 0;                   // oil put on it
	double Wet = 0;                  // 0..1 the film's gloss (1 fresh)
	double Dark = 0;                 // 0..1 the rust under it darkened (1 freshly soaked)
	bool Used() const { return Ml > 0; }
};

struct OilSpotTuning
{
	static constexpr int MaxSpots = 4;
	static constexpr double SpreadCm2PerMl = 18.0;   // penetrating oil on rusty steel: 1 ml wets ~18 cm2
	static constexpr double MaxRadiusCm = 9.0;
	static constexpr double MaxRunCm = 28.0;
	static constexpr double JoinCm = 4.0;            // a hit within the radius + this joins a spot
	static constexpr double WetHalfLifeS = 150.0;    // the gloss soaks away
	static constexpr double DarkHalfLifeS = 1500.0;  // the darkening fades far slower
	static constexpr double GoneBelow = 0.02;        // both under this, the spot is gone
};

// The look of oil on a surface, where a spot covers it fully: the same sums as Tools/oil/oil.hlsl's spots (keep
// the two alike; SimTest/Leak/oil_spot_test checks these against rust). Colour linear rgb, roughness, metalness.
struct OilWetLook
{
	double R, G, B, Rough, Metal;
};
inline OilWetLook WetLook(double R, double G, double B, double Rough, double Metal, double Wet, double Dark)
{
	// Darkened, its colour deepened (the rust's own, not a brown laid over it): wet rust is about a third as
	// bright and more saturated; then a faint amber of the oil itself.
	// (Only a rough, porous surface soaks it up and darkens: rust, blasted steel, primer. On gloss paint oil
	// lies on top, a sheen and hardly darker.)
	const double Pore = Rough <= 0.3 ? 0.0 : Rough >= 0.7 ? 1.0 : [](double X) { return X * X * (3.0 - 2.0 * X); }((Rough - 0.3) / 0.4);
	Dark *= 0.15 + 0.85 * Pore;
	const double L = 0.2126 * R + 0.7152 * G + 0.0722 * B;
	auto Deep = [L, Dark](double C) { const double S = L + (C - L) * (1.0 + 0.35 * Dark); return S > 0 ? S : 0.0; };
	const double K = 1.0 - 0.68 * Dark;
	OilWetLook O{};
	O.R = Deep(R) * K + 0.010 * Wet;
	O.G = Deep(G) * K + 0.005 * Wet;
	O.B = Deep(B) * K + 0.001 * Wet;
	// The film: glossy fresh (0.12: smoother still glitters off rust's fine relief, 16 Dec), satin as it soaks
	// in, never rougher than the surface was.
	const double Film = 0.12 + (0.40 - 0.12) * (1.0 - Wet);
	O.Rough = Rough < Film ? Rough : Rough + (Film - Rough) * (Dark > Wet ? Dark : Wet);
	// A dielectric film over bare metal: its reflections are the oil's, not the steel's.
	O.Metal = Metal * (1.0 - 0.6 * Wet);
	return O;
}

class OilSpotSet
{
public:
	// Oil lands at (x, y, z) on the part (its frame, cm), with the part's down (unit, its frame) and the face's
	// normal (unit, its frame), Ml millilitres of it.
	void Add(double X, double Y, double Z, double DownX, double DownY, double DownZ, double Nx, double Ny, double Nz, double Ml);
	// Time passes: the film soaks in. True while any spot is left.
	bool Step(double Dt);
	const std::array<OilSpot, OilSpotTuning::MaxSpots>& Spots() const { return S; }
	int Count() const;
	bool Any() const { return Count() > 0; }

private:
	std::array<OilSpot, OilSpotTuning::MaxSpots> S{};
	void Shape(OilSpot& P, double DownX, double DownY, double DownZ, double Nx, double Ny, double Nz) const;
};
} // namespace DeadIronLeak
