# Blender assets

The 26 props are modelled in Python (`assets.py`, helpers in `lib.py`) and baked into `src/client/baked_models.h`, which is
committed so a normal build needs no Blender.

    python -m venv venv && venv/bin/pip install bpy     # Python 3.11 to 3.13
    venv/bin/python tools/blender/bake.py               # rewrites src/client/baked_models.h

Add a prop with `@asset("Name", width, depth, height)` in `assets.py` (+x is the front, z is up, origin in the middle
of the footprint), then map a `FurnKind` to its name in `draw_baked()` in `src/client/chunk_mesh.cpp`. The game
stretches the model to the furniture piece's box, so only proportions matter. Keep props under about 1000 triangles
(the Vita draws a lot of them at once).
