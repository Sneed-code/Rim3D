# Rim3D hair | 15 December 2026

**Offline geometry passed. Runtime unverified.** No game or editor launch. No push.
See [front and profile sheet](rest.jpg) for body mesh and sampled rest curves without undercoats or materials.
The straight bangs look thin at centre even before this pass. The cuts leave the eyes clear in the sheet.

## Causes and changes

- **Whip and pulse.** Niagara differences scaled bone velocity. At 60 Hz a 30 cm step at 30% supplied 540 cm/s, then a reverse impulse. A one-frame half turn at the old floor still supplied 2160 degrees/s. These are calculated inputs, not game telemetry. Contact and springs opposed each other where the groom started embedded. No evidence that extra substeps alone fix this.
- **Snaps.** 300 cm teleport threshold, explicit show reset, engine reactivation and SetPhysicsAsset resource recreation. StrandHair.cpp/.h now use head space, zero bone scales and no teleport reset. Removed the explicit reset. Refit via the per-tick asset collector with an equivalent short capsule alternating with a sphere so UE reloads radii. Engine hidden-to-visible initialization remains.
- **Body and clothing.** Worst sampled skin depth fell from 14.63 to 0.80 mm on base styles. The fresh 94-shape fit still has skin gaps up to 11.9 mm. The previous nearest-all garment vertex defeated the outward cone. On the central vest back within the LongStraight height range, median vertex distance outside an offline shell fell from 19.4 to -4.1 mm female and 16.0 to -8.5 mm male using the 35 degree median. Negative means covered. P90 remains 16.8/16.7 mm outside. This models the vest alone, rest skeleton, zero puff, no dynamic breast shapes. Male uses cached shapes.
- **Face.** 34,883 curves and 79,170 points in 55 of 100 base cuts before correction. Female LongStraight had zero crossings at rest. Motion, pose and fit remain possible causes of the screenshot. Chin-to-brow box extends 55 mm either side of eye centre and forward from 35 mm behind it. Two 29 mm eye-to-jaw capsules replace two slots in the existing budget.
- **One rule.** Project skin, lift short fringe or sweep long locks, check segments after all fitting and before guides. Move with the head, add 12% opposing airflow capped at 60 cm/s and 360 cm/s² with 120 ms smoothing. Reject hitches over 100 ms and samples at 1200 cm/s or 720 degrees/s. Damping 0.055 to 0.08. Full bend for 35%, 30% left at tips. No added guide or solver passes.
- **Files.** grow_hair.py and check_hair.py enforce the shared pass. mh_hair_import.py and style metadata clarify order. art_steps.json checks real exports before import. HairGroomsCommandlet.cpp and hair_grooms.json set the material. SmokeTestHair.cpp plus dispatcher/header add hair. STATUS and both design notes describe the change.

## Blender 5.3 Beta measurements

100 cached base Alembics replayed in memory, both real FBXs with eyes. 144 extra hats/undercoats also cleared the face test.
Only female LongStraight and Hair_L_StraightBangs were regrown, six exports including hats and undercoats. Reimport found zero face hits including guides.
The table shows curves/points before (all after 0/0), then skin and clothing depths before to after in mm. [CSV](measurements.csv) includes variants.
Depth samples every 96th strand, all non-root vertices, nearest triangle with outward ray for skin. Clothing uses front/back layer rays and nearest distance on ShirtStriped and TacticalVest.
Garment numbers are raw overlaps before runtime outfit collision. They are not post-simulation penetration depths. Values can include gaps between open layers.
The picture and counts do not certify slider extremes, perfect hairline density, interpolation between guides or animated contact.

|Cut|Female face|Skin|Cloth|Male face|Skin|Cloth|
|---|---:|---:|---:|---:|---:|---:|
|LongStraight|0/0|14.18 -> 0|49.75 -> 49.75|1/0|12.02 -> 0.24|52.17 -> 50.11|
|LongWavy|11/2|14.61 -> 0.37|47.9 -> 47.9|0/0|11.23 -> 0.23|42.73 -> 38.72|
|Ponytail|0/0|0 -> 0|38.93 -> 38.93|0/0|0 -> 0|38.75 -> 38.75|
|Bob|93/175|0 -> 0|7.23 -> 7.23|27/17|5.17 -> 0|27.84 -> 27.84|
|Short|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Buzz|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Braid|1/2|0 -> 0|23.03 -> 23.03|0/0|0 -> 0|28.08 -> 28.08|
|Afro|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Messy|32/34|0 -> 0|0 -> 0|7/12|0 -> 0|0 -> 0|
|NaturalCurls|1/1|14.63 -> 0.56|49.06 -> 48.58|0/0|13.45 -> 0.42|43.02 -> 37.8|
|ShoulderWavy|115/218|14.27 -> 0.09|28.9 -> 28.9|9/4|13.01 -> 0.13|38.08 -> 37.26|
|Twintails|0/0|0 -> 0|31.61 -> 31.61|0/0|0 -> 0|22.25 -> 22.25|
|Hair_L_Straight|947/1514|1.16 -> 0.39|36.1 -> 36.1|487/1130|0.98 -> 0.43|38.44 -> 38.41|
|Hair_L_StraightBangs|557/2254|2.41 -> 0.58|33.76 -> 33.76|408/2027|0.93 -> 0.37|38.49 -> 38.29|
|Hair_L_MessyClumps|1748/4033|0.91 -> 0.13|36.35 -> 36.35|737/1469|1.3 -> 0.34|38.46 -> 38.43|
|Hair_L_AfroCurly|0/0|0.35 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_M_BobBangs|848/1855|1.01 -> 0.59|25.96 -> 25.96|464/1455|0.76 -> 0.07|24.73 -> 24.73|
|Hair_M_BobCurly|1533/3464|1.35 -> 0.66|39.52 -> 39.52|922/1795|0.88 -> 0.49|38.45 -> 38.45|
|Hair_M_BobMessy|1172/2992|1.19 -> 0.6|29.11 -> 29.11|844/2761|0.91 -> 0.45|37.2 -> 37.2|
|Hair_M_BobSlick|2498/5549|1.21 -> 0.64|27.69 -> 27.69|1198/1968|0.81 -> 0.35|32.69 -> 32.69|
|Hair_M_BobStraight|658/1284|0.6 -> 0.6|29.22 -> 29.22|425/783|0.88 -> 0.5|38.41 -> 38.26|
|Hair_S_BobLayered|609/1356|1.03 -> 0.8|28.93 -> 28.93|215/388|1.18 -> 0.07|34.07 -> 34.07|
|Hair_M_Layered|293/689|4.43 -> 0.3|21.99 -> 21.99|17/32|5.14 -> 0.47|18.61 -> 18.61|
|Hair_M_SideSweptFringe|503/1055|2.38 -> 0.05|0 -> 0|413/828|1.04 -> 0.27|0 -> 0|
|Hair_M_TwistedBraids|502/930|0.09 -> 0.09|21.69 -> 21.69|97/117|0 -> 0|24.8 -> 24.8|
|Hair_M_FauxMohawk|64/65|0.38 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_M_Mohawk|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_360Waves|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_AfroFade|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_BaldingStubble|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_BrushCut|65/76|0.23 -> 0.23|24.5 -> 24.5|0/0|0.19 -> 0|0 -> 0|
|Hair_S_BuzzCut|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_Casual|3/4|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_Clean|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_Coil|804/1505|0 -> 0|0 -> 0|153/248|0 -> 0|0 -> 0|
|Hair_S_CoilBuzzCut|859/2319|0.81 -> 0.31|24.45 -> 23.42|323/767|0 -> 0|0 -> 0|
|Hair_S_Cornrows|330/553|0.07 -> 0.07|26.43 -> 26.43|13/16|0 -> 0|31.71 -> 31.71|
|Hair_S_CurlyFade|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_HairLoss|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_LowPonytail|859/1597|0.13 -> 0|29.13 -> 29.13|429/737|0 -> 0|36.62 -> 36.62|
|Hair_S_Messy|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_Pixie|3679/7332|0.87 -> 0.15|26.56 -> 26.56|3308/6698|0.12 -> 0|0 -> 0|
|Hair_S_PulledBack|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_RecedeMessy|0/0|0.35 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_SideSweptFringe|261/484|0 -> 0|0 -> 0|175/336|0 -> 0|0 -> 0|
|Hair_S_SlickBack|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_SweptUp|0/0|0 -> 0|0 -> 0|0/0|0 -> 0|0 -> 0|
|Hair_S_Updo|1789/4141|0 -> 0|25.43 -> 25.43|1070/2580|0 -> 0|30.59 -> 30.59|
|Hair_S_UpdoBraids|851/3596|0.62 -> 0.03|24.26 -> 23.16|467/2343|0.22 -> 0|20.72 -> 20.72|
|Hair_S_UpdoBuns|873/1423|1.17 -> 0.6|25.26 -> 25.26|116/157|0.11 -> 0|30.41 -> 30.41|

## Verification and remaining risk

- The second pass found five hat failures and up to 18.65 mm sampled depth inside an eye socket after lifting compressed curls. Constraining the final segment and exiting through the outer forehead cleared all five. Worst sampled skin depth across variants is now 1.05 mm.
- Reviewed UE 5.8 solver and refit code, the diff, art dependencies, labels and clip paths. Fixed stale collision extents, a shadowed variable and blank image alpha. Static checks and git diff --check passed.
- BuildOnly -Force -Threads 6 failed before compilation. UBT Log.BackupLogFile could not delete an existing AppData/Local/UnrealBuildTool/Trace-backup .uba file in this sandbox. No SDK/cache permission escalation or global changes. Git denied .git/index.lock. Files remain uncommitted.
- PC follow-up after full art rebuild and compilation is hair and feel. Hair checks paired 256² mask coverage <=5%, motion <=3x walk clamped 12-45%, <=8% after 1.5 s, still RGB change <=bare +3, and zero active reset edges. Inspect side/back panels for penetration. Card handover uses visibility and pictures. The carry test uses the ragdoll attachment, not the full sim carry sequence.
- No live measurements of flicker, GPU time, visible snaps, resets, dynamic clothing, ragdoll stability or the feel roll. Thresholds and scene captures need the real run. The rule cannot guarantee every animated strand clears every outfit.
