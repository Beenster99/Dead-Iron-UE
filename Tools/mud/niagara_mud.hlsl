// The flung mud and the mud coat it builds on the trucks (Docs/Mud.md), all of it the GPU's: the bodies of
// the Custom HLSL nodes in /Game/Mud/NS_DIMudFling. UDIFxNiagaraBuilder (Source/DeadIron/Fx/
// DIFxNiagaraBuilder.cpp, run by Tools/ue_build_mud.py) cuts this file at the //== lines and declares each
// user parameter as a local first (U_Origin for User.Origin).
//
// The CPU says only what each wheel is doing and how many bits its tread lets go this frame (FMudFling,
// Sim/Mud/MudFling.h: the tread's load, picked up rolling and spinning in soft ground, let go when the turn
// pulls harder than the mud holds, torn straight up when it spins in the bog), where each truck and her
// coat box are, and what happens to her coat as a whole (her replicated dirt bands: how muddy she may get
// there, how much the water washed off; drying; a pressure washer's jet; a full wash). The rest is here:
//
//  Fling (emitter, meshes): each bit thrown off its wheel's tread where it lets go, along the tread's own
//    way there (clods 4-8 cm, globs 1.5-4 cm, spray 4-12 mm), flown under gravity and air drag, and
//    marched through the scene's distance fields (Collision Query data interface). Where it strikes a
//    truck, inside her coat box, it leaves its splat in Hits at her face's texel (the box layout of
//    Sim/Mud/MudBody.h's MudCoatLayout and Tools/mud/coat.hlsl): a ragged blot for a clod or a glob,
//    flecks round a fast one, a speck for spray. What strikes anything else is gone.
//  Coat (emitter, a simulation stage over CoatGrid, the atlas's 2048 square, every texel every frame): her
//    coat takes the frame's splats, up to as thick as her dirt band there allows (the same on every
//    machine, so co-op players see about as much mud on her); dries; washes where her bands' dirt dropped;
//    runs down where it is thick and wet; is scrubbed off where a jet struck it; and goes to RT_MudCoat,
//    which her materials read.
//
// User parameters (cm, cm/s, s; places measured from Origin so they stay small floats):
//   Dt           the frame's time, s
//   Frame        a frame count (0..4095): the coat's rounding at random
//   Origin       where the places are measured from (the middle of the wheels)
//   ThrowCount   bits to throw this frame (spawned exactly): every wheel's, then the jet's, then one spare
//   WheelCount   wheels in Wheels; seven float4 a wheel:
//                  0 hub xyz, tyre radius        1 forward xyz (the way it rolls forward), spin rad/s (+ forward)
//                  2 up xyz (square to its axle), tread width     3 hub velocity xyz, how wet the mud is 0..1
//                  4 the share torn from the ground 0..1, the ground's softness 0..1, 0, 0
//                  5 its first bit this frame, its clods, globs and flecks of spray
//                  6 its coat's line square to its axle, turning with it (unit, world), its slot in her wheel
//                    tile + 1 (+ if its axle points out of her; 0 no coat)
//   ShedStart, ShedCount   the jet's bits (after the wheels'); Sheds, two float4 each: place xyz, kind (1 glob,
//                2 spray: mud knocked off; 3 the pressure washer's water, 4 its bounced spray); velocity xyz, and
//                for its water, the share of the coat each drop takes off where it strikes
//   TruckCount   trucks in Trucks; five float4 a truck: 0 her design frame's origin xyz, her tile (1..16, 0 none);
//                1 her x across (unit), her coat box's least x m; 2 her y up, its most y m; 3 her z along, its
//                least z m; 4 its most x m, most z m, 0, 0
//   Tiles        seven float4 a tile of the atlas (16): 0 in use, wash it all off now, wetness kept this frame,
//                her box's height m (-1: a wheel tile, her tile + 8: 1-2 kept and 3-4 each slot's tread load, 0..1); 1-2 the coat kept in each dirt band this frame (8 bands of 0.25 m);
//                3-4 how thick each band may get (her band's dirt); 5-6 each band muddied again (the jet's
//                washing covered)
//   SpotCount    spots in Spots; two float4 each: 0 tile, face x 4 + layer, a, b; 1 radius in a, radius in b,
//                kept (a jet: < 1), added (a daub: > 0)
//   Hits         2048 square grid, two attributes: the frame's splats (thickness added, lumpy; lumpy 0: the washer's water, scrubbing that share off); cleared
//                before the Fling stage writes it
//   CoatGrid     2048 square grid, four attributes: the coat (thick, wet, lumpy, band mud washed off)
//   CoatRT       RT_MudCoat (2048 square RGBA8, R G B A as CoatGrid's four)
//   Collide      the scene's collision query
//
//== FLING_SPAWN
int i = ExecIndex();
// DIState: x its wheel (-1 the jet's mud and spray, sticking to nothing; -2 the jet's water, which scrubs where it
// strikes, its scrub in 0..1 as -2 - x), y its kind (0 clod, 1 glob, 2 spray, 3 water, 4 water's spray), z its
// size m (0: gone), w its seed.
float4 st = float4(-1.0, 2.0, 0.0, rand(1.0f));
float3 p = U_Origin;
float3 v = float3(0.0, 0.0, 0.0);
int wk = -1;
for (int k = 0; k < U_WheelCount; ++k)
{
    float4 c = float4(0.0, 0.0, 0.0, 0.0);
    Wheels.Get(k * 7 + 5, c);
    int first = (int)(c.x + 0.5);
    int n = (int)(c.y + c.z + c.w + 0.5);
    if (i >= first && i < first + n)
    {
        wk = k;
        int j = i - first;
        st.y = j < (int)(c.y + 0.5) ? 0.0 : (j < (int)(c.y + c.z + 0.5) ? 1.0 : 2.0);
    }
}
if (wk >= 0)
{
    float4 w0 = float4(0.0, 0.0, 0.0, 0.0);
    float4 w1 = w0;
    float4 w2 = w0;
    float4 w3 = w0;
    float4 w4 = w0;
    Wheels.Get(wk * 7, w0);
    Wheels.Get(wk * 7 + 1, w1);
    Wheels.Get(wk * 7 + 2, w2);
    Wheels.Get(wk * 7 + 3, w3);
    Wheels.Get(wk * 7 + 4, w4);
    int kind = (int)(st.y + 0.5);
    float radius = max(w0.w, 10.0);
    float spin = w1.w;
    float3 fwd = normalize(w1.xyz + float3(0.0, 0.0, 0.0001));
    float3 up = normalize(w2.xyz + float3(0.0, 0.0, 0.0001));
    float3 axle = normalize(cross(up, fwd) + float3(0.0, 0.0001, 0.0));
    float wet = w3.w;
    // Where it lets go: an angle round the tread from the ground, the way the tread turns; the harder the turn
    // pulls over the mud's hold the sooner, clods and globs hold on longer than spray, torn mud leaves at once.
    float pullG = spin * spin * radius * 0.01 / 9.81;
    float over = max(0.3, pullG / lerp(2.6, 1.2, wet));
    float theta = 0.0;
    if (rand(1.0f) < w4.x)
    {
        theta = 0.35 + 0.8 * rand(1.0f); // torn from the ground: a rooster tail, back and up
    }
    else
    {
        // (Off the back of the tread, mostly, up to over its top: never all round it.)
        float mean = (kind == 2 ? 0.5 : 0.8) * clamp(2.0 / over, 0.6, 1.4);
        theta = 0.3 - mean * log(max(0.000001, 1.0 - rand(1.0f)));
    }
    theta = min(theta, 2.4);
    float sgn = spin >= 0.0 ? 1.0 : -1.0;
    float3 R = (up * -cos(theta) - fwd * (sgn * sin(theta))) * radius;
    // The tread's velocity there: w x r, w the spin about the axle.
    float3 tangent = cross(axle * spin, R);
    float3 outward = R / radius;
    float across = (rand(1.0f) - 0.5) * w2.w;
    float kick = kind == 2 ? lerp(60.0, 220.0, rand(1.0f)) : lerp(60.0, 160.0, rand(1.0f));
    // The tyre's shoulders throw outward too (its lugs run round onto its walls): a fan.
    float edge = across / max(1.0, w2.w * 0.5);
    float fan = edge * edge * edge * length(tangent) * 0.6;
    v = w3.xyz + tangent * lerp(0.85, 1.1, rand(1.0f)) + outward * kick + axle * ((rand(1.0f) - 0.5) * (kind == 2 ? 200.0 : 80.0) + fan);
    v += (float3(rand(1.0f), rand(1.0f), rand(1.0f)) - 0.5) * 40.0;
    // Leaves just clear of the lugs.
    p = U_Origin + w0.xyz + R * 1.06 + axle * across;
    float u = rand(1.0f);
    st.z = kind == 0 ? lerp(0.06, 0.11, u) : (kind == 1 ? lerp(0.025, 0.06, u * u) : lerp(0.006, 0.016, u * u));
    st.x = wk;
}
else if (i >= U_ShedStart && i < U_ShedStart + U_ShedCount)
{
    // Knocked off by the pressure washer's jet: it falls away and sticks to nothing (st.x -1).
    float4 s0 = float4(0.0, 0.0, 0.0, 0.0);
    float4 s1 = s0;
    Sheds.Get((i - U_ShedStart) * 2, s0);
    Sheds.Get((i - U_ShedStart) * 2 + 1, s1);
    st.y = s0.w;
    float u = rand(1.0f);
    st.z = s0.w < 1.5 ? lerp(0.01, 0.025, u * u) : lerp(0.003, 0.01, u * u);
    // The washer's water: drops (scrubbing where they strike) and the fine spray bounced back off what it meets.
    if (s0.w > 2.5) st.z = s0.w < 3.5 ? lerp(0.004, 0.007, u) : lerp(0.002, 0.005, u);
    if (s0.w > 2.5 && s0.w < 3.5) st.x = -2.0 - saturate(s1.w);
    p = U_Origin + s0.xyz;
    v = s1.xyz;
}
Particles.Position = p;
Particles.Velocity = v;
Particles.MeshOrientation = float4(0.0, 0.0, 0.0, 1.0);
Particles.Scale = max(float3(st.z, st.z, st.z), 0.0001);
Particles.MeshIndex = st.y > 2.5 ? 4 : (st.y > 1.5 ? 3 : (int)(st.w * 2.999));
Particles.MaterialRandom = rand(1.0f);
// (Its life is ended here, by the update (gone, or 3 s by its own age): never by the template's own clock.)
Particles.Lifetime = st.z > 0.0 ? 10000.0 : 0.0;
Particles.Age = 0.0; // (a slot reused keeps its last bit's age otherwise)
Particles.DIState = st;
//== FLING_UPDATE
// Flight: gravity and air drag (dv/dt = -0.0022 |v| v / size, m and s); then what it strikes.
// (The frame's time from the game: Engine.DeltaTime reads 0 in this system's particle update.)
float dt = U_Dt;
// Its age by that time too (Particle State, ahead of this, kills it once that's past its life).
float age = Particles.Age + dt;
Particles.Age = age;
float4 st = Particles.DIState;
if (age > 3.0) st.z = 0.0; // (its life: 3 s)
float sz = st.z;
float3 v = Particles.Velocity;
float3 p = Particles.Position;
int kind = (int)(st.y + 0.5);
// (The washer's water: its drops gone in 0.8 s (on the floor by then), its spray in 1.2.)
if ((kind == 3 && age > 0.8) || (kind == 4 && age > 1.2)) st.z = 0.0;
sz = st.z;
bool scrub = st.x < -1.5;
if (sz > 0.0 && dt > 0.0)
{
    v.z -= 981.0 * dt;
    float3 vm = v * 0.01;
    // (The jet's drops fly as its stream, which the air hardly slows: as a clod would.)
    vm -= 0.0022 * length(vm) * vm / (kind == 3 ? 0.06 : max(sz, 0.003)) * dt;
    v = vm * 100.0;
    float3 from = p;
    float3 to = p + v * dt;
    bool gone = false;
    float hs = sz * 50.0; // its half size, cm
    // What it struck: 0 nothing, 1 her body (its face's way out in n), 2 a wheel (hw), 3 the scene's field.
    int what = 0;
    int hw = -1;
    bool onTread = false;
    float3 hitAt = to;
    float3 n = float3(0.0, 0.0, 1.0);
    float groundZ = -1.0e9;
    bool inTyre = false;
    int wk = (int)(st.x + 0.5);
    // Her own shape round its wheel, which the scene's distance field is too coarse to hold (thin steel):
    // the arch over the tyre's top (tight, as a working truck's are: a clod carried round meets it with its own
    // thickness; only over its top, within 63 degrees: behind and below, the mud flies free, back and up); her
    // floor over her wheels' tops; her low side behind the wheel (her sill, tank, steps).
    if (st.x > -0.5)
    {
        float4 w0 = float4(0.0, 0.0, 0.0, 0.0);
        float4 w1 = w0;
        float4 w2 = w0;
        float4 w4 = w0;
        Wheels.Get(wk * 7, w0);
        Wheels.Get(wk * 7 + 1, w1);
        Wheels.Get(wk * 7 + 2, w2);
        Wheels.Get(wk * 7 + 4, w4);
        float3 up = normalize(w2.xyz + float3(0.0, 0.0, 0.0001));
        float3 axle = normalize(cross(up, normalize(w1.xyz + float3(0.0, 0.0, 0.0001))) + float3(0.0, 0.0001, 0.0));
        float3 hub = U_Origin + w0.xyz;
        float R = max(w0.w, 10.0);
        float3 rel = to - hub;
        float al = dot(rel, axle);
        float3 rv = rel - axle * al;
        float r = length(rv);
        float3 rel0 = from - hub;
        float al0 = dot(rel0, axle);
        float r0 = length(rel0 - axle * al0);
        // (Still in its own tyre's round, or was: a march from there would strike the tyre at once.)
        inTyre = (r < R * 1.25 && abs(al) < w2.w * 0.75) || (r0 < R * 1.25 && abs(al0) < w2.w * 0.75);
        groundZ = hub.z - R - 10.0;
        float rArch = R * 1.12 + 3.0;
        if (age > 0.012 && r0 + hs <= rArch && r + hs > rArch && abs(al) < w2.w * 0.5 + 6.0 && dot(rv, up) > 0.45 * r)
        {
            what = 1;
            float3 rd = rv / max(r, 0.001);
            hitAt = hub + axle * al + rd * (rArch - hs);
            n = -rd;
        }
        int tk = (int)(w4.z + 0.5);
        if (what == 0 && tk >= 0 && tk < U_TruckCount)
        {
            float4 t0 = float4(0.0, 0.0, 0.0, 0.0);
            float4 t1 = t0;
            float4 t2 = t0;
            float4 t3 = t0;
            float4 t4 = t0;
            Trucks.Get(tk * 5, t0);
            Trucks.Get(tk * 5 + 1, t1);
            Trucks.Get(tk * 5 + 2, t2);
            Trucks.Get(tk * 5 + 3, t3);
            Trucks.Get(tk * 5 + 4, t4);
            float3 o = U_Origin + t0.xyz;
            float3 q1 = (to - o) * 0.01;
            float3 q0 = (from - o) * 0.01;
            float3 qh = (hub - o) * 0.01;
            float y1 = dot(q1, t2.xyz);
            float y0 = dot(q0, t2.xyz);
            float floorY = dot(qh, t2.xyz) + R * 0.013;
            float x1 = dot(q1, t1.xyz);
            float z1 = dot(q1, t3.xyz);
            if (y0 < floorY && y1 >= floorY && x1 > t1.w && x1 < t4.x && z1 > t3.w && z1 < t4.y)
            {
                what = 1;
                hitAt = lerp(from, to, saturate((floorY - y0) / max(0.0001, y1 - y0)));
                n = -t2.xyz;
            }
            // Behind the wheel (against its forward, along her length), in its own lane, low: each bit at its
            // own distance back (up to a metre and a half), on her side or on what faces forward there.
            float fz = dot(w1.xyz, t3.xyz) >= 0.0 ? 1.0 : -1.0;
            float zBack = dot(qh, t3.xyz) - fz * (R * 0.013 + 0.2 + 1.5 * frac(st.w * 13.7));
            float z0 = dot(q0, t3.xyz);
            float xh = dot(qh, t1.xyz);
            bool nearHi = xh > 0.5 * (t1.w + t4.x);
            if (what == 0 && (z0 - zBack) * fz > 0.0 && (z1 - zBack) * fz <= 0.0 && z1 > t3.w && z1 < t4.y && abs(x1 - xh) < 0.3
                && y1 > 0.15 && y1 < floorY)
            {
                what = 1;
                hitAt = to;
                n = frac(st.w * 31.3) < 0.6 ? (nearHi ? t1.xyz : -t1.xyz) : t3.xyz * fz;
            }
        }
    }
    // A wheel (any of them; its own once it has flown well clear and falls back): its tread, or a wall or
    // its rim's dish, crossing into it.
    if (what == 0 && age > 0.012)
    {
        for (int k = 0; k < U_WheelCount; ++k)
        {
            float4 a0 = float4(0.0, 0.0, 0.0, 0.0);
            float4 a1 = a0;
            float4 a2 = a0;
            Wheels.Get(k * 7, a0);
            // (Far from this wheel: the rest needn't be looked at. The estate's trucks have thirty-odd.)
            float3 hb = U_Origin + a0.xyz;
            float Rk = max(a0.w, 10.0);
            float reach = Rk * 1.6 + 60.0;
            if (dot(to - hb, to - hb) > reach * reach) continue;
            Wheels.Get(k * 7 + 1, a1);
            Wheels.Get(k * 7 + 2, a2);
            float3 ax = normalize(cross(normalize(a2.xyz + float3(0.0, 0.0, 0.0001)), normalize(a1.xyz + float3(0.0, 0.0, 0.0001))) + float3(0.0, 0.0001, 0.0));
            float hwk = a2.w * 0.5;
            float3 e1 = to - hb;
            float b1 = dot(e1, ax);
            float r1 = length(e1 - ax * b1);
            float3 e0 = from - hb;
            float b0 = dot(e0, ax);
            float rk0 = length(e0 - ax * b0);
            if (k == wk && (age < 0.15 || rk0 < Rk * 1.15)) continue;
            bool in1 = r1 <= Rk * 1.02 + hs && abs(b1) <= hwk + 1.0;
            bool in0 = rk0 <= Rk * 1.02 + hs && abs(b0) <= hwk + 1.0;
            if (in1 && !in0)
            {
                what = 2;
                hw = k;
                hitAt = to;
                onTread = rk0 > Rk * 1.02 + hs;
                break;
            }
        }
    }
    // The washer's water: her coat box itself, met where its way crosses into it (the coat is laid on the box's
    // faces, so where it crosses the box is the texel it scrubs, whatever her steel's shape under it; never a
    // march through the coarse distance field, which a jet of drops at 28 m/s outruns).
    for (int tw = 0; tw < U_TruckCount && scrub && what == 0; ++tw)
    {
        float4 c0 = float4(0.0, 0.0, 0.0, 0.0);
        float4 c1 = c0;
        float4 c2 = c0;
        float4 c3 = c0;
        float4 c4 = c0;
        Trucks.Get(tw * 5, c0);
        float3 o = U_Origin + c0.xyz;
        if (dot(to - o, to - o) > 1.0e6) continue;
        Trucks.Get(tw * 5 + 1, c1);
        Trucks.Get(tw * 5 + 2, c2);
        Trucks.Get(tw * 5 + 3, c3);
        Trucks.Get(tw * 5 + 4, c4);
        float3 a0 = (from - o) * 0.01;
        float3 a1 = (to - o) * 0.01;
        float3 l0 = float3(dot(a0, c1.xyz), dot(a0, c2.xyz), dot(a0, c3.xyz));
        float3 l1 = float3(dot(a1, c1.xyz), dot(a1, c2.xyz), dot(a1, c3.xyz));
        float3 lo = float3(c1.w, 0.05, c3.w);
        float3 hi = float3(c4.x, c2.w, c4.y);
        if (all(l0 > lo) && all(l0 < hi))
        {
            // (Already inside her box: the lance held up to her, her steel inside its faces. It strikes there, on
            // the face it was going at, which is the texel her face's (a, b) give.)
            what = 1;
            hitAt = from;
            n = -normalize(to - from + float3(0.0, 0.0, 0.0001));
            continue;
        }
        float3 dl = l1 - l0;
        float tin = 0.0;
        float tout = 1.0;
        int axis = -1;
        float sgn = 0.0;
        bool miss = false;
        for (int k3 = 0; k3 < 3; ++k3)
        {
            float d = dl[k3];
            if (abs(d) < 1.0e-6)
            {
                if (l0[k3] < lo[k3] || l0[k3] > hi[k3]) miss = true;
                continue;
            }
            float ta = (lo[k3] - l0[k3]) / d;
            float tb = (hi[k3] - l0[k3]) / d;
            float tn = min(ta, tb);
            float tf = max(ta, tb);
            if (tn > tin)
            {
                tin = tn;
                axis = k3;
                sgn = d > 0.0 ? -1.0 : 1.0;
            }
            tout = min(tout, tf);
        }
        if (miss || axis < 0 || tin > tout || tin > 1.0) continue;
        what = 1;
        hitAt = lerp(from, to, tin);
        n = (axis == 0 ? c1.xyz : (axis == 1 ? c2.xyz : c3.xyz)) * sgn;
    }
    // Then the scene (her thicker parts, her tank, her steps): a march from where it was to where it goes,
    // by the distance to the nearest surface, at most six looks; struck within a few cm (the field is coarse).
    float3 grad = float3(0.0, 0.0, 1.0);
    // (Only by a truck: elsewhere it can strike only the ground, which its fall below her wheels ends. The march
    // is the costliest look a bit makes.)
    bool byTruck = false;
    for (int tq = 0; tq < U_TruckCount && !byTruck; ++tq)
    {
        float4 b0 = float4(0.0, 0.0, 0.0, 0.0);
        float4 b1 = b0;
        float4 b2 = b0;
        float4 b3 = b0;
        float4 b4 = b0;
        Trucks.Get(tq * 5, b0);
        float3 qq = (to - (U_Origin + b0.xyz)) * 0.01;
        if (dot(qq, qq) > 100.0) continue;
        Trucks.Get(tq * 5 + 1, b1);
        Trucks.Get(tq * 5 + 2, b2);
        Trucks.Get(tq * 5 + 3, b3);
        Trucks.Get(tq * 5 + 4, b4);
        float3 lq = float3(dot(qq, b1.xyz), dot(qq, b2.xyz), dot(qq, b3.xyz));
        byTruck = lq.x > b1.w - 0.5 && lq.x < b4.x + 0.5 && lq.y > -0.3 && lq.y < b2.w + 0.5 && lq.z > b3.w - 0.5 && lq.z < b4.y + 0.5;
    }
    if (what == 0 && !inTyre && age > 0.012 && byTruck && !scrub)
    {
        float len = length(to - from);
        float3 dir = len > 0.001 ? (to - from) / len : float3(0.0, 0.0, -1.0);
        float t = 0.0;
        float thr = max(sz * 50.0, 7.0);
        for (int m = 0; m < 6; ++m)
        {
            float3 q = from + dir * min(t, len);
            float d = 1000.0;
            float3 g = float3(0.0, 0.0, 1.0);
            bool valid = false;
            Collide.QueryMeshDistanceFieldGPU(q, d, g, valid);
            if (!valid) break;
            // (Only a surface it is going into: mud torn from the bog leaves at the bog's face, going up and away.)
            if (d < thr && dot(normalize(g + float3(0.0, 0.0, 0.0001)), dir) < -0.05)
            {
                what = 3;
                hitAt = q;
                grad = g;
                break;
            }
            if (t >= len) break;
            t += max(d - thr * 0.5, 1.0);
        }
        // The face it struck: the surface's own way out, unless that's no face it could have come at (the
        // field is coarse in a tight gap): then the face looking back along its way.
        float3 gn = normalize(grad + float3(0.0, 0.0, 0.0001));
        float3 back = -normalize(v + float3(0.0, 0.0, 0.0001));
        n = dot(gn, back) > 0.15 ? gn : back;
        // (Struck within a wheel's round: the wheel's, not her coat.)
        for (int k = 0; k < U_WheelCount && what == 3; ++k)
        {
            float4 a0 = float4(0.0, 0.0, 0.0, 0.0);
            float4 a1 = a0;
            float4 a2 = a0;
            Wheels.Get(k * 7, a0);
            Wheels.Get(k * 7 + 1, a1);
            Wheels.Get(k * 7 + 2, a2);
            float3 ax = normalize(cross(normalize(a2.xyz + float3(0.0, 0.0, 0.0001)), normalize(a1.xyz + float3(0.0, 0.0, 0.0001))) + float3(0.0, 0.0001, 0.0));
            float3 e1 = hitAt - (U_Origin + a0.xyz);
            float b1 = dot(e1, ax);
            if (length(e1 - ax * b1) < a0.w * 1.2 && abs(b1) < a2.w * 0.6)
            {
                what = 2;
                hw = k;
                onTread = length(e1 - ax * b1) > a0.w * 0.95;
            }
        }
    }
    p = to;
    if (what != 0) gone = true;
    // Its splat: a ragged blot of its size where it struck, flecks round a fast clod or glob.
    float speed = length(v);
    float rcm = kind == 2 ? max(0.6, sz * 100.0 * 0.9) : sz * 100.0 * (kind == 0 ? 1.3 : 1.1);
    float add = kind == 0 ? 0.7 : (kind == 1 ? 0.45 : 0.18);
    float lumpy = kind == 2 ? 0.2 : 1.0;
    int flecks = kind == 2 ? 0 : (int)clamp(speed / 250.0, 0.0, 6.0);
    // The washer's water: a patch 8 cm round scrubbed (its splat the share the coat stage takes off there, its
    // lumpiness 0, which no mud's is: the grid keeps bytes, 0..1, so it can't be a splat less than nothing), no flecks.
    if (scrub)
    {
        rcm = 8.0;
        add = clamp(-2.0 - st.x, 0.02, 0.9);
        lumpy = 0.0;
        flecks = 0;
    }
    if (what == 2 && (st.x > -0.5 || scrub))
    {
        // On a wheel: its own coat (the wheel tile, Tools/mud/coat.hlsl), turning with it: round it from the
        // line that turns with it, out from its hub on a wall, across its tread.
        float4 a0 = float4(0.0, 0.0, 0.0, 0.0);
        float4 a1 = a0;
        float4 a2 = a0;
        float4 a4 = a0;
        float4 a6 = a0;
        Wheels.Get(hw * 7, a0);
        Wheels.Get(hw * 7 + 1, a1);
        Wheels.Get(hw * 7 + 2, a2);
        Wheels.Get(hw * 7 + 4, a4);
        Wheels.Get(hw * 7 + 6, a6);
        int slot = (int)(abs(a6.w) + 0.5) - 1;
        int tk = (int)(a4.z + 0.5);
        float4 t0 = float4(0.0, 0.0, 0.0, 0.0);
        if (tk >= 0 && tk < U_TruckCount) Trucks.Get(tk * 5, t0);
        int tile = (int)(t0.w + 0.5);
        if (slot >= 0 && slot < 8 && tile >= 1 && tile <= 8 && dot(a6.xyz, a6.xyz) > 0.25)
        {
            float3 ax = normalize(cross(normalize(a2.xyz + float3(0.0, 0.0, 0.0001)), normalize(a1.xyz + float3(0.0, 0.0, 0.0001))) + float3(0.0, 0.0001, 0.0));
            float3 rf = normalize(a6.xyz - ax * dot(a6.xyz, ax));
            float3 e = hitAt - (U_Origin + a0.xyz);
            float al = dot(e, ax);
            float3 rad = e - ax * al;
            float r = length(rad);
            float Rk = max(a0.w, 10.0);
            float hwk = max(a2.w * 0.5, 1.0);
            float o = a6.w > 0.0 ? al : -al;
            float ang = atan2(dot(rad, cross(ax, rf)), dot(rad, rf));
            float cu = frac(ang / 6.2831853) * 512.0;
            float cv = 0.0;
            int v0 = 0;
            int v1 = 24;
            float perV = 24.0 / Rk;
            if (onTread || (r > Rk * 0.9 && abs(o) < hwk * 0.92))
            {
                cv = 24.0 + clamp(o / hwk * 0.5 + 0.5, 0.02, 0.98) * 16.0;
                v0 = 24;
                v1 = 40;
                perV = 16.0 / (2.0 * hwk);
            }
            else if (o >= 0.0)
            {
                cv = clamp(r / Rk, 0.02, 0.98) * 24.0;
            }
            else
            {
                cv = 40.0 + clamp(r / Rk, 0.02, 0.98) * 24.0;
                v0 = 40;
                v1 = 64;
            }
            float perU = 512.0 / (6.2831853 * max(r, Rk * 0.3));
            int wt = tile + 8 - 1;
            int col = wt % 4;
            int row = wt / 4;
            for (int b = 0; b <= flecks; ++b)
            {
                float hb = frac(sin((st.w + b * 0.137) * 91.7) * 43758.5453);
                float hc = frac(sin((st.w + b * 0.291) * 47.3) * 24634.6345);
                float dist = b == 0 ? 0.0 : rcm * lerp(1.2, 2.5, hc);
                float rr = b == 0 ? rcm : max(0.5, rcm * lerp(0.15, 0.35, hc));
                float cx = cu + cos(hb * 6.2831) * dist * perU;
                float cy = cv + sin(hb * 6.2831) * dist * perV;
                int ra = clamp((int)ceil(rr * perU), 0, 6);
                int rb = clamp((int)ceil(rr * perV), 0, 6);
                for (int oy = -6; oy <= 6; ++oy)
                {
                    for (int ox = -6; ox <= 6; ++ox)
                    {
                        if (abs(ox) > ra || abs(oy) > rb) continue;
                        int gx = ((int)floor(cx) + ox + 512) % 512;
                        int gy = (int)floor(cy) + oy;
                        if (gy < v0 || gy >= v1) continue;
                        float ex = (floor(cx) + ox + 0.5 - cx) / max(0.5, rr * perU);
                        float ey = (gy + 0.5 - cy) / max(0.5, rr * perV);
                        float dd = sqrt(ex * ex + ey * ey);
                        float hsh = frac(sin(dot(float2(gx, gy), float2(12.9898, 78.233)) + st.w * 17.0) * 43758.5453);
                        if (dd > 0.75 + 0.45 * hsh) continue;
                        int ign = 0;
                        Hits.SetGridValue(col * 512 + gx, row * 512 + slot * 64 + gy, 0, add * lerp(1.0, 0.55, saturate(dd)) * lerp(0.75, 1.0, hsh), ign);
                        Hits.SetGridValue(col * 512 + gx, row * 512 + slot * 64 + gy, 1, lumpy, ign);
                    }
                }
            }
        }
    }
    for (int tk = 0; tk < U_TruckCount && (st.x > -0.5 || scrub) && (what == 1 || what == 3); ++tk)
    {
        // On a truck, inside her coat box: its splat on her coat, at her face's texel (MudCoatLayout).
        float4 t0 = float4(0.0, 0.0, 0.0, 0.0);
        float4 t1 = t0;
        float4 t2 = t0;
        float4 t3 = t0;
        float4 t4 = t0;
        Trucks.Get(tk * 5, t0);
        Trucks.Get(tk * 5 + 1, t1);
        Trucks.Get(tk * 5 + 2, t2);
        Trucks.Get(tk * 5 + 3, t3);
        Trucks.Get(tk * 5 + 4, t4);
        int tile = (int)(t0.w + 0.5);
        float3 q = (hitAt - (U_Origin + t0.xyz)) * 0.01;
        float3 lp = float3(dot(q, t1.xyz), dot(q, t2.xyz), dot(q, t3.xyz));
        float3 lo = float3(t1.w, 0.0, t3.w);
        float3 hi = float3(t4.x, t2.w, t4.y);
        if (tile < 1 || any(lp < lo - 0.08) || any(lp > hi + 0.08)) continue;
        float3 ln = float3(dot(n, t1.xyz), dot(n, t2.xyz), dot(n, t3.xyz));
        // The ground under her (in her box, facing up, at her ground line): not her.
        if (ln.y > 0.6 && lp.y < 0.25) continue;
        float3 an = abs(ln);
        int face = 4;
        if (an.x >= an.y && an.x >= an.z) face = ln.x < 0.0 ? 0 : 1;
        else if (an.z >= an.y) face = ln.z < 0.0 ? 2 : 3;
        else face = ln.y > 0.0 ? 4 : 5;
        float ax = saturate((lp.x - lo.x) / max(0.01, hi.x - lo.x));
        float az = saturate((lp.z - lo.z) / max(0.01, hi.z - lo.z));
        float ay = saturate(lp.y / max(0.01, hi.y));
        float A = az;
        float B = ay;
        float spanA = hi.z - lo.z;
        float spanB = hi.y;
        int X0 = 0;
        int Y0 = 0;
        int W = 256;
        int H = 104;
        if (face <= 1)
        {
            int layer = (face == 0 ? ax < 0.125 : ax > 0.875) ? 0 : 1;
            X0 = face * 256;
            Y0 = layer * 104;
        }
        else if (face <= 3)
        {
            int layer = clamp((int)floor(3.0 * az), 0, 2);
            A = ax;
            spanA = hi.x - lo.x;
            X0 = layer * 170;
            Y0 = 208 + (face - 2) * 104;
            W = 170;
        }
        else
        {
            int layer = ay > 0.55 ? 1 : 0;
            A = ax;
            B = az;
            spanA = hi.x - lo.x;
            spanB = hi.z - lo.z;
            X0 = ((face - 4) * 2 + layer) * 128;
            Y0 = 416;
            W = 128;
            H = 96;
        }
        int col = (tile - 1) % 4;
        int row = (tile - 1) / 4;
        float fx = X0 + clamp(A, 0.5 / W, 1.0 - 0.5 / W) * W;
        float fy = Y0 + clamp(B, 0.5 / H, 1.0 - 0.5 / H) * H;
        // Texels a cm, each way (a texel is a couple of cm on a side panel).
        float perA = W / max(1.0, spanA * 100.0);
        float perB = H / max(1.0, spanB * 100.0);
        for (int b = 0; b <= flecks; ++b)
        {
            float hb = frac(sin((st.w + b * 0.137) * 91.7) * 43758.5453);
            float hc = frac(sin((st.w + b * 0.291) * 47.3) * 24634.6345);
            float ang = hb * 6.2831;
            float dist = b == 0 ? 0.0 : rcm * lerp(1.6, 3.5, hc);
            float rr = b == 0 ? rcm : max(0.5, rcm * lerp(0.15, 0.35, hc));
            float cx = fx + cos(ang) * dist * perA;
            float cy = fy + sin(ang) * dist * perB;
            int ra = clamp((int)ceil(rr * perA), 0, 6);
            int rb = clamp((int)ceil(rr * perB), 0, 6);
            for (int oy = -6; oy <= 6; ++oy)
            {
                for (int ox = -6; ox <= 6; ++ox)
                {
                    if (abs(ox) > ra || abs(oy) > rb) continue;
                    int gx = (int)floor(cx) + ox;
                    int gy = (int)floor(cy) + oy;
                    // (Kept inside its own region of her tile.)
                    if (gx < X0 || gx >= X0 + W || gy < Y0 || gy >= Y0 + H) continue;
                    float ex = (gx + 0.5 - cx) / max(0.5, rr * perA);
                    float ey = (gy + 0.5 - cy) / max(0.5, rr * perB);
                    float dd = sqrt(ex * ex + ey * ey);
                    // Ragged: each texel of the blot in or out by its own hash.
                    float hsh = frac(sin(dot(float2(gx, gy), float2(12.9898, 78.233)) + st.w * 17.0) * 43758.5453);
                    if (dd > 0.75 + 0.45 * hsh) continue;
                    float amt = add * lerp(1.0, 0.55, saturate(dd)) * lerp(0.75, 1.0, hsh);
                    int ign = 0;
                    Hits.SetGridValue(col * 512 + gx, row * 512 + gy, 0, amt, ign);
                    Hits.SetGridValue(col * 512 + gx, row * 512 + gy, 1, lumpy, ign);
                }
            }
        }
        break;
    }
    if (st.x > -0.5 && p.z < groundZ) gone = true;
    if (gone)
    {
        st.z = 0.0;
        v = float3(0.0, 0.0, 0.0);
    }
}
// Drawn: a clod or glob along its way, drawn out a little by its speed and tumbling; spray a short streak
// (how far it goes in a 120th of a second, at most six times its width). Gone: nothing, and its life ends.
float speed = length(v);
float3 dn = speed > 10.0 ? v / speed : float3(1.0, 0.0, 0.0);
float4 qw = dn.x < -0.9999 ? float4(0.0, 0.0, 1.0, 0.0) : normalize(float4(0.0, -dn.z, dn.y, 1.0 + dn.x));
float ang = st.w * 6.2831 + lerp(-14.0, 14.0, frac(st.w * 7.31)) * age;
float4 qr = float4(sin(ang * 0.5), 0.0, 0.0, cos(ang * 0.5));
float4 qq = float4(qw.w * qr.xyz + qr.w * qw.xyz + cross(qw.xyz, qr.xyz), qw.w * qr.w - dot(qw.xyz, qr.xyz));
Particles.Position = p;
Particles.Velocity = v;
Particles.DIState = st;
if (st.z <= 0.0)
{
    Particles.Scale = float3(0.0001, 0.0001, 0.0001); // (never 0: the mesh renderer inverts its transform)
    Particles.Lifetime = 0.0;
}
else if (kind >= 2)
{
    Particles.MeshOrientation = qw;
    Particles.Scale = float3(min(st.z * 6.0, st.z + speed * 0.01 / 120.0), st.z, st.z);
}
else
{
    Particles.MeshOrientation = qq;
    Particles.Scale = float3(st.z * (1.0 + min(0.6, speed * 0.0003)), st.z * 0.9, st.z * 0.85);
}
//== COAT_STAGE
// One texel of the atlas: her coat there, this frame.
int x = 0;
int y = 0;
CoatGrid.ExecutionIndexToGridIndex(x, y);
float4 c = float4(0.0, 0.0, 0.0, 0.0);
CoatGrid.GetGridValue(x, y, 0, c.x);
CoatGrid.GetGridValue(x, y, 1, c.y);
CoatGrid.GetGridValue(x, y, 2, c.z);
CoatGrid.GetGridValue(x, y, 3, c.w);
int tile = (y / 512) * 4 + (x / 512) + 1;
float4 t0 = float4(0.0, 0.0, 0.0, 0.0);
Tiles.Get((tile - 1) * 7, t0);
if (t0.x > 0.5 && t0.w < 0.0)
{
    // A truck's wheel tile (Tools/mud/coat.hlsl): 64 rows a wheel (outer wall, tread, inner wall), round it
    // across. The water washes it as her lowest band; its splats land as thick as they come; and its tread
    // packs with the mud it carries (the tread model's load), patchy round it, its shoulders smeared too.
    int ly = y % 512;
    int slot = ly / 64;
    int s = ly % 64;
    float4 k0 = float4(0.0, 0.0, 0.0, 0.0);
    float4 k1 = k0;
    float4 l0 = float4(0.0, 0.0, 0.0, 0.0);
    float4 l1 = l0;
    float4 rt = float4(0.0, 0.0, 1.0, 0.0);
    Tiles.Get((tile - 1) * 7 + 1, k0);
    Tiles.Get((tile - 1) * 7 + 2, k1);
    Tiles.Get((tile - 1) * 7 + 3, l0);
    Tiles.Get((tile - 1) * 7 + 4, l1);
    Tiles.Get((tile - 1) * 7 + 5, rt);
    float sunk = slot < 4 ? k0[slot] : k1[slot - 4];
    float load = slot < 4 ? l0[slot] : l1[slot - 4];
    c.x *= rt.z;
    float h0 = 0.0;
    float h1 = 0.0;
    Hits.GetGridValue(x, y, 0, h0);
    Hits.GetGridValue(x, y, 1, h1);
    if (h0 > 0.0 && h1 > 0.05)
    {
        c.x = max(c.x, min(c.x + h0, 1.0));
        c.y = max(c.y, 0.95);
        c.z = max(c.z * 0.85, h1);
    }
    else if (h0 > 0.0)
    {
        c.x *= 1.0 - h0; // (the washer's water)
        c.y = 1.0;
    }
    float hsh = frac(sin(dot(float2(x * 0.37, y), float2(12.9898, 78.233))) * 43758.5453);
    // (The tread only: its walls are mudded by what strikes them, built up over time, never painted on.)
    float pack = (s >= 24 && s < 40) ? 1.0 : 0.0;
    // Rolling through soft ground: what of it is under the ground's face (its depth a share of its radius;
    // down's place round it) picks up the ground's mud, a little each turn, raggedly, so its walls cake from
    // their outer edge in over time, a band as deep as it sinks (and its rim's dish, below, in clumps).
    float depth = floor(sunk) / 1000.0;
    if (depth > 0.0)
    {
        float rr = pack > 0.0 ? 1.0 : (s < 24 ? (s + 0.5) / 24.0 : (s - 40 + 0.5) / 24.0);
        float du = (frac((x % 512 + 0.5) / 512.0 - frac(sunk) + 0.5) - 0.5) * 6.2831853;
        float hs2 = frac(sin(dot(float2(x * 0.71, y * 1.37), float2(39.3468, 11.135))) * 24634.6345);
        float under = rr * cos(du) - (1.0 - depth * lerp(0.6, 1.3, hs2));
        float most = lerp(0.45, 1.0, hs2);
        if (under > 0.0 && c.x < most)
        {
            c.x = min(most, c.x + rt.w);
            c.y = max(c.y, 0.9);
            c.z = max(c.z, 0.6);
        }
        // Its rim's dish (the inner part of either wall): slop that comes over the tyre's wall as it rolls
        // deep collects there in clumps, slowly, from the dish's edge in, never more than half full.
        if (pack == 0.0 && rr < 0.6 && depth > 0.04)
        {
            float cl = frac(sin(dot(float2(floor((x % 512) / 10.0), floor(s / 3.0)), float2(7.13, 157.1))) * 43758.5453);
            float fill = saturate((depth - 0.04) * 6.0) * lerp(0.15, 0.55, cl) * (cl > 0.35 ? 1.0 : 0.0) * smoothstep(0.15, 0.55, rr);
            if (fill > c.x + 0.01)
            {
                c.x = min(fill, c.x + rt.w * 0.08);
                c.y = max(c.y, 0.85);
                c.z = max(c.z, 0.5);
            }
        }
    }
    float target = load * pack * lerp(0.45, 1.15, hsh);
    if (target > c.x + 0.02)
    {
        c.x = lerp(c.x, target, rt.x);
        c.y = max(c.y, 0.9);
        c.z = max(c.z, 0.7);
    }
    else if (pack > 0.0 && c.x > target + 0.05)
    {
        // Thrown out of the grooves (spinning fast) or worn off on firm ground: the tread's load fell.
        c.x = lerp(c.x, target, rt.y);
    }
    c.y *= t0.z;
    if (t0.y > 0.5) c = float4(0.0, 0.0, 0.0, 0.0);
}
else if (t0.x > 0.5)
{
    // Which region of her tile it is in, its (a, b) there, and how high on her it is (m).
    int lx = x % 512;
    int ly = y % 512;
    int face = 0;
    int layer = 0;
    int X0 = 0;
    int Y0 = 0;
    int W = 256;
    int H = 104;
    float hiY = max(0.1, t0.w);
    float height = 0.0;
    bool upright = true;
    if (ly < 208)
    {
        face = lx / 256;
        layer = ly / 104;
        X0 = face * 256;
        Y0 = layer * 104;
    }
    else if (ly < 416)
    {
        face = 2 + (ly - 208) / 104;
        layer = min(lx / 170, 2);
        X0 = layer * 170;
        Y0 = 208 + (face - 2) * 104;
        W = 170;
    }
    else
    {
        int idx = min(lx / 128, 3);
        face = 4 + idx / 2;
        layer = idx % 2;
        X0 = idx * 128;
        Y0 = 416;
        W = 128;
        H = 96;
        upright = false;
    }
    float A = (lx - X0 + 0.5) / W;
    float B = (ly - Y0 + 0.5) / H;
    height = upright ? B * hiY : (face == 4 ? (layer == 1 ? 0.85 : 0.4) : (layer == 1 ? 0.75 : 0.3)) * hiY;
    int band = clamp((int)floor(height / 0.25), 0, 7);
    float4 k0 = float4(1.0, 1.0, 1.0, 1.0);
    float4 k1 = k0;
    float4 m0 = k0;
    float4 m1 = k0;
    float4 u0 = float4(0.0, 0.0, 0.0, 0.0);
    float4 u1 = u0;
    Tiles.Get((tile - 1) * 7 + 1, k0);
    Tiles.Get((tile - 1) * 7 + 2, k1);
    Tiles.Get((tile - 1) * 7 + 3, m0);
    Tiles.Get((tile - 1) * 7 + 4, m1);
    Tiles.Get((tile - 1) * 7 + 5, u0);
    Tiles.Get((tile - 1) * 7 + 6, u1);
    float keep = band < 4 ? k0[band] : k1[band - 4];
    float most = band < 4 ? m0[band] : m1[band - 4];
    float unwash = band < 4 ? u0[band] : u1[band - 4];
    // The water's washing (a ford, rain), by her bands; mud thrown up her again covers what the jet washed.
    c.x *= keep;
    c.w *= 1.0 - unwash;
    // The frame's splats: as thick as they come, up to as thick as her band's dirt allows (what struck
    // already thicker stays so).
    float h0 = 0.0;
    float h1 = 0.0;
    Hits.GetGridValue(x, y, 0, h0);
    Hits.GetGridValue(x, y, 1, h1);
    if (h0 > 0.0 && h1 > 0.05)
    {
        c.x = max(c.x, min(c.x + h0, most));
        c.y = max(c.y, 0.95);
        c.z = max(c.z * 0.85, h1);
        c.w *= 1.0 - saturate(h0 * 3.0);
    }
    else if (h0 > 0.0)
    {
        // The washer's water struck here (lumpiness 0): that share of the coat off, what is left soaked, her band
        // mud washed.
        c.x *= 1.0 - h0;
        c.y = 1.0;
        c.w += (1.0 - c.w) * saturate(h0 * 3.0);
    }
    // Runs: thick wet mud on an upright face creeps down a little, in streaks (a texel's column by its hash).
    if (upright && ly + 1 < Y0 + H && frac(sin(x * 12.9898) * 43758.5453) < 0.3)
    {
        float ax = 0.0;
        float aw = 0.0;
        CoatGrid.GetGridValue(x, y + 1, 0, ax);
        CoatGrid.GetGridValue(x, y + 1, 1, aw);
        if (aw > 0.75 && ax > 0.45 && c.x < ax - 0.2) c.x = lerp(c.x, ax - 0.2, 0.02);
    }
    // A jet (scrubs it off, soaked, her band mud washed there too) or a daub (for the tests).
    for (int s = 0; s < U_SpotCount; ++s)
    {
        float4 s0 = float4(0.0, 0.0, 0.0, 0.0);
        float4 s1 = s0;
        Spots.Get(s * 2, s0);
        if ((int)(s0.x + 0.5) != tile || (int)(s0.y + 0.5) != face * 4 + layer) continue;
        Spots.Get(s * 2 + 1, s1);
        float2 e = float2((A - s0.z) / max(0.0001, s1.x), (B - s0.w) / max(0.0001, s1.y));
        float dd = dot(e, e);
        if (dd >= 1.0) continue;
        float f = 1.0 - dd;
        if (s1.w > 0.0)
        {
            c.x = saturate(c.x + s1.w * f);
            c.y = max(c.y, 0.8);
            c.z = max(c.z, 0.8);
        }
        else
        {
            c.x *= lerp(1.0, s1.z, f);
            c.y = max(c.y, f);
            c.w = max(c.w, f);
        }
    }
    // Drying, and a full wash.
    c.y *= t0.z;
    if (t0.y > 0.5) c = float4(0.0, 0.0, 0.0, 0.0);
}
else
{
    c = float4(0.0, 0.0, 0.0, 0.0);
}
c = saturate(c);
// (The grid keeps a byte a channel: rounded at random, so changes smaller than a step (drying, the tread's
// packing over 20 s) still come true on average instead of rounding away every frame.)
float4 dz = frac(sin(float4(1.0, 2.0, 3.0, 4.0) * 17.23 + dot(float3(x, y, U_Frame), float3(12.9898, 78.233, 0.7131))) * 43758.5453);
c = floor(c * 255.0 + dz) / 255.0;
int ign = 0;
CoatGrid.SetGridValue(x, y, 0, c.x, ign);
CoatGrid.SetGridValue(x, y, 1, c.y, ign);
CoatGrid.SetGridValue(x, y, 2, c.z, ign);
CoatGrid.SetGridValue(x, y, 3, c.w, ign);
CoatRT.SetRenderTargetValue(true, x, y, c);
