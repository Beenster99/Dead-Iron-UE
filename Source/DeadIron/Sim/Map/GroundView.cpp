#include "Map/GroundView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Map/EstateGround.h"

namespace DeadIronSim
{
void FGroundViewCamera::Ray(int Px, int Py, double Out[3]) const
{
	const double X = (2.0 * (Px + 0.5) / W - 1.0) * TanHalfFov;
	const double Y = (1.0 - 2.0 * (Py + 0.5) / H) * TanHalfFov * double(H) / double(W);
	for (int K = 0; K < 3; ++K) Out[K] = F[K] + R[K] * X + U[K] * Y;
}

double GroundRayHit(const FEstateGround& G, const double O[3], const double D[3], double MaxM)
{
	auto Above = [&](double S, bool& bOff) {
		const double X = O[0] + D[0] * S, Y = O[1] + D[1] * S, Z = O[2] + D[2] * S;
		const double H = G.Height(X, Z);
		bOff = H <= FEstateGround::NoGround + 1.0;
		return Y - H;
	};
	bool bOff = false;
	double Prev = 0.0;
	if (Above(0.0, bOff) < 0 || bOff) return -1.0;   // (off the field, or under the ground already)
	double S = 0.0;
	while (S < MaxM)
	{
		// 1 m steps near, then 0.4% of the distance (finer than the 2 m grid's own bumps within 500 m).
		S = std::min(MaxM, S + std::max(1.0, S * 0.004));
		const double A = Above(S, bOff);
		if (bOff) return -1.0;
		if (A <= 0.0)
		{
			double Lo = Prev, Hi = S;
			for (int K = 0; K < 20; ++K)
			{
				const double Mid = 0.5 * (Lo + Hi);
				bool bO = false;
				(Above(Mid, bO) > 0.0 ? Lo : Hi) = Mid;
			}
			return 0.5 * (Lo + Hi);
		}
		// Rising away from every hill (higher than the field's top and climbing): it never comes down.
		if (D[1] > 0 && O[1] + D[1] * S > 1500.0) return -1.0;
		Prev = S;
	}
	return -1.0;
}

FGroundViewResult JudgeGroundView(const FEstateGround& G, const FGroundViewCamera& Cam, const float* DepthM, const float* Rgb,
	int Stride, double WetScale, std::vector<uint8_t>* HoleMask)
{
	FGroundViewResult Out;
	if (HoleMask) HoleMask->assign(size_t(Cam.W) * Cam.H, 0);
	Stride = std::max(1, Stride);
	const double Wet = WetScale > 0.2 ? WetScale : 1.0;
	double Sum[3] = {0, 0, 0};
	double HoleSum[2] = {0, 0};
	for (int Py = Stride / 2; Py < Cam.H; Py += Stride)
		for (int Px = Stride / 2; Px < Cam.W; Px += Stride)
		{
			++Out.Rays;
			double Ray[3];
			Cam.Ray(Px, Py, Ray);
			const double Len = std::sqrt(Ray[0] * Ray[0] + Ray[1] * Ray[1] + Ray[2] * Ray[2]);
			const double D[3] = {Ray[0] / Len, Ray[1] / Len, Ray[2] / Len};
			const double Want = GroundRayHit(G, Cam.O, D);
			if (Want < 0) continue;
			++Out.Valid;
			const size_t P = size_t(Py) * Cam.W + Px;
			const double Depth = DepthM[P];
			const double Seen = (std::isfinite(Depth) && Depth < 1e5) ? Depth * Len : 1e9;
			if (Seen > std::max(Want * 1.5, Want + 300.0))
			{
				++Out.Holes;
				HoleSum[0] += Cam.O[0] + D[0] * Want;
				HoleSum[1] += Cam.O[2] + D[2] * Want;
				Out.HoleNear = Out.Holes == 1 ? Want : std::min(Out.HoleNear, Want);
				if (HoleMask) (*HoleMask)[P] = 1;
				continue;
			}
			if (!Rgb || std::abs(Seen - Want) > Want * 0.04 + 3.0) continue;   // (in front of the ground, or a crest's edge)
			++Out.Ground;
			double C[3];
			for (int K = 0; K < 3; ++K)
			{
				C[K] = std::max(0.0, double(Rgb[P * 3 + K])) / Wet;
				Sum[K] += C[K];
			}
			if (0.2126 * C[0] + 0.7152 * C[1] + 0.0722 * C[2] < GroundView::DarkLum) ++Out.Dark;
		}
	if (Out.Holes > 0)
		for (int K = 0; K < 2; ++K) Out.HoleAt[K] = HoleSum[K] / Out.Holes;
	if (Out.Ground > 0)
		for (int K = 0; K < 3; ++K) Out.Mean[K] = Sum[K] / Out.Ground;
	return Out;
}

std::string FGroundViewResult::Verdict(bool bColour) const
{
	char B[256];
	if (Valid < GroundView::MinValid)
	{
		std::snprintf(B, sizeof B, "only %d of %d pixels look at the ground (the view is wrong)", Valid, Rays);
		return B;
	}
	if (Holes > Valid * GroundView::MaxHoleShare)
	{
		std::snprintf(B, sizeof B, "%d of %d pixels see through the ground (holes: %.2f%%, at most %.1f%%), round sim (%.0f, %.0f), the nearest %.0f m off",
			Holes, Valid, 100.0 * Holes / Valid, 100.0 * GroundView::MaxHoleShare, HoleAt[0], HoleAt[1], HoleNear);
		return B;
	}
	if (!bColour) return std::string();
	if (Ground < Valid / 4)
	{
		std::snprintf(B, sizeof B, "only %d of %d ground pixels drawn where the ground is", Ground, Valid);
		return B;
	}
	const double L = Lum();
	if (L < GroundView::MinLum || L > GroundView::MaxLum)
	{
		std::snprintf(B, sizeof B, "the ground is %.1f%% bright (%.3f %.3f %.3f): a real ground is %.0f%% to %.0f%%", 100.0 * L, Mean[0],
			Mean[1], Mean[2], 100.0 * GroundView::MinLum, 100.0 * GroundView::MaxLum);
		return B;
	}
	if (Dark > Ground * GroundView::MaxDarkShare)
	{
		std::snprintf(B, sizeof B, "%d of %d ground pixels near black (%.0f%%, at most %.0f%%)", Dark, Ground, 100.0 * Dark / Ground,
			100.0 * GroundView::MaxDarkShare);
		return B;
	}
	if (Mean[0] > Mean[1] * GroundView::MaxRedOverGreen)
	{
		std::snprintf(B, sizeof B, "the ground is orange (red %.2f x green, at most %.2f)", Mean[0] / std::max(Mean[1], 1e-6),
			GroundView::MaxRedOverGreen);
		return B;
	}
	return std::string();
}
} // namespace DeadIronSim
