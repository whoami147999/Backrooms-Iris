#pragma once
// 1.8: a mesh baked out of Blender (props: tools/blender/bake.py; level tiles: tools/blender/bake_tiles.py).
// Positions are millimetres (game axes: x east, y up, z south), normals int8, colour + an unlit flag as 4 bytes.
#include <cstdint>
namespace iris {
struct BakedModel { const char* name; int nv, nt; float sx, sy, sz; const int16_t* pos; const int8_t* nrm; const uint8_t* col; const uint16_t* idx; };
} // namespace iris
