"""Backrooms Iris: the first draft of Level 290's rooms, written as a script so it can be rebuilt.
    python tools/blender/tiles/author_l290.py       # writes tools/blender/tiles/L290_multiplex.blend

From then on the .blend is the source: open it in Blender, move things, add tiles, save, and run bake_tiles.py.
Running this script again OVERWRITES the .blend with this draft.

Each tile is the 8 x 8 cell (20 m) room inside one 10 x 10 multiplex block. The 2-cell corridors round it stay in
code (red carpet, poster frames, sconces), so every side of a room opens onto a corridor and the seed can turn it.
Floor mats: 0 corridor carpet, 1 auditorium carpet, 2 lobby tiles."""
import os, sys, math
sys.path.insert(0, os.path.dirname(__file__))
from tilekit import *
import lib

C = CELL
S = 20.0          # room size
T = 0.08          # half a wall
H = 4.4           # the level's ceiling
new_file()

BLACK = lib.mat("black", (.05, .05, .06)); VELVET = lib.mat("velvet", (.42, .05, .07)); GOLD = lib.mat("gold", (.72, .55, .22))
PANEL = lib.mat("acoustic", (.2, .12, .13)); WOOD = lib.mat("wood", (.38, .22, .12)); STEEL = lib.mat("steel", (.55, .57, .6))
WHITE = lib.mat("white", (.88, .87, .83)); PORC = lib.mat("porcelain", (.9, .9, .88)); TILEW = lib.mat("tile", (.7, .72, .7))
STALL = lib.mat("stall", (.35, .2, .22)); CREAM = lib.mat("cream", (.86, .8, .66)); BRASS = lib.mat("brass", (.8, .62, .2))
STEP = lib.mat("steplight", (1.0, .78, .4), glow=True); EXITG = lib.mat("exitsign", (.2, 1.0, .35), glow=True)
PROJ = lib.mat("projector", (.95, .95, .85), glow=True); MENU = lib.mat("menuboard", (1.0, .85, .55), glow=True)
NEONP = lib.mat("neonpink", (1.0, .3, .7), glow=True); NEONB = lib.mat("neonblue", (.3, .7, 1.0), glow=True)
POSTER = [lib.mat("poster%d" % k, c) for k, c in enumerate(((.75, .15, .12), (.15, .35, .7), (.95, .7, .1), (.2, .55, .3), (.5, .2, .55)))]

wall_height(H)

def walls(line, at, doors):
    walls_with_doors(line, at, 8, doors)

def room(doors_w=(), doors_n=(), doors_e=(), doors_s=()):
    walls('x', 0.0, doors_w); walls('x', S, doors_e); walls('z', 0.0, doors_n); walls('z', S, doors_s)

def exit_sign(side, k):
    """a lit EXIT box over a doorway, on the room side"""
    a, b = k * C + 0.9, k * C + 1.6
    if side == "W": detail(T + 0.003, a, T + 0.12, b, 2.45, 2.7, EXITG)
    elif side == "E": detail(S - T - 0.12, a, S - T - 0.003, b, 2.45, 2.7, EXITG)
    elif side == "N": detail(a, T + 0.003, b, T + 0.12, 2.45, 2.7, EXITG)
    else: detail(a, S - T - 0.12, b, S - T - 0.003, 2.45, 2.7, EXITG)

def sconces_z(z, s, xs):
    """little brass up-lights on a wall along x (s: +1 the north wall, -1 the south wall)"""
    for x in xs:
        z0, z1 = (z + s * T, z + s * (T + 0.14)) if s > 0 else (z + s * (T + 0.14), z + s * T)
        detail(x - 0.15, z0, x + 0.15, z1, 2.6, 2.75, BRASS, pc_only=True)
        detail(x - 0.1, min(z0, z1) + (0.02 if s < 0 else 0.0), x + 0.1, max(z0, z1) - (0.02 if s > 0 else 0.0), 2.75, 2.78, STEP, pc_only=True)

def panels_z(z, s, x0, x1):
    """fabric acoustic panels down a side wall, framed in black"""
    x = x0
    while x + 1.6 <= x1:
        a, b = (z + s * (T + 0.003), z + s * (T + 0.05)) if s > 0 else (z + s * (T + 0.05), z + s * (T + 0.003))
        detail(x, min(a, b), x + 1.5, max(a, b), 0.9, 3.4, PANEL)
        x += 1.75

def seat_rows(u0, u1, vs, face=(1, 0)):
    """one CinemaSeat block (three seats) per cell, rows along z facing the screen in the east"""
    for u in range(u0, u1 + 1):
        for v in vs:
            x0, z0 = u * C, v * C
            furn("CinemaSeat", x0 + 0.7, z0 + 0.05, x0 + 1.55, z0 + C - 0.05, 0, 1.05, face)

def step_lights(u0, u1, v_aisle_edges):
    """amber lights set in the floor along an aisle edge, one a row"""
    for u in range(u0, u1 + 1):
        for z in v_aisle_edges:
            detail(u * C + 1.0, z - 0.04, u * C + 1.2, z + 0.04, 0.0, 0.03, STEP, pc_only=u % 2 == 1)

def screen_wall(z0, z1):
    """the screen on the east wall, a low stage in front of it, curtains either side"""
    furn("Screen", S - T - 0.08, z0, S - T, z1, 0.9, 4.0, (-1, 0), False)
    sx0 = S - T - 1.1
    detail(sx0, z0 - 0.5, S - T - 0.003, z1 + 0.5, 0.0, 0.45, BLACK)                 # the stage
    detail(sx0 - 0.04, z0 - 0.5, sx0, z1 + 0.5, 0.05, 0.42, WOOD)                    # its lip
    z = z0 - 0.5
    while z < z1 + 0.49:                                                             # (collision in short pieces)
        zz = min(z1 + 0.5, z + 2.4)
        col(sx0 - 0.04, z, S - T, zz, 0.0, 0.45)
        z = zz
    for a, b in ((z0 - 0.9, z0 - 0.1), (z1 + 0.1, z1 + 0.9)):                       # curtains, gathered
        for k in range(3):
            detail(S - T - 0.35 + k * 0.08, a + k * 0.02, S - T - 0.28 + k * 0.08, b - k * 0.02, 0.45, 4.25, VELVET, pc_only=k > 0)
    detail(S - T - 0.4, z0 - 0.95, S - T - 0.003, z1 + 0.95, 4.25, 4.38, BLACK)      # the valance

# ----------------------------------------------------------------------------------------------------------------
tile("L290.auditorium", 0, 40, size=S)
room(doors_w=(6,), doors_n=(1,))
exit_sign("W", 6); exit_sign("N", 1)
screen_wall(4.0, 16.0)
seat_rows(1, 5, (1, 2, 4, 5, 6))
step_lights(1, 5, (7.5, 10.0))
panels_z(0.0, +1, 6.0, 17.0); panels_z(S, -1, 1.0, 17.0)
sconces_z(0.0, +1, (4.0, 9.0, 14.0)); sconces_z(S, -1, (4.0, 9.0, 14.0))
detail(T + 0.003, 9.4, T + 0.02, 10.6, 3.5, 3.9, PROJ)                             # the projection window, still lit
detail(T + 0.003, 9.3, T + 0.04, 10.7, 3.45, 3.5, BLACK); detail(T + 0.003, 9.3, T + 0.04, 10.7, 3.9, 3.95, BLACK)
furn("Bin", 0.3, 13.0, 0.7, 13.4, 0, 0.7)
dcyl(3.6, 8.8, 0.0, 0.02, 0.25, lib.mat("spill", (.9, .8, .4)), 8, pc_only=True)    # spilled popcorn in the aisle
light(6, 1); light(6, 3); light(6, 6); light(1, 3); light(4, 3)
floor(1, 0, 0, 7, 7)

# ----------------------------------------------------------------------------------------------------------------
tile("L290.twin_screens", 1, 20, size=S)
room(doors_w=(1, 6), doors_n=(1,), doors_s=(1,))
wall(0.0, 10.0, S, 10.0)                                                          # two small houses back to back
for k in (1, 6): exit_sign("W", k)
exit_sign("N", 1); exit_sign("S", 1)
screen_wall(1.8, 8.2); screen_wall(11.8, 18.2)
seat_rows(1, 5, (1, 2)); seat_rows(1, 5, (5, 6))
step_lights(1, 5, (2.5, 17.5))
panels_z(0.0, +1, 6.0, 17.0); panels_z(S, -1, 6.0, 17.0)
sconces_z(10.0, +1, (5.0, 12.0)); sconces_z(10.0, -1, (5.0, 12.0))
for z in (6.2, 12.6): detail(T + 0.003, z, T + 0.02, z + 1.0, 3.5, 3.85, PROJ)
light(6, 1); light(6, 6); light(2, 0); light(2, 7)
floor(1, 0, 0, 7, 7)

# ----------------------------------------------------------------------------------------------------------------
tile("L290.lobby", 2, 22, size=S)
room(doors_w=(2, 3, 4, 5), doors_n=(1,), doors_e=(6,))
exit_sign("N", 1); exit_sign("E", 6)
for v in range(1, 7):                                                             # the concession counter, front to the west
    furn("Counter", 4 * C + 0.6, v * C, 4 * C + 1.4, v * C + C, 0, 1.05, (-1, 0))
furn("Popcorn", 4 * C + 0.7, 3 * C + 0.6, 4 * C + 1.3, 3 * C + 1.4, 1.05, 1.95, (-1, 0), False)
furn("Popcorn", 4 * C + 0.7, 5 * C + 0.6, 4 * C + 1.3, 5 * C + 1.4, 1.05, 1.95, (-1, 0), False)
detail(4 * C + 0.55, 2.5, 4 * C + 0.6, 17.5, 0.1, 0.95, GOLD)                     # brass kick strip
for k in range(5):                                                                # backlit menu boards over the counter
    z0 = 3.0 + k * 2.85
    detail(13.6, z0, 13.75, z0 + 2.6, 2.9, 3.9, BLACK)
    detail(13.58, z0 + 0.1, 13.6, z0 + 2.5, 3.0, 3.8, MENU)
for z0 in (3.0, 8.75, 14.5): detail(13.67, z0, 13.7, z0 + 0.04, 3.9, H - 0.003, STEEL, pc_only=True)   # their hangers (z 3..)
furn("Shelf", S - T - 0.45, 3.0, S - T, 5.4, 0, 2.0, (-1, 0)); furn("Shelf", S - T - 0.45, 9.0, S - T, 11.4, 0, 2.0, (-1, 0))
furn("Fridge", S - T - 0.7, 12.0, S - T, 13.0, 0, 1.9, (-1, 0))
for v in (2, 5): furn("Bench", 2.4, v * C + 0.3, 2.9, v * C + C - 0.3, 0, 0.45, (1, 0))
for z in (5.0, 7.5, 10.0, 12.5, 15.0):                                            # the queue's rope posts
    dcyl(6.2, z, 0.04, 0.95, 0.03, BRASS, 8); dcyl(6.2, z, 0.0, 0.04, 0.12, BRASS, 10)
    if z < 15.0: dtube((6.2, z, 0.88), (6.2, z + 2.5, 0.88), 0.02, VELVET, 6, pc_only=True)
furn("Gumball", 0.5, 0.5, 1.0, 1.0, 0, 1.3)
furn("PhotoBooth", 1.0, S - T - 1.2, 2.6, S - T, 0, 2.2, (0, -1))
furn("Arcade", 7.6, S - T - 0.75, 8.4, S - T, 0, 1.8, (0, -1)); furn("Arcade", 8.6, S - T - 0.75, 9.4, S - T, 0, 1.8, (0, -1))
for k in range(3):                                                                # one-sheets in light boxes on the north wall
    x0 = 5.6 + k * 2.6
    detail(x0, T + 0.003, x0 + 1.6, T + 0.08, 1.0, 3.2, BLACK)
    detail(x0 + 0.1, T + 0.08, x0 + 1.5, T + 0.085, 1.1, 3.1, POSTER[k])
detail(T + 0.003, 0.4, T + 0.06, 2.1, 3.2, 3.8, NEONP)                             # NOW SHOWING, in pink neon by the door
light(1, 2); light(1, 5); light(3, 1); light(3, 3); light(3, 5); light(6, 2); light(6, 5)
floor(2, 0, 0, 7, 7)

# ----------------------------------------------------------------------------------------------------------------
tile("L290.arcade", 3, 10, size=S)
room(doors_w=(3,), doors_n=(5,), doors_s=(2,))
exit_sign("W", 3); exit_sign("N", 5); exit_sign("S", 2)
for k in range(8):                                                                # cabinets down both side walls
    x0 = 1.2 + k * 0.85
    if 3.9 < x0 < 7.6: continue                                                   # (the south doorway)
    furn("Arcade", x0, S - T - 0.75, x0 + 0.8, S - T, 0, 1.8, (0, -1))
for k in range(9):
    x0 = 1.2 + k * 0.85
    if 11.9 < x0 < 15.2: continue                                                 # (the north doorway)
    furn("Arcade", x0, T, x0 + 0.8, T + 0.75, 0, 1.8, (0, 1))
for k in range(6): furn("Arcade", S - T - 0.75, 2.6 + k * 0.85, S - T, 3.4 + k * 0.85, 0, 1.8, (-1, 0))
for cx, cz in ((7.5, 7.5), (12.5, 12.5), (7.5, 12.5), (12.5, 7.5)):            # party tables
    furn("RoundTable", cx - 0.6, cz - 0.6, cx + 0.6, cz + 0.6, 0, 0.75)
    for dx, dz, f in ((-1.0, 0, (1, 0)), (1.0, 0, (-1, 0)), (0, -1.0, (0, 1))):
        furn("Chair", cx + dx - 0.23, cz + dz - 0.23, cx + dx + 0.23, cz + dz + 0.23, 0, 0.88, f)
    dcyl(cx, cz, 0.75, 0.8, 0.3, lib.mat("plate", (.9, .9, .85)), 10, pc_only=True)
furn("Counter", S - T - 0.8, 15.0, S - T, 17.4, 0, 1.0, (-1, 0))                # the prize counter
furn("Gumball", S - T - 0.6, 18.4, S - T - 0.1, 18.9, 0, 1.3)
detail(S - T - 0.06, 14.5, S - T - 0.003, 18.0, 2.4, 3.0, NEONB)                   # PRIZES
CARPET = [lib.mat("cosmic%d" % k, c, glow=True) for k, c in enumerate(((.6, .2, .9), (.2, .8, .9), (.9, .8, .2)))]
for k in range(14):                                                               # the cosmic carpet's glow-in-the-dark squiggles
    x = 2.0 + (k * 7.3) % 15.5; z = 2.0 + (k * 4.1) % 15.0
    detail(x, z, x + 0.35, z + 0.08, 0.0, 0.004, CARPET[k % 3], pc_only=k % 2 == 1)
light(2, 2); light(5, 2); light(2, 5); light(5, 5); light(7, 6)
floor(1, 0, 0, 7, 7)

# ----------------------------------------------------------------------------------------------------------------
tile("L290.restrooms", 4, 8, size=S)
room(doors_w=(2,), doors_n=(6,), doors_s=(6,))
exit_sign("W", 2); exit_sign("N", 6)
walls_with_doors('x', 10.0, 8, ())                                               # west room | east room
wall(10.0, 12.5, S, 12.5)                                                         # the east room | the store
# west: a long room of stalls and sinks
for k in range(5):
    tz = 9.4 + k * 2.0
    furn("Toilet", T, tz + 0.2, T + 0.7, tz + 0.8, 0, 0.8, (1, 0))
for k in range(6):                                                                # the stall partitions
    pz = 9.2 + k * 2.0
    if pz > 19.0: break
    col(T, pz - 0.03, 1.7, pz + 0.03, 0.15, 1.95)
    detail(T, pz - 0.03, 1.7, pz + 0.03, 0.15, 1.95, STALL)
detail(1.68, 9.2, 1.72, S - T - 0.003, 1.92, 1.96, STEEL, pc_only=True)
for sz in (2.6, 4.0, 5.4):                                                        # sinks and mirrors on the partition wall
    furn("Sink", 10.0 - T - 0.55, sz, 10.0 - T, sz + 0.6, 0.6, 0.9, (-1, 0))
    furn("Mirror", 10.0 - T - 0.03, sz, 10.0 - T, sz + 0.6, 1.2, 1.9, (-1, 0), False)
detail(10.0 - T - 0.12, 1.5, 10.0 - T - 0.003, 1.8, 1.0, 1.4, WHITE)               # paper towels
furn("Bin", 8.9, 0.3, 9.3, 0.7, 0, 0.6)
# east: the same, the other way round
for k in range(4):
    tz = 0.6 + k * 2.6
    furn("Toilet", S - T - 0.7, tz + 0.2, S - T, tz + 0.8, 0, 0.8, (-1, 0))
for k in range(3):
    pz = 2.9 + k * 2.6
    col(S - 1.7, pz - 0.03, S - T, pz + 0.03, 0.15, 1.95)
    detail(S - 1.7, pz - 0.03, S - T, pz + 0.03, 0.15, 1.95, STALL)
for sz in (3.0, 5.0, 7.0):
    furn("Sink", 10.0 + T, sz, 10.0 + T + 0.55, sz + 0.6, 0.6, 0.9, (1, 0))
    furn("Mirror", 10.0 + T, sz, 10.0 + T + 0.03, sz + 0.6, 1.2, 1.9, (1, 0), False)
# the store behind (south-east): boxes of cups, a mop, the old reels
furn("Shelf", S - T - 0.45, 13.4, S - T, 15.8, 0, 2.0, (-1, 0)); furn("Shelf", S - T - 0.45, 16.2, S - T, 18.6, 0, 2.0, (-1, 0))
furn("Boxes", 11.0, 17.6, 12.2, 18.8, 0, 0.9); furn("Crate", 13.0, 14.0, 14.0, 15.0, 0, 0.8)
for k in range(3): dcyl(11.6, 14.0 + k * 0.8, 0.0, 0.05, 0.33, lib.mat("reel", (.5, .5, .52)), 12)
light(1, 1); light(2, 5); light(6, 1); light(5, 3); light(6, 6)
floor(1, 0, 0, 7, 7); floor(2, 0, 0, 3, 7); floor(2, 4, 0, 7, 4)   # tiled, only the store keeps the carpet

out = os.path.join(os.path.dirname(__file__), "L290_multiplex.blend")
save(out)
print("wrote", out)
