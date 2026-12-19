"""yrxrmz: raw Stable Audio 3 Medium takes for the Bulwark tank's sounds (Astra curates them in Tank_Sounds).
(cue, prompt, generated seconds, seeds). Two prompt wordings per cue (_a, _b), four seeds each."""
NOMUS = ", no music, no speech, no voices, realistic field recording, game sound effect, high quality"
S = [42, 7, 11, 23]
_C = [
 ("Tank_EngineIdle", 10, ["a 1500 horsepower V12 diesel engine of a main battle tank idling, deep throbbing rumble, turbo whistle, "
   "steady, heavy steel hull resonance, close", "main battle tank parked with its huge diesel engine running at idle, low "
   "rumbling chug and turbocharger hiss, cooling fans whirring, steady"]),
 ("Tank_EngineDrive", 10, ["a main battle tank driving at medium speed, huge diesel engine under load, deep roar and turbo whine, "
   "steady, no tracks", "heavy armoured vehicle diesel engine revving steadily under load while driving, powerful low roar, "
   "turbocharger whistle, constant"]),
 ("Tank_EngineHigh", 10, ["a main battle tank at full throttle, huge V12 diesel screaming at high rpm, roaring exhaust and turbo, "
   "constant", "tank engine at maximum revs, powerful howling diesel roar with turbocharger scream, steady"]),
 ("Tank_Tracks", 10, ["steel tank tracks clanking and squealing at speed on dirt, track links rattling over sprockets and road "
   "wheels, rhythmic heavy metal clatter, constant", "a heavy tracked vehicle rolling fast, loud squeaking and clanking steel "
   "track links, wheels squealing, gravel crunching, steady"]),
 ("Tank_TracksSlow", 10, ["tank tracks moving slowly, heavy steel links clanking one by one, deep squeaks, creaking suspension, "
   "gravel crunching, steady", "a tank creeping forward, slow metallic track clanks and loud squeals, heavy weight on dirt"]),
 ("Tank_TurretTraverse", 6, ["tank turret rotating, electric hydraulic traverse motor whine, gear grinding hum, heavy metal "
   "ring bearing rumble, steady", "a heavy armoured turret turning, servo motor whirring, hydraulic hum and gear whine"]),
 ("Tank_GunElevate", 4, ["tank cannon elevating, hydraulic actuator hum and creak, servo whine, short", "hydraulic gun "
   "elevation drive of a tank, smooth whirring hum with a soft metallic creak"]),
 ("Tank_EngineStart", 8, ["a main battle tank diesel engine starting up, starter motor whine, cough, huge diesel roaring to life "
   "then settling to idle", "huge armoured vehicle engine cold start, electric starter grinding, heavy diesel catches with a "
   "roar and black smoke cough, revs then idles"]),
 ("Tank_EngineStop", 6, ["a tank diesel engine shutting down, rumble winding down to silence, turbo spinning down, a last "
   "shudder and metal ticks", "heavy diesel engine switching off, rpm dropping, turbine whine fading, final clunk"]),
 ("Tank_CannonFire", 4, ["120mm tank cannon firing up close, enormous concussive boom, muzzle blast, deep chest thump, "
   "dust and debris rain, metallic recoil clank", "a main battle tank main gun shot, massive explosive blast, sharp crack and "
   "deep rolling boom, heavy recoil, very loud, close"]),
 ("Tank_CannonDistant", 5, ["distant tank cannon shot echoing across a valley, deep boom and long rolling thunder",
   "a tank gun firing far away, low thud with a rumbling echo over open land"]),
 ("Tank_Reload", 7, ["tank autoloader reloading the main gun: heavy breech block opening clank, spent stub casing drop, shell "
   "sliding on a tray, hydraulic rammer thrust, breech slamming shut, ready click", "loading a 120mm shell into a tank gun, "
   "heavy steel breech opens, shell rammed home with a metallic thunk, breech closes with a loud clang, mechanical"]),
 ("Tank_StubEject", 2, ["a heavy brass shell casing stub dropping onto a steel floor inside a tank, clank and roll",
   "spent tank shell base falling into a metal catch tray, heavy metallic clang"]),
 ("Tank_Hit_SmallArms", 2, ["rifle bullets hitting thick tank armour, sharp metallic pings and spangs, ricochets whining",
   "machine gun bullets striking heavy steel armour plate, pinging impacts and ricochets"]),
 ("Tank_Hit_Heavy", 3, ["a rocket hitting a tank's armour without penetrating, huge deep metallic clang and blast, steel ringing",
   "a heavy shell striking tank armour, enormous bell-like steel impact, shrapnel spray, ringing"]),
 ("Tank_Hit_Penetrate", 3, ["an anti tank round punching through armour, sharp crack, screeching spall inside, metal tearing, "
   "sparks", "armour piercing shell penetrating a tank hull, violent metallic crunch and spall rattle, hissing"]),
 ("Tank_Ricochet", 2, ["a large shell ricocheting off sloped tank armour, violent metallic spang and whirring whine flying off",
   "big ricochet off steel armour, sharp clang with a whizzing tail"]),
 ("Tank_ERA", 2, ["explosive reactive armour brick detonating on a tank, sharp loud bang, metal fragments spraying",
   "reactive armour tile exploding, crisp blast and shrapnel clatter on steel"]),
 ("Tank_PlateOff", 3, ["a heavy steel armour plate torn off and crashing to the ground, metal shriek and big clang",
   "a thick steel panel falling off a vehicle onto dirt, heavy metallic crash and rattle"]),
 ("Tank_TrackBreak", 4, ["a tank track snapping, loud metallic crack, heavy steel links whipping and clattering off the "
   "wheels, grinding", "tank track breaking, pin shears with a bang, the track runs off the sprocket, chains rattling"]),
 ("Tank_CookOff", 9, ["tank ammunition cook-off, a roaring jet of fire, chain of detonations, then a huge explosion blowing the "
   "turret off, metal crash, burning crackle", "catastrophic tank explosion, fierce whooshing flames, rapid internal blasts, "
   "massive boom, debris raining down"]),
 ("Tank_TurretLand", 3, ["a twenty ton steel tank turret crashing to the ground, enormous metallic thud, ground shaking, "
   "metal groan", "huge armoured turret slamming down onto dirt, colossal steel impact and creak"]),
 ("Tank_Burning", 10, ["a destroyed tank burning, roaring fire, crackling, occasional small ammunition pops, metal ticking "
   "and creaking, constant", "burning armoured vehicle wreck, fierce fire roar and crackle, hissing, small pops"]),
 ("Tank_EngineDamaged", 10, ["a damaged tank diesel engine running rough, misfiring, knocking, coughing and sputtering, "
   "grinding, constant", "a broken heavy diesel engine labouring, irregular knocks, backfires and rattles, steady"]),
 ("Tank_HatchOpen", 2, ["a heavy armoured tank hatch being unlatched and swung open, steel latch clack, hinge creak, thud "
   "against stop", "opening a thick steel hatch on a tank, lever clunk, heavy hinge squeak, metal thump"]),
 ("Tank_HatchClose", 2, ["a heavy tank hatch slammed shut and latched, deep steel clang, latch lever clack", "closing a thick "
   "armoured hatch, heavy metal slam and locking clunk"]),
 ("Tank_Climb", 2, ["a soldier climbing onto a tank, boots on steel armour, gloved hands grabbing metal handles, gear rattle",
   "boots stepping and scraping on a steel tank hull, climbing up, equipment jingling"]),
 ("Tank_SmokeLaunch", 3, ["tank smoke grenade launchers firing a salvo, several sharp pops and whooshes, grenades bursting "
   "into hissing smoke", "smoke discharger salvo, rapid dull thumps then hissing smoke canisters"]),
 ("Tank_Crush", 3, ["a tank driving over and crushing a brick wall and wooden crates, crunching, splintering, rubble falling",
   "heavy tracked vehicle crushing debris, metal and wood breaking under tracks, crunch"]),
 ("Tank_Brake", 3, ["a heavy tank braking hard, track squeal, hydraulic brake hiss, suspension creak", "a tank stopping, "
   "steel tracks screeching, air brake release hiss, the hull rocking"]),
 ("Tank_Gearshift", 2, ["a tank transmission shifting gear, heavy mechanical clunk, engine revs dip then pull, short",
   "heavy armoured vehicle gear change, gearbox clunk and diesel rev"]),
 ("Tank_Creak", 3, ["heavy steel tank suspension creaking and settling, torsion bars groaning, metal ticks", "a huge tank's "
   "hull settling on its suspension, deep metal creaks"]),
]
JOBS = []
for cue, sec, prompts in _C:
    for tag, pr in zip("ab", prompts):
        JOBS.append(("%s_%s" % (cue, tag), pr + NOMUS, sec, S))
