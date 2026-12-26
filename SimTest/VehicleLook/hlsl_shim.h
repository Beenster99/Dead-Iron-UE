// Just enough HLSL in C++ to compile and run Tools/vehicle_look/*.hlsl node bodies in a test: the
// types (no swizzles beyond one component), their arithmetic, and the intrinsics the bodies use.
#pragma once

#include <cmath>

namespace HlslShim
{
struct float2
{
	float x = 0, y = 0;
	float2() = default;
	float2(double X, double Y) : x(float(X)), y(float(Y)) {}
};
struct float3
{
	float x = 0, y = 0, z = 0;
	float3() = default;
	float3(double X, double Y, double Z) : x(float(X)), y(float(Y)), z(float(Z)) {}
};
struct float4
{
	float x = 0, y = 0, z = 0, w = 0;
	float4() = default;
	float4(double X, double Y, double Z, double W) : x(float(X)), y(float(Y)), z(float(Z)), w(float(W)) {}
};
inline float3 operator+(float3 a, float3 b) { return float3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline float3 operator-(float3 a, float3 b) { return float3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline float3 operator-(float3 a) { return float3(-a.x, -a.y, -a.z); }
inline float3 operator*(float3 a, float3 b) { return float3(a.x * b.x, a.y * b.y, a.z * b.z); }
inline float3 operator*(float3 a, double s) { return float3(a.x * s, a.y * s, a.z * s); }
inline float3 operator*(double s, float3 a) { return a * s; }
inline float3 operator/(float3 a, double s) { return float3(a.x / s, a.y / s, a.z / s); }
inline float3 operator+(float3 a, double s) { return float3(a.x + s, a.y + s, a.z + s); }
inline float3& operator+=(float3& a, float3 b) { return a = a + b; }
inline float3& operator*=(float3& a, float3 b) { return a = a * b; }
inline float3& operator*=(float3& a, double s) { return a = a * s; }
inline float4 operator+(float4 a, float4 b) { return float4(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w); }
inline float4 operator*(float4 a, double s) { return float4(a.x * s, a.y * s, a.z * s, a.w * s); }
inline float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(float3 a) { return std::sqrt(dot(a, a)); }
inline float3 cross(float3 a, float3 b) { return float3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline float3 normalize(float3 a) { return a / std::fmax(length(a), 1e-30f); }
inline float saturate(double v) { return float(v < 0 ? 0 : (v > 1 ? 1 : v)); }
inline float clamp(double v, double lo, double hi) { return float(v < lo ? lo : (v > hi ? hi : v)); }
inline float max(double a, double b) { return float(a > b ? a : b); }
inline float min(double a, double b) { return float(a < b ? a : b); }
inline float abs(double a) { return float(std::fabs(a)); }
inline float log(double a) { return float(std::log(a)); }
inline float exp(double a) { return float(std::exp(a)); }
inline float sqrt(double a) { return float(std::sqrt(a)); }
inline float sin(double a) { return float(std::sin(a)); }
inline float cos(double a) { return float(std::cos(a)); }
inline float atan2(double y, double x) { return float(std::atan2(y, x)); }
inline float floor(double a) { return float(std::floor(a)); }
inline float frac(double a) { return float(a - std::floor(a)); }
inline float lerp(double a, double b, double t) { return float(a + (b - a) * t); }
inline float3 lerp(float3 a, float3 b, double t) { return a + (b - a) * t; }
inline float smoothstep(double a, double b, double x)
{
	const float t = saturate((x - a) / (b - a));
	return t * t * (3.0f - 2.0f * t);
}
// A pixel's footprint: the test sets how many cm of the part one pixel covers.
inline float& PixelCm()
{
	static float Cm = 0.05f;
	return Cm;
}
inline float3 fwidth(float3) { return float3(PixelCm(), PixelCm(), 0.0); }
} // namespace HlslShim
