#pragma once
// 1.8: level tiles authored in Blender (tools/blender/tiles/*.blend, baked by tools/blender/bake_tiles.py).
// The gameplay half of a tile lives here in core, because the host, collision, pathing and the Vita all need it
// without a renderer: which grid lines have walls, where the lights and furniture are, what each floor cell is.
// The render half (free Blender detail geometry) is client-only: see src/client/tile_meshes.h.
//
// A tile is N x N cells (N <= 12), in tile-local coordinates: origin at its north-west corner, x east, z south.
// The seed picks a tile and a quarter turn per slot (see World::tile_at), so everything here is integer data that
// rotates exactly: furniture is in centimetres snapped to 5 cm (door and container ids hash positions).
#include <cstdint>

namespace iris {

struct TileFurn {
    uint8_t kind, solid;      // FurnKind, collides
    int8_t fx, fz;            // which way it faces
    int16_t x0, z0, x1, z1;   // centimetres, tile-local
    int16_t y0, y1;
};

struct TileDef {
    const char* name;
    uint16_t weight;          // how often the seed picks it (out of the level's total)
    uint8_t rotatable;
    uint8_t n;                // cells across
    uint16_t wx[13];          // wall on x = i (cells): bit v = the edge beside row v
    uint16_t wz[13];          // wall on z = i: bit u = the edge beside column u
    uint16_t light[12];       // bit u of row v: a ceiling light in that cell
    uint8_t floor[144];       // floor material of cell u + v * n
    int nfurn;
    const TileFurn* furn;
};

} // namespace iris
