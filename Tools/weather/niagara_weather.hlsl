// The Niagara rain, splashes, snow and ground mist (Docs/Weather.md "Rain and snow"): the bodies of the
// Custom HLSL nodes in /Game/Weather/NS_DIRain, NS_DIRainSplash, NS_DISnow and NS_DIMist, all GPU
// emitters. UDIWeatherNiagaraBuilder (Source/DeadIron/Weather/DIWeatherNiagaraBuilder.cpp, run by
// Tools/ue_build_weather.py) cuts this file at the //== lines, puts each emitter's own constants in front
// of its body (box size, fades, which alpha) and puts the COVER section where a body says //@cover.
//
// What each body can use: the particle's attributes (Particles.*, the extra ones the builder adds:
// DIState four random numbers the particle keeps, DILand seconds since a flake landed), Engine.Time and
// Engine.DeltaTime, ADIWeatherFx's user parameters (User.*, set every frame), and two data interfaces
// on pins: CoverTex (the cover picture, FCoverGrid: r the height rain stops at in each 50 cm cell round
// the camera, Open = -1e7 where nothing is known; g 1 where that is water's surface) and Collision (the scene's depth, for what moves: a
// truck driving into the rain).
//
// The bodies read each user parameter through a local the builder declares first (U_Eye for User.Eye
// and so on: Niagara's custom HLSL won't take a swizzle on a namespaced name). The user parameters
// (all cm, cm/s, seconds):
//   Eye       the camera (simulation space)       Lead   where the boxes are centred ahead of a moving camera
//   EyeVel    the camera's velocity               CoverEye  the camera's x, y modulo the cover picture's span, its z
//   Cover     x cell, y cells across, z on, w span
//   Wind      x, y the wind (gusting), z how hard it gusts now 0..1
//   Gust      x gust 0..1, y, z the way the wind blows, w the curtains' phase
//   Fall      the mean fall speed                 Life   the near drops' lifetime
//   Px        one drawn pixel's width on what is 1 cm away (the view's angle over the pixels drawn across it)
//   Shape     x a middling drop's width (its own: 1 to 2 mm), z stretch (s of motion drawn), w longest streak
//   TruckAt   the nearest truck's middle from the camera, TruckX  x, y her nose's way (unit), z half her length,
//             w half her width (0: none near), TruckVel her velocity: where the drops that ping off her land
//   CabGlass  her windscreen, from TruckAt: x, y its foot (how far along her nose's way, how high), z, w its head;
//             CabBack how far along is behind her hindmost seat (1e6: no cab), CabRoof how far along her roof's
//             top reaches forward (-1e6: no roof); all of them along CabNose and up CabUp, her own nose's way and
//             her own up (unit: she leans on a slope), not the world's
//   Alpha     x near, y far opacity               Tint   colour (rgb)
//   Flake     x a flake's size, y how hard the air swirls them
//   Mist      x opacity, y swirl, z size          Splash x how hard it hits (droplet speed), y droplet opacity
//
//== COVER
// In: cp (the place, simulation space), eye. Out: stopZ, the height (simulation space) rain stops at
// over cp: a roof, a cab, the ground, water's surface; far below where nothing is known. stopWater: 1 on water.
float stopZ = -1.0e7;
float stopWater = 0.0;
{
    float2 dc = cp.xy - eye.xy;
    float reach = 0.5 * U_Cover.x * U_Cover.y - U_Cover.x;
    if (U_Cover.z > 0.5 && max(abs(dc.x), abs(dc.y)) < reach)
    {
        int n = (int)(U_Cover.y + 0.5);
        int2 cc = (int2)floor((U_CoverEye.xy + dc) / U_Cover.x);
        cc = ((cc % n) + n) % n;
        float4 texel = float4(0.0, 0.0, 0.0, 0.0);
        CoverTex.LoadTexture2D(cc.x, cc.y, 0, texel);
        stopZ = texel.r - U_CoverEye.z + eye.z;
        stopWater = texel.g;
    }
}
//== CAB
// In: hitAt, what the scene's depth has there (or a drop's place). Out: inCab, whether that is inside the nearest truck's cab, seen
// through her windscreen (her glass isn't in the scene's depth, so a drop meant for it found her dash behind it).
bool inCab = false;
{
    // In her own frame (CabNose, CabUp), so her cab stays her cab when she leans: nose down in a ditch at 25 degrees,
    // her roof's back was higher than over her glass's head and her seat lower than it, and the rain fell inside it.
    float3 cabSide = cross(U_CabUp, U_CabNose);
    float3 rel = hitAt - U_Eye - U_TruckAt;
    float along = dot(rel, U_CabNose);
    float up = dot(rel, U_CabUp);
    float glassAt = lerp(U_CabGlass.x, U_CabGlass.z, saturate((up - U_CabGlass.y) / max(U_CabGlass.w - U_CabGlass.y, 1.0)));
    float across = abs(dot(rel, cabSide));
    // (A little over: a streak drawn round its middle reaches a few centimetres in from outside.)
    // From a seat in her, all there is to see within her cab's plan is its inside, up to the roof: the header over
    // the screen too, which is above the glass.
    float eyeAlong = -dot(U_TruckAt, U_CabNose);
    float eyeAcross = abs(dot(U_TruckAt, cabSide));
    bool sat = eyeAlong > U_CabBack && eyeAlong < U_CabGlass.x && eyeAcross < U_TruckX.w && -dot(U_TruckAt, U_CabUp) < U_CabGlass.w + 15.0;
    // (The scene's depth is a frame old, and she has moved on since: at speed her scuttle's inside read as outside.)
    float moved = sat ? min(length(U_EyeVel) * Engine.DeltaTime * 1.5, 120.0) : 0.0;
    // Over her glass's head, as far forward as her roof (a cab-forward truck's reaches past her glass, and the cover
    // picture's 50 cm cells round its front edge let the rain fall inside it, seen through its rust).
    float front = glassAt + 6.0 + moved;
    if (up > U_CabGlass.w) front = max(front, U_CabRoof + 6.0 + moved);
    inCab = along > U_CabBack && along < front && up < U_CabGlass.w + (sat ? 80.0 : 6.0) && across < U_TruckX.w;
}
//== RAIN_SPAWN
// A drop somewhere in the box round the camera (all of it at once, so rain that starts fills the air at
// once), never under cover; its own random numbers kept: x its size (so its fall speed), y how it takes
// the gusts, z its brightness, w its lifetime.
float3 eye = U_Eye;
float3 ctr = eye + U_Lead;
float4 s = float4(rand(1.0f), rand(1.0f), rand(1.0f), rand(1.0f));
float3 cp = float3(ctr.x + (rand(1.0f) * 2.0 - 1.0) * Half, ctr.y + (rand(1.0f) * 2.0 - 1.0) * Half, eye.z - Below + rand(1.0f) * (Below + Above));
//@cover
float top = eye.z + Above;
float life = U_Life * LifeScale * lerp(0.75, 1.25, s.w);
if (stopZ > cp.z)
{
    if (stopZ + 50.0 < top) cp.z = lerp(stopZ + 50.0, top, rand(1.0f));
    else life = 0.0;
}
Particles.Position = cp;
Particles.DIState = s;
Particles.Lifetime = life;
Particles.Velocity = float3(0.0, 0.0, -U_Fall);
Particles.SpriteSize = float2(0.01, 0.01);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(0.0, Soft, s.z, 0.0);
//== RAIN_UPDATE
// Falls at its own speed (5 to 9 m/s by drop size), carried by the wind and its gusts; the box wraps
// round the camera (the drops stay put in the world as you drive through them); a drop that reaches
// a roof, a cab or the ground (the cover picture) or anything in front of it on screen (the depth:
// a truck that moved under it) starts again at the top. Drawn as a streak along the way it moves
// against the camera, as long as it moves in Shape.z seconds (motion blur), fading in near the eye and
// out at the box's edge, thicker in the curtains the gusts drive across the yard.
float dt = Engine.DeltaTime;
float3 eye = U_Eye;
float3 ctr = eye + U_Lead;
float4 s = Particles.DIState;
float k = lerp(0.8, 1.22, s.x);
float g = 1.0 + 0.4 * U_Wind.z * (s.y - 0.5);
float3 v = float3(U_Wind.x * g, U_Wind.y * g, -U_Fall * k);
float3 cp = Particles.Position + v * dt;
float2 rel = cp.xy - ctr.xy;
rel -= 2.0 * Half * floor((rel + Half) / (2.0 * Half));
cp.xy = ctr.xy + rel;
bool again = cp.z < eye.z - Below || cp.z > eye.z + Above + 400.0;
//@cover
if (cp.z < stopZ) again = true;
// (Nor inside the nearest truck's cab, blown in under her roof: the cover picture's cells are 50 cm.)
{
    float3 hitAt = cp;
    //@cab
    if (inCab) again = true;
}
if (!again && UseDepth > 0.5)
{
    float sceneDepth = -1.0;
    float3 cam = float3(0.0, 0.0, 0.0);
    bool inView = false;
    float3 hitAt = float3(0.0, 0.0, 0.0);
    float3 hitN = float3(0.0, 0.0, 1.0);
    Collision.QuerySceneDepthGPU(cp, sceneDepth, cam, inView, hitAt, hitN);
    if (inView && sceneDepth > 0.0)
    {
        float dp = length(cp - cam);
        float ds = length(hitAt - cam);
        if (dp > ds + 3.0 && dp < ds + 80.0) again = true;
    }
}
if (again)
{
    cp.xy = ctr.xy + (float2(rand(1.0f), rand(1.0f)) * 2.0 - 1.0) * Half;
    cp.z = eye.z + Above - rand(1.0f) * 150.0;
}
float3 rv = v - U_EyeVel;
float dist = length(cp - eye);
// As wide as the drop is: most 1 to 2 mm, a few near 4. Narrower than a pixel and a half it is drawn that wide and
// as much fainter as it covers less of it, so a far drop is a faint hair and never a fat dash. (Until 0.16.0 it was
// 2.5 mm plus 1.2 mm a metre away, four times that in the far layer: 6 cm at 10 m. "surely these arent realistic
// sized rain drops".)
float own = U_Shape.x * lerp(0.6, 2.0, s.x * s.x * s.x);
float width = max(own, dist * U_Px * 1.5);
float cover = max(own / width, 0.12);
float len = clamp(length(rv) * U_Shape.z * Stretch, width, min(U_Shape.w * Longest, dist * 0.25 + width));
float fade = cover * smoothstep(Fade.x, Fade.y, dist) * (1.0 - smoothstep(Fade.z, Fade.w, dist));
if (dist < Nearest || again) fade = 0.0;
float across = dot(cp.xy, U_Gust.yz) * 0.01;
float curtain = 1.0 - saturate(U_Gust.x) * 0.55 * (0.5 + 0.5 * sin(across * 0.2513 - U_Gust.w));
Particles.Position = cp;
Particles.Velocity = rv;
Particles.SpriteSize = float2(width, len);
Particles.Color = float4(U_Tint.rgb * lerp(0.7, 1.3, s.z), saturate(LayerAlpha * fade * curtain));
//== SNOW_SPAWN
// A flake somewhere in the box round the camera, never under cover; its own random numbers: x its size
// (big flakes fall faster), y how fast it tumbles, z its spin, w its place in the swirl.
float3 eye = U_Eye;
float3 ctr = eye + U_Lead;
float4 s = float4(rand(1.0f), rand(1.0f), rand(1.0f), rand(1.0f));
float3 cp = float3(ctr.x + (rand(1.0f) * 2.0 - 1.0) * Half, ctr.y + (rand(1.0f) * 2.0 - 1.0) * Half, eye.z - Below + rand(1.0f) * (Below + Above));
//@cover
float top = eye.z + Above;
float life = U_Life * LifeScale * lerp(0.75, 1.25, rand(1.0f));
if (stopZ > cp.z)
{
    if (stopZ + 50.0 < top) cp.z = lerp(stopZ + 50.0, top, rand(1.0f));
    else life = 0.0;
}
Particles.Position = cp;
Particles.DIState = s;
Particles.DILand = 0.0;
Particles.Lifetime = life;
Particles.SpriteRotation = rand(1.0f) * 360.0;
Particles.SpriteSize = float2(0.01, 0.01);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(1.0, Soft, s.z, 0.0);
//== SNOW_UPDATE
// Falls at about a metre a second (big flakes faster), drifts with the wind and is swirled by the air
// (a curl noise: eddies that carry flakes round without bunching them), tumbling as it goes (spinning,
// and flattening as it turns edge on). Where it meets a roof, a bonnet or the ground (the cover picture,
// or the depth for what moves) it settles, stops and fades in a couple of seconds, then starts again
// at the top.
float dt = Engine.DeltaTime;
float t = Engine.Time;
float3 eye = U_Eye;
float3 ctr = eye + U_Lead;
float4 s = Particles.DIState;
float land = Particles.DILand;
float3 cp = Particles.Position;
float3 v = float3(0.0, 0.0, 0.0);
bool again = false;
if (land > 0.0)
{
    land += dt;
    if (land > 2.0) again = true;
}
else
{
    float fall = U_Fall * lerp(0.7, 1.35, s.x);
    float ph = s.w * 6.2831853;
    float3 q = cp / 180.0;
    float3 curl = float3(cos(q.y + t * 0.71 + ph) - cos(q.z * 1.3 + t * 0.53),
                         cos(q.z + t * 0.61) - cos(q.x * 1.1 + t * 0.83 + ph),
                         0.35 * (cos(q.x + t * 0.97) - cos(q.y * 1.2 + t * 0.43)));
    float swirl = U_Flake.y * (1.0 + 1.5 * saturate(U_Wind.z));
    // (And its own flutter: a flake sways side to side as it falls, rocking on the air, each at its own pace;
    // a drop doesn't. Without it, steady flakes read as slow rain.)
    float fa = s.z * 6.2831853;
    float fl = sin(t * lerp(1.6, 3.8, s.y) + ph) * lerp(12.0, 35.0, s.x);
    float3 flutter = float3(cos(fa), sin(fa), 0.0) * fl + float3(0.0, 0.0, cos(t * lerp(3.2, 7.6, s.y) + ph) * 8.0);
    v = float3(U_Wind.x, U_Wind.y, -fall) + curl * swirl + flutter;
    cp += v * dt;
    float2 rel = cp.xy - ctr.xy;
    rel -= 2.0 * Half * floor((rel + Half) / (2.0 * Half));
    cp.xy = ctr.xy + rel;
    if (cp.z < eye.z - Below || cp.z > eye.z + Above + 400.0) again = true;
    //@cover
    if (!again && cp.z < stopZ)
    {
        if (stopZ - cp.z < 40.0) { cp.z = stopZ + 0.5; land = 0.001; }
        else again = true;
    }
    if (!again && land <= 0.0 && UseDepth > 0.5)
    {
        float sceneDepth = -1.0;
        float3 cam = float3(0.0, 0.0, 0.0);
        bool inView = false;
        float3 hitAt = float3(0.0, 0.0, 0.0);
        float3 hitN = float3(0.0, 0.0, 1.0);
        Collision.QuerySceneDepthGPU(cp, sceneDepth, cam, inView, hitAt, hitN);
        if (inView && sceneDepth > 0.0)
        {
            float dp = length(cp - cam);
            float ds = length(hitAt - cam);
            if (dp > ds + 1.0 && dp < ds + 40.0) { cp = hitAt + hitN * 0.5; land = 0.001; }
        }
    }
}
if (again)
{
    cp.xy = ctr.xy + (float2(rand(1.0f), rand(1.0f)) * 2.0 - 1.0) * Half;
    cp.z = eye.z + Above - rand(1.0f) * 150.0;
    land = 0.0;
}
float size = U_Flake.x * lerp(0.5, 1.3, s.x) * Wide;
float tumble = abs(cos(t * lerp(1.5, 4.0, s.y) + s.w * 6.2831853));
float dist = length(cp - eye);
float fade = smoothstep(Fade.x, Fade.y, dist) * (1.0 - smoothstep(Fade.z, Fade.w, dist));
if (dist < Nearest || again) fade = 0.0;
if (land > 0.0) fade *= 1.0 - saturate(land / 2.0);
// Never smaller on screen than about two pixels (a far flake is drawn that big but fainter, as much light
// as it would give): a flake a few metres off is otherwise lost between the pixels.
float least = dist * 0.0018;
if (size < least) { fade *= size / least; size = least; }
Particles.Position = cp;
Particles.DILand = land;
Particles.Velocity = v - U_EyeVel;
// (Turning as it falls it narrows a little, never to a streak.)
Particles.SpriteSize = float2(size, size * (land > 0.0 ? 1.0 : 0.72 + 0.28 * tumble));
Particles.SpriteRotation = Particles.SpriteRotation + (land > 0.0 ? 0.0 : dt * lerp(-140.0, 140.0, s.z));
Particles.Color = float4(U_Tint.rgb, saturate(LayerAlpha * fade));
//== SPLASH_SPAWN
// Where drops land round you, more the harder it rains, most of them near, on the real surface they land on:
// the cover picture says how high rain stops round there (in 50 cm cells: a truck's bonnet and her cab's roof
// share one), and the scene's depth finds the surface itself, its place and which way it faces. A splash goes
// only where that surface is in view, faces up and is open to the sky (as high as the cover picture's stop
// over it: not under a roof, a cab or a truck). Six droplets a splash: five a crown of 2 to 4 mm thrown up a few
// centimetres off the surface (along its normal) and out all round it, the sixth the bounce, straight up the middle
// and highest; each falls back and is gone as it lands. They share a place, picked by a hash of the group and the
// frame. (Off the cover picture's cell heights alone they hung
// in the air over a bonnet or sank into a cab's roof.)
float3 eye = U_Eye;
uint grp = (uint)(ExecIndex() / 6);
uint h = grp * 747796405u + (uint)(Engine.Time * 240.0) * 2891336453u + 12345u;
h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
float r1 = (float)(h & 0xffffu) / 65535.0;
float r2 = (float)(h >> 16) / 65535.0;
float rad = 700.0 * sqrt(r1) + 60.0;
float ang = r2 * 6.2831853;
float3 cp = eye + U_Lead * 0.3 + float3(cos(ang) * rad, sin(ang) * rad, 0.0);
//@cover
float life = 0.2;
float3 n = float3(0.0, 0.0, 1.0);
if (stopZ < eye.z - 1500.0) life = 0.0;
else if (stopWater > 0.5) cp.z = stopZ + 0.5;
else
{
    float sceneDepth = -1.0;
    float3 cam = float3(0.0, 0.0, 0.0);
    bool inView = false;
    float3 hitAt = float3(0.0, 0.0, 0.0);
    float3 hitN = float3(0.0, 0.0, 1.0);
    Collision.QuerySceneDepthGPU(float3(cp.xy, stopZ), sceneDepth, cam, inView, hitAt, hitN);
    // (The cover picture's stop over where the surface found is: open to the sky if it is as high.)
    float stopThere = -1.0e7;
    {
        float2 dc = hitAt.xy - eye.xy;
        int nc = (int)(U_Cover.y + 0.5);
        int2 cc = (int2)floor((U_CoverEye.xy + dc) / U_Cover.x);
        cc = ((cc % nc) + nc) % nc;
        float4 tx = float4(0.0, 0.0, 0.0, 0.0);
        CoverTex.LoadTexture2D(cc.x, cc.y, 0, tx);
        stopThere = tx.r - U_CoverEye.z + eye.z;
    }
    // (Grass and leaves at the ground's height (their blades face every way): the drop lands on the ground
    // among them, where the cover picture says, facing up. A face looking sideways well off the ground is a
    // panel's side, a wall: rain doesn't land there.)
    //@cab
    bool blades = hitN.z < 0.35 && abs(hitAt.z - stopThere) < 40.0;
    if (inCab || !inView || sceneDepth <= 0.0 || (hitN.z < 0.35 && !blades) || hitAt.z < stopThere - 25.0 || length(hitAt.xy - eye.xy) > 1500.0) life = 0.0;
    cp = blades ? float3(hitAt.xy, stopThere + 0.5) : hitAt + hitN * 0.3;
    n = blades ? float3(0.0, 0.0, 1.0) : normalize(hitN);
}
// The crown: each of the five a fifth round from the last, a little uneven; the sixth up its middle.
bool mid = ExecIndex() % 6 == 5;
float way = r1 * 41.0 + ((float)(ExecIndex() % 6) + (rand(1.0f) - 0.5) * 0.5) * 1.2566371;
float3 t1 = normalize(cross(n, abs(n.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float3 t2 = cross(n, t1);
float spread = (mid ? 8.0 : lerp(30.0, 75.0, rand(1.0f))) * U_Splash.x;
float lift = (mid ? lerp(110.0, 170.0, rand(1.0f)) : lerp(55.0, 115.0, rand(1.0f))) * U_Splash.x;
float size = mid ? lerp(0.3, 0.42, rand(1.0f)) : lerp(0.18, 0.32, rand(1.0f));
if (life > 0.0) life = 2.0 * lift * max(n.z, 0.3) / 980.0 + 0.02; // (up and back down)
float4 s = float4(U_Splash.y * lerp(0.6, 1.0, rand(1.0f)), size, rand(1.0f), 0.0);
Particles.Position = cp;
Particles.Velocity = (t1 * cos(way) + t2 * sin(way)) * spread + n * lift;
Particles.Lifetime = life;
Particles.DIState = s;
Particles.SpriteSize = float2(size, size);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(0.0, 0.3, s.z, 0.0);
//== SPLASH_UPDATE
float dt = Engine.DeltaTime;
float4 s = Particles.DIState;
float3 v = Particles.Velocity;
v.z -= 980.0 * dt;
float3 cp = Particles.Position + v * dt;
float na = saturate(Particles.NormalizedAge);
float dist = length(cp - U_Eye);
// (Its own size; narrower than a pixel and a half, that wide and as much fainter.)
float least = dist * U_Px * 1.5;
float size = s.y;
float faint = 1.0;
if (size < least) { faint = max(size / least, 0.1); size = least; }
Particles.Position = cp;
Particles.Velocity = v;
Particles.SpriteSize = float2(size, clamp(length(v - U_EyeVel) * 0.0167, size, 12.0));
// (Bounced off her bonnet or scuttle and through her windscreen: her glass stops it.)
float3 hitAt = cp;
//@cab
Particles.Color = float4(U_Tint.rgb, inCab ? 0.0 : saturate(s.x * faint * (1.0 - na * na * na * na)));
//== PING_SPAWN
// The drops that strike the nearest truck: pinging off her bonnet, roof, wings and bed, hard, so they bounce higher
// and wider than off the ground, and go along with her (they leave the metal she carries at her own speed). Up to
// five places tried over her plan for one where the scene's depth has her: in view, facing up a little, open to the
// sky. Four droplets a drop, one of them straight up.
float3 eye = U_Eye;
uint grp = (uint)(ExecIndex() / 4);
float life = 0.0;
float3 cp = eye;
float3 n = float3(0.0, 0.0, 1.0);
float turn = 0.0;
float3 mid0 = eye + U_TruckAt;
float2 nose = U_TruckX.xy;
float2 side = float2(-nose.y, nose.x);
for (uint k = 0u; k < 5u && life <= 0.0 && U_TruckX.w > 1.0 && U_Cover.z > 0.5; ++k)
{
    uint h = grp * 747796405u + (uint)(Engine.Time * 240.0) * 2891336453u + k * 277803737u + 54321u;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    float r1 = (float)(h & 0xffffu) / 65535.0;
    float r2 = (float)(h >> 16) / 65535.0;
    float2 at = mid0.xy + nose * (r1 * 2.0 - 1.0) * U_TruckX.z + side * (r2 * 2.0 - 1.0) * U_TruckX.w;
    int nc = (int)(U_Cover.y + 0.5);
    int2 cc = (int2)floor((U_CoverEye.xy + at - eye.xy) / U_Cover.x);
    cc = ((cc % nc) + nc) % nc;
    float4 tx = float4(0.0, 0.0, 0.0, 0.0);
    CoverTex.LoadTexture2D(cc.x, cc.y, 0, tx);
    // (Her height there is the cover picture's, or about her bonnet's where that cell is a frame or two old.)
    float z = tx.r - U_CoverEye.z + eye.z;
    if (z < mid0.z || z > mid0.z + 350.0) z = mid0.z + 60.0;
    float sceneDepth = -1.0;
    float3 cam = float3(0.0, 0.0, 0.0);
    bool inView = false;
    float3 hitAt = float3(0.0, 0.0, 0.0);
    float3 hitN = float3(0.0, 0.0, 1.0);
    Collision.QuerySceneDepthGPU(float3(at, z), sceneDepth, cam, inView, hitAt, hitN);
    if (!inView || sceneDepth <= 0.0 || hitN.z < 0.2) continue;
    //@cab
    if (inCab) continue;
    float2 off = hitAt.xy - mid0.xy;
    if (abs(dot(off, nose)) > U_TruckX.z || abs(dot(off, side)) > U_TruckX.w || hitAt.z < mid0.z - 10.0) continue;
    int2 c2 = (int2)floor((U_CoverEye.xy + hitAt.xy - eye.xy) / U_Cover.x);
    c2 = ((c2 % nc) + nc) % nc;
    CoverTex.LoadTexture2D(c2.x, c2.y, 0, tx);
    // (Under her roof or her load's: dry.)
    if (hitAt.z < tx.r - U_CoverEye.z + eye.z - 90.0) continue;
    cp = hitAt + hitN * 0.3;
    n = normalize(hitN);
    turn = r1 * 41.0;
    life = 1.0;
}
bool mid = ExecIndex() % 4 == 3;
float way = turn + ((float)(ExecIndex() % 4) + (rand(1.0f) - 0.5) * 0.6) * 2.0943951;
float3 t1 = normalize(cross(n, abs(n.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float3 t2 = cross(n, t1);
float lift = mid ? lerp(150.0, 260.0, rand(1.0f)) : lerp(70.0, 170.0, rand(1.0f));
float spread = mid ? lerp(5.0, 40.0, rand(1.0f)) : lerp(50.0, 130.0, rand(1.0f));
float size = lerp(0.18, 0.35, rand(1.0f));
if (life > 0.0) life = 2.0 * lift / 980.0 * lerp(0.8, 1.1, rand(1.0f));
Particles.Position = cp;
Particles.Velocity = U_TruckVel + (t1 * cos(way) + t2 * sin(way)) * spread + n * lift;
Particles.Lifetime = life;
Particles.DIState = float4(saturate(U_Splash.y * 1.3) * lerp(0.7, 1.0, rand(1.0f)), size, rand(1.0f), 0.0);
Particles.SpriteSize = float2(size, size);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(0.0, 0.3, 0.5, 0.0);
//== RING_SPAWN
// A ring spreading where a drop hits water (a burn, a ford, the sea, as the cover picture marks it), lying
// flat on its surface; up to six places tried for one on water. With none there, the flat of a drop's impact on a
// hard wet surface in view (concrete, a panel, bare ground; not grass): a thin ring a few centimetres across, gone
// in a seventh of a second.
float3 eye = U_Eye;
float life = 0.0;
float3 cp = eye;
for (int k = 0; k < 6 && life <= 0.0; ++k)
{
    float rad = 600.0 * sqrt(rand(1.0f)) + 80.0;
    float ang = rand(1.0f) * 6.2831853;
    float3 at = eye + U_Lead * 0.3 + float3(cos(ang) * rad, sin(ang) * rad, 0.0);
    float2 dc = at.xy - eye.xy;
    if (U_Cover.z < 0.5) break;
    int nc = (int)(U_Cover.y + 0.5);
    int2 cc = (int2)floor((U_CoverEye.xy + dc) / U_Cover.x);
    cc = ((cc % nc) + nc) % nc;
    float4 tx = float4(0.0, 0.0, 0.0, 0.0);
    CoverTex.LoadTexture2D(cc.x, cc.y, 0, tx);
    if (tx.g < 0.5 || tx.r < -1.0e6) continue;
    cp = float3(at.xy, tx.r - U_CoverEye.z + eye.z + 0.3);
    life = lerp(0.35, 0.6, rand(1.0f));
}
float3 n = float3(0.0, 0.0, 1.0);
float widest = lerp(6.0, 12.0, rand(1.0f));
if (life <= 0.0 && U_Cover.z > 0.5)
{
    float rad = 450.0 * sqrt(rand(1.0f)) + 80.0;
    float ang = rand(1.0f) * 6.2831853;
    cp = eye + U_Lead * 0.3 + float3(cos(ang) * rad, sin(ang) * rad, 0.0);
    //@cover
    float sceneDepth = -1.0;
    float3 cam = float3(0.0, 0.0, 0.0);
    bool inView = false;
    float3 hitAt = float3(0.0, 0.0, 0.0);
    float3 hitN = float3(0.0, 0.0, 1.0);
    Collision.QuerySceneDepthGPU(float3(cp.xy, stopZ), sceneDepth, cam, inView, hitAt, hitN);
    //@cab
    if (!inCab && stopWater < 0.5 && inView && sceneDepth > 0.0 && hitN.z > 0.9 && abs(hitAt.z - stopZ) < 12.0 && length(hitAt.xy - eye.xy) < 700.0)
    {
        cp = hitAt + hitN * 0.2;
        n = normalize(hitN);
        widest = lerp(2.5, 5.0, rand(1.0f));
        life = lerp(0.1, 0.17, rand(1.0f));
    }
}
Particles.Position = cp;
Particles.Lifetime = life;
Particles.DIState = float4(U_Splash.y * lerp(0.5, 1.0, rand(1.0f)), widest, rand(1.0f), 0.0);
Particles.SpriteFacing = n;
Particles.SpriteAlignment = normalize(cross(n, float3(0.0, 1.0, 0.0)));
Particles.SpriteSize = float2(1.0, 1.0);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(0.0, 0.0, 0.0, 0.0);
//== RING_UPDATE
float4 s = Particles.DIState;
float na = saturate(Particles.NormalizedAge);
float size = lerp(1.0, s.y, sqrt(na));
Particles.SpriteSize = float2(size, size);
Particles.Color = float4(U_Tint.rgb, saturate(s.x * (1.0 - na)));
Particles.DynamicMaterialParameter = float4(na, 0.0, s.z, 0.0);
//== MIST_SPAWN
// A bank of mist low over the ground somewhere within 30 m (on the ground the cover picture knows, else
// about the ground under the camera), lit by what's round it; it lives seven to twelve seconds.
float3 eye = U_Eye;
float4 s = float4(rand(1.0f), rand(1.0f), rand(1.0f), rand(1.0f));
float rad = sqrt(rand(1.0f)) * 3000.0 + 150.0;
float ang = rand(1.0f) * 6.2831853;
float3 cp = eye + U_Lead * 0.5 + float3(cos(ang) * rad, sin(ang) * rad, 0.0);
//@cover
float ground = stopZ;
if (ground < eye.z - 1500.0 || ground > eye.z + 100.0) ground = eye.z - 170.0;
cp.z = ground + lerp(10.0, 130.0, rand(1.0f));
Particles.Position = cp;
Particles.Lifetime = lerp(7.0, 12.0, s.w);
Particles.DIState = s;
Particles.SpriteRotation = s.z * 360.0;
Particles.SpriteSize = float2(1.0, 1.0) * U_Mist.z * lerp(0.6, 1.2, s.x);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(s.y, s.z, 0.0, 0.0);
//== MIST_UPDATE
// Drifts with the wind, low (a little lift and settle), swirling and turning in the gusts; fades in and
// out over its life, out near the camera (no hard edge through the lens) and far off.
float dt = Engine.DeltaTime;
float t = Engine.Time;
float3 eye = U_Eye;
float4 s = Particles.DIState;
float na = saturate(Particles.NormalizedAge);
float3 cp = Particles.Position;
float3 q = cp / 900.0;
float ph = s.w * 6.2831853;
float3 curl = float3(cos(q.y + t * 0.21 + ph) - cos(q.z * 1.3 + t * 0.17),
                     cos(q.z + t * 0.19) - cos(q.x * 1.1 + t * 0.23 + ph),
                     0.15 * (cos(q.x + t * 0.27) - cos(q.y * 1.2 + t * 0.13)));
float gust = saturate(U_Wind.z);
float3 v = float3(U_Wind.x * 0.75, U_Wind.y * 0.75, 0.0) + curl * U_Mist.y * (1.0 + 2.0 * gust);
cp += v * dt;
float size = U_Mist.z * lerp(0.6, 1.2, s.x) * (1.0 + 0.5 * na);
float dist = length(cp - eye);
float nearFade = saturate((dist - 120.0) / (0.5 * size + 1.0));
float farFade = 1.0 - smoothstep(2600.0, 3300.0, dist);
Particles.Position = cp;
Particles.Velocity = v;
Particles.SpriteSize = float2(size, size * lerp(0.45, 0.7, s.y));
Particles.SpriteRotation = Particles.SpriteRotation + dt * (s.z - 0.5) * 16.0 * (1.0 + 3.0 * gust);
Particles.Color = float4(U_Tint.rgb, saturate(U_Mist.x * sin(3.14159265 * na) * nearFade * farFade));
//== RUNOFF_SPAWN
// Water running off the edges in the rain and while it drains (Docs/Weather.md "Lying snow", runoff): a
// stream pouring off a roof's edge, a gutter, a truck's sill, wherever the cover picture drops 60 cm or more
// to the cell beside it. One of 96 spots near the camera, held four seconds: the first edge found among
// eight cells tried (a hash of the spot and the time); none found, the particle isn't born.
float3 eye = U_Eye;
float cell = U_Cover.x;
int n = (int)(U_Cover.y + 0.5);
uint spot = (uint)(rand(1.0f) * 96.0);
uint bucket = (uint)floor(Engine.Time / 4.0);
float life = 0.0;
float3 cp = eye;
float3 vel = float3(0.0, 0.0, 0.0);
float ground = eye.z - 2000.0;
for (int t = 0; t < 8 && life <= 0.0; ++t)
{
    uint h = spot * 747796405u + bucket * 2891336453u + (uint)t * 277803737u + 12345u;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    float r1 = (float)(h & 0xffffu) / 65535.0;
    float r2 = (float)(h >> 16) / 65535.0;
    float2 dc = (float2(r1, r2) * 2.0 - 1.0) * 1500.0;
    if (U_Cover.z < 0.5) break;
    int2 cc = (int2)floor((U_CoverEye.xy + dc) / cell);
    int2 c0 = ((cc % n) + n) % n;
    float4 tx = float4(0.0, 0.0, 0.0, 0.0);
    CoverTex.LoadTexture2D(c0.x, c0.y, 0, tx);
    if (tx.r < -1.0e6) continue;
    for (int d = 0; d < 4 && life <= 0.0; ++d)
    {
        int2 dd = d == 0 ? int2(1, 0) : d == 1 ? int2(-1, 0) : d == 2 ? int2(0, 1) : int2(0, -1);
        int2 c1 = (((cc + dd) % n) + n) % n;
        float4 tn = float4(0.0, 0.0, 0.0, 0.0);
        CoverTex.LoadTexture2D(c1.x, c1.y, 0, tn);
        if (tn.r < -1.0e6 || tx.r - tn.r < 60.0) continue;
        // On the edge between the two cells, somewhere along it (fixed for the spot), at the top.
        float along = frac(r1 * 7.31 + r2 * 3.17);
        float2 corner = (float2)cc * cell - U_CoverEye.xy + eye.xy;
        float2 at = corner + (dd.x != 0 ? float2(dd.x > 0 ? cell : 0.0, along * cell) : float2(along * cell, dd.y > 0 ? cell : 0.0));
        cp = float3(at, tx.r - U_CoverEye.z + eye.z);
        ground = tn.r - U_CoverEye.z + eye.z;
        vel = float3((float2)dd * lerp(5.0, 15.0, rand(1.0f)), -10.0);
        life = 2.5;
    }
}
// Each a drop: it gathers on the edge, swelling, hangs, then lets go (the person, 0.13.0: "wetness pouring off
// surfaces could be more like drops"). How long it hangs, s (z counts it down, w keeps the whole).
float hang = life > 0.0 ? lerp(0.15, 0.9, rand(1.0f)) : 0.0;
Particles.Position = cp;
Particles.Velocity = vel;
Particles.Lifetime = life + hang;
Particles.DIState = float4(ground, rand(1.0f), hang, hang);
Particles.SpriteSize = float2(0.01, 0.01);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(0.0, 1.0, rand(1.0f), 0.0);
//== RUNOFF_UPDATE
// Hangs on its edge swelling, then falls, a round drop drawn out a little by its speed, until it reaches what's
// below (then gone: the splashes and the rings are the rain's).
float dt = Engine.DeltaTime;
float4 s = Particles.DIState;
float3 v = Particles.Velocity;
float3 cp = Particles.Position;
bool hanging = s.z > 0.0;
float grow = 1.0;
if (hanging)
{
    s.z -= dt;
    grow = saturate(1.0 - s.z / max(s.w, 0.01));
}
else
{
    v.z -= 980.0 * dt;
    cp += v * dt;
}
// (Nor down inside the nearest truck's cab: the edges are the cover picture's, to 50 cm.)
float3 hitAt = cp;
//@cab
bool gone = cp.z < s.x || inCab;
if (gone) Particles.Lifetime = 0.0;
float dist = length(cp - U_Eye);
// (A drip is 4 to 6 mm across; never under about a pixel and a half, fainter instead.)
float drop = lerp(0.4, 0.6, s.y) * (hanging ? lerp(0.45, 1.0, grow) : 1.0);
float least = dist * 0.0009;
float faint = drop < least ? drop / least : 1.0;
float width = max(drop, least);
float3 rv = v - U_EyeVel;
Particles.Position = cp;
Particles.Velocity = v;
Particles.DIState = s;
Particles.SpriteSize = float2(width, hanging ? width * 1.2 : width * clamp(1.0 + length(rv) * 0.004, 1.0, 2.4));
Particles.Color = float4(U_Tint.rgb, gone ? 0.0 : saturate(U_Runoff.y * faint * (1.0 - smoothstep(2500.0, 3000.0, dist))));
//== WASH_CORE_SPAWN
// The pressure washer's jet (Washer/ADIPressureWasher, NS_DIWasherJet; 0.13.0, the person: "isn't using Niagara
// surely - its really bad"). Its user parameters: Nozzle (the lance's tip), Aim (where the jet meets something,
// or the end of its reach), Jet (xyz its way, w its speed, cm/s), HitN (xyz the face it meets, w 1 when it meets
// one), Look (x the stream's opacity, y the spray's, z the mist's, w the mist's size, cm), and the rates.
// The stream: a pencil of water out of the zero-degree nozzle, smooth for its first few tens of cm, fanning a
// little as it goes. Each streak strung out along its first frame's flight (no frame's clumps), living until it
// reaches what the jet meets.
float3 noz = U_Nozzle;
float3 dir = normalize(U_Jet.xyz);
float speed = max(U_Jet.w, 100.0);
float reach = length(U_Aim - noz);
float3 t1 = normalize(cross(dir, abs(dir.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float3 t2 = cross(dir, t1);
float ang = rand(1.0f) * 6.2831853;
float cone = 0.004 * sqrt(rand(1.0f));
float3 d = normalize(dir + (t1 * cos(ang) + t2 * sin(ang)) * cone);
float lead = speed * Engine.DeltaTime * rand(1.0f);
float4 s = float4(U_Look.x * lerp(0.7, 1.0, rand(1.0f)), lerp(0.22, 0.32, rand(1.0f)), rand(1.0f), 0.0);
Particles.Position = noz + d * min(lead, max(reach - 1.0, 0.0));
Particles.Velocity = d * speed * lerp(0.97, 1.02, rand(1.0f));
Particles.Lifetime = max(reach - lead, 0.0) / speed;
Particles.DIState = s;
Particles.SpriteSize = float2(s.y, speed * 0.004);
Particles.Color = float4(U_Tint.rgb, s.x);
Particles.DynamicMaterialParameter = float4(0.0, 0.0, s.z, 0.0);
//== WASH_CORE_UPDATE
// On its way: wider as the jet opens out (a few mm at the nozzle, a centimetre or so by the end of its reach),
// streaked along its flight, a touch of droop; fainter as it goes.
float dt = Engine.DeltaTime;
float4 s = Particles.DIState;
float3 v = Particles.Velocity;
v.z -= 980.0 * dt;
float na = saturate(Particles.NormalizedAge);
float3 cp = Particles.Position + v * dt;
float dist = length(cp - U_Eye);
float w = s.y * (1.0 + 3.0 * na);
float least = dist * 0.0010;
float faint = 1.0;
if (w < least) { faint = w / least; w = least; }
Particles.Position = cp;
Particles.Velocity = v;
Particles.SpriteSize = float2(w, max(w, length(v - U_EyeVel) * 0.004));
Particles.Color = float4(U_Tint.rgb, saturate(s.x * faint * (1.0 - 0.55 * na)));
//== WASH_SPRAY_SPAWN
// The jet breaking up: fine drops shed off the stream, more of them further out (it is whole for its first
// fifth), thrown out sideways a little and slowed by the air; meeting nothing, they fall away as a fine rain.
float3 noz = U_Nozzle;
float3 dir = normalize(U_Jet.xyz);
float speed = max(U_Jet.w, 100.0);
float reach = length(U_Aim - noz);
float f = lerp(0.2, 1.0, sqrt(rand(1.0f)));
float3 t1 = normalize(cross(dir, abs(dir.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float3 t2 = cross(dir, t1);
float ang = rand(1.0f) * 6.2831853;
float3 rim = t1 * cos(ang) + t2 * sin(ang);
float along = speed * lerp(0.9, 0.55, f) * lerp(0.85, 1.0, rand(1.0f));
float left = reach * (1.0 - f);
float life = U_HitN.w > 0.5 ? min(left / along, 0.25) : lerp(0.25, 0.6, rand(1.0f));
float size = lerp(0.07, 0.18, rand(1.0f));
float4 s = float4(U_Look.y * lerp(0.4, 1.0, rand(1.0f)), size, rand(1.0f), 0.0);
Particles.Position = noz + dir * reach * f + rim * (0.2 + 1.8 * f) * rand(1.0f);
Particles.Velocity = dir * along + rim * lerp(20.0, 220.0, rand(1.0f)) * f;
Particles.Lifetime = life;
Particles.DIState = s;
Particles.SpriteSize = float2(size, size);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(0.0, 0.0, s.z, 0.0);
//== WASH_SPRAY_UPDATE
// Air drag (fast, on drops this fine) and gravity; streaked by their speed.
float dt = Engine.DeltaTime;
float4 s = Particles.DIState;
float3 v = Particles.Velocity;
v *= exp(-dt * 4.0);
v.z -= 980.0 * dt;
float na = saturate(Particles.NormalizedAge);
float3 cp = Particles.Position + v * dt;
float dist = length(cp - U_Eye);
float size = s.y;
float least = dist * 0.0010;
float faint = 1.0;
if (size < least) { faint = (size / least) * (size / least); size = least; }
Particles.Position = cp;
Particles.Velocity = v;
Particles.SpriteSize = float2(size, max(size, length(v - U_EyeVel) * 0.006));
Particles.Color = float4(U_Tint.rgb, saturate(s.x * faint * (1.0 - na * na)));
//== WASH_SPLASH_SPAWN
// Where the jet meets something: it shatters into drops thrown back off the face (mostly round its mirror of the
// jet, some all round in a crown), fast and short-lived. Meeting nothing, none.
float3 dir = normalize(U_Jet.xyz);
float speed = max(U_Jet.w, 100.0);
float3 n = normalize(U_HitN.xyz);
float3 r = dir - 2.0 * dot(dir, n) * n;
float3 t1 = normalize(cross(n, abs(n.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float3 t2 = cross(n, t1);
float ang = rand(1.0f) * 6.2831853;
float3 side = t1 * cos(ang) + t2 * sin(ang);
float crown = rand(1.0f);
float3 way = crown < 0.6 ? normalize(r + side * lerp(0.2, 0.9, rand(1.0f))) : normalize(side + n * lerp(0.15, 0.7, rand(1.0f)));
float size = lerp(0.08, 0.3, rand(1.0f) * rand(1.0f));
float4 s = float4(U_Look.y * lerp(0.5, 1.0, rand(1.0f)), size, rand(1.0f), 0.0);
Particles.Position = U_Aim + n * 0.6 + side * rand(1.0f) * 2.5;
Particles.Velocity = way * speed * lerp(0.06, 0.2, rand(1.0f));
Particles.Lifetime = U_HitN.w > 0.5 ? lerp(0.15, 0.5, rand(1.0f)) : 0.0;
Particles.DIState = s;
Particles.SpriteSize = float2(size, size);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(0.0, 0.0, s.z, 0.0);
//== WASH_SPLASH_UPDATE
float dt = Engine.DeltaTime;
float4 s = Particles.DIState;
float3 v = Particles.Velocity;
v *= exp(-dt * 2.5);
v.z -= 980.0 * dt;
float na = saturate(Particles.NormalizedAge);
float3 cp = Particles.Position + v * dt;
float dist = length(cp - U_Eye);
float size = s.y;
float least = dist * 0.0010;
float faint = 1.0;
if (size < least) { faint = (size / least) * (size / least); size = least; }
Particles.Position = cp;
Particles.Velocity = v;
Particles.SpriteSize = float2(size, max(size, length(v - U_EyeVel) * 0.008));
Particles.Color = float4(U_Tint.rgb, saturate(s.x * faint * (1.0 - na)));
//== WASH_MIST_SPAWN
// The mist off where it meets: soft puffs that billow out off the face, swell, hang and drift down, kept light
// (0.8.0, the person: "too much spray, I couldn't see what I was doing"). Meeting nothing, a little at the end
// of its reach, smaller.
float3 dir = normalize(U_Jet.xyz);
float3 n = U_HitN.w > 0.5 ? normalize(U_HitN.xyz) : -dir;
float3 r = dir - 2.0 * dot(dir, n) * n;
float hit = U_HitN.w > 0.5 ? 1.0 : 0.4;
float4 s = float4(rand(1.0f), rand(1.0f), rand(1.0f), hit);
float3 jig = float3(rand(1.0f), rand(1.0f), rand(1.0f)) - 0.5;
Particles.Position = U_Aim + n * lerp(2.0, 10.0, rand(1.0f)) + jig * 8.0;
Particles.Velocity = n * lerp(25.0, 70.0, rand(1.0f)) + r * lerp(20.0, 80.0, rand(1.0f)) + jig * 40.0;
Particles.Lifetime = lerp(0.8, 1.6, rand(1.0f));
Particles.DIState = s;
Particles.SpriteRotation = s.z * 360.0;
Particles.SpriteSize = float2(8.0, 8.0);
Particles.Color = float4(U_Tint.rgb, 0.0);
Particles.DynamicMaterialParameter = float4(s.y, s.z, 0.0, 0.0);
//== WASH_MIST_UPDATE
float dt = Engine.DeltaTime;
float4 s = Particles.DIState;
float3 v = Particles.Velocity;
v *= exp(-dt * 1.8);
v.z -= 25.0 * dt;
float na = saturate(Particles.NormalizedAge);
float3 cp = Particles.Position + v * dt;
float size = lerp(8.0, U_Look.w * lerp(0.6, 1.0, s.x) * s.w, sqrt(na));
float dist = length(cp - U_Eye);
float nearFade = saturate((dist - 30.0) / (0.5 * size + 1.0));
Particles.Position = cp;
Particles.Velocity = v;
Particles.SpriteSize = float2(size, size);
Particles.SpriteRotation = Particles.SpriteRotation + dt * (s.z - 0.5) * 40.0;
Particles.Color = float4(U_Tint.rgb, saturate(U_Look.z * s.w * sin(3.14159265 * na) * nearFade));
