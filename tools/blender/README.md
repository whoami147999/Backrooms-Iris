# Blender assets

Everything here is baked into generated headers that are committed, so a normal build needs no Blender.

    python -m venv venv && venv/bin/pip install bpy     # Python 3.13 for bpy 5.3
    venv/bin/python tools/blender/bake.py               # props + dressing kit -> src/client/baked_models.h
    venv/bin/python tools/blender/bake_tiles.py         # level tiles -> src/core/tiles_l<level>.h + src/client/tile_meshes_l<level>.h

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

A tile is a room modelled in Blender that the game places using the seed. A tiled level is a grid of blocks with
generated halls along each block's west and north side, and the room inside is a tile. The seed picks one per block
and turns it a quarter turn at a time.

| Level | File | Block | Hall | Room (tile) |
|---|---|---|---|---|
| 52, the school | `tiles/L52_school.blend` | 8 cells | 2 cells | 6 x 6 cells, 15 m |
| 290, the multiplex | `tiles/L290_multiplex.blend` | 10 cells | 2 cells | 8 x 8 cells, 20 m |

Each file has one collection per tile, named `L<level>.<name>`. Open it in Blender and the rooms are laid out side by
side. In the top view, north is at the top. A tile's origin is the `ORIGIN` empty at its
north-west corner, and the grid is 2.5 m.

What an object is comes from its name:

| Name | What the game does with it |
|---|---|
| `WALL` | A thin box on a grid line. The game draws a real wall there in the level's wallpaper, and you collide with it. |
| `FURN_<Kind>` | A box that becomes a furniture piece of that `FurnKind` (see `src/core/world.h`), drawn with the game's own model. Custom properties: `solid`, `face_x`, `face_z`. |
| `COL` | A box that blocks you but isn't drawn. Put one round any detail that should be solid. |
| `LIGHT` | An empty: a ceiling light in the cell it's in. The seed still decides which lights are dead or flickering. |
| `FLOOR` | A flat box over whole cells. Custom property `mat`: on Level 52, 0 classroom, 1 hall tiles, 2 canteen; on Level 290, 0 corridor carpet, 1 auditorium carpet, 2 lobby tiles. |
| `DETAIL` | Any mesh, drawn as modelled in its material colours. It's walk-through unless a `COL` covers it. Custom property `lod = "pc"` leaves it out on the Vita. |
| `ORIGIN` | An empty at the tile's north-west corner. Every tile needs exactly one. |

Collection custom properties: `weight` sets how often the seed picks the tile, `rotatable` says whether it may be
turned, and `size` is the room's width in metres (it must match the level's room size in the table).

To change a room, edit it in Blender, save, and run `bake_tiles.py`. To add a room, duplicate a collection, rename it
`L52.<something>`, move it clear of the others and change it. The bake refuses a tile that breaks a rule and says
which object broke it:

- a wall that isn't on a grid line
- solid furniture that reaches more than a cell past the cell its centre is in (collision only looks one cell round)
- a cell you can't walk to from a doorway in the outer wall
- two faces that would flicker (z-fight): facing the same way, within 1.5 mm of each other and overlapping. Faces
  lying flat on a wall and facing into it are fine, nobody sees them. Stand trim, signs and posters a few millimetres
  off whatever is behind them, and keep them out of doorways.

The bake snaps furniture to 5 cm, because door and container ids are hashed from positions and must come out the same
on every machine. It also bakes ambient occlusion into the detail meshes with Cycles, which takes about 40 seconds;
`--no-ao` skips that. Any change to a tile changes the level, so bump `IRIS_PROTOCOL_VERSION` in `src/core/config.h`
when you ship one, or hosts and clients will disagree about where the walls are.

`tiles/author_l52.py` and `tiles/author_l290.py` are the scripts that wrote the first drafts of the .blend files.
Running one again overwrites its .blend, so treat the .blend as the source once you've edited it.

To tile another level, add its block size, hall width and tile table to `tile_grid()` in `src/core/world.cpp`, send
its `wall_x`, `wall_z`, `light`, `floor_mat` and room furniture through the tile helpers the way Levels 52 and 290 do,
and add its meshes to `src/client/tile_meshes.cpp`.

`tests/core_tests.cpp` (`test_18_tiles`) checks, on every tiled level, that every room can be walked into with
furniture counted, that every tile and every turn shows up, and that the tiles are the size the blocks leave room for.
