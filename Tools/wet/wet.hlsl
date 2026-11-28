// Water's marks on a truck's surface (Docs/Wet.md). Three custom-node bodies, split by Tools/wet/wet_nodes.py
// at the //== lines. Heights in cm in the part's own frame (LocalPosition), so the marks stay put on a
// part as she moves; her up and ground line come in as a plane (WetPlane), so they stay level with her
// body as she climbs out of a ford on a slope. One surface, nothing laid over it: no z-fighting.
//== STATE
// Out: x how wet (0..1), y dirt here (-0.7 washed .. 1 caked), z rain beads (on what faces up), w height (cm).
float on = dot(Plane.xyz, Plane.xyz) > 0.5 ? 1.0 : 0.0;
float h = dot(Plane.xyz, P) - Plane.w;
// The dirt bands, 25 cm each from her ground line, blended between their middles.
float f = clamp(h / 25.0 - 0.5, 0.0, 7.0);
float b[8] = {Lo.x, Lo.y, Lo.z, Lo.w, Hi.x, Hi.y, Hi.z, Hi.w};
int i = min(6, (int)f);
float dirt = lerp(b[i], b[i + 1], f - i) * on;
// Below the line: the water's edge is ragged, and as she dries the wet draws down from the top,
// lingering in runs where water drains down the panel.
float3 up = on > 0.0 ? Plane.xyz : float3(0, 0, 1);
float3 side = normalize(cross(up, abs(up.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0)));
float s = dot(P, side);
float run = frac(sin(floor(s / 1.6) * 91.7 + 3.1) * 43758.5);
run = run * run * run * run * run * run;
float wob = sin(s * 0.11) * 1.5 + sin(s * 0.37 + 1.3) * 0.8;
float keep = 0.15 + 0.85 * saturate(Wet);
float lineNow = Line * keep + Line * (1.0 - keep) * run + wob;
float wet = (on > 0.0 && Wet > 0.0 && Line > 0.0) ? smoothstep(lineNow + 1.5, lineNow - 1.5, h) * sqrt(saturate(Wet)) : 0.0;
// Rain: wet all over, more on what faces the sky, beading there.
float sky = saturate(Nw.z);
float rain = saturate(Rain) * (0.35 + 0.65 * sky) * on;
return float4(max(wet, rain), dirt, saturate(Rain) * sky * on, h);
//== WASHED
// The paint's own grime (or a bare surface's dust) less what the water took off.
return float4(Amount * (1.0 + min(0.0, S.y)), 0, 0, 0);
//== APPLY
// Mode 0: rgb colour, a roughness. Mode 1: metalness in x.
struct FWetNoise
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
FWetNoise W;
float wet = S.x, dirt = S.y, beads = S.z;
float3 col = Look.rgb;
float rough = Look.a;
float metal = Metal;
// Fresh mud: blotchy, splashed thickest low down; pale and matt dry, dark and slick wet.
float blot = W.N(P * 0.08) * 0.65 + W.N(P * 0.31 + 4.7) * 0.35;
float mud = saturate(max(0.0, dirt) * 1.7 - (1.0 - blot) * 0.75);
float3 mudC = lerp(float3(0.16, 0.125, 0.09), float3(0.05, 0.038, 0.026), wet);
col = lerp(col, mudC, mud);
rough = lerp(rough, lerp(0.93, 0.42, wet), mud);
metal = lerp(metal, 0.0, mud);
// Mud flung onto her where it struck (Tools/mud, Docs/Mud.md): Coat is her coat's texel (R thick, G wet,
// B lumpy). Ragged, clumpy edges where globs landed, fine freckles where spray did; a pale film where thin,
// dark and caked where thick, slick and darker still while wet.
float ct = Coat.x * CoatOn;
float grain = W.N(P * 0.55 + 7.1) * 0.6 + W.N(P * 1.9 + 2.3) * 0.4;
float cov = smoothstep(0.05, 0.16, ct + (grain - 0.5) * (0.08 + 0.22 * Coat.z));
float caked = saturate((ct - 0.15) * 1.6);
float3 coatC = lerp(float3(0.27, 0.22, 0.16), float3(0.15, 0.115, 0.08), caked) * (0.8 + 0.4 * grain);
coatC = lerp(coatC, coatC * 0.35, Coat.y);
col = lerp(col, coatC, cov);
rough = lerp(rough, lerp(0.95, 0.35, Coat.y) - 0.1 * grain * Coat.z, cov);
metal = lerp(metal, 0.0, cov);
mud = max(mud, cov);
// Water on it: darker (rough and porous surfaces most, bare metal least), and glossy; rain beads.
float por = saturate(Porous + mud * 0.6) * saturate(rough * 1.3);
col *= 1.0 - wet * (0.12 + 0.45 * por) * (1.0 - 0.6 * metal);
rough = lerp(rough, 0.07, wet * 0.85);
float bead = beads * smoothstep(0.55, 0.8, W.N(P * 0.9 + 1.7));
rough = lerp(rough, 0.02, bead * 0.6);
if (Mode < 0.5) return float4(col, rough);
return float4(metal, 0, 0, 0);
