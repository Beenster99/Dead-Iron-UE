// Rain on a truck's windscreen and her wipers clearing it (Docs/CabLightsWipers.md): the body of a custom node
// in M_DIVehicle_Glass (Tools/ue_build_vehicle_materials.py). Drops in two sizes on the glass's plane, each
// landing a while after a blade last went over its spot, so the wipers sweep clean fans that fill again.
// Vehicle/DITruckCab sets the parameters on each pane's instance; with none set (ScreenRain 0) glass is as it was.
//
// Inputs (the pane's own frame, cm: LocalPosition):
//   P      the pixel              N     its normal (unit)
//   Rain   ScreenRain: water on the screen (0 dry .. 1 streaming)
//   Fill   ScreenFill: seconds for drops to cover a wiped patch again
//   W0P W0D W0S W0C, W1P W1D W1S W1C   up to two wipers over this pane:
//          P (spindle xyz, w reach)   D (parked way, unit; w the blade's near end from the spindle)
//          S (the way it swings to, square to D; w the swing, radians)   C (x s into its stroke, y the stroke's
//          s, z s since it parked, w 1 running)   A reach of 0: no wiper there (or it is off her).
//   Mode   0 the rain (below); 1 the cold (Docs/Weather.md "Snow"): Snow (ScreenSnow, 0..1 snow on the
//          glass, settling where the wipers have not been) and Mist (ScreenMist, 0..1 misted inside)
// Out, mode 0: xyz the drops' tilt of the normal (pane frame), w how much of the pixel is under a drop (0..1).
// Out, mode 1: x how much of the pixel is under snow, y misted, zw 0.
struct FDIScreenRain
{
	float H(float2 c) { return frac(sin(c.x * 127.1 + c.y * 311.7) * 43758.5453); }
	// Seconds since this wiper's blade went over q, or 100000 where it never reaches.
	float Since(float3 q, float4 Wp, float4 Wd, float4 Ws, float4 Wc)
	{
		if (Wp.w <= 0.0) return 100000.0;
		float3 d = q - Wp.xyz;
		float3 ax = cross(Wd.xyz, Ws.xyz);
		if (abs(dot(d, ax)) > 8.0) return 100000.0;
		float a = dot(d, Wd.xyz);
		float b = dot(d, Ws.xyz);
		float r = sqrt(a * a + b * b);
		if (r < Wd.w || r > Wp.w) return 100000.0;
		float phi = atan2(b, a);
		if (phi < -0.03 || phi > Ws.w + 0.03) return 100000.0;
		if (Wc.w < 0.5) return Wc.z;
		// (Its swing is (1 - cos)/2 of the stroke: it passes f going up at t1 and coming back at T - t1.)
		float f = saturate(phi / max(Ws.w, 0.01));
		float t1 = acos(1.0 - 2.0 * f) / 6.2831853 * Wc.y;
		float tau = Wc.x;
		if (tau >= Wc.y - t1) return tau - (Wc.y - t1);
		if (tau >= t1) return tau - t1;
		return tau + t1;
	}
};
FDIScreenRain R;
if (Mode > 0.5)
{
    if (Snow <= 0.001 && Mist <= 0.001) return float4(0.0, 0.0, 0.0, 0.0);
    float sinceS = min(R.Since(P, W0P, W0D, W0S, W0C), R.Since(P, W1P, W1D, W1S, W1C));
    float3 s1 = cross(float3(0.0, 0.0, 1.0), N);
    s1 = dot(s1, s1) > 0.01 ? normalize(s1) : float3(1.0, 0.0, 0.0);
    float2 su = float2(dot(P, s1), dot(P, cross(N, s1)));
    // Flakes landing a while after the blade went by, then a crust where it hasn't been for long.
    float2 sc = floor(su / 0.9);
    float2 sf = su / 0.9 - sc;
    float k1 = R.H(sc + float2(5.0, 11.0)), k2 = R.H(sc + float2(23.0, 2.0));
    float flake = (k2 < Snow * 1.2 && sinceS > k1 * Fill * 2.0) ? saturate((0.38 - length(sf - 0.5)) / 0.1) : 0.0;
    float crust = saturate((Snow - 0.4) * 1.7) * saturate(sinceS / (Fill * 4.0));
    float mist = Mist * (0.85 + 0.15 * R.H(floor(su / 3.0)));
    return float4(max(flake, crust), saturate(mist), 0.0, 0.0);
}
if (Rain <= 0.001) return float4(0.0, 0.0, 0.0, 0.0);
float since = min(R.Since(P, W0P, W0D, W0S, W0C), R.Since(P, W1P, W1D, W1S, W1C));
// The glass's own across and up.
float3 e1 = cross(float3(0.0, 0.0, 1.0), N);
e1 = dot(e1, e1) > 0.01 ? normalize(e1) : float3(1.0, 0.0, 0.0);
float3 e2 = cross(N, e1);
float2 uv = float2(dot(P, e1), dot(P, e2));
float3 bend = float3(0.0, 0.0, 0.0);
float cover = 0.0;
for (int L = 0; L < 2; L++)
{
	float size = L == 0 ? 1.4 : 0.65;
	float2 g = uv / size;
	float2 c = floor(g);
	float2 f = g - c;
	float h1 = R.H(c + float2(17.0 * L, 3.0));
	float h2 = R.H(c + float2(31.7, 5.0 * L + 1.0));
	float h3 = R.H(c + float2(71.3 + L, 9.1));
	// A drop in this cell if the rain is heavy enough for it and it has landed since the blade went by.
	float there = (h2 < Rain * (L == 0 ? 0.55 : 0.8) && since > h1 * Fill) ? 1.0 : 0.0;
	float2 mid = float2(0.25 + 0.5 * h3, 0.25 + 0.5 * frac(h3 * 7.31));
	float rad = (0.14 + 0.16 * frac(h1 * 13.7)) * (L == 0 ? 1.0 : 0.8);
	float2 d = f - mid;
	// (Big drops sag down the glass a little.)
	d.y = d.y * (L == 0 ? 0.8 : 1.0);
	float m = there * saturate((rad - length(d)) / 0.05);
	bend = bend + (e1 * d.x + e2 * d.y) / rad * m * 0.7;
	cover = max(cover, m);
}
return float4(bend, cover);
