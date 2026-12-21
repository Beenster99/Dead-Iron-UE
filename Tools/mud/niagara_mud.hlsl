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
//    way there (clods 4-8 cm, globs 1.5-4 cm, spray 4-12 mm), or pushed off the bog onto its walls, flown
//    under gravity and air drag, every step a ray traced on the GPU against the scene's own triangles
//    (Async GPU Trace data interface: the hardware ray tracing scene, so her real shape, under her arches
//    too). Where it strikes a wheel it leaves its splat on that wheel's coat, turning with it; where it
//    strikes a truck, inside her coat box, at her face's texel (the box layout of Sim/Mud/MudBody.h's
//    MudCoatLayout and Tools/mud/coat.hlsl), from the point and the face it really met: a ragged blot for a
//    clod or a glob, flecks round a fast one, a speck for spray. What strikes anything else is gone. The
//    washer's drops scrub where they strike, are handed back to the game there (Export), and bounce off as
//    its spray.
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
//   WheelCount   wheels in Wheels; seven float4 a wheel (after its thrown bits, its smears: the bog pushed onto
//                its walls, 4.w's whole part, how deep it sinks 4.w's fraction):
//                  0 hub xyz, tyre radius        1 forward xyz (the way it rolls forward), spin rad/s (+ forward)
//                  2 up xyz (square to its axle), tread width     3 hub velocity xyz, how wet the mud is 0..1
//                  4 how deep it is down in the ground, the share of its radius x 1000, whole, + the share torn from
//                    the ground (the fraction), bow wave bits + the ground's softness 0..1, its truck,
//                    smears + depth (its bow wave's bits after its smears)
//                  5 its first bit this frame, its clods, globs and flecks of spray
//                  6 its coat's line square to its axle, turning with it (unit, world), its slot in her wheel
//                    tile + 1 (+ if its axle points out of her; 0 no coat); a bike's (no coat, its truck -9): x the height
//                    over its hub (cm) its bits must stay under, the chase camera's view (0: none)
//   ShedStart, ShedCount   the jet's bits (after the wheels'); Sheds, two float4 each: place xyz, kind (1 glob,
//                2 spray: mud knocked off; 3 the pressure washer's water, 4 its bounced spray); velocity xyz, and
//                for its water, the share of the coat each drop takes off where it strikes
//   TruckCount   trucks in Trucks; five float4 a truck: 0 her design frame's origin xyz, her tile (1..16, 0 none);
//                1 her x across (unit), her coat box's least x m; 2 her y up, its most y m; 3 her z along, its
//                least z m; 4 its most x m, most z m, her velocity along her z and along her x (cm/s: her own
//                mud strikes her at its speed less hers, and the air she drags along behind her)
//   Tiles        seven float4 a tile of the atlas (16): 0 in use, wash it all off now, wetness kept this frame,
//                her box's height m (-1: a wheel tile, her tile + 8: 1-2 each slot in a ford (the share of its radius
//                under water x 1000, whole, + this frame's wash), 3-4 each slot's tread (its grooves' packing x 999, whole, + its loose load), 5 its
//                packing's and clearing's share this frame, the coat kept; 6 how deep each slot is down in the ground, the share of its
//                radius: slots 0-3 x 999, whole, + slots 4-7 x 0.999, the fraction); 1-2 the coat kept in each dirt band this frame (8 bands of 0.25 m);
//                3-4 how thick each band may get (her band's dirt); 5-6 each band muddied again (the jet's
//                washing covered)
//   SpotCount    spots in Spots; two float4 each: 0 tile, face x 4 + layer, a, b; 1 radius in a, radius in b,
//                kept (a jet: < 1), added (a daub: > 0)
//   Hits         2048 square grid, two attributes: the frame's splats (thickness added, lumpy; lumpy 0: the washer's water, scrubbing that share off); cleared
//                before the Fling stage writes it
//   CoatGrid     2048 square grid, four attributes: the coat (thick, wet, lumpy, band mud washed off)
//   CoatRT       RT_MudCoat (2048 square RGBA8, R G B A as CoatGrid's four)
//   RayGroup     the system's ray tracing collision group (its own bits: a ray passes them)
//   Trace        the rays (Async GPU Trace: one a bit a frame, read the next)
//   Export       where the washer's drops strike, to ExportTo (ADIFlungMud): position, scrub there (0 not on a
//                truck; + 1 it knocked a fleck of mud off her, + 2 a glob; a strike of mud: -1 - what it met, 0
//                anything, 1 her, 2 a wheel), the face's normal
//
//== FLING_SPAWN
int i = ExecIndex();
// DIState: x its wheel (-1 the jet's mud and spray, sticking to nothing; -2 the jet's water, which scrubs where it
// strikes, its scrub in 0..1 as -2 - x), y its kind (0 clod, 1 glob, 2 spray, 3 water, 4 water's spray, made by a
// drop where it strikes; 5 the bog pushed onto a wheel's wall), z its size m (0: gone), w its seed.
float4 st = float4(-1.0, 2.0, 0.0, rand(1.0f));
float3 p = U_Origin;
float3 v = float3(0.0, 0.0, 0.0);
int wk = -1;
for (int k = 0; k < U_WheelCount; ++k)
{
    float4 c = float4(0.0, 0.0, 0.0, 0.0);
    float4 c4 = c;
    Wheels.Get(k * 7 + 5, c);
    Wheels.Get(k * 7 + 4, c4);
    int first = (int)(c.x + 0.5);
    int thrown = (int)(c.y + c.z + c.w + 0.5);
    int smears = (int)floor(c4.w);
    int n = thrown + smears + (int)floor(c4.y);
    if (i >= first && i < first + n)
    {
        wk = k;
        int j = i - first;
        st.y = j < (int)(c.y + 0.5) ? 0.0 : (j < (int)(c.y + c.z + 0.5) ? 1.0 : (j < thrown ? 2.0 : (j < thrown + smears ? 5.0 : 6.0)));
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
    // Real mud comes away in lumps; off a wet field's turf it is crumbs (0.16.0 threw fist-sized lumps off grass,
    // black against her headlamps).
    float lumps = lerp(0.4, 1.0, smoothstep(0.6, 0.9, frac(w4.y)));
    // How deep it stands in the ground (the share of its radius; a bog takes it to 0.75). Nothing is let go below the
    // ground's face: the ground the rays strike is the land as surveyed, not dug where she sinks, so a bit let go
    // under it fell through to the far ground 3.5 m down, never seen.
    float sunk = min(floor(w4.x) / 1000.0, 0.9);
    float torn = frac(w4.x);
    if (kind == 6)
    {
        // Its bow wave: the deep mud (or the puddle) its tread shoves ahead of it, heaped up in front where the
        // tread goes in and thrown up and out to either side, its outside most; slower than she goes, so she runs
        // on into it, along her sills, doors and bed sides. Globs and spray, flown and struck like the rest.
        // (Its outside: row 6's slot is + where its axle points out of her.)
        float4 w6 = float4(0.0, 0.0, 0.0, 0.0);
        Wheels.Get(wk * 7 + 6, w6);
        float outS = w6.w > 0.0 ? 1.0 : (w6.w < 0.0 ? -1.0 : (rand(1.0f) < 0.5 ? 1.0 : -1.0));
        float3 hv = w3.xyz - up * dot(w3.xyz, up);
        float sp = length(hv);
        float3 ahead = sp > 1.0 ? hv / sp : fwd * (spin >= 0.0 ? 1.0 : -1.0);
        float depth = clamp(frac(w4.w), 0.05, 0.3); // (a puddle on firm ground: as if sunk a little)
        float hwk = max(w2.w * 0.5, 5.0);
        // (Where its tread goes into the ground's face, ahead of its foot.)
        float halfA = acos(saturate(1.0 - depth));
        if (sunk > 0.0) halfA = max(halfA, acos(saturate((0.96 - sunk) / 1.02))); // (clear of the ground's face)
        float3 rd = -up * cos(halfA) + ahead * sin(halfA);
        // (Off its shoulders, either side of it, just ahead of its foot: what is ahead of the tread itself it
        // rolls on over. Its outside most; up as high as her doors, as fast as she ploughs. A wave's crest heaped
        // out past its outside curls back in as it falls: that is what strikes her flat sides, which she runs past
        // and never into.)
        bool outside = rand(1.0f) < 0.8;
        float side = outside ? outS : -outS;
        bool curl = outside && rand(1.0f) < 0.5;
        float off = curl ? lerp(20.0, 50.0, rand(1.0f)) : lerp(2.0, 14.0, rand(1.0f));
        p = U_Origin + w0.xyz + rd * radius * 1.02 + ahead * lerp(0.0, 10.0, rand(1.0f)) + axle * side * (hwk + off);
        // (About 0.7 of 0.13.0's speeds: half as high and half as far, the person: "50% over done".)
        float lift = clamp(sp / 250.0, 0.8, 1.6);
        v = hv * lerp(0.2, 0.5, rand(1.0f)) + up * (lift * (curl ? lerp(300.0, 560.0, rand(1.0f)) : lerp(170.0, 450.0, rand(1.0f))))
            + axle * side * (curl ? -lerp(50.0, 120.0, rand(1.0f)) : lerp(-50.0, 80.0, rand(1.0f)));
        v += (float3(rand(1.0f), rand(1.0f), rand(1.0f)) - 0.5) * 50.0;
        bool glob = rand(1.0f) < 0.55;
        st.y = glob ? 1.0 : 2.0;
        float u = rand(1.0f);
        st.z = glob ? lerp(0.015, 0.06 * lumps, u * u * u) : lerp(0.002, 0.015, u * u * u);
        st.x = wk;
    }
    else if (kind == 5)
    {
        // The bog it rolls through, pushed against its walls (either side) below the ground's face, a bit at a
        // time; sunk deep, slop carried up out of it on the wall that rises and flung up and in, over the tyre's
        // wall into its rim's dish. Each a bit of its own, flown (a few cm) and struck like any other: what it
        // meets (its wall, its rim, her) takes it.
        float depth = frac(w4.w); // (the share of its radius under the ground's face)
        float hwk = max(w2.w * 0.5, 5.0);
        float side = rand(1.0f) < 0.5 ? 1.0 : -1.0;
        float halfA = acos(saturate(1.0 - max(depth, 0.02)));
        float ang = (rand(1.0f) * 2.0 - 1.0) * halfA;
        float3 rd = -up * cos(ang) + fwd * sin(ang);
        // (The wall's own way there: w x r.)
        float3 wall = cross(axle * spin, rd * radius);
        bool slop = depth > 0.04 && rand(1.0f) < 0.45; // (0.3 left her rims near clean)
        if (slop)
        {
            // (On the side the wall comes up out of the bog.)
            ang = halfA * lerp(0.6, 1.0, rand(1.0f));
            rd = -up * cos(ang) + fwd * sin(ang);
            wall = cross(axle * spin, rd * radius);
            if (dot(wall, up) < 0.0)
            {
                ang = -ang;
                rd = -up * cos(ang) + fwd * sin(ang);
                wall = cross(axle * spin, rd * radius);
            }
            p = U_Origin + w0.xyz + rd * radius * lerp(0.75, 0.95, rand(1.0f)) + axle * side * (hwk + lerp(1.0, 4.0, rand(1.0f)));
            v = w3.xyz + wall * 0.4 + up * lerp(80.0, 150.0, rand(1.0f)) - axle * side * lerp(30.0, 80.0, rand(1.0f));
        }
        else
        {
            float rr = radius * lerp(max(0.55, 1.0 - depth * 1.1), 1.0, rand(1.0f));
            p = U_Origin + w0.xyz + rd * rr + axle * side * (hwk + lerp(2.0, 6.0, rand(1.0f)));
            v = w3.xyz - axle * side * lerp(60.0, 180.0, rand(1.0f)) + up * lerp(0.0, 40.0, rand(1.0f));
        }
        st.z = lerp(0.012, 0.03, rand(1.0f));
        st.x = wk;
    }
    else
    {
        // Where it lets go: an angle round the tread from the ground, the way the tread turns; the harder the turn
        // pulls over the mud's hold the sooner, clods and globs hold on longer than spray, torn mud leaves at once.
        float pullG = spin * spin * radius * 0.01 / 9.81;
        float over = max(0.3, pullG / lerp(2.6, 1.2, wet));
        float theta = 0.0;
        // (Where its tread has come up out of the ground, with 4% of its radius to spare.)
        float clear = sunk > 0.0 ? acos(saturate((0.96 - sunk) / 1.06)) : 0.0;
        if (rand(1.0f) < torn)
        {
            theta = max(0.35, clear) + 0.8 * rand(1.0f); // torn from the ground: a rooster tail, back and up
        }
        else
        {
            // (Off the back of the tread, mostly, up to over its top: never all round it. From where the tread
            // lifts clear of the ground, about 32 degrees past its bottom: let go lower, its kick out from the
            // tread is into the ground, and half of what it threw struck it within a frame, never seen.)
            float mean = (kind == 2 ? 0.5 : 0.8) * clamp(2.0 / over, 0.6, 1.4);
            theta = max(0.55, clear) - mean * log(max(0.000001, 1.0 - rand(1.0f)));
        }
        theta = min(theta, 2.4);
        // Carried round the top: a sticky clod or glob held in the lugs rides up past the back of the tyre and comes
        // away over its top, straight up into the arch over it, the liner and the mudguard's underside, a hand's
        // breadth off. That is what packs a real truck's arches (the person, 0.17.0: "it doesn't collect in ... the
        // wheel arches"; until then nearly all of it left low off the back, under and behind her). A third of them.
        bool carried = kind <= 1 && rand(1.0f) < 0.33;
        if (carried) theta = lerp(2.0, 2.9, rand(1.0f));
        float sgn = spin >= 0.0 ? 1.0 : -1.0;
        float3 R = (up * -cos(theta) - fwd * (sgn * sin(theta))) * radius;
        // The tread's velocity there: w x r, w the spin about the axle.
        float3 tangent = cross(axle * spin, R);
        float3 outward = R / radius;
        float across = (rand(1.0f) - 0.5) * w2.w;
        // (0.13.0 threw it half again too high and too far, the person: "50% over done in terms of height and
        // distance". Mud leaves a tread slower than the tread itself goes: it shears and stretches as it lets go.)
        float kick = kind == 2 ? lerp(30.0, 130.0, rand(1.0f)) : lerp(30.0, 100.0, rand(1.0f));
        // The tyre's shoulders throw outward too (its lugs run round onto its walls): a fan. (A wider fan only
        // threw more of it out past her: her sills' share fell, 4% to 0%.)
        float edge = across / max(1.0, w2.w * 0.5);
        float fan = edge * edge * edge * length(tangent) * 0.6;
        v = w3.xyz + tangent * lerp(0.58, 0.82, rand(1.0f)) + outward * kick + axle * ((rand(1.0f) - 0.5) * (kind == 2 ? 150.0 : 60.0) + fan * 0.75);
        // (Carried over the top: flung off outward, up into the arch, more than along the tread's way.)
        if (carried) v = w3.xyz + tangent * lerp(0.25, 0.45, rand(1.0f)) + outward * lerp(150.0, 350.0, rand(1.0f)) + axle * (rand(1.0f) - 0.5) * 40.0;
        v += (float3(rand(1.0f), rand(1.0f), rand(1.0f)) - 0.5) * 30.0;
        // Leaves just clear of the lugs.
        p = U_Origin + w0.xyz + R * 1.06 + axle * across;
        // Off its outer wall: the mud on the tyre's wall flung off it as it turns, out from its hub in the wall's own
        // plane, fanning up and back over the top of the wheel, drifting a little either way. Her panels beside
        // and above the wheel (a wing, the bed's side, a step) stand just in from that plane, so it meets them at a
        // graze and slides on along them: the long streaks that radiate up and back from a real truck's arches
        // (the person's reference, mud/side_track.png; 0.17.0: "they do not streak"). Globs and spray, a fifth.
        {
            float4 w6 = float4(0.0, 0.0, 0.0, 0.0);
            Wheels.Get(wk * 7 + 6, w6);
            float outS = w6.w > 0.0 ? 1.0 : (w6.w < 0.0 ? -1.0 : 0.0);
            if (outS != 0.0 && kind != 0 && !carried && rand(1.0f) < 0.2)
            {
                float th = lerp(max(0.7, clear), 2.7, rand(1.0f));
                float rr = radius * lerp(0.62, 0.98, rand(1.0f));
                float3 Rw = up * -cos(th) - fwd * (sgn * sin(th));
                float3 tw = cross(axle * spin, Rw * rr);
                p = U_Origin + w0.xyz + Rw * rr + axle * outS * (max(w2.w * 0.5, 5.0) + lerp(1.0, 3.0, rand(1.0f)));
                // (Out past its wall a little, as often as in: what goes out is drawn back onto her flank by the air
                // she drags (FLING_UPDATE), the rest grazes her panels in from the wall's plane.)
                v = w3.xyz + tw * lerp(0.6, 0.9, rand(1.0f)) + Rw * lerp(40.0, 160.0, rand(1.0f)) + axle * outS * lerp(-40.0, 70.0, rand(1.0f));
            }
        }
        float u = rand(1.0f);
        // Every size from a mist of tiny droplets to fist-sized lumps (the person, 0.13.0: "more variety in the size
        // of globs from tiny droplets to large lumps"): most small, a few big, as torn mud breaks up.
        st.z = kind == 0 ? lerp(0.035, 0.1, u * u) * lumps : (kind == 1 ? lerp(0.012, 0.06 * lumps, u * u * u) : lerp(0.002, 0.015, u * u * u));
        st.x = wk;
        // A bike's roost, ridden from behind: thrown no higher than under the chase camera (the person, 0.20.2: "the mud
        // that comes off the rear tyre should go underneath the 3rd person camera"). Its rise cut to what tops out there;
        // its speed back kept.
        if (w4.z < -8.5)
        {
            float4 w6 = float4(0.0, 0.0, 0.0, 0.0);
            Wheels.Get(wk * 7 + 6, w6);
            if (w6.x > 0.0)
            {
                float room = max(w6.x - (p.z - (U_Origin.z + w0.z)), 0.0);
                v.z = min(v.z, sqrt(2.0 * 981.0 * room));
            }
        }
    }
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
Particles.Scale = (st.y > 2.5 && st.y < 4.5) ? float3(0.0001, 0.0001, 0.0001) : max(float3(st.z, st.z, st.z), 0.0001);
Particles.MeshIndex = (st.y > 2.5 && st.y < 4.5) ? 4 : ((st.y > 1.5 && st.y < 2.5) ? 3 : (int)(st.w * 2.999));
Particles.MaterialRandom = rand(1.0f);
// (Its life is ended here, by the update (gone, or 3 s by its own age): never by the template's own clock.)
Particles.Lifetime = st.z > 0.0 ? 10000.0 : 0.0;
Particles.Age = 0.0; // (a slot reused keeps its last bit's age otherwise)
Particles.DIState = st;
Particles.DIRay = float4(-1.0, 1.0, 0.0, 0.0); // (no ray yet: its first goes out before it moves)
//== FLING_UPDATE
// Flight: gravity and air drag (dv/dt = -0.0022 |v| v / size, m and s). What it strikes is what its ray met:
// every frame a ray along its next step (as far as it goes in a frame and a third more, and its own half
// size), traced on the GPU against the scene's own triangles (Trace: the hardware ray tracing scene, her
// steel as it is modelled: arches, sills, tank, steps, rims, tyres, the ground; the global distance field on
// a card without ray tracing), its answer read the next frame before it moves: met, it struck there, on that
// face, and goes no further.
// (The frame's time from the game: Engine.DeltaTime reads 0 in this system's particle update.)
float dt = U_Dt;
// Its age by that time too (Particle State, ahead of this, kills it once that's past its life).
float age = Particles.Age + dt;
Particles.Age = age;
float4 st = Particles.DIState;
// DIRay: x the query its ray went out as last frame (-1 none), y 1 on its first frame (it moves once its
// first ray has gone out).
float4 ray = Particles.DIRay;
if (age > 3.0) st.z = 0.0; // (its life: 3 s)
float3 v = Particles.Velocity;
float3 p = Particles.Position;
int kind = (int)(st.y + 0.5);
// (The washer's water: its drops gone in 0.8 s (on the floor by then), its spray in 1.2.)
if ((kind == 3 && age > 0.8) || (kind == 4 && age > 1.2)) st.z = 0.0;
float sz = st.z;
bool scrub = st.x < -1.5;
float hs = sz * 50.0; // its half size, cm
// What its last ray met: where, and the face it met (looking back at it).
bool met = false;
float3 hitAt = p;
float3 n = float3(0.0, 0.0, 1.0);
if (sz > 0.0 && ray.x > -0.5)
{
    bool cv = false;
    float cd = 0.0;
    float3 cp = p;
    float3 cn = float3(0.0, 0.0, 1.0);
    Trace.ReadAsyncRayTraceGpu(true, (int)(ray.x + 0.5), cv, cd, cp, cn);
    if (cv)
    {
        met = true;
        // Where: along the ray it sent last frame (from here, along its way then: neither has changed
        // since), as far as the ray went. (Not the trace's own position: in UE 5.8 its hardware path gives
        // that back offset by the view's translation.)
        float spd0 = length(v);
        hitAt = p + (spd0 > 0.01 ? v / spd0 : float3(0.0, 0.0, -1.0)) * cd;
        float3 vd = normalize(v + float3(0.0, 0.0, 0.0001));
        float3 gn = normalize(cn + float3(0.0, 0.0, 0.00001));
        // (A two-sided face's normal may look either way: the side it came at.)
        n = dot(gn, vd) > 0.0 ? -gn : gn;
    }
}
ray.x = -1.0;
if (sz > 0.0 && dt > 0.0 && !met)
{
    if (ray.y > 0.5)
    {
        ray.y = 0.0; // (its first frame: where it lets go, its first ray sent before it moves)
    }
    else
    {
        v.z -= 981.0 * dt;
        // The air it flies through: still, but round a truck going at speed, the air she drags along (the person:
        // "some will appear on the back, due to the wind effect at higher speeds"). Behind a bluff body there is a
        // dead-air wake about two of her heights long; at its root, against her back, it turns back on itself and
        // runs at her (a recirculation, about a third of her speed toward her face), so the fine spray her rear
        // wheels leave hanging in the air behind her is carried onto her tailboard and back panels. Alongside her
        // the air her sides drag is a quarter of her speed, under her between her wheels about two fifths.
        // Spray and small globs only: a clod's weight carries it through. (Under 3 m/s she drags nothing that matters.)
        float3 air = float3(0.0, 0.0, 0.0);
        if (sz < 0.03 && kind != 3)
        {
            for (int tk = 0; tk < U_TruckCount; ++tk)
            {
                float4 a4 = float4(0.0, 0.0, 0.0, 0.0);
                Trucks.Get(tk * 5 + 4, a4);
                if (abs(a4.z) < 300.0) continue;
                float4 a0 = float4(0.0, 0.0, 0.0, 0.0);
                float4 a1 = a0;
                float4 a2 = a0;
                float4 a3 = a0;
                Trucks.Get(tk * 5, a0);
                Trucks.Get(tk * 5 + 1, a1);
                Trucks.Get(tk * 5 + 2, a2);
                Trucks.Get(tk * 5 + 3, a3);
                float3 q = (p - (U_Origin + a0.xyz)) * 0.01;
                float3 lp = float3(dot(q, a1.xyz), dot(q, a2.xyz), dot(q, a3.xyz));
                float hgt = max(a2.w, 0.5);
                if (lp.y < -0.3 || lp.y > hgt * 1.1) continue;
                float midx = 0.5 * (a1.w + a4.x);
                float halfx = max(0.25, 0.5 * (a4.x - a1.w));
                float sideOut = abs(lp.x - midx) - halfx; // m out past her side (< 0 inside her width)
                if (sideOut > 0.6) continue;
                // (m behind her back end, the way she goes: + behind her.)
                float back = a4.z > 0.0 ? a3.w - lp.z : lp.z - a4.y;
                float len = 2.0 * hgt;
                if (back > len) continue;
                float share = 0.0;
                if (back >= 0.0 && sideOut < 0.15)
                {
                    // Her wake: at its root a third again of her speed (running at her face), easing to her own
                    // speed at 0.4 of its length, then to still air at its end; thinner out past her sides.
                    float t = back / len;
                    share = t < 0.4 ? lerp(1.33, 1.0, t / 0.4) : lerp(1.0, 0.0, (t - 0.4) / 0.6);
                    share *= 1.0 - saturate(sideOut / 0.15);
                }
                else if (back < 0.0)
                {
                    share = sideOut > 0.0 ? 0.25 * (1.0 - saturate(sideOut / 0.6)) : 0.4;
                }
                air = (a3.xyz * a4.z + a1.xyz * a4.w) * share;
                // Alongside her, ahead of her back, out to 60 cm past her side: the air her flank drags is drawn in
                // toward her too (the low pressure along a bluff body's side), at up to an eighth of her speed. The
                // spray thrown out past her wheels is drawn back in onto her flank as she runs on past it: the long
                // streaks along a real truck's sides behind her wheels (0.17.0, the person: "they do not streak").
                if (back < 0.0 && sideOut > -0.05)
                {
                    float inward = 0.125 * abs(a4.z) * (1.0 - saturate(sideOut / 0.6));
                    air -= a1.xyz * (lp.x > midx ? 1.0 : -1.0) * inward;
                }
                break;
            }
        }
        float3 vm = (v - air) * 0.01;
        // (The jet's drops fly as its stream, which the air hardly slows: as a clod would.)
        vm -= 0.0022 * length(vm) * vm / (kind == 3 ? 0.06 : max(sz, 0.003)) * dt;
        v = vm * 100.0 + air;
        p += v * dt;
    }
}
// Struck: what it met. A wheel (its tread, a wall, its rim's dish), her (inside her coat box), or anything
// else (the ground, the shed's floor and walls, another truck's wheel arch is her own coat box's).
int what = 0;
int hw = -1;
bool onTread = false;
if (sz > 0.0 && met)
{
    for (int k = 0; k < U_WheelCount; ++k)
    {
        float4 a0 = float4(0.0, 0.0, 0.0, 0.0);
        float4 a1 = a0;
        float4 a2 = a0;
        Wheels.Get(k * 7, a0);
        float3 hb = U_Origin + a0.xyz;
        float Rk = max(a0.w, 10.0);
        float reach = Rk * 1.3 + 20.0;
        if (dot(hitAt - hb, hitAt - hb) > reach * reach) continue;
        Wheels.Get(k * 7 + 1, a1);
        Wheels.Get(k * 7 + 2, a2);
        float3 ax = normalize(cross(normalize(a2.xyz + float3(0.0, 0.0, 0.0001)), normalize(a1.xyz + float3(0.0, 0.0, 0.0001))) + float3(0.0, 0.0001, 0.0));
        float3 e1 = hitAt - hb;
        float b1 = dot(e1, ax);
        float r1 = length(e1 - ax * b1);
        // (Its tyre as modelled stands a little proud of the rolling radius: its lugs.)
        if (r1 < Rk * 1.05 + 1.5 && abs(b1) < a2.w * 0.5 + 3.0)
        {
            what = 2;
            hw = k;
            // (Its tread: a face looking out from its axle, out at its round.)
            onTread = abs(dot(n, ax)) < 0.6 && r1 > Rk * 0.8;
            break;
        }
    }
}
// Its splat: a ragged blot where it struck, flecks round a fast clod or glob. Wet mud flattens as it strikes:
// a glob spreads to about twice its own width, a clod (already big) a little less, more the harder they hit (at 1.1x
// globs read as specks), a spray drop a little; spread thinner for it.
float hitSpeed = length(v);
float spread = 1.0 + min(0.6, hitSpeed / 2500.0);
float rcm = kind == 2 ? max(0.8, sz * 100.0 * 1.3) : sz * 100.0 * (kind == 0 ? 1.6 : 1.8) * spread;
float add = kind == 0 ? 0.55 : (kind == 1 ? 0.38 : 0.18);
float lumpy = kind == 2 ? 0.2 : 1.0;
int flecks = (kind == 2 || kind == 5) ? 0 : (int)clamp(hitSpeed / 250.0, 0.0, 6.0);
// The bog pushed onto a wheel's wall as it rolls through it: a smear, wider than it is thick.
if (kind == 5)
{
    // (A hand's breadth or so of the bog wiped across the wall as it passes: wider than the lump that does it.)
    rcm = max(5.0, sz * 100.0 * 2.4);
    add = 0.4;
    lumpy = 0.8;
}
// The washer's water: a patch 8 cm round scrubbed (its splat the share the coat stage takes off there, its
// lumpiness 0, which no mud's is: the grid keeps bytes, 0..1, so it can't be a splat less than nothing), no flecks.
if (scrub)
{
    rcm = 8.0;
    add = clamp(-2.0 - st.x, 0.02, 0.9);
    lumpy = 0.0;
    flecks = 0;
}
// (The texel a drop of the washer's water struck, and her band's dirt there: what it knocks off.)
int gx0 = -1;
int gy0 = -1;
float bandMud = 0.0;
if (sz > 0.0)
{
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
            gx0 = col * 512 + ((int)floor(cu) + 512) % 512;
            gy0 = row * 512 + slot * 64 + clamp((int)floor(cv), v0, v1 - 1);
            for (int b = 0; b <= flecks; ++b)
            {
                float hb = frac(sin((st.w + b * 0.137) * 91.7) * 43758.5453);
                float hc = frac(sin((st.w + b * 0.291) * 47.3) * 24634.6345);
                float dist = b == 0 ? 0.0 : rcm * lerp(1.2, 2.5, hc);
                float rr = b == 0 ? rcm : max(0.5, rcm * lerp(0.15, 0.35, hc));
                float cx = cu + cos(hb * 6.2831) * dist * perU;
                float cy = cv + sin(hb * 6.2831) * dist * perV;
                // (Up to 10 texels out: a smear on a big tyre's wall spans more than 6.)
                int ra = clamp((int)ceil(rr * perU), 0, 10);
                int rb = clamp((int)ceil(rr * perV), 0, 10);
                for (int oy = -10; oy <= 10; ++oy)
                {
                    for (int ox = -10; ox <= 10; ++ox)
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
    bool herDecal = false; // (on her skin: told to the game too, drawn as a splat of its own, FDIMudStuck)
    int herFace = 0;
    for (int tk = 0; tk < U_TruckCount && (st.x > -0.5 || scrub) && met && what == 0; ++tk)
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
        bool skin = false; // her outer skin: her sides' outer layer, her ends
        if (face <= 1)
        {
            int layer = (face == 0 ? ax < 0.125 : ax > 0.875) ? 0 : 1;
            X0 = face * 256;
            Y0 = layer * 104;
            skin = layer == 0;
        }
        else if (face <= 3)
        {
            skin = true;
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
        gx0 = col * 512 + (int)floor(fx);
        gy0 = row * 512 + (int)floor(fy);
        {
            // (Her band's dirt there, which the coat's A says how much of is washed.)
            int band = clamp((int)floor(lp.y / 0.25), 0, 7);
            float4 m0 = float4(0.0, 0.0, 0.0, 0.0);
            Tiles.Get((tile - 1) * 7 + 3 + band / 4, m0);
            bandMud = m0[band % 4];
        }
        // Texels a cm, each way (a texel is a couple of cm on a side panel).
        float perA = W / max(1.0, spanA * 100.0);
        float perB = H / max(1.0, spanB * 100.0);
        // Its streak (the person: "mud has velocity, so a blob which hits the side of the truck from its own wheels
        // creates a streak of mud rather than a blob patch"). Sim/Mud/MudStuck.cpp's MudStreak, the same sums: its
        // velocity relative to her face (her own speed taken off), the part into the face flattening it, the part
        // along the face sliding it on: a thin tail from where it struck, thickening to its blob where it stops,
        // flecks thrown on ahead of it. (Keep the two the same; SimTest/Mud checks MudStreak.)
        float3 vr = v - (t3.xyz * t4.z + t1.xyz * t4.w);
        float vn = dot(vr, n);
        float3 vt = vr - n * vn;
        float vtm = length(vt) * 0.01;
        float3 axA = face <= 1 ? t3.xyz : t1.xyz;
        float3 axB = face <= 3 ? t2.xyz : t3.xyz;
        float2 sd = float2(dot(vt, axA), dot(vt, axB));
        sd = dot(sd, sd) > 0.0001 ? normalize(sd) : float2(1.0, 0.0);
        float blot = rcm;
        float slen = 0.0;
        if (kind <= 2 && !scrub)
        {
            float spreadN = 1.0 + min(0.6, abs(vn) / 2500.0);
            blot = kind == 2 ? max(0.8, sz * 100.0 * 1.3) : sz * 100.0 * (kind == 0 ? 1.6 : 1.8) * spreadN;
            if (vtm >= 0.5)
            {
                float kshare = kind == 0 ? 0.5 : (kind == 1 ? 0.8 : 1.0);
                slen = min(80.0, 1.4 * (vtm * vtm - 0.25) * kshare);
                blot *= 1.0 - 0.3 * min(1.0, slen / (4.0 * blot));
            }
        }
        // (0.17.0, the person: the coat's blots were "far too low def and they do not streak". On her skin, every clod
        // and glob and a third of the spray is told to the game, which draws it as a splat of its own on the part it
        // struck (FDIMudStuck, M_MudStuck: its blob, its tail tapering back to where it struck, at the screen's own
        // detail). Her coat then takes only a thin film of it, a soft round smear, no flecks: the shapes are the
        // decal's.)
        herDecal = skin && !scrub && st.x > -0.5 && kind <= 2 && (kind <= 1 || frac(st.w * 13.73) < 0.34);
        herFace = face;
        float film = herDecal ? 0.12 : 1.0;
        if (herDecal) flecks = 0;
        float tail = max(0.3, blot * 0.3);
        // (Its blob's middle, where it stopped; a stamp a texel along its tail.)
        float hx = fx + sd.x * slen * perA;
        float hy = fy + sd.y * slen * perB;
        int ntail = slen > 0.0 ? clamp((int)ceil(slen * max(perA, perB)), 1, 40) : 0;
        float fore = atan2(sd.y, sd.x);
        for (int b = 0; b <= flecks + ntail; ++b)
        {
            float hb = frac(sin((st.w + b * 0.137) * 91.7) * 43758.5453);
            float hc = frac(sin((st.w + b * 0.291) * 47.3) * 24634.6345);
            float cx = hx;
            float cy = hy;
            float rr = blot;
            float share = 1.0;
            if (b > flecks)
            {
                // Its tail: from where it struck (thin, little mud) to its blob (thick).
                float tt = (b - flecks - 0.5) / ntail;
                cx = fx + sd.x * slen * tt * perA;
                cy = fy + sd.y * slen * tt * perB;
                rr = lerp(tail, blot * 0.7, tt * tt);
                share = lerp(0.45, 0.85, tt);
            }
            else if (b > 0)
            {
                // Flecks round its blob: all round a square hit, thrown on ahead of a streak.
                float ang = fore + (hb - 0.5) * lerp(6.2831, 1.8, saturate(slen / 20.0));
                float dist = blot * lerp(1.6, 3.5, hc);
                rr = max(0.5, blot * lerp(0.15, 0.35, hc));
                cx = hx + cos(ang) * dist * perA;
                cy = hy + sin(ang) * dist * perB;
            }
            // (Up to 10 texels out, 20 cm or so: a big clod's splat spreads past 6.)
            int ra = clamp((int)ceil(rr * perA), 0, 10);
            int rb = clamp((int)ceil(rr * perB), 0, 10);
            for (int oy = -rb; oy <= rb; ++oy)
            {
                for (int ox = -ra; ox <= ra; ++ox)
                {
                    int gx = (int)floor(cx) + ox;
                    int gy = (int)floor(cy) + oy;
                    // (Kept inside its own region of her tile.)
                    if (gx < X0 || gx >= X0 + W || gy < Y0 || gy >= Y0 + H) continue;
                    float ex = (gx + 0.5 - cx) / max(0.5, rr * perA);
                    float ey = (gy + 0.5 - cy) / max(0.5, rr * perB);
                    float dd = sqrt(ex * ex + ey * ey);
                    // Ragged: each texel of the blot in or out by its own hash.
                    float hsh = frac(sin(dot(float2(gx, gy), float2(12.9898, 78.233)) + st.w * 17.0) * 43758.5453);
                    if (dd > (herDecal ? 1.0 : 0.75 + 0.45 * hsh)) continue;
                    float amt = add * share * film * lerp(1.0, 0.55, saturate(dd)) * lerp(0.75, 1.0, hsh);
                    int ign = 0;
                    Hits.SetGridValue(col * 512 + gx, row * 512 + gy, 0, amt, ign);
                    Hits.SetGridValue(col * 512 + gx, row * 512 + gy, 1, lumpy, ign);
                }
            }
        }
        what = 1;
        break;
    }
    if (met)
    {
        if (scrub)
        {
            // The washer's drop. Where it struck her, the mud there (her coat, and her band's dirt the coat's A hasn't
            // washed) is knocked off by it as often as there is mud to knock: the drop goes on as a fleck of it, or
            // now and then a glob, off her face back along the jet; otherwise it bounces back off the face as fine
            // spray, a fan off it (the drop itself, smaller, slower). Either way handed back to the game where it
            // struck (Export: its scrub there, + 1 a fleck of mud, + 2 a glob; 0 on nothing of hers).
            float h1 = frac(sin(st.w * 77.7 + age * 13.1) * 43758.5453);
            float h2 = frac(sin(st.w * 31.9 + age * 71.3) * 24634.6345);
            float h3 = frac(sin(st.w * 53.3 + age * 37.7) * 15731.7431);
            float h4 = frac(sin(st.w * 19.1 + age * 91.9) * 35846.1713);
            float mudThere = 0.0;
            if (gx0 >= 0)
            {
                float cth = 0.0;
                float cw = 1.0;
                CoatGrid.GetGridValue(gx0, gy0, 0, cth);
                CoatGrid.GetGridValue(gx0, gy0, 3, cw);
                mudThere = saturate(max(cth, (1.0 - cw) * bandMud * 0.35));
            }
            float knock = what != 0 ? mudThere * add * 0.9 : 0.0;
            float3 off = normalize(float3(h1, h2, h3) - 0.5 + float3(0.0, 0.0, 0.0001));
            float3 vd = normalize(v + float3(0.0, 0.0, 0.0001));
            float sent0 = what != 0 ? add : 0.0;
            if (h4 < knock)
            {
                bool glob = h4 < knock * 0.1;
                float3 away = normalize(normalize(n - vd * 0.6) + off * (glob ? 0.7 : 1.1));
                v = away * (glob ? lerp(150.0, 350.0, h2) : lerp(300.0, 700.0, h2));
                p = hitAt + n * 3.0;
                st = float4(-1.0, glob ? 1.0 : 2.0, glob ? lerp(0.01, 0.025, h3 * h3) : lerp(0.003, 0.01, h3 * h3), st.w);
                kind = glob ? 1 : 2;
                sent0 += glob ? 2.0 : 1.0;
            }
            else
            {
                float3 bounce = v - 2.0 * dot(v, n) * n;
                v = bounce * 0.12 + n * lerp(60.0, 260.0, h1) + off * lerp(40.0, 160.0, h2);
                p = hitAt + n * 1.0;
                st = float4(-1.0, 4.0, lerp(0.002, 0.005, h3), st.w);
                kind = 4;
            }
            bool sent = false;
            Export.ExportParticleData(true, hitAt, sent0, n, sent);
            age = 0.0;
            Particles.Age = 0.0;
        }
        else
        {
            // (Told to the game as a strike of mud, scrub -1: counted for the log and the checks.) What struck
            // anything that is neither a truck nor one of her wheels (a wall, a post, the shed, a fence, the ground)
            // is told with its own velocity instead of the face, scrub -10 - its kind - its size (m) x 5, for the
            // game to stick it there (ADIFlungMud, Sim/Mud/MudStuck.h; the ground it leaves be): every clod and
            // glob that strikes an upright face and one in three of the spray, a quarter of the clods and globs that
            // strike a floor. (The export holds 1024 a frame: this keeps the ground's shower out of it.)
            bool told = false;
            float pick = frac(st.w * 13.73);
            bool upright = n.z < 0.7;
            bool stick = what == 0 && st.x > -0.5 && kind <= 2 && (upright ? (kind <= 1 || pick < 0.34) : (kind <= 1 && pick < 0.25));
            // (On her skin: scrub -30 - (the face of her box it struck x 3 + its kind) - its size (m) x 5, its own
            // velocity: the game draws its streak on the part there, FDIMudStuck::StrikeTruck. Her parts have no
            // collision of their own to trace: the face says which way it looks.)
            // (A wheel's own mud striking her near that wheel, within two and a half of its radii of its hub: one in
            // three clods and globs, one in ten of the spray, told as -60 - kind - size, its velocity slot that
            // wheel's hub from where it struck. The game draws it as a streak fanning up and back from the wheel on her side beside
            // it (FDIMudStuck::StrikeFan; the person's choice, 15 Dec 2026: "physics sets amount, rule sets shape").)
            // (A wheel's own mud striking the inside of its arch, within 1.9 of its radii of its hub but clear of the tyre
            // itself (past 1.08 radii) and above the hub, on a face looking down or back at the wheel: told as -90 - kind - size, its velocity slot the face's normal (x 100). The game
            // gathers it as a lump of mud there, or adds it to one (FDIMudClumps; the person, 15 Dec 2026: "a build
            // up of mud on the inside of the wheel arches ... physical objects of mud which gather"). Four in five
            // clods and globs, a quarter of the spray.)
            bool fan = false;
            bool arch = false;
            float3 fanHub = float3(0.0, 0.0, 0.0);
            if (what == 1 && st.x > -0.5 && kind <= 2)
            {
                int fw = (int)(st.x + 0.5);
                float4 f0 = float4(0.0, 0.0, 0.0, 0.0);
                Wheels.Get(fw * 7, f0);
                float fr = max(f0.w, 10.0);
                fanHub = U_Origin + f0.xyz;
                float3 fd = hitAt - fanHub;
                float fl = max(1.0, length(fd));
                // (Over the tyre itself, not her chassis inboard of it: within its half width and a hand of its walls
                // along the axle. 0.18.0: 300 lumps built up on the Gunner's rails and bed floor behind her tyres, out
                // of sight; the person saw no arch mud.)
                float4 f1 = float4(0.0, 0.0, 0.0, 0.0);
                float4 f2 = float4(0.0, 0.0, 0.0, 0.0);
                Wheels.Get(fw * 7 + 1, f1);
                Wheels.Get(fw * 7 + 2, f2);
                float3 fax = normalize(cross(normalize(f2.xyz + float3(0.0, 0.0, 0.0001)), normalize(f1.xyz + float3(0.0, 0.0, 0.0001))) + float3(0.0, 0.0001, 0.0));
                bool overTyre = abs(dot(fd, fax)) < max(f2.w * 0.5, 5.0) + 5.0; // (round 42: at + 12 cm, and round 44 at + 8, pats built on her arches' outer edges and sills, seen from the side; round 43, at + 3, few reached her rear arches' roofs)
                // (Above the hub, any face looking down or back at the wheel: the arch's roof (the person, 16 Dec 2026:
                // "driving a truck through a bog would get VERY muddy in the wheel arches, flaps and tyre treads").)
                bool faces = dot(n, -fd / fl) > 0.55;
                bool roof = fd.z > 0.1 * fr && (n.z < -0.35 || faces);
                // (The roof only, not her lips and mudflaps below the hub: rounds 38-41's caked pats on her flaps stood
                // off their edges, as their faces' edges can't be known here, while the coat's own streaks on the flaps
                // read as one caked layer.)
                arch = overTyre && fl < 1.9 * fr && fl > 1.08 * fr && roof && frac(st.w * 5.17) < (kind <= 1 ? 0.9 : 0.35);
                fan = !arch && dot(fd, fd) < (2.5 * fr) * (2.5 * fr) && frac(st.w * 7.31) < (kind <= 1 ? 0.66 : 0.1);
            }
            // (The arch's: told from the wheel's hub as this frame has it, not as a place in the world. The game hears it a
            // few frames late, by when she has moved on, and round 37b's lumps hung in the air 30 cm behind her mudflaps
            // (the person: "some of it hangs in the air behind the flaps"). Position: the hub; velocity: where it struck
            // from the hub, whole cm, with the face's normal x 0.45 in their fractions.)
            if (arch)
                Export.ExportParticleData(true, fanHub, -90.0 - (float)kind - min(0.95, sz * 5.0), round(hitAt - fanHub) + n * 0.45, told);
            else if (fan)
                Export.ExportParticleData(true, hitAt, -60.0 - (float)kind - min(0.95, sz * 5.0), fanHub - hitAt, told);
            else if (what == 1 && herDecal)
                Export.ExportParticleData(true, hitAt, -30.0 - (float)(herFace * 3 + kind) - min(0.95, sz * 5.0), v, told);
            else if (stick)
                Export.ExportParticleData(true, hitAt, -10.0 - (float)kind - min(0.95, sz * 5.0), v, told);
            else
                Export.ExportParticleData(true, hitAt, -1.0 - (float)what, n, told);
            p = hitAt + n * min(hs, 1.0);
            st.z = 0.0;
            v = float3(0.0, 0.0, 0.0);
        }
    }
}
// Its next step's ray, sent now, read next frame.
if (st.z > 0.0 && dt > 0.0)
{
    float spd = length(v);
    float3 dir = spd > 0.01 ? v / spd : float3(0.0, 0.0, -1.0);
    float3 e = p + dir * (spd * dt * 1.35 + st.z * 50.0 + 1.0);
    int q = -1;
    bool ok = false;
    Trace.CreateAsyncRayTraceGpu(true, p, e, U_RayGroup, q, ok);
    if (ok) ray.x = q;
}
// Drawn: a clod or glob along its way, drawn out by its speed and tumbling; spray a streak (how far it goes in
// a 45th of a second, as the eye smears a fast drop, at most sixteen times its width: at 1-2 cm a round drop
// is lost a few metres off); the washer's water a short one. Gone: nothing, and its life ends.
float speed = length(v);
float3 dn = speed > 10.0 ? v / speed : float3(1.0, 0.0, 0.0);
float4 qw = dn.x < -0.9999 ? float4(0.0, 0.0, 1.0, 0.0) : normalize(float4(0.0, -dn.z, dn.y, 1.0 + dn.x));
float ang = st.w * 6.2831 + lerp(-14.0, 14.0, frac(st.w * 7.31)) * age;
float4 qr = float4(sin(ang * 0.5), 0.0, 0.0, cos(ang * 0.5));
float4 qq = float4(qw.w * qr.xyz + qr.w * qw.xyz + cross(qw.xyz, qr.xyz), qw.w * qr.w - dot(qw.xyz, qr.xyz));
Particles.Position = p;
Particles.Velocity = v;
Particles.DIState = st;
Particles.DIRay = ray;
Particles.MeshIndex = (kind == 3 || kind == 4) ? 4 : (kind == 2 ? 3 : (int)(st.w * 2.999));
if (st.z <= 0.0)
{
    Particles.Scale = float3(0.0001, 0.0001, 0.0001); // (never 0: the mesh renderer inverts its transform)
    Particles.Lifetime = 0.0;
}
else if (kind == 3 || kind == 4)
{
    // The washer's water is drawn by its own system (NS_DIWasherJet: the stream, its spray, splash and mist;
    // 0.13.0, the person: "isn't using Niagara surely - its really bad"): these drops only scrub and throw the
    // mud, unseen.
    Particles.MeshOrientation = qw;
    Particles.Scale = float3(0.0001, 0.0001, 0.0001);
}
else if (kind == 2)
{
    Particles.MeshOrientation = qw;
    Particles.Scale = kind == 2 ? float3(min(st.z * 16.0, st.z + speed * 0.01 / 45.0), st.z, st.z)
                                : float3(min(st.z * 6.0, st.z + speed * 0.01 / 120.0), st.z, st.z);
}
else
{
    Particles.MeshOrientation = qq;
    Particles.Scale = float3(st.z * (1.0 + min(1.0, speed * 0.0005)), st.z * 0.9, st.z * 0.85);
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
    float4 l0 = float4(0.0, 0.0, 0.0, 0.0);
    float4 l1 = l0;
    float4 rt = float4(0.0, 0.0, 1.0, 0.0);
    Tiles.Get((tile - 1) * 7 + 3, l0);
    Tiles.Get((tile - 1) * 7 + 4, l1);
    Tiles.Get((tile - 1) * 7 + 5, rt);
    // (Its tread's mud, rows 3-4: the grooves' packing x 999, whole, + the loose load on top, the fraction. The tread
    // shows whichever is more; its walls' band from the shoulder, the loose load and some of the packing squeezed out.)
    float lv = slot < 4 ? l0[slot] : l1[slot - 4];
    float grooves = floor(lv) / 999.0;
    float loose = frac(lv);
    float load = max(loose, grooves * 0.6);
    c.x *= rt.z;
    // A ford (the person: "cleaning of mud through the fords"): turning through standing water, every part of it that
    // dips under the water line on its way round is washed, the tread first, its walls from the shoulder in as deep
    // as the water stands at its foot, its rim's dish only in deep water. Rows 1-2, a slot each: the share of its
    // radius under water x 1000, whole, and this frame's wash, the fraction (fast turning, slow standing in it).
    {
        float4 w1 = float4(0.0, 0.0, 0.0, 0.0);
        Tiles.Get((tile - 1) * 7 + 1 + slot / 4, w1);
        float wv = w1[slot % 4];
        float under = floor(wv) / 1000.0;
        float wash = frac(wv);
        float rw = s < 24 ? (s + 0.5) / 24.0 : (s < 40 ? 1.0 : (s - 40 + 0.5) / 24.0);
        if (under > 0.0 && rw >= 1.0 - under)
        {
            c.x *= 1.0 - wash;
            c.y = 1.0;
        }
    }
    // How deep it is down in the ground now, the share of its radius (row 6: slots 0-3 x 999, whole, + slots 4-7 x
    // 0.999, the fraction). Its walls take mud only that far in from the shoulder, and a few cm more where the tread's
    // packing squeezes out (the person, 15 Dec 2026: "only the part of the tyre wall which has been submerged in mud
    // should go brown"). (Si-Beast round 24: sunk 2-3 cm, the bits and smears struck its walls 10 cm and more in.)
    float4 sk = float4(0.0, 0.0, 0.0, 0.0);
    Tiles.Get((tile - 1) * 7 + 6, sk);
    float sink = slot < 4 ? floor(sk[slot]) / 999.0 : frac(sk[slot - 4]) / 0.999;
    float rrAt = s < 24 ? (s + 0.5) / 24.0 : (s < 40 ? 1.0 : (s - 40 + 0.5) / 24.0);
    float wallReach = 1.0 - max(min(1.0, sink * 1.25 + 0.03), load * 0.14);
    float wallOk = smoothstep(wallReach - 0.03, wallReach + 0.01, rrAt);
    float h0 = 0.0;
    float h1 = 0.0;
    Hits.GetGridValue(x, y, 0, h0);
    Hits.GetGridValue(x, y, 1, h1);
    if (h0 > 0.0 && h1 > 0.05)
    {
        c.x = max(c.x, min(c.x + h0 * wallOk, 1.0));
        if (wallOk > 0.5)
        {
            c.y = max(c.y, 0.95);
            c.z = max(c.z * 0.85, h1);
        }
    }
    else if (h0 > 0.0)
    {
        c.x *= 1.0 - h0; // (the washer's water)
        c.y = 1.0;
    }
    float hsh = frac(sin(dot(float2(x * 0.37, y), float2(12.9898, 78.233))) * 43758.5453);
    // The tread packs with its load; and as it packs the mud squeezes out over its shoulders onto its walls, a
    // few cm in from the shoulder; further in only as far as it has sunk into the mud, ragged at its inner edge,
    // and the lugs rolling through it press spots of it into its rim's dish where it went that deep. Built up over time
    // as the tread is (rt.x), never painted on. Besides, its walls and its rim's dish are mudded by what strikes
    // them: the bits thrown and the bog pushed onto them (FLING kind 5). (With the tread alone packed, its walls
    // were 40% mudded and its rims 1-3% after 18 m of bog.)
    float pack = (s >= 24 && s < 40) ? 1.0 : 0.0;
    float dip = 0.0;
    if (pack < 0.5)
    {
        float rr = s < 24 ? (s + 0.5) / 24.0 : (s - 40 + 0.5) / 24.0;
        float hn = frac(sin(dot(float2(floor(x / 6.0), s), float2(41.13, 17.71))) * 24634.6345);
        // (Squeezed out over its shoulders as the tread packs: a few cm in from the shoulder, ragged.)
        float reach = 1.0 - load * lerp(0.06, 0.14, hn);
        pack = smoothstep(reach - 0.03, reach + 0.03, rr) * lerp(0.55, 0.9, hn);
        // (And as far in from the shoulder as it has sunk into the mud, all the way round as it turns: no further (the
        // person, 15 Dec 2026: "only the part of the tyre wall which has been submerged in mud should go brown. So it
        // it goes 4 inches into mud then there should be 4 inches of dirt on the tyre wall, not the whole wall").
        // Row 6: the share of its radius down in the ground now; the coat keeps the deepest. Its edge ragged, a
        // little past the ground's line where the bog wells up against the wall.)
        float sinkEdge = 1.0 - min(1.0, sink * lerp(1.0, 1.2, hn) + 0.015);
        dip = step(0.01, sink) * smoothstep(sinkEdge - 0.025, sinkEdge + 0.01, rr);
        pack = max(pack, dip * lerp(0.75, 1.0, hn));
        if (rr < 0.55) pack = max(pack, step(0.72, hn) * smoothstep(0.4, 0.8, load) * dip * 0.6);
    }
    // (A wall where it has been down in the mud reads as mud, not a faint film.)
    float target = ((s >= 24 && s < 40) ? max(loose, grooves) : max(load, 0.75 * dip)) * pack * lerp(0.45, 1.15, hsh);
    if (target > c.x + 0.02)
    {
        c.x = lerp(c.x, target, rt.x);
        c.y = max(c.y, 0.9);
        c.z = max(c.z, 0.7);
    }
    else if (pack > 0.3 && c.x > target + 0.05)
    {
        // Thrown out of the grooves (spinning fast) or worn off on firm ground: the tread's load fell.
        c.x = lerp(c.x, target, rt.y);
    }
    // (Its tread rolling through the mud now, carrying it fresh: wet through, as its walls are, not drying to a pale
    // crust while it still turns in the bog. The person, 0.18.0: "why is the mud on the tread such a different colour
    // from the tyre wall - they should be the same. Dark & wet".)
    if (s >= 24 && s < 40 && c.x > 0.03 && loose > 0.05) c.y = max(c.y, 0.92);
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
