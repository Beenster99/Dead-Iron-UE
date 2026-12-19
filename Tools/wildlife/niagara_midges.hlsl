// The midges (Docs/Wildlife.md "Midges"): the bodies of the Custom HLSL nodes in /Game/Wildlife/NS_DIMidges. Tiny dark
// unlit specks (/Game/Wildlife/M_DIMidge, translucent sprites) dancing in a loose cloud: a Highland midge is about 1.5 mm,
// so here each is a 3-6 mm sprite, its wings' blur; up close they are a haze of moving dots, from a few metres a smudge in
// the air over the water. UDIFxNiagaraBuilder::BuildMidgesNiagara (run by Tools/map/ue_wildlife.py) cuts this file at
// the //== lines and declares each user parameter as a local first (U_Origin for User.Origin). ADIWildlife spawns one
// over each midge spot near the camera when FWildlife::MidgeLevel is up, and one round someone standing still there:
//
//   Origin     the cloud's middle at the ground (cm); it may move (round someone): the midges follow it
//   Radius     how far the cloud spreads (cm)
//   Level      0 none .. 1 a bad evening: how thick (the midges' own share of their life's fade times this)
//   Wind       the air's drift (cm/s): a breeze carries them off (they don't fly in more than about 3 m/s)
//   MidgeRate  midges made a second (the cloud's size over a midge's life)
//   Life       a midge's life in the cloud, s (each fades in and out over it, so the cloud never pops)
//   Dt         the frame's time, s
//
// Each midge: a point in the cloud from 20 cm to 2.2 m up, a jinking flight (a fresh random push each frame, damped
// hard), pulled back toward the cloud's middle the further it strays, rising and falling in a slow dance of its own.
//
//== MIDGE_SPAWN
float3 d = float3(rand(1.0f) - 0.5, rand(1.0f) - 0.5, 0.0);
float dl = max(0.001, length(d));
float rr = U_Radius * sqrt(rand(1.0f));
Particles.Position = U_Origin + float3(d.xy / dl * rr, lerp(20.0, 220.0, pow(rand(1.0f), 1.3)));
Particles.Velocity = (float3(rand(1.0f), rand(1.0f), rand(1.0f)) - 0.5) * 60.0;
float size = lerp(0.3, 0.6, rand(1.0f));
Particles.SpriteSize = float2(size, size);
Particles.SpriteRotation = rand(1.0f) * 360.0;
// DIState: x its own dance's phase, y its age, z its life (s; its own clock: the template's Particle State only ends
// it, once its life is set to 0 here), w its own height to dance round (cm over the cloud's middle).
float life = U_Life * lerp(0.7, 1.3, rand(1.0f));
Particles.DIState = float4(rand(1.0f) * 6.2831853, 0.0, life, Particles.Position.z - U_Origin.z);
Particles.Lifetime = 100000.0;
Particles.Age = 0.0;
Particles.Color = float4(0.012, 0.011, 0.01, 0.0);
//== MIDGE_UPDATE
float dt = U_Dt;
float4 st = Particles.DIState;
st.y += dt;
float3 p = Particles.Position;
float3 v = Particles.Velocity;
// A jink: a random push, hard damping, a pull home (sideways to the cloud's middle, up and down to its own height).
float3 kick = (float3(rand(1.0f), rand(1.0f), rand(1.0f)) - 0.5) * 2200.0;
float3 off = p - U_Origin;
float home = U_Radius > 1.0 ? saturate(length(off.xy) / U_Radius) : 1.0;
float3 pull = float3(-off.xy * (1.5 + 6.0 * home * home), (st.w + sin(st.y * 1.7 + st.x) * 35.0 - off.z) * 3.0);
v += (kick + pull) * dt;
v *= exp(-4.0 * dt);
float sp = length(v);
if (sp > 150.0) v *= 150.0 / sp;
p += (v + U_Wind) * dt;
Particles.Position = p;
Particles.Velocity = v;
Particles.DIState = st;
if (st.y >= st.z) Particles.Lifetime = 0.0;
float t = saturate(st.y / max(0.5, st.z));
float fade = smoothstep(0.0, 0.15, t) * (1.0 - smoothstep(0.85, 1.0, t));
Particles.Color = float4(0.012, 0.011, 0.01, fade * saturate(U_Level) * 0.9);
