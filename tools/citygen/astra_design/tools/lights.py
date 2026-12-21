# Reuse the same imported meshes and camera, only replacing the environment and sun.
for mode,power,tint,angle,world_strength in [('day',5,(1,.92,.76),.02,1),('soft',1.3,(.9,.95,1),.6,1.3),('dusk',4.8,(1,.48,.215),.04,.52)]:
 sun.data.energy=power;sun.data.color=tint;sun.data.angle=angle
 sun.rotation_euler=Vector((.9,-.32,-(.24 if mode=='dusk' else 1.44))).to_track_quat('-Z','Y').to_euler()
 value(bg,'Strength',world_strength)
 S.render.filepath=os.path.abspath(out+'_'+mode+'.png')
 bpy.ops.render.render(write_still=True)
