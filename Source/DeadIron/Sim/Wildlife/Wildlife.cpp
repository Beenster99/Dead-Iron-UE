#include "Wildlife/Wildlife.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr double CellM = 500.0;

// The ground types (Docs/GroundTypes.md, Tools/map/ground_types.py).
enum : int { TMade = 0, TPasture, TTussock, THeather, TBog, TBracken, TBoulder, TCrag, TBurn, TPlantation, TClearfell, TBroadleaf,
	TShore, TWater, TRide, TPath, TRockyPath };

uint32_t Next(uint32_t& S)
{
	// mulberry32, as Dead Iron's own (Weather/EstateWeather.h)
	uint32_t T = (S += 0x6D2B79F5u);
	T = (T ^ (T >> 15)) * (T | 1u);
	T ^= T + (T ^ (T >> 7)) * (T | 61u);
	return T ^ (T >> 14);
}
double U(uint32_t& S, double A = 0.0, double B = 1.0) { return A + (B - A) * (Next(S) / 4294967296.0); }
double Clamp01(double X) { return X < 0 ? 0 : X > 1 ? 1 : X; }
double Smooth(double E0, double E1, double X)
{
	const double T = Clamp01((X - E0) / (E1 - E0));
	return T * T * (3 - 2 * T);
}
double Wrap(double A)
{
	while (A > Pi) A -= 2 * Pi;
	while (A < -Pi) A += 2 * Pi;
	return A;
}

const FWildKindRules Rules[size_t(EWild::Count)] = {
	// FadeNear, FadeFull, Far, Wake (m)
	{45, 65, 1100, 1300},    // sheep
	{90, 130, 2200, 2500},   // red deer
	{50, 70, 900, 1000},     // roe deer
	{15, 22, 600, 700},      // grouse: seen only as they whirr away
	{35, 50, 2000, 2500},    // buzzard
	{35, 50, 1200, 1500},    // kestrel
	{60, 90, 3500, 4000},    // golden eagle
	{30, 45, 900, 1000},     // hooded crow
	{30, 45, 1000, 1100},    // rook
	{30, 45, 1200, 1400},    // gull
	{30, 45, 900, 1000},     // carrion crow (England, Wales and the south and east of Scotland: make_wildlife.py)
};
const FWildKindRules GeeseRules = {50, 80, 3000, 3000};

const char* KindNames[size_t(EWild::Count)] = {"sheep", "red_deer", "roe_deer", "grouse", "buzzard", "kestrel", "golden_eagle",
	"hooded_crow", "rook", "gull", "carrion_crow"};
const char* ModelNames[size_t(EWildModel::Count)] = {"ewe", "lamb", "hind", "stag", "roe", "roe_buck", "buzzard", "kestrel",
	"golden_eagle", "hooded_crow", "rook", "gull", "goose", "red_grouse", "carrion_crow"};
const char* BeastPoses[size_t(EBeastPose::Count)] = {"stand", "graze", "alert", "lie", "walk0", "walk1", "walk2", "walk3", "run0",
	"run1", "run2", "run3"};
const char* BirdPoses[size_t(EBirdPose::Count)] = {"flap0", "flap1", "flap2", "flap3", "glide", "closed", "perch"};

// Day length and the sun's times at about 55.5 N (the estate; near enough for any UK map), local clock.
void SunTimes(int Doy, double& Rise, double& Set)
{
	const double Len = 12.0 + 5.1 * std::sin(2 * Pi * (Doy - 80) / 365.0);
	const double Noon = (Doy >= 88 && Doy <= 300) ? 13.2 : 12.2;   // (British Summer Time, near enough)
	Rise = Noon - Len / 2;
	Set = Noon + Len / 2;
}
// 1 within an hour of sunrise or sunset, falling to 0 three hours off.
double Twilight(const FWildWorld& W)
{
	double R, S;
	SunTimes(W.DayOfYear, R, S);
	const double D = std::min(std::fabs(W.Hour - R), std::fabs(W.Hour - S));
	return 1.0 - Smooth(1.0, 3.0, D);
}

bool Allowed(EWild K, int T)
{
	if (T == TWater || T == TMade) return false;
	switch (K)
	{
	case EWild::Sheep: return T != TPlantation && T != TBroadleaf && T != TCrag;
	case EWild::RedDeer: return T != TCrag;
	default: return true;
	}
}

struct FNearest
{
	double D = 1e9, Dx = 0, Dz = 0;   // distance, and the unit way from the person to the animal
	double Speed = 0;
};
FNearest NearestPerson(const std::vector<FWildObserver>& People, double X, double Z)
{
	FNearest N;
	for (const FWildObserver& P : People)
	{
		const double Dx = X - P.X, Dz = Z - P.Z, D = std::hypot(Dx, Dz);
		if (D < N.D)
		{
			N.D = D;
			N.Dx = D > 1e-6 ? Dx / D : 1.0;
			N.Dz = D > 1e-6 ? Dz / D : 0.0;
			N.Speed = P.Speed;
		}
	}
	return N;
}

double GroundY(const FWildWorld& W, double X, double Z) { return W.Height ? W.Height(X, Z) : 0.0; }
int TypeAt(const FWildWorld& W, double X, double Z) { return W.Type ? W.Type(X, Z) : -1; }

// Turns toward Want at Rate rad/s and moves at Speed (eased toward WantSpeed), round anything it can't stand on.
void Walk(FWildlife::FAnimal& A, EWild K, double Want, double WantSpeed, double Accel, double Rate, double Dt, const FWildWorld& W)
{
	const double Turn = std::clamp(Wrap(Want - A.Heading), -Rate * Dt, Rate * Dt);
	A.Heading = Wrap(A.Heading + Turn);
	A.Speed += std::clamp(WantSpeed - A.Speed, -Accel * Dt * 2.0, Accel * Dt);
	if (A.Speed < 0.02) return;
	const double Step = A.Speed * Dt;
	static const double Tries[] = {0.0, 0.6, -0.6, 1.2, -1.2, 1.9, -1.9};
	for (double T : Tries)
	{
		const double H = A.Heading + T;
		const double Lx = A.X + std::cos(H) * 3.0, Lz = A.Z + std::sin(H) * 3.0;
		if (!Allowed(K, TypeAt(W, Lx, Lz))) continue;
		A.Heading = Wrap(A.Heading + T * std::min(1.0, Dt * 4.0));
		A.X += std::cos(H) * Step;
		A.Z += std::sin(H) * Step;
		A.Y = GroundY(W, A.X, A.Z);
		return;
	}
	A.Speed = 0;   // (hemmed in: it stands)
}

// The beast's pose from its speed: a still pose, the walk's four frames, or the run's.
void GaitPose(FWildlife::FAnimal& A, double Dt, double WalkStride, double RunStride, double RunFrom, EBeastPose Still)
{
	if (A.Speed < 0.15)
	{
		A.Pose = uint8_t(Still);
		return;
	}
	const bool bRun = A.Speed >= RunFrom;
	A.Phase = std::fmod(A.Phase + Dt * A.Speed / (bRun ? RunStride : WalkStride), 1.0);
	const int F = int(A.Phase * 4.0) & 3;
	A.Pose = uint8_t(int(bRun ? EBeastPose::Run0 : EBeastPose::Walk0) + F);
}

// A bird's wingbeat: Hz beats a second, the four flap frames.
void Flap(FWildlife::FAnimal& A, double Dt, double Hz)
{
	A.Phase = std::fmod(A.Phase + Dt * Hz, 1.0);
	A.Pose = uint8_t(int(EBirdPose::Flap0) + (int(A.Phase * 4.0) & 3));
}

// Where a roe would go to cover: the way to the nearest wood within 70 m (or none: nan).
double WayToCover(const FWildWorld& W, double X, double Z)
{
	for (double R : {20.0, 40.0, 70.0})
		for (int K = 0; K < 12; ++K)
		{
			const double H = K * Pi / 6.0;
			const int T = TypeAt(W, X + std::cos(H) * R, Z + std::sin(H) * R);
			if (T == TPlantation || T == TBroadleaf) return H;
		}
	return std::nan("");
}
} // namespace

const char* WildKindName(EWild K) { return K < EWild::Count ? KindNames[size_t(K)] : ""; }
EWild WildKindByName(const std::string& Name)
{
	for (size_t I = 0; I < size_t(EWild::Count); ++I)
		if (Name == KindNames[I]) return EWild(I);
	return EWild::Count;
}
const char* WildModelName(EWildModel M) { return M < EWildModel::Count ? ModelNames[size_t(M)] : ""; }
bool WildModelIsBird(EWildModel M) { return M >= EWildModel::Buzzard && M < EWildModel::Count; }
int WildModelVariants(EWildModel M)
{
	switch (M)
	{
	case EWildModel::Ewe: return 3;
	case EWildModel::Lamb: case EWildModel::Hind: case EWildModel::Stag: case EWildModel::Roe: return 2;
	default: return 1;
	}
}
const char* BeastPoseName(EBeastPose P) { return P < EBeastPose::Count ? BeastPoses[size_t(P)] : ""; }
const char* BirdPoseName(EBirdPose P) { return P < EBirdPose::Count ? BirdPoses[size_t(P)] : ""; }
const FWildKindRules& WildRules(EWild K) { return Rules[size_t(K) < size_t(EWild::Count) ? size_t(K) : 0]; }

void FWildlife::Reset()
{
	Groups_.clear();
	Skeins_.clear();
	Midges_.clear();
	Awake_.clear();
	Draw_.clear();
	Cells.clear();
	CellsX = CellsZ = 0;
	SkeinT0_.clear();
	SkeinDir_.clear();
	LastWake = -1e9;
	LastHour_ = -1.0;
}

bool FWildlife::Load(const std::string& Path, std::string* Error)
{
	Reset();
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Read(J, Error);
}

bool FWildlife::Read(const Json& J, std::string* Error)
{
	Reset();
	if (!J.IsObject())
	{
		if (Error) *Error = "wildlife: not an object";
		return false;
	}
	if (const Json* Gs = J.Get("groups"))
		for (const Json& Q : Gs->A)
		{
			FWildGroup G;
			G.Kind = WildKindByName(Q.Str("kind"));
			if (G.Kind == EWild::Count) continue;   // (a kind this game doesn't know: a newer pack)
			G.X = Q.Num("x");
			G.Z = Q.Num("z");
			G.R = std::max(5.0, Q.Num("r", 80));
			G.N = std::clamp(int(Q.Num("n", 1)), 1, 200);
			G.Seed = uint32_t(Q.Num("seed", double(Groups_.size() + 1)));
			Groups_.push_back(G);
		}
	if (const Json* Ms = J.Get("midges"))
		for (const Json& Q : Ms->A)
			Midges_.emplace_back(Q.At(0), Q.At(1));
	if (const Json* Ss = J.Get("geese"))
		for (const Json& Q : Ss->A)
		{
			FWildSkein S;
			S.X = Q.Num("x");
			S.Z = Q.Num("z");
			S.TX = Q.Num("tx");
			S.TZ = Q.Num("tz");
			S.N = std::clamp(int(Q.Num("n", 40)), 5, 150);
			Skeins_.push_back(S);
		}
	SkeinT0_.assign(Skeins_.size(), -1.0);
	SkeinDir_.assign(Skeins_.size(), 0);
	// The cells.
	double X0 = 1e18, Z0 = 1e18, X1 = -1e18, Z1 = -1e18;
	for (const FWildGroup& G : Groups_)
	{
		X0 = std::min(X0, G.X); Z0 = std::min(Z0, G.Z); X1 = std::max(X1, G.X); Z1 = std::max(Z1, G.Z);
	}
	if (!Groups_.empty())
	{
		CellX0 = X0; CellZ0 = Z0;
		CellsX = int((X1 - X0) / CellM) + 1;
		CellsZ = int((Z1 - Z0) / CellM) + 1;
		Cells.assign(size_t(CellsX) * CellsZ, {});
		for (size_t I = 0; I < Groups_.size(); ++I)
		{
			const int Cx = int((Groups_[I].X - CellX0) / CellM), Cz = int((Groups_[I].Z - CellZ0) / CellM);
			Cells[size_t(Cz) * CellsX + Cx].push_back(int(I));
		}
	}
	return true;
}

double FWildlife::MidgeLevel(const FWildWorld& W)
{
	const double Season = Smooth(125.0, 160.0, W.DayOfYear) * (1.0 - Smooth(245.0, 275.0, W.DayOfYear));
	const double Still = 1.0 - Smooth(1.5, 3.5, W.Wind);
	const double Dry = 1.0 - Smooth(0.05, 0.3, W.Rain01);
	const double Warm = Smooth(7.0, 12.0, W.Air);
	// Worst round dawn and dusk; on a dull, damp day too; a little in the sun.
	const double Dull = Smooth(80.0, 92.0, W.Humidity) * (1.0 - Smooth(0.6, 1.0, W.DayLight) * 0.4);
	const double When = std::max(Twilight(W), std::max(0.25, Dull * 0.8));
	return Clamp01(Season * Still * Dry * Warm * When);
}

void FWildlife::MidgesNear(double X, double Z, double Radius, int Max, std::vector<std::pair<double, double>>& Out) const
{
	Out.clear();
	std::vector<std::pair<double, size_t>> Found;
	for (size_t I = 0; I < Midges_.size(); ++I)
	{
		const double D = std::hypot(Midges_[I].first - X, Midges_[I].second - Z);
		if (D <= Radius) Found.emplace_back(D, I);
	}
	std::sort(Found.begin(), Found.end());
	for (size_t K = 0; K < Found.size() && int(K) < Max; ++K) Out.push_back(Midges_[Found[K].second]);
}

int FWildlife::AwakeGroups() const { return int(Awake_.size()); }
int FWildlife::AnimalsAwake() const
{
	int N = 0;
	for (const FAwake& G : Awake_) N += int(G.A.size());
	return N;
}

double FWildlife::NearestDrawn(double X, double Z, EWild Kind) const
{
	double Best = 1e9;
	for (const FAwake& G : Awake_)
	{
		if (Kind != EWild::Count && Groups_[size_t(G.Group)].Kind != Kind) continue;
		for (const FAnimal& A : G.A)
			if (!A.bHidden) Best = std::min(Best, std::hypot(A.X - X, A.Z - Z));
	}
	return Best;
}

void FWildlife::Wake(const std::vector<FWildObserver>& People, const FWildWorld& W, double Now)
{
	// Asleep: no one within its wake (and some room, so it doesn't flicker).
	for (size_t I = 0; I < Awake_.size();)
	{
		const FWildGroup& G = Groups_[size_t(Awake_[I].Group)];
		const double Reach = WildRules(G.Kind).Wake + G.R + 250.0;
		bool bNear = false;
		for (const FWildObserver& P : People)
			bNear |= std::hypot(P.X - Awake_[I].HomeX, P.Z - Awake_[I].HomeZ) < Reach;
		if (!bNear) Awake_.erase(Awake_.begin() + long(I));
		else ++I;
	}
	if (Cells.empty()) return;
	const int Span = int(std::ceil((4000.0 + 2500.0) / CellM));
	for (const FWildObserver& P : People)
	{
		const int Cx = int(std::floor((P.X - CellX0) / CellM)), Cz = int(std::floor((P.Z - CellZ0) / CellM));
		for (int J = std::max(0, Cz - Span); J <= std::min(CellsZ - 1, Cz + Span); ++J)
			for (int I = std::max(0, Cx - Span); I <= std::min(CellsX - 1, Cx + Span); ++I)
				for (int Gi : Cells[size_t(J) * CellsX + I])
				{
					const FWildGroup& G = Groups_[size_t(Gi)];
					if (std::hypot(P.X - G.X, P.Z - G.Z) > WildRules(G.Kind).Wake + G.R) continue;
					bool bAwake = false;
					for (const FAwake& A : Awake_) bAwake |= A.Group == Gi;
					if (bAwake) continue;
					FAwake A;
					A.Group = Gi;
					StartGroup(A, W, Now);
					Awake_.push_back(std::move(A));
				}
	}
}

void FWildlife::StartGroup(FAwake& G, const FWildWorld& W, double Now)
{
	const FWildGroup& Gr = Groups_[size_t(G.Group)];
	uint32_t S = Gr.Seed * 2654435761u + 17u;
	G.HomeX = Gr.X;
	G.HomeZ = Gr.Z;
	G.CircleX = Gr.X;
	G.CircleZ = Gr.Z;
	G.CircleR = U(S, 45, 90);
	G.CircleT = Now;
	auto Put = [&](FAnimal& A, double Spread) {
		for (int T = 0; T < 6; ++T)
		{
			const double R = Spread * std::sqrt(U(S)), H = U(S, -Pi, Pi);
			A.X = Gr.X + std::cos(H) * R;
			A.Z = Gr.Z + std::sin(H) * R;
			if (Allowed(Gr.Kind, TypeAt(W, A.X, A.Z))) break;
			A.X = Gr.X;
			A.Z = Gr.Z;
		}
		A.AnchorX = A.X;
		A.AnchorZ = A.Z;
		A.Y = GroundY(W, A.X, A.Z);
		A.Heading = U(S, -Pi, Pi);
		A.Timer = U(S, 0, 20);
		A.Phase = U(S);
		A.Rng = Next(S) | 1u;
	};
	const bool bSpring = W.DayOfYear >= 95 && W.DayOfYear <= 240;
	switch (Gr.Kind)
	{
	case EWild::Sheep:
		for (int I = 0; I < Gr.N; ++I)
		{
			FAnimal A;
			A.Model = EWildModel::Ewe;
			A.Variant = uint8_t(Next(S) % 3);
			A.Scale = U(S, 0.92, 1.06);
			Put(A, Gr.R * 0.5);
			G.A.push_back(A);
			if (bSpring && U(S) < 0.7)
			{
				FAnimal L = A;   // her lamb, at foot
				L.Model = EWildModel::Lamb;
				L.Variant = uint8_t(Next(S) % 2);
				L.Scale = U(S, 0.85, 1.15) * (W.DayOfYear > 170 ? 1.3 : 1.0);
				L.X += U(S, -2, 2);
				L.Z += U(S, -2, 2);
				L.State = 10;   // (a lamb: follows the ewe before it, see StepGroup)
				L.Rng = Next(S) | 1u;
				G.A.push_back(L);
			}
		}
		break;
	case EWild::RedDeer:
	{
		// A stags' party (odd seeds) or the hinds with a stag among them in the rut (late September to October).
		const bool bStags = (Gr.Seed & 1u) != 0;
		const bool bRut = W.DayOfYear >= 263 && W.DayOfYear <= 305;
		for (int I = 0; I < Gr.N; ++I)
		{
			FAnimal A;
			A.Model = (bStags || (bRut && I == 0)) ? EWildModel::Stag : EWildModel::Hind;
			A.Variant = uint8_t(Next(S) % 2);
			A.Scale = U(S, 0.9, 1.08);
			Put(A, 30.0 + Gr.N * 2.0);
			G.A.push_back(A);
		}
		break;
	}
	case EWild::RoeDeer:
		for (int I = 0; I < Gr.N; ++I)
		{
			FAnimal A;
			A.Model = (I == 0 && (Gr.Seed & 2u)) ? EWildModel::RoeBuck : EWildModel::Roe;
			A.Variant = uint8_t(Next(S) % 2);
			A.Scale = U(S, 0.92, 1.05);
			Put(A, 12.0);
			G.A.push_back(A);
		}
		break;
	case EWild::Grouse:
		for (int I = 0; I < Gr.N; ++I)
		{
			FAnimal A;
			A.Model = EWildModel::RedGrouse;
			A.Scale = U(S, 0.92, 1.06);
			Put(A, 14.0);
			A.bHidden = true;   // sitting tight in the heather
			G.A.push_back(A);
		}
		break;
	case EWild::Buzzard: case EWild::Kestrel: case EWild::GoldenEagle: case EWild::Gull:
	{
		const EWildModel M = Gr.Kind == EWild::Buzzard ? EWildModel::Buzzard : Gr.Kind == EWild::Kestrel ? EWildModel::Kestrel
			: Gr.Kind == EWild::GoldenEagle ? EWildModel::GoldenEagle : EWildModel::Gull;
		if (Gr.Kind == EWild::GoldenEagle) G.CircleR = U(S, 120, 220);
		if (Gr.Kind == EWild::Gull) G.CircleR = U(S, 25, 60);
		for (int I = 0; I < Gr.N; ++I)
		{
			FAnimal A;
			A.Model = M;
			A.Scale = U(S, 0.94, 1.06);
			Put(A, Gr.Kind == EWild::Gull ? 40.0 : 10.0);
			A.Phase = I / double(std::max(1, Gr.N));                 // (round the circle from the others)
			A.Alt = Gr.Kind == EWild::GoldenEagle ? U(S, 160, 320) : Gr.Kind == EWild::Gull ? U(S, 10, 35)
				: Gr.Kind == EWild::Kestrel ? U(S, 15, 25) : U(S, 70, 150);
			A.Speed = Gr.Kind == EWild::GoldenEagle ? 15.0 : Gr.Kind == EWild::Gull ? 9.0 : 11.0;
			G.A.push_back(A);
		}
		break;
	}
	case EWild::HoodedCrow: case EWild::Rook: case EWild::CarrionCrow:
		for (int I = 0; I < Gr.N; ++I)
		{
			FAnimal A;
			A.Model = Gr.Kind == EWild::Rook ? EWildModel::Rook : Gr.Kind == EWild::CarrionCrow ? EWildModel::CarrionCrow : EWildModel::HoodedCrow;
			A.Scale = U(S, 0.93, 1.06);
			Put(A, 25.0);
			A.Pose = uint8_t(EBirdPose::Perch);
			G.A.push_back(A);
		}
		break;
	default: break;
	}
}

void FWildlife::StepGroup(FAwake& G, double Now, double Dt, const std::vector<FWildObserver>& People, const FWildWorld& W)
{
	const FWildGroup& Gr = Groups_[size_t(G.Group)];
	const bool bNight = W.DayLight < 0.15;
	if (G.Moved > 0)
	{
		G.Moved -= Dt;
		if (G.Moved <= 0)
		{
			G.HomeX = Gr.X;
			G.HomeZ = Gr.Z;
		}
	}
	// The group's middle (cohesion).
	double Mx = 0, Mz = 0;
	for (const FAnimal& A : G.A) { Mx += A.X; Mz += A.Z; }
	Mx /= std::max<size_t>(1, G.A.size());
	Mz /= std::max<size_t>(1, G.A.size());

	switch (Gr.Kind)
	{
	case EWild::Sheep:
		for (size_t I = 0; I < G.A.size(); ++I)
		{
			FAnimal& A = G.A[I];
			const FNearest N = NearestPerson(People, A.X, A.Z);
			const bool bFast = N.Speed > 4.0;
			const double Flee = bFast ? 110.0 : 75.0;
			if (A.State == 10 && I > 0)
			{
				// A lamb keeps at its ewe's side and does as she does.
				const FAnimal& Ewe = G.A[I - 1];
				const double Dx = Ewe.X - A.X, Dz = Ewe.Z - A.Z, D = std::hypot(Dx, Dz);
				const double Want = D > 1.5 ? std::atan2(Dz, Dx) : Ewe.Heading;
				const double Sp = D > 6.0 ? std::max(Ewe.Speed * 1.15, 2.5) : D > 2.0 ? std::max(Ewe.Speed, 0.8) : Ewe.Speed * 0.9;
				Walk(A, Gr.Kind, Want, Sp, 4.0, 4.0, Dt, W);
				const EBeastPose EP = EBeastPose(Ewe.Pose);
				GaitPose(A, Dt, 0.55, 0.9, 2.2, EP == EBeastPose::Lie ? EBeastPose::Lie : EP == EBeastPose::Graze ? EBeastPose::Graze : EBeastPose::Stand);
				continue;
			}
			if (N.D < Flee)
			{
				// Off, away from whoever comes, keeping with the flock.
				double Hx = N.Dx + (Mx - A.X) * 0.004, Hz = N.Dz + (Mz - A.Z) * 0.004;
				const double Want = std::atan2(Hz, Hx) + U(A.Rng, -0.15, 0.15) * Dt;
				const double Sp = (N.D < 50.0 || bFast) ? 3.6 : 1.2;
				Walk(A, Gr.Kind, Want, Sp, 3.0, 3.0, Dt, W);
				A.State = 1;
				A.Timer = U(A.Rng, 10, 25);
				A.AnchorX = A.X;
				A.AnchorZ = A.Z;
				GaitPose(A, Dt, 0.8, 1.3, 2.0, EBeastPose::Alert);
				continue;
			}
			A.Timer -= Dt;
			const double Home = std::hypot(A.X - G.HomeX, A.Z - G.HomeZ);
			if (A.State == 1 && N.D > 220.0 && Home > Gr.R)
				A.State = 2;   // drifting back home once nobody is near
			if (A.State == 2)
			{
				Walk(A, Gr.Kind, std::atan2(G.HomeZ - A.Z, G.HomeX - A.X), 0.7, 1.0, 1.5, Dt, W);
				GaitPose(A, Dt, 0.8, 1.3, 2.0, EBeastPose::Stand);
				if (Home < Gr.R * 0.6) { A.State = 0; A.AnchorX = A.X; A.AnchorZ = A.Z; }
				continue;
			}
			if (A.Timer <= 0)
			{
				// What next: mostly grazing, a few steps on, a look up, lying down (more at night and midday).
				const double Lie = bNight ? 0.6 : (W.Hour > 12 && W.Hour < 15) ? 0.2 : 0.07;
				const double R = U(A.Rng);
				if (R < Lie) { A.State = 5; A.Timer = U(A.Rng, 60, 240); }
				else if (R < Lie + 0.18)
				{
					A.State = 3;   // a few steps to a new bite
					A.Timer = U(A.Rng, 3, 8);
					const double H = U(A.Rng, -Pi, Pi);
					A.AnchorX = std::clamp(A.X + std::cos(H) * 4.0, G.HomeX - Gr.R, G.HomeX + Gr.R);
					A.AnchorZ = std::clamp(A.Z + std::sin(H) * 4.0, G.HomeZ - Gr.R, G.HomeZ + Gr.R);
				}
				else if (R < Lie + 0.3) { A.State = 4; A.Timer = U(A.Rng, 3, 10); }
				else { A.State = 0; A.Timer = U(A.Rng, 8, 30); }
			}
			if (A.State == 3)
			{
				const double D = std::hypot(A.AnchorX - A.X, A.AnchorZ - A.Z);
				Walk(A, Gr.Kind, std::atan2(A.AnchorZ - A.Z, A.AnchorX - A.X), D > 0.5 ? 0.6 : 0.0, 1.0, 2.0, Dt, W);
				GaitPose(A, Dt, 0.8, 1.3, 2.0, EBeastPose::Graze);
			}
			else
			{
				Walk(A, Gr.Kind, A.Heading, 0.0, 1.0, 1.0, Dt, W);
				A.Pose = uint8_t(N.D < 140.0 ? EBeastPose::Alert : A.State == 5 ? EBeastPose::Lie : A.State == 4 ? EBeastPose::Stand : EBeastPose::Graze);
			}
		}
		break;

	case EWild::RedDeer:
	{
		// The herd: they lift their heads at 400 m, go at 300 (sooner for a vehicle coming on), uphill and away, and
		// keep going until they are well clear; then they graze again where they are, drifting home when nobody is near.
		const FNearest N = NearestPerson(People, Mx, Mz);
		const bool bFast = N.Speed > 4.0;
		const double Alert = bFast ? 550.0 : 420.0, Flee = bFast ? 400.0 : 300.0;
		double Fx = N.Dx, Fz = N.Dz;
		if (N.D < 700.0 && W.Height)
		{
			const double Gx = GroundY(W, Mx + 15, Mz) - GroundY(W, Mx - 15, Mz), Gz = GroundY(W, Mx, Mz + 15) - GroundY(W, Mx, Mz - 15);
			const double Gl = std::hypot(Gx, Gz);
			if (Gl > 0.5) { Fx += 0.6 * Gx / Gl; Fz += 0.6 * Gz / Gl; }
		}
		const double FleeWay = std::atan2(Fz, Fx);
		const bool bGoing = N.D < Flee || (G.CircleT > Now && N.D < 650.0);
		if (N.D < Flee) G.CircleT = Now + 25.0;   // (once going, they keep going a while)
		for (size_t I = 0; I < G.A.size(); ++I)
		{
			FAnimal& A = G.A[I];
			if (bGoing)
			{
				// (each keeps its place in the herd: a little toward the middle)
				const double Want = std::atan2(std::sin(FleeWay) + (Mz - A.Z) * 0.01, std::cos(FleeWay) + (Mx - A.X) * 0.01);
				Walk(A, Gr.Kind, Want, N.D < Flee * 0.8 ? 9.0 : 4.5, 4.0, 2.0, Dt, W);
				A.State = 1;
				A.AnchorX = A.X;
				A.AnchorZ = A.Z;
				GaitPose(A, Dt, 1.3, 3.6, 3.0, EBeastPose::Alert);
				continue;
			}
			const double Home = std::hypot(A.X - G.HomeX, A.Z - G.HomeZ);
			if (A.State == 1 && N.D > 900.0 && Home > Gr.R) A.State = 2;
			if (A.State == 2)
			{
				Walk(A, Gr.Kind, std::atan2(G.HomeZ - A.Z + (A.AnchorZ - Mz) * 0.0, G.HomeX - A.X), 1.1, 1.0, 1.0, Dt, W);
				GaitPose(A, Dt, 1.3, 3.6, 3.0, EBeastPose::Stand);
				if (Home < Gr.R * 0.5) { A.State = 0; A.AnchorX = A.X; A.AnchorZ = A.Z; }
				continue;
			}
			A.Timer -= Dt;
			if (A.Timer <= 0)
			{
				const double R = U(A.Rng);
				const double Lie = bNight ? 0.5 : (W.Hour > 11 && W.Hour < 15) ? 0.35 : 0.08;   // (they lie up by day)
				if (R < Lie) { A.State = 5; A.Timer = U(A.Rng, 120, 400); }
				else if (R < Lie + 0.2)
				{
					A.State = 3;
					A.Timer = U(A.Rng, 4, 10);
					const double H = U(A.Rng, -Pi, Pi);
					A.AnchorX = A.X + std::cos(H) * 6.0;
					A.AnchorZ = A.Z + std::sin(H) * 6.0;
				}
				else { A.State = 0; A.Timer = U(A.Rng, 10, 40); }
			}
			if (A.State == 3)
			{
				const double D = std::hypot(A.AnchorX - A.X, A.AnchorZ - A.Z);
				Walk(A, Gr.Kind, std::atan2(A.AnchorZ - A.Z, A.AnchorX - A.X), D > 0.6 ? 1.0 : 0.0, 1.0, 1.5, Dt, W);
				GaitPose(A, Dt, 1.3, 3.6, 3.0, EBeastPose::Graze);
			}
			else
			{
				Walk(A, Gr.Kind, A.Heading, 0.0, 1.0, 1.0, Dt, W);
				A.Pose = uint8_t(N.D < Alert ? EBeastPose::Alert : A.State == 5 ? EBeastPose::Lie : EBeastPose::Graze);
			}
		}
		break;
	}

	case EWild::RoeDeer:
	{
		// Out at the wood's edge at dawn and dusk (some by day), into the trees when anyone comes; out again later.
		const double Tw = Twilight(W);
		for (FAnimal& A : G.A)
		{
			const FNearest N = NearestPerson(People, A.X, A.Z);
			const double Flee = N.Speed > 4.0 ? 150.0 : 110.0;
			const int T = TypeAt(W, A.X, A.Z);
			const bool bInCover = T == TPlantation || T == TBroadleaf;
			if (N.D < Flee && !(A.bHidden && bInCover))
			{
				const double Cover = WayToCover(W, A.X, A.Z);
				const double Away = std::atan2(N.Dz, N.Dx);
				const double Want = std::isnan(Cover) ? Away : (std::fabs(Wrap(Cover - Away)) < 2.0 ? Cover : Away);
				Walk(A, Gr.Kind, Want, 7.0, 6.0, 4.0, Dt, W);
				A.State = 1;
				A.Timer = U(A.Rng, 120, 300);
				GaitPose(A, Dt, 0.9, 2.6, 2.5, EBeastPose::Alert);
				if (bInCover) { A.bHidden = true; A.Speed = 0; }
				continue;
			}
			A.Timer -= Dt;
			if (A.bHidden)
			{
				// In the trees: out again when nobody has been near for a while, and it is their time.
				if (A.Timer <= 0 && N.D > 250.0 && (Tw > 0.3 || (A.Rng & 7u) == 0)) { A.bHidden = false; A.State = 2; }
				continue;
			}
			if (A.State == 2 || A.State == 1)
			{
				const double D = std::hypot(A.AnchorX - A.X, A.AnchorZ - A.Z);
				Walk(A, Gr.Kind, std::atan2(A.AnchorZ - A.Z, A.AnchorX - A.X), D > 1.0 ? 0.9 : 0.0, 1.0, 2.0, Dt, W);
				GaitPose(A, Dt, 0.9, 2.6, 2.5, EBeastPose::Graze);
				if (D <= 1.0) { A.State = 0; A.Timer = U(A.Rng, 10, 40); }
				continue;
			}
			if (A.Timer <= 0)
			{
				// By the middle of the day most lie up in cover.
				if (Tw < 0.2 && W.DayLight > 0.5 && U(A.Rng) < 0.5) { A.bHidden = true; A.Timer = U(A.Rng, 300, 900); continue; }
				A.Timer = U(A.Rng, 6, 30);
				const double H = U(A.Rng, -Pi, Pi);
				A.AnchorX = A.X + std::cos(H) * 3.0;
				A.AnchorZ = A.Z + std::sin(H) * 3.0;
				A.State = 2;
			}
			Walk(A, Gr.Kind, A.Heading, 0.0, 1.0, 1.0, Dt, W);
			A.Pose = uint8_t(N.D < 180.0 ? EBeastPose::Alert : EBeastPose::Graze);
		}
		break;
	}

	case EWild::Grouse:
	{
		// They sit tight until you are almost on them, then go all at once: up on whirring wings, low and fast away,
		// a glide on bowed wings, a few more beats, and down into the heather again out of sight.
		bool bFlush = false;
		double Dx = 1, Dz = 0;
		for (const FAnimal& A : G.A)
		{
			if (A.State != 0) continue;
			const FNearest N = NearestPerson(People, A.X, A.Z);
			if (N.D < (N.Speed > 4.0 ? 40.0 : 28.0)) { bFlush = true; Dx = N.Dx; Dz = N.Dz; }
		}
		double Lx = 0, Lz = 0;
		int Landed = 0;
		for (FAnimal& A : G.A)
		{
			if (A.State == 0)
			{
				if (!bFlush) continue;
				A.State = 1;
				A.bHidden = false;
				A.Heading = std::atan2(Dz, Dx) + U(A.Rng, -0.45, 0.45);
				A.Speed = U(A.Rng, 14, 18);
				A.Timer = U(A.Rng, 150, 330) / A.Speed;   // seconds in the air
				A.Alt = 0.3;
				A.Phase = U(A.Rng);
				A.Y = GroundY(W, A.X, A.Z);
			}
			if (A.State == 1 || A.State == 2)
			{
				A.Timer -= Dt;
				A.X += std::cos(A.Heading) * A.Speed * Dt;
				A.Z += std::sin(A.Heading) * A.Speed * Dt;
				const double Gy = GroundY(W, A.X, A.Z);
				const double Want = A.Timer > 1.8 ? 3.5 : 0.0;
				A.Alt += std::clamp(Want - A.Alt, -2.0 * Dt, 4.0 * Dt);
				A.Pitch = A.Timer > 1.8 ? 0.05 : -0.12;
				A.Y = Gy + A.Alt;
				// Whirr for the first two seconds, then glide, a burst of beats, glide.
				const double Flown = A.Timer;
				if (A.Alt < 2.0 && A.Timer > 2.0) Flap(A, Dt, 14.0);
				else if (std::fmod(Flown, 2.4) < 0.6) Flap(A, Dt, 14.0);
				else A.Pose = uint8_t(EBirdPose::Glide);
				if (A.Timer <= 0)
				{
					A.State = 0;          // down: in the heather, unseen
					A.bHidden = true;
					A.Alt = 0;
					A.Speed = 0;
					A.Y = Gy;
					Lx += A.X; Lz += A.Z; ++Landed;
				}
			}
		}
		if (Landed)
		{
			G.HomeX = Lx / Landed;
			G.HomeZ = Lz / Landed;
			G.Moved = 900.0;
		}
		break;
	}

	case EWild::Buzzard: case EWild::Kestrel: case EWild::GoldenEagle: case EWild::Gull:
	{
		// Up in the day when the weather lets them (on a perch, out of sight, at night and in heavy rain or a gale).
		const bool bDown = bNight || W.Rain01 > 0.55 || W.Wind > 17.0;
		if (Gr.Kind == EWild::Kestrel)
		{
			for (FAnimal& A : G.A)
			{
				A.bHidden = bDown;
				if (bDown) continue;
				A.Timer -= Dt;
				const FNearest N = NearestPerson(People, A.X, A.Z);
				if (A.State == 0)
				{
					// Hovering: into the wind, wings beating, head still.
					Flap(A, Dt, 7.0);
					A.Speed = 0;
					if (A.Timer <= 0 || N.D < 45.0)
					{
						A.State = 1;
						const double H = N.D < 45.0 ? std::atan2(N.Dz, N.Dx) : std::atan2(G.HomeZ - A.Z, G.HomeX - A.X) + U(A.Rng, -1.5, 1.5);
						A.Heading = H;
						A.Timer = U(A.Rng, 6, 14);
					}
				}
				else
				{
					A.Speed = 10.0;
					A.X += std::cos(A.Heading) * A.Speed * Dt;
					A.Z += std::sin(A.Heading) * A.Speed * Dt;
					if (std::fmod(A.Timer, 3.0) < 0.8) Flap(A, Dt, 5.0);
					else A.Pose = uint8_t(EBirdPose::Glide);
					if (A.Timer <= 0) { A.State = 0; A.Timer = U(A.Rng, 8, 25); }
				}
				A.Y = GroundY(W, A.X, A.Z) + A.Alt;
				A.Roll = 0;
			}
			break;
		}
		// Soaring round a thermal that wanders about the range, the pair on the same circle; a few beats now and then.
		if (Now > G.CircleT)
		{
			uint32_t S = Gr.Seed ^ uint32_t(Now);
			const double H = U(S, -Pi, Pi), R = Gr.R * std::sqrt(U(S));
			G.CircleX = Gr.X + std::cos(H) * R;
			G.CircleZ = Gr.Z + std::sin(H) * R;
			G.CircleT = Now + U(S, 60, 180);
		}
		for (size_t I = 0; I < G.A.size(); ++I)
		{
			FAnimal& A = G.A[I];
			A.bHidden = bDown;
			if (bDown) continue;
			// The circle's middle drifts toward the thermal (with the wind, a little).
			const double Cx = A.AnchorX, Cz = A.AnchorZ;
			const double Tx = G.CircleX, Tz = G.CircleZ;
			const double Dc = std::hypot(Tx - Cx, Tz - Cz);
			const double Move = std::min(Dc, 3.0 * Dt);
			if (Dc > 1e-3) { A.AnchorX += (Tx - Cx) / Dc * Move; A.AnchorZ += (Tz - Cz) / Dc * Move; }
			const double R = G.CircleR * (1.0 + 0.15 * I);
			A.Phase = std::fmod(A.Phase + Dt * A.Speed / (2 * Pi * R) + 1.0, 1.0);
			const double Ang = A.Phase * 2 * Pi;
			A.X = A.AnchorX + std::cos(Ang) * R;
			A.Z = A.AnchorZ + std::sin(Ang) * R;
			A.Heading = Ang + Pi / 2;   // (round, counter to the clock as seen from above in this frame)
			A.Roll = std::atan(A.Speed * A.Speed / (9.81 * R));
			// Height: slow swells, higher when the sun is strong.
			A.Alt += std::sin(Now * 0.05 + I) * 0.4 * Dt;
			const FNearest N = NearestPerson(People, A.X, A.Z);
			if (N.D < 60.0 && A.Alt < 50.0) A.Alt += 2.0 * Dt;
			A.Y = GroundY(W, A.X, A.Z) + A.Alt;
			A.Timer -= Dt;
			if (A.Timer < 0) A.Timer = U(A.Rng, 12, 40);
			if (A.Timer < (Gr.Kind == EWild::Gull ? 3.0 : 1.2)) { A.Roll *= 0.3; Flap(A, Dt, Gr.Kind == EWild::GoldenEagle ? 1.8 : Gr.Kind == EWild::Gull ? 3.0 : 2.6); }
			else A.Pose = uint8_t(EBirdPose::Glide);
		}
		break;
	}

	case EWild::HoodedCrow: case EWild::Rook: case EWild::CarrionCrow:
	{
		const bool bDown = bNight;
		bool bLift = false;
		double Dx = 1, Dz = 0;
		const double Wary = Gr.Kind == EWild::Rook ? 70.0 : 55.0;
		for (const FAnimal& A : G.A)
		{
			if (A.State != 0) continue;
			const FNearest N = NearestPerson(People, A.X, A.Z);
			if (N.D < Wary + (N.Speed > 4.0 ? 25.0 : 0.0)) { bLift = true; Dx = N.Dx; Dz = N.Dz; }
		}
		// Home again when nobody is near it (a flight back).
		bool bBack = false;
		if (G.Moved <= 0 && std::hypot(Mx - Gr.X, Mz - Gr.Z) > 60.0 && NearestPerson(People, Gr.X, Gr.Z).D > 200.0)
		{
			bBack = true;
			G.Moved = 1e9;   // (until they are down again)
		}
		double Lx = 0, Lz = 0;
		int Landed = 0;
		for (FAnimal& A : G.A)
		{
			A.bHidden = bDown;
			if (bDown) continue;
			if (A.State == 0 && (bLift || bBack))
			{
				A.State = 1;
				if (bBack)
				{
					const double Hx = Gr.X + U(A.Rng, -20, 20) - A.X, Hz = Gr.Z + U(A.Rng, -20, 20) - A.Z;
					A.Heading = std::atan2(Hz, Hx);
					A.Speed = U(A.Rng, 9, 11);
					A.Timer = std::hypot(Hx, Hz) / A.Speed;
				}
				else
				{
					A.Heading = std::atan2(Dz, Dx) + U(A.Rng, -0.6, 0.6);
					A.Speed = U(A.Rng, 9, 11);
					A.Timer = U(A.Rng, 150, 400) / A.Speed;
				}
				A.Phase = U(A.Rng);
			}
			if (A.State == 1)
			{
				A.Timer -= Dt;
				A.X += std::cos(A.Heading) * A.Speed * Dt;
				A.Z += std::sin(A.Heading) * A.Speed * Dt;
				const double Want = A.Timer > 2.5 ? 12.0 + 6.0 * std::sin(A.Phase * 6.28) : 0.0;
				A.Alt += std::clamp(Want - A.Alt, -4.0 * Dt, 3.0 * Dt);
				A.Pitch = A.Timer > 2.5 ? 0.1 : -0.15;
				if (std::fmod(A.Timer, 2.0) < 1.4 || A.Alt < 3.0) Flap(A, Dt, 4.0);
				else A.Pose = uint8_t(EBirdPose::Glide);
				if (A.Timer <= 0 && A.Alt < 0.5)
				{
					A.State = 0;
					A.Alt = 0;
					A.Pitch = 0;
					A.Speed = 0;
					A.Pose = uint8_t(EBirdPose::Perch);
					Lx += A.X; Lz += A.Z; ++Landed;
				}
				else if (A.Timer <= 0) A.Timer = 0.0;
				A.Y = GroundY(W, A.X, A.Z) + A.Alt;
				continue;
			}
			// On the ground: feeding, a hop now and then, now and then closed wings (a short flit).
			A.Timer -= Dt;
			if (A.Timer <= 0)
			{
				A.Timer = U(A.Rng, 1.5, 6);
				A.Heading = U(A.Rng, -Pi, Pi);
				const double Hop = U(A.Rng, 0.2, 1.2);
				A.X += std::cos(A.Heading) * Hop;
				A.Z += std::sin(A.Heading) * Hop;
			}
			A.Pose = uint8_t(A.Timer < 0.2 ? EBirdPose::Closed : EBirdPose::Perch);
			A.Y = GroundY(W, A.X, A.Z);
		}
		if (Landed)
		{
			bool bAllDown = true;
			for (const FAnimal& A : G.A) bAllDown &= A.State == 0;
			if (bAllDown)
			{
				const double Back = std::hypot(Lx / Landed - Gr.X, Lz / Landed - Gr.Z);
				G.Moved = Back > 60.0 ? 600.0 : 0.0;   // (away: back home in ten minutes; home: settled)
			}
		}
		break;
	}
	default: break;
	}
}

void FWildlife::StepSkeins(double Now, const FWildWorld& W, double CamX, double CamY, double CamZ)
{
	// Greenland white-fronts in the winter half: out from the roost to the fields at first light, back at dusk.
	const bool bWinter = W.DayOfYear >= 288 || W.DayOfYear <= 105;
	double Rise, Set;
	SunTimes(W.DayOfYear, Rise, Set);
	const double H = W.Hour;
	for (size_t I = 0; I < Skeins_.size(); ++I)
	{
		const FWildSkein& S = Skeins_[I];
		const double Out = Rise - 0.4 + 0.2 * double(I), Home = Set - 0.3 + 0.15 * double(I);
		if (bWinter && LastHour_ >= 0.0 && SkeinT0_[I] < 0.0)
		{
			auto Crossed = [&](double T) { return LastHour_ < T && H >= T && H - LastHour_ < 1.0; };
			if (Crossed(Out)) { SkeinT0_[I] = Now; SkeinDir_[I] = 0; }
			if (Crossed(Home)) { SkeinT0_[I] = Now; SkeinDir_[I] = 1; }
		}
		if (SkeinT0_[I] < 0.0) continue;
		const double Ax = SkeinDir_[I] ? S.TX : S.X, Az = SkeinDir_[I] ? S.TZ : S.Z;
		const double Bx = SkeinDir_[I] ? S.X : S.TX, Bz = SkeinDir_[I] ? S.Z : S.TZ;
		// (from 1.5 km before the roost or the field to 1.5 km past it: they come in from off the map)
		const double L = std::hypot(Bx - Ax, Bz - Az);
		if (L < 1.0) { SkeinT0_[I] = -1.0; continue; }
		const double Ux = (Bx - Ax) / L, Uz = (Bz - Az) / L;
		const double Along = (Now - SkeinT0_[I]) * 15.0 - 1500.0;
		if (Along > L + 1500.0) { SkeinT0_[I] = -1.0; continue; }
		const double Lx = Ax + Ux * Along, Lz = Az + Uz * Along;
		const double Heading = std::atan2(Uz, Ux);
		const double Base = (W.Height ? W.Height(Lx, Lz) : 0.0) + 110.0;
		for (int K = 0; K < S.N; ++K)
		{
			// The V: alternate sides, each a little back and out from the one ahead.
			const int Rank = (K + 1) / 2;
			const double Side = (K % 2 ? 1.0 : -1.0) * Rank * 4.0;
			const double Back = Rank * 5.5 + (K > 20 ? (K - 20) * 1.5 : 0);
			FWildDraw D;
			D.Model = EWildModel::Goose;
			D.X = Lx - Ux * Back - Uz * Side;
			D.Z = Lz - Uz * Back + Ux * Side;
			D.Y = Base + std::sin(K * 1.7) * 2.0;
			const double Dist = std::sqrt((D.X - CamX) * (D.X - CamX) + (D.Y - CamY) * (D.Y - CamY) + (D.Z - CamZ) * (D.Z - CamZ));
			if (Dist > GeeseRules.Far) continue;
			D.Fade = Smooth(GeeseRules.FadeNear, GeeseRules.FadeFull, Dist);
			if (D.Fade <= 0) continue;
			D.Heading = Heading;
			const double Ph = std::fmod(Now * 2.8 + K * 0.37, 1.0);
			D.Pose = uint8_t(std::fmod(Now * 0.25 + K * 0.13, 1.0) < 0.75 ? int(EBirdPose::Flap0) + (int(Ph * 4) & 3) : int(EBirdPose::Glide));
			D.Scale = 1.0;
			Draw_.push_back(D);
		}
	}
	LastHour_ = H;
}

void FWildlife::Update(double Now, double Dt, const std::vector<FWildObserver>& People, const FWildWorld& W, double CamX, double CamY, double CamZ)
{
	Dt = std::clamp(Dt, 0.0, 0.1);
	if (Now - LastWake > 1.0 || Now < LastWake)
	{
		Wake(People, W, Now);
		LastWake = Now;
	}
	Draw_.clear();
	for (FAwake& G : Awake_)
	{
		StepGroup(G, Now, Dt, People, W);
		const FWildGroup& Gr = Groups_[size_t(G.Group)];
		const FWildKindRules& R = WildRules(Gr.Kind);
		for (const FAnimal& A : G.A)
		{
			if (A.bHidden) continue;
			const double Dist = std::sqrt((A.X - CamX) * (A.X - CamX) + (A.Y - CamY) * (A.Y - CamY) + (A.Z - CamZ) * (A.Z - CamZ));
			if (Dist > R.Far) continue;
			const double Fade = Smooth(R.FadeNear, R.FadeFull, Dist);
			if (Fade <= 0.0) continue;
			FWildDraw D;
			D.Model = A.Model;
			D.Pose = A.Pose;
			D.Variant = A.Variant;
			D.X = A.X;
			D.Y = A.Y;
			D.Z = A.Z;
			D.Heading = A.Heading;
			D.Pitch = A.Pitch;
			D.Roll = A.Roll;
			D.Scale = A.Scale;
			D.Fade = Fade;
			Draw_.push_back(D);
		}
	}
	StepSkeins(Now, W, CamX, CamY, CamZ);
}
} // namespace DeadIronSim
