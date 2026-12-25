# 在 Blender 裡做：會動的父子物件、有骨架的彎管（有貼圖）、動好的攝影機 → 匯出 GLB
import bpy, sys, math
out = sys.argv[sys.argv.index('--') + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; sc.render.fps = 24; sc.frame_start = 0; sc.frame_end = 96
def mat(n, c, metal=0, rough=.5):
    m = bpy.data.materials.new(n); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (*c, 1); b.inputs['Metallic'].default_value = metal; b.inputs['Roughness'].default_value = rough; return m
def key(o, f, **k):
    for a, v in k.items(): setattr(o, a, v); o.keyframe_insert(a, frame=f)
bpy.ops.mesh.primitive_cube_add(size=1); box = bpy.context.object; box.name = '箱子'; box.data.materials.append(mat('wood', (.5, .3, .1)))
key(box, 0, location=(-2, 0, .5), rotation_euler=(0, 0, 0)); key(box, 96, location=(-2, -2, .5), rotation_euler=(0, 0, math.pi / 2))
bpy.ops.mesh.primitive_uv_sphere_add(radius=.3); ball = bpy.context.object; ball.name = '紅球'; ball.data.materials.append(mat('紅漆', (.7, .02, .02), 0, .2)); ball.parent = box
key(ball, 0, location=(0, 0, .8)); key(ball, 48, location=(0, 0, 1.6)); key(ball, 96, location=(0, 0, .8))
# 彎管：兩節骨頭
bpy.ops.object.armature_add(); arm = bpy.context.object; arm.name = '骨架'; bpy.ops.object.mode_set(mode='EDIT'); eb = arm.data.edit_bones; a = eb[0]; a.name = 'A'; a.head = (0, 0, 0); a.tail = (0, 0, 1); b = eb.new('B'); b.head = (0, 0, 1); b.tail = (0, 0, 2); b.parent = a; b.use_connect = True; bpy.ops.object.mode_set(mode='OBJECT')
import bmesh
me = bpy.data.meshes.new('管'); bm = bmesh.new(); uv = bm.loops.layers.uv.new('UVMap'); N, H = 24, 24; g = [[bm.verts.new((.25 * math.cos(2 * math.pi * i / N), .25 * math.sin(2 * math.pi * i / N), 2 * k / H)) for i in range(N)] for k in range(H + 1)]
for k in range(H):
    for i in range(N):
        f = bm.faces.new((g[k][i], g[k][(i + 1) % N], g[k + 1][(i + 1) % N], g[k + 1][i])); f.smooth = True
        for l, (u, v) in zip(f.loops, ((i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1))): l[uv].uv = (u / N, v / H)
bm.to_mesh(me); tube = bpy.data.objects.new('管', me); sc.collection.objects.link(tube)
img = bpy.data.images.new('格子', 64, 64); px = []
for y in range(64):
    for x in range(64): c = (.9, .75, .1) if (x // 8 + y // 8) % 2 else (.05, .2, .6); px += [*c, 1]
img.pixels = px; img.pack(); m = mat('格子布', (1, 1, 1), 0, .7); t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = img; m.node_tree.links.new(t.outputs[0], m.node_tree.nodes['Principled BSDF'].inputs['Base Color']); me.materials.append(m)
for n in 'AB': tube.vertex_groups.new(name=n)
for v in me.vertices: w = min(1, max(0, (v.co.z - .8) / .4)); tube.vertex_groups['A'].add([v.index], 1 - w, 'REPLACE'); tube.vertex_groups['B'].add([v.index], w, 'REPLACE')
tube.parent = arm; tube.modifiers.new('骨架', 'ARMATURE').object = arm; pb = arm.pose.bones['B']; pb.rotation_mode = 'XYZ'
for f, r in ((0, 0), (48, 80), (96, 0)): pb.rotation_euler = (0, 0, math.radians(r)) if False else (math.radians(r), 0, 0); pb.keyframe_insert('rotation_euler', frame=f)
cam = bpy.data.objects.new('主鏡', bpy.data.cameras.new('主鏡')); sc.collection.objects.link(cam); cam.data.angle_y if False else None; cam.data.lens = 35
e = bpy.data.objects.new('看', None); sc.collection.objects.link(e); e.location = (-.8, 0, 1); c = cam.constraints.new('TRACK_TO'); c.target = e; c.track_axis = 'TRACK_NEGATIVE_Z'; c.up_axis = 'UP_Y'
key(cam, 0, location=(-4, -7, 2)); key(cam, 96, location=(3, -7, 2.5)); sc.camera = cam
bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', export_cameras=True, export_animations=True, export_force_sampling=True)
sc.render.engine = 'CYCLES'; sc.cycles.samples = 24; sc.cycles.use_denoising = False; sc.render.threads_mode = 'FIXED'; sc.render.threads = 6; sc.render.resolution_x, sc.render.resolution_y = 640, 360
w = bpy.data.worlds.new('w'); w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.5, .65, .9, 1); sc.world = w; s = bpy.data.objects.new('日', bpy.data.lights.new('日', 'SUN')); s.data.energy = 3; s.rotation_euler = (.7, .3, .4); sc.collection.objects.link(s)
for f in (0, 48, 84): sc.frame_set(f); sc.render.filepath = out + f'.{f:02d}.png'; bpy.ops.render.render(write_still=True)
print('@ 完成', len(bpy.data.actions), '段動作')
