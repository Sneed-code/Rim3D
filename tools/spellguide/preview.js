// Draws the aim guide of a spell in a browser with the game's own shader code (SpellGuideShader.h), over a picture:
//   node preview.js job.json out.jpg
// job: {bg, w, h, cam:[x,y,z], look:[x,y,z], lens (mm, 36 wide), t, guides:[{look, charge, reach, line:[[x,y,z]..] metres,
//       wide (m, half), at, normal, radius (m), who:{at, r}}]}   Several jobs: a list, with "out" in each.
const fs = require('fs'), path = require('path');
const { chromium } = require('playwright');
const head = fs.readFileSync(path.join(__dirname, '../../game/Source/Rim3DEditor/SpellGuideShader.h'), 'utf8');
let code = [...head.matchAll(/^\t"(.*)\\n"/gm)].map(m => m[1].replace(/\\"/g, '"')).join('\n');
code = code.replace(/float([234])/g, 'vec$1').replace(/\blerp\b/g, 'mix').replace(/\bfrac\b/g, 'fract').replace(/\batan2\b/g, 'atan')
  .replace(/saturate\(/g, 'sat(').replace(/\bround\b/g, 'rnd');
const jobs = [].concat(JSON.parse(fs.readFileSync(process.argv[2])));
(async () => {
  const b = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const p = await b.newPage(); p.on('console', m => console.log(m.text()));
  for (const j of jobs) {
    j.bgData = j.bg ? 'data:image/jpeg;base64,' + fs.readFileSync(j.bg).toString('base64') : null;
    const url = await p.evaluate(async ({ j, code }) => {
      const cv = document.createElement('canvas'); cv.width = j.w; cv.height = j.h;
      const gl = cv.getContext('webgl2', { preserveDrawingBuffer: true, antialias: true, alpha: false });
      const sh = (t, s) => { const o = gl.createShader(t); gl.shaderSource(o, s); gl.compileShader(o); if (!gl.getShaderParameter(o, gl.COMPILE_STATUS)) { console.log(gl.getShaderInfoLog(o)); console.log(s.split('\n').map((x, i) => (i + 1) + ' ' + x.slice(0, 150)).join('\n').slice(0, 3000)); } return o; };
      const prog = (v, f) => { const o = gl.createProgram(); gl.attachShader(o, sh(gl.VERTEX_SHADER, v)); gl.attachShader(o, sh(gl.FRAGMENT_SHADER, f)); gl.linkProgram(o); return o; };
      // The picture, back to light, then the guide over it in light, then to the screen: done in one pass per guide on a float target.
      const V = '#version 300 es\nin vec3 pos; in vec2 uv; in float share; out vec2 q; out float s; uniform vec3 cam, R, U, F; uniform vec2 k; void main(){ vec3 d = pos - cam; float z = dot(d, F); q = uv; s = share; gl_Position = vec4(dot(d, R) * k.x, dot(d, U) * k.y, z * 0.99 - 0.02, z); }';
      const Fr = '#version 300 es\nprecision highp float; in vec2 q; in float s; out vec4 o; uniform float Part, Look, T, Charge, Reach, Fade; float sat(float x) { return clamp(x, 0.0, 1.0); } vec3 sat(vec3 x) { return clamp(x, 0.0, 1.0); }\n' + code + '\nvoid main(){ Px = Grain(Part, q); vec4 c = Draw(Part, Look, q, s, T, Charge, Reach, Fade); o = vec4(c.rgb, c.a); }';
      gl.getExtension('EXT_color_buffer_float'); gl.getExtension('EXT_color_buffer_half_float');
      const tex = gl.createTexture(), fb = gl.createFramebuffer(); gl.bindTexture(gl.TEXTURE_2D, tex); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, j.w, j.h, 0, gl.RGBA, gl.HALF_FLOAT, null); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.bindFramebuffer(gl.FRAMEBUFFER, fb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0); gl.viewport(0, 0, j.w, j.h);
      const full = '#version 300 es\nout vec2 q; void main(){ q = vec2(gl_VertexID == 1 ? 2.0 : 0.0, gl_VertexID == 2 ? 2.0 : 0.0); gl_Position = vec4(q * 2.0 - 1.0, 0.0, 1.0); }';
      if (j.bgData) {
        const im = new Image(); im.src = j.bgData; await im.decode(); const bt = gl.createTexture(); gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, bt); gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, im); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        const P = prog(full, '#version 300 es\nprecision highp float; in vec2 q; out vec4 o; uniform sampler2D t; void main(){ vec3 c = pow(texture(t, q).rgb, vec3(2.2)); o = vec4(c / max(vec3(1.02) - c, 0.02) * 0.75, 1.0); }'); gl.useProgram(P); gl.uniform1i(gl.getUniformLocation(P, 't'), 1); gl.drawArrays(gl.TRIANGLES, 0, 3); gl.activeTexture(gl.TEXTURE0);
      } else { gl.clearColor(j.back || 0.05, j.back || 0.05, j.back || 0.06, 1); gl.clear(gl.COLOR_BUFFER_BIT); }
      const sub = (a, b) => a.map((x, i) => x - b[i]), dot = (a, b) => a.reduce((s, x, i) => s + x * b[i], 0), mul = (a, k) => a.map(x => x * k), add = (a, b) => a.map((x, i) => x + b[i]), cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], nrm = a => mul(a, 1 / Math.hypot(...a));
      const F = nrm(sub(j.look, j.cam)), R = nrm(cross(F, [0, 0, 1])), U = cross(R, F), kx = j.lens / 18, ky = kx * j.w / j.h;
      const P = prog(V, Fr); gl.useProgram(P); const un = (n, ...v) => gl['uniform' + v.length + 'f'](gl.getUniformLocation(P, n), ...v);
      un('cam', ...j.cam); un('R', ...R); un('U', ...U); un('F', ...F); un('k', kx, ky); un('T', j.t);
      gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
      const draw = (g, part, vs, tris) => { const A = new Float32Array(vs.flat()); gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, A, gl.STATIC_DRAW); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(tris), gl.STATIC_DRAW); [['pos', 3, 0], ['uv', 2, 12], ['share', 1, 20]].forEach(([n, c, o]) => { const l = gl.getAttribLocation(P, n); if (l >= 0) { gl.enableVertexAttribArray(l); gl.vertexAttribPointer(l, c, gl.FLOAT, false, 24, o); } }); un('Part', part); un('Look', g.look); un('Charge', g.charge ?? 1); un('Reach', g.reach ?? 1); un('Fade', g.fade ?? 1); gl.drawElements(gl.TRIANGLES, tris.length, gl.UNSIGNED_SHORT, 0); };
      for (const g of j.guides) {
        if (g.at) { const n = nrm(g.normal || [0, 0, 1]), x = nrm(cross(Math.abs(n[2]) > .9 ? [0, 1, 0] : [0, 0, 1], n)), y = cross(n, x); const c = (a, b) => [...add(add(g.at, mul(n, .04)), add(mul(x, a * g.radius), mul(y, b * g.radius))), a, b, 0]; draw(g, 1, [c(-1, -1), c(1, -1), c(1, 1), c(-1, 1)], [0, 1, 2, 0, 2, 3]); }
        if (g.who) { const f = nrm(sub(g.who.at, j.cam)), x = nrm(cross(f, [0, 0, 1])), y = cross(x, f); const c = (a, b) => [...add(g.who.at, add(mul(x, a * g.who.r), mul(y, b * g.who.r))), a, b, 0]; draw(g, 2, [c(-1, -1), c(1, -1), c(1, 1), c(-1, 1)], [0, 1, 2, 0, 2, 3]); }
        if (g.line) { const L = g.line, S = [0]; for (let i = 1; i < L.length; i++) S.push(S[i - 1] + Math.hypot(...sub(L[i], L[i - 1]))); const vs = [], tr = []; L.forEach((p, i) => { const d = nrm(sub(L[Math.min(i + 1, L.length - 1)], L[Math.max(i - 1, 0)])); let s = cross(d, sub(p, j.cam)); s = nrm(s); const w = g.wide; vs.push([...add(p, mul(s, -w)), S[i], -1, S[i] / S.at(-1)], [...add(p, mul(s, w)), S[i], 1, S[i] / S.at(-1)]); if (i) { const k = i * 2; tr.push(k - 2, k - 1, k, k - 1, k + 1, k); } }); draw(g, 0, vs, tr); }
      }
      gl.disable(gl.BLEND); gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.bindTexture(gl.TEXTURE_2D, tex);
      const O = prog(full, '#version 300 es\nprecision highp float; in vec2 q; out vec4 o; uniform sampler2D t; void main(){ vec3 c = texture(t, q).rgb / 0.75; c = c * 1.02 / (1.0 + c); o = vec4(pow(c, vec3(1.0 / 2.2)), 1.0); }'); gl.useProgram(O); gl.drawArrays(gl.TRIANGLES, 0, 3);
      return cv.toDataURL('image/jpeg', .93);
    }, { j, code });
    fs.writeFileSync(j.out || process.argv[3], Buffer.from(url.split(',')[1], 'base64'));
  }
  await b.close();
})();
