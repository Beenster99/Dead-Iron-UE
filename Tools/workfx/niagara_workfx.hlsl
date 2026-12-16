// The workshop effects' Custom HLSL, one section for each scratch pad module (Docs/WorkshopFx.md). The systems
// in Content/Authored/Niagara/Workshop are made by hand in the Niagara editor and hold their own copy: this is
// the text that is pasted into them, kept here so it can be read, reviewed and compiled on its own
// (Tools/workfx/check_hlsl.ps1). Nothing builds the systems from it.
//
// Each "//== NAME" section starts with its node's pins ("//in" and "//out"). cm, cm/s, seconds, radians.
// Niagara draws per-particle lights and decals only from CPU emitters (NiagaraLightRendererProperties.h,
// NiagaraDecalRendererProperties.h): the sparks' lights and the puddles are small CPU emitters, the rest GPU.
// Jet modules are shared by NS_DIBlast, NS_DIPaintSpray and NS_DIOilSpray: what differs is on the pins.
//== FUME_SPAWN
//in int Id, float3 Arc, float3 N, float Heat, float2 Life, float2 Size
//out float3 Position, float3 Velocity, float Lifetime, float2 SpriteSize, float SpriteRotation, float4 Dyn
// A wisp off the pool: it starts hot and quick, straight up with a little of the plate's normal.
// Dyn: x its size at birth, y how far it grows, z the phase of its curl, w how dense it is.
float r[6];
uint s = (uint)Id * 747796405u + 2891336453u;
[unroll] for (int i = 0; i < 6; ++i) { s = s * 747796405u + 2891336453u; uint h = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; r[i] = (((h >> 22u) ^ h) & 0xFFFFFFu) / 16777216.0; }
float3 n = normalize(N + float3(0, 0, 0.0001));
float a = r[0] * 6.2831853;
Position = Arc + n * 1.2 + float3(cos(a), sin(a), 0) * r[1] * 0.8;
Velocity = float3(0, 0, lerp(22.0, 40.0, r[2])) + n * lerp(4.0, 12.0, r[3]);
Lifetime = lerp(Life.x, Life.y, r[4]);
float w = lerp(Size.x, Size.y, r[5]);
SpriteSize = float2(w, w);
SpriteRotation = (r[3] - 0.5) * 40.0;
Dyn = float4(w, lerp(7.0, 12.0, r[2]), r[0] * 6.2831853, lerp(0.6, 1.0, r[1]) * lerp(0.35, 1.0, saturate(Heat)));
//== FUME_UPDATE
//in float3 P, float3 V, float Age, float Life, float Dt, float4 Dyn, float Opacity, float3 Tint
//out float3 PO, float3 VO, float2 SO, float SubImage, float4 Color
// It rises on its own heat, which it loses as it mixes, so it slows, curls sideways and thins.
float u = saturate(Age / max(Life, 0.001));
float3 v = V;
float lift = 34.0 * exp(-Age * 0.9) + 5.0;
v.z += (lift - v.z) * (1.0 - exp(-Dt * 2.2));
float k = 0.045;
float ph = Dyn.z * 0.35;
float3 curl = float3(sin(P.z * k + ph) + 0.5 * sin(P.y * k * 2.3 - Age * 1.7), cos(P.z * k * 1.2 + ph) + 0.5 * sin(P.x * k * 2.1 + Age * 1.4), 0.0);
v.xy += (curl.xy * lerp(1.0, 11.0, smoothstep(0.0, 0.5, u)) - v.xy) * (1.0 - exp(-Dt * 1.8));
VO = v;
PO = P + v * Dt;
float w = Dyn.x * lerp(1.0, Dyn.y, pow(u, 0.7));
SO = float2(w, w);
SubImage = u * 63.0;
Color = float4(Tint, Opacity * Dyn.w * smoothstep(0.0, 0.08, u) * (1.0 - u) * (1.0 - u));
//== JET_SPAWN
//in int Id, float3 Nozzle, float3 Aim, float Speed, float Cone, float Reach, float Dt, float2 Fan, float2 Size, float Bright
//out float3 Position, float3 Velocity, float Lifetime, float2 SpriteSize, float4 Dyn
// One grain or droplet out of the nozzle, dense in the core. Fan: the cone's width across and up (1,1 round;
// 1,0.35 an HVLP gun's flat fan). Dyn: x its width, y the jet's drag on it, z its brightness, w a random.
float r[6];
uint s = (uint)Id * 747796405u + 2891336453u;
[unroll] for (int i = 0; i < 6; ++i) { s = s * 747796405u + 2891336453u; uint h = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; r[i] = (((h >> 22u) ^ h) & 0xFFFFFFu) / 16777216.0; }
float3 d = normalize(Aim + float3(0.0001, 0, 0));
float3 a1 = normalize(cross(abs(d.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0), d));
float3 a2 = cross(d, a1);
float an = Cone * sqrt(r[0]) * (0.55 + 0.45 * r[1]);
float ph = r[2] * 6.2831853;
float3 dir = normalize(d + (a1 * cos(ph) * Fan.x + a2 * sin(ph) * Fan.y) * tan(an));
float sp = Speed * lerp(0.85, 1.15, r[3]);
Velocity = dir * sp;
Position = Nozzle + dir * sp * Dt * r[4];
Lifetime = Reach / max(sp, 1.0) * lerp(0.9, 1.1, r[5]);
float w = lerp(Size.x, Size.y, r[1] * r[1]);
SpriteSize = float2(w, w);
Dyn = float4(w, lerp(0.7, 1.3, r[2]), lerp(1.0 - Bright, 1.0, r[3]), r[5]);
//== JET_UPDATE
//in float3 P, float3 V, float Age, float Life, float Dt, float4 Dyn, float3 HitAt, float3 HitNormal, float Hit, float FloorZ, float Bounce, float Stretch, float4 Tint
//out float3 PO, float3 VO, float AO, float2 SO, float4 DynO, float4 Color
// Runs after Gravity, Collision and Solve Forces have moved it. The hit plane catches what the Collision
// module's scene depth cannot see: grit ricochets there (Bounce above 0), paint is done (0), oil sticks and
// runs down (below 0). DynO.w goes past 1 once it has hit, so it hits only once; from then on it ages at a
// tenth of the rate, as its life was only the time of flight.
float3 v = V;
float age = Age;
float4 dy = Dyn;
float3 p = P;
float3 was = P - V * Dt;
float3 n = normalize(HitNormal + float3(0, 0, 0.0001));
float d0 = dot(was - HitAt, n);
float d1 = dot(p - HitAt, n);
bool struck = Hit > 0.5 && dy.w <= 1.0 && d0 >= 0.0 && d1 < 0.0 && length(p - HitAt) < 80.0;
bool turned = Bounce > 0.0 && dy.w <= 1.0 && Hit > 0.5 && dot(v, n) > 0.0 && d1 < 12.0;
if (struck || turned)
{
	if (struck) p = was + (p - was) * saturate(d0 / max(d0 - d1, 0.0001)) + n * 0.15;
	age = min(age, Life * 0.3);
	dy.w = 2.0;
	if (Bounce > 0.0)
	{
		float3 vn = n * dot(v, n);
		float3 j = frac(sin(float3(dot(was, float3(12.9, 78.2, 37.7)), dot(was, float3(39.3, 11.1, 83.1)), dot(was, float3(73.1, 52.2, 9.1)))) * 43758.5) - 0.5;
		float sp = length(v);
		v = (v - vn) * 0.4 + n * abs(dot(v, n)) * (struck ? Bounce : 0.6) + (j + n * 0.35) * sp * 0.18;
	}
	else if (Bounce < 0.0) v = float3(0.0, 0.0, -lerp(1.0, 9.0, dy.z * dy.z));
	else age = Life;
}
else if (dy.w > 1.0)
{
	age -= Dt * 0.9;
	if (Bounce > 0.0) v *= exp(-Dt * 4.0);
	else v = float3(0.0, 0.0, v.z * exp(-Dt * 0.8));
	if (Bounce < 0.0) p = was + v * Dt;
}
if (p.z < FloorZ + 0.1) { p.z = FloorZ + 0.1; v.z = abs(v.z) * max(Bounce, 0.0); v.xy *= 0.5; if (Bounce <= 0.0) age = Life; }
PO = p;
VO = v;
AO = age;
DynO = dy;
float spd = length(v);
SO = float2(dy.x, max(dy.x, spd * Stretch));
float u = saturate(age / max(Life, 0.001));
Color = float4(Tint.rgb * dy.z, Tint.a * (1.0 - u * u));
//== CLOUD_SPAWN
//in int Id, float3 HitAt, float3 HitNormal, float3 Aim, float2 Push, float2 Life, float2 Size, float Off
//out float3 Position, float3 Velocity, float Lifetime, float2 SpriteSize, float SpriteRotation, float4 Dyn
// Dust or mist where the jet lands: the air that carried the grit turns along the surface and drives it out
// in a ring. Off: how much leaves straight off the surface (1 overspray bounce-back, 0.3 blast dust).
// Dyn: x its size at birth, y how dense, z the phase it swirls with, w a random.
float r[7];
uint s = (uint)Id * 747796405u + 2891336453u;
[unroll] for (int i = 0; i < 7; ++i) { s = s * 747796405u + 2891336453u; uint h = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; r[i] = (((h >> 22u) ^ h) & 0xFFFFFFu) / 16777216.0; }
float3 n = normalize(HitNormal + float3(0, 0, 0.0001));
float3 a1 = normalize(cross(abs(n.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0), n));
float3 a2 = cross(n, a1);
float ph = r[0] * 6.2831853;
float3 ring = a1 * cos(ph) + a2 * sin(ph);
float3 along = Aim - n * dot(Aim, n);
float3 d = normalize(ring + along * 0.9 + n * Off * lerp(0.4, 1.4, r[1]));
Position = HitAt + n * 1.5 + ring * lerp(1.0, 6.0, r[2]);
Velocity = d * lerp(Push.x, Push.y, r[3] * r[3]);
Lifetime = lerp(Life.x, Life.y, r[4]);
float w = lerp(Size.x, Size.y, r[5]);
SpriteSize = float2(w, w);
SpriteRotation = r[6] * 360.0;
Dyn = float4(w, lerp(0.5, 1.0, r[1]), ph, r[6]);
//== CLOUD_UPDATE
//in float3 P, float3 V, float Age, float Life, float Dt, float4 Dyn, float3 Nozzle, float3 Aim, float Reach, float Firing, float FloorZ, float Drag, float Fall, float Grow, float AirPush, float4 Tint
//out float3 PO, float3 VO, float2 SO, float SubImage, float4 Color
// Stopped quickly by the air, then it billows, hangs and sinks at Fall; the live jet shoves what it passes
// through; on the floor it spreads out thin and settles.
float u = saturate(Age / max(Life, 0.001));
float3 v = V;
float3 ax = normalize(Aim + float3(0.0001, 0, 0));
float t = dot(P - Nozzle, ax);
float3 offAx = P - (Nozzle + ax * t);
float near = exp(-dot(offAx, offAx) / 120.0) * step(0.0, t) * step(t, Reach) * Firing;
v += ax * AirPush * near * Dt;
float k = 0.03;
float3 swirl = float3(sin(P.z * k + Dyn.z + Age * 0.8), cos(P.x * k - Dyn.z + Age * 0.6), 0.6 * sin(P.y * k + Dyn.z * 2.0 - Age * 0.7)) * 14.0 * smoothstep(0.0, 0.25, u);
float3 want = swirl + float3(0, 0, -Fall);
v = want + (v - want) * exp(-Dt * Drag);
float3 p = P + v * Dt;
float w = Dyn.x + Grow * sqrt(max(Age, 0.0)) * lerp(0.7, 1.3, Dyn.w);
float low = FloorZ + w * 0.2;
if (p.z < low) { p.z = low; v.z = max(v.z, 0.0); v.xy *= exp(-Dt * 0.6); }
PO = p;
VO = v;
SO = float2(w, w);
SubImage = u * 63.0;
Color = float4(Tint.rgb, Tint.a * Dyn.y * smoothstep(0.0, 0.06, u) * pow(1.0 - u, 1.6));
//== DROP_SPAWN
//in float4 At, float4 Vel, float4 Look
//out float3 Position, float3 Velocity, float Lifetime, float2 SpriteSize, float4 Dyn, float4 Color
// A leak's drop let go exactly as the game says. Its life is the time it takes to fall to the ground.
// Dyn: x its radius, y the ground's height, z the fluid.
Position = At.xyz;
Velocity = Vel.xyz;
float h = max(At.z - Vel.w, 0.0);
Lifetime = (Vel.z + sqrt(Vel.z * Vel.z + 2.0 * 980.0 * h)) / 980.0 + 0.001;
SpriteSize = float2(At.w, At.w) * 2.0;
Dyn = float4(At.w, Vel.w, Look.w, 0.0);
Color = float4(Look.rgb, 1.0);
//== DROP_UPDATE
//in float3 P, float3 V, float Dt, float4 Dyn
//out float3 PO, float3 VO, float2 SO
// Falls and stretches with its speed, keeping its volume.
float3 v = V;
v.z -= 980.0 * Dt;
VO = v;
PO = float3(P.xy + v.xy * Dt, max(P.z + (V.z + v.z) * 0.5 * Dt, Dyn.y));
float st = 1.0 + min(length(v) / 350.0, 1.6);
SO = float2(Dyn.x * 2.0 / sqrt(st), Dyn.x * 2.0 * st);
//== CROWN_SPAWN
//in int Id, float3 At, float Radius, float Impact
//out float3 Position, float3 Velocity, float Lifetime, float2 SpriteSize, float4 Dyn
// The little crown where a drop lands: beads thrown up and out round it, in time with how hard it hit.
// Dyn: x the bead's width, y the ground's height.
float r[5];
uint s = (uint)Id * 747796405u + 2891336453u;
[unroll] for (int i = 0; i < 5; ++i) { s = s * 747796405u + 2891336453u; uint h = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; r[i] = (((h >> 22u) ^ h) & 0xFFFFFFu) / 16777216.0; }
float ph = r[0] * 6.2831853;
float el = lerp(0.6, 1.2, r[1]);
float sp = Impact * lerp(0.12, 0.32, r[2]);
float3 o = float3(cos(ph), sin(ph), 0.0);
Position = At + o * Radius * 1.5 + float3(0, 0, 0.05);
Velocity = (o * cos(el) + float3(0, 0, sin(el))) * sp;
Lifetime = 2.0 * Velocity.z / 980.0 + 0.02;
float w = Radius * lerp(0.2, 0.6, r[3]);
SpriteSize = float2(w, w);
Dyn = float4(w, At.z, 0.0, r[4]);
//== WATER_SPAWN
//in int Id, float4 At, float4 Vel, float Water
//out float3 Position, float3 Velocity, float Lifetime, float2 SpriteSize, float4 Dyn
// Water thrown by a wheel, exactly as the game says. Dyn: x its size, y the water it falls back to, z its
// phase as it wobbles, w a random.
uint s = (uint)Id * 747796405u + 2891336453u;
uint h = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
float q = (((h >> 22u) ^ h) & 0xFFFFFFu) / 16777216.0;
Position = At.xyz;
Velocity = Vel.xyz;
Lifetime = max(Vel.w, 0.05);
SpriteSize = float2(At.w, At.w);
Dyn = float4(At.w, Water, q * 6.2831853, q);
//== WATER_UPDATE
//in float3 P, float3 V, float Age, float Life, float Dt, float4 Dyn, float Opacity
//out float3 PO, float3 VO, float AO, float2 SO, float4 Color
// Thrown as a sheet that tears into drops: it thins as it goes, drags more the smaller it is, and is done
// when it is back in the water.
float3 v = V;
float tear = exp(-Age * 2.5);
float w = Dyn.x * lerp(0.3, 1.0, tear);
v *= exp(-Dt * 0.9 / max(w, 0.5));
v.z -= 980.0 * Dt;
float3 p = P + v * Dt;
float age = Age;
if (p.z < Dyn.y && v.z < 0.0) { p.z = Dyn.y; age = Life; }
PO = p;
VO = v;
AO = age;
float spd = length(v);
SO = float2(w * (1.0 + 0.12 * sin(Age * 38.0 + Dyn.z)), w + spd * 0.011 * lerp(0.6, 1.0, tear));
float u = saturate(age / max(Life, 0.001));
Color = float4(1.0, 1.0, 1.0, Opacity * lerp(1.0, 0.6, Dyn.w) * (1.0 - smoothstep(0.8, 1.0, u)));
//== GLOW_SPAWN
//in float3 Arc, float3 N
//out float3 Position, float3 Velocity, float Lifetime, float2 SpriteSize, float4 Mat
// The weld pool's glow, and its light (a CPU emitter). Spawned 20 a second and living 0.1 s, each fading in and
// straight out again, so two always overlap and add up to one steady glow that follows the arc and is gone
// a tenth of a second after the system stops.
Position = Arc + N * 0.15;
Velocity = float3(0, 0, 0);
Lifetime = 0.1;
SpriteSize = float2(1, 1);
Mat = float4(900, 0, 0, 0);
//== GLOW_UPDATE
//in float Age, float Life, float3 Arc, float3 N, float Heat, float Arcing, float Width, float Bright, float Radius
//out float3 PO, float2 SO, float LightRadius, float4 Mat, float4 Color
// The pool cools from near white through orange to dull red as Heat falls. Mat.x: its temperature (K), which
// M_DIWeldSpark draws as a black body. Color.rgb: its light's strength; Color.a: the sprite's.
float u = saturate(Age / max(Life, 0.001));
float w = 1.0 - abs(u * 2.0 - 1.0);
float temp = 850.0 + 750.0 * saturate(Heat) + 250.0 * saturate(Arcing);
float pw = pow(temp / 1600.0, 4.0);
PO = Arc + N * 0.3;
SO = float2(1.0, 1.0) * Width * (0.6 + 0.6 * saturate(Heat));
LightRadius = Radius;
Mat = float4(temp, 0.0, 0.0, 0.0);
float on = saturate(Heat * 8.0) * w;
Color = float4(Bright * pw * on, Bright * pw * on * 0.4 * (temp / 1600.0), Bright * pw * on * 0.09, on);
//== SPARKLIGHT_SPAWN
//in float3 Arc, float3 N, float3 T, float2 Speed, float2 Life
//out float3 Position, float3 Velocity, float Lifetime, float4 Dyn
// A few of the brightest sparks carry a light (a CPU emitter beside Sparks, flown the same way). Dyn.x: its
// temperature (K).
float3 n = normalize(N + float3(0.0, 0.0, 0.0001));
float3 tw = normalize(T + float3(0.0001, 0.0, 0.0));
float3 a = n + (tw - n * 2.0 * dot(tw, n)) * 0.8 + float3(0.0, 0.0, 0.25);
float3 j = float3(rand(2.0) - 1.0, rand(2.0) - 1.0, rand(2.0) - 1.0);
float3 d = normalize(normalize(a) + j * 0.7);
float k = rand(1.0);
Position = Arc + n * 1.0;
Velocity = d * (Speed.x + (Speed.y - Speed.x) * k);
Lifetime = Life.x + (Life.y - Life.x) * rand(1.0);
Dyn = float4(2500.0 + rand(400.0), 0.0, 0.0, 0.0);
//== SPARKLIGHT_UPDATE
//in float3 P, float3 V, float Age, float Life, float Dt, float4 Dyn, float FloorZ, float Bright, float Radius
//out float3 PO, float3 VO, float4 DynO, float LightRadius, float4 Color
float3 v = V;
v.z = v.z - 980.0 * Dt;
v = v * exp(-Dt * 0.4);
float3 p = P + v * Dt;
float hit = step(p.z, FloorZ + 0.5) * step(v.z, 0.0);
p.z = max(p.z, FloorZ + 0.5);
v = float3(v.x * (1.0 - 0.45 * hit), v.y * (1.0 - 0.45 * hit), v.z * (1.0 - 1.32 * hit));
float temp = 850.0 + (Dyn.x - 850.0) * exp(-Dt * 1.6) - 220.0 * hit;
float pw = pow(max(temp - 700.0, 0.0) / 1900.0, 4.0) * saturate((Life - Age) * 8.0);
PO = p;
VO = v;
DynO = float4(temp, 0.0, 0.0, 0.0);
LightRadius = Radius;
Color = float4(Bright * pw, Bright * pw * 0.5, Bright * pw * 0.16, 1.0);
