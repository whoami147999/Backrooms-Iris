#pragma once
// 1.8: the render half of the Blender level tiles: free DETAIL geometry, tile-local millimetres, ambient occlusion
// baked into the vertex colours. Kept in its own file so the big generated headers compile once.
#include "baked_model.h"
#include "../core/world.h"

namespace iris {
// the detail mesh of tile `tile` on level `id`: pc = the PC-only extras (null if none)
const BakedModel* tile_mesh(LevelId id, int tile, bool pc);
}
