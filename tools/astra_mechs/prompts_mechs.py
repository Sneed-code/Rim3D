"""Stable Audio 3 Medium prompts for the Astra mech remake (thread vd8uyh). JOBS[folder] = [(cue, prompt, seconds, seeds)];
folder "_shared_raw" is the shared set, every other folder is a machine's raw/. Two prompt wordings per cue (_a, _b)."""
import re
from mechs import MECHS

NOMUS = ", no music, no speech, no voices, realistic field recording, game sound effect, high quality"
SH = [42, 7, 11, 23]
SM = [42, 7]

SHARED = [
 ("Hit_Bullet", 4, "rifle bullets hitting thick steel armour plate of a war robot, sharp metallic pings and spangs, close",
  "bullet impacts on armoured metal, hard metal clank and ping, short"),
 ("Ricochet", 4, "bullet ricochet off sloped steel armour, metallic spang and whining zing flying away",
  "ricochet whine of a bullet glancing off metal plate"),
 ("Hit_Heavy", 4, "heavy explosive shell hitting a giant steel robot, huge deep metallic clang and blast, metal ringing",
  "sledgehammer blow on a massive armoured machine, deep metal boom and ring"),
 ("PlateOff", 4, "a heavy steel armour plate torn off a robot and crashing to the ground, metal shriek, bolts snapping, clang",
  "armour panel ripped off a machine, tearing metal and heavy clatter on ground"),
 ("Sparks_Loop", 8, "damaged robot electrical sparks crackling and fizzing, short circuits arcing, continuous",
  "broken machine wiring sparking, electric crackle and buzz, steady"),
 ("Fire_Loop", 10, "a burning wrecked machine, roaring flames, crackling, metal ticking and popping, continuous",
  "fire burning on a destroyed robot, oily flames roaring and crackling, steady"),
 ("Leak_Loop", 8, "hydraulic fluid spraying from a ruptured high pressure hose, hissing spray, dripping, continuous",
  "pressurised hydraulic line leaking, sharp hiss and sputter, steady"),
 ("ShortCircuit", 3, "a big electrical short circuit inside a robot, loud zap, bang and crackle, power dying",
  "electrical arc flash and pop with buzzing, sparks"),
 ("WreckCrash_Heavy", 5, "a huge steel war robot collapsing and crashing to the ground, enormous metal crash, debris, groaning metal",
  "giant machine falling over, heavy metal impact on earth, parts clattering, settling creaks"),
 ("WreckCrash_Light", 4, "a small robot collapsing onto the ground, metal clatter and thud, parts rattling",
  "light machine falling and breaking, metal crash and rolling parts"),
 ("CoreBlast", 4, "a robot power core exploding, sharp electric blast with a deep boom and crackling discharge",
  "energy reactor detonation in a machine, boom with electric zap tail"),
 ("Shield_Hit", 3, "a bullet hitting a sci-fi energy shield, deep absorbing thud with electric shimmer",
  "energy barrier absorbing an impact, resonant hum pulse and crackle"),
 ("Shield_Up", 4, "a sci-fi energy shield powering up, rising deep hum, electric swell, locking in",
  "force field generator activating, low throbbing swell and shimmer"),
 ("Shield_Down", 4, "an overloaded energy shield collapsing, electric crack, shattering shimmer, power dying",
  "force field failing and bursting, zap and fading crackle"),
 ("Shield_Loop", 8, "an active sci-fi energy shield humming, deep steady electric drone with faint shimmer, continuous",
  "force field generator running, low hum and soft crackle, steady"),
 ("Servo_Generic", 3, "a robot joint servo motor moving, short electric whine with hydraulic hiss",
  "mechanical arm actuator moving, servo whir and clunk"),
]

WEIGHT = {"light": "a small light walking robot", "medium": "a man-sized walking war robot",
          "heavy": "a huge heavy war machine weighing several tonnes"}
COMMON = [
 ("Step", 3, "{w} footstep, metal foot striking dirt, {wt}", "{w} walking, a single heavy step, servo and metal clank"),
 ("StepRun", 3, "{w} running footstep, fast metal foot impact on dirt", "{w} stomping quickly, single footfall"),
 ("Servo", 3, "{w} joint servo moving, electric motor whine and hydraulic hiss", "{w} actuator moving, whir and clunk"),
 ("IdleLoop", 10, "{w} standing idle, engine hum, servos ticking, faint hydraulics, continuous", "{w} powered on and waiting, low drone and quiet whirs, steady"),
 ("Scan", 3, "{w} sensor scanning, electronic chirps and pings", "robot scanning the area, short digital beeps and whir"),
 ("Aggro", 3, "{w} spotting an enemy, loud menacing machine alarm, {voice}", "hostile robot alert, {voice}, aggressive"),
 ("Alert", 3, "{w} combat chatter, short harsh electronic bursts and warbles", "battle robot signalling, short aggressive digital chirps"),
 ("Hurt", 3, "{w} hit and damaged, servo screech and electronic distress warble, metal impact", "robot taking damage, metallic hit with a glitchy squeal"),
 ("HurtBad", 3, "{w} badly damaged, system alarm, power stutter, electric crackle", "heavily damaged machine, failing hum, alarms and sparks"),
 ("StunnedLoop", 8, "{w} hit by an EMP, stuttering electric crackle and dying hum, glitching, continuous", "robot disabled by electromagnetic pulse, buzzing static and twitching servos, steady"),
 ("Reboot", 4, "{w} rebooting, power coming back, startup chirps, servos twitching", "robot restarting systems, rising hum and digital beeps"),
 ("Death", 4, "{w} destroyed, power down wail, servos dying, collapse", "machine shutting down as it dies, descending whine and crackle"),
]
CLASS = {"Mech_Reaper": ("medium", "a sharp shrieking metallic screech"),
         "Mech_Lancer": ("medium", "a cold electronic horn bark"),
         "Mech_Dragoon": ("medium", "a clicking insectile electronic chatter"),
         "Mech_Centroid": ("heavy", "a deep grinding mechanical groan"),
         "Mech_Militor": ("light", "a high quick angry beeping warble"),
         "Mech_Scorcher": ("light", "a hissing crackling electronic snarl"),
         "Mech_Termite": ("heavy", "a low rumbling mechanical growl"),
         "Mech_Juggernaut": ("heavy", "a huge mechanical bellow of horns and servos"),
         "Mech_Legionary": ("medium", "a sharp two-tone electronic siren"),
         "Mech_Centurion": ("heavy", "a deep foghorn-like machine blare"),
         "Mech_Disruptor": ("heavy", "a distorted data-noise screech with radio static")}
WT = {"light": "small and tight", "medium": "solid", "heavy": "deep ground-shaking thud"}


def _specific(text):
    # "`Cue` (N description)" -> [(cue, description)]
    out = []
    for cue, inner in re.findall(r"`(\w+)`\s*\(([^)]*)\)", text):
        desc = re.sub(r"^\d+\s*", "", inner).strip()
        if desc in ("", "loop"):
            words = re.sub(r"(?<!^)([A-Z])", r" \1", cue).lower()
            desc = words + (" loop, continuous" if desc == "loop" else " sound")
        out.append((cue, desc))
    return out


JOBS = {"_shared_raw": [(c, p + NOMUS, d, SH) for c, d, *ps in SHARED for p in ps]}
for name, m in MECHS.items():
    w_cls, voice = CLASS[name]
    w = "%s (%s)" % (WEIGHT[w_cls], m["label"].replace("remnant ", ""))
    jobs = []
    seen = set()
    for cue, dur, a, b in COMMON:
        seen.add(cue)
        for v, p in (("a", a), ("b", b)):
            jobs.append((cue + "_" + v, p.format(w=w, wt=WT[w_cls], voice=voice) + NOMUS, dur, SM))
    for cue, desc in _specific(m["sounds"]):
        if cue in seen:
            continue
        seen.add(cue)
        loop = "loop" in desc.lower() or cue.endswith("Loop")
        dur = 10 if loop else 4
        jobs.append((cue + "_a", "%s, %s" % (w, desc) + NOMUS, dur, SM))
        jobs.append((cue + "_b", "%s%s, sci-fi war machine sound effect" % (desc[0].upper(), desc[1:]) + NOMUS, dur, SM))
    JOBS[name + "/raw"] = jobs
# shared prompts have no _a/_b suffix yet
JOBS["_shared_raw"] = [(c + "_" + v, p + NOMUS, d, SH) for c, d, a, b in SHARED for v, p in (("a", a), ("b", b))]

if __name__ == "__main__":
    n = sum(len(s) for j in JOBS.values() for *_, s in j)
    print(len(JOBS), "folders", n, "takes")
    for k, v in JOBS.items():
        print(k, len(v), [x[0] for x in v][:40])
