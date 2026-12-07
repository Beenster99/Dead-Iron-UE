// How mud looks on a truck (Docs/Mud.md, "The look"). One custom-node body (with mud_tint.hlsl
// and Tools/wet/tyre_wet.hlsl, its two small companions), made into nodes by Tools/mud/mud_nodes.py; SimTest/Mud/mud_look_test.cpp compiles them as C++ through
// SimTest/VehicleLook/hlsl_shim.h and renders them (the automatic visual check), so keep to what both
// languages share: float, float3, float4 with one-component swizzles, dot, cross, length, normalize, atan2,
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
//      Coat   the coat's texel (R thick, G wet, B lumpy, A her mud washed off here by the pressure washer)  CoatOn 1 where she has a coat
//      Wet    the water's wet on her here (the wet marks' state x)
//      Whl    1 on a wheel (35)
//      Arch   her wheels along her coat box: front, middle (or -1), rear (0..1), and their radius cm (0-3, free on every part but a wheel)
//      Box    her coat box: length cm, width cm, hub height cm above her ground line (4-6); and (7) where on her
//             the part is, 1000 x (0 outside, 1 her cab, 2 her engine bay), plus her wheels' outside: cm across
//             from her coat box's middle (0 unknown: her box's own side)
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
	float washed;     // her mud washed off here (0..1): the pressure washer's jet, where it hit (the coat's A)
	float archF, archM, archR, rad, hubY;
	float px;         // cm a pixel covers here
	float spray;      // how much she has been throwing (0..1)
	float expo;       // how much of the thrown mud can reach this pixel (0 in her cab .. 1 her outside: "Where it can reach")
	float hgt;        // the pixel's height above her ground line, cm
	float flat;       // 1 on a face looking up or down (its v is across the face, not up it)
	float ends;       // 1 on her ends (her front and back): fine spray only, no globs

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
	// The nearest of her wheels to (u, v) on her side: (along from it, up from it, how far, which), cm.
	float4 Hub(float u, float v)
	{
		float best = 1e9;
		float du = 0.0;
		float dv = 1.0;
		float which = 0.0;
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
				which = k;
			}
		}
		return float4(du, dv, best, which);
	}
	// How likely a flick of mud is to have landed at (u, v) of a face (cm along, cm up), and the way it
	// was going there (y, z): out from the nearest wheel on her sides, up elsewhere.
	float4 Chance(float u, float v)
	{
		float vh = flat > 0.5 ? hgt : v;
		float c = spray * expo * 0.45 * saturate(1.0 - vh / 160.0) * saturate(1.0 - vh / 160.0);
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
			float ring = smoothstep(0.95, 1.12, r) * (1.0 - smoothstep(1.6, 4.2, r));
			// Driving forward the tread throws its mud up and back: most lands behind each wheel (her rear is
			// up her along), and a little ahead of it; low down behind it reaches further back.
			float back = du / max(best, 0.001);
			float behind = 0.18 + 0.82 * smoothstep(-0.35, 0.55, back);
			float trail = du > 0.0 ? smoothstep(0.0, rad * 2.2, du) * (1.0 - smoothstep(hubY * 0.6, hubY * 2.2 + 20.0, v)) : 0.0;
			ring = max(ring * behind, trail * (1.0 - smoothstep(2.0, 4.2, r)) * 0.6);
			// (And a fine scatter all along her lower panels: the spray of everything she drove through.)
			c = max(max(c * smoothstep(0.95, 1.1, r) * behind, c * 0.55), spray * expo * (0.25 + 0.75 * ring) * ring * 1.7);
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
				// (Globs come as she gets muddier, the fine spray first: 0.11, the person: "the back splashes
				// finer and slowly building up". Her ends get the fine spray only.)
				if (R2(gu, gv, 3.0) > ch.x * (1.0 - ends) * (0.25 + 0.75 * spray)) continue;
				float s = R2(gu, gv, 4.0);
				// A glob: a lump of its own shape (never a circle), mostly small, a few big, struck going the
				// way the tread threw it and smeared on that way in a ragged flick that splits into fingers.
				// (2 to 12 mm across; up to 3 cm until 0.11, which read as large globs.)
				float rr = 0.2 + 1.0 * s * s * s;
				float tl = R2(gu, gv, 6.0);
				float tail = rr * (1.2 + 3.5 * tl) + 1.2 * tl;
				// (Each glob well inside the cells looked at: none cut off at a cell's edge.)
				tail = min(tail, 6.8 - rr * 1.3);
				float tw = (R2(gu, gv, 7.0) - 0.5) * 0.45;
				float dx = ch.y - tw * ch.z;
				float dy = ch.z + tw * ch.y;
				float dl = max(sqrt(dx * dx + dy * dy), 0.001);
				dx = dx / dl;
				dy = dy / dl;
				float qx = u - cx;
				float qy = v - cyy;
				float a = qx * dx + qy * dy;
				float bs = qy * dx - qx * dy;
				float b = abs(bs);
				// Its outline: the radius pushed in and out by noise round it (scaled to the glob), squashed
				// across its way and stretched along it.
				float lumpy = 0.42 + 0.8 * N(float3(qx / rr * 1.1 + gu * 7.3, qy / rr * 1.1 + gv * 5.1, s * 13.0)) + 0.45 * N(float3(qx / rr * 2.6 + gv * 3.1, qy / rr * 2.6 + gu * 4.7, tl * 11.0));
				float d = sqrt(a * a * 0.7 + b * b * 1.2) - rr * lumpy;
				if (a > 0.0 && a < tail)
				{
					// The flick: a ragged streak running on from the lump the way it flew, thinning to a point,
					// sometimes split in two.
					float t = a / max(tail, 0.01);
					float split = R2(gu, gv, 8.0) < 0.35 ? abs(abs(bs) - rr * 0.35 * t) : b;
					float wdt = rr * 0.75 * (1.0 - t) * (1.0 - 0.3 * t) * (0.7 + 0.6 * N(float3(a * 1.3 + gu * 3.0, gv * 3.0, 5.5)));
					d = min(d, split - wdt);
				}
				float c = 1.0 - smoothstep(-aa, aa, d);
				if (c > o.x) o.x = c;
				float hh = c * (0.06 + 0.14 * s) * (a <= 0.0 ? 1.0 : 0.55);
				if (hh > o.y) o.y = hh;
			}
		// Streaks: long thin lines fanned out from the arch, the spray the tread throws off as it turns
		// (the most of it behind the wheel). Worked in angle round the nearest hub: each of a few layers
		// of thin wedges may hold one streak, and only the wedges either side of this pixel are looked at.
		if (side > 0.5 && alongCm > 1.0 && rad > 1.0)
		{
			float4 hb = Hub(u, v);
			float rr0 = hb.z;
			float r = rr0 / rad;
			if (r > 1.0 && r < 4.6)
			{
				float th = atan2(hb.y, hb.x);
				for (int k = 0; k < 3; k++)
				{
					float nb = 420.0 + 170.0 * k;
					// Each curls back as it goes out (thrown off a turning tread, not out from its hub): its angle
					// out here is its angle at the arch less a share of its sine, so the wedges are looked up
					// at the angle this pixel's streaks started from.
					float kc = min(0.8, (0.1 + 0.07 * k) * (r - 1.0));
					float th0 = th + kc * sin(th);
					th0 = th0 > 3.14159265 ? th0 - 6.2831853 : (th0 < -3.14159265 ? th0 + 6.2831853 : th0);
					float bf = (th0 / 6.2831853 + 0.5) * nb;
					float bi = floor(bf);
					for (int jj = -2; jj <= 2; jj++)
					{
						float id = bi + jj;
						float idw = id < 0.0 ? id + nb : (id >= nb ? id - nb : id);
						float sd = hb.w * 3.7 + k * 1.3;
						float ang = ((idw + 0.5 + (R2(idw, sd, 21.0) - 0.5) * 0.7) / nb - 0.5) * 6.2831853;
						float ca = cos(ang);
						float sa = sin(ang);
						// Behind the wheel (along her length, +) and up the panel behind the arch; little ahead,
						// none down into the ground.
						float bias = (0.06 + 0.94 * smoothstep(-0.15, 0.75, ca)) * smoothstep(-0.75, -0.2, sa);
						if (R2(idw, sd, 22.0) > spray * expo * bias * 0.85) continue;
						float h3 = R2(idw, sd, 23.0);
						float h4 = R2(idw, sd, 24.0);
						float h5 = R2(idw, sd, 25.0);
						float r0 = rad * (1.02 + 0.35 * h3 * h3);
						float len = rad * (0.25 + 1.3 * h4 * h4);
						float t = (rr0 - r0) / len;
						if (t < -0.05 || t > 1.08) continue;
						float dth = th0 - ang;
						dth = dth > 3.14159265 ? dth - 6.2831853 : (dth < -3.14159265 ? dth + 6.2831853 : dth);
						float lat = abs(rr0 * sin(dth));
						// Width: thin, swelling and pinching along it, pointed at the start, a blob at the end
						// of some (the drop that drew it).
						float wob = 0.6 + 0.4 * sin(rr0 * 1.3 + h5 * 40.0) * sin(rr0 * 0.47 + h3 * 17.0);
						float w = (0.11 + 0.28 * h5 * h5 + 0.15 * (1.0 - saturate(t)) * h3) * smoothstep(-0.05, 0.12, t) * (1.0 - 0.55 * saturate(t)) * wob;
						float d = lat - w;
						if (h5 > 0.55)
						{
							float er = rad * (r0 / rad) + len;
							float eb = 0.12 + 0.35 * (h5 - 0.55) * 2.2;
							float ex = rr0 - er;
							d = min(d, sqrt(ex * ex * 0.6 + lat * lat) - eb * (0.7 + 0.5 * sin(dth * 300.0 + h4 * 20.0)));
						}
						if (t > 1.0 && h5 <= 0.55) continue;
						float c = 1.0 - smoothstep(-aa, aa, d);
						if (c > o.x) o.x = c;
						if (c * 0.05 > o.y) o.y = c * 0.05;
					}
				}
			}
		}
		// Her ends: under the specks a fine film of spray, building up with them (dulling the paint, never a blotch).
		if (ends > 0.5) o.x = max(o.x, Chance(u, v).x * 0.18);
		// Fine specks of spray, each well inside its own little cell.
		{
			float fc = 1.4;
			float fu = floor(u / fc);
			float fv = floor(v / fc);
			float p = Chance((fu + 0.5) * fc, (fv + 0.5) * fc).x;
			// (Linear in how much she has thrown, so the fine specks come first and build up; 0.10 had them
			// squared, so the bigger drops came first.) Her ends: a fine spray of them, many and small.
			p = p * (0.22 + 0.33 * p) * (1.0 + 2.0 * ends);
			if (R2(fu, fv, 8.0) < p)
			{
				float sx = (fu + 0.22 + 0.56 * R2(fu, fv, 9.0)) * fc;
				float sy = (fv + 0.22 + 0.56 * R2(fu, fv, 10.0)) * fc;
				float k = R2(fu, fv, 11.0);
				float sr = ends > 0.5 ? 0.04 + 0.11 * k * k : 0.05 + 0.2 * k * k;
				float d = sqrt((u - sx) * (u - sx) + (v - sy) * (v - sy)) - sr;
				float c = 1.0 - smoothstep(-aa, aa, d);
				if (c > o.x) o.x = c;
				if (c * 0.04 > o.y) o.y = c * 0.04;
			}
		}
		return o;
	}
	// Where it can reach: how much of the mud her wheels throw can get to a pixel (1 her outside .. 0 inside her
	// cab). Worked from her own shape: which way the face looks and how far in from her outside it is. The thrown
	// mud strikes her outside: a face looking in toward her middle is inside her (her cab's walls and seats, her
	// bed's sides), as is one deep in from her outside; a face looking up is only reached on her very edge, low
	// down (a sill, a step), so her cab floor isn't. Round her wheels, low down, mud packs in whichever way a face
	// looks (the front of a mudguard, the back of a wing, the inner wing) and the arch's roof looking down.
	// (0.10 drew flicks on every face of every part: her seats, dash and cab walls were splattered.)
	float Exposure(float3 p, float3 cxv, float cxW, float wideCm, float halfOut)
	{
		float ax = dot(cxv, p) - cxW;
		float az = dot(cy, p) - cyW;
		float nx = dot(normalize(cxv), n);
		float nz = dot(normalize(cy), n);
		float ny = dot(up, n);
		float h = dot(up, p) - upW;
		float halfW = halfOut > 1.0 ? halfOut : wideCm * 0.5;
		// cm in from her outside: across her (to her wheels' outsides), along her (to her ends)
		float inX = halfW - abs((ax - 0.5) * wideCm);
		float inZ = (0.5 - abs(az - 0.5)) * alongCm;
		float e = 1.0;
		if (abs(nx) >= abs(ny) && abs(nx) >= abs(nz)) e = nx * (ax - 0.5) > 0.0 ? 1.0 - smoothstep(20.0, 40.0, inX) : 0.0;
		else if (abs(nz) >= abs(ny)) e = nz * (az - 0.5) > 0.0 ? 1.0 - smoothstep(60.0, 110.0, inZ) : 0.0;
		else if (ny > 0.0) e = (1.0 - smoothstep(8.0, 20.0, min(inX, inZ))) * (1.0 - smoothstep(hubY + rad * 0.2, hubY + rad * 0.5, h));
		if (rad > 1.0)
		{
			float4 hb = Hub(az * alongCm, h);
			float r = hb.z / rad;
			float low = ny < -0.5 ? 1.0 : 1.0 - smoothstep(hubY + rad * 0.2, hubY + rad * 0.5, h);
			float outer = 1.0 - smoothstep(55.0, 75.0, inX);
			e = max(e, (1.0 - smoothstep(1.5, 1.9, r)) * low * outer);
		}
		return e;
	}
	// The mud at p: (cover, thick, height cm, flick share).
	float4 At(float3 p)
	{
		float h = dot(up, p) - upW;
		// (The finest detail fades to its mean as a pixel grows past it: no speckle far off.)
		float fine = saturate(1.6 - px * 0.6);
		// Her panel's own place: cm along her and up from her ground line on her sides (where her wheels'
		// arches are known), else across the face.
		float u = 0.0;
		float v = h;
		hgt = h;
		flat = 0.0;
		if (alongCm > 1.0 && side > 0.5) u = (dot(cy, p) - cyW) * alongCm;
		else
		{
			float3 t = cross(up, n);
			if (dot(t, t) < 0.01) t = cross(float3(1.0, 0.0, 0.0), n);
			u = dot(normalize(t), p);
			if (abs(dot(up, n)) > 0.7)
			{
				v = dot(normalize(cross(n, t)), p);
				flat = 1.0;
			}
		}
		// Her body mud (0.9: no band). How much mud she carries at this height comes from her replicated dirt
		// bands; where on her it sits is shaped by her wheels, as on a real truck off a muddy track: packed
		// in and round the arches, thrown back low behind each wheel, caked along the bottom of her sills,
		// thinning up her panels in patches, smears and runs, never as a level line. Washed off where the
		// pressure washer's jet hit (the coat's A).
		float keep = 1.0 - washed;
		float amount = saturate((wheel > 0.5 ? b0 : Band(h)) * keep) * expo;
		float muddy = saturate(max(b0, b1) * 1.2) * keep * expo;
		float shape = 1.0;
		if (wheel < 0.5)
		{
			float sill = (1.0 - smoothstep(0.0, 24.0, h)) * 0.36;
			if (side > 0.5 && alongCm > 1.0 && rad > 1.0)
			{
				float4 hb = Hub(u, v);
				float r = hb.z / rad;
				// In the arch (the panel round the tyre and the wheel well behind it) and its lip.
				// (Most behind the wheel and low down, least over its top: never an even ring.)
				float l = max(hb.z, 0.001);
				float arch = (r < 1.0 ? 1.0 : 1.0 - smoothstep(1.0, 1.4, r)) * (0.45 + 0.55 * smoothstep(-0.5, 0.6, hb.x / l)) * (0.55 + 0.45 * (1.0 - smoothstep(-0.3, 0.8, hb.y / l)));
				// Thrown back low behind the wheel, dying out over three radii.
				float back = hb.x > 0.0 ? (1.0 - smoothstep(0.0, rad * 3.2, hb.x)) * (1.0 - smoothstep(hubY * 0.5, hubY + rad * 1.5, v)) : 0.0;
				shape = max(arch, max(back * 0.75, sill));
			}
			else shape = (1.0 - smoothstep(3.0, 35.0, h)) * 0.6;   // (her ends: low down only; to 60 cm until 0.11)
		}
		// Patches over half a metre or so, so even her sills are muddier in places than others.
		float3 w = float3(N(p * 0.021 + float3(1.3, 1.3, 1.3)), N(p * 0.021 + float3(7.9, 7.9, 7.9)), N(p * 0.021 + float3(4.1, 4.1, 4.1)));
		float3 q = p + (w - float3(0.5, 0.5, 0.5)) * 28.0;
		float patches = 0.2 + 1.1 * N(q * 0.016 + float3(6.2, 6.2, 6.2)) + 0.4 * N(q * 0.05 + float3(2.6, 2.6, 2.6));
		// (0.10 drew a little everywhere, 0.06 of her band's mud, which on her back came out as big camouflage
		// blotches: now only where her shape says, and on her ends low down.)
		float Q = saturate(max(amount * (0.015 + 0.985 * shape), muddy * shape) * patches * patches);
		// A wheel turns through it all: caked all round, tread and rim, thinner in places.
		if (wheel > 0.5) Q = saturate(max(amount, muddy) * (0.8 + 0.5 * patches));
		// Its edge: domain-warped noise, run through with streaks down the panel (runs and smears where wet
		// mud slid), cut crisply so it reads as mud stuck on rather than a stain.
		float drip = N(float3(u * 0.9 + 3.3, v * 0.05 + 1.1, 2.7)) * 0.6 + N(float3(u * 2.1 + 8.1, v * 0.13 + 4.4, 5.9)) * 0.4;
		float f = N(q * 0.045) * 0.42 + N(q * 0.13 + float3(3.1, 3.1, 3.1)) * 0.22 + lerp(0.5, N(p * 0.42 + float3(5.3, 5.3, 5.3)), fine) * 0.2 + drip * 0.16;
		float e = Q * 1.65 - (1.0 - f) * 0.95;
		float edge = max(0.012, px * 0.03);
		float covB = Q > 0.0 ? smoothstep(0.0, edge, e) : 0.0;
		float thickB = saturate(e * 1.8);
		// The flung coat: its own thickness, ragged by grain (more for globs), edged as crisply.
		float grain = lerp(0.5, N(p * 0.55 + float3(7.1, 7.1, 7.1)) * 0.6 + N(p * 1.9 + float3(2.3, 2.3, 2.3)) * 0.4, fine);
		float eC = ct + (grain - 0.5) * (0.08 + 0.22 * lump);
		float covC = ct > 0.0 ? smoothstep(0.07, 0.07 + max(0.012, px * 0.02), eC) : 0.0;
		float thickC = saturate((ct - 0.08) * 1.8);
		// The flicks thrown up from her wheels, on her panels' faces (washed off with the rest).
		float4 fl = wheel > 0.5 ? float4(0.0, 0.0, 0.0, 0.0) : Flicks(u, v) * keep;
		float cov = max(max(covB, covC), fl.x);
		float thick = max(max(covB * thickB, covC * thickC), fl.x * 0.5);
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
M.washed = saturate(Coat.w * CoatOn);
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
M.hgt = 0.0;
M.flat = 0.0;
// Where it can reach (Box.w: 1000 x where on her, plus her wheels' outside).
M.expo = 1.0;
M.ends = 0.0;
if (Whl < 0.5)
{
	float shelter = floor(Box.w / 1000.0 + 0.001);
	float halfOut = Box.w - shelter * 1000.0;
	if (shelter > 1.5) M.expo = 0.3;
	else if (shelter > 0.5) M.expo = 0.0;
	else if (dot(cx, cx) > 1e-14 && dot(M.cy, M.cy) > 1e-14 && M.alongCm > 1.0) M.expo = M.Exposure(P, cx, Cx.w, Box.y, halfOut);
	if (dot(M.cy, M.cy) > 1e-14)
	{
		float nzE = abs(dot(normalize(M.cy), M.n));
		M.ends = smoothstep(0.6, 0.75, nzE);
	}
	if (M.expo <= 0.0)
	{
		if (Mode < 0.5) return float4(0.0, 0.0, 0.0, 0.0);
		return float4(Bent.x, Bent.y, Bent.z, 0.0);
	}
}
// (The flung coat too: it is laid by her outside's faces, and read back by every face that looks the same way.)
M.ct = M.ct * M.expo;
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
