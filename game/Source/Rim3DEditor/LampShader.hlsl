// The inside of every lamp (docs/design/lamps.md): the body of the Custom node in M_Lamp. The lens is flat; what sits behind the
// glass (bowl, bulb, light cells, ribs) is worked out from the way one looks through it. tools/lamps/osl.py turns this same file
// into a Blender shader for the pictures, so keep it plain: float and float3 only, one statement a line, no functions, no loops,
// no swizzles except .x .y .z, no implicit casts, no ternaries over float3.
//
// In: U, V (the first UVs: 0..1 is the kit's metal sheet and never gets here; a lens has 3 x kind + 3 + x and 3 x tone + 3 + y with x
//   and y -1..1 across it), Px (how much of U and V one pixel covers), Eye (from the eye to the glass, in the lens's own axes:
//   x along U, y along V, z out of the lamp), Up (the world's up in the same axes), On (0..1 how strongly it burns), Broken (0 or 1),
//   Seed (0..1, another for every lamp).
// Out: the colour, OutEmit (1 = the bulb's own brightness), OutRough, OutMetal, OutNormal (same axes).
float kind = floor((U - 1.5) / 3.0);
float tone = floor((V - 1.5) / 3.0);
float x = U - 3.0 * kind - 3.0;
float y = V - 3.0 * tone - 3.0;
float r2 = x * x + y * y;
float rr = sqrt(r2);
float fine = saturate(1.4 - Px * 26.0);
float3 eye = normalize(Eye);
float3 N = float3(0.0, 0.0, 1.0);

float3 tint = float3(1.0, 0.72, 0.42);
if (tone > 0.5) { tint = float3(1.0, 0.90, 0.76); }
if (tone > 1.5) { tint = float3(0.78, 0.89, 1.0); }
if (tone > 2.5) { tint = float3(1.0, 0.42, 0.05); }
if (tone > 3.5) { tint = float3(1.0, 0.055, 0.03); }
if (tone > 4.5) { tint = float3(0.10, 1.0, 0.28); }
if (tone > 5.5) { tint = float3(0.12, 0.38, 1.0); }
if (tone > 6.5) { tint = float3(0.55, 0.22, 1.0); }

float3 base = float3(0.5, 0.5, 0.5);
float3 emit = float3(0.0, 0.0, 0.0);
float rough = 0.09;
float metal = 0.0;
float on = On * (1.0 - Broken);

// 0 headlight, 1 floodlight, 2 street lamp: a silvered bowl with a bulb at its focus
if (kind < 2.5) {
	float deep = 0.78;
	float ball = 0.17;
	if (kind > 0.5) { deep = 0.62; ball = 0.21; }
	if (kind > 1.5) { deep = 0.42; ball = 0.24; }
	float focus = 0.25 / deep - deep;
	// the glass bends the look: upright ribs on a headlight, in fields; a floodlight is clear; prisms on a street lamp
	float bendX = 0.0;
	float bendY = 0.0;
	if (kind < 0.5) {
		float field = floor((y + 1.0) * 2.0);
		float ribs = 46.0;
		if (abs(x) < 0.36) { ribs = 30.0; }
		bendX = sin(x * ribs + field * 1.7) * 0.20 * fine;
		N.x = -cos(x * ribs + field * 1.7) * 0.16 * fine;
		float step1 = abs(frac((y + 1.0) * 2.0) - 0.5);
		N.y = smoothstep(0.46, 0.5, step1) * 0.18 * fine;
	}
	if (kind > 1.5) {
		bendX = sin(x * 34.0) * 0.34 * fine;
		bendY = sin(y * 34.0) * 0.34 * fine;
		N.x = -cos(x * 34.0) * 0.2 * fine;
		N.y = -cos(y * 34.0) * 0.2 * fine;
	}
	float3 d = normalize(float3(eye.x * 0.68 + bendX, eye.y * 0.68 + bendY, min(eye.z, -0.12) * 1.15));
	// where the look meets the bowl z = deep (r^2 - 1)
	float qa = deep * (d.x * d.x + d.y * d.y);
	float qb = 2.0 * deep * (x * d.x + y * d.y) - d.z;
	float qc = deep * (min(r2, 0.995) - 1.0);
	float t = 2.0 * (0.0 - qc) / (qb + sqrt(max(qb * qb - 4.0 * qa * qc, 0.0001)));
	float3 p = float3(x + d.x * t, y + d.y * t, d.z * t);
	float pr = sqrt(p.x * p.x + p.y * p.y);
	// the bowl is pressed in facets, each turned a little its own way
	float turn = atan2(p.y, p.x) * 3.8197;
	float ringNo = floor(pr * 5.0);
	float facet = floor(turn + ringNo * 0.5);
	float inFacet = frac(turn + ringNo * 0.5) - 0.5;
	float lean = frac(sin(facet * 12.9898 + ringNo * 78.233) * 437.585) - 0.5;
	float3 n = normalize(float3(-2.0 * deep * p.x + lean * 0.34 - p.y * inFacet * 0.24, -2.0 * deep * p.y + lean * 0.26 + p.x * inFacet * 0.24, 1.0));
	float dn = dot(d, n);
	float3 m = d - 2.0 * dn * n;
	// what the silver shows: sky above, ground below, and darkness where it looks at itself
	float sky = dot(m, Up);
	float shine = lerp(0.05, 0.84, smoothstep(-0.30, 0.75, sky + lean * 0.35)) * lerp(0.22, 1.0, smoothstep(-0.25, 0.75, m.z));
	shine = shine * (1.0 - 0.35 * smoothstep(0.40, 0.5, abs(inFacet)) * fine);
	base = float3(0.86, 0.87, 0.88) * shine;
	// lit: the silver only passes on the bulb where its own reflection finds it
	float fz = focus - p.z;
	float along = max(m.z * fz - m.x * p.x - m.y * p.y, 0.0);
	float ox = p.x + m.x * along;
	float oy = p.y + m.y * along;
	float oz = m.z * along - fz;
	float miss = (ox * ox + oy * oy + oz * oz) / (ball * ball);
	float hot = 0.17 * exp(0.0 - miss * 1.5) + 0.045 * exp(0.0 - miss * 0.2) + 0.010;
	hot = hot * (0.75 + lean * 0.9) * (1.0 - 0.45 * smoothstep(0.42, 0.5, abs(inFacet)) * fine) * lerp(1.25, 0.6, pr);
	float neck = smoothstep(0.30, 0.20, pr);
	base = lerp(base, float3(0.10, 0.085, 0.06), neck);
	emit = tint * hot * (1.0 - neck * 0.8);
	// the bulb
	float cz = 0.0 - focus;
	float bb = x * d.x + y * d.y + cz * d.z;
	float bc = r2 + cz * cz - ball * ball;
	float bd = bb * bb - bc;
	float seen = smoothstep(0.0, 0.006 + Px * 0.12, bd);
	float bt = 0.0 - bb - sqrt(max(bd, 0.0));
	float3 bn = float3((x + d.x * bt) / ball, (y + d.y * bt) / ball, (cz + d.z * bt) / ball);
	float face = saturate(0.0 - dot(bn, d));
	float glass = lerp(0.62, 0.20, smoothstep(0.1, 0.7, face)) + 0.5 * smoothstep(0.86, 0.97, dot(bn, normalize(Up + float3(0.2, 0.0, 0.8))));
	float wire = smoothstep(0.13, 0.05, abs(bn.y + 0.12 * sin(bn.x * 24.0) * fine)) * smoothstep(0.55, 0.42, abs(bn.x));
	float3 bulb = lerp(float3(0.80, 0.82, 0.82) * glass, float3(0.30, 0.25, 0.20), wire * 0.8);
	base = lerp(base, bulb, seen);
	emit = lerp(emit, lerp(tint, float3(1.0, 0.95, 0.86), 0.55) * (0.55 + 0.45 * face), seen);
	// the lip under the rim, and dust that rain left at the bottom of the glass
	float lip = smoothstep(0.90, 0.99, rr);
	base = base * (1.0 - 0.75 * lip);
	emit = emit * (1.0 - 0.8 * lip);
	float low = 0.0 - (x * Up.x + y * Up.y);
	float dust = saturate(0.05 + 0.32 * smoothstep(0.35, 1.0, low) + 0.22 * smoothstep(0.72, 0.95, rr)) * (0.75 + 0.25 * sin(x * 9.0 + Seed * 20.0) * sin(y * 7.0 + Seed * 9.0));
	base = lerp(base, float3(0.33, 0.29, 0.23), dust);
	emit = emit * (1.0 - 0.5 * dust);
	rough = 0.07 + 0.35 * dust;
}

// 3 light cells: four small lenses on a white board, each with its yellow chip
if (kind > 2.5 && kind < 3.5) {
	float3 d = normalize(float3(eye.x * 0.68, eye.y * 0.68, min(eye.z, -0.15)));
	float bx = x + d.x * 0.22 / (0.0 - d.z);
	float by = y + d.y * 0.22 / (0.0 - d.z);
	float gx = frac(bx * 0.999 * 0.5 * 2.0 + 1.0) * 2.0 - 1.0;
	float gy = frac(by * 0.999 * 0.5 * 2.0 + 1.0) * 2.0 - 1.0;
	float gr = sqrt(gx * gx + gy * gy);
	float soft = 0.02 + Px * 3.0;
	float cup = smoothstep(0.80 + soft, 0.80 - soft, gr);
	float bowl = smoothstep(0.25, 0.80, gr);
	float side = (gx * Up.x + gy * Up.y) / max(gr, 0.05);
	float3 board = float3(0.055, 0.058, 0.060);
	float3 silver = float3(0.80, 0.81, 0.82) * lerp(0.10, 0.62, saturate(0.5 - 0.5 * side)) * lerp(0.6, 1.0, bowl);
	base = lerp(board, silver, cup);
	float cx = gx + d.x * 0.30;
	float cy = gy + d.y * 0.30;
	float chip = smoothstep(0.24 + soft, 0.24 - soft, max(abs(cx), abs(cy)));
	base = lerp(base, float3(0.74, 0.56, 0.16), chip);
	float ringed = smoothstep(0.05 + soft, 0.0, abs(gr - 0.46)) * fine;
	base = base + float3(0.16, 0.17, 0.17) * ringed;
	float straight = saturate(0.0 - d.z);
	emit = tint * cup * (0.02 + 0.22 * exp(0.0 - gr * gr * 6.0) * straight + 0.10 * ringed);
	emit = lerp(emit, lerp(tint, float3(1.0, 1.0, 1.0), 0.45), chip * (0.45 + 0.55 * straight));
	emit = emit + tint * 0.012;
	float edge = smoothstep(0.90, 1.0, max(abs(x), abs(y)));
	base = lerp(base, float3(0.26, 0.24, 0.20), 0.10 + 0.20 * edge);
	rough = 0.10 + 0.12 * edge;
}

// 4 a globe of pressed, half milky glass: upright flutes and a bulb that shows through it; y runs from the holder (-1) to the far end (1)
if (kind > 3.5 && kind < 4.5) {
	float yy = clamp(y, -0.98, 0.98);
	float3 axis = float3(0.0, sqrt(1.0 - yy * yy), yy);
	float face = saturate(0.0 - eye.z);
	float3 c = float3(0.0 - eye.x * eye.z, 0.0 - eye.y * eye.z, 1.0 - eye.z * eye.z);  // where the look passes nearest to the middle
	float3 across = normalize(cross(eye, axis) + float3(0.0001, 0.0, 0.0));
	float ca = dot(c, axis);
	float cs = dot(c, across);
	float girth = sqrt(1.0 - yy * yy);
	float flute = acos(clamp(x / max(girth, 0.05), -1.0, 1.0)) * 26.0;
	float cut = fine * smoothstep(0.98, 0.80, abs(yy));
	float wave = cos(flute) * cut;
	float groove = smoothstep(0.55, 1.0, 0.0 - wave);
	N = N + across * sin(flute) * 0.30 * cut;
	float neck = smoothstep(-0.45, -0.95, y);
	float hoops = smoothstep(0.02 + Px * 2.0, 0.0, abs(abs(yy + 0.02) - 0.62)) * fine;
	base = float3(0.56, 0.56, 0.53) * lerp(0.62, 1.0, face) * (1.0 - 0.30 * groove) * (1.0 - 0.45 * neck) * (1.0 - 0.25 * hoops);
	float inside = exp(0.0 - (cs * cs + (ca + 0.10) * (ca + 0.10)) * 7.0);  // the bulb's shape, also dimly there by day
	base = base * (1.0 - 0.22 * inside);
	float dust = 0.06 + 0.26 * saturate(Up.z) * saturate(Up.z);
	base = lerp(base, float3(0.36, 0.32, 0.26), dust);
	float shifted = cs + wave * 0.10;
	float core = exp(0.0 - (shifted * shifted * 9.0 + (ca + 0.08) * (ca + 0.08) * 6.0));
	emit = lerp(tint, float3(1.0, 0.95, 0.86), 0.6 * core) * (0.018 + 0.055 * face * face + 0.50 * core * core) * (1.0 - 0.45 * groove) * (1.0 - 0.6 * neck) * (1.0 - 0.4 * dust);
	rough = 0.14 + 0.3 * dust;
}

// 8 a clear bulb: the coiled wire on its glass stem, seen through a thin shell; y as on the globe
if (kind > 7.5) {
	float yy = clamp(y, -0.98, 0.98);
	float3 axis = float3(0.0, sqrt(1.0 - yy * yy), yy);
	float deepest = 0.0 - eye.z;
	float3 c = float3(eye.x * deepest, eye.y * deepest, 1.0 + eye.z * deepest);  // where the look passes nearest to the middle
	float3 across = normalize(cross(eye, axis) + float3(0.0001, 0.0, 0.0));
	float ca = dot(c, axis);
	float cs = dot(c, across);
	float face = saturate(deepest);
	float soft = 0.02 + Px * 1.5;
	float coil = 0.055 * sin(cs * 46.0) * fine;
	float wire = smoothstep(0.045 + soft, 0.02, abs(ca - 0.16 + cs * cs * 0.5 + coil)) * smoothstep(0.50, 0.44, abs(cs));
	float arms = smoothstep(0.012 + soft, 0.004, abs(abs(cs) - lerp(0.08, 0.46, saturate(ca * 1.4 + 0.8)))) * step(-0.62, ca) * step(ca, 0.08);
	float stem = smoothstep(0.13 + soft, 0.11, abs(cs)) * smoothstep(-0.18, -0.24, ca);
	float neck = smoothstep(-0.55, -0.92, y);
	float rim = 1.0 - face;
	float glint = smoothstep(0.80, 0.97, dot(normalize(eye - 2.0 * eye.z * N), normalize(Up + float3(0.25, 0.0, 0.35))));
	base = float3(0.20, 0.205, 0.20) + float3(0.42, 0.44, 0.44) * rim * rim + float3(0.12, 0.13, 0.13) * saturate(Up.z);
	base = lerp(base, float3(0.46, 0.48, 0.47), stem * 0.6);
	base = lerp(base, float3(0.05, 0.045, 0.04), max(arms, wire) * 0.85);
	base = lerp(base, float3(0.34, 0.31, 0.26), 0.08 + 0.35 * neck) + float3(0.5, 0.5, 0.5) * glint;
	float near2 = (ca - 0.16) * (ca - 0.16) * 5.0 + max(abs(cs) - 0.3, 0.0) * 5.0;
	emit = tint * (0.030 + 0.20 * exp(0.0 - near2 * 1.6) + 0.05 * rim * rim) * (1.0 - 0.6 * neck);
	emit = emit * (1.0 - 0.6 * max(arms, stem * 0.4));
	emit = lerp(emit, lerp(tint, float3(1.0, 0.95, 0.86), 0.6) * 1.3, wire);
	rough = 0.06;
}

// 5 a tube: y runs along it
if (kind > 4.5 && kind < 5.5) {
	float face = saturate(0.0 - eye.z);
	float burnt = smoothstep(0.86, 0.985, abs(y));
	base = float3(0.80, 0.81, 0.80) * lerp(0.75, 1.0, face);
	base = lerp(base, float3(0.16, 0.15, 0.15), burnt * 0.75);
	emit = lerp(tint, float3(1.0, 1.0, 1.0), 0.25 * face) * (0.16 + 0.34 * face) * (1.0 - 0.85 * burnt);
	rough = 0.12;
}

// 6 a signal that is always on and 7 a tail lamp: coloured glass, rings and prisms, small cells behind it
if (kind > 5.5 && kind < 7.5) {
	float ringAt = rr * 11.0;
	float wave = sin(ringAt * 3.14159) * fine;
	float spin = atan2(y, x);
	N.x = (0.0 - x) * wave * 0.5 / max(rr, 0.05) + x * 0.30;
	N.y = (0.0 - y) * wave * 0.5 / max(rr, 0.05) + y * 0.30;
	float px2 = x + eye.x * 0.30 / max(0.0 - eye.z, 0.15) + N.x * 0.10;
	float py2 = y + eye.y * 0.30 / max(0.0 - eye.z, 0.15) + N.y * 0.10;
	float pr2 = sqrt(px2 * px2 + py2 * py2);
	float cell = exp(0.0 - pr2 * pr2 * 26.0);
	float six = cos(atan2(py2, px2) * 6.0) * 0.5 + 0.5;
	float dots = exp(0.0 - (pr2 - 0.56) * (pr2 - 0.56) * 60.0) * six * six;
	float back = lerp(0.50, 0.12, smoothstep(0.1, 1.0, pr2)) + 0.12 * wave;
	base = (tint * 0.55 + float3(0.03, 0.03, 0.03)) * (back + 0.30 * smoothstep(0.0, 0.8, dot(normalize(float3(x, y, 0.4)), Up)));
	float lip = smoothstep(0.88, 0.99, rr);
	base = base * (1.0 - 0.7 * lip);
	emit = lerp(tint, float3(1.0, 1.0, 1.0), 0.40 * cell) * (0.75 * cell + 0.42 * dots + 0.05 + 0.02 * wave) * (1.0 - 0.8 * lip);
	rough = 0.10;
	if (kind < 6.5) { on = (1.0 - Broken) * 0.6; }
}

// broken: cracks run out from where it was hit, pieces are gone and the bulb is dead
if (Broken > 0.5) {
	float hx = x - (Seed - 0.5) * 0.7;
	float hy = y - (frac(Seed * 7.31) - 0.5) * 0.7;
	float hr = sqrt(hx * hx + hy * hy);
	float ang = atan2(hy, hx) * 1.7507 + 0.13 * sin(hr * 7.0 + Seed * 30.0) + 0.05 * sin(hr * 23.0);
	float part = floor(ang);
	float line1 = abs(frac(ang) - 0.5) * 2.0;
	float web = smoothstep(1.0 - (0.022 + Px * 1.5) / max(hr, 0.08), 1.0, line1);
	float jag = 0.16 + 0.10 * frac(sin(part * 91.7 + Seed * 40.0) * 437.5);
	float hoop = smoothstep(0.018 + Px, 0.0, abs(hr - jag * 2.3 - 0.12 * line1)) * 0.7;
	float gone = step(hr, jag * (1.7 - 0.6 * line1));
	float shard = step(0.70, frac(sin(part * 17.3 + Seed * 11.0) * 911.3)) * step(hr, 0.85);
	gone = max(gone, shard);
	float crack = saturate(web + hoop) * (1.0 - gone);
	base = lerp(base * 0.62, float3(0.78, 0.82, 0.82), crack * 0.8);
	base = lerp(base, base * 0.62, gone);
	rough = lerp(lerp(rough, 0.45, crack), 0.85, gone);
	N.x = N.x + (frac(sin(part * 33.1) * 77.7) - 0.5) * 0.20 * (1.0 - gone);
	N.y = N.y + (frac(sin(part * 57.9) * 99.1) - 0.5) * 0.20 * (1.0 - gone);
}

OutEmit = emit * on;
OutRough = rough;
OutMetal = metal;
OutNormal = normalize(N);
return base;
