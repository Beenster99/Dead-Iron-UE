#include "Map/MapPicker.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace DeadIronSim
{
namespace MapPicker
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
double Rad(double D) { return D * Pi / 180.0; }
double Deg(double R) { return R * 180.0 / Pi; }
const char* Letters = "ABCDEFGHJKLMNOPQRSTUVWXYZ";
}	// namespace

void WgsToOsgb(double Lat, double Lon, double& E, double& N)
{
	// Tools/map/geo.py wgs_to_osgb: the 7-parameter Helmert shift onto Airy 1830, then the Transverse Mercator.
	double a = 6378137.0, b = 6356752.3141;
	double e2 = 1 - b * b / (a * a);
	double p = Rad(Lat), l = Rad(Lon);
	double nu = a / std::sqrt(1 - e2 * std::sin(p) * std::sin(p));
	const double x = nu * std::cos(p) * std::cos(l), y = nu * std::cos(p) * std::sin(l), z = nu * (1 - e2) * std::sin(p);
	const double tx = -446.448, ty = 125.157, tz = -542.060, s = 20.4894e-6;
	const double rx = Rad(-0.1502 / 3600), ry = Rad(-0.2470 / 3600), rz = Rad(-0.8421 / 3600);
	const double x2 = tx + (1 + s) * x - rz * y + ry * z;
	const double y2 = ty + rz * x + (1 + s) * y - rx * z;
	const double z2 = tz - ry * x + rx * y + (1 + s) * z;
	a = 6377563.396, b = 6356256.909;
	e2 = 1 - b * b / (a * a);
	const double pp = std::hypot(x2, y2);
	p = std::atan2(z2, pp * (1 - e2));
	for (int I = 0; I < 8; ++I)
	{
		nu = a / std::sqrt(1 - e2 * std::sin(p) * std::sin(p));
		p = std::atan2(z2 + e2 * nu * std::sin(p), pp);
	}
	l = std::atan2(y2, x2);
	const double F0 = 0.9996012717, p0 = Rad(49), l0 = Rad(-2), N0 = -100000.0, E0 = 400000.0;
	const double n = (a - b) / (a + b);
	const double sp = std::sin(p), cp = std::cos(p), tp = std::tan(p);
	nu = a * F0 / std::sqrt(1 - e2 * sp * sp);
	const double rho = a * F0 * (1 - e2) * std::pow(1 - e2 * sp * sp, -1.5);
	const double eta2 = nu / rho - 1;
	const double M = b * F0 * ((1 + n + 1.25 * n * n + 1.25 * n * n * n) * (p - p0) - (3 * n + 3 * n * n + 21.0 / 8 * n * n * n) * std::sin(p - p0) * std::cos(p + p0)
		+ (15.0 / 8 * n * n + 15.0 / 8 * n * n * n) * std::sin(2 * (p - p0)) * std::cos(2 * (p + p0)) - 35.0 / 24 * n * n * n * std::sin(3 * (p - p0)) * std::cos(3 * (p + p0)));
	const double I1 = M + N0;
	const double II = nu / 2 * sp * cp;
	const double III = nu / 24 * sp * std::pow(cp, 3) * (5 - tp * tp + 9 * eta2);
	const double IIIA = nu / 720 * sp * std::pow(cp, 5) * (61 - 58 * tp * tp + std::pow(tp, 4));
	const double IV = nu * cp;
	const double V = nu / 6 * std::pow(cp, 3) * (nu / rho - tp * tp);
	const double VI = nu / 120 * std::pow(cp, 5) * (5 - 18 * tp * tp + std::pow(tp, 4) + 14 * eta2 - 58 * tp * tp * eta2);
	const double d = l - l0;
	E = E0 + IV * d + V * d * d * d + VI * std::pow(d, 5);
	N = I1 + II * d * d + III * std::pow(d, 4) + IIIA * std::pow(d, 6);
}

void OsgbToWgs(double E, double N, double& Lat, double& Lon)
{
	// geo.py osgb_to_wgs: Newton's method on WgsToOsgb.
	Lat = 49.0 + (N + 100000.0) / 111200.0;
	Lon = -2.0 + (E - 400000.0) / (111200.0 * std::cos(Rad(55)));
	for (int I = 0; I < 20; ++I)
	{
		double Ee, Nn;
		WgsToOsgb(Lat, Lon, Ee, Nn);
		const double de = E - Ee, dn = N - Nn;
		if (std::abs(de) < 1e-4 && std::abs(dn) < 1e-4) break;
		const double D = 1e-5;
		double e1, n1, e2, n2;
		WgsToOsgb(Lat + D, Lon, e1, n1);
		WgsToOsgb(Lat, Lon + D, e2, n2);
		const double A = (e1 - Ee) / D, B = (e2 - Ee) / D, C = (n1 - Nn) / D, DD = (n2 - Nn) / D;
		const double Det = A * DD - B * C;
		if (std::abs(Det) < 1e-12) break;
		Lat += (DD * de - B * dn) / Det;
		Lon += (-C * de + A * dn) / Det;
	}
}

bool InGrid(double E, double N) { return E >= 0 && E < 700000 && N >= 0 && N < 1300000; }

void LatLonToPixel(double Lat, double Lon, double Zoom, double& X, double& Y)
{
	const double World = TileSize * std::pow(2.0, Zoom);
	const double L = std::max(-85.05112878, std::min(85.05112878, Lat));
	X = (Lon + 180.0) / 360.0 * World;
	Y = (1.0 - std::log(std::tan(Rad(L)) + 1.0 / std::cos(Rad(L))) / Pi) / 2.0 * World;
}

void PixelToLatLon(double X, double Y, double Zoom, double& Lat, double& Lon)
{
	const double World = TileSize * std::pow(2.0, Zoom);
	Lon = X / World * 360.0 - 180.0;
	Lat = Deg(std::atan(std::sinh(Pi * (1.0 - 2.0 * Y / World))));
}

double SnapKm(double V) { return std::nearbyint(V / 1000.0) * 1000.0; }

std::string GridRef(double E, double N)
{
	if (!InGrid(E, N)) return std::string();
	// The 500 km square, then the 100 km square in it (bake.py square_origin, backwards).
	const int E100 = int(E / 100000), N100 = int(N / 100000);
	const int A = (E100 / 5 + 2) + (3 - N100 / 5) * 5;	   // first letter: 500 km squares from S (false origin)
	const int B = (E100 % 5) + (4 - N100 % 5) * 5;
	if (A < 0 || A >= 25 || B < 0 || B >= 25) return std::string();
	char Buf[32];
	std::snprintf(Buf, sizeof Buf, "%c%c %05d %05d", Letters[A], Letters[B], int(E) % 100000, int(N) % 100000);
	return Buf;
}

bool ParseGridRef(const std::string& Text, double& E, double& N)
{
	std::string L, D;
	for (char C : Text)
	{
		if (C == ' ' || C == '\t') continue;
		if (std::isalpha((unsigned char)C))
		{
			if (!D.empty() || L.size() >= 2) return false;
			L += char(std::toupper((unsigned char)C));
		}
		else if (std::isdigit((unsigned char)C))
		{
			if (L.size() != 2) return false;
			D += C;
		}
		else
			return false;
	}
	if (L.size() != 2 || D.size() % 2 || D.size() < 2 || D.size() > 10) return false;
	const char* A = std::strchr(Letters, L[0]);
	const char* B = std::strchr(Letters, L[1]);
	if (!A || !B) return false;
	const int a = int(A - Letters), b = int(B - Letters);
	const double E0 = ((a % 5) - 2) * 500000.0 + (b % 5) * 100000.0, N0 = (3 - a / 5) * 500000.0 + (4 - b / 5) * 100000.0;
	const size_t K = D.size() / 2;
	const double Unit = std::pow(10.0, 5 - int(K));
	E = E0 + (std::stod(D.substr(0, K)) + 0.5) * Unit;
	N = N0 + (std::stod(D.substr(K)) + 0.5) * Unit;
	return true;
}

FSquare RealSquare(double Ec, double Nc, double SizeM, double Shorten)
{
	const double H = SizeM / 2.0 / (Shorten > 0 ? Shorten : 1.0);
	const double Es[4] = {Ec - H, Ec + H, Ec + H, Ec - H}, Ns[4] = {Nc - H, Nc - H, Nc + H, Nc + H};
	FSquare S;
	for (int I = 0; I < 4; ++I) OsgbToWgs(Es[I], Ns[I], S.Lat[I], S.Lon[I]);
	return S;
}
}	// namespace MapPicker
}	// namespace DeadIronSim
