"""Backrooms Iris: helpers for authoring level tiles in Blender (run under bpy).

A tile is one Blender collection. Everything is written in the game's own tile-local units: metres, x east, z south,
y up, origin at the tile's north-west corner (in Blender that is x east, -y south, z up, so the top view reads like a
map with north at the top). What each object is comes from its name:

  WALL        a thin box on a 2.5 m grid line: the engine draws a real wall there (with the level's wallpaper)
  FURN_<Kind> a box: a furniture piece of that FurnKind (see src/core/world.h). Props: solid (bool), face_x/face_z
  COL         a box that blocks you but draws nothing (stands in for detail that should be solid)
  LIGHT       an empty: a ceiling light in the cell it sits in
  FLOOR       a flat box over whole cells. Prop: mat (0 classroom, 1 hall tiles, 2 canteen)
  DETAIL      any mesh: drawn as modelled, with its material colours. Walk-through: add a COL if it should block.
              Prop lod="pc" leaves it out on the Vita.
  ORIGIN      an empty at the tile's north-west corner (every tile needs exactly one)

Collection props: weight (how often the seed picks it), rotatable (the seed may turn it 90/180/270 degrees)."""
import bpy, sys, os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import lib

CELL = 2.5
_col = None
_ox = 0.0

def new_file():
    lib.reset(); lib._mats.clear()

def tile(name, index, weight, rotatable=True, size=15.0):
    """start a tile: its own collection, laid out side by side along Blender's x so you can see them all"""
    global _col, _ox
    _col = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(_col)
    _col["weight"] = weight; _col["rotatable"] = rotatable; _col["size"] = size
    _ox = index * (size + 6.0)
    e = bpy.data.objects.new("ORIGIN", None); e.location = (_ox, 0, 0); e.empty_display_size = 1.0
    _col.objects.link(e)
    return _col

def _adopt(o, name):
    for c in o.users_collection: c.objects.unlink(o)
    _col.objects.link(o); o.name = name
    return o

def _bl(x, z, y): return (_ox + x, -z, y)

def _box(x0, z0, x1, z1, y0, y1, m, name, bevel=0.0):
    o = lib.box(_bl((x0 + x1) / 2, (z0 + z1) / 2, (y0 + y1) / 2), (x1 - x0, z1 - z0, y1 - y0), m, bevel)
    return _adopt(o, name)

_wallm = None
WALL_H = [3.0]
def wall_height(h):
    """how tall walls are drawn in Blender (the game always runs them to its own ceiling)"""
    WALL_H[0] = h

def wall(x0, z0, x1, z1, h=None):
    """a wall along a grid line from (x0, z0) to (x1, z1) (one of x or z the same at both ends)"""
    h = h or WALL_H[0]
    m = lib.mat("wallproxy", (.85, .82, .7))
    t = 0.08
    if abs(x0 - x1) < 1e-6: return _box(x0 - t, min(z0, z1), x0 + t, max(z0, z1), 0, h, m, "WALL")
    return _box(min(x0, x1), z0 - t, max(x0, x1), z0 + t, 0, h, m, "WALL")

def walls_with_doors(line, at, cells, doors, rail=None):
    """one whole edge of a room: line 'x' (a wall at x=at running south) or 'z' (at z=at running east) over `cells`
    cells, leaving a doorway in each cell index listed in `doors`. `rail`: a material for a chair rail on the given side
    (+1 / -1 offset direction), as (mat, side)."""
    k = 0
    while k < cells:
        if k in doors: k += 1; continue
        j = k
        while j < cells and j not in doors: j += 1
        if line == 'x': wall(at, k * CELL, at, j * CELL)
        else: wall(k * CELL, at, j * CELL, at)
        if rail:
            m, side = rail
            a, b = k * CELL, j * CELL
            o = 0.08 * side
            # (rails along z sit 2 mm higher so the two rails crossing in a corner don't share faces)
            if line == 'x': detail(at + o, a, at + o + 0.03 * side, b, 0.86, 0.93, m)
            else: detail(a, at + o, b, at + o + 0.03 * side, 0.862, 0.932, m)
        k = j

def furn(kind, x0, z0, x1, z1, y0, y1, face=(0, 1), solid=True):
    o = _box(x0, z0, x1, z1, y0, y1, lib.mat("furnproxy_" + kind, (.55, .45, .35)), "FURN_" + kind)
    o["solid"] = solid; o["face_x"] = face[0]; o["face_z"] = face[1]
    o.display_type = 'WIRE'
    return o

def col(x0, z0, x1, z1, y0, y1):
    o = _box(x0, z0, x1, z1, y0, y1, lib.mat("colproxy", (1, 0, 1)), "COL")
    o.display_type = 'WIRE'
    return o

def light(u, v):
    e = bpy.data.objects.new("LIGHT", None); e.location = _bl((u + 0.5) * CELL, (v + 0.5) * CELL, 2.9)
    e.empty_display_type = 'SINGLE_ARROW'; _col.objects.link(e)
    return e

def floor(mat, u0, v0, u1, v1):
    o = _box(u0 * CELL, v0 * CELL, (u1 + 1) * CELL, (v1 + 1) * CELL, -0.02, 0.0, lib.mat("floor%d" % mat, (.3 + .2 * mat, .3, .3)), "FLOOR")
    o["mat"] = mat
    return o

def detail(x0, z0, x1, z1, y0, y1, m, pc_only=False, bevel=0.0):
    """a box of render-only geometry, in game coordinates"""
    o = _box(min(x0, x1), min(z0, z1), max(x0, x1), max(z0, z1), min(y0, y1), max(y0, y1), m, "DETAIL", bevel)
    if pc_only: o["lod"] = "pc"
    return o

def dcyl(x, z, y0, y1, r, m, verts=10, pc_only=False, r2=None):
    o = lib.cyl(_bl(x, z, (y0 + y1) / 2), r, y1 - y0, m, 'z', verts, 0, r2)
    o = _adopt(o, "DETAIL")
    if pc_only: o["lod"] = "pc"
    return o

def dball(x, z, y, r, m, seg=10, pc_only=True):
    o = _adopt(lib.ball(_bl(x, z, y), r, m, seg=seg), "DETAIL")
    if pc_only: o["lod"] = "pc"
    return o

def dtube(a, b, r, m, verts=6, pc_only=True):
    o = _adopt(lib.tube(_bl(*a), _bl(*b), r, m, verts), "DETAIL")
    if pc_only: o["lod"] = "pc"
    return o

def save(path):
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(path))
