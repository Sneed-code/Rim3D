"""blender -b --python tools/terrain_preview/preview.py -- /opt/tr/out /opt/rockkit"""
import argparse
import json
import math
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import bpy
import mathutils
import numpy as np
from mathutils import Vector
from PIL import Image, ImageDraw, ImageFont

VIEWS = {
    'fall': [((876, 242, 77), (933, 225, 36), 27),
             ((871, 249, 30), (931, 225, 35), 27),
             ((921, 232, 17), (931, 224, 18), 26)],
    'hill': [((716, 770, 84), (762, 824, 28), 37),
             ((727, 788, 37), (754, 815, 29), 43),
             ((746, 812, 29.5), (753, 816, 30), 30)]
}


def export_regions(simrun, folder):
    """Build the reference with the same biome and seed, using the original Map path."""
    data = Path(__file__).resolve().parents[2] / 'data'
    folder.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        baseline = Path(tmp)
        shutil.copytree(data / 'defs', baseline / 'defs', ignore=shutil.ignore_patterns('TerrainRules.json'))
        shutil.copy(data / 'tuning.json', baseline)
        for site, seed, box in [('hill', '42', '675,745,160,160'), ('fall', '7', '848,146,168,160')]:
            for mode, source in [('before', baseline), ('after', data)]:
                subprocess.run([str(simrun.resolve()), '--data', str(source), '--seed', seed, '--size', '1024',
                                '--days', '0', '--region', box, '--dress-json', str(folder / f'{site}_{mode}.json')],
                               check=True)


def props_library(folder, models):
    """Photo-scan props (Poly Haven GLB/glTF, e.g. from tools/polyhaven_models.py): each file's meshes, base-centred
    like tools/codex_prep.py makes them, by file name (one mesh, or all joined) and by each mesh object's own name."""
    files = sorted(folder.glob('*/*.glb')) + sorted(p for p in folder.glob('**/*.gltf') if not (p.parent.parent / (p.parent.parent.name + '.glb')).exists())
    for path in files:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(path), import_pack_images=False)
        objs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
        for obj in objs:
            obj.data.transform(obj.matrix_world)
            obj.matrix_world = mathutils.Matrix.Identity(4)
        def centred(datas, name):
            pts = [v.co for d in datas for v in d.vertices]
            lo = [min(p[i] for p in pts) for i in range(3)]
            hi = [max(p[i] for p in pts) for i in range(3)]
            for d in datas:
                d.transform(mathutils.Matrix.Translation((-(lo[0]+hi[0])/2, -(lo[1]+hi[1])/2, -lo[2])))
                d.use_fake_user = True
        if len(objs) > 1 or objs and objs[0].name != path.stem:
            for obj in objs:
                data = obj.data.copy()
                centred([data], obj.name)
                models[obj.name] = data
        if objs:
            joined = objs[0]
            if len(objs) > 1:
                bpy.ops.object.select_all(action='DESELECT')
                for obj in objs:
                    obj.select_set(True)
                bpy.context.view_layer.objects.active = joined
                bpy.ops.object.join()
            stem = path.stem[:-3] if path.stem.endswith('_2k') else path.stem
            centred([joined.data], stem)
            models[stem] = joined.data
        for obj in [o for o in bpy.data.objects if o not in before]:
            bpy.data.objects.remove(obj, do_unlink=True)
    for image in bpy.data.images:
        if image.size[0] > 1024:
            image.scale(1024, 1024)


def library(folder, props=None):
    models = {}
    for file in ['Cliff_Kit', 'Cliff_Edges', 'Waterfall_Rocks']:
        bpy.ops.import_scene.gltf(filepath=str(folder / (file + '.glb')), import_pack_images=False)
        for obj in list(bpy.context.selected_objects):
            if obj.type == 'MESH':
                models[obj.name] = obj.data
                obj.data.use_fake_user = True
            bpy.data.objects.remove(obj, do_unlink=True)
        # Only the preview needs lower resolution. Keep linked meshes and all kit UVs.
        for image in bpy.data.images:
            if image.size[0] > 1024:
                image.scale(1024, 1024)
    if props:
        props_library(props, models)
    for mat in bpy.data.materials:
        if not mat.node_tree:
            continue
        nodes, links = mat.node_tree.nodes, mat.node_tree.links
        for node in list(nodes):
            if node.type != 'BSDF_PRINCIPLED' or not node.inputs[0].is_linked:
                continue
            mix = nodes.new('ShaderNodeMixRGB')
            mix.blend_type = 'MULTIPLY'
            mix.inputs[0].default_value = 1
            links.new(node.inputs[0].links[0].from_socket, mix.inputs[1])
            links.new(nodes.new('ShaderNodeObjectInfo').outputs['Color'], mix.inputs[2])
            links.new(mix.outputs[0], node.inputs[0])
    return models


def material(name, color, roughness=.85):
    mat = bpy.data.materials.new(name)
    nodes = mat.node_tree.nodes
    shader = nodes['Principled BSDF']
    shader.inputs['Roughness'].default_value = roughness
    if color:
        shader.inputs['Base Color'].default_value = (*color, 1)
        return mat
    vertex = nodes.new('ShaderNodeVertexColor')
    vertex.layer_name = 'cover'
    noise = nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 2.7
    noise.inputs['Detail'].default_value = 5
    mix = nodes.new('ShaderNodeMixRGB')
    mix.blend_type = 'MULTIPLY'
    mix.inputs[0].default_value = .55
    links = mat.node_tree.links
    links.new(nodes.new('ShaderNodeTexCoord').outputs['Object'], noise.inputs['Vector'])
    links.new(vertex.outputs[0], mix.inputs[1])
    links.new(noise.outputs[0], mix.inputs[2])
    links.new(mix.outputs[0], shader.inputs['Base Color'])
    return mat


def mesh(name, verts, faces, mat, colors=None):
    data = bpy.data.meshes.new(name)
    data.from_pydata(verts, [], faces)
    data.materials.append(mat)
    if colors is not None:
        attr = data.color_attributes.new('cover', 'FLOAT_COLOR', 'POINT')
        attr.data.foreach_set('color', np.array(colors, dtype=np.float32).ravel())
    for poly in data.polygons:
        poly.use_smooth = name in ('Ground', 'Summit')
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    return obj


def palette(v, dressed, rock):
    if not dressed:
        return (.24, .225, .196, 1) if rock else (.15, .245, .073, 1)
    bare, scree, moss, fern, grass, wet = v[3:] / 255
    rgb = np.array([.15, .22, .064]) + np.array([.035, .11, .015])*grass
    for value, color in [(bare, [.245, .236, .223]), (scree, [.34, .261, .155]),
                         (moss, [.055, .126, .032]), (fern, [.021, .105, .044])]:
        rgb = rgb*(1-value) + np.array(color)*value
    return (*(rgb*(1-.78*wet)), 1)


def landscape(d, models):
    w, h, ox, oy = (d[k] for k in ['w', 'h', 'x', 'y'])
    a = np.array(d['cells']).reshape(h, w, 9)
    dressed = bool(d['pieces'])
    ground = material('Soil', None)
    stone = material('Rock', None)
    pool = material('River', (.037, .21, .22), .23)
    water = material('Foam', (.61, .83, .87), .32)
    verts, faces, colors = [], [], []
    tops, caps, tint = [], [], []
    summit = {}
    walls, sides, shades = [], [], []
    wet, surface = [], []
    for y in range(h):
        for x in range(w):
            v = a[y, x]
            verts.append((ox+x, oy+y, v[0]))
            colors.append(palette(v, dressed, False))
            i = y*w+x
            if y+1 < h and x+1 < w:
                faces.append((i, i+1, i+w+1, i+w))
            if v[2] in (0, 7):
                i = len(wet)
                wet.extend([(ox+x+u, oy+y+b, d['table']) for u,b in [(0,0),(1,0),(1,1),(0,1)]])
                surface.append(tuple(range(i, i+4)))
            if v[2] != 3:
                continue
            corners = []
            for u, b in [(0,0),(1,0),(1,1),(0,1)]:
                px, py = x+u, y+b
                if (px, py) in summit:
                    corners.append(summit[px, py])
                    continue
                cells = a[max(0,py-1):py+1, max(0,px-1):px+1]
                solid = cells[:,:,2] == 3
                # Keep the backing wall behind the kit's relief. Shared corners follow
                # the mean rock top, as in TerrainSubsystem.
                # A convex stair extends half a cell beyond the local
                # diagonal. Recess its tip further than the inside crease.
                shift = 0
                if dressed and not solid.all():
                    shift = {1: .91, 2: .66, 3: .41}.get(int(solid.sum()), 0)
                du = int(solid[:, -1].sum()) - int(solid[:, 0].sum())
                dv = int(solid[-1].sum()) - int(solid[0].sum())
                z = cells[:,:,1][solid].mean()
                summit[px, py] = len(tops)
                corners.append(len(tops))
                tint.append(palette(cells[solid].mean(axis=0), dressed, True))
                tops.append((ox+px+np.sign(du)*shift, oy+py+np.sign(dv)*shift, z))
            caps.append(tuple(corners))
            for k, (dx, dy) in enumerate([(0,-1),(1,0),(0,1),(-1,0)]):
                if 0 <= x+dx < w and 0 <= y+dy < h and a[y+dy,x+dx,2] == 3:
                    continue
                a0, a1 = corners[k], corners[(k+1) % 4]
                p, q = tops[a0], tops[a1]
                z = v[0]-2
                sides.append(tuple(range(len(walls), len(walls)+4)))
                walls.extend([(*p[:2], z), (*q[:2], z), q, p])
                shades.extend([tint[a0], tint[a1], tint[a1], tint[a0]])
    mesh('Ground', verts, faces, ground, colors)
    mesh('Summit', tops, caps, stone, tint)
    mesh('Backing', walls, sides, stone, shades)
    if wet:
        mesh('Water', wet, surface, pool)
    for x,y,dx,dy,high,low,width in d['falls']:
        if not (ox <= x < ox+w and oy <= y < oy+h):
            continue
        points, quads = [], []
        for i in range(41):
            t = i / 40
            for j in range(17):
                offset = (j/16-.5)*width*(1+.35*t)
                f = 1.3*t*math.sqrt(2*(high-low)/9.81)+.09*math.sin(j*7+i*.34)
                points.append((x+dx*f-dy*offset, y+dy*f+dx*offset, high-t*t*(high-low)))
                n = len(points)-1
                if i and j:
                    quads.append((n-18,n-17,n,n-1))
        mesh('Spill', points, quads, water)
    for k,flags,moss,wetness,weather,basalt,x,y,z,yaw,sx,sy,sz,lean in d['pieces']:
        name = d['names'][k]
        if name not in models:
            # A prop with no mesh here (photo-scan props import only on the PC): a stand-in, a kit boulder for stones
            # and logs, a green ball for plants, so seating and spread can still be judged.
            plant = any(w in name.lower() for w in ('moss', 'fern', 'plant', 'cover', 'grass', 'bush'))
            if plant:
                if 'StandInPlant' not in models:
                    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.3)
                    ball = bpy.context.object
                    ball.data.materials.append(bpy.data.materials.new('StandInGreen'))
                    ball.data.materials[0].diffuse_color = (0.1, 0.3, 0.05, 1)
                    models['StandInPlant'] = ball.data
                    bpy.data.objects.remove(ball)
                stand = models['StandInPlant']
            else:
                stand = models['Rock_Boulder_M']
            models[name] = stand
        obj = bpy.data.objects.new(name, models[name])
        bpy.context.collection.objects.link(obj)
        obj.location = x,y,z
        value = 1.12 - (.38*basalt+.26*wetness-.08*weather)/255
        obj.color = (value*(1-.38*moss/255), value, value*(1-.49*moss/255), 1)
        obj.rotation_euler.z = math.radians(yaw)
        obj.rotation_euler.x = math.radians(lean)
        obj.scale = (-sx if flags & 1 else sx, sy, sz)


def render(folder, models, site, mode, views):
    for obj in list(bpy.context.scene.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = 64
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = .085
    scene.cycles.adaptive_min_samples = 4
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 2
    scene.render.threads_mode = 'FIXED'
    scene.render.threads = 4
    scene.render.resolution_x, scene.render.resolution_y = 1024, 576
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.world = bpy.data.worlds.new('Sky')
    scene.world.node_tree.nodes['Background'].inputs[0].default_value = (.51, .72, 1.0, 1)
    # Extend the plain beyond the export so the camera sees a horizon.
    bpy.ops.mesh.primitive_plane_add(size=3200, location=(800, 500, 11))
    bpy.context.object.data.materials.append(material('Far ground', (.12, .205, .066)))
    bpy.ops.object.light_add(type='SUN')
    sun = bpy.context.object
    sun.rotation_euler = Vector((.7, -.45, -1)).to_track_quat('-Z','Y').to_euler()
    sun.data.energy = 3.6
    sun.data.angle = .13
    bpy.ops.object.camera_add()
    cam = scene.camera = bpy.context.object
    landscape(json.loads((folder / f'{site}_{mode}.json').read_text()), models)
    for i in views:
        pos, target, lens = VIEWS[site][i]
        cam.location = pos
        cam.rotation_euler = (Vector(target)-Vector(pos)).to_track_quat('-Z','Y').to_euler()
        cam.data.lens = lens
        scene.render.filepath = str(folder / f'{site}_{mode}_{i}.png')
        bpy.ops.render.render(write_still=True)


def sheet(folder):
    out = Image.new('RGB', (2072, 6*628+78), '#101a1b')
    draw = ImageDraw.Draw(out)
    font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 26)
    for col, mode in enumerate(['before', 'after']):
        x = 8 + col*1032
        draw.text((x+12, 20), ['BEFORE   /   Original terrain', 'AFTER   /   Erosion, rock kit and cover'][col],
                  fill=['#ebeee7','#addeb8'][col], font=font)
        for row, site in enumerate(VIEWS):
            for i, view in enumerate(['Overview', 'Three-quarter', 'Cliff foot']):
                y = 72+(row*3+i)*628
                title = ['Waterfall   /   Seed 7', 'Hill crag   /   Seed 42'][row]
                draw.text((x+12,y+5), title+'    ·    '+view, font=font, fill='#bdd0cd')
                out.paste(Image.open(folder / f'{site}_{mode}_{i}.png'), (x,y+44))
    out.save(folder / 'preview_sheet.jpg', quality=94)


if __name__ == '__main__':
    args = argparse.ArgumentParser()
    args.add_argument('folder', type=Path)
    args.add_argument('kit', type=Path)
    args.add_argument('--props', type=Path, help='folder of photo-scan prop GLBs (<Name>/<Name>.glb)')
    args.add_argument('--simrun', type=Path, help='export the four regions first')
    args.add_argument('--sites', nargs='+', default=list(VIEWS))
    args.add_argument('--views', type=int, nargs='+', default=[0,1,2])
    args.add_argument('--modes', nargs='+', default=['before','after'])
    opt = args.parse_args(sys.argv[sys.argv.index('--')+1:])
    if opt.simrun:
        export_regions(opt.simrun, opt.folder)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    assets = {}
    for mode in opt.modes:
        if mode == 'after':
            assets = library(opt.kit, opt.props)
        for site in opt.sites:
            render(opt.folder, assets, site, mode, opt.views)
    sheet(opt.folder)
