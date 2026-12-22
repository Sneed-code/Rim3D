from lib import *
import glob
print('bands 20-60 60-150 150-500 .5-2k 2-6k 6k+')
for d in ['Shot_TechShotgun','ShotTailOut_TechShotgun','ShotMech_TechShotgun','Dry_TechShotgun','TechShotgun_ChargeUp','TechShotgun_CellOut','TechShotgun_CellIn','TechShotgun_PrimeSwitch','TechShotgun_Vent','Shot_PumpShotgun','Shot_ChainShotgun']:
    for p in sorted(glob.glob(AST+f'Guns_Sounds_A/{d}/*.wav'))[:2]: rep(d,load(p))
for d in ['Shot_ChargeLance','ChargeLance_ChargeUp','Shot_HeavyChargeBlaster','Shot_DoomsdayLauncher']:
    for p in sorted(glob.glob(AST+f'Guns_Sounds_B/{d}/*.wav'))[:1]: rep(d,load(p))
for p in sorted(glob.glob(os.path.expanduser('~/mnt/Rim3D/game/Content/Rim3D/Sounds/cues/TechShotgun_*/*.wav'))): rep('GAME '+p.split('/')[-2],load(p))
for i in '362975 210878 160421 165804 266106 475806 55823 162146 325808 67878 110564 160037 610361 162229 621003 441373 668561 267899 369516 186937'.split():
    x=load(B+f'freesound/{i}.mp3'); rep('fs '+i,x[:12*R])
