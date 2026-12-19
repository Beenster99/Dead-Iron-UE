// M_DISnowCover (Docs/Weather.md "Snow"): the lying snow, drawn over everything at once as a post-process
// on the lit picture (ADIWeatherFx's unbound post-process component, on only while snow lies), so the
// ground, roofs, walls' tops, trees, the trucks' roofs and bonnets and their loads all whiten without
// every material needing its own snow. Built by Tools/ue_build_weather.py from the //== section.
//
// Where it lies: on what faces the sky (deeper snow covers steeper faces), as deep as MPC_Weather's five
// heights say (SnowB0..SnowB4: 0, 120, 240, 360, 480 m), drifted (DriftAt: Sim/Vehicle/SnowGround.h, the
// same hash), patchy while thin; none under cover (the rain's cover picture: under a roof, a truck, in
// the shed) and less near eaves; none on water or anything unlit. Tracks: the rut picture's pressed
// ground (the dig map: wheels sink in snow) shows packed, grey and thinner, filling in as fresh snow falls.
// Thaw greys it to slush. The light it gets is the light the surface under it got (the lit colour over
// its own base colour), so it is lit and shadowed as the scene is.
//== SNOW
// In: Col (lit scene colour), Base (base colour), N (world normal), WP (world position, cm), Depth (scene
// depth, cm), Model (shading model id), Eye, B0..B4 (snow depth m at the heights), Slush, Fresh (m fallen in
// the last hours), Cover (x cell cm, y cells, z on), CoverTex, RutTex, RutWindow, PatchGrid.
float3 col = Col.rgb;
float dist = length(WP - Eye);
float model = Model > 1.5 ? Model : Model * 255.0;
model = round(model);
// The sky, the camera's own hands and tools, unlit things and water: as they are.
if (Depth > 1.0e6 || dist < 60.0 || model < 0.5 || abs(model - 10.0) < 0.5) return col;
// Surfaces that draw their own snow (Tools/weather/snow_surfaces.py: the ground, the yard, the shed, the
// trucks) mark themselves with Specular 0.47: left as they are.
if (abs(Spec - 0.47) < 0.012) return col;
// The depth at this height.
float h = WP.z / 100.0;
float f = clamp(h / 120.0, 0.0, 3.999);
int i = (int)f;
float b[5] = {B0, B1, B2, B3, B4};
float depth = lerp(b[i], b[i + 1], f - i);
if (depth < 0.002) return col;
// Drifts: the same noise as the sim's (SnowGround.h DriftAt).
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
};
FSnowNoise S;
float2 m = WP.xy / 100.0;
float dn = 0.65 * S.N(m, 12.0) + 0.35 * S.N(m + float2(41.0, -17.0), 4.0);
depth *= 0.35 + 1.3 * dn + (dn > 0.7 ? 0.5 * (dn - 0.7) / 0.3 : 0.0);
// Under cover: none; near the edge of cover, thinning in.
if (Cover.z > 0.5)
{
    float2 d = abs(WP.xy - Eye.xy);
    if (max(d.x, d.y) < 0.5 * Cover.x * Cover.y - Cover.x)
    {
        int n = (int)(Cover.y + 0.5);
        int2 c = (int2)floor(WP.xy / Cover.x);
        c = ((c % n) + n) % n;
        float stopZ = CoverTex.Load(int3(c, 0)).r;
        depth *= saturate(1.0 - (stopZ - WP.z - 20.0) / 40.0);
    }
}
// Tracks: ground pressed by wheels (the rut picture's hollow), packed and thinner until fresh snow fills them.
float track = 0.0;
if (RutWindow.w > 0.0)
{
    float2 off = abs(WP.xy - RutWindow.xy);
    float fade = 1.0 - smoothstep(RutWindow.z, RutWindow.w, max(off.x, off.y));
    if (fade > 0.002)
    {
        float4 r = RutTex.SampleLevel(RutTexSampler, WP.xy / (PatchGrid.x * PatchGrid.y), 0);
        float hollow = max(-r.r, 0.0);   // (A is the water standing there, not a hollow)
        track = saturate(hollow / 0.03) * fade * (1.0 - saturate(Fresh / max(0.02, hollow * 1.5)));
    }
}
depth *= 1.0 - 0.65 * track;
// What faces the sky; deeper snow covers steeper faces. Thin snow lies in patches.
float slope = lerp(0.8, 0.4, saturate(depth / 0.3));
float face = smoothstep(slope, slope + 0.15, N.z);
float patch = S.N(m, 0.7) * 0.6 + S.N(m, 0.23) * 0.4;
float cover = saturate((depth * 100.0 - 0.3 - patch * 1.5) / 2.5) * face;
if (cover <= 0.0) return col;
// Its colour: clean white, greyer where packed and in slush.
float3 snow = lerp(float3(0.86, 0.88, 0.92), float3(0.5, 0.48, 0.45), saturate(max(track * 0.55, Slush * 0.45)));
// Lit as the surface under it was: its light is its lit colour over its own colour (kept sane).
float3 lw = float3(0.2126, 0.7152, 0.0722);
float lum = dot(col, lw) / max(dot(Base.rgb, lw), 0.04);
float3 light = min(col / max(Base.rgb, 0.04), lum * 2.0);
light = lerp(float3(lum, lum, lum), light, 0.3);
return lerp(col, snow * light, cover);
