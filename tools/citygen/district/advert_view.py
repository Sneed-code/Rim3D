"""Shows the tower centre's moving adverts without Unreal: takes the very code of DistrictArtAdvertCode out of the commandlet, turns its few HLSL words
into WebGL's and draws it in a browser without a window.

    python3 advert_view.py PICTURES OUT.mp4 [--sheet lying|standing|strip] [--seconds 6] [--one N] [--wide 480]

PICTURES is the folder nc_set.py --pictures wrote. Without --one all pictures of the sheet are shown side by side, each held for the whole film."""
import argparse
import base64
import os
import re
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CPP = os.path.join(HERE, "../../../game/Source/Rim3DEditor/DistrictArtCommandlet.cpp")
SHEETS = {"lying": ("T_NC_AdsLying.jpg", 2, 4, 6, 1024, 512), "standing": ("T_NC_AdsStanding.jpg", 4, 2, 5, 512, 1024), "strip": ("T_NC_AdsStrip.jpg", 1, 2, 0, 1024, 107)}


def lines(text):
    return "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', text)).replace("\\n", "\n").replace('\\"', '"')


def shader():
    text = open(CPP, encoding="utf-8").read()
    noise = lines(re.search(r"#define DISTRICT_ART_NOISE(.*?)\n\n", text, re.S)[1])
    code = lines(re.search(r"DistrictArtAdvertCode = TEXT\(\s*DISTRICT_ART_NOISE(.*?)\);\n\n", text, re.S)[1])
    shapes, body = code.split("FDistrictAdvert Advert;\n")
    out = noise.replace("FDistrictNoise Noise;", "") + shapes
    out = re.sub(r"struct FDistrict\w+ \{", "", out)
    out = re.sub(r"^\};", "", out, flags=re.M)
    body = re.sub(r"Texture2DSampleGrad\((\w+), \w+, ", r"textureGrad(\1, ", body).replace("return float3", "nothing = float3")
    words = (("float2", "vec2"), ("float3", "vec3"), ("float4", "vec4"), ("lerp", "mix"), ("frac(", "fract("), ("ddx", "dFdx"), ("ddy", "dFdy"), ("fmod", "mod"), ("atan2", "atan"), ("Noise.", ""),
             ("Advert.", ""), ("dot_", "dotted"))
    for a, b in words:
        out, body = out.replace(a, b), body.replace(a, b)
    out, body = (re.sub(r"\b(\d+)\.xyz", r"\1", x) for x in (out, body))
    out = re.sub(r"vec3\(([01]),([01]),([01])\)", r"vec3(\1.0,\2.0,\3.0)", out)
    return """#version 300 es
precision highp float; precision highp int;
uniform sampler2D Sheet; uniform float T, Seed, Cols, Rows, Calm, Hold, Glow, Day, Night, Lit, One; in vec2 UV; out vec4 Colour;
#define saturate(x) clamp(x, 0.0, 1.0)
""" + out + "void main() { vec3 OutGlow; vec3 nothing;\n" + body + "vec3 g = OutGlow; g = g / (1.0 + 0.12 * g); Colour = vec4(pow(clamp(g, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); }"


PAGE = """<canvas id=c></canvas><script>
window.draw = null;
window.start = async (fs, src, cfg) => {
  const im = new Image(); im.src = src; await im.decode();
  const c = document.getElementById('c'); c.width = cfg.w * cfg.across; c.height = cfg.h * cfg.down;
  const g = c.getContext('webgl2', {preserveDrawingBuffer: true}), p = g.createProgram();
  const add = (k, t) => { const s = g.createShader(k); g.shaderSource(s, t); g.compileShader(s); if (!g.getShaderParameter(s, g.COMPILE_STATUS)) throw g.getShaderInfoLog(s); g.attachShader(p, s); };
  add(g.VERTEX_SHADER, `#version 300 es
  out vec2 UV; void main() { vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1); UV = vec2(q.x, 1.0 - q.y); gl_Position = vec4(q * 2.0 - 1.0, 0, 1); }`);
  add(g.FRAGMENT_SHADER, fs); g.linkProgram(p); g.useProgram(p);
  g.bindTexture(g.TEXTURE_2D, g.createTexture()); g.texImage2D(g.TEXTURE_2D, 0, g.SRGB8_ALPHA8, g.RGBA, g.UNSIGNED_BYTE, im); g.generateMipmap(g.TEXTURE_2D);
  g.texParameteri(g.TEXTURE_2D, g.TEXTURE_MIN_FILTER, g.LINEAR_MIPMAP_LINEAR);
  const set = (n, v) => g.uniform1f(g.getUniformLocation(p, n), v);
  for (const [n, v] of Object.entries(cfg.set)) set(n, v);
  window.draw = t => { for (let k = 0; k < cfg.shown.length; ++k) { g.viewport(k % cfg.across * cfg.w, (cfg.down - 1 - Math.floor(k / cfg.across)) * cfg.h, cfg.w, cfg.h);
    set('T', t + cfg.shown[k][1]); set('Seed', cfg.shown[k][0]); g.drawArrays(g.TRIANGLE_STRIP, 0, 4); } return c.toDataURL('image/jpeg', 0.93); };
};
</script>"""


def moment(want, total, hold, seconds):
    """A seed and a start at which a screen shows picture `want` and stays on it (the shader's own reckoning)."""
    for k in range(4000):
        seed = (k + .5) / 4000
        own = seed * 97 % 1
        turn = seed * 977
        n, s = int(turn), turn % 1 * hold
        if (n * (1 + 2 * int(own * 3.999)) + int(own * 7.999)) % total == want and 1.3 < s < 1.6 + max(0, hold - 3 - seconds):
            return seed, 0
    return .5, 0


def main():
    ask = argparse.ArgumentParser()
    ask.add_argument("pictures")
    ask.add_argument("out")
    ask.add_argument("--sheet", default="lying", choices=SHEETS)
    ask.add_argument("--seconds", type=float, default=6)
    ask.add_argument("--one", type=int)
    ask.add_argument("--wide", type=int, default=480)
    ask.add_argument("--fps", type=int, default=20)
    a = ask.parse_args()
    from playwright.sync_api import sync_playwright
    name, cols, rows, calm, w, h = SHEETS[a.sheet]
    hold = 0 if a.sheet == "strip" else a.seconds + 6 if a.one is None else 9
    shown = [moment(k, 8, hold, a.seconds) for k in (range(8) if a.one is None else [a.one])] if hold else [(.3, 0), (.7, 0)]
    across = (4 if a.sheet == "lying" else 8) if len(shown) == 8 else 1
    cfg = {"w": a.wide, "h": a.wide * h // w // 2 * 2, "across": across, "down": -(-len(shown) // across), "shown": shown,
           "set": {"Cols": cols, "Rows": rows, "Calm": calm, "Hold": hold, "Glow": 1.3, "Day": 4, "Night": 1, "Lit": 1}}
    src = "data:image/jpeg;base64," + base64.b64encode(open(os.path.join(a.pictures, name), "rb").read()).decode()
    with tempfile.TemporaryDirectory() as folder, sync_playwright() as p:
        own = "/opt/pw-browsers/chromium"  # the cloud machines have a browser of another age than the library
        browser = p.chromium.launch(executable_path=own if os.path.exists(own) else None, args=["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"])
        page = browser.new_page()
        page.set_content(PAGE)
        page.evaluate("([a, b, c]) => start(a, b, c)", [shader(), src, cfg])
        still = a.out.endswith((".jpg", ".png"))
        for k in range(1 if still else int(a.seconds * a.fps)):
            data = page.evaluate("t => draw(t)", k / a.fps + (1 if still else 0))
            open(a.out if still else os.path.join(folder, "%04d.jpg" % k), "wb").write(base64.b64decode(data.split(",")[1]))
        browser.close()
        if not still:
            subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-framerate", str(a.fps), "-i", os.path.join(folder, "%04d.jpg"), "-pix_fmt", "yuv420p", "-crf", "20", a.out], check=True)


if __name__ == "__main__":
    main()
