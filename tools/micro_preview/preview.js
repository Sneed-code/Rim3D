// Close-up pictures of models with and without the shared grain, by the game's own shader (MicroSurfaceShader.hlsl) in a
// headless browser: docs/design/micro-surfaces.md, "Looking at it".
//
//   npm i three@0.170 (anywhere)   python3 tools/micro_surfaces.py --out <micro folder>
//   node preview.js <work folder> <shots.json>
//
// The work folder holds node_modules/three, micro/micro.bin and hdr/<name>.hdr (Poly Haven). shots.json is a list of
// {out, glb, hdr, at: [x, y, z] in 0..1 of the model's box, from: [x, y, z] direction, dist: metres, size: [w, h],
//  body, bare: names of grains or nothing, scale, amounts: [0, 1], looks: [[wear, dirt, grain], ...] instead of amounts for
//  furniture (with tools/prop_detail.py's two sheets in <work folder>/pd)}; the pictures of one shot stand side by side.
const { chromium } = require('/opt/node-tools/node_modules/playwright');
const fs = require('fs'), http = require('http'), path = require('path');
const [work, list] = process.argv.slice(2);
const root = path.join(__dirname, '..', '..');
const hlsl = fs.readFileSync(path.join(root, 'game/Source/Rim3DEditor/MicroSurfaceShader.hlsl'), 'utf8');
// Furniture and machines have shared wear under the grain (PropMaterials.h): its own code, read from there.
const prop = fs.readFileSync(path.join(root, 'game/Source/Rim3DEditor/PropMaterials.h'), 'utf8');
const lines = name => [...prop.split(`const TCHAR* const ${name} = TEXT(`)[1].split('");\n')[0].concat('"').matchAll(/^\s*"(.*)\\n"/gm)].map(m => m[1]).join('\n');
const worn = (lines('PlaceCode') + '\n' + lines('SolidCode')).replace(/(Wear|Grain)\.SampleGrad\(\1Sampler, /g, 'textureGrad(u$1, ')
  .replace(/float3 dx = ddx\(q\).*;/, 'float3 dx = dFdx(q), dy = dFdy(q), turn = fwidth(N);').replace('#if PIXELSHADER', '#if 1');
const wears = fs.existsSync(path.join(work, 'pd', 'T_PropWear.png'));
const surfaces = JSON.parse(fs.readFileSync(path.join(root, 'assets/micro_surfaces.json'))).surfaces;
const shots = JSON.parse(fs.readFileSync(list));
const defines = surfaces.map((s, i) => `#define MICRO_${s.name.toUpperCase()} ${i}.0`).join('\n') +
  `\nconst float kMicroMetres[${surfaces.length}] = float[](${surfaces.map(s => s.metres.toFixed(4)).join(', ')});\n`;
const types = { '.js': 'text/javascript', '.html': 'text/html' };
const page = `<script type="importmap">{"imports":{"three":"/work/node_modules/three/build/three.module.js","three/addons/":"/work/node_modules/three/examples/jsm/"}}</script><body></body>
<script type="module">import * as T from 'three';import {GLTFLoader} from 'three/addons/loaders/GLTFLoader.js';import {RGBELoader} from 'three/addons/loaders/RGBELoader.js';window.T=T;window.G=new GLTFLoader();window.H=new RGBELoader();window.ready=1</script>`;
const server = http.createServer((q, s) => {
  const url = decodeURIComponent(q.url);
  if (url === '/') { s.setHeader('content-type', 'text/html'); return s.end(page); }
  const file = url.startsWith('/work/') ? path.join(work, url.slice(6)) : url.slice(4); // /abs/<file>
  s.setHeader('content-type', types[path.extname(file)] || 'application/octet-stream');
  fs.createReadStream(file).on('error', () => { s.statusCode = 404; s.end(); }).pipe(s);
}).listen(0);
(async () => {
  const browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const pg = await browser.newPage();
  pg.on('console', m => /Driver Message|GPU stall/.test(m.text()) || console.log(m.text().slice(0, 1500)));
  pg.on('pageerror', e => console.log(String(e)));
  await pg.goto(`http://localhost:${server.address().port}/`);
  await pg.waitForFunction('window.ready');
  await pg.evaluate(async ({ hlsl, defines, layers, worn, wears }) => {
    const d = new Uint8Array(await (await fetch('/work/micro/micro.bin')).arrayBuffer());
    for (let i = 0; i < d.length; i += 4) { const t = d[i]; d[i] = d[i + 2]; d[i + 2] = t; }
    const size = Math.round(Math.sqrt(d.length / 4 / layers));
    const micro = new T.DataArrayTexture(d, size, size, layers);
    Object.assign(micro, { wrapS: T.RepeatWrapping, wrapT: T.RepeatWrapping, magFilter: T.LinearFilter, minFilter: T.LinearMipmapLinearFilter, generateMipmaps: true, anisotropy: 8, needsUpdate: true });
    const r = window.r = new T.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
    r.toneMapping = T.AgXToneMapping; r.shadowMap.enabled = true; r.shadowMap.type = T.PCFSoftShadowMap;
    document.body.appendChild(r.domElement);
    window.env = {}; window.models = {};
    // Read as they are: a picture element would multiply the colours by the alpha.
    const sheet = async n => {
      const blob = await (await fetch('/work/pd/' + n + '.png')).blob();
      const t = new T.Texture(await createImageBitmap(blob, { premultiplyAlpha: 'none', colorSpaceConversion: 'none' }));
      return Object.assign(t, { wrapS: T.RepeatWrapping, wrapT: T.RepeatWrapping, minFilter: T.LinearMipmapLinearFilter, flipY: false, anisotropy: 8, needsUpdate: true });
    };
    window.uniforms = { uMicro: { value: micro }, uAmount: { value: 1 }, uBody: { value: -1 }, uBare: { value: -1 }, uScale: { value: 1 }, uAge: { value: new T.Vector2(0, 0) }, uWear: { value: wears ? await sheet('T_PropWear') : null }, uGrain: { value: wears ? await sheet('T_PropGrain') : null } };
    window.patch = m => {
      m.onBeforeCompile = s => {
        Object.assign(s.uniforms, window.uniforms);
        s.vertexShader = s.vertexShader.replace('void main() {', 'varying vec3 vOwn, vAt, vUp;\nvoid main() {\nvec4 inW = modelMatrix * vec4(position, 1.0); vAt = vec3(inW.x, inW.z, inW.y) * 100.0;\nvec3 nW = mat3(modelMatrix) * normal; vUp = vec3(nW.x, nW.z, nW.y);\nvOwn = vec3(position.x, position.z, position.y) * 100.0;');
        s.fragmentShader = s.fragmentShader.replace('void main() {', `
precision highp sampler2DArray;
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define lerp mix
#define MICRO_NORMAL(l) normalize(Nrm + (l))
#define MICRO_SCAN(uv, layer, dx, dy) textureGrad(uMicro, vec3(uv, layer), dx, dy)
uniform sampler2DArray uMicro; uniform float uAmount, uBody, uBare, uScale; varying vec3 vOwn, vAt, vUp;
uniform sampler2D uWear, uGrain; uniform vec2 uAge;
${defines}
float OutRough; vec3 OutNormal;
void propWear(vec3 Base, float Rough, float Metal, float AO, vec3 P, vec3 N, vec3 T, float Amount, float Dirt, float OldRust, out vec3 oc, out float orr, out float om, out vec3 ob) {
vec3 Nm = vec3(0.0, 0.0, 1.0);
${worn}
oc = c; orr = r; om = metalOut; ob = T * bump.x + bi * bump.y;
}
vec3 micro(vec3 Base, float Rough, float Metal, vec3 Nrm, vec3 P, vec3 PX, vec3 PY, vec3 WX, vec3 WY, float Body, float Bare, float Amount, float Quality, float Copy, float Fixed) {
${hlsl}
}
void main() {`).replace('#include <emissivemap_fragment>', `#include <emissivemap_fragment>
if (uAge.x + uAge.y > 0.0) {
  vec3 pc, pb; float pr, pm; vec3 pn = normalize(vUp), pt = normalize(cross(abs(pn.z) > 0.9 ? vec3(1, 0, 0) : vec3(0, 0, 1), pn));
  float ao = 1.0;
#ifdef USE_AOMAP
  ao = texture2D(aoMap, vAoMapUv).r;
#endif
  propWear(diffuseColor.rgb, roughnessFactor, metalnessFactor, ao, vAt, pn, pt, uAge.x, uAge.y, uAge.y < 0.05 ? 0.0 : 1.0, pc, pr, pm, pb);
  diffuseColor.rgb = pc; roughnessFactor = pr; metalnessFactor = pm;
  normal = normalize(normal + mat3(viewMatrix) * vec3(pb.x, pb.z, pb.y));
}
vec3 wAt = -vViewPosition * 100.0 * uScale;
diffuseColor.rgb = micro(diffuseColor.rgb, roughnessFactor, metalnessFactor, normal, vOwn, dFdx(vOwn), dFdy(vOwn), dFdx(wAt), dFdy(wAt), uBody, uBare, uAmount, 1.0, 0.0, 0.0);
roughnessFactor = OutRough; normal = OutNormal;`);
      };
      m.needsUpdate = true;
    };
  }, { hlsl, defines, layers: surfaces.length, worn, wears });
  const id = n => n === undefined || n === null ? -1 : surfaces.findIndex(s => s.name === n);
  for (const s of shots) {
    const urls = await pg.evaluate(async ({ s, body, bare }) => {
      const r = window.r, [w, h] = s.size || [900, 700];
      r.setSize(w, h); r.toneMappingExposure = s.exposure || 1;
      const hdr = s.hdr || 'studio_small_09';
      if (!window.env[hdr]) {
        const t = await window.H.loadAsync('/work/hdr/' + hdr + '.hdr'); t.mapping = T.EquirectangularReflectionMapping;
        window.env[hdr] = new T.PMREMGenerator(r).fromEquirectangular(t).texture;
      }
      if (window.last !== s.glb) {
        window.now = (await window.G.loadAsync('/abs' + s.glb)).scene; window.last = s.glb;
        window.now.traverse(o => { if (o.isMesh) { o.castShadow = o.receiveShadow = true; for (const m of [].concat(o.material)) { if (!m.transparent) window.patch(m); for (const k of ['map', 'normalMap', 'roughnessMap']) if (m[k]) m[k].anisotropy = 8; } } });
      }
      const model = window.now, scene = new T.Scene();
      scene.add(model); scene.environment = window.env[hdr]; scene.environmentIntensity = 0.75; scene.background = new T.Color(0x2b2d30);
      const box = new T.Box3().setFromObject(model), size = box.getSize(new T.Vector3());
      const at = box.min.clone().add(size.clone().multiply(new T.Vector3(...(s.at || [0.5, 0.5, 0.5]))));
      const from = new T.Vector3(...(s.from || [0.5, 0.35, 1])).normalize();
      // The nearest surface along that line, so "dist" is measured from the thing looked at.
      const ray = new T.Raycaster(at.clone().addScaledVector(from, size.length()), from.clone().negate());
      model.updateMatrixWorld(true);
      const hit = ray.intersectObject(model, true)[0];
      const look = hit ? hit.point : at;
      const cam = new T.PerspectiveCamera(s.fov || 40, w / h, 0.01, 200);
      cam.position.copy(look).addScaledVector(from, s.dist || 1); cam.lookAt(look);
      const sun = new T.DirectionalLight(0xfff2e0, s.sun ?? 2.2);
      const side = new T.Vector3().crossVectors(new T.Vector3(0, 1, 0), from).normalize();
      sun.position.copy(look).addScaledVector(side, -4).add(new T.Vector3(0, 4, 0)).addScaledVector(from, 1.5); sun.target.position.copy(look);
      sun.castShadow = true; sun.shadow.mapSize.set(2048, 2048); sun.shadow.bias = -0.0004; sun.shadow.normalBias = 0.01;
      Object.assign(sun.shadow.camera, { left: -2, right: 2, top: 2, bottom: -2, near: 0.1, far: 12 });
      scene.add(sun, sun.target);
      window.uniforms.uBody.value = body; window.uniforms.uBare.value = bare; window.uniforms.uScale.value = s.scale || 1;
      const out = [];
      for (const a of s.looks || (s.amounts || [0, 1]).map(a => [0, 0, a])) { window.uniforms.uAge.value.set(a[0], a[1]); window.uniforms.uAmount.value = a[2]; r.render(scene, cam); out.push(r.domElement.toDataURL('image/jpeg', 0.93)); }
      return out;
    }, { s, body: id(s.body), bare: id(s.bare) });
    urls.forEach((u, i) => fs.writeFileSync(`${s.out}_${i}.jpg`, Buffer.from(u.split(',')[1], 'base64')));
    console.log(s.out);
  }
  await browser.close(); server.close();
})();
