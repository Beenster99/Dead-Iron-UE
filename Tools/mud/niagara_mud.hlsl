// The Niagara flung mud (Docs/Mud.md "The flying mud"): the bodies of the Custom HLSL nodes in
// /Game/Mud/NS_DIMudFling, all GPU emitters drawing meshes. UDIFxNiagaraBuilder
// (Source/DeadIron/Fx/DIFxNiagaraBuilder.cpp, run by Tools/ue_build_mud.py) cuts this file at the //==
// lines and declares each user parameter as a local first (U_Origin for User.Origin).
//
// ADIFlungMud sets the user parameters every frame (cm, cm/s, simulation space) from FMudFling, the CPU
// simulation that throws the mud and lays the coat where it strikes (Sim/Mud/MudFling.h; the coat and its
// washing are its, not this file's):
//   Origin      where the arrays' places are measured from (the middle of what flies)
//   GlobCount   globs in the air          GlobAt   per glob: xyz its place, w its size (m: the meshes are 1 m across)
//                                          GlobVel  per glob: xyz its velocity, w its slot in the pool (its shape, its tumble)
//   FleckCount  droplets of spray in the air, FleckAt and FleckVel likewise
//   DripCount   drips to shed off the flying globs this frame
//
// Globs and Spray are the CPU's bits drawn as they are this frame: spawned afresh every frame (exactly the
// count), shown that frame only, hidden and gone the next (MESH_SHOWN_UPDATE), so what is drawn is what
// strikes the trucks, the same on every machine. The drips are the GPU's own: fine wet droplets shed off
// the globs as they fly, falling away and shrinking.
//
//== GLOB_SPAWN
// A glob along its way (the mesh's x), rolling about it, drawn out a little by its speed, squashed by
// its own amount; one of three shapes by its slot.
int i = ExecIndex();
float4 p = float4(0.0, 0.0, 0.0, 0.0);
float4 w = float4(0.0, 0.0, 0.0, 0.0);
GlobAt.Get(i, p);
GlobVel.Get(i, w);
float K = w.w;
float3 v = w.xyz;
float speed = length(v);
float h1 = frac(sin(K * 12.9898 + 1.3) * 43758.5453);
float h2 = frac(sin(K * 78.233 + 2.1) * 43758.5453);
float h3 = frac(sin(K * 37.719 + 3.7) * 43758.5453);
float h4 = frac(sin(K * 51.117 + 4.9) * 43758.5453);
float3 d = speed > 10.0 ? v / speed : float3(1.0, 0.0, 0.0);
float4 qw = d.x < -0.9999 ? float4(0.0, 0.0, 1.0, 0.0) : normalize(float4(0.0, -d.z, d.y, 1.0 + d.x));
float ang = h1 * 6.2831 + lerp(-14.0, 14.0, h2) * (Engine.Time + K * 0.37);
float4 qr = float4(sin(ang * 0.5), 0.0, 0.0, cos(ang * 0.5));
float4 q = float4(qw.w * qr.xyz + qr.w * qw.xyz + cross(qw.xyz, qr.xyz), qw.w * qr.w - dot(qw.xyz, qr.xyz));
float S = p.w;
Particles.Position = U_Origin + p.xyz;
Particles.Velocity = v;
Particles.MeshOrientation = q;
Particles.Scale = float3(S * (1.0 + min(0.6, speed * 0.0003)), S * 0.9, S * 0.85 * lerp(0.75, 1.0, h3));
Particles.MeshIndex = ((int)(K + 0.5)) % 3;
Particles.MaterialRandom = h4;
Particles.Lifetime = 1000.0;
Particles.DIState = float4(S, 0.0, 0.0, Engine.Time);
//== FLECK_SPAWN
// A droplet of spray drawn as a short streak along its way: how far it goes in a 120th of a second,
// never more than six times its width.
int i = ExecIndex();
float4 p = float4(0.0, 0.0, 0.0, 0.0);
float4 w = float4(0.0, 0.0, 0.0, 0.0);
FleckAt.Get(i, p);
FleckVel.Get(i, w);
float3 v = w.xyz;
float speed = length(v);
float3 d = speed > 10.0 ? v / speed : float3(1.0, 0.0, 0.0);
float4 q = d.x < -0.9999 ? float4(0.0, 0.0, 1.0, 0.0) : normalize(float4(0.0, -d.z, d.y, 1.0 + d.x));
float S = p.w;
Particles.Position = U_Origin + p.xyz;
Particles.Velocity = v;
Particles.MeshOrientation = q;
Particles.Scale = float3(min(S * 6.0, S + speed * 0.01 / 120.0), S, S);
Particles.MeshIndex = 0;
Particles.MaterialRandom = frac(sin(w.w * 12.9898 + 0.7) * 43758.5453);
Particles.Lifetime = 1000.0;
Particles.DIState = float4(S, 0.0, 0.0, Engine.Time);
//== SHOWN_UPDATE
// Shown the frame it was spawned (whether or not the GPU runs the update on a new particle that frame);
// the frame after, shrunk to nothing and its life ended (gone the frame after that).
if (Engine.Time > Particles.DIState.w + 0.00001)
{
    Particles.Scale = float3(0.0, 0.0, 0.0);
    Particles.Lifetime = 0.0;
}
//== DRIP_SPAWN
// A drip shed off one of the flying globs: from its skin, with most of its speed and a little of its own,
// a tenth to a quarter of its size (never under 3 mm).
int n = max(U_GlobCount, 1);
int j = min(n - 1, (int)(rand(1.0f) * n));
float4 p = float4(0.0, 0.0, 0.0, 0.0);
float4 w = float4(0.0, 0.0, 0.0, 0.0);
GlobAt.Get(j, p);
GlobVel.Get(j, w);
float3 r = normalize(float3(rand(1.0f), rand(1.0f), rand(1.0f)) * 2.0 - 1.0 + 0.001);
float S = max(0.003, p.w * lerp(0.1, 0.25, rand(1.0f)));
Particles.Position = U_Origin + p.xyz + r * p.w * 40.0;
Particles.Velocity = w.xyz * lerp(0.75, 0.95, rand(1.0f)) + r * lerp(40.0, 120.0, rand(1.0f));
Particles.MeshOrientation = float4(0.0, 0.0, 0.0, 1.0);
Particles.Scale = float3(S, S, S);
Particles.MeshIndex = 0;
Particles.MaterialRandom = rand(1.0f);
Particles.Lifetime = lerp(0.2, 0.45, rand(1.0f));
Particles.DIState = float4(S, 0.0, 0.0, 0.0);
//== DRIP_UPDATE
// Falls, slowed by the air, drawn as a streak along its way, shrinking away at the end of its short life.
float dt = Engine.DeltaTime;
float S = Particles.DIState.x;
float t = saturate(Particles.Age / max(Particles.Lifetime, 0.01));
float3 v = Particles.Velocity;
v.z -= 980.0 * dt;
v *= exp(-dt * 1.5);
float speed = length(v);
float3 d = speed > 10.0 ? v / speed : float3(1.0, 0.0, 0.0);
float4 q = d.x < -0.9999 ? float4(0.0, 0.0, 1.0, 0.0) : normalize(float4(0.0, -d.z, d.y, 1.0 + d.x));
float sz = S * (1.0 - t * t * t);
Particles.Position = Particles.Position + v * dt;
Particles.Velocity = v;
Particles.MeshOrientation = q;
Particles.Scale = float3(min(sz * 6.0, sz + speed * 0.01 / 120.0), sz, sz);
