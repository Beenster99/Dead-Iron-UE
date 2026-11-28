// Small double-precision vector and quaternion maths for the truck sim.
//
// Plain C++17, no Unreal types, so the sim builds in SimTest and in the game alike. It keeps Dead
// Iron's frame so the port can be checked line by line against src/sim/vehicle.ts: metres, +Y up,
// -Z forward, +X right (right-handed). The truck actor converts to and from Unreal's frame at the
// boundary (Unreal: centimetres, +Z up, +X forward, left-handed).
//
// The operations are written exactly as three.js 0.186 writes them (Vector3.applyQuaternion,
// Quaternion.setFromAxisAngle, multiplyQuaternions, normalize), so that the C++ sim follows the
// TypeScript one to the last few bits and the recorded traces can be matched closely.
#pragma once

#include <cmath>

namespace DeadIronSim
{
constexpr double Pi = 3.14159265358979323846;

// Dead Iron's clamp is Math.min(hi, Math.max(lo, v)).
inline double Clamp(double V, double Lo, double Hi) { return std::fmin(Hi, std::fmax(Lo, V)); }
inline double Lerp(double A, double B, double T) { return A + (B - A) * T; }
inline double Sign(double V) { return V > 0.0 ? 1.0 : (V < 0.0 ? -1.0 : 0.0); }
inline double Len2(double X, double Y) { return std::sqrt(X * X + Y * Y); }
inline double Len3(double X, double Y, double Z) { return std::sqrt(X * X + Y * Y + Z * Z); }

struct Quat;

struct V3
{
	double x = 0.0, y = 0.0, z = 0.0;
	constexpr V3() = default;
	constexpr V3(double X, double Y, double Z) : x(X), y(Y), z(Z) {}
	V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
	V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
	V3 operator-() const { return {-x, -y, -z}; }
	V3 operator*(double s) const { return {x * s, y * s, z * s}; }
	V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
	V3& operator-=(const V3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
	// (three.js multiplyScalar / addScaledVector: one product per component, then the sum.)
	V3& AddScaled(const V3& o, double s) { x += o.x * s; y += o.y * s; z += o.z * s; return *this; }
	double Dot(const V3& o) const { return x * o.x + y * o.y + z * o.z; }
	// three.js crossVectors(this, o).
	V3 Cross(const V3& o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
	double Length() const { return std::sqrt(x * x + y * y + z * z); }
	double LengthSq() const { return x * x + y * y + z * z; }
	// three.js normalize(): divided by the length, or by 1 when it is 0.
	V3 Normalized() const
	{
		const double l = Length();
		const double d = l != 0.0 ? l : 1.0;
		return {x / d, y / d, z / d};
	}
	inline V3 Rotated(const Quat& q) const;
};

struct Quat
{
	double x = 0.0, y = 0.0, z = 0.0, w = 1.0;
	constexpr Quat() = default;
	constexpr Quat(double X, double Y, double Z, double W) : x(X), y(Y), z(Z), w(W) {}

	static Quat FromAxisAngle(const V3& axis, double angle)
	{
		const double half = angle / 2.0, s = std::sin(half);
		return {axis.x * s, axis.y * s, axis.z * s, std::cos(half)};
	}
	// three.js multiplyQuaternions(a, b): a then... (a * b).
	static Quat Mul(const Quat& a, const Quat& b)
	{
		return {a.x * b.w + a.w * b.x + a.y * b.z - a.z * b.y,
				a.y * b.w + a.w * b.y + a.z * b.x - a.x * b.z,
				a.z * b.w + a.w * b.z + a.x * b.y - a.y * b.x,
				a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
	}
	Quat Conjugate() const { return {-x, -y, -z, w}; }
	Quat Normalized() const
	{
		double l = std::sqrt(x * x + y * y + z * z + w * w);
		if (l == 0.0) return {0, 0, 0, 1};
		l = 1.0 / l;
		return {x * l, y * l, z * l, w * l};
	}
};

// three.js Vector3.applyQuaternion (q of unit length).
inline V3 V3::Rotated(const Quat& q) const
{
	const double tx = 2 * (q.y * z - q.z * y);
	const double ty = 2 * (q.z * x - q.x * z);
	const double tz = 2 * (q.x * y - q.y * x);
	return {x + q.w * tx + q.y * tz - q.z * ty, y + q.w * ty + q.z * tx - q.x * tz, z + q.w * tz + q.x * ty - q.y * tx};
}
} // namespace DeadIronSim
