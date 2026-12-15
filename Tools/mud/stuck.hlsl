// Mud stuck on walls, posts and buildings: M_MudStuck's custom node (Tools/ue_build_mud.py; Docs/Mud.md, "Where it
// sticks"). A deferred decal (DBuffer: colour, normal, roughness) placed by Mud/DIMudStuck.cpp along the streak a
// bit of mud left where it struck (Sim/Mud/MudStuck.cpp MudStreak): a tail from a point where it struck, widening
// to its blob where it stopped, flecks thrown on ahead (the person's reference, mud/side_track.png: lines radiating
// from the wheel, drops at their far ends).
// In:  UV    the decal's texture coordinate (U along the streak: 0 its start, 1 past its blob; V across)
//      C     the decal's colour, which carries its state: R thick 0..1, G wet 0..1, B its own seed 0..1,
//            A its box's length over its width (1 a round blot)
//      Mode  0: float4(colour, opacity); 1: float4(tangent-space normal, roughness)
//      WP    the pixel's world position, camera-relative (cm); Ax the decal box's X axis in the world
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
// (A pixel's size in the box's units: edges a pixel soft at any distance, not stair-stepped or shimmering.)
float px = max(fwidth(UV.x) * 2.0 * A, fwidth(UV.y) * 2.0);
float cover0 = 0.0;
float hgt[3];
[unroll]
for (int k = 0; k < 3; ++k)
{
    float2 o = k == 0 ? float2(0.0, 0.0) : (k == 1 ? float2(0.04, 0.0) : float2(0.0, 0.04));
    float x = (UV.x * 2.0 - 1.0) * A + o.x;
    float y = (UV.y * 2.0 - 1.0) + o.y;
    // Value noise (its own per splat): n1 coarse along it (the tail's width and wander), n2 its ragged edges,
    // n3 stretched along it (striations: mud dragged over the face leaves lines of thicker and thinner).
    float n1 = 0.0;
    float n2 = 0.0;
    float n3 = 0.0;
    [unroll]
    for (int j = 0; j < 3; ++j)
    {
        float2 q = j == 0 ? float2(x * 1.3, seed * 17.0) : (j == 1 ? float2(x, y) * 5.3 + seed * 37.0 : float2(x * 0.7, y * 9.0) + seed * 53.0);
        float2 i = floor(q);
        float2 f = frac(q);
        f = f * f * (3.0 - 2.0 * f);
        float h00 = frac(sin(dot(i, float2(12.9898, 78.233))) * 43758.5453);
        float h10 = frac(sin(dot(i + float2(1.0, 0.0), float2(12.9898, 78.233))) * 43758.5453);
        float h01 = frac(sin(dot(i + float2(0.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
        float h11 = frac(sin(dot(i + float2(1.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
        float v = lerp(lerp(h00, h10, f.x), lerp(h01, h11, f.x), f.y);
        if (j == 0) n1 = v;
        else if (j == 1) n2 = v;
        else n3 = v;
    }
    // Its blob, where it stopped: lobed, not round (wet mud spreads unevenly as it lands).
    float2 bq = float2(x - hx, y);
    float ang = atan2(bq.y, bq.x);
    float lobes = 1.0 + 0.16 * sin(ang * 3.0 + seed * 31.0) + 0.1 * sin(ang * 5.0 + seed * 17.0);
    float db = length(bq) / (blobR * lobes);
    // Its tail, from where it struck to its blob: a point, thin and broken where it first touched, thickening as
    // the mud piled up ahead of the slide; its width wanders (n1) and its line wavers a little, as wet mud slides.
    float t = saturate((x - sx) / max(0.001, hx - sx));
    // (Wide where it meets the blob, about half the blob's width, tapering hard back to a point where it
    // struck: never one thickness of line.)
    // (Each its own taper and width, from its seed: some thin and needle-like, some fat and stubby.)
    float tw = lerp(0.025, lerp(0.2, 0.42, frac(seed * 9.13)), pow(t, lerp(1.1, 2.6, frac(seed * 5.71)))) * lerp(0.7, 1.3, n1);
    float wav = (n1 - 0.5) * 0.25 * (1.0 - t);
    float dt = (x >= sx - 0.1 && x <= hx) ? abs(y - wav) / max(0.02, tw) : 9.0;
    float d = min(db, dt) + (n2 - 0.5) * 0.5;
    float edge = max(0.06, px * 1.5);
    float body = 1.0 - smoothstep(1.0 - edge, 1.0, d);
    // Along the tail: striations, and toward where it struck it breaks into drops (the thin smear dries first).
    if (dt < db)
    {
        body *= lerp(0.75, 1.0, smoothstep(0.25, 0.75, n3)) * lerp(0.55, 0.95, t);
        body *= smoothstep(0.08, 0.3, t + (n2 - 0.5) * 0.4);
    }
    // Side drips: a thin line or two beside the tail, dragged from the blob's edge (some splats only).
    float side = 0.0;
    if (frac(seed * 7.3) > 0.45 && x > sx && x < hx)
    {
        float off = (0.55 + 0.3 * frac(seed * 3.1)) * (frac(seed * 11.0) > 0.5 ? 1.0 : -1.0) * (tw + 0.15);
        float lw = 0.03 + 0.04 * n1;
        float ls = 1.0 - smoothstep(lw, lw + max(0.02, px), abs(y - off - wav));
        side = ls * smoothstep(0.35, 0.8, t) * smoothstep(0.2, 0.5, n3) * 0.7;
    }
    // Flecks thrown on ahead of it and round it: small drops in cells, only near its blob.
    float2 cq = float2(x, y) * 4.0 + seed * 13.0;
    float2 ci = floor(cq);
    float hc = frac(sin(dot(ci, float2(41.3, 289.1))) * 15731.743);
    float2 cc = ci + 0.25 + 0.5 * float2(frac(hc * 7.1), frac(hc * 13.7));
    float fr = 0.1 + 0.14 * frac(hc * 3.3);
    float nearB = 1.0 - saturate((length(float2(x - hx - 0.3, y)) - blobR) / 1.0);
    float fleck = (hc > 0.72 ? 1.0 - smoothstep(fr - max(0.02, px * 4.0), fr, length(cq - cc)) : 0.0) * nearB * step(1.0, db);
    float c = max(max(body, side), fleck * 0.8);
    hgt[k] = c * (0.6 + 0.4 * n2) * (dt < db ? lerp(0.6, 1.0, n3) : 1.0);
    if (k == 0) cover0 = c;
}
float op = saturate(cover0 * (0.45 + 0.8 * thick));
// Only on faces looking out the way its box was laid (0.17.0): a decal draws on everything inside its box, and on
// a truck its box is a few cm deep, so it drew black, stair-stepped bars on the faces across it (a door's edge,
// hinges, a toolbox's lip) and its blob through her door onto her dash. The face here, from how the camera-
// relative world position (WP) changes across the screen, turned toward the eye; Ax its box's own X (into the
// face it was laid on), in the world. (No inputs, none: as before.)
{
    float3 fn = cross(ddx(WP), ddy(WP));
    float fl = length(fn);
    if (fl > 1e-10 && dot(Ax, Ax) > 1e-6)
    {
        fn /= fl;
        if (dot(fn, -WP) < 0.0) fn = -fn;
        op *= smoothstep(0.35, 0.7, dot(fn, -normalize(Ax)));
    }
}
// Wet: dark, glossy peat-brown; drying to a dull crust (lighter, not pale: 0.17.0's pale rims read as rust).
// (Wet mud on a painted panel reads dark against it from 6 m: the 0.17.0 fans read khaki, near the paint.)
float3 wetCol = float3(0.045, 0.031, 0.019);
float3 dryCol = float3(0.15, 0.110, 0.072); // (still darker than her paint: 0.17.0's fans read tan on the Gunner's green)
float3 col = lerp(dryCol, wetCol, wet);
col *= lerp(0.85, 1.1, hgt[0]);
float rough = lerp(0.92, 0.72, wet); // (wet, a dull sheen: at 0.5 the sun off it read pale khaki on her side)
if (Mode < 0.5)
{
    return float4(col, op);
}
// Its relief: the slope of its height, crust raised off the face (stronger where thick).
float sc = 1.5 * (0.4 + thick);
float3 nrm = normalize(float3(-(hgt[1] - hgt[0]) / 0.04 * 0.05 * sc, -(hgt[2] - hgt[0]) / 0.04 * 0.05 * sc, 1.0));
return float4(nrm, rough);
