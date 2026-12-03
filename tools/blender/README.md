# Blender assets

Everything here is baked into generated headers that are committed, so a normal build needs no Blender.

    python -m venv venv && venv/bin/pip install bpy     # Python 3.13 for bpy 5.3
    venv/bin/python tools/blender/bake.py               # props + dressing kit -> src/client/baked_models.h
    venv/bin/python tools/blender/bake_tiles.py         # level tiles -> src/core/tiles_l52.h + src/client/tile_meshes_l52.h

## Props and the dressing kit

The 26 props and the 4 dressing-kit pieces are modelled in Python (`assets.py`, helpers in `lib.py`).

Add a prop with `@asset("Name", width, depth, height)` in `assets.py`. +x is the front, z is up, and the origin is
in the middle of the footprint. Then map a `FurnKind` to its name in `draw_baked()` in `src/client/chunk_mesh.cpp`.
The game stretches a prop to its furniture box, so only the proportions matter. Keep props under about 1000
triangles, because the Vita draws a lot of them at once.

Kit pieces (`KitBaseboard`, `KitCeilGrid`, `KitTroffer`, `KitVent`) are drawn at their real size by `Builder::kit()`,
and `build_chunk_mesh()` decides which levels get them. `lib.strip()` deletes faces nobody sees, like the top of
something fixed to the ceiling, which keeps the kit cheap.

## Level tiles

A tile is a room modelled in Blender that the game places using the seed. Level 52 is the first level built this way:
the 6 x 6 cell (15 m) room inside each school block is a tile, and the seed picks one per block and turns it a
quarter turn at a time.

The tiles live in `tiles/L52_school.blend`, one collection per tile, named `L52.<name>`. Open it in Blender and the
rooms are laid out side by side. In the top view, north is at the top. A tile's origin is the `ORIGIN` empty at its
north-west corner, and the grid is 2.5 m.

What an object is comes from its name:

| Name | What the game does with it |
|---|---|
| `WALL` | A thin box on a grid line. The game draws a real wall there in the level's wallpaper, and you collide with it. |
| `FURN_<Kind>` | A box that becomes a furniture piece of that `FurnKind` (see `src/core/world.h`), drawn with the game's own model. Custom properties: `solid`, `face_x`, `face_z`. |
| `COL` | A box that blocks you but isn't drawn. Put one round any detail that should be solid. |
| `LIGHT` | An empty: a ceiling light in the cell it's in. The seed still decides which lights are dead or flickering. |
| `FLOOR` | A flat box over whole cells. Custom property `mat`: 0 classroom, 1 hall tiles, 2 canteen. |
| `DETAIL` | Any mesh, drawn as modelled in its material colours. It's walk-through unless a `COL` covers it. Custom property `lod = "pc"` leaves it out on the Vita. |
| `ORIGIN` | An empty at the tile's north-west corner. Every tile needs exactly one. |

Collection custom properties: `weight` sets how often the seed picks the tile, and `rotatable` says whether it may be
turned.

To change a room, edit it in Blender, save, and run `bake_tiles.py`. To add a room, duplicate a collection, rename it
`L52.<something>`, move it clear of the others and change it. The bake refuses a tile that breaks a rule and says
which object broke it:

- a wall that isn't on a grid line
- solid furniture that reaches more than a cell past the cell its centre is in (collision only looks one cell round)
- a cell you can't walk to from a doorway in the outer wall

The bake snaps furniture to 5 cm, because door and container ids are hashed from positions and must come out the same
on every machine. It also bakes ambient occlusion into the detail meshes with Cycles, which takes about 40 seconds;
`--no-ao` skips that. Any change to a tile changes the level, so bump `IRIS_PROTOCOL_VERSION` in `src/core/config.h`
when you ship one, or hosts and clients will disagree about where the walls are.

`tiles/author_l52.py` is the script that wrote the first draft of the .blend. Running it again overwrites the .blend,
so treat the .blend as the source once you've edited it.

`tests/core_tests.cpp` (`test_18_tiles`) checks that every room on Level 52 can be walked into with furniture
counted, and that every tile and every turn shows up.
