// Dead Iron's rust field and how its rust, scale and holes are drawn (Docs/Condition.md): pasted by
// Tools/ue_build_workshop.py into the paint material's custom node (M_DIVehiclePaint), ahead of its own
// code. The rules work out the SAME field in Source/DeadIron/Sim/Condition/RustField.cpp from the same
// integer hash, and SimTest/Condition compiles this file as C++ and checks the two agree, so: scalar
// arithmetic only (one-component swizzles), float literals with a decimal point, uint for the hash.
//
// From reference/dead-iron-64766a9: src/sim/rustField.ts (rustHash, rustNoise, rustField, rustProne,
// rustStart) and src/view/pixelPaint.ts (surface rust where the field is under the bloom cut, thick
// crusted scale under the thick cut, darker and eaten thin round a hole, the hole itself).
//
//   P       the point in her design frame (m: x right, y up from her ground line, forward -z)
//   B0..B3  its rust box (TEXCOORD_1, TEXCOORD_2: distances to its piece's edges; a lying piece's lo B as -1 - lo B)
//   Up      how far its face looks up (-1..1)
struct FDIRust
{
    float RustHash(int i, int j, int k)
    {
        uint h = (uint(i + 4096) * 0x8da6b343u) ^ (uint(j + 4096) * 0xd8163841u) ^ (uint(k + 4096) * 0xcb1ab31fu);
        h = (h ^ (h >> 13u)) * 0x2c1b3c6du;
        h = h ^ (h >> 16u);
        return float(h) / 4294967296.0;
    }
    float RustNoise(float x, float y, float z)
    {
        float fx = floor(x);
        float fy = floor(y);
        float fz = floor(z);
        int i = int(fx);
        int j = int(fy);
        int k = int(fz);
        float u = x - fx;
        float v = y - fy;
        float w = z - fz;
        u = u * u * (3.0 - 2.0 * u);
        v = v * v * (3.0 - 2.0 * v);
        w = w * w * (3.0 - 2.0 * w);
        float a = lerp(RustHash(i, j, k), RustHash(i + 1, j, k), u);
        float b = lerp(RustHash(i, j + 1, k), RustHash(i + 1, j + 1, k), u);
        float c = lerp(RustHash(i, j, k + 1), RustHash(i + 1, j, k + 1), u);
        float d = lerp(RustHash(i, j + 1, k + 1), RustHash(i + 1, j + 1, k + 1), u);
        return lerp(lerp(a, b, v), lerp(c, d, v), w);
    }
    float RustField(float3 p)
    {
        return 0.62 * RustNoise(p.x * 3.2, p.y * 3.2, p.z * 3.2) + 0.38 * RustNoise(p.x * 11.0 + 17.3, p.y * 11.0 + 5.1, p.z * 11.0 + 11.7);
    }
    float RustProne(float b0, float b1, float b2, float b3, float y, float up)
    {
        float p = (1.0 - smoothstep(0.45, 1.3, y)) * 0.35;
        if (b0 + b1 > 0.0001)
        {
            float lying = b2 < -0.5 ? 1.0 : 0.0;
            float loB = lying > 0.5 ? -1.0 - b2 : b2;
            float e = min(min(b0, b1), min(loB, b3));
            float edge = (1.0 - smoothstep(0.0, 0.07, e)) * 0.75;
            float bottom = (1.0 - lying) * (1.0 - smoothstep(0.0, 0.16, b0));
            float pool = (lying > 0.5 && up > 0.7) ? 0.15 + (1.0 - smoothstep(0.0, 0.14, e)) * 0.35 : 0.0;
            p = p + max(max(edge, bottom), pool);
        }
        return min(1.0, p);
    }
    // The field where rust has started (Dead Iron rustStart).
    float RustAt(float3 p, float b0, float b1, float b2, float b3, float up)
    {
        return RustField(p) + 0.3 * (0.42 - RustProne(b0, b1, b2, b3, p.y, up));
    }
    // Smooth value noise for the drawn detail. Dead Iron drew rust in pixels, so its detail was a raw hash
    // per cell; drawn that way at Unreal's resolution every cell shows as a hard square (build 23: the rust
    // on the doors and sills in big blocky pixels). Every bit of drawn-only detail goes through this.
    // (Turned off the axes, so the noise's own lattice never lines up with a panel's edges.)
    float Smooth(float3 p, float s, float o)
    {
        float x = 0.6651 * p.x + 0.4568 * p.y - 0.5907 * p.z;
        float y = -0.3624 * p.x + 0.8893 * p.y + 0.2789 * p.z;
        float z = 0.6527 * p.x + 0.0228 * p.y + 0.7573 * p.z;
        return RustNoise(x * s + o, y * s + o * 0.7, z * s + o * 1.3);
    }
    // As drawn: the fine edge broken up a little more (CONFIG.restore.field.ragged), smoothly.
    float RustDrawn(float3 p, float b0, float b1, float b2, float b3, float up)
    {
        float rag = 0.65 * Smooth(p, 85.0, 0.0) + 0.35 * Smooth(p, 230.0, 3.7);
        // (And broken up at the hand's scale too, a few centimetres, so a patch's outline is ragged and eaten,
        // never a smooth blob: build 29's Scout read as camouflage, 8 Dec 2026.)
        float mid = 0.6 * Smooth(p, 14.0, 1.9) + 0.4 * Smooth(p, 33.0, 5.1);
        return RustAt(p, b0, b1, b2, b3, up) + (rag - 0.5) * 0.04 + (mid - 0.5) * 0.07;
    }
    // Surface rust's share at a point (0..1): the paint gone where the field is under the bloom cut,
    // its edge blistered by the fine grain.
    float Bloom(float rf, float BloomCut, float grain)
    {
        if (BloomCut <= 0.0) return 0.0;
        return smoothstep(BloomCut + 0.035, BloomCut - 0.03, rf + (grain - 0.5) * 0.1);
    }
    // Thick scale's share (0..1) and how dark (Dead Iron rustCrust): crusted, flecked, eaten thin round a hole.
    float Thick(float rf, float ThickCut)
    {
        if (ThickCut <= 0.0) return 0.0;
        return smoothstep(ThickCut, ThickCut - 0.025, rf);
    }
    float CrustShade(float3 p, float rf, float HoleCut)
    {
        // (Value noise sits near its middle, so it is stretched back out to the old spread.)
        float sc = saturate((0.5 * Smooth(p, 70.0, 1.1) + 0.3 * Smooth(p, 160.0, 5.3) + 0.2 * Smooth(p, 370.0, 2.9) - 0.5) * 2.0 + 0.5);
        float flake = Smooth(p, 26.0, 7.3);
        float s = lerp(0.42, 1.18, sc * sc) * lerp(1.0, 0.6, smoothstep(0.66, 0.74, flake));
        float nearHole = HoleCut > 0.0 ? smoothstep(HoleCut, HoleCut + 0.05, rf) : 1.0;
        return s * lerp(0.32, 1.0, nearHole);
    }
    // 0 where the metal has rusted right through (only sheet metal: Holey 1), else 1.
    float Solid(float rf, float HoleCut, float Holey)
    {
        return (Holey > 0.5 && HoleCut > 0.0 && rf < HoleCut) ? 0.0 : 1.0;
    }
    // A paint chip at a dent (Dent: centre and radius, part frame cm; Chip 0..1 how much came off):
    // ragged flakes of bare metal round where it was hit, 0..1.
    float ChipAt(float3 q, float4 Dent, float Chip, float grain)
    {
        if (Chip <= 0.0 || Dent.w <= 0.0) return 0.0;
        float dx = q.x - Dent.x;
        float dy = q.y - Dent.y;
        float dz = q.z - Dent.z;
        float d = sqrt(dx * dx + dy * dy + dz * dz) / Dent.w;
        // (The paint cracks off where the metal bent most: round the middle, less to the edge.)
        // Flakes, not a disc: a coarse and a fine break-up, so only some of the paint comes away.
        float spot = Smooth(q, 0.45, 0.0);
        float flake = saturate((Smooth(q, 1.6, 11.0) - 0.5) * 1.8 + 0.5);
        float reach = 0.12 + 0.33 * Chip;
        float c = smoothstep(reach, reach - 0.06, d + (grain - 0.5) * 0.4 + (spot - 0.5) * 0.3);
        return c * smoothstep(0.35, 0.55, flake + (1.0 - d) * 0.35);
    }
    // How far q is from the run a..b, and where along it (0..1).
    float2 ToRun(float3 q, float3 a, float3 b)
    {
        float3 ab = b - a;
        float t = saturate(dot(q - a, ab) / max(dot(ab, ab), 1e-6));
        return float2(length(q - (a + ab * t)), t);
    }
    // The paint cracked open along a dent's crease (Sim/Condition Damage.h CreaseOf: A through the kink K
    // to B, part frame cm; A.w the fold's width either side, cm): a ragged band of bare metal along its
    // line, widest at the kink, closing toward its ends; Chip 0..1 how much paint came off. x the crack,
    // y the rust stain round it (it bleeds out into the paint as the bare metal rusts).
    float2 CreaseAt(float3 q, float4 A, float4 K, float4 B, float Chip, float grain)
    {
        if (Chip <= 0.0 || A.w <= 0.0) return float2(0.0, 0.0);
        float3 a = float3(A.x, A.y, A.z);
        float3 k = float3(K.x, K.y, K.z);
        float3 b = float3(B.x, B.y, B.z);
        float2 r1 = ToRun(q, a, k);
        float2 r2 = ToRun(q, k, b);
        // (Along the whole crease, 0 at A, 1 at the kink, 0 at B.)
        float d = min(r1.x, r2.x);
        float along = r1.x < r2.x ? r1.y : 1.0 - r2.y;
        float open = smoothstep(0.0, 0.35, along);
        float rag = saturate((Smooth(q, 1.3, 3.0) - 0.5) * 1.8 + 0.5);
        float w = max(A.w * (0.15 + 0.35 * Chip) * open * (0.55 + 0.9 * rag), 0.001);
        float crack = smoothstep(w, w * 0.45, d + (grain - 0.5) * 0.25);
        float stain = smoothstep(w * 3.5 + 0.6, w, d) * open;
        return float2(crack, stain);
    }
};
