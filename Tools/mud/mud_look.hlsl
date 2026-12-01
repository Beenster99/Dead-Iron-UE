// How mud looks on a truck (Docs/Mud.md, "The look"). One custom-node body (with mud_tint.hlsl
// and Tools/wet/tyre_wet.hlsl, its two small companions), made into nodes by Tools/mud/mud_nodes.py; SimTest/Mud/mud_look_test.cpp compiles them as C++ through
// SimTest/VehicleLook/hlsl_shim.h and renders them (the automatic visual check), so keep to what both
// languages share: float, float3, float4 with one-component swizzles, dot, cross, length, normalize,
// lerp, saturate, smoothstep, floor, frac, sin, sqrt, abs, min, max, fwidth, if, for, ?:, and float
// literals written with a decimal point.
//
// Everything here is worked from what every machine already has the same: the part's own place (so a
// spot stays put on a panel as she moves, and lands in the same place on every screen in co-op), her
// replicated dirt bands and wetness (Docs/Wet.md), her wheels' places on her, and the coat's texel.
// Nothing random per frame and nothing per machine: no shimmer and no co-op difference.
//
// The mud at a pixel of one of her part meshes (or a wheel).
// In:  P      the pixel's place in the part's frame (cm)          Nl    its geometric normal (part frame)
//      Bent   the surface's own bent normal (part frame; mode 1 bends it)
//      Plane  her up and ground line (WetPlane, 10-13)            Cx, Cy her coat covectors (25-28, 29-32)
//      Lo, Hi her dirt bands, 25 cm each from her ground line (17-20, 21-24)
//      Coat   the coat's texel (R thick, G wet, B lumpy, A any)  CoatOn 1 where she has a coat
//      Wet    the water's wet on her here (the wet marks' state x)
//      Whl    1 on a wheel (35)
//      Arch   her wheels along her coat box: front, middle (or -1), rear (0..1), and their radius cm (36-39)
//      Box    her coat box: length cm, width cm, hub height cm above her ground line, 0 (40-43)
//      Mode   0: (cover 0..1, wet 0..1, thick 0..1, tone 0..1); 1: (bent normal xyz, cover)
struct FMudLook
{
	float3 up;
	float upW;
	float3 cy;
	float cyW;
	float alongCm;    // her coat box's length, cm (0: unknown)
	float3 n;         // geometric normal, unit
	float side;       // 1 on her sides (normal across her)
	float wheel;
	float b0, b1, b2, b3, b4, b5, b6, b7;
	float ct, lump;
	float archF, archM, archR, rad, hubY;
	float px;         // cm a pixel covers here
	float spray;      // how much she has been throwing (0..1)

	float H(float3 p) { return frac(sin(dot(p, float3(12.9898, 78.233, 37.719))) * 43758.5453); }
	float N(float3 x)
	{
		float3 i = float3(floor(x.x), floor(x.y), floor(x.z));
		float3 g = float3(x.x - i.x, x.y - i.y, x.z - i.z);
		g = g * g * (float3(3.0, 3.0, 3.0) - g * 2.0);
		float a = lerp(lerp(H(i), H(i + float3(1.0, 0.0, 0.0)), g.x), lerp(H(i + float3(0.0, 1.0, 0.0)), H(i + float3(1.0, 1.0, 0.0)), g.x), g.y);
		float c = lerp(lerp(H(i + float3(0.0, 0.0, 1.0)), H(i + float3(1.0, 0.0, 1.0)), g.x), lerp(H(i + float3(0.0, 1.0, 1.0)), H(i + float3(1.0, 1.0, 1.0)), g.x), g.y);
		return lerp(a, c, g.z);
	}
	float R2(float a, float b, float k) { return frac(sin(a * 127.1 + b * 311.7 + k * 74.7) * 43758.5453); }
	float Band(float h)
	{
		float f = clamp(h / 25.0 - 0.5, 0.0, 7.0);
		float i = min(6.0, floor(f));
		float t = f - i;
		float lo = i < 0.5 ? b0 : i < 1.5 ? b1 : i < 2.5 ? b2 : i < 3.5 ? b3 : i < 4.5 ? b4 : i < 5.5 ? b5 : b6;
		float hi = i < 0.5 ? b1 : i < 1.5 ? b2 : i < 2.5 ? b3 : i < 3.5 ? b4 : i < 4.5 ? b5 : i < 5.5 ? b6 : b7;
		return lerp(lo, hi, t);
	}
	// How likely a flick of mud is to have landed at (u, v) of a face (cm along, cm up), and the way it
	// was going there (y, z): out from the nearest wheel on her sides, up elsewhere.
	float4 Chance(float u, float v)
	{
		float c = spray * 0.55 * saturate(1.0 - v / 110.0) * saturate(1.0 - v / 110.0);
		if (side > 0.5 && alongCm > 1.0 && rad > 1.0)
		{
			float best = 1e9;
			float du = 0.0;
			float dv = 1.0;
			for (int k = 0; k < 3; k++)
			{
				float a = k == 0 ? archF : (k == 1 ? archM : archR);
				if (a < -0.5) continue;
				float x = u - a * alongCm;
				float y = v - hubY;
				float d = sqrt(x * x + y * y);
				if (d < best)
				{
					best = d;
					du = x;
					dv = y;
				}
			}
			float r = best / rad;
			// Thickest in a ring just past the tyre (the arch's lip and the panel round it), thinning out
			// to about three radii; none inside the tyre's own circle.
			float ring = smoothstep(0.95, 1.12, r) * (1.0 - smoothstep(1.5, 3.1, r));
			// Driving forward the tread throws its mud up and back: most lands behind each wheel (her rear is
			// up her along), and a little ahead of it; low down behind it reaches further back.
			float back = du / max(best, 0.001);
			float behind = 0.18 + 0.82 * smoothstep(-0.35, 0.55, back);
			float trail = du > 0.0 ? smoothstep(0.0, rad * 2.2, du) * (1.0 - smoothstep(hubY * 0.6, hubY * 2.2 + 20.0, v)) : 0.0;
			ring = max(ring * behind, trail * (1.0 - smoothstep(2.0, 4.2, r)) * 0.6);
			c = max(c * smoothstep(0.95, 1.1, r) * behind, spray * (0.25 + 0.75 * ring) * ring * 1.7);
			float l = max(best, 0.001);
			return float4(saturate(c), du / l, dv / l, 0.0);
		}
		return float4(saturate(c), 0.0, 1.0, 0.0);
	}
	// The flicks: drops with a tail thrown out the way they were going, and fine specks. (cover, height)
	float4 Flicks(float u, float v)
	{
		float4 o = float4(0.0, 0.0, 0.0, 0.0);
		if (spray < 0.02) return o;
		float aa = max(0.05, px * 0.75);
		float cell = 6.0;
		float cu = floor(u / cell);
		float cv = floor(v / cell);
		if (px > 1.6)
		{
			// Too far to see a drop: their share of the panel as a faint even tint (no shimmer).
			return float4(Chance(u, v).x * 0.12, 0.0, 0.0, 0.0);
		}
		for (int j = -1; j <= 1; j++)
			for (int i = -1; i <= 1; i++)
			{
				float gu = cu + i;
				float gv = cv + j;
				float cx = (gu + 0.15 + 0.7 * R2(gu, gv, 1.0)) * cell;
				float cyy = (gv + 0.15 + 0.7 * R2(gu, gv, 2.0)) * cell;
				// (A drop's whole reach is under 1.15 cells: from any pixel, only the 3 x 3 cells round it can reach.)
				float4 ch = Chance(cx, cyy);
				if (R2(gu, gv, 3.0) > ch.x) continue;
				float s = R2(gu, gv, 4.0);
				// Mostly small, a few big splats; most drawn out into a streak, some just a round drop.
				float rr = 0.2 + 1.3 * s * s * s * s;
				float tl = R2(gu, gv, 6.0);
				float tail = R2(gu, gv, 5.0) < 0.65 ? rr * (1.8 + 4.5 * tl * tl) + 0.6 * tl : rr * 0.4;
				// (Each drop well inside the cells looked at: none cut off at a cell's edge.)
				tail = min(tail, 6.8 - rr);
				float tw = (R2(gu, gv, 7.0) - 0.5) * 0.5;
				float dx = ch.y - tw * ch.z;
				float dy = ch.z + tw * ch.y;
				float dl = max(sqrt(dx * dx + dy * dy), 0.001);
				dx = dx / dl;
				dy = dy / dl;
				float qx = u - cx;
				float qy = v - cyy;
				float a = qx * dx + qy * dy;
				float b = abs(qy * dx - qx * dy);
				float d = 0.0;
				if (a <= 0.0) d = sqrt(a * a + b * b) - rr;
				else
				{
					float t = saturate(a / max(tail, 0.01));
					// The head where it struck, drawn out thinning to a point the way it was going.
					// (A thin streak behind a big head, its width falling off fast: a flick, not a teardrop.)
					float wdt = rr * (1.0 - t) * (1.0 - 0.45 * t) * (0.85 - 0.3 * tl);
					d = a > tail ? sqrt((a - tail) * (a - tail) + b * b) : min(b - wdt, sqrt(a * a * 1.3 + b * b) - rr);
				}
				float c = 1.0 - smoothstep(-aa, aa, d);
				if (c > o.x) o.x = c;
				float hh = c * (0.06 + 0.12 * s) * (a <= 0.0 ? 1.0 : 0.6);
				if (hh > o.y) o.y = hh;
			}
		// Fine specks of spray, each well inside its own little cell.
		{
			float fc = 1.4;
			float fu = floor(u / fc);
			float fv = floor(v / fc);
			float p = Chance((fu + 0.5) * fc, (fv + 0.5) * fc).x;
			p = p * p * 0.55;
			if (R2(fu, fv, 8.0) < p)
			{
				float sx = (fu + 0.22 + 0.56 * R2(fu, fv, 9.0)) * fc;
				float sy = (fv + 0.22 + 0.56 * R2(fu, fv, 10.0)) * fc;
				float k = R2(fu, fv, 11.0);
				float sr = 0.05 + 0.24 * k * k;
				float d = sqrt((u - sx) * (u - sx) + (v - sy) * (v - sy)) - sr;
				float c = 1.0 - smoothstep(-aa, aa, d);
				if (c > o.x) o.x = c;
				if (c * 0.04 > o.y) o.y = c * 0.04;
			}
		}
		return o;
	}
	// The mud at p: (cover, thick, height cm, flick share).
	float4 At(float3 p)
	{
		float h = dot(up, p) - upW;
		float dirt = wheel > 0.5 ? b0 : Band(h);
		// Band mud: a domain-warped noise against the bands' dirt, cut with a crisp edge so it reads as a
		// layer stuck on rather than a stain; thicker toward the middle of a blotch.
		float3 w = float3(N(p * 0.021 + float3(1.3, 1.3, 1.3)), N(p * 0.021 + float3(7.9, 7.9, 7.9)), N(p * 0.021 + float3(4.1, 4.1, 4.1)));
		float3 q = p + (w - float3(0.5, 0.5, 0.5)) * 28.0;
		// (The finest detail fades to its mean as a pixel grows past it: no speckle far off.)
		float fine = saturate(1.6 - px * 0.6);
		float f = N(q * 0.045) * 0.5 + N(q * 0.13 + float3(3.1, 3.1, 3.1)) * 0.3 + lerp(0.5, N(p * 0.42 + float3(5.3, 5.3, 5.3)), fine) * 0.2;
		float e = saturate(dirt) * 1.7 - (1.0 - f) * 0.8;
		float edge = max(0.012, px * 0.03);
		float covB = dirt > 0.0 ? smoothstep(0.0, edge, e) : 0.0;
		float thickB = saturate(e * 1.8);
		// The flung coat: its own thickness, ragged by grain (more for globs), edged as crisply.
		float grain = lerp(0.5, N(p * 0.55 + float3(7.1, 7.1, 7.1)) * 0.6 + N(p * 1.9 + float3(2.3, 2.3, 2.3)) * 0.4, fine);
		float eC = ct + (grain - 0.5) * (0.08 + 0.22 * lump);
		float covC = ct > 0.0 ? smoothstep(0.07, 0.07 + max(0.012, px * 0.02), eC) : 0.0;
		float thickC = saturate((ct - 0.08) * 1.8);
		// The flicks thrown up from her wheels, on her panels' faces.
		float u = 0.0;
		float v = h;
		if (alongCm > 1.0 && side > 0.5) u = (dot(cy, p) - cyW) * alongCm;
		else
		{
			float3 t = cross(up, n);
			if (dot(t, t) < 0.01) t = cross(float3(1.0, 0.0, 0.0), n);
			u = dot(normalize(t), p);
			if (abs(dot(up, n)) > 0.7) v = dot(normalize(cross(n, t)), p);
		}
		float4 fl = wheel > 0.5 ? float4(0.0, 0.0, 0.0, 0.0) : Flicks(u, v);
		float cov = max(max(covB, covC), fl.x);
		float thick = max(max(covB * thickB, covC * thickC), fl.x * 0.3);
		// Relief, cm: a band blotch builds up from its edge and is lumpy; the coat stands as thick as it
		// lies (globs lumpier); a drop's head stands proud.
		float lumps = N(p * 0.7 + float3(8.8, 8.8, 8.8));
		float height = covB * (0.05 + 0.35 * thickB * (0.6 + 0.8 * lumps)) + covC * (0.04 + 0.5 * thickC * (0.5 + lump * grain)) + fl.y;
		return float4(cov, thick, height, fl.x);
	}
};
FMudLook M;
M.up = float3(Plane.x, Plane.y, Plane.z);
M.upW = Plane.w;
M.cy = float3(Cy.x, Cy.y, Cy.z);
M.cyW = Cy.w;
M.alongCm = Box.x;
M.n = normalize(Nl);
M.wheel = Whl;
M.b0 = Lo.x;
M.b1 = Lo.y;
M.b2 = Lo.z;
M.b3 = Lo.w;
M.b4 = Hi.x;
M.b5 = Hi.y;
M.b6 = Hi.z;
M.b7 = Hi.w;
M.ct = Coat.x * CoatOn;
M.lump = Coat.z;
M.archF = Arch.x;
M.archM = Arch.y;
M.archR = Arch.z;
M.rad = Arch.w;
M.hubY = Box.z;
float3 fw = fwidth(P);
M.px = max(max(fw.x, fw.y), max(fw.z, 0.001));
M.spray = saturate(max(Lo.x, Lo.y) * 1.4);
float3 cx = float3(Cx.x, Cx.y, Cx.z);
float upLen = dot(M.up, M.up);
M.side = (dot(cx, cx) > 1e-14 && abs(dot(normalize(cx), M.n)) > 0.6) ? 1.0 : 0.0;
float anyDirt = max(max(max(Lo.x, Lo.y), max(Lo.z, Lo.w)), max(max(Hi.x, Hi.y), max(Hi.z, Hi.w)));
if (upLen < 0.25 || (anyDirt <= 0.0 && M.ct <= 0.0))
{
	if (Mode < 0.5) return float4(0.0, 0.0, 0.0, 0.0);
	return float4(Bent.x, Bent.y, Bent.z, 0.0);
}
M.up = M.up / sqrt(upLen);
M.upW = M.upW / sqrt(upLen);
float4 m0 = M.At(P);
if (Mode < 0.5)
{
	// Wet: the water's or the coat's own, held longest in thick mud; thin edges, film and drops dry
	// first, in patches, so drying mud is dark in its middles and pale round them.
	float wet0 = max(Coat.y * CoatOn, Wet);
	float blotch = M.N(P * 0.07 + float3(2.2, 2.2, 2.2)) * 0.7 + M.N(P * 0.32 + float3(4.4, 4.4, 4.4)) * 0.3;
	float wet = wet0 > 0.0 ? smoothstep(0.3, 0.7, wet0 * 1.5 - 0.3 + (m0.y - 0.35) * 0.7 + (blotch - 0.5) * 0.9) : 0.0;
	// (Fresh, wet mud keeps a little of its wet where it is thinnest: not a sudden change.)
	wet = max(wet, saturate(wet0 * 2.0 - 1.0));
	float tone = M.N(P * 0.012 + float3(9.1, 9.1, 9.1)) * 0.55 + M.N(P * 0.16 + float3(1.7, 1.7, 1.7)) * 0.25 + M.N(P * 0.9 + float3(6.4, 6.4, 6.4)) * 0.2;
	return float4(m0.x, wet, m0.y, tone);
}
// Mode 1: the surface's normal, flattened under mud and bent by its relief (heights' slope across it).
float3 nb = normalize(Bent);
nb = normalize(lerp(nb, M.n, m0.x * 0.85));
if (m0.x <= 0.0 || M.px > 2.5) return float4(nb.x, nb.y, nb.z, m0.x);
float3 t1 = cross(M.n, M.up);
if (dot(t1, t1) < 0.01) t1 = cross(M.n, float3(1.0, 0.0, 0.0));
t1 = normalize(t1);
float3 t2 = normalize(cross(t1, M.n));
float st = max(0.12, M.px);
float h1 = M.At(P + t1 * st).z;
float h2 = M.At(P + t2 * st).z;
float3 g = t1 * ((h1 - m0.z) / st) + t2 * ((h2 - m0.z) / st);
nb = normalize(nb - g);
return float4(nb.x, nb.y, nb.z, m0.x);
