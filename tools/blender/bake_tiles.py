"""Backrooms Iris: bake level tiles out of a .blend into the engine.
    venv/bin/python tools/blender/bake_tiles.py                     # every tiles/*.blend
    venv/bin/python tools/blender/bake_tiles.py tiles/L52_school.blend --no-ao

For each .blend (one per level, named L<level>_<anything>.blend) it writes two generated headers:
  src/core/tiles_l<level>.h        the gameplay tables (walls, lights, floor, furniture) - core, Vita included
  src/client/tile_meshes_l<level>.h the DETAIL geometry, ambient occlusion baked into its vertex colours by Cycles
See tools/blender/tiles/tilekit.py for what the objects in a tile mean. The bake refuses a tile that breaks a rule
(a wall off the grid, furniture too far from its cell, a room you can't walk into) and says which object did it."""
import bpy, sys, os, re, glob, math, hashlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
CELL = 2.5

def furn_kinds():
    src = open(os.path.join(ROOT, "src", "core", "world.h")).read()
    body = src[src.index("enum class FurnKind : uint8_t {") + 31:]
    body = body[:body.index("};")]
    body = re.sub(r"//[^\n]*", "", body)
    names = [w.strip() for w in body.replace("\n", " ").split(",") if w.strip()]
    return {n: i for i, n in enumerate(names)}

class BakeError(Exception): pass

def g(v, ox, oy):
    """blender world -> game tile-local (x east, y up, z south)"""
    return (v.x - ox, v.z, -(v.y - oy))

def bbox(ob, ox, oy):
    from mathutils import Vector
    pts = [g(ob.matrix_world @ Vector(c), ox, oy) for c in ob.bound_box]
    xs, ys, zs = zip(*pts)
    return min(xs), min(zs), max(xs), max(zs), min(ys), max(ys)

def snap5(m): return int(round(m * 20.0)) * 5    # metres -> centimetres on a 5 cm grid

def bake_ao(objs, samples):
    if not objs: return
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = samples; sc.cycles.device = 'CPU'
    if sc.world is None: sc.world = bpy.data.worlds.new("w")
    sc.world.light_settings.distance = 0.7
    sc.render.bake.target = 'VERTEX_COLORS'
    for o in bpy.context.view_layer.objects: o.select_set(False)
    for o in objs:
        me = o.data
        if "AO" not in me.color_attributes: me.color_attributes.new("AO", 'BYTE_COLOR', 'CORNER')
        me.color_attributes.active_color = me.color_attributes["AO"]
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.bake(type='AO')

def flat_faces(o, ox, oy):
    """axis-aligned faces of a mesh in game coordinates: (axis, sign, plane, (a0, b0, a1, b1)) for the z-fight check"""
    out = []
    mw = o.matrix_world
    for poly in o.data.polygons:
        n = (mw.to_3x3() @ poly.normal).normalized()
        gn = (n.x, n.z, -n.y)
        ax = max(range(3), key=lambda k: abs(gn[k]))
        if abs(gn[ax]) < 0.999: continue
        pts = [g(mw @ o.data.vertices[i].co, ox, oy) for i in poly.vertices]
        oth = [k for k in range(3) if k != ax]
        a = [p[oth[0]] for p in pts]; b = [p[oth[1]] for p in pts]
        out.append((ax, 1 if gn[ax] > 0 else -1, sum(p[ax] for p in pts) / len(pts), (min(a), min(b), max(a), max(b))))
    return out

def zfight_check(col, objs, ox, oy):
    """two faces in the same plane, facing the same way and overlapping flicker in the game: refuse them"""
    faces = []
    walls = [f for o in objs if o.name.startswith("WALL") for f in flat_faces(o, ox, oy)]
    def hidden(f): # flat against a wall and facing into it: nobody sees it
        ax, sg, pl, r = f
        ws_ = [wr for wa, ws, wp, wr in walls if wa == ax and ws == -sg and abs(wp - pl) < 0.0015]
        if not ws_: return False
        for i in range(5): # sample the face: every point must be on some wall (a face can span two wall pieces)
            for j in range(5):
                a = r[0] + (r[2] - r[0]) * (0.02 + 0.24 * i); b = r[1] + (r[3] - r[1]) * (0.02 + 0.24 * j)
                if not any(wr[0] - 0.001 <= a <= wr[2] + 0.001 and wr[1] - 0.001 <= b <= wr[3] + 0.001 for wr in ws_): return False
        return True
    for o in objs:
        for f in flat_faces(o, ox, oy):
            if not o.name.startswith("WALL") and hidden(f): continue
            faces.append((o.name, f))
    by = {}; bad = []; seen = set()
    for nm, (ax, sg, pl, r) in faces: by.setdefault((ax, sg, round(pl * 200)), []).append((nm, pl, r))
    for key, lst in by.items():
        cand = lst + by.get((key[0], key[1], key[2] + 1), []) + by.get((key[0], key[1], key[2] - 1), [])
        for i in range(len(lst)):
            n1, p1, r1 = lst[i]
            for n2, p2, r2 in cand:
                if n2 == n1 or abs(p1 - p2) > 0.0015: continue
                if n1.startswith("WALL") and n2.startswith("WALL"): continue
                w = min(r1[2], r2[2]) - max(r1[0], r2[0]); h = min(r1[3], r2[3]) - max(r1[1], r2[1])
                if w > 0.002 and h > 0.002 and (n2, n1) not in seen:
                    seen.add((n1, n2))
                    bad.append("%s and %s share a face on %s = %.3f m (z-fighting)" % (n1, n2, "xyz"[key[0]], p1))
    if bad: raise BakeError(col.name + ":\n  " + "\n  ".join(bad) + "\n  move one of each pair at least 2 mm")

def tile_data(col, kinds):
    obs = list(col.all_objects)
    org = [o for o in obs if o.name.startswith("ORIGIN")]
    if len(org) != 1: raise BakeError("%s: needs exactly one ORIGIN empty" % col.name)
    ox, oy = org[0].location.x, org[0].location.y
    size = float(col.get("size", 15.0)); N = int(round(size / CELL))
    if N < 1 or N > 12: raise BakeError("%s: size must be 1 to 12 cells" % col.name)
    wx = [0] * 13; wz = [0] * 13; light = [0] * 12; floor = [0] * 144; furn = []
    detail = []
    for o in obs:
        nm = o.name.split(".")[0]
        if nm == "ORIGIN": continue
        if nm == "LIGHT":
            x, y, z = g(o.matrix_world.translation, ox, oy)
            u, v = int(math.floor(x / CELL)), int(math.floor(z / CELL))
            if not (0 <= u < N and 0 <= v < N): raise BakeError("%s/%s: light outside the tile" % (col.name, o.name))
            light[v] |= 1 << u
            continue
        if o.type != 'MESH': continue
        x0, z0, x1, z1, y0, y1 = bbox(o, ox, oy)
        if nm == "WALL":
            if x1 - x0 < 0.4:
                i = round((x0 + x1) / 2 / CELL)
                if abs((x0 + x1) / 2 - i * CELL) > 0.05 or not 0 <= i <= N: raise BakeError("%s/%s: wall not on an x grid line" % (col.name, o.name))
                a, b = round(z0 / CELL), round(z1 / CELL)
                for r in range(max(0, a), min(N, b)): wx[i] |= 1 << r
            elif z1 - z0 < 0.4:
                i = round((z0 + z1) / 2 / CELL)
                if abs((z0 + z1) / 2 - i * CELL) > 0.05 or not 0 <= i <= N: raise BakeError("%s/%s: wall not on a z grid line" % (col.name, o.name))
                a, b = round(x0 / CELL), round(x1 / CELL)
                for r in range(max(0, a), min(N, b)): wz[i] |= 1 << r
            else: raise BakeError("%s/%s: a wall must be thin (under 0.4 m) across its grid line" % (col.name, o.name))
        elif nm == "FLOOR":
            m = int(o.get("mat", 0))
            for v in range(max(0, round(z0 / CELL)), min(N, round(z1 / CELL))):
                for u in range(max(0, round(x0 / CELL)), min(N, round(x1 / CELL))): floor[u + v * N] = m
        elif nm.startswith("FURN_") or nm == "COL":
            kind = "Collider" if nm == "COL" else nm[5:]
            if kind not in kinds: raise BakeError("%s/%s: no FurnKind called %s" % (col.name, o.name, kind))
            b = [snap5(x0), snap5(z0), snap5(x1), snap5(z1), snap5(y0), snap5(y1)]
            cu, cv = math.floor((b[0] + b[2]) / 2 / 250.0), math.floor((b[1] + b[3]) / 2 / 250.0)
            if not (0 <= cu < N and 0 <= cv < N): raise BakeError("%s/%s: centre outside the tile" % (col.name, o.name))
            solid = 1 if (nm == "COL" or o.get("solid", True)) else 0
            if solid and (b[0] < (cu - 1) * 250 or b[2] > (cu + 2) * 250 or b[1] < (cv - 1) * 250 or b[3] > (cv + 2) * 250):
                raise BakeError("%s/%s: reaches more than a cell past the cell its centre is in (collision only looks one cell round)" % (col.name, o.name))
            fx, fz = int(o.get("face_x", 0)), int(o.get("face_z", 1))
            furn.append((kinds[kind], solid, fx, fz, *b))
        elif nm == "DETAIL":
            detail.append(o)
        else:
            print("  (ignored %s/%s: unknown name)" % (col.name, o.name))
    # every cell must be reachable from a doorway in the outer wall (furniture aside: the game tests check that)
    seen = set(); todo = []
    for k in range(N):
        if not wx[0] >> k & 1: todo.append((0, k))
        if not wx[N] >> k & 1: todo.append((N - 1, k))
        if not wz[0] >> k & 1: todo.append((k, 0))
        if not wz[N] >> k & 1: todo.append((k, N - 1))
    if not todo: raise BakeError("%s: no doorway in the outer wall" % col.name)
    while todo:
        u, v = todo.pop()
        if (u, v) in seen: continue
        seen.add((u, v))
        if u > 0 and not wx[u] >> v & 1: todo.append((u - 1, v))
        if u < N - 1 and not wx[u + 1] >> v & 1: todo.append((u + 1, v))
        if v > 0 and not wz[v] >> u & 1: todo.append((u, v - 1))
        if v < N - 1 and not wz[v + 1] >> u & 1: todo.append((u, v + 1))
    if len(seen) < N * N:
        miss = sorted(set((u, v) for u in range(N) for v in range(N)) - seen)
        raise BakeError("%s: cells you can't walk to: %s" % (col.name, miss))
    zfight_check(col, detail + [o for o in obs if o.type == 'MESH' and o.name.startswith("WALL")], ox, oy)
    furn.sort()
    return dict(name=col.name, weight=int(col.get("weight", 10)), rot=1 if col.get("rotatable", True) else 0, n=N,
                wx=wx, wz=wz, light=light, floor=floor, furn=furn, detail=detail, ox=ox, oy=oy)

def mesh_data(objs, ox, oy, use_ao):
    dg = bpy.context.evaluated_depsgraph_get()
    verts, tris, index = [], [], {}
    for ob in objs:
        ev = ob.evaluated_get(dg); me = bpy.data.meshes.new_from_object(ev); me.transform(ob.matrix_world)
        me.calc_loop_triangles(); cn = me.corner_normals
        ao = me.color_attributes.get("AO") if use_ao else None
        for t in me.loop_triangles:
            slot = me.polygons[t.polygon_index].material_index
            m = ob.material_slots[slot].material if slot < len(ob.material_slots) else None
            col = tuple(m.diffuse_color[:3]) if m else (.7, .7, .7)
            glow = 1 if (m and m.name.startswith("glow_")) else 0
            ids = []
            for li in t.loops:
                co = me.vertices[me.loops[li].vertex_index].co; n = cn[li].vector
                a = 1.0
                if ao is not None and not glow:
                    d = ao.data[li] if ao.domain == 'CORNER' else ao.data[me.loops[li].vertex_index]
                    a = 0.45 + 0.55 * d.color[0]          # keep it from going black: the engine's light does the rest
                gx, gy, gz = co.x - ox, co.z, -(co.y - oy)
                c = tuple(max(0, min(255, int(round(ch * a * 255)))) for ch in col)
                key = (round(gx * 1000), round(gy * 1000), round(gz * 1000), round(n.x * 127), round(n.z * 127), round(-n.y * 127), c, glow)
                if key not in index:
                    index[key] = len(verts); verts.append(key)
                ids.append(index[key])
            if len(set(ids)) == 3: tris.extend(ids)
        bpy.data.meshes.remove(me)
    if len(verts) >= 65535: raise BakeError("detail mesh over 65535 vertices: split the tile's DETAIL or simplify")
    for v in verts:
        if max(abs(v[0]), abs(v[1]), abs(v[2])) > 32767: raise BakeError("detail geometry more than 32.7 m from the tile origin")
    return verts, tris

def bake_file(path, use_ao, samples):
    m = re.match(r"L(\w+?)_", os.path.basename(path))
    if not m: raise BakeError("%s: name the file L<level>_<anything>.blend" % path)
    lvl = m.group(1).lower()
    bpy.ops.wm.open_mainfile(filepath=path)
    kinds = furn_kinds()
    cols = sorted([c for c in bpy.data.collections if c.name.upper().startswith("L" + lvl.upper() + ".")], key=lambda c: c.name)
    if not cols: raise BakeError("%s: no collections named L%s.<tile>" % (path, lvl))
    tiles, errs = [], []
    for c in cols:
        try: tiles.append(tile_data(c, kinds))
        except BakeError as e: errs.append(str(e))
    if errs: raise BakeError("\n".join(errs))
    if use_ao:
        bake_ao([o for t in tiles for o in t["detail"]], samples)
    pre = "L" + lvl.upper()
    # ---- core: the gameplay tables
    C = ["// GENERATED by tools/blender/bake_tiles.py from tools/blender/tiles/%s. Do not edit by hand." % os.path.basename(path),
         "#pragma once", '#include "tiles.h"', "namespace iris {"]
    h = hashlib.sha1()
    for i, t in enumerate(tiles):
        C.append("static const TileFurn %s_F%d[] = {%s};" % (pre, i, ",".join("{%d,%d,%d,%d,%d,%d,%d,%d,%d,%d}" % f for f in t["furn"]) or "{}"))
    C.append("static const TileDef %s_TILES[] = {" % pre)
    for i, t in enumerate(tiles):
        line = '  {"%s", %d, %d, %d, {%s}, {%s}, {%s}, {%s}, %d, %s_F%d},' % (
            t["name"], t["weight"], t["rot"], t["n"], ",".join(map(str, t["wx"])), ",".join(map(str, t["wz"])),
            ",".join(map(str, t["light"])), ",".join(map(str, t["floor"][:t["n"] * t["n"]])), len(t["furn"]), pre, i)
        C.append(line); h.update(line.encode()); h.update(repr(t["furn"]).encode())
        print("  %-24s weight %3d  %2d furniture  %3d detail objects" % (t["name"], t["weight"], len(t["furn"]), len(t["detail"])))
    C.append("};")
    C.append("static const int %s_TILE_COUNT = %d;" % (pre, len(tiles)))
    C.append("static const uint32_t %s_TILE_HASH = 0x%sU; // changes whenever the tables do (fold into IRIS_PROTOCOL_VERSION when it does)" % (pre, h.hexdigest()[:8]))
    C.append("} // namespace iris")
    core = os.path.join(ROOT, "src", "core", "tiles_l%s.h" % lvl)
    open(core, "w").write("\n".join(C) + "\n")
    # ---- client: the detail meshes (all, then PC-only)
    M = ["// GENERATED by tools/blender/bake_tiles.py from tools/blender/tiles/%s. Do not edit by hand." % os.path.basename(path),
         "#pragma once", '#include "baked_model.h"', "namespace iris {"]
    ents = []
    total = 0
    for i, t in enumerate(tiles):
        for lod in ("all", "pc"):
            objs = [o for o in t["detail"] if (o.get("lod", "") == "pc") == (lod == "pc")]
            v, tr = mesh_data(objs, t["ox"], t["oy"], use_ao)
            nm = "%s_M%d_%s" % (pre, i, lod)
            M.append("static const int16_t %s_P[] = {%s};" % (nm, ",".join("%d,%d,%d" % a[:3] for a in v) or "0"))
            M.append("static const int8_t %s_N[] = {%s};" % (nm, ",".join("%d,%d,%d" % a[3:6] for a in v) or "0"))
            M.append("static const uint8_t %s_C[] = {%s};" % (nm, ",".join("%d,%d,%d,%d" % (*a[6], a[7] * 255) for a in v) or "0"))
            M.append("static const uint16_t %s_I[] = {%s};" % (nm, ",".join(map(str, tr)) or "0"))
            ents.append('  {"%s.%s", %d, %d, 1, 1, 1, %s_P, %s_N, %s_C, %s_I},' % (t["name"], lod, len(v), len(tr) // 3, nm, nm, nm, nm))
            total += len(v)
            print("  %-24s %-3s %5d verts %5d tris" % (t["name"], lod, len(v), len(tr) // 3))
    M.append("static const BakedModel %s_TILE_MESHES[] = { // [tile * 2 + 0] everywhere, [tile * 2 + 1] PC only" % pre)
    M += ents
    M.append("};")
    M.append("} // namespace iris")
    cli = os.path.join(ROOT, "src", "client", "tile_meshes_l%s.h" % lvl)
    open(cli, "w").write("\n".join(M) + "\n")
    print("wrote %s (%d KB) and %s (%d KB)" % (core, os.path.getsize(core) // 1024, cli, os.path.getsize(cli) // 1024))

def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    use_ao = "--no-ao" not in sys.argv
    files = args or sorted(glob.glob(os.path.join(HERE, "tiles", "L*_*.blend")))
    try:
        for f in files: bake_file(os.path.abspath(f), use_ao, 48)
    except BakeError as e:
        print("bake_tiles: " + str(e)); sys.exit(1)

main()
