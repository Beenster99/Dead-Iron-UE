// The Niagara exhaust (Docs/Exhaust.md "How it is drawn"): the bodies of the Custom HLSL nodes in
// /Game/Exhaust/NS_DIExhaust, all GPU emitters. UDIFxNiagaraBuilder (Source/DeadIron/Fx/DIFxNiagaraBuilder.cpp,
// run by Tools/ue_build_exhaust.py) cuts this file at the //== lines and declares each user parameter as a
// local first (U_Origin for User.Origin; Niagara's custom HLSL won't take a swizzle on a namespaced name).
//
// UDIExhaustComponent sets the user parameters every frame (all cm, cm/s, seconds, simulation space):
//   Origin     the component (the arrays' places are offsets from it, so they stay small floats)
//   PuffCount  five times how many puffs the CPU plumes have now (Sim/Exhaust Plume: her stack's and her radiator's)
//   Puffs      per puff: xyz its place, w its sprite's size across
//   PuffLook   per puff: rgb its colour (linear albedo: black, charcoal, pale grey, blue-grey, steam), a its opacity now
//   PuffMore   per puff: x its seed, y how far through its life, z how hot, w how thick it left
//   PuffVel    per puff: xyz its velocity
//   Stack      her stack's mouth      StackOut  the way out of it times her exhaust's push
//   Carry      her own velocity       Wind      xy the wind, w the roof over the stack (cm above it, 1e6 none)
//   WispRate   wisps a second         WispLook  rgb colour, a opacity (the smoke's own)
//   WispShape  x radius leaving, y growth a second, z life, w heat 0..1
//   HazeCount  4 for each hot source  Haze      per source two: (xyz its base, w strength 0..1), (x height)
//
// Puffs and Haze are the CPU's state drawn as it is this frame: spawned afresh every frame (Spawn Per
// Frame, exactly the count), shown that frame only, hidden and gone the next (SHOWN_UPDATE). Their look
// and their numbers are the tested plume's (SimTest/Exhaust), the same on every machine. The wisps are the
// GPU's own: fine curls of the same smoke torn off the stack's mouth, rising, swirling and drifting.
//
//== PUFF_SPAWN
// Each puff as five small soft curls, never one round sprite (the person: "the smoke looks like a round
// ball"): young puffs strung back along the way they go, so the smoke leaves the pipe as a thin jet; older
// ones spread round the puff's middle on curls that turn slowly, each its own size and thickness, so the
// plume's edge is ragged and wispy. Each curl's numbers come from its puff's seed and which curl it is,
// so it is the same curl frame after frame.
int i = ExecIndex();
int pi = i / Subs;
int sub = i - pi * Subs;
float4 p = float4(0.0, 0.0, 0.0, 0.0);
float4 l = float4(0.0, 0.0, 0.0, 0.0);
float4 m = float4(0.0, 0.0, 0.0, 0.0);
float4 w = float4(0.0, 0.0, 0.0, 0.0);
Puffs.Get(pi, p);
PuffLook.Get(pi, l);
PuffMore.Get(pi, m);
PuffVel.Get(pi, w);
float k = m.x * 97.31 + sub * 13.17;
float h1 = frac(sin(k * 12.9898 + 0.31) * 43758.5453);
float h2 = frac(sin(k * 78.233 + 1.71) * 43758.5453);
float h3 = frac(sin(k * 37.719 + 2.93) * 43758.5453);
float t = saturate(m.y);
float3 vel = w.xyz;
float speed = length(vel);
float3 dir = speed > 1.0 ? vel / speed : float3(0.0, 0.0, 1.0);
float3 a1 = normalize(cross(dir, abs(dir.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float3 a2 = cross(dir, a1);
float young = 1.0 - saturate(t * 5.0);
float ang = h1 * 6.2831 + Engine.Time * lerp(0.35, 1.0, h2) * (h3 > 0.5 ? 1.0 : -1.0);
float r = p.w * 0.24 * lerp(0.35, 1.0, h2) * (1.0 - 0.75 * young);
float along = (h3 - 0.5) * 2.0 * young * (speed * 0.06 + p.w * 0.3);
float3 off = (a1 * cos(ang) + a2 * sin(ang)) * r + dir * along + float3(0.0, 0.0, (h1 - 0.5) * p.w * 0.12);
float size = p.w * lerp(0.45, 0.7, h2) * (1.0 + 0.25 * young);
Particles.Position = U_Origin + p.xyz + off;
Particles.Velocity = float3(0.0, 0.0, 0.0);
Particles.SpriteSize = float2(size, size);
Particles.SpriteRotation = h1 * 360.0 + Engine.Time * lerp(-12.0, 12.0, h3);
// (The plume fades a puff in over its first tenth of life; drawn, the jet shows from the pipe's mouth,
// thinner there than once it has rolled out.)
float jet = m.w * lerp(0.75, 1.0, saturate(t * 10.0)) * (1.0 - t) * (1.0 - t);
Particles.Color = float4(l.rgb, saturate(max(l.a, jet) * lerp(0.55, 0.8, h3) * (1.0 + 0.8 * young)));
Particles.MaterialRandom = frac(m.x + sub * 0.618);
Particles.Lifetime = 1000.0;
Particles.DIState = float4(m.x, m.y, m.z, Engine.Time);
//== SHOWN_UPDATE
// Shown the frame it was spawned (whether or not the GPU runs the update on a new particle that frame);
// the frame after, hidden and its life ended (gone the frame after that).
if (Engine.Time > Particles.DIState.w + 0.00001)
{
    Particles.SpriteSize = float2(0.0, 0.0);
    Particles.Color = float4(Particles.Color.rgb, 0.0);
    Particles.Lifetime = 0.0;
}
//== WISP_SPAWN
// A curl of smoke at the stack's mouth, leaving with the exhaust's push and her own speed, its own
// random numbers kept: x, y where on the mouth, z its swirl's speed, w its swirl's phase.
float4 s = float4(rand(1.0f), rand(1.0f), rand(1.0f), rand(1.0f));
float3 off = (float3(s.x, s.y, rand(1.0f)) * 2.0 - 1.0) * U_WispShape.x * 0.5;
float3 jit = (float3(rand(1.0f), rand(1.0f), rand(1.0f)) * 2.0 - 1.0) * 18.0;
Particles.Position = U_Stack + off;
Particles.Velocity = U_StackOut * lerp(0.55, 1.1, rand(1.0f)) + U_Carry + jit;
Particles.Lifetime = U_WispShape.z * lerp(0.55, 1.15, rand(1.0f));
Particles.SpriteSize = float2(1.0, 1.0) * U_WispShape.x * 2.0;
Particles.SpriteRotation = rand(1.0f) * 360.0;
Particles.Color = float4(U_WispLook.rgb, 0.0);
Particles.MaterialRandom = rand(1.0f);
Particles.DIState = s;
//== WISP_UPDATE
// It gives up her speed and the push to the air and takes the wind, rises while it is hot (cooling as
// it goes), is stirred by a slow swirl of its own, spreads under a roof, grows, and thins to nothing.
float dt = Engine.DeltaTime;
float4 s = Particles.DIState;
float t = saturate(Particles.Age / max(Particles.Lifetime, 0.01));
float3 v = Particles.Velocity;
float k = 1.0 - exp(-dt * 1.8);
v.xy = lerp(v.xy, U_Wind.xy, k);
v.z = lerp(v.z, 0.0, 1.0 - exp(-dt * 1.3));
v.z += U_WispShape.w * 280.0 * (1.0 - t) * dt;
float ph = Engine.Time * (0.7 + 0.9 * s.z) + s.w * 6.2831;
float3 cp = Particles.Position;
float3 swirl = float3(sin(ph + cp.z * 0.021), cos(ph * 1.3 + cp.x * 0.017), 0.5 * sin(ph * 0.71 + cp.y * 0.019));
v += swirl * 70.0 * (0.3 + t) * dt;
cp += v * dt;
float roof = U_Stack.z + U_Wind.w;
if (cp.z > roof)
{
    cp.z = roof;
    v.z = min(v.z, 0.0);
    v.xy += normalize(float2(s.x - 0.5, s.y - 0.5) + 0.001) * 60.0 * dt;
}
float size = U_WispShape.x * 2.0 + U_WispShape.y * 2.0 * Particles.Age;
float a = saturate(U_WispLook.a) * smoothstep(0.0, 0.03, t) * pow(1.0 - t, 1.6);
Particles.Position = cp;
Particles.Velocity = v;
Particles.SpriteSize = float2(size, size);
Particles.SpriteRotation = Particles.SpriteRotation + dt * lerp(-25.0, 25.0, s.z);
Particles.Color = float4(U_WispLook.rgb, a);
//== HAZE_SPAWN
// Four blobs of shimmer over each hot source, rising through the column over its height and round again,
// each strongest in the middle of its rise; upright, turned to the camera (custom alignment: up).
int i = ExecIndex();
int src = i / 4;
int k = i - src * 4;
float4 a = float4(0.0, 0.0, 0.0, 0.0);
float4 b = float4(0.0, 0.0, 0.0, 0.0);
Haze.Get(src * 2, a);
Haze.Get(src * 2 + 1, b);
float h = max(b.x, 1.0);
float ph = frac(Engine.Time * 0.85 + k * 0.25 + src * 0.37);
Particles.Position = U_Origin + a.xyz + float3(0.0, 0.0, 5.0 + h * (0.12 + 0.75 * ph));
Particles.Velocity = float3(0.0, 0.0, 0.0);
Particles.SpriteAlignment = float3(0.0, 0.0, 1.0);
Particles.SpriteSize = float2(h * 0.55 * lerp(0.75, 1.25, ph), h * 0.5);
Particles.SpriteRotation = 0.0;
Particles.Color = float4(1.0, 1.0, 1.0, saturate(a.w) * sin(3.14159 * ph));
Particles.MaterialRandom = frac(src * 0.31 + k * 0.17);
Particles.Lifetime = 1000.0;
Particles.DIState = float4(0.0, 0.0, 0.0, Engine.Time);
