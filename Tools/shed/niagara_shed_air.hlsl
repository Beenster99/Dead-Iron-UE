// The shed's air (Docs/Shed.md "The air"): the bodies of the Custom HLSL nodes in /Game/Shed/NS_DIShedAir. Big
// soft volume-domain sprites (/Game/Shed/M_DIShedAir, Material Domain Volume) that the volumetric fog takes in as
// a thin haze: extinction 0.01-0.03 a metre, albedo about 0.6, so the lamps' cones and the light through the open
// front show in the dusty air indoors, and nothing of it reaches outside. UDIFxNiagaraBuilder::BuildShedAirNiagara
// (run by Tools/shed/ue_shed.py) cuts this file at the //== lines and declares each user parameter as a local
// first (U_Origin for User.Origin). ADIShedLights spawns it, one a level with a shed, and feeds it:
//
//   Origin     the shed's frame's origin at its floor (cm)      Across  its x axis in the level (unit, horizontal)
//   Box        its inside in its frame: x0, y0, x1, y1 cm       Height  floor to roof, cm
//   AirCount   lumps to make this frame (all of them at the start, then one for each that has gone)
//   Start      1 on the first frame (those made then start part way through their lives), else 0
//   Life       a lump's life, s (each fades in and out over it, so the haze never pops)
//   Dt         the frame's time, s
//
// Each lump: a sphere of haze 4.5-7 m across (many overlapping, so the haze reads even, not as balls), somewhere inside, drifting slowly (a few cm a second, mostly
// sideways, a little rising and sinking), kept inside: one that reaches a wall turns back. Particles.Color: rgb
// unused (white), a its share of the haze now (its fade times its own thickness, 0.7-1); the material makes
// extinction 0.004 a metre at a lump's heart, thinning softly to nothing at its edge; about 9 overlap anywhere.
//
//== AIR_SPAWN
float3 ax = normalize(float3(U_Across.x, U_Across.y, 0.0) + float3(0.0001, 0.0, 0.0));
float3 ay = float3(-ax.y, ax.x, 0.0);
float lx = lerp(U_Box.x + 150.0, U_Box.z - 150.0, rand(1.0f));
float ly = lerp(U_Box.y + 150.0, U_Box.w - 150.0, rand(1.0f));
float lz = lerp(80.0, max(120.0, U_Height - 150.0), pow(rand(1.0f), 1.4));
Particles.Position = U_Origin + ax * lx + ay * ly + float3(0.0, 0.0, lz);
float a = rand(1.0f) * 6.2831853;
float sp = lerp(2.0, 6.0, rand(1.0f));
Particles.Velocity = (ax * cos(a) + ay * sin(a)) * sp + float3(0.0, 0.0, (rand(1.0f) - 0.5) * 1.5);
float size = lerp(450.0, 700.0, rand(1.0f));
Particles.SpriteSize = float2(size, size);
Particles.SpriteRotation = rand(1.0f) * 360.0;
// DIState: x its own thickness (0.35-1), y its age, z its life (s; its own clock, as the mud's: the template's
// Particle State only ends it, once its life is set to 0 here).
float life = U_Life * lerp(0.8, 1.2, rand(1.0f));
// (At the start, each its own way through its life, so they don't all fade together.)
float age0 = U_Start > 0.5 ? rand(1.0f) * life * 0.9 : 0.0;
Particles.DIState = float4(lerp(0.7, 1.0, rand(1.0f)), age0, life, 0.0);
Particles.Lifetime = 100000.0;
Particles.Age = 0.0;
Particles.Color = float4(1.0, 1.0, 1.0, 0.0);
//== AIR_UPDATE
float dt = U_Dt;
float3 ax = normalize(float3(U_Across.x, U_Across.y, 0.0) + float3(0.0001, 0.0, 0.0));
float3 ay = float3(-ax.y, ax.x, 0.0);
float3 p = Particles.Position + Particles.Velocity * dt;
float3 v = Particles.Velocity;
float3 r = p - U_Origin;
float lx = dot(r, ax);
float ly = dot(r, ay);
// Kept inside: turned back off a wall, the floor or the roof (its middle a metre and more in).
if ((lx < U_Box.x + 120.0 && dot(v, ax) < 0.0) || (lx > U_Box.z - 120.0 && dot(v, ax) > 0.0)) v -= 2.0 * ax * dot(v, ax);
if ((ly < U_Box.y + 120.0 && dot(v, ay) < 0.0) || (ly > U_Box.w - 120.0 && dot(v, ay) > 0.0)) v -= 2.0 * ay * dot(v, ay);
if ((r.z < 60.0 && v.z < 0.0) || (r.z > U_Height - 100.0 && v.z > 0.0)) v.z = -v.z;
Particles.Position = p;
Particles.Velocity = v;
// Fades in over its first fifth and out over its last; gone at its end.
float4 st = Particles.DIState;
st.y += dt;
Particles.DIState = st;
if (st.y >= st.z) Particles.Lifetime = 0.0;
float t = saturate(st.y / max(1.0, st.z));
float fade = smoothstep(0.0, 0.2, t) * (1.0 - smoothstep(0.8, 1.0, t));
Particles.Color = float4(1.0, 1.0, 1.0, fade * Particles.DIState.x);
