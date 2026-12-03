"""Backrooms Iris: the first draft of Level 52's rooms, written as a script so it can be rebuilt.
    python tools/blender/tiles/author_l52.py        # writes tools/blender/tiles/L52_school.blend

From then on the .blend is the source: open it in Blender, move things, add tiles, save, and run bake_tiles.py.
Running this script again OVERWRITES the .blend with this draft.

Each tile is the 6 x 6 cell (15 m) room inside one 8 x 8 school block. The 2-cell halls round it stay in code, so
every side of a room opens onto a hall and the seed can turn any room 90/180/270 degrees."""
import os, sys
sys.path.insert(0, os.path.dirname(__file__))
from tilekit import *
import lib

C = CELL
S = 15.0          # room size
T = 0.08          # half a wall
new_file()

# materials the details share
WOOD = lib.mat("wood", (.45, .3, .17)); OAK = lib.mat("oak", (.62, .46, .28)); ALU = lib.mat("alu", (.72, .73, .74))
CORK = lib.mat("cork", (.62, .45, .26)); BOARD = lib.mat("board", (.14, .22, .17)); CHALK = lib.mat("chalk", (.86, .86, .8))
STEEL = lib.mat("steel", (.55, .57, .6)); BLACK = lib.mat("black", (.07, .07, .08)); WHITE = lib.mat("white", (.88, .87, .83))
RAD = lib.mat("radiator", (.78, .76, .68)); RAIL = lib.mat("chairrail", (.5, .36, .22)); PORC = lib.mat("porcelain", (.9, .9, .88))
GLASS = lib.mat("glass", (.55, .68, .7)); PAPER = [lib.mat("paper%d" % k, c) for k, c in enumerate(((.92, .9, .78), (.95, .75, .7), (.7, .85, .95), (.95, .92, .55), (.75, .92, .7)))]
POSTER = [lib.mat("poster%d" % k, c) for k, c in enumerate(((.75, .15, .12), (.15, .35, .7), (.95, .7, .1), (.2, .55, .3), (.5, .2, .55)))]
SCREEN = lib.mat("vend", (.85, .95, 1.0), glow=True); EXITG = lib.mat("exitsign", (.2, 1.0, .35), glow=True)

def room(doors_w=(), doors_n=(), doors_e=(), doors_s=(), rail=True):
    """the four walls of the room with doorways (cell indexes along each wall) and a chair rail inside"""
    walls_with_doors('x', 0.0, 6, doors_w, (RAIL, +1) if rail else None)
    walls_with_doors('x', S, 6, doors_e, (RAIL, -1) if rail else None)
    walls_with_doors('z', 0.0, 6, doors_n, (RAIL, +1) if rail else None)
    walls_with_doors('z', S, 6, doors_s, (RAIL, -1) if rail else None)

def door_trim(side, k):
    """a wooden casing round a doorway in the outer wall: two jambs and a head, inside face"""
    a, b = k * C, (k + 1) * C
    if side in "WE":
        x = 0.0 if side == "W" else S
        s = 1 if side == "W" else -1
        for zz in (a, b - 0.08): detail(x + s * T, zz, x + s * (T + 0.03), zz + 0.08, 0, 2.22, OAK)
        detail(x + s * T, a, x + s * (T + 0.03), b, 2.22, 2.3, OAK)
    else:
        z = 0.0 if side == "N" else S
        s = 1 if side == "N" else -1
        for xx in (a, b - 0.08): detail(xx, z + s * T, xx + 0.08, z + s * (T + 0.03), 0, 2.22, OAK)
        detail(a, z + s * T, b, z + s * (T + 0.03), 2.22, 2.3, OAK)

def radiator(x0, z0, x1, z1):
    """a column radiator against a wall (thin side is across the wall)"""
    detail(x0, z0, x1, z1, 0.12, 0.16, RAD)
    along_x = (x1 - x0) > (z1 - z0)
    L = (x1 - x0) if along_x else (z1 - z0)
    n = int(L / 0.09)
    for k in range(n):
        t = k * L / n
        if along_x: detail(x0 + t, z0, x0 + t + 0.05, z1, 0.16, 0.72, RAD, pc_only=k % 2 == 1)
        else: detail(x0, z0 + t, x1, z0 + t + 0.05, 0.16, 0.72, RAD, pc_only=k % 2 == 1)
    col(x0, z0, x1, z1, 0.0, 0.72)

def poster(x0, z0, x1, z1, y0, y1, k):
    detail(x0, z0, x1, z1, y0, y1, POSTER[k % 5])

def notices(x, z0, z1, y0, y1, side):
    """a cork board on an x wall with paper pinned to it"""
    s = side
    detail(x + s * T, z0, x + s * (T + 0.025), z1, y0, y1, CORK)
    detail(x + s * T, z0 - 0.03, x + s * (T + 0.035), z1 + 0.03, y1, y1 + 0.04, OAK)
    k = 0
    zz = z0 + 0.1
    while zz + 0.3 < z1:
        yy = y0 + 0.12 + (k % 3) * 0.28
        detail(x + s * (T + 0.025), zz, x + s * (T + 0.03), zz + 0.21, yy, yy + 0.28, PAPER[k % 5], pc_only=k > 3)
        zz += 0.27; k += 1

def desk_row(u0, u1, v0, v1, face=(0, -1), skip=()):
    for u in range(u0, u1 + 1):
        for v in range(v0, v1 + 1):
            if (u, v) in skip: continue
            x0, z0 = u * C, v * C
            furn("Table", x0 + 0.6, z0 + 0.4, x0 + 1.9, z0 + 1.0, 0, 0.72, face)
            furn("Chair", x0 + 1.0, z0 + 1.15, x0 + 1.5, z0 + 1.6, 0, 0.88, face)

def lights4():
    for u, v in ((1, 1), (4, 1), (1, 4), (4, 4)): light(u, v)

# ----------------------------------------------------------------------------------------------------------------
tile("L52.classroom", 0, 34)
room(doors_w=(2,), doors_n=(3,))
door_trim("W", 2); door_trim("N", 3)
furn("Chalkboard", 2.2, T, 7.2, T + 0.06, 0.9, 2.2, (0, 1), False)
detail(2.2, T, 7.2, T + 0.1, 0.85, 0.9, ALU)                       # chalk tray
detail(2.1, T, 7.3, T + 0.04, 2.2, 2.28, OAK)                       # map rail
detail(2.7, T, 6.7, T + 0.16, 2.6, 2.74, WHITE, pc_only=True)       # the projector screen, rolled up
for k in range(3): detail(3.2 + k * 0.35, T + 0.06, 3.27 + k * 0.35, T + 0.1, 0.9, 0.92, CHALK, pc_only=True)
furn("Clock", 11.0, T, 11.4, T + 0.05, 2.3, 2.7, (0, 1), False)
detail(1.2, T, 1.55, T + 0.12, 2.45, 2.8, lib.mat("speaker", (.3, .28, .25)))  # the PA speaker
furn("Desk", 2.8, 3.0, 4.7, 3.8, 0, 0.76, (0, 1))
furn("Chair", 3.5, 2.5, 4.0, 2.95, 0, 0.9, (0, 1))
detail(3.0, 3.1, 3.5, 3.45, 0.76, 0.84, PAPER[0], pc_only=True)     # marking on the desk
dball(4.3, 3.3, 0.86, 0.1, lib.mat("apple", (.75, .1, .08)), 8)
desk_row(1, 4, 2, 5, skip=((2, 4),))
furn("Chair", 5.3, 11.2, 5.8, 11.7, 0, 0.88, (1, 0))               # knocked aside
furn("Bookcase", S - T - 0.45, 12.7, S - T, 14.8, 0, 1.9, (-1, 0))
furn("Cabinet", 13.6, T + 0.02, 14.6, T + 0.55, 0, 1.3, (0, 1))
furn("Bin", 0.18, 14.42, 0.58, 14.82, 0, 0.6)
notices(S, 4.0, 8.5, 1.0, 1.9, -1)
radiator(5.0, S - T - 0.12, 8.0, S - T)
for k in range(3): poster(T, 9.0 + k * 1.3, T + 0.01, 9.8 + k * 1.3, 1.3, 2.1, k)
detail(T, 0.6, T + 0.01, 1.8, 2.35, 2.55, lib.mat("alphabet", (.85, .82, .7)), pc_only=True)
lights4(); floor(0, 0, 0, 5, 5)

# ----------------------------------------------------------------------------------------------------------------
tile("L52.classroom_pods", 1, 20)
room(doors_w=(1,), doors_n=(2,), doors_s=(4,))
door_trim("W", 1); door_trim("N", 2); door_trim("S", 4)
furn("Chalkboard", T, 6.25, T + 0.06, 11.25, 0.9, 2.2, (1, 0), False)
detail(T, 6.25, T + 0.1, 11.25, 0.85, 0.9, ALU)
detail(T, 6.15, T + 0.04, 11.35, 2.2, 2.28, OAK)
furn("Desk", 1.6, 7.9, 2.4, 9.6, 0, 0.76, (1, 0)); furn("Chair", 0.95, 8.5, 1.4, 9.0, 0, 0.9, (1, 0))
for px, pz in ((6.25, 3.75), (11.25, 3.75), (6.25, 8.75), (11.25, 8.75), (8.75, 12.5)):   # pods of four, facing in
    furn("Table", px - 1.2, pz - 0.6, px + 1.2, pz + 0.6, 0, 0.72, (0, 1))
    for dx in (-0.6, 0.6):
        furn("Chair", px + dx - 0.25, pz - 1.15, px + dx + 0.25, pz - 0.7, 0, 0.88, (0, 1))
        furn("Chair", px + dx - 0.25, pz + 0.7, px + dx + 0.25, pz + 1.15, 0, 0.88, (0, -1))
    detail(px - 0.5, pz - 0.2, px - 0.1, pz + 0.1, 0.72, 0.75, PAPER[1], pc_only=True)
furn("Shelf", S - T - 0.45, 1.0, S - T, 3.4, 0, 1.6, (-1, 0))
furn("Plant", S - 0.9, 13.8, S - 0.3, 14.4, 0, 1.2)
notices(S, 6.0, 11.0, 1.0, 1.9, -1)
radiator(8.6, T, 11.4, T + 0.12)
furn("Clock", 6.5, S - T - 0.05, 6.9, S - T, 2.3, 2.7, (0, -1), False)
for k in range(4): poster(1.0 + k * 1.1, S - T - 0.01, 1.8 + k * 1.1, S - T, 1.4, 2.0, k + 1)
lights4(); floor(0, 0, 0, 5, 5)

# ----------------------------------------------------------------------------------------------------------------
tile("L52.science_lab", 2, 16)
room(doors_w=(4,), doors_n=(1,))
door_trim("W", 4); door_trim("N", 1)
furn("Chalkboard", 7.5, T, 12.5, T + 0.06, 0.9, 2.2, (0, 1), False)
detail(7.5, T, 12.5, T + 0.1, 0.85, 0.9, ALU)
furn("Counter", 7.8, 1.1, 12.2, 1.85, 0, 0.95, (0, 1))               # the demonstration bench
furn("Cabinet", 1.0, T + 0.02, 2.0, T + 0.9, 0, 2.3, (0, 1))        # the fume cupboard
detail(1.05, T + 0.9, 1.95, T + 0.93, 1.0, 2.0, GLASS)
EPOXY = lib.mat("epoxy", (.12, .12, .13))
for bz in (5.0, 10.0):
    for bx0, bx1 in ((2.8, 7.2), (7.8, 12.2)):
        furn("Counter", bx0, bz - 0.6, bx1, bz + 0.6, 0, 0.92, (0, -1))
        detail(bx0 - 0.02, bz - 0.62, bx1 + 0.02, bz + 0.62, 0.92, 0.96, EPOXY)
        mx = (bx0 + bx1) / 2
        detail(mx - 0.3, bz - 0.2, mx + 0.3, bz + 0.2, 0.955, 0.965, STEEL)         # the sink
        dtube((mx, bz, 0.96), (mx, bz, 1.25), 0.015, STEEL)                          # gooseneck tap
        dtube((mx, bz, 1.25), (mx, bz + 0.15, 1.2), 0.012, STEEL)
        for k in range(3):
            sx = bx0 + 0.7 + k * 1.45
            for sz, f in ((bz - 1.1, (0, 1)), (bz + 0.65, (0, -1))):
                furn("Chair", sx - 0.22, sz, sx + 0.22, sz + 0.45, 0, 0.75, f)
        dcyl(bx0 + 0.6, bz - 0.3, 0.96, 1.16, 0.05, GLASS, 8, pc_only=True)          # beakers
        dcyl(bx1 - 0.7, bz + 0.25, 0.96, 1.1, 0.04, GLASS, 8, pc_only=True)
furn("Shelf", S - T - 0.45, 2.8, S - T, 7.2, 0, 2.0, (-1, 0))
furn("Shelf", S - T - 0.45, 7.8, S - T, 12.2, 0, 2.0, (-1, 0))
detail(T, 7.0, T + 0.01, 9.4, 1.2, 2.2, lib.mat("periodic", (.85, .82, .7)))       # the periodic table
for k in range(6): detail(T + 0.01, 7.1 + k * 0.38, T + 0.015, 7.4 + k * 0.38, 1.3, 2.1, POSTER[k % 5], pc_only=True)
detail(S - T - 0.02, 13.2, S - T, 13.6, 1.3, 1.7, lib.mat("firstaid", (.9, .9, .88)))
detail(S - T - 0.025, 13.33, S - T - 0.02, 13.47, 1.45, 1.55, lib.mat("cross", (.8, .1, .1)))
furn("Bin", 0.2, 0.9, 0.6, 1.3, 0, 0.6)
lights4(); light(2, 2); light(3, 3); floor(0, 0, 0, 5, 5)

# ----------------------------------------------------------------------------------------------------------------
tile("L52.library", 3, 14)
room(doors_w=(1,), doors_n=(4,))
door_trim("W", 1); door_trim("N", 4)
for rz in (5.0, 8.75):                                             # free-standing double stacks
    for x0, x1 in ((6.3, 8.7), (8.7, 11.1)):
        furn("Bookcase", x0, rz - 0.45, x1, rz, 0, 1.9, (0, -1))
        furn("Bookcase", x0, rz, x1, rz + 0.45, 0, 1.9, (0, 1))
    detail(6.25, rz - 0.47, 6.3, rz + 0.47, 0, 1.95, OAK)            # end panels
    detail(11.1, rz - 0.47, 11.15, rz + 0.47, 0, 1.95, OAK)
for x0, x1 in ((2.6, 5.0), (5.0, 7.4), (7.6, 10.0), (10.0, 12.4)):
    furn("Bookcase", x0, S - T - 0.45, x1, S - T, 0, 1.9, (0, -1))
furn("Bookcase", S - T - 0.45, 6.3, S - T, 8.7, 0, 1.9, (-1, 0))
furn("Bookcase", S - T - 0.45, 8.7, S - T, 11.1, 0, 1.9, (-1, 0))
for tz in (7.0, 11.0):                                             # reading tables
    furn("Table", 1.1, tz - 0.6, 3.5, tz + 0.6, 0, 0.75, (0, 1))
    for dx in (1.6, 3.0):
        furn("Chair", dx - 0.25, tz - 1.15, dx + 0.25, tz - 0.7, 0, 0.88, (0, 1))
        furn("Chair", dx - 0.25, tz + 0.7, dx + 0.25, tz + 1.15, 0, 0.88, (0, -1))
    detail(1.5, tz - 0.3, 1.9, tz + 0.0, 0.75, 0.83, POSTER[1], pc_only=True)      # a stack of books
    detail(2.6, tz + 0.05, 3.0, tz + 0.3, 0.75, 0.79, POSTER[3], pc_only=True)
furn("Rug", 0.6, 5.6, 4.0, 12.4, 0, 0.025, (0, 1), False)
furn("Counter", 5.6, 1.0, 8.4, 1.75, 0, 1.0, (0, 1))               # the issue desk
furn("Chair", 6.75, 0.35, 7.25, 0.8, 0, 0.9, (0, 1))
dball(8.0, 1.3, 1.17, 0.15, lib.mat("globe", (.25, .45, .7)), 10)
dcyl(8.0, 1.3, 1.0, 1.03, 0.08, OAK, 8, pc_only=True)
furn("Cabinet", 12.8, T + 0.02, 13.8, T + 0.6, 0, 1.3, (0, 1))      # the card catalogue
furn("Plant", 0.3, 0.3, 0.9, 0.9, 0, 1.2)
detail(1.5, T, 4.0, T + 0.01, 2.2, 2.5, lib.mat("readsign", (.15, .3, .55)))       # READ banner
lights4(); light(2, 2); light(3, 3); floor(0, 0, 0, 5, 5)

# ----------------------------------------------------------------------------------------------------------------
tile("L52.canteen", 4, 14)
room(doors_w=(1, 4), doors_n=(2, 3))
for k in (1, 4): door_trim("W", k)
for k in (2, 3): door_trim("N", k)
for u in range(1, 5):
    for v in range(1, 5):
        x0, z0 = u * C, v * C
        furn("Table", x0 + 0.2, z0 + 0.8, x0 + 2.3, z0 + 1.7, 0, 0.75, (0, 1))
        furn("Bench", x0 + 0.2, z0 + 0.2, x0 + 2.3, z0 + 0.6, 0, 0.45, (0, 1))
        furn("Bench", x0 + 0.2, z0 + 1.9, x0 + 2.3, z0 + 2.3, 0, 0.45, (0, -1))
        if (u + v) % 3 == 0: detail(x0 + 0.8, z0 + 1.0, x0 + 1.3, z0 + 1.35, 0.75, 0.77, lib.mat("tray", (.7, .45, .2)), pc_only=True)
for k in range(4):                                                  # the serving line
    z0 = 2.55 + k * 2.45
    furn("Counter", S - T - 0.8, z0, S - T, z0 + 2.4, 0, 0.95, (-1, 0))
detail(S - T - 0.9, 2.55, S - T - 0.85, 12.35, 1.25, 1.28, STEEL)                    # tray slide
detail(S - T - 0.6, 2.55, S - T - 0.55, 12.35, 1.3, 1.65, GLASS)                       # sneeze guard
for k in range(5): dcyl(S - T - 0.4, 3.2 + k * 1.9, 0.95, 1.15, 0.28, STEEL, 10, pc_only=True)  # hot pans
detail(S - T - 0.02, 3.0, S - T, 12.0, 1.9, 2.6, BOARD)                                # menu board
for k in range(6): detail(S - T - 0.025, 3.4 + k * 1.4, S - T - 0.02, 4.4 + k * 1.4, 2.35, 2.42, CHALK, pc_only=True)
for vx in (4.0, 6.0):                                               # vending machines on the south wall
    col(vx, S - T - 0.8, vx + 1.0, S - T, 0, 1.85)
    detail(vx, S - T - 0.8, vx + 1.0, S - T - 0.004, 0, 1.85, lib.mat("vendbody", (.6, .1, .12)))
    detail(vx + 0.08, S - T - 0.82, vx + 0.7, S - T - 0.8, 0.5, 1.75, SCREEN)
    detail(vx + 0.75, S - T - 0.82, vx + 0.92, S - T - 0.8, 1.1, 1.5, BLACK)
furn("Bin", 0.2, 0.2, 0.6, 0.6, 0, 0.75); furn("Bin", 0.2, 14.4, 0.6, 14.8, 0, 0.75)
detail(10.6, T, 13.6, T + 0.01, 2.0, 2.5, POSTER[2])                                   # CAFETERIA banner
lights4(); light(2, 2); light(3, 3); light(2, 5); light(3, 0)
floor(2, 0, 0, 5, 5)

# ----------------------------------------------------------------------------------------------------------------
tile("L52.office_wc", 5, 8)
room(doors_w=(1,), doors_n=(4,))
door_trim("W", 1); door_trim("N", 4)
walls_with_doors('x', 7.5, 6, (4,))                 # office | toilets + store
wall(7.5, 7.5, 15.0, 7.5)                           # toilets | store
# the head's office
furn("Desk", 2.6, 6.0, 4.6, 6.9, 0, 0.76, (0, -1)); furn("Chair", 3.3, 6.95, 3.8, 7.4, 0, 0.9, (0, -1))
furn("Chair", 3.3, 4.8, 3.8, 5.25, 0, 0.9, (0, 1))
furn("Cabinet", T + 0.02, 8.2, T + 0.6, 9.2, 0, 1.3, (1, 0)); furn("Cabinet", T + 0.02, 9.3, T + 0.6, 10.3, 0, 1.3, (1, 0))
furn("Couch", 1.0, S - T - 0.9, 3.4, S - T, 0, 0.85, (0, -1))
furn("Plant", 6.4, 0.4, 7.0, 1.0, 0, 1.2); furn("Rug", 1.5, 3.8, 5.5, 8.5, 0, 0.025, (0, 1), False)
furn("Bookcase", 4.5, S - T - 0.45, 6.9, S - T, 0, 1.9, (0, -1))
furn("Painting", 7.5 - T - 0.05, 2.0, 7.5 - T, 3.2, 1.3, 2.0, (-1, 0), False)
detail(2.8, 6.2, 3.2, 6.5, 0.76, 0.8, PAPER[2], pc_only=True)
dcyl(4.2, 6.4, 0.76, 0.9, 0.04, lib.mat("mug", (.9, .9, .85)), 8, pc_only=True)
# the toilets (north-east)
for k, tz in enumerate((0.8, 3.3, 5.8)):
    furn("Toilet", S - T - 0.7, tz, S - T, tz + 0.6, 0, 0.8, (-1, 0))
for pz in (2.45, 4.95):                                            # stall partitions
    col(12.7, pz - 0.03, S - T, pz + 0.03, 0.15, 1.95)
    detail(12.7, pz - 0.03, S - T, pz + 0.03, 0.15, 1.95, lib.mat("stall", (.5, .62, .7)))
detail(12.68, 0.1, 12.72, 7.4, 1.92, 1.96, STEEL, pc_only=True)    # the rail the stall doors hang off
for sz in (1.2, 3.0, 4.8):
    furn("Sink", 7.5 + T, sz, 7.5 + T + 0.55, sz + 0.6, 0.6, 0.9, (1, 0))
    furn("Mirror", 7.5 + T, sz, 7.5 + T + 0.03, sz + 0.6, 1.2, 1.9, (1, 0), False)
detail(7.5 + T, 0.3, 7.5 + T + 0.12, 0.6, 1.0, 1.4, WHITE)          # paper towels
floor(1, 3, 0, 5, 2)
# the caretaker's store (south-east)
furn("Shelf", S - T - 0.45, 8.0, S - T, 10.4, 0, 2.0, (-1, 0)); furn("Shelf", S - T - 0.45, 10.6, S - T, 13.0, 0, 2.0, (-1, 0))
furn("Boxes", 9.0, 13.2, 10.2, 14.4, 0, 0.9); furn("Barrel", 8.0, 8.0, 8.7, 8.7, 0, 0.9)
dcyl(11.0, 9.0, 0.0, 0.3, 0.2, lib.mat("bucket", (.8, .7, .1)), 10)           # mop bucket
dtube((11.05, 9.0, 0.2), (11.4, 9.2, 1.5), 0.015, OAK)
lights4()

# ----------------------------------------------------------------------------------------------------------------
tile("L52.music_room", 6, 8)
room(doors_w=(3,), doors_n=(2,))
door_trim("W", 3); door_trim("N", 2)
furn("Chalkboard", 8.0, T, 13.0, T + 0.06, 0.9, 2.2, (0, 1), False)
for k in range(5): detail(8.1, T + 0.06, 12.9, T + 0.065, 1.2 + k * 0.12, 1.21 + k * 0.12, CHALK, pc_only=True)  # staves
furn("Rug", 3.0, 6.0, 13.0, 13.5, 0, 0.025, (0, 1), False)
import math
for r, n in ((4.0, 7), (6.0, 9)):                                  # two arcs of chairs facing the podium
    for k in range(n):
        a = math.radians(-60 + 120 * k / (n - 1))
        cx, cz = 8.0 + math.sin(a) * r, 3.0 + math.cos(a) * r
        fx, fz = (0, -1)
        furn("Chair", cx - 0.23, cz - 0.23, cx + 0.23, cz + 0.23, 0, 0.88, (fx, fz))
        sx, sz = cx - math.sin(a) * 0.55, cz - math.cos(a) * 0.55            # music stand in front of it
        dcyl(sx, sz, 0, 1.0, 0.012, BLACK, 6, pc_only=True)
        detail(sx - 0.22, sz - 0.02, sx + 0.22, sz + 0.02, 1.0, 1.3, BLACK, pc_only=r > 5)
furn("Desk", 7.3, 2.1, 8.7, 2.7, 0, 0.9, (0, 1))                  # the podium
# an upright piano on the west wall
col(T, 10.6, T + 0.65, 12.2, 0, 1.25)
PIANO = lib.mat("piano", (.08, .05, .04))
detail(T, 10.6, T + 0.6, 12.2, 0.0, 1.25, PIANO)
detail(T + 0.6, 10.65, T + 0.65, 12.15, 0.68, 0.72, WHITE)
for k in range(12): detail(T + 0.6, 10.75 + k * 0.12, T + 0.66, 10.8 + k * 0.12, 0.72, 0.735, BLACK, pc_only=True)
detail(T + 0.4, 10.61, T + 0.8, 12.19, 0.66, 0.68, PIANO)
furn("Bench", T + 0.8, 11.0, T + 1.3, 11.8, 0, 0.5, (-1, 0))
# a drum kit in the north-east corner
DR = lib.mat("drum", (.75, .1, .12))
col(12.2, 1.0, 14.6, 3.0, 0, 0.9)
dcyl(13.4, 2.4, 0.0, 0.5, 0.32, DR, 12)                            # bass drum (lying on its side would be nicer)
dcyl(12.8, 1.7, 0.5, 0.7, 0.18, DR, 10); dcyl(13.9, 1.6, 0.5, 0.72, 0.2, DR, 10)
dcyl(12.6, 2.6, 0.0, 1.2, 0.012, STEEL, 6, pc_only=True); dcyl(12.6, 2.6, 1.2, 1.21, 0.25, lib.mat("brass", (.8, .62, .2)), 12, pc_only=True)
dcyl(14.2, 2.6, 0.0, 1.0, 0.012, STEEL, 6, pc_only=True); dcyl(14.2, 2.6, 1.0, 1.01, 0.22, lib.mat("brass", (.8, .62, .2)), 12, pc_only=True)
for k in range(4): furn("Locker", S - T - 0.5, 5.5 + k * 0.9, S - T, 6.3 + k * 0.9, 0, 1.85, (-1, 0))
for k in range(3): poster(T, 1.0 + k * 1.4, T + 0.01, 2.0 + k * 1.4, 1.3, 2.1, k + 2)
radiator(4.0, S - T - 0.12, 7.0, S - T)
lights4(); floor(0, 0, 0, 5, 5)

out = os.path.join(os.path.dirname(__file__), "L52_school.blend")
save(out)
print("wrote", out)
