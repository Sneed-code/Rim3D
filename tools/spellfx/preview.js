// Draws the fire and the lightning of the spells in a browser with the game's own shader code (SpellFxShader.h):
//   node preview.js job.json out.jpg
// job: {bg, w, h, cam:[x,y,z], look:[x,y,z], lens (mm, 36 wide), t, light (what the picture is lit up by: [r,g,b]),
//       rays:[{from:[x,y,z], to:[x,y,z], kind 0 to 3, wide (half, m), shows, fills}] (looks that hurt, as UGazeRaySubsystem lays them),
//       fires:[{at, radius (m), power, drift:[x,y,z], seed}], bolt: file of tools/spellfx/bolt (or none), lit, cool, wide (m)}
// Several jobs: a list, with "out" in each.
const fs = require('fs'), path = require('path');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');
const head = fs.readFileSync(path.join(__dirname, '../../game/Source/Rim3DEditor/SpellFxShader.h'), 'utf8');
let code = [...head.matchAll(/^\t"(.*)\\n"/gm)].map(m => m[1].replace(/\\"/g, '"')).join('\n');
code = code.replace(/float([234])/g, 'vec$1').replace(/\blerp\b/g, 'mix').replace(/\bfrac\b/g, 'fract').replace(/saturate\(/g, 'sat(').replace(/GAS_AT\(/g, 'gasAt(').replace(/GAS_ARGS /g, '');
const jobs = [].concat(JSON.parse(fs.readFileSync(process.argv[2])));
(async () => {
  const b = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const p = await b.newPage(); p.on('console', m => console.log(m.text()));
  for (const j of jobs) {
    j.bgData = j.bg ? 'data:image/jpeg;base64,' + fs.readFileSync(j.bg).toString('base64') : null;
    j.strands = j.bolt ? JSON.parse(fs.readFileSync(j.bolt)) : [];
    // gas: [{file, frame (a share between two), at, scale, up, hot, bright, steps, sooty, ground, fade}], made ready by gas_look as the art step does.
    j.gasData = (j.gas || []).map(c => { const h = Buffer.alloc(20), f = fs.openSync(c.file, 'r'); fs.readSync(f, h); fs.closeSync(f); const a = Math.floor(c.frame), b = Math.min(a + 1, h.readInt32LE(16) - 1), tmp = path.join(require('os').tmpdir(), 'gas' + process.pid); execFileSync(process.env.GAS_LOOK || '/tmp/gas/look', [c.file, tmp, a, b]); const d = fs.readFileSync(tmp); fs.unlinkSync(tmp); const one = 16 + h.readInt32LE(4) * h.readInt32LE(8) * h.readInt32LE(12) * 4; return { ...c, x: h.readInt32LE(4), y: h.readInt32LE(8), z: h.readInt32LE(12), mix: c.frame - a, half1: d.readFloatLE(one), tall1: d.readFloatLE(one + 8), data: d.toString('base64') }; });
    const url = await p.evaluate(async ({ j, code }) => {
      const cv = document.createElement('canvas'); cv.width = j.w; cv.height = j.h;
      const gl = cv.getContext('webgl2', { preserveDrawingBuffer: true, antialias: true, alpha: false });
      const sh = (t, s) => { const o = gl.createShader(t); gl.shaderSource(o, s); gl.compileShader(o); if (!gl.getShaderParameter(o, gl.COMPILE_STATUS)) console.log(gl.getShaderInfoLog(o)); return o; };
      const prog = (v, f) => { const o = gl.createProgram(); gl.attachShader(o, sh(gl.VERTEX_SHADER, v)); gl.attachShader(o, sh(gl.FRAGMENT_SHADER, f)); gl.linkProgram(o); return o; };
      const sub = (a, b) => a.map((x, i) => x - b[i]), dot = (a, b) => a.reduce((s, x, i) => s + x * b[i], 0), mul = (a, k) => a.map(x => x * k), add = (a, b) => a.map((x, i) => x + b[i]), cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], nrm = a => mul(a, 1 / (Math.hypot(...a) || 1));
      const F = nrm(sub(j.look, j.cam)), R = nrm(cross(F, [0, 0, 1])), U = cross(R, F), kx = j.lens / 18, ky = kx * j.w / j.h;
      gl.getExtension('EXT_color_buffer_float'); gl.getExtension('OES_texture_float_linear');
      const target = (w, h) => { const t = gl.createTexture(), f = gl.createFramebuffer(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.HALF_FLOAT, null); for (const [a, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, a, v); gl.bindFramebuffer(gl.FRAMEBUFFER, f); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, t, 0); return { t, f, w, h }; };
      const full = '#version 300 es\nout vec2 q; void main(){ q = vec2(gl_VertexID == 1 ? 2.0 : 0.0, gl_VertexID == 2 ? 2.0 : 0.0); gl_Position = vec4(q * 2.0 - 1.0, 0.0, 1.0); }';
      const pre = '#version 300 es\nprecision highp float; precision highp sampler3D; uniform sampler3D g0, g1; vec4 gasAt(vec3 u, float m) { return mix(texture(g0, u), texture(g1, u), m); } float sat(float x) { return clamp(x, 0.0, 1.0); }\n' + code + '\n';
      const pass = (pr, to, tex) => { gl.useProgram(pr); gl.bindFramebuffer(gl.FRAMEBUFFER, to ? to.f : null); gl.viewport(0, 0, to ? to.w : j.w, to ? to.h : j.h); tex.forEach((t, i) => { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, t); gl.uniform1i(gl.getUniformLocation(pr, 't' + i), i); }); gl.drawArrays(gl.TRIANGLES, 0, 3); };
      const S = target(j.w, j.h); gl.clearColor(...(j.back || [0.02, 0.022, 0.03]), 1); gl.viewport(0, 0, j.w, j.h); gl.clear(gl.COLOR_BUFFER_BIT);
      if (j.bgData) {
        const im = new Image(); im.src = j.bgData; await im.decode(); const t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t); gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, im); gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        const P = prog(full, '#version 300 es\nprecision highp float; in vec2 q; out vec4 o; uniform sampler2D t0; uniform vec3 L; void main(){ o = vec4(pow(texture(t0, q).rgb, vec3(2.2)) * L, 1.0); }'); gl.useProgram(P); gl.uniform3f(gl.getUniformLocation(P, 'L'), ...(j.light || [1, 1, 1])); pass(P, S, [t]);
      }
      gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
      const P = prog(full, pre + 'in vec2 q; out vec4 o; uniform vec3 cam, R, U, F, at, drift; uniform vec2 k; uniform float rad, T, Power, Seed; void main(){ vec2 n = q * 2.0 - 1.0; vec3 d = normalize(F + R * n.x / k.x + U * n.y / k.y); o = Fire((cam - at) / rad, d, 1000.0, T, Power, drift, Seed); }');
      for (const f of j.fires || []) { gl.useProgram(P); const un = (n, ...v) => gl['uniform' + v.length + 'f'](gl.getUniformLocation(P, n), ...v); un('cam', ...j.cam); un('R', ...R); un('U', ...U); un('F', ...F); un('k', kx, ky); un('at', ...f.at); un('drift', ...f.drift); un('rad', f.radius); un('T', j.t); un('Power', f.power); un('Seed', f.seed || 0); pass(P, S, []); }
      for (const c of j.gasData || []) {
        const raw = Uint8Array.from(atob(c.data), x => x.charCodeAt(0)), one = 16 + c.x * c.y * c.z * 4, G = prog(full, pre + 'in vec2 q; out vec4 o; uniform vec3 cam, R, U, F, at, sun, sunL, skyL, ax, ay, az; uniform vec2 k; uniform float boxHalf, half_, tall, mixed, T, hot, fine, bright, steps, scale, stop, fade, elec; uniform vec3 smoke; uniform vec4 trail; void main(){ vec2 n = q * 2.0 - 1.0; vec3 d = normalize(F + R * n.x / k.x + U * n.y / k.y); vec3 e = (cam - at) / scale; vec3 s = stop > 0.0 && d.z < 0.0 ? vec3((cam.z / -d.z) / scale) : vec3(1000.0); o = Gas(vec3(dot(e, ax), dot(e, ay), dot(e, az)), vec3(dot(d, ax), dot(d, ay), dot(d, az)), s.x, boxHalf, half_, tall, mixed, T, steps, hot, fine, stop, trail, vec3(dot(sun, ax), dot(sun, ay), dot(sun, az)), sunL, skyL, smoke, elec, bright) * fade; }');
        gl.useProgram(G); const un = (n, ...v) => gl['uniform' + v.length + 'f'](gl.getUniformLocation(G, n), ...v); const box = new Float32Array(raw.slice(0, 16).buffer);
        [0, 1].forEach(m => { const t = gl.createTexture(); gl.activeTexture(gl.TEXTURE4 + m); gl.bindTexture(gl.TEXTURE_3D, t); gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA8, c.x, c.y, c.z, 0, gl.RGBA, gl.UNSIGNED_BYTE, raw.subarray(one * m + 16, one * (m + 1))); for (const [a, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_R, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_3D, a, v); gl.uniform1i(gl.getUniformLocation(G, 'g' + m), 4 + m); });
        // Which way its box stands: up, or with its head toward where it flies.
        const az = nrm(c.up || [0, 0, 1]), turn = c.turn || 0, ax = Math.abs(az[2]) > 0.99 ? [Math.cos(turn), Math.sin(turn), 0] : nrm(cross([0, 0, 1], az)), ay = cross(az, ax), wide = box[0] + ((c.half1 ?? box[0]) - box[0]) * c.mix, tall = box[2] + ((c.tall1 ?? box[2]) - box[2]) * c.mix;
        un('cam', ...j.cam); un('R', ...R); un('U', ...U); un('F', ...F); un('k', kx, ky); un('at', ...c.at); un('ax', ...ax); un('ay', ...ay); un('az', ...az); un('half_', wide * (c.wide ?? 1)); un('boxHalf', c.boxHalf || wide * (c.wide ?? 1)); un('trail', ...(c.trail || [0, 0, 0, 1000])); un('elec', c.electric || 0); un('smoke', ...(c.smoke || [0.075, 0.075, 0.075])); un('tall', tall); un('mixed', c.mix); un('T', j.t); un('hot', c.hot ?? 1); un('fine', c.sooty ?? 0.25); un('bright', c.bright ?? 5); un('steps', c.steps ?? 64); un('scale', c.scale ?? 1); un('stop', c.ground ? 1 : 0); un('fade', c.fade ?? 1); un('sun', ...nrm(j.sun || [0.4, 0.3, 0.8])); un('sunL', ...(j.sunLight || [0.1, 0.12, 0.2])); un('skyL', ...(j.skyLight || [0.05, 0.06, 0.09]));
        pass(G, S, []);
      }
      if (j.strands.length) {
        gl.blendFunc(gl.ONE, gl.ONE);
        const B = prog('#version 300 es\nin vec3 pos; in vec3 uv; out vec3 q; uniform vec3 cam, R, U, F; uniform vec2 k; void main(){ vec3 d = pos - cam; float z = dot(d, F); q = uv; gl_Position = vec4(dot(d, R) * k.x, dot(d, U) * k.y, z * 0.99 - 0.02, z); }', pre + 'in vec3 q; out vec4 o; uniform float Lit, Cool, T, Hue; void main(){ o = Bolt(q.xy, q.z, Lit, Cool, T, Hue); }');
        gl.useProgram(B); const un = (n, ...v) => gl['uniform' + v.length + 'f'](gl.getUniformLocation(B, n), ...v); un('cam', ...j.cam); un('R', ...R); un('U', ...U); un('F', ...F); un('k', kx, ky); un('T', j.t); un('Cool', j.cool || 0); un('Hue', j.hue ?? 0.4);
        gl.bindFramebuffer(gl.FRAMEBUFFER, S.f); gl.viewport(0, 0, j.w, j.h);
        for (const s of j.strands) {
          const L = s.p.filter(q => q.length < 5 || q[4] <= (s.reach ?? 2)), vs = [], tr = []; let along = 0; if (L.length < 2) continue;
          L.forEach((a, i) => { const pa = a.slice(0, 3); if (i) along += Math.hypot(...sub(pa, L[i - 1].slice(0, 3))); const far = Math.hypot(...sub(pa, j.cam)), w = Math.max(j.wide * (s.w ?? 1) * a[3], far * 0.0028 * Math.sqrt(a[3])), off = m => Math.hypot(...sub(L[m].slice(0, 3), pa)); let u = i, b = i; while (u + 1 < L.length && (u === i || off(u) < w * 1.6)) u++; while (b > 0 && (b === i || off(b) < w * 1.6)) b--; const d = nrm(sub(L[u].slice(0, 3), L[b].slice(0, 3))); let side = nrm(cross(d, sub(pa, j.cam))); vs.push(...add(pa, mul(side, -w)), -1, along, Math.min(1, a[3] * 1.6), ...add(pa, mul(side, w)), 1, along, Math.min(1, a[3] * 1.6)); if (i) { const k = i * 2; tr.push(k - 2, k - 1, k, k - 1, k + 1, k); } });
          gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(vs), gl.STATIC_DRAW); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(tr), gl.STATIC_DRAW);
          [['pos', 0], ['uv', 12]].forEach(([n, o]) => { const l = gl.getAttribLocation(B, n); if (l >= 0) { gl.enableVertexAttribArray(l); gl.vertexAttribPointer(l, 3, gl.FLOAT, false, 24, o); } });
          un('Lit', (j.lit ?? 1) * (s.k ?? 1) * (s.d ? (s.b ?? j.branch ?? 1) : 1)); gl.drawElements(gl.TRIANGLES, tr.length, gl.UNSIGNED_SHORT, 0);
        }
      }
      if (j.cinders && j.cinders.length) {
        // [x, y, z, vx, vy, vz, heat, size, how much shows] each, drawn as USpellGasSubsystem::DrawCinders does.
        const B = prog('#version 300 es\nin vec3 pos; in vec4 uv; out vec4 q; uniform vec3 cam, R, U, F; uniform vec2 k; void main(){ vec3 d = pos - cam; float z = dot(d, F); q = uv; gl_Position = vec4(dot(d, R) * k.x, dot(d, U) * k.y, z * 0.99 - 0.02, z); }', pre + 'in vec4 q; out vec4 o; void main(){ o = Cinder(q.xy, q.z, q.w); }');
        gl.blendFunc(gl.ONE, gl.ONE); gl.useProgram(B); gl.bindFramebuffer(gl.FRAMEBUFFER, S.f); gl.viewport(0, 0, j.w, j.h);
        const un = (n, ...v) => gl['uniform' + v.length + 'f'](gl.getUniformLocation(B, n), ...v); un('cam', ...j.cam); un('R', ...R); un('U', ...U); un('F', ...F); un('k', kx, ky);
        const vs = [], tr = [];
        j.cinders.forEach((c, i) => { const at = c.slice(0, 3), look = sub(at, j.cam), far = Math.hypot(...look), sight = mul(look, 1 / far), half = Math.max(c[7], far * 0.0011), v = c.slice(3, 6), ac = sub(v, mul(sight, dot(v, sight))), sp = Math.hypot(...ac), way = sp > 0.01 ? mul(ac, 1 / sp) : nrm(cross(sight, [0, 1, 0.01])), L = mul(way, half * 2.2 + sp * 0.008), W = mul(cross(sight, way), half * 2.2), t = Math.min(1, Math.max(0.25, c[7] / half)); for (const [a, b] of [[-1, -1], [-1, 1], [1, 1], [1, -1]]) vs.push(...add(add(at, mul(L, a)), mul(W, b)), a, b, c[6], t * (c[8] ?? 1)); const K = i * 4; tr.push(K, K + 1, K + 2, K, K + 2, K + 3); });
        gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(vs), gl.STATIC_DRAW); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(tr), gl.STATIC_DRAW);
        [['pos', 3, 0], ['uv', 4, 12]].forEach(([n, z, o]) => { const l = gl.getAttribLocation(B, n); gl.enableVertexAttribArray(l); gl.vertexAttribPointer(l, z, gl.FLOAT, false, 28, o); });
        gl.drawElements(gl.TRIANGLES, tr.length, gl.UNSIGNED_SHORT, 0);
      }
      if (j.rays && j.rays.length) {
        const B = prog('#version 300 es\nin vec3 pos; in vec4 uv; out vec4 q; uniform vec3 cam, R, U, F; uniform vec2 k; void main(){ vec3 d = pos - cam; float z = dot(d, F); q = uv; gl_Position = vec4(dot(d, R) * k.x, dot(d, U) * k.y, z * 0.99 - 0.02, z); }', pre + 'in vec4 q; out vec4 o; uniform float T; void main(){ o = Ray(q.xy, q.z, q.w, T); }');
        gl.blendFunc(gl.ONE, gl.ONE); gl.useProgram(B); gl.bindFramebuffer(gl.FRAMEBUFFER, S.f); gl.viewport(0, 0, j.w, j.h);
        const un = (n, ...v) => gl['uniform' + v.length + 'f'](gl.getUniformLocation(B, n), ...v); un('cam', ...j.cam); un('R', ...R); un('U', ...U); un('F', ...F); un('k', kx, ky); un('T', j.t);
        const vs = [], tr = [], square = (at, half, bright, kind) => { const s = nrm(sub(at, j.cam)), r = nrm(cross([0, 0, 1], s)), u = cross(s, r), K = vs.length / 7; for (const [a, b] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) vs.push(...add(at, add(mul(r, a * half), mul(u, b * half))), a, b, bright, kind); tr.push(K, K + 1, K + 2, K, K + 2, K + 3); };
        for (const r of j.rays) {
          const way = sub(r.to, r.from), long = Math.hypot(...way), n = Math.max(2, Math.ceil(long / 0.6)), eye = r.wide / 15 * 14, shows = r.shows ?? 1, fills = r.fills ?? 1;
          square(r.from, eye * (0.9 + 1.5 * fills + 0.8 * shows), fills * (0.45 + 0.55 * shows), r.kind + 10);
          if (shows <= 0) continue;
          const K = vs.length / 7;
          for (let i = 0; i <= n; i++) { const at = add(r.from, mul(way, i / n)), side = nrm(cross(way, sub(at, j.cam))), half = r.wide; for (const e of [-1, 1]) vs.push(...add(at, mul(side, e * half)), e, i / n * long, shows, r.kind); if (i) { const q = K + i * 2; tr.push(q - 2, q - 1, q, q - 1, q + 1, q); } }
          square(add(r.to, mul(nrm(way), -0.04)), r.wide * 1.5, shows * 0.8, r.kind + 10);
        }
        gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(vs), gl.STATIC_DRAW); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(tr), gl.STATIC_DRAW);
        [['pos', 3, 0], ['uv', 4, 12]].forEach(([n, z, o]) => { const l = gl.getAttribLocation(B, n); gl.enableVertexAttribArray(l); gl.vertexAttribPointer(l, z, gl.FLOAT, false, 28, o); });
        gl.drawElements(gl.TRIANGLES, tr.length, gl.UNSIGNED_SHORT, 0);
      }
      gl.disable(gl.BLEND);
      // A camera's bloom, as the game has: quarter size, wide.
      const A = target(j.w >> 2, j.h >> 2), C = target(j.w >> 2, j.h >> 2);
      const blur = prog(full, '#version 300 es\nprecision highp float; in vec2 q; out vec4 o; uniform sampler2D t0; uniform vec2 s; void main(){ vec3 c = vec3(0.0); float n = 0.0; for (int i = -24; i <= 24; ++i) { float w = exp(-float(i * i) / 60.0) + 0.12 * exp(-float(i * i) / 400.0); c += min(texture(t0, q + s * float(i)).rgb, vec3(30.0)) * w; n += w; } o = vec4(c / n, 1.0); }');
      gl.useProgram(blur); gl.uniform2f(gl.getUniformLocation(blur, 's'), 1 / A.w, 0); pass(blur, A, [S.t]); gl.useProgram(blur); gl.uniform2f(gl.getUniformLocation(blur, 's'), 0, 1 / A.h); pass(blur, C, [A.t]);
      const O = prog(full, '#version 300 es\nprecision highp float; in vec2 q; out vec4 o; uniform sampler2D t0, t1; void main(){ vec3 c = texture(t0, q).rgb + texture(t1, q).rgb * 0.10; c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14); o = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); }'); pass(O, null, [S.t, C.t]);
      return cv.toDataURL('image/jpeg', .93);
    }, { j, code });
    fs.writeFileSync(j.out || process.argv[3], Buffer.from(url.split(',')[1], 'base64'));
  }
  await b.close();
})();
