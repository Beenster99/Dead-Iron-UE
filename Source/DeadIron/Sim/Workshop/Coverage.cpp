#include "Workshop/Coverage.h"

#include <algorithm>
#include <cmath>

namespace DeadIronWorkshop
{
using namespace Spray;
using DeadIronSim::Clamp;

namespace CoverageDetail
{
double SmoothStep(double A, double B, double X)
{
	if (X < A) return 0.0;
	if (X >= B) return 1.0;
	const double T = (X - A) / (B - A);
	return T * T * (3.0 - 2.0 * T);
}
double Frac(double V) { return V - std::floor(V); }

// The ways out from a point tried to see if a spray could get to it (all 26 round a cube).
const std::vector<V3>& Ways()
{
	static std::vector<V3> W;
	if (W.empty())
		for (int X = -1; X <= 1; ++X)
			for (int Y = -1; Y <= 1; ++Y)
				for (int Z = -1; Z <= 1; ++Z)
					if (X || Y || Z) W.push_back(V3(X, Y, Z).Normalized());
	return W;
}
} // namespace CoverageDetail
using namespace CoverageDetail;

void SampleTriangles(const std::vector<V3>& Pos, const std::vector<uint32_t>& Idx, double Spacing, std::vector<V3>& OutP, std::vector<V3>* OutN)
{
	const double Area1 = Spacing * Spacing;
	constexpr double G = 1.32471795724474602596;
	const double A1 = 1.0 / G, A2 = 1.0 / (G * G);
	long long K = 0;
	double Carry = 0.0;
	for (size_t Tri = 0; Tri + 2 < Idx.size(); Tri += 3)
	{
		const uint32_t Ia = Idx[Tri], Ib = Idx[Tri + 1], Ic = Idx[Tri + 2];
		if (Ia >= Pos.size() || Ib >= Pos.size() || Ic >= Pos.size()) continue;
		const V3 A = Pos[Ia], B = Pos[Ib], C = Pos[Ic];
		const V3 Cross = (B - A).Cross(C - A);
		const double Area = Cross.Length() * 0.5;
		if (Area < 1e-6) continue;
		const V3 N = Cross * (1.0 / (Area * 2.0));
		Carry += Area / Area1;
		while (Carry >= 1.0)
		{
			Carry -= 1.0;
			double U = Frac(0.5 + A1 * double(K)), V = Frac(0.5 + A2 * double(K));
			++K;
			if (U + V > 1.0)
			{
				U = 1.0 - U;
				V = 1.0 - V;
			}
			OutP.push_back(A + (B - A) * U + (C - A) * V);
			if (OutN) OutN->push_back(N);
		}
	}
}

bool Coverage::Setup(const std::vector<V3>& InPoints, const std::vector<V3>& InNormals, const std::vector<V3>& Fine)
{
	Points.clear();
	Normals.clear();
	Source.clear();
	if (InPoints.empty() || InPoints.size() != InNormals.size()) return false;
	// Thinned evenly if there are too many (Torque Shed samples coarser instead; the caller does that
	// too, this is the backstop).
	const size_t Step = InPoints.size() > size_t(MaxPoints) ? (InPoints.size() + MaxPoints - 1) / MaxPoints : 1;
	for (size_t I = 0; I < InPoints.size(); I += Step)
	{
		Points.push_back(InPoints[I]);
		Normals.push_back(InNormals[I]);
		Source.push_back(int(I));
	}
	PointSpacing = Cell * std::sqrt(double(Step));
	// The mask round it: a big part gets bigger cubes, so it still fits.
	V3 Lo(1e30, 1e30, 1e30), Hi(-1e30, -1e30, -1e30);
	for (const V3& P : Points)
	{
		Lo = V3(std::fmin(Lo.x, P.x), std::fmin(Lo.y, P.y), std::fmin(Lo.z, P.z));
		Hi = V3(std::fmax(Hi.x, P.x), std::fmax(Hi.y, P.y), std::fmax(Hi.z, P.z));
	}
	const V3 Size0 = Hi - Lo;
	Vx = std::fmax(Voxel, std::fmax(Size0.x, std::fmax(Size0.y, Size0.z)) / double(MaxDim - 6));
	Lo = Lo - V3(Vx * 2, Vx * 2, Vx * 2);
	Hi = Hi + V3(Vx * 2, Vx * 2, Vx * 2);
	Origin = Lo;
	const V3 Size = Hi - Lo;
	Dims[0] = int(Clamp(std::ceil(Size.x / Vx), 2, MaxDim));
	Dims[1] = int(Clamp(std::ceil(Size.y / Vx), 2, MaxDim));
	Dims[2] = int(Clamp(std::ceil(Size.z / Vx), 2, MaxDim));
	const int Cubes = Dims[0] * Dims[1] * Dims[2];
	Coats.assign(size_t(Cubes) * 6, 0.0f);
	DryAmt.assign(size_t(Cubes), 0.0f);
	Landed.assign(size_t(Cubes), 0.0f);
	Grid = std::max(1, int(std::ceil(std::sqrt(double(Dims[2])))));
	AtlasW = Grid * Dims[0];
	AtlasH = ((Dims[2] + Grid - 1) / Grid) * Dims[1];
	BytesA.assign(size_t(AtlasW) * AtlasH * 4, 0);
	BytesB.assign(size_t(AtlasW) * AtlasH * 4, 0);
	for (size_t I = 3; I < BytesB.size(); I += 4) BytesB[I] = 255;
	DirtyLo = 0;
	DirtyHi = (Dims[2] + Grid - 1) / Grid - 1;
	// Which cubes the surface passes through.
	Occupied.assign(size_t(Cubes), 0);
	for (const V3& P : Fine.empty() ? Points : Fine)
		if (const int I = IndexOf(P); I >= 0) Occupied[size_t(I)] = 1;
	// Which of it a spray could get to, and which way each bit faces out: a thin sheet open both sides
	// is two points, one for each side; faces shut inside the part are left out.
	std::vector<V3> OutP, OutN;
	std::vector<int> OutS;
	for (size_t I = 0; I < Points.size(); ++I)
	{
		const V3 N = Normals[I].Normalized();
		if (N.LengthSq() < 0.5) continue;
		const bool bFront = OpenSide(Points[I], N);
		const bool bBack = OpenSide(Points[I], -N);
		if (bFront)
		{
			OutP.push_back(Points[I]);
			OutN.push_back(N);
			OutS.push_back(Source[I]);
		}
		if (bBack)
		{
			OutP.push_back(Points[I]);
			OutN.push_back(-N);
			OutS.push_back(Source[I]);
		}
	}
	Points = std::move(OutP);
	Normals = std::move(OutN);
	Source = std::move(OutS);
	if (Points.empty()) return false;
	Vox.resize(Points.size());
	for (size_t I = 0; I < Points.size(); ++I) Vox[I] = IndexOf(Points[I]);
	bHasLast = false;
	Speed = 0;
	Last = Stats();
	return true;
}

int Coverage::IndexOf(const V3& P) const
{
	const V3 V = (P - Origin) * (1.0 / Vx);
	const int X = int(std::floor(V.x)), Y = int(std::floor(V.y)), Z = int(std::floor(V.z));
	if (X < 0 || Y < 0 || Z < 0 || X >= Dims[0] || Y >= Dims[1] || Z >= Dims[2]) return -1;
	return X + Dims[0] * (Y + Dims[1] * Z);
}

bool Coverage::ClearWay(const V3& P, const V3& D) const
{
	const double StepCm = Vx * 0.6;
	const V3 Hi = Origin + V3(Dims[0] * Vx, Dims[1] * Vx, Dims[2] * Vx);
	for (double Along = Vx * 2.5; Along < WayOut; Along += StepCm)
	{
		const V3 Q = P + D * Along;
		if (Q.x < Origin.x || Q.y < Origin.y || Q.z < Origin.z || Q.x > Hi.x || Q.y > Hi.y || Q.z > Hi.z) return true;
		const int I = IndexOf(Q);
		if (I >= 0 && Occupied[size_t(I)]) return false;
	}
	return true;
}

bool Coverage::OpenSide(const V3& P, const V3& N) const
{
	int WorldTries = 0;
	auto Try = [&](const V3& D) -> int
	{
		if (!ClearWay(P, D)) return 0;
		if (!WorldClear) return 1;
		if (WorldClear(P, D)) return 1;
		return ++WorldTries >= 3 ? -1 : 0;
	};
	const int R = Try(N);
	if (R) return R > 0;
	for (const V3& W : Ways())
		if (W.Dot(N) >= 0.45)
		{
			const int Q = Try(W);
			if (Q) return Q > 0;
		}
	return false;
}

Fan Coverage::FanAt(double Dist) const
{
	const double SNear = SweetNear(), SFar = SweetFar();
	const double Span = DrySpan * T.FarScale, Out = OutPast * T.FarScale;
	const double D = std::fmax(Dist, 5.0);
	const double Ref = DRef * T.FarScale;
	Fan F;
	F.Radius = T.Radius * Clamp(D / Ref, 0.6, 1.8);
	F.Flow = T.Rate * Flow * Clamp(Ref / D * (1.0 + 3.0 * std::fmax(0.0, SNear - D) / SNear), 0.3, 4.0);
	F.Dry = SmoothStep(SFar, SFar + Span, D);
	F.Flow *= 1.0 - SmoothStep(SFar + Span * 0.6, SFar + Out, D);
	F.Zone = D < SNear ? EZone::Close : (D > SFar + Out ? EZone::Out : (D > SFar ? EZone::Far : EZone::Good));
	if (T.bEven)
	{
		// The same cut at any distance it reaches: the fan's size still follows the distance, its flow
		// doesn't, nothing lands dry, and it stops at the edge of its reach.
		F.Flow = T.Rate * Flow * (1.0 - SmoothStep(SFar + Out * 0.8, SFar + Out, D));
		F.Dry = 0.0;
		F.Zone = D > SFar + Out ? EZone::Out : EZone::Good;
	}
	return F;
}

bool Coverage::SurfaceHit(const V3& Eye, const V3& Dir, double Width, V3& OutAt, V3& OutNormal, double& OutT) const
{
	const V3 D = Dir.Normalized();
	double Best = 1e300;
	int Bi = -1;
	for (size_t I = 0; I < Points.size(); ++I)
	{
		const V3 V = Points[I] - Eye;
		const double Tt = V.Dot(D);
		if (Tt <= 0.0 || Tt >= Best) continue;
		if ((V - D * Tt).LengthSq() < Width * Width)
		{
			Best = Tt;
			Bi = int(I);
		}
	}
	if (Bi < 0) return false;
	V3 N = Normals[size_t(Bi)];
	if (N.Dot(D) > 0.0) N = -N;
	OutAt = Eye + D * Best;
	OutNormal = N;
	OutT = Best;
	return true;
}

int Coverage::Step(double Dt, const V3& Eye, const V3& Dir, bool bHit, const V3& At, bool bFiring)
{
	if (!bHit || Points.empty())
	{
		bHasLast = false;
		Speed = 0;
		Zone = EZone::Out;
		return 0;
	}
	const double Dist = (At - Eye).Length();
	const Fan F = FanAt(Dist);
	if (bHasLast && Dt > 0.0)
	{
		const double Moved = (At - LastAt).Length();
		if (Moved < 40.0) Speed = DeadIronSim::Lerp(Speed, Moved / Dt, Clamp(Dt * 6.0, 0.0, 1.0));
	}
	LastAt = At;
	bHasLast = true;
	Zone = F.Zone;
	Pace = Speed < Slow ? EPace::Slow : (Speed > Fast ? EPace::Fast : EPace::Good);
	if (!bFiring) return 0;
	const int N = Paint(At, Dir.Normalized(), F.Radius, Dt * F.Flow, F.Dry);
	Last = Measure();
	return N;
}

int Coverage::Paint(const V3& At, const V3& A, double Reach, double Amount, double Dryness)
{
	if (Amount <= 0.0 || Reach <= 0.0) return 0;
	float Take[6] = {0, 0, 0, 0, 0, 0};
	const double Comp[3] = {A.x, A.y, A.z};
	for (int Axis = 0; Axis < 3; ++Axis)
	{
		const double F = -Comp[Axis];
		Take[Axis * 2 + (F > 0.0 ? 0 : 1)] = float(Clamp((std::fabs(F) - Skim) / (FaceOn - Skim), 0.0, 1.0));
	}
	const double Span = Reach + 12.0;
	auto Cl = [](int V, int HiV) { return std::min(std::max(V, 0), HiV - 1); };
	const V3 Lo = (At - V3(Span, Span, Span) - Origin) * (1.0 / Vx), Hi = (At + V3(Span, Span, Span) - Origin) * (1.0 / Vx);
	const int X0 = Cl(int(std::floor(Lo.x)), Dims[0]), X1 = Cl(int(std::floor(Hi.x)), Dims[0]);
	const int Y0 = Cl(int(std::floor(Lo.y)), Dims[1]), Y1 = Cl(int(std::floor(Hi.y)), Dims[1]);
	const int Z0 = Cl(int(std::floor(Lo.z)), Dims[2]), Z1 = Cl(int(std::floor(Hi.z)), Dims[2]);
	// Outside the mask altogether: nothing.
	if (Hi.x < 0 || Hi.y < 0 || Hi.z < 0 || Lo.x >= Dims[0] || Lo.y >= Dims[1] || Lo.z >= Dims[2]) return 0;
	int N = 0;
	for (int Z = Z0; Z <= Z1; ++Z)
	{
		bool bSlice = false;
		for (int Y = Y0; Y <= Y1; ++Y)
			for (int X = X0; X <= X1; ++X)
			{
				const V3 P = Origin + V3(X + 0.5, Y + 0.5, Z + 0.5) * Vx;
				const V3 V = P - At;
				const double Depth = V.Dot(A);
				if (Depth < -5.0 || Depth > 11.0) continue;
				const double D = (V - A * Depth).Length();
				if (D >= Reach) continue;
				const int I = X + Dims[0] * (Y + Dims[1] * Z);
				const float Add = float(Amount * (1.0 - T.Falloff * D / Reach));
				for (int K = 0; K < 6; ++K)
					if (Take[K] > 0.0f) Coats[size_t(I) * 6 + K] += Add * Take[K];
				Landed[size_t(I)] += Add;
				DryAmt[size_t(I)] += Add * float(Dryness);
				Store(I);
				++N;
				bSlice = true;
			}
		if (bSlice)
		{
			DirtyLo = std::min(DirtyLo, Z / Grid);
			DirtyHi = std::max(DirtyHi, Z / Grid);
		}
	}
	return N;
}

void Coverage::Store(int I)
{
	const int X = I % Dims[0], Y = (I / Dims[0]) % Dims[1], Z = I / (Dims[0] * Dims[1]);
	const int Tx = (Z % Grid) * Dims[0] + X, Ty = (Z / Grid) * Dims[1] + Y;
	const size_t At = (size_t(Ty) * AtlasW + Tx) * 4;
	auto Byte = [](float C) { return uint8_t(std::min(255, std::max(0, int(std::lround(C / CoatMax * 255.0f))))); };
	const float* C = &Coats[size_t(I) * 6];
	BytesA[At + 0] = Byte(C[2]);
	BytesA[At + 1] = Byte(C[1]);
	BytesA[At + 2] = Byte(C[0]);
	BytesA[At + 3] = Byte(C[3]);
	BytesB[At + 0] = uint8_t(std::min(255, std::max(0, int(std::lround(DryOf(I) * 255.0f)))));
	BytesB[At + 1] = Byte(C[5]);
	BytesB[At + 2] = Byte(C[4]);
	BytesB[At + 3] = 255;
}

float Coverage::CoatsFacing(int I, const V3& N) const
{
	if (I < 0) return 0.0f;
	const float* C = &Coats[size_t(I) * 6];
	return float(N.x * N.x * C[N.x > 0.0 ? 0 : 1] + N.y * N.y * C[N.y > 0.0 ? 2 : 3] + N.z * N.z * C[N.z > 0.0 ? 4 : 5]);
}

float Coverage::DryOf(int I) const
{
	return I >= 0 && Landed[size_t(I)] > 0.0f ? DryAmt[size_t(I)] / Landed[size_t(I)] : 0.0f;
}

Stats Coverage::Measure() const
{
	Stats S;
	if (Points.empty() || Coats.empty()) return S;
	int Covered = 0, Thin = 0, Run = 0, DryN = 0, Good = 0, Touched = 0;
	double Total = 0;
	for (size_t I = 0; I < Points.size(); ++I)
	{
		const float C = CoatsFacing(Vox[I], Normals[I]);
		const float D = C > 0.0f ? DryOf(Vox[I]) : 0.0f;
		Total += C;
		if (C > 0.05f) ++Touched;
		if (C >= Full)
		{
			++Covered;
			if (C < T.RunLevel && D < 0.5f) ++Good;
			if (D >= 0.5f) ++DryN;
		}
		else if (C > 0.05f)
			++Thin;
		if (C >= T.RunLevel) ++Run;
	}
	const float N = float(std::max<size_t>(Points.size(), 1));
	S.Covered = Covered / N;
	S.Thin = Thin / N;
	S.Runs = Run / N;
	S.Dry = DryN / N;
	S.Even = Touched > 0 ? float(Good) / Touched : 1.0f;
	S.Seen = int(Points.size());
	S.Coats = float(Total / N);
	return S;
}

float Coverage::Quality(const Stats& S)
{
	return std::min(1.0f, std::max(0.0f, S.Covered * (1.0f - S.Runs * 0.6f - S.Dry * 0.35f)));
}
} // namespace DeadIronWorkshop
