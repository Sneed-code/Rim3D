# Independent inspection rig. The original camera, shadows and practical sources are retained.
for mode,power,tint,angle,sky_color,strength,alt in [
 ('day',5,(1,.92,.76),.018,(.61,.77,1.05),.77,2.5),
 ('soft',.56,(.9,.95,1),.9,(.72,.78,.88),1.16,1.5),
 ('dusk',4.8,(1,.48,.215),.04,(.2,.33,.65),.29,.24)]:
 sun.data.energy=power;sun.data.color=tint;sun.data.angle=angle
 sun.rotation_euler=Vector((.9,-.32,-alt)).to_track_quat('-Z','Y').to_euler()
 value(bg,'Strength',strength)
 if bg.inputs[0].links:
  for lk in list(bg.inputs[0].links):bg.id_data.links.remove(lk)
 value(bg,'Color',(*sky_color,1))
 value(mix,7,(*sky_color,1))
 for slot in walls:
  shader=mats[slot].node_tree.nodes.get('Principled BSDF')
  value(shader.inputs['Emission Strength'].links[0].from_node,1,.75 if mode=='dusk' else .025)
 S.render.filepath=os.path.abspath(out+'_'+mode+'.png')
 bpy.ops.render.render(write_still=True)
