// The lying snow, the marks in it and in the mud, and the rain running off, drawn by the surfaces' own
// materials (Docs/Weather.md "Lying snow"): Tools/weather/snow_surfaces.py puts the sections below into the
// ground's (M_EstateGround, the rut patch's M_GroundPatch), the yard's blocks and roofs and the trucks' paint
// (M_DIVehiclePaint, M_DIVehicleSurface), between what the material worked out and its outputs.
//
// What they read: MPC_Weather (the depth at five heights SnowB0..SnowB4, Slush, SnowFresh, Wetness, Rain,
// WindX, WindY, Wind, Time) and two render targets ADIWeatherFx keeps (Source/DeadIron/Weather/
// DIWeatherSnow.cpp): RT_DISnowTracks (6.25 cm texels over 64 m, wrapping, fixed to the world: R the snow
// pressed by wheels and boots, G a boot's print in wet mud; Sim/Weather/SnowField.h, the same cells the
// trucks' grip reads) and RT_DISnowCover (the cover picture's 50 cm cells: R the height rain and snow stop
// at, so none lies under a roof, a truck or in the shed; G the wind's drift round what stands in it, 0 where
// not worked out). Where the drift isn't known (beyond 30 m), WindDrift: the wind's ridges and the ground's
// lee, the same sums as Sim/Vehicle/SnowGround.h WindDrift (the sim's, so the trucks sink where it looks deep).
//
// The ground's snow has real depth: Nanite tessellation displaces the tiles by it (Displacement, 120 cm
// full scale) and the rut patch lifts its vertices (World Position Offset); the tracks are hollows in it.
//== NOISE
// The integer hash and value noise the sim's drifts use (SnowGround.h SnowHash01, SnowNoise), bit for bit.
struct FSnowNoise
{
    float H(int2 c)
    {
        uint x = (uint)c.x * 73856093u ^ (uint)c.y * 19349663u;
        x ^= x >> 13;
        x *= 1274126177u;
        x ^= x >> 16;
        return (float)(x & 0xFFFFu) / 65535.0;
    }
    float N(float2 p, float cell)
    {
        float2 q = p / cell;
        float2 ip = floor(q);
        float2 t = q - ip;
        t = t * t * (3.0 - 2.0 * t);
        int2 c = (int2)ip;
        float a = H(c), bb = H(c + int2(1, 0)), cc = H(c + int2(0, 1)), d = H(c + int2(1, 1));
        return lerp(lerp(a, bb, t.x), lerp(cc, d, t.x), t.y);
    }
    float Shape(float n) { return 0.35 + 1.3 * n + (n > 0.7 ? 0.5 * (n - 0.7) / 0.3 : 0.0); }
    // SnowGround.h WindDrift: m metres (world x, y / 100), w (towards x, y, how hard 0..1), nl the level part of
    // the unit normal.
    float Drift(float2 m, float3 w, float2 nl)
    {
        float still = Shape(0.65 * N(m, 12.0) + 0.35 * N(m + float2(41.0, -17.0), 4.0));
        if (w.z <= 0.0) return still;
        float u = (m.x * w.x + m.y * w.y) * 0.4, v = -m.x * w.y + m.y * w.x;
        float blown = Shape(0.65 * N(float2(u, v), 12.0) + 0.35 * N(float2(u + 41.0, v - 17.0), 4.0));
        blown *= 1.0 + clamp(dot(nl, w.xy) * 4.0, -0.6, 0.8);
        return clamp(lerp(still, blown, saturate(w.z)), 0.2, 2.6);
    }
};
//== STATE
// In: WP (world position, cm), Eye (the camera), N (the vertex's world normal), Bands (SnowB0..3), B4, Wind
// (WindX, WindY, how hard it drifts 0..1: (MPC Wind - 0.3) / 1.5), Kind (0 ground, 1 a building or a block, 2 a truck), Tracks, Cover (the render
// targets). Out: x how far snow covers it 0..1, y its depth (cm, the displacement), z how packed (0..1), w a
// boot's print in the mud (0..1). Works in the vertex shader too (no derivatives, level 0 samples).
//@noise
FSnowNoise S;
float4 res = float4(0.0, 0.0, 0.0, 0.0);
float2 off = abs(WP.xy - Eye.xy);
float far = max(off.x, off.y);
// The marks: within 28 m of the camera (the tracks' 64 m square, its edges kept clear).
float near = 1.0 - smoothstep(2500.0, 2800.0, far);
float4 tr = float4(0.0, 0.0, 0.0, 0.0);
if (near > 0.0) tr = Tracks.SampleLevel(TracksSampler, frac(WP.xy / 6400.0), 0);
res.w = tr.g * near * (Kind < 0.5 ? 1.0 : 0.0);
// The depth at this height.
float h = WP.z / 100.0;
float f = clamp(h / 120.0, 0.0, 3.999);
int i = (int)f;
float b[5] = {Bands.x, Bands.y, Bands.z, Bands.w, B4};
float depth = lerp(b[i], b[i + 1], f - i);
if (depth < 0.002) return res;
// Drifted: round what stands in the wind where the cover picture's drifts are worked out, else the wind's.
// The cover picture's four nearest cells blended (a cell's stop height turned into how open it leaves this
// point first, so a roof's edge ramps over 50 cm rather than stepping); the known drifts blended the same,
// eased into the wind's where they run out.
float drift = S.Drift(WP.xy / 100.0, Wind, N.xy);
float openSky = 1.0;
if (far < 3100.0)
{
    float2 q = WP.xy / 50.0 - 0.5;
    int2 c0 = (int2)floor(q);
    float2 t = q - floor(q);
    float keep = 0.0, known = 0.0, kw = 0.0;
    for (int k = 0; k < 4; ++k)
    {
        int2 o = int2(k & 1, k >> 1);
        int2 c = ((c0 + o) % 128 + 128) % 128;
        float w = (o.x == 1 ? t.x : 1.0 - t.x) * (o.y == 1 ? t.y : 1.0 - t.y);
        float4 cv = Cover.Load(int3(c, 0));
        keep += w * saturate(1.0 - (cv.r - WP.z - 20.0) / 40.0);
        if (cv.g > 0.1)
        {
            known += w * cv.g;
            kw += w;
        }
    }
    openSky = keep;
    if (kw > 0.0) drift = lerp(drift, known / kw, saturate(kw * 2.0));
}
depth *= drift;
// None under cover (a roof over it, a truck over the ground), thinning in near the edge.
depth *= openSky;
// Pressed by the wheels and boots: packed, a quarter as deep.
float packed = tr.r * near;
depth *= 1.0 - 0.75 * packed;
// What faces the sky; deeper snow covers steeper faces. Thin snow lies in patches.
float slope = lerp(0.8, 0.4, saturate(depth / 0.3));
float face = smoothstep(slope, slope + 0.15, N.z);
float2 m = WP.xy / 100.0;
float patch = S.N(m, 0.7) * 0.6 + S.N(m, 0.23) * 0.4;
float cover = saturate((depth * 100.0 - 0.3 - patch * 1.5) / 2.5) * face;
res.x = cover;
res.y = depth * 100.0 * face;
res.z = packed;
return res;
//== LOOK
// In: State (STATE's), Base, Rough (the surface's own), WP, Eye, N (vertex world normal), Slush, Fresh, Wetness,
// Rain, Time, Kind, Tracks. Out: the base colour; Rough (roughness) and NrmW (a world normal for the snow,
// the prints and the runoff) and Amt (how much of NrmW to take) as extra outputs.
//@noise
FSnowNoise S;
float3 col = Base;
Rough = RoughIn;
NrmW = float3(0.0, 0.0, 1.0);
Amt = 0.0;
float2 off = abs(WP.xy - Eye.xy);
float near = 1.0 - smoothstep(2500.0, 2800.0, max(off.x, off.y));
// The marks' slopes, from the texels either side (6.25 cm).
float2 uv = frac(WP.xy / 6400.0);
float e = 1.0 / 1024.0;
float4 tx0 = Tracks.SampleLevel(TracksSampler, uv - float2(e, 0.0), 0), tx1 = Tracks.SampleLevel(TracksSampler, uv + float2(e, 0.0), 0);
float4 ty0 = Tracks.SampleLevel(TracksSampler, uv - float2(0.0, e), 0), ty1 = Tracks.SampleLevel(TracksSampler, uv + float2(0.0, e), 0);
// Rain running off: thin sheets of water creeping down slopes and down the trucks' and walls' sides,
// rippled, in the rain and while it drains (Wetness). Down the slope on the ground; straight down a wall.
float wet = saturate(Rain * 1.5) * saturate((Wetness - 0.2) / 0.5);
if (wet > 0.0 && State.x < 0.5)
{
    float2 lvl = N.xy;
    float steep = length(lvl);
    float2 p, flow;
    if (N.z > 0.5)
    {
        flow = steep > 0.02 ? -lvl / steep : float2(0.0, 1.0);
        p = WP.xy;
    }
    else
    {
        float2 across = steep > 0.01 ? float2(-lvl.y, lvl.x) / steep : float2(1.0, 0.0);
        p = float2(dot(WP.xy, across), WP.z);
        flow = float2(0.0, -1.0);
    }
    float speed = N.z > 0.5 ? 40.0 * saturate(steep * 4.0) : 60.0;
    float along = dot(p, flow), side = dot(p, float2(-flow.y, flow.x));
    // Two phases of the same streaked noise sliding along the flow, crossfaded (a flow map's trick).
    float ph = frac(Time * 0.25);
    float r0 = S.N(float2(along - (ph) * speed * 4.0, side * 4.0), 9.0);
    float r1 = S.N(float2(along - (ph + 0.5) * speed * 4.0 + 17.0, side * 4.0 + 5.0), 9.0);
    float k = abs(ph * 2.0 - 1.0);
    float rill = lerp(r0, r1, k);
    float sheet = wet * (N.z > 0.5 ? saturate(steep * 6.0) : 1.0) * smoothstep(0.45, 0.8, rill);
    col *= 1.0 - 0.22 * sheet;
    Rough = lerp(Rough, 0.04, sheet);
    float g = (rill - 0.5) * 0.25 * sheet;
    NrmW = normalize(float3(-flow.x * g, -flow.y * g, 1.0));
    Amt = sheet * (N.z > 0.5 ? 1.0 : 0.0);
}
// A boot's print in wet mud: darker, glossier, its rim catching the light.
float pr = State.w * saturate((Wetness - 0.15) / 0.4);
if (pr > 0.0 && State.x < 0.5)
{
    col *= 1.0 - 0.3 * pr;
    Rough = lerp(Rough, 0.25, pr * 0.7);
    float2 gm = float2(tx1.g - tx0.g, ty1.g - ty0.g) * 2.5;
    NrmW = normalize(float3(gm, 1.0));
    Amt = max(Amt, saturate(pr * 2.0));
}
if (State.x <= 0.0) return col;
// The snow: clean white, greyer where packed and in slush; fresh snow glitters a little.
float packed = State.z;
float3 snow = lerp(float3(0.86, 0.88, 0.92), float3(0.58, 0.57, 0.55), saturate(max(packed * 0.6, Slush * 0.45)));
float glint = step(0.985, S.N(WP.xy * 7.0, 1.0)) * saturate(Fresh * 20.0) * (1.0 - packed);
snow += glint * 0.25;
// Pressed hollows a little cooler (the sky in them, as in real prints).
snow *= lerp(float3(1.0, 1.0, 1.0), float3(0.9, 0.95, 1.04), packed);
// Its surface: the tracks' walls (the snow's depth falls off where it's pressed) and a soft wind-blown ripple.
float depth = State.y;
float2 gs = -float2(tx1.r - tx0.r, ty1.r - ty0.r) * near * depth * 0.75 / 12.5;
// (A wall tilted no more than about 35 degrees: steeper and the hollows go black under an overcast sky.)
float gl = length(gs);
if (gl > 0.7) gs *= 0.7 / gl;
float2 m = WP.xy / 100.0;
float rip = (S.N(m * 3.0, 1.0) - 0.5) * 0.08 * (1.0 - packed);
float3 sn = normalize(float3(gs + rip, 1.0));
float c = State.x;
NrmW = normalize(lerp(NrmW, sn, c));
Amt = lerp(Amt, 1.0, c);
Rough = lerp(Rough, lerp(0.62, 0.45, max(packed, Slush)), c);
return lerp(col, snow, c);
