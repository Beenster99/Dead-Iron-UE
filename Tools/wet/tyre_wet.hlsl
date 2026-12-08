// A wheel's wet (Docs/Wet.md, "Wheels"): read by wet.hlsl's STATE in place of the level wet line.
// (Written to compile as C++ too (the retired SimTest/Mud/mud_look_test.cpp) through SimTest/VehicleLook/hlsl_shim.h: keep to what both
// languages share, as Tools/mud/mud_look.hlsl says.)
// A wheel's wet (tyre and rim alike; -1 for any other part). A wheel turns, so the water that reached
// any of it has been all round it: the whole wheel is wet, then dries in patches (the tread's crown and
// the rim's face first, the hollows last), with runs down it while she stands. Rain wets it all too.
// In: P (part frame, cm), Plane (her up, 10-13), Line (cm, 14), Wet (15), Rain (16), Whl (35).
if (Whl < 0.5) return -1.0;
float3 up = float3(Plane.x, Plane.y, Plane.z);
float soak = (Line > 0.0 && Wet > 0.0) ? sqrt(saturate(Wet)) : 0.0;
float r = saturate(Rain);
float most = max(soak, r);
if (most <= 0.0) return 0.0;
struct FTyreNoise
{
	float H(float3 p) { return frac(sin(dot(p, float3(12.9898, 78.233, 37.719))) * 43758.5453); }
	float N(float3 x)
	{
		float3 i = float3(floor(x.x), floor(x.y), floor(x.z));
		float3 g = float3(x.x - i.x, x.y - i.y, x.z - i.z);
		g = g * g * (float3(3.0, 3.0, 3.0) - g * 2.0);
		float a = lerp(lerp(H(i), H(i + float3(1.0, 0.0, 0.0)), g.x), lerp(H(i + float3(0.0, 1.0, 0.0)), H(i + float3(1.0, 1.0, 0.0)), g.x), g.y);
		float c = lerp(lerp(H(i + float3(0.0, 0.0, 1.0)), H(i + float3(1.0, 0.0, 1.0)), g.x), lerp(H(i + float3(0.0, 1.0, 1.0)), H(i + float3(1.0, 1.0, 1.0)), g.x), g.y);
		return lerp(a, c, g.z);
	}
};
FTyreNoise T;
// Where it dries first (high) and last (low): blotches across the tread and the rim, and the fine
// tread blocks' hollows holding water longest.
float blotch = T.N(P * 0.07) * 0.6 + T.N(P * 0.21 + float3(3.3, 3.3, 3.3)) * 0.3 + T.N(P * 0.9 + float3(1.1, 1.1, 1.1)) * 0.1;
blotch = saturate((blotch - 0.5) * 2.2 + 0.5);
float3 upn = dot(up, up) > 0.25 ? normalize(up) : float3(0.0, 0.0, 1.0);
float3 sd = cross(upn, abs(upn.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0));
float s = dot(P, normalize(sd));
float run = frac(sin(floor(s / 1.3) * 91.7 + 3.1) * 43758.5);
run = run * run * run * run;
float w = saturate((most * 1.45 - 0.25 - blotch * 0.6) / 0.18);
w = max(w, saturate(most * 2.2 - 0.3) * run * 0.8);
return max(w * (0.55 + 0.45 * most), r * 0.85);
