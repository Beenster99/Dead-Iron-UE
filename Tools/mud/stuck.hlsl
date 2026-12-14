// Mud stuck on walls, posts and buildings: M_MudStuck's custom node (Tools/ue_build_mud.py; Docs/Mud.md, "Where it
// sticks"). A deferred decal (DBuffer: colour, normal, roughness) placed by Mud/DIMudStuck.cpp along the streak a
// bit of mud left where it struck (Sim/Mud/MudStuck.cpp MudStreak): a thin tail from where it struck, thickening to
// its blob where it stopped, flecks thrown on ahead (the person's reference, mud/side_track.png).
// In:  UV    the decal's texture coordinate (U along the streak: 0 its start, 1 past its blob; V across)
//      C     the decal's colour, which carries its state: R thick 0..1, G wet 0..1, B its own seed 0..1,
//            A its box's length over its width (1 a round blot)
//      Mode  0: float4(colour, opacity); 1: float4(tangent-space normal, roughness)
// The box (DIMudStuck::Place), in units of its half width w: x from -A to A along it, y from -1 to 1 across;
// its blob's middle at x = A - 1.6 x 0.625 (FleckReach x its radius), radius 0.625; its tail's start at
// -A + 0.1875 (TailCm = 0.3 x the blob), its half width 0.1875 there.
float A = max(C.a, 1.0);
float seed = C.b;
float thick = saturate(C.r);
float wet = saturate(C.g);
float blobR = 0.625;
float hx = A - 1.6 * blobR;
float sx = -A + 0.1875;
float2 cover = float2(0.0, 0.0);   // x: here, y: (for the normal) the sum at two offsets
float hgt[3];
[unroll]
for (int k = 0; k < 3; ++k)
{
    float2 o = k == 0 ? float2(0.0, 0.0) : (k == 1 ? float2(0.04, 0.0) : float2(0.0, 0.04));
    float x = (UV.x * 2.0 - 1.0) * A + o.x;
    float y = (UV.y * 2.0 - 1.0) + o.y;
    // Ragged edges: a little value noise, its own per splat.
    float2 q = float2(x, y) * 3.1 + seed * 37.0;
    float2 i = floor(q);
    float2 f = frac(q);
    f = f * f * (3.0 - 2.0 * f);
    float h00 = frac(sin(dot(i, float2(12.9898, 78.233))) * 43758.5453);
    float h10 = frac(sin(dot(i + float2(1.0, 0.0), float2(12.9898, 78.233))) * 43758.5453);
    float h01 = frac(sin(dot(i + float2(0.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
    float h11 = frac(sin(dot(i + float2(1.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
    float nz = lerp(lerp(h00, h10, f.x), lerp(h01, h11, f.x), f.y);
    // Its blob, where it stopped.
    float db = length(float2(x - hx, y)) / blobR;
    // Its tail: from where it struck to its blob, thickening; a little wavy as wet mud slides.
    float t = saturate((x - sx) / max(0.001, hx - sx));
    float tw = lerp(0.1875, 0.44, t * t);
    float wav = sin(x * 2.3 + seed * 20.0) * 0.04;
    float dt = (x >= sx - 0.1 && x <= hx) ? abs(y - wav) / tw : 9.0;
    float d = min(db, dt) + (nz - 0.5) * 0.45;
    float body = 1.0 - smoothstep(0.78, 1.0, d);
    // Thinner mud along the tail than in the blob.
    body *= dt < db ? lerp(0.55, 0.9, t) : 1.0;
    // Flecks thrown on ahead of it and round it: small drops in cells, only near its blob.
    float2 cq = float2(x, y) * 4.0 + seed * 13.0;
    float2 ci = floor(cq);
    float hc = frac(sin(dot(ci, float2(41.3, 289.1))) * 15731.743);
    float2 cc = ci + 0.25 + 0.5 * float2(frac(hc * 7.1), frac(hc * 13.7));
    float fr = 0.12 + 0.14 * frac(hc * 3.3);
    float nearB = 1.0 - saturate((length(float2(x - hx - 0.3, y)) - blobR) / 1.0);
    float fleck = (hc > 0.82 ? 1.0 - smoothstep(fr * 0.7, fr, length(cq - cc)) : 0.0) * nearB * step(1.0, db);
    float c = max(body, fleck * 0.8);
    hgt[k] = c * (0.6 + 0.4 * nz);
    if (k == 0) cover.x = c;
}
float op = saturate(cover.x * (0.35 + 0.9 * thick));
// Wet: dark, glossy peat-brown; drying to a pale, dull crust (as her coat: mud_tint.hlsl's ends).
float3 wetCol = float3(0.060, 0.046, 0.032);
float3 dryCol = float3(0.30, 0.25, 0.19);
float3 col = lerp(dryCol, wetCol, wet);
col *= lerp(0.85, 1.1, hgt[0]);
float rough = lerp(0.92, 0.38, wet);
if (Mode < 0.5)
{
    return float4(col, op);
}
// Its relief: the slope of its height, crust raised off the face (stronger where thick).
float sc = 1.5 * (0.4 + thick);
float3 nrm = normalize(float3(-(hgt[1] - hgt[0]) / 0.04 * 0.05 * sc, -(hgt[2] - hgt[0]) / 0.04 * 0.05 * sc, 1.0));
return float4(nrm, rough);
