// Oil on her engine's pieces (Docs/OilLeaks.md). One custom-node body, split by Tools/oil/oil_nodes.py at the
// //== lines. Everything in cm in the piece's own frame (LocalPosition), so the oil stays put on the piece as
// she moves. Leak/DIOilLook sets each piece's runs (up to four capsules, A to B, A the top) and bands (up to
// two, round a joint at a height) from the host's oil (Sim/Leak/OilRuns.h LookOn). One surface, nothing laid
// over it: no z-fighting, no extra draws. With OilOn 0 (every other part, or a clean engine) it is the look
// as it came in.
//== APPLY
// Mode 0: rgb colour, a roughness. Mode 1: metalness in x.
struct FOilNoise
{
	float H(float3 p) { return frac(sin(dot(p, float3(12.9898, 78.233, 37.719))) * 43758.5453); }
	float N(float3 x)
	{
		float3 i = floor(x);
		float3 g = frac(x);
		g = g * g * (3.0 - 2.0 * g);
		float a = lerp(lerp(H(i), H(i + float3(1, 0, 0)), g.x), lerp(H(i + float3(0, 1, 0)), H(i + float3(1, 1, 0)), g.x), g.y);
		float c = lerp(lerp(H(i + float3(0, 0, 1)), H(i + float3(1, 0, 1)), g.x), lerp(H(i + float3(0, 1, 1)), H(i + float3(1, 1, 1)), g.x), g.y);
		return lerp(a, c, g.z);
	}
};
FOilNoise O;
float3 col = Look.rgb;
float rough = Look.a;
float metal = Metal;
if (OilOn > 0.5)
{
	// A ragged edge, as oil runs: wider and narrower down its run, fingers at its foot.
	float wob = O.N(P * 0.18) * 0.6 + O.N(P * 0.55 + 3.3) * 0.4;
	float fresh = 0.0, grime = 0.0;
	float4 As[4] = {A0, A1, A2, A3};
	float4 Bs[4] = {B0, B1, B2, B3};
	float Fs[4] = {F.x, F.y, F.z, F.w};
	float Gs[4] = {G.x, G.y, G.z, G.w};
	for (int k = 0; k < 4; ++k)
	{
		float w0 = As[k].w;
		if (w0 <= 0.0) continue;
		float3 ab = Bs[k].xyz - As[k].xyz;
		float len2 = max(dot(ab, ab), 1e-4);
		float t = saturate(dot(P - As[k].xyz, ab) / len2);
		float d = length(P - (As[k].xyz + ab * t));
		// (It thins as it runs down; the edge is ragged.)
		float w = w0 * (1.0 - 0.45 * t) * (0.75 + 0.5 * wob);
		float inside = smoothstep(w, w * 0.7, d);
		// How far down it this stretch is wet: fresh from its top, grime further (a ragged front too).
		float front = (wob - 0.5) * 0.08;
		fresh = max(fresh, inside * (Fs[k] > 0.001 ? smoothstep(Fs[k] + 0.03, Fs[k] - 0.03, t + front) : 0.0));
		grime = max(grime, inside * (Gs[k] > 0.001 ? smoothstep(Gs[k] + 0.05, Gs[k] - 0.05, t + front) : 0.0));
	}
	float4 Bands[2] = {Band0, Band1};
	for (int b = 0; b < 2; ++b)
	{
		if (Bands[b].y <= 0.0) continue;
		float hd = Bands[b].y * (0.7 + 0.8 * wob);
		float m = smoothstep(hd, hd * 0.6, abs(P.z - Bands[b].x));
		fresh = max(fresh, m * saturate(Bands[b].z * 1.5));
		grime = max(grime, m * saturate(Bands[b].w * 1.5));
	}
	// Old oil: caked, matt, dusty black (it hides the metal under it); a little grain in it.
	float dust = O.N(P * 1.3 + 9.1);
	float3 grimeC = float3(0.035, 0.03, 0.024) * (0.75 + 0.5 * dust);
	col = lerp(col, grimeC, grime * 0.92);
	rough = lerp(rough, 0.9 + 0.08 * dust, grime);
	metal = lerp(metal, 0.0, grime);
	// Fresh oil: a dark amber-brown film, mirror-glossy (it shines like a mirror over grime or metal).
	float3 freshC = col * 0.18 + float3(0.022, 0.014, 0.004);
	col = lerp(col, freshC, fresh * 0.9);
	rough = lerp(rough, 0.06, fresh);
	metal = lerp(metal, metal * 0.4, fresh);
}
if (Mode < 0.5) return float4(col, rough);
return float4(metal, 0, 0, 0);
