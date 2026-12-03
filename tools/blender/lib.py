"""Backrooms Iris: small modelling helpers for the Blender asset scripts (run under bpy).
Axes while authoring: +x is the front of the prop, y runs across it, z is up, the origin is the middle of the
footprint on the floor. Colours are written as display (sRGB) values, exactly what ends up on screen."""
import bpy, math
from mathutils import Vector

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)

_mats = {}
def mat(name, rgb, glow=False):
    """glow materials (screens, neon, lamps) are exported as unlit"""
    key = (name, glow)
    if key not in _mats or _mats[key].name not in bpy.data.materials:
        m = bpy.data.materials.new(("glow_" if glow else "") + name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*rgb, 1)
        b.inputs["Roughness"].default_value = 0.6
        m.diffuse_color = (*rgb, 1)
        _mats[key] = m
    return _mats[key]

def _fin(o, m, bevel=0.0, smooth=False, seg=2):
    o.data.materials.append(m)
    if bevel:
        md = o.modifiers.new("b", "BEVEL"); md.width = bevel; md.segments = seg; md.limit_method = 'ANGLE'
    if smooth:
        for p in o.data.polygons: p.use_smooth = True
    return o

def box(loc, size, m, bevel=0.02, seg=1):
    bpy.ops.mesh.primitive_cube_add(location=loc); o = bpy.context.object
    o.scale = (size[0] / 2, size[1] / 2, size[2] / 2); bpy.ops.object.transform_apply(scale=True)
    return _fin(o, m, bevel, False, seg)

def cyl(loc, r, depth, m, axis='z', verts=14, bevel=0.0, r2=None):
    rot = {'z': (0, 0, 0), 'x': (0, math.radians(90), 0), 'y': (math.radians(90), 0, 0)}[axis]
    if r2 is None:
        bpy.ops.mesh.primitive_cylinder_add(location=loc, radius=r, depth=depth, vertices=verts, rotation=rot)
    else:
        bpy.ops.mesh.primitive_cone_add(location=loc, radius1=r, radius2=r2, depth=depth, vertices=verts, rotation=rot)
    return _fin(bpy.context.object, m, bevel, True)

def tube(a, b, r, m, verts=8):
    a, b = Vector(a), Vector(b)
    bpy.ops.mesh.primitive_cylinder_add(location=(a + b) / 2, radius=r, depth=(b - a).length, vertices=verts)
    o = bpy.context.object
    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = (b - a).to_track_quat('Z', 'Y')
    return _fin(o, m, 0, True)

def ball(loc, r, m, scale=(1, 1, 1), seg=12):
    bpy.ops.mesh.primitive_uv_sphere_add(location=loc, radius=r, segments=seg, ring_count=max(4, seg // 2))
    o = bpy.context.object; o.scale = scale; bpy.ops.object.transform_apply(scale=True)
    return _fin(o, m, 0, True)

def strip(o, up=True, ends=None):
    """1.8: delete faces nobody sees: tops of pieces fixed to a ceiling, and the end caps (ends='x' or 'y') of
    pieces that butt into their neighbour. Keeps kit pieces cheap on the Vita."""
    import bmesh
    me = o.data; bm = bmesh.new(); bm.from_mesh(me)
    kill = []
    for f in bm.faces:
        n = f.normal
        if up and n.z > 0.9: kill.append(f)
        elif ends == 'x' and abs(n.x) > 0.9: kill.append(f)
        elif ends == 'y' and abs(n.y) > 0.9: kill.append(f)
    bmesh.ops.delete(bm, geom=kill, context='FACES')
    bm.to_mesh(me); bm.free()
    return o
